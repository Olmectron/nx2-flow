// SPDX-License-Identifier: GPL-2.0-or-later

#include "covers.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "images.h"
#include "platform.h"
#include "stb_image.h"

namespace Covers {
namespace {

std::unordered_map<std::string, std::shared_ptr<const Art>> g_cache; // By title id; null: none.
Flow::Settings g_codes;
bool g_codes_read = false;
std::mutex g_codes_mutex; // (ids.txt: written by the download's thread too)
Options g_options;
// (the download's own copy, taken as it starts: Settings may change g_options meanwhile, on the screen's thread)
Options g_job;
// (where each game's cover file is, as found: Settings and a game's options ask on every frame, and each look is some 18 of the
// card's file lookups. Forgotten by Reset, after a download, and when a code is set)
std::mutex g_found_mutex;
std::unordered_map<std::string, std::pair<std::string, bool>> g_found;

std::mutex g_status_mutex;
std::string g_status;
std::atomic<bool> g_downloading{false};
// (the download's thread, kept to be joined: never let go of. The Switch 1's libnx can't detach a thread (std::thread::detach
// throws, and the menu ended at once, 2026-12-17); and a thread still running when the menu ends runs into its code taken
// away, as the homebrew loader starts the next program in the same process)
std::thread g_thread;
std::atomic<bool> g_cancel{false};
std::atomic<bool> g_changed{false};

// GameTDB's list of a site's games (the Switch's, or a plugin's: 3ds, wii, ds...): their codes and names. Kept on the card in
// the form the lookup reads, one file a site.
std::string NamesList(const std::string& site) {
    return "http://www.gametdb.com/" + site + "tdb.zip?LANG=EN";
}

std::string NamesFile(const std::string& site = "switch") {
    return std::string{Flow::kCovers} + (site == "switch" ? std::string{"/gametdb-names.txt"} : "/gametdb-names-" + site + ".txt");
}

// What a game is known by in ids.txt and in the covers kept: its title id, or a plugin's game's plugin and file (it has no
// title id), as "plugin/<plugin>/<file>".
std::string KeyOf(const Flow::Game& game) {
    if (!game.id.empty() || game.form != Flow::Game::Form::Plugin) {
        return game.id;
    }
    std::string key = "plugin/" + game.plugin + "/" + game.file;
    for (char& c : key) {
        if (c == '=' || c == '\r' || c == '\n' || c == '#') {
            c = '_';
        }
    }
    return key;
}
std::string IdsFile() {
    return std::string{Flow::kCovers} + "/ids.txt";
}

std::string Upper(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - 'a' + 'A');
        }
    }
    return s;
}

void SetStatus(std::string text) {
    std::lock_guard lock{g_status_mutex};
    g_status = std::move(text);
}

void ReadCodes() {
    if (!g_codes_read) {
        g_codes_read = true;
        g_codes = Flow::ReadSettings(IdsFile());
    }
}

/// The names a game's cover may have, the likeliest first.
std::vector<std::string> NamesFor(const Flow::Game& game) {
    std::vector<std::string> names;
    if (const std::string code = CodeFor(game); !code.empty()) {
        names.push_back(code);
    }
    if (!game.id.empty()) {
        names.push_back(game.id);
        names.push_back(Upper(game.id));
    }
    if (!game.cover_code.empty() && std::find(names.begin(), names.end(), game.cover_code) == names.end()) {
        names.push_back(game.cover_code); // (a plugin's game's own code, when one was typed over it)
    }
    return names;
}

/// The file of a game's cover as a path of the card, and whether it is a whole wrap.
bool LookForFile(const Flow::Game& game, std::string& path, bool& wrap) {
    for (const bool full : {true, false}) {
        for (const std::string& name : NamesFor(game)) {
            for (const char* extension : {".jpg", ".png", ".jpeg"}) {
                const std::string candidate = std::string{Flow::kCovers} + (full ? "/full/" : "/") + name + extension;
                if (Flow::Exists(candidate)) {
                    path = candidate;
                    wrap = full;
                    return true;
                }
            }
        }
    }
    return false;
}
bool FindFile(const Flow::Game& game, std::string& path, bool& wrap) {
    const std::string key = KeyOf(game) + "|" + game.cover_code;
    {
        std::lock_guard lock{g_found_mutex};
        if (const auto it = g_found.find(key); it != g_found.end()) {
            path = it->second.first;
            wrap = it->second.second;
            return !path.empty();
        }
    }
    path.clear();
    wrap = false;
    const bool found = LookForFile(game, path, wrap);
    std::lock_guard lock{g_found_mutex};
    g_found[key] = {found ? path : std::string{}, wrap};
    return found;
}
void ForgetFound() {
    std::lock_guard lock{g_found_mutex};
    g_found.clear();
}

/// GameTDB files its art by region; the last letter of the code says which to try first, unless Settings chose one.
std::vector<std::string> RegionsFor(const std::string& code) {
    std::vector<std::string> out;
    if (code.size() == 6) {
        // (a Wii or GameCube disc's, RMCE01: its fourth letter is its region, the two after it its publisher. GameTDB keeps
        // a European one's art under its language, else under EN)
        switch (code[3]) {
        case 'J':
            out = {"JA", "US", "EN"};
            break;
        case 'K':
        case 'Q':
        case 'T':
            out = {"KO", "US", "EN"};
            break;
        case 'D':
            out = {"DE", "EN", "US"};
            break;
        case 'F':
            out = {"FR", "EN", "US"};
            break;
        case 'S':
            out = {"ES", "EN", "US"};
            break;
        case 'I':
            out = {"IT", "EN", "US"};
            break;
        case 'H':
            out = {"NL", "EN", "US"};
            break;
        case 'U':
            out = {"AU", "EN", "US"};
            break;
        case 'P':
        case 'X':
        case 'Y':
        case 'Z':
        case 'L':
        case 'M':
            out = {"EN", "US", "JA"};
            break;
        default:
            out = {"US", "EN", "JA"};
            break;
        }
        if (g_job.region != "auto" && !g_job.region.empty()) {
            out.erase(std::remove(out.begin(), out.end(), g_job.region), out.end());
            out.insert(out.begin(), g_job.region);
        }
        return out;
    }
    switch (code.empty() ? ' ' : code.back()) {
    case 'J':
        out = {"JA", "US", "EN"};
        break;
    case 'P':
    case 'X':
    case 'Y':
    case 'Z':
    case 'D':
    case 'F':
    case 'S':
    case 'I':
        out = {"EN", "US", "JA"};
        break;
    case 'K':
        out = {"KO", "US", "EN"};
        break;
    default:
        out = {"US", "EN", "JA"};
        break;
    }
    if (g_job.region != "auto" && !g_job.region.empty()) {
        out.erase(std::remove(out.begin(), out.end(), g_job.region), out.end());
        out.insert(out.begin(), g_job.region);
    }
    return out;
}

struct Request {
    std::vector<std::string> codes; // (one, or those of its name in GameTDB's list, the likeliest first; empty: to be looked up)
    std::string site;               // (GameTDB's site for it: "switch", or a plugin's, "wii")
    std::string id;                 // (what it is known by, KeyOf: tied to the code found, in ids.txt)
    std::string name;               // (its name, to look its code up by)
    bool force{};
    bool looked_up{};               // (its code was found by its name: kept in ids.txt once its cover is found)
    bool cover{true};               // (false: it has its cover; only its background is wanted)
    std::string background;         // (the name of its background in the styles' folders; empty: none wanted)
};

std::vector<std::string> g_background_folders;
std::mutex g_background_mutex;

/// A name the card takes: none of FAT's forbidden characters.
std::string SafeName(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (static_cast<unsigned char>(c) < 0x20 || std::strchr("\\/:*?\"<>|", c) != nullptr) {
            continue;
        }
        out += c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
        out.pop_back();
    }
    return out;
}

std::vector<std::string> BackgroundFolders() {
    std::lock_guard lock{g_background_mutex};
    return g_background_folders.empty() ? std::vector<std::string>{"/nx2-flow/backgrounds"} : g_background_folders;
}

/// Whether a style would find a background of the game's (style.cpp's GamePicture): <folder>/<name>/ with a picture, or
/// <folder>/<name>.jpg and the like.
bool HasBackground(const std::string& name) {
    for (const std::string& folder : BackgroundFolders()) {
        std::vector<std::string> files;
        Flow::ListFolders(folder + "/" + name, &files);
        for (const std::string& f : files) {
            const std::size_t dot = f.rfind('.');
            std::string ext = dot == std::string::npos ? std::string{} : f.substr(dot);
            for (char& ch : ext) {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            if (ext == ".jpg" || ext == ".png" || ext == ".jpeg" || ext == ".gif") {
                return true;
            }
        }
        for (const char* ext : {".jpg", ".png", ".gif", ".jpeg"}) {
            if (Flow::Exists(folder + "/" + name + ext)) {
                return true;
            }
        }
    }
    return false;
}

std::string UrlEncode(const std::string& s) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
    }
    return out;
}

/// The value of the first "key": in a piece of JSON, from `from` on: a number or a string (its \/ undone). Empty: none.
std::string JsonValue(const std::string& json, const std::string& key, std::size_t from = 0) {
    if (from == std::string::npos) {
        return {};
    }
    const std::size_t at = json.find("\"" + key + "\":", from);
    if (at == std::string::npos) {
        return {};
    }
    std::size_t i = at + key.size() + 3;
    while (i < json.size() && json[i] == ' ') {
        ++i;
    }
    std::string out;
    if (i < json.size() && json[i] == '"') {
        for (++i; i < json.size() && json[i] != '"'; ++i) {
            if (json[i] == '\\' && i + 1 < json.size()) {
                ++i;
            }
            out += json[i];
        }
    } else {
        while (i < json.size() && (std::isdigit(static_cast<unsigned char>(json[i])) || json[i] == '-')) {
            out += json[i++];
        }
    }
    return out;
}

std::string ReadText(const std::string& path) {
    std::string text;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        char block[4096];
        std::size_t n;
        while ((n = std::fread(block, 1, sizeof block, f)) > 0) {
            text.append(block, n);
        }
        std::fclose(f);
    }
    return text;
}

/// One of SteamGridDB's answers (JSON), with the key; empty when there was none.
std::string AskSgdb(const std::string& path, const std::string& key, std::string& error) {
    const std::string to = Flow::OnCard(std::string{Flow::kCovers} + "/sgdb.json");
    std::string text;
    if (Platform::Download("https://www.steamgriddb.com/api/v2" + path, to, error, "Authorization: Bearer " + key + "\r\n")) {
        text = ReadText(to);
    }
    std::remove(to.c_str());
    return text;
}

/// A game's background from SteamGridDB, by its name, into /nx2-flow/backgrounds (where the built-in layouts look; a layout's
/// own folder is only looked in, as it may be a .zip's or replaced with it). True when one came.
bool FetchBackground(const Request& r, int quality, std::string& error) {
    const std::string key = g_job.sgdb_key;
    const std::string found = AskSgdb("/search/autocomplete/" + UrlEncode(r.name), key, error);
    if (found.find("\"success\":true") == std::string::npos) {
        if (error.empty()) {
            error = "SteamGridDB didn't answer (is the key right?)";
        }
        return false;
    }
    const std::string id = JsonValue(found, "id", found.find("\"data\""));
    if (id.empty()) {
        return false;
    }
    // (the size asked first by the quality, then any; pictures only, not moving ones, which the menu can't show)
    const std::vector<std::string> sizes = quality >= 2 ? std::vector<std::string>{"3840x1240", "1920x620", ""}
                                                        : std::vector<std::string>{"1920x620", "1600x650", ""};
    for (const std::string& size : sizes) {
        const std::string list = AskSgdb("/heroes/game/" + id + "?types=static&nsfw=false&humor=false&mimes=image/jpeg,image/png" +
                                             (size.empty() ? std::string{} : "&dimensions=" + size),
                                         key, error);
        const std::size_t data = list.find("\"data\"");
        const std::string url = JsonValue(list, "url", data);
        if (url.empty()) {
            continue;
        }
        const std::string hero = JsonValue(list, "id", data);
        const std::string ext = url.size() > 4 && url.substr(url.size() - 4) == ".png" ? ".png" : ".jpg";
        const std::string folder = std::string{"/nx2-flow/backgrounds/"} + r.background;
        Flow::MakeFolders(folder);
        const std::string path = folder + "/sgdb-" + hero + ext;
        if (Platform::Download(url, Flow::OnCard(path), error)) {
            return true;
        }
    }
    return false;
}

std::vector<unsigned char> ReadAll(const std::string& path) {
    std::vector<unsigned char> out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        std::fseek(f, 0, SEEK_END);
        const long size = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (size > 0 && size < (64l << 20)) {
            out.resize(static_cast<std::size_t>(size));
            if (std::fread(out.data(), 1, out.size(), f) != out.size()) {
                out.clear();
            }
        }
        std::fclose(f);
    }
    return out;
}

std::uint32_t Le32(const unsigned char* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint16_t Le16(const unsigned char* p) {
    return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}

/// The first file of a zip (GameTDB's list has one), inflated; empty when it isn't one this reads.
std::string Unzip(const std::vector<unsigned char>& zip) {
    // (by its central directory: the sizes in a file's own header may be left out, given after its data)
    if (zip.size() < 22) {
        return {};
    }
    std::size_t end = std::string::npos;
    for (std::size_t at = zip.size() - 22 + 1; at-- > 0 && zip.size() - at < 0x10000 + 22;) {
        if (Le32(zip.data() + at) == 0x06054b50) {
            end = at;
            break;
        }
    }
    if (end == std::string::npos) {
        return {};
    }
    const std::uint32_t dir_at = Le32(zip.data() + end + 16);
    if (dir_at + 46 > zip.size() || Le32(zip.data() + dir_at) != 0x02014b50) {
        return {};
    }
    const unsigned char* d = zip.data() + dir_at;
    const std::uint16_t method = Le16(d + 10);
    const std::uint32_t packed = Le32(d + 20), size = Le32(d + 24), local = Le32(d + 42);
    if (local + 30 > zip.size() || Le32(zip.data() + local) != 0x04034b50) {
        return {};
    }
    const std::size_t data = local + 30 + Le16(zip.data() + local + 26) + Le16(zip.data() + local + 28);
    if (data + packed > zip.size()) {
        return {};
    }
    if (method == 0) {
        return std::string(reinterpret_cast<const char*>(zip.data() + data), packed);
    }
    if (method != 8) {
        return {};
    }
    int out_size = 0;
    char* out = stbi_zlib_decode_malloc_guesssize_headerflag(reinterpret_cast<const char*>(zip.data() + data), static_cast<int>(packed),
                                                             static_cast<int>(std::min<std::uint32_t>(size ? size : packed * 6, 256u << 20)),
                                                             &out_size, 0);
    if (!out) {
        return {};
    }
    std::string text(out, static_cast<std::size_t>(out_size));
    std::free(out);
    return text;
}

/// GameTDB's list read again from the site, into the names file. False, with `error`, when it couldn't be.
bool FetchNames(const std::string& site, std::string& error) {
    const std::string zip_at = std::string{Flow::kCovers} + "/" + site + "tdb.zip";
    SetStatus("Downloading GameTDB's list of games (" + site + ")...");
    if (!Platform::Download(NamesList(site), Flow::OnCard(zip_at), error)) {
        if (error.empty()) {
            error = "GameTDB's list couldn't be downloaded";
        }
        return false;
    }
    SetStatus("Reading GameTDB's list of games...");
    const std::string xml = Unzip(ReadAll(Flow::OnCard(zip_at)));
    std::remove(Flow::OnCard(zip_at).c_str());
    if (xml.empty()) {
        error = "what GameTDB sent isn't its list of games";
        return false;
    }
    if (NamesFromXml(xml, NamesFile(site)) <= 0) {
        error = "no game in GameTDB's list";
        return false;
    }
    return true;
}

void DownloadThread(std::vector<Request> requests) {
    Flow::MakeFolders(std::string{Flow::kCovers} + "/full");
    struct Kind {
        const char* folder; // On GameTDB.
        bool wrap;
    };
    // The whole wrap if GameTDB has it, the front otherwise (or the front alone, when Settings say so).
    // (the size Settings say first, then the smaller ones: the Wii's has no medium; GameTDB's names for them: cover, coverM,
    // coverHQ, and coverfull...)
    static const char* const kFull[] = {"coverfull", "coverfullM", "coverfullHQ"};
    static const char* const kFront[] = {"cover", "coverM", "coverHQ"};
    const int quality = std::clamp(g_job.quality, 0, 2);
    std::vector<Kind> kinds;
    if (!g_job.front_only) {
        for (int q = quality; q >= 0; --q) {
            kinds.push_back({kFull[q], true});
        }
    }
    for (int q = quality; q >= 0; --q) {
        kinds.push_back({kFront[q], false});
    }
    int fetched = 0, missing = 0, named = 0, unknown = 0, backgrounds = 0, covers_asked = 0;
    const bool want_backgrounds = g_job.backgrounds && !g_job.sgdb_key.empty();
    std::string last_error;
    // (the names looked up: each site's GameTDB list fetched once, when one is needed and it isn't on the card, or it is forced)
    std::unordered_map<std::string, bool> names_ready, names_tried;
    for (std::size_t k = 0; k < requests.size() && !g_cancel; ++k) {
        Request& r = requests[k];
        const std::string site = r.site.empty() ? std::string{"switch"} : r.site;
        // (its background, with its cover or alone: SteamGridDB's, by its name)
        const auto background = [&] {
            if (!want_backgrounds || r.background.empty() || r.name.empty() || g_cancel || (!r.force && HasBackground(r.background))) {
                return;
            }
            SetStatus("Downloading backgrounds: " + std::to_string(k + 1) + " of " + std::to_string(requests.size()) + " (" + r.name + ")");
            std::string error;
            if (FetchBackground(r, quality, error)) {
                ++backgrounds;
            } else if (!error.empty()) {
                last_error = error;
            }
        };
        if (!r.cover) {
            background();
            continue;
        }
        ++covers_asked;
        if (r.codes.empty()) {
            if (names_ready.find(site) == names_ready.end()) {
                names_ready[site] = Flow::Exists(NamesFile(site));
            }
            if ((!names_ready[site] || r.force) && !names_tried[site]) {
                names_tried[site] = true;
                std::string error;
                names_ready[site] = FetchNames(site, error) || names_ready[site];
                if (!error.empty()) {
                    last_error = error;
                }
            }
            if (names_ready[site]) {
                r.codes = CodesNamed(NamesFile(site), r.name);
                r.looked_up = !r.codes.empty();
            }
            if (r.codes.empty()) {
                ++unknown;
                background();
                continue;
            }
        }
        // (the Switch's and the 3DS's art is JPEG; the Wii's (and GameCube's) PNG. A site the menu doesn't know of, one a
        // plugin names (covers = <site>): its pictures are looked for as both, the likelier first)
        const bool jpeg = site == "switch" || site == "3ds";
        const std::vector<std::string> exts = jpeg ? std::vector<std::string>{".jpg", ".png"} : std::vector<std::string>{".png", ".jpg"};
        SetStatus("Downloading covers: " + std::to_string(k + 1) + " of " + std::to_string(requests.size()) + " (" +
                  (r.name.empty() ? r.codes[0] : r.name) + ")");
        bool got = false;
        for (const std::string& code : r.codes) {
            for (const Kind& kind : kinds) {
                for (const std::string& region : RegionsFor(code)) {
                    for (const std::string& ext : exts) {
                        if (g_cancel) {
                            break;
                        }
                        // (plainly: the site gives its pictures that way too, and the console then needs no secure connection)
                        const std::string url = "http://art.gametdb.com/" + site + "/" + kind.folder + "/" + region + "/" + code + ext;
                        const std::string path = std::string{Flow::kCovers} + (kind.wrap ? "/full/" : "/") + code + ext;
                        // (into a file of its own first: a cover there stays until a new one is whole)
                        const std::string part = path + ".part";
                        std::string error;
                        if (Platform::Download(url, Flow::OnCard(part), error)) {
                            std::remove(Flow::OnCard(path).c_str());
                            std::rename(Flow::OnCard(part).c_str(), Flow::OnCard(path).c_str());
                            // (the files of it from before, of the other kind or the other ending, would be found first or shown
                            // instead)
                            for (const bool full : {true, false}) {
                                for (const char* other_ext : {".jpg", ".png", ".jpeg"}) {
                                    const std::string other = std::string{Flow::kCovers} + (full ? "/full/" : "/") + code + other_ext;
                                    if (other != path && (r.force || full == kind.wrap)) {
                                        std::remove(Flow::OnCard(other).c_str());
                                    }
                                }
                            }
                            got = true;
                            break;
                        }
                        std::remove(Flow::OnCard(part).c_str());
                        if (!error.empty()) {
                            last_error = error;
                        }
                    }
                    if (got) {
                        break;
                    }
                }
                if (got) {
                    break;
                }
            }
            if (got) {
                if (!r.id.empty() && (site == "switch" || r.looked_up)) {
                    // (the code it was found under: tied to the game, so that its cover is found by it from now on)
                    std::lock_guard lock{g_codes_mutex};
                    Flow::Settings ids = Flow::ReadSettings(IdsFile());
                    if (ids[r.id] != code) {
                        ids[r.id] = code;
                        Flow::WriteSettings(IdsFile(), ids);
                        ++named;
                    }
                }
                break;
            }
        }
        got ? ++fetched : ++missing;
        background();
    }
    // (in sentences, each starting with a capital letter: the menu's language takes a text sentence by sentence, lang/README.md)
    std::string summary = "Covers downloaded: " + std::to_string(fetched) + ".";
    if (backgrounds != 0) {
        summary += " Backgrounds downloaded: " + std::to_string(backgrounds) + ".";
    }
    if (missing != 0) {
        summary += " Not on GameTDB: " + std::to_string(missing) + ".";
    }
    if (unknown != 0) {
        summary += " Not found by name: " + std::to_string(unknown) + " (Game settings, Covers: its GameTDB code).";
    }
    if (fetched == 0 && backgrounds == 0 && !last_error.empty()) {
        std::string error = last_error;
        error[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(error[0])));
        summary += " " + error + ".";
    } else if (covers_asked == 0 && backgrounds == 0 && last_error.empty()) {
        summary = "Every game has its cover and its background";
    }
    SetStatus(summary);
    if (fetched != 0 || named != 0 || backgrounds != 0) {
        ForgetFound();
        g_changed = true;
    }
    g_downloading = false;
}

std::string Unescape(std::string s) {
    static const std::pair<const char*, const char*> kEntities[] = {{"&amp;", "&"}, {"&apos;", "'"}, {"&quot;", "\""}, {"&lt;", "<"}, {"&gt;", ">"}};
    for (const auto& [from, to] : kEntities) {
        for (std::size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + std::strlen(to))) {
            s.replace(at, std::strlen(from), to);
        }
    }
    return s;
}

} // namespace

void SetOptions(const Options& options) {
    g_options = options;
}
void SetBackgroundFolders(const std::vector<std::string>& folders) {
    std::lock_guard lock{g_background_mutex};
    g_background_folders = folders;
}
const Options& GetOptions() {
    return g_options;
}
const std::vector<std::string>& Regions() {
    static const std::vector<std::string> kRegions = {"auto", "US", "EN", "JA", "KO", "FR", "DE", "ES", "IT", "NL", "PT", "RU", "AU", "ZH"};
    return kRegions;
}

std::string NameKey(const std::string& name) {
    std::string out;
    for (const unsigned char c : Unescape(name)) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) {
            out += static_cast<char>(c);
        } else if (c >= 'A' && c <= 'Z') {
            out += static_cast<char>(c - 'A' + 'a');
        }
    }
    return out;
}

int NamesFromXml(const std::string& xml, const std::string& to_card_path) {
    std::string out;
    int count = 0;
    for (std::size_t at = xml.find("<game"); at != std::string::npos; at = xml.find("<game", at + 5)) {
        const std::size_t end = xml.find("</game>", at);
        if (end == std::string::npos) {
            break;
        }
        const std::string game = xml.substr(at, end - at);
        const std::size_t id_at = game.find("<id>");
        const std::size_t id_end = id_at == std::string::npos ? id_at : game.find("</id>", id_at);
        if (id_end == std::string::npos) {
            continue;
        }
        const std::string code = game.substr(id_at + 4, id_end - id_at - 4);
        if (code.empty() || code.size() > 16 || code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos) {
            continue;
        }
        // (every name it has, each language's, and the name it is filed under)
        std::vector<std::string> keys;
        const std::size_t named = game.find("name=\"");
        if (named != std::string::npos && named < game.find('>')) {
            keys.push_back(NameKey(game.substr(named + 6, game.find('"', named + 6) - named - 6)));
        }
        for (std::size_t t = game.find("<title>"); t != std::string::npos; t = game.find("<title>", t + 7)) {
            const std::size_t t_end = game.find("</title>", t);
            if (t_end == std::string::npos) {
                break;
            }
            keys.push_back(NameKey(game.substr(t + 7, t_end - t - 7)));
        }
        std::sort(keys.begin(), keys.end());
        keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
        for (const std::string& key : keys) {
            if (!key.empty()) {
                out += code + "\t" + key + "\n";
            }
        }
        ++count;
        at = end;
    }
    if (count == 0) {
        return 0;
    }
    Flow::MakeFolders(Flow::kCovers);
    std::FILE* f = std::fopen(Flow::OnCard(to_card_path).c_str(), "wb");
    if (!f) {
        return 0;
    }
    const bool written = std::fwrite(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return written ? count : 0;
}

std::vector<std::string> CodesNamed(const std::string& names_card_path, const std::string& name) {
    const std::string key = NameKey(name);
    std::vector<std::string> codes;
    if (key.empty()) {
        return codes;
    }
    std::FILE* f = std::fopen(Flow::OnCard(names_card_path).c_str(), "rb");
    if (!f) {
        return codes;
    }
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        char* tab = std::strchr(line, '\t');
        if (!tab) {
            continue;
        }
        *tab = '\0';
        std::string rest = tab + 1;
        while (!rest.empty() && (rest.back() == '\n' || rest.back() == '\r')) {
            rest.pop_back();
        }
        if (rest == key && std::find(codes.begin(), codes.end(), line) == codes.end()) {
            codes.push_back(line);
        }
    }
    std::fclose(f);
    // (of several, a code for every region first: its last letter A; then the region chosen's, as its letter says it)
    std::stable_sort(codes.begin(), codes.end(), [](const std::string& a, const std::string& b) {
        const auto rank = [](const std::string& c) {
            const char last = c.empty() ? ' ' : c.back();
            return last == 'A' ? 0 : last == 'E' ? 1 : last == 'P' ? 2 : 3;
        };
        return rank(a) < rank(b);
    });
    return codes;
}

std::string CodeFor(const Flow::Game& game) {
    // (one typed for it, or found by its name, first: over a plugin's game's own too, which may be another region's or wrong)
    const std::string id = KeyOf(game);
    if (!id.empty()) {
        std::lock_guard lock{g_codes_mutex};
        ReadCodes();
        for (const std::string& key : {id, Upper(id)}) {
            if (const auto it = g_codes.find(key); it != g_codes.end() && !it->second.empty()) {
                return it->second;
            }
        }
    }
    return game.cover_code; // (a plugin's game: its own file said it; else none)
}

bool SetCode(const Flow::Game& game, const std::string& code) {
    const std::string id = KeyOf(game);
    if (id.empty()) {
        return false;
    }
    std::lock_guard lock{g_codes_mutex};
    Flow::Settings ids = Flow::ReadSettings(IdsFile());
    ids.erase(Upper(id));
    if (code.empty()) {
        ids.erase(id);
    } else {
        ids[id] = Upper(code);
    }
    Flow::MakeFolders(Flow::kCovers);
    const bool ok = Flow::WriteSettings(IdsFile(), ids);
    g_codes = ids;
    g_codes_read = true;
    g_cache.erase(id);
    ForgetFound();
    return ok;
}

bool HasFile(const Flow::Game& game) {
    std::string path;
    bool wrap = false;
    return FindFile(game, path, wrap);
}

std::string FileOf(const Flow::Game& game, bool& wrap) {
    std::string path;
    wrap = false;
    return FindFile(game, path, wrap) ? path : std::string{};
}

std::shared_ptr<const Art> Get(const Flow::Game& game, int& budget) {
    // (a plugin's game has no title id: its plugin and file are its key)
    const std::string key = KeyOf(game);
    if (key.empty()) {
        return nullptr;
    }
    if (const auto it = g_cache.find(key); it != g_cache.end()) {
        return it->second;
    }
    if (budget <= 0) {
        return nullptr;
    }
    std::string path;
    bool wrap = false;
    std::shared_ptr<Art> art;
    if (FindFile(game, path, wrap)) {
        --budget;
        art = std::make_shared<Art>();
        art->full_wrap = wrap;
        // (a case on the shelf is some 400 pixels tall at its nearest: twice that is plenty)
        // (larger with the large pictures, a Switch 2's: a case brought forward is some 520 pixels tall)
        const bool large = g_options.quality >= 2;
        if (!Images::LoadFile(Flow::OnCard(path), art->image, wrap ? (large ? 1700 : 1100) : (large ? 800 : 640))) {
            art.reset();
        }
    }
    g_cache[key] = art;
    return art;
}

void EnsureFolders() {
    Flow::MakeFolders(std::string{Flow::kCovers} + "/full");
    const std::string note = std::string{Flow::kCovers} + "/readme.txt";
    if (Flow::Exists(note)) {
        return;
    }
    if (std::FILE* f = std::fopen(Flow::OnCard(note).c_str(), "wb")) {
        std::fputs("Cover artwork for the games on the shelf.\n\n"
                   "  full/<ID>.jpg or .png   the whole wrap: back, spine and front.\n"
                   "  <ID>.jpg or .png        the front only.\n\n"
                   "<ID> is the game's title id (16 hex digits; the name of its folder beside this one),\n"
                   "or the code GameTDB files the game under. A game has the title id and not that\n"
                   "code: ids.txt ties them, one line a game:\n\n"
                   "  <title id>=<GameTDB code>\n"
                   "  plugin/<plugin>/<file>=<GameTDB code>   (a plugin's game: it has no title id)\n\n"
                   "The menu downloads covers when the console has internet access (Settings, Covers),\n"
                   "from art.gametdb.com/switch/coverfull/<region>/<code>.jpg and .../cover/... A game\n"
                   "with no line in ids.txt is looked up by its name in GameTDB's own list of games\n"
                   "(kept here as gametdb-names.txt; a plugin's games in their site's, gametdb-names-3ds.txt,\n"
                   "gametdb-names-wii.txt...), and the code found is written in ids.txt. A game's\n"
                   "own settings (Covers) can give its code by hand. A game with no cover shows its icon.\n",
                   f);
        std::fclose(f);
    }
}

void Reset() {
    ForgetFound();
    std::lock_guard lock{g_codes_mutex};
    g_cache.clear();
    g_codes.clear();
    g_codes_read = false;
}

bool StartDownload(const std::vector<Flow::Game>& games, bool force) {
    if (g_downloading) {
        return false;
    }
    if (!Platform::HasNetwork()) {
        SetStatus("No internet connection (or fetch covers on PC with tools/fetch_covers.py)");
        return false;
    }
    std::vector<Request> requests;
    int unknown = 0;
    const bool want_backgrounds = g_options.backgrounds && !g_options.sgdb_key.empty();
    // (its background's name in the styles' folders: its title id, else its name as the card takes it)
    const auto background_of = [&](const Flow::Game& game) {
        return !want_backgrounds ? std::string{} : !game.id.empty() ? game.id : SafeName(game.title);
    };
    // (one with its cover already: only its background, when it has none: looked at by the download's thread, not here, as
    // the card read for every game kept the screen still for seconds)
    const auto background_only = [&](const Flow::Game& game) {
        const std::string name = background_of(game);
        if (!name.empty() && !game.title.empty()) {
            Request r;
            r.name = game.own_title.empty() ? game.title : game.own_title;
            r.cover = false;
            r.background = name;
            requests.push_back(std::move(r));
        }
    };
    for (const Flow::Game& game : games) {
        if (game.form == Flow::Game::Form::Plugin) {
            // (a plugin's game: only when its plugin says where GameTDB has its art (covers =); by the code its file told,
            // one typed for it, or its name in that site's list)
            if (game.cover_site.empty()) {
                continue;
            }
            if (!force && HasFile(game)) {
                background_only(game);
                continue;
            }
            const std::string code = CodeFor(game);
            if (!code.empty()) {
                requests.push_back({{code}, game.cover_site, KeyOf(game), game.title, force});
            } else if (g_options.match_names && !game.title.empty()) {
                requests.push_back({{}, game.cover_site, KeyOf(game), game.title, force});
            } else {
                ++unknown;
                background_only(game);
                continue;
            }
            requests.back().background = background_of(game);
            continue;
        }
        if (game.id.empty()) {
            continue;
        }
        if (!force && HasFile(game)) {
            background_only(game);
            continue;
        }
        const std::string code = CodeFor(game);
        if (!code.empty()) {
            requests.push_back({{code}, {}, game.id, game.own_title.empty() ? game.title : game.own_title, force});
        } else if (g_options.match_names && !game.title.empty()) {
            requests.push_back({{}, {}, game.id, game.own_title.empty() ? game.title : game.own_title, force});
        } else {
            ++unknown;
            background_only(game);
            continue;
        }
        requests.back().background = background_of(game);
    }
    if (requests.empty()) {
        SetStatus(unknown ? std::to_string(unknown) + (unknown == 1 ? " game has" : " games have") +
                                " no GameTDB code (Game settings, Covers; or Settings, Covers: Find by name)"
                          : "Every game has its cover");
        return false;
    }
    if (g_thread.joinable()) {
        g_thread.join(); // (the last one's: it has ended, g_downloading said so)
    }
    g_job = g_options; // (no thread reads it now)
    g_cancel = false;
    g_downloading = true;
    g_thread = std::thread{DownloadThread, std::move(requests)};
    return true;
}

void Stop() {
    g_cancel = true;
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

bool Downloading() {
    return g_downloading;
}

std::string Status() {
    std::lock_guard lock{g_status_mutex};
    return g_status;
}

bool TakeChanged() {
    return g_changed.exchange(false);
}

} // namespace Covers
