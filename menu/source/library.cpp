// SPDX-License-Identifier: GPL-2.0-or-later

#include "library.h"

#include <algorithm>
#include <functional>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <utility>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "images.h"
#include "nup.h"

namespace Flow {
namespace {

std::string g_root = "sdmc:";

std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return s;
}

std::string Trim(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) {
        s.pop_back();
    }
    std::size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) {
        ++a;
    }
    return s.substr(a);
}

std::vector<std::string> Split(const std::string& line, char by) {
    std::vector<std::string> out;
    std::size_t at = 0;
    for (;;) {
        const std::size_t next = line.find(by, at);
        out.push_back(line.substr(at, next == std::string::npos ? next : next - at));
        if (next == std::string::npos) {
            break;
        }
        at = next + 1;
    }
    return out;
}

/// A line's text with nothing in it that would end the line or a field.
std::string Flat(std::string s) {
    for (char& c : s) {
        if (c == '\t' || c == '\n' || c == '\r') {
            c = ' ';
        }
    }
    return s;
}

/// Why a file whose name has characters outside plain ASCII couldn't be opened: the console's card has been
/// seen to refuse such names (it still lists them). Added to the error, so the game says what to do.
std::string WithAsciiHint(std::string error, const std::string& path) {
    if (error.empty() || error.find("characters outside plain ASCII") != std::string::npos) {
        return error;
    }
    for (const char c : path) {
        if (static_cast<unsigned char>(c) >= 0x80) {
            error += " (its name has characters outside plain ASCII, which the console's card can refuse: rename it on a "
                     "computer in plain ASCII, without accents or long dashes)";
            break;
        }
    }
    return error;
}

std::string Hex16(std::uint64_t v) {
    char text[20];
    std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(v));
    return text;
}

} // namespace

const std::string& CardRoot() {
    return g_root;
}

void SetCardRoot(std::string root) {
    g_root = std::move(root);
}

std::string OnCard(const std::string& card_path) {
    return g_root + card_path;
}

bool Exists(const std::string& card_path) {
    struct stat st;
    return stat(OnCard(card_path).c_str(), &st) == 0;
}

bool IsFolder(const std::string& card_path) {
    struct stat st;
    return stat(OnCard(card_path.empty() ? "/" : card_path).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

void MakeFolders(const std::string& card_path) {
    for (std::size_t at = 1; at <= card_path.size(); ++at) {
        if (at == card_path.size() || card_path[at] == '/') {
            mkdir(OnCard(card_path.substr(0, at)).c_str(), 0777);
        }
    }
}

std::vector<std::string> ListFolders(const std::string& card_path, std::vector<std::string>* files) {
    std::vector<std::string> folders;
    const std::string base = OnCard(card_path.empty() ? "/" : card_path);
    DIR* dir = opendir(base.c_str());
    if (!dir) {
        return folders;
    }
    while (const dirent* e = readdir(dir)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        struct stat st;
        const std::string full = base + (base.back() == '/' ? "" : "/") + name;
        if (stat(full.c_str(), &st) != 0) {
            // (the console's card has been seen to refuse a name with characters outside ASCII: the folder
            // still lists it. Keep it — if it opens, its game works; if not, the library says so in place of
            // leaving it out)
            if (DIR* sub = opendir(full.c_str())) {
                closedir(sub);
                folders.push_back(name);
            } else if (files) {
                files->push_back(name);
            }
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            folders.push_back(name);
        } else if (files) {
            files->push_back(name);
        }
    }
    closedir(dir);
    const auto by_name = [](const std::string& a, const std::string& b) { return Lower(a) < Lower(b); };
    std::sort(folders.begin(), folders.end(), by_name);
    if (files) {
        std::sort(files->begin(), files->end(), by_name);
    }
    return folders;
}

Settings ReadSettings(const std::string& card_path) {
    Settings out;
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return out;
    }
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        const std::string text = Trim(line);
        const std::size_t eq = text.find('=');
        if (text.empty() || text[0] == '#' || eq == std::string::npos) {
            continue;
        }
        out[Trim(text.substr(0, eq))] = Trim(text.substr(eq + 1));
    }
    std::fclose(f);
    return out;
}

std::vector<std::string> SettingsOrder(const std::string& card_path) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return out;
    }
    char line[1024];
    while (std::fgets(line, sizeof line, f)) {
        const std::string text = Trim(line);
        const std::size_t eq = text.find('=');
        if (text.empty() || text[0] == '#' || eq == std::string::npos) {
            continue;
        }
        if (std::string key = Trim(text.substr(0, eq)); seen.insert(key).second) {
            out.push_back(std::move(key));
        }
    }
    std::fclose(f);
    return out;
}

bool WriteSettings(const std::string& card_path, const Settings& values) {
    const std::size_t slash = card_path.rfind('/');
    if (slash != std::string::npos && slash > 0) {
        MakeFolders(card_path.substr(0, slash));
    }
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "wb");
    if (!f) {
        return false;
    }
    for (const auto& [key, value] : values) {
        if (!value.empty()) {
            std::fprintf(f, "%s=%s\n", key.c_str(), value.c_str());
        }
    }
    return std::fclose(f) == 0;
}

std::string HumanSize(std::uint64_t bytes) {
    char text[32];
    if (bytes >= (1ull << 30)) {
        std::snprintf(text, sizeof text, "%.1f GB", static_cast<double>(bytes) / (1ull << 30));
    } else if (bytes >= (1ull << 20)) {
        std::snprintf(text, sizeof text, "%u MB", static_cast<unsigned>(bytes >> 20));
    } else {
        std::snprintf(text, sizeof text, "%u KB", static_cast<unsigned>((bytes + 1023) >> 10));
    }
    return text;
}

bool NewerUpdate(const std::string& had, const std::string& other) {
    // (the version in the name, "[v131072]" or "v131072" set apart, as a number: as text "v131072" comes before "v65536")
    auto version = [](const std::string& path) -> long long {
        for (std::size_t at = path.size(); at-- > path.rfind('/') + 1;) {
            if ((path[at] == 'v' || path[at] == 'V') && at + 1 < path.size() && std::isdigit(static_cast<unsigned char>(path[at + 1])) &&
                (at == 0 || !std::isalnum(static_cast<unsigned char>(path[at - 1])))) {
                return std::strtoll(path.c_str() + at + 1, nullptr, 10);
            }
        }
        return -1;
    };
    if (had.empty()) {
        return true;
    }
    const long long a = version(had), b = version(other);
    return a >= 0 && b >= 0 && a != b ? b > a : had < other;
}

namespace {

// How far below the games folder a game is looked for: a folder of games in it, a folder in
// that one. Not further: the folder chosen may be a large part of the card.
constexpr int kDeepest = 3;

/// A container as it was found, with nothing of it read yet.
struct Find {
    Nup::Found found;
    std::string own_folder; // The folder that was listed as this game, as a path of the card.
};

/// A game that isn't a NUP container: a game folder, or an NSP file (a path of the card), whole or in parts ("Game.nsp.001").
struct Other {
    std::string path;
    bool folder{};
    std::vector<Nup::Part> parts; // (in parts: them, as the C library takes them; empty for a whole file)
    bool parts_folder{};          // (path is the folder that holds them, "Game.nsp/00", "Game.nsp/01")
    bool update_only{};           // (an unpacked update's folder that isn't a whole game by itself)
};

bool EndsWith(const std::string& name, const char* end) {
    const std::size_t n = std::strlen(end);
    return name.size() > n && Lower(name.substr(name.size() - n)) == end;
}

Game ReadFolderGame(const std::string& card_path);
std::uint64_t IdInName(const std::string& name);

bool NspNamed(const std::string& name) {
    return EndsWith(name, ".nsp") || EndsWith(name, ".xci");
}

/// An NSP or a game card's dump packed with nsz: nothing here reads it, and it is listed only to say so.
bool PackedNamed(const std::string& name) {
    return EndsWith(name, ".nsz") || EndsWith(name, ".xcz");
}

/// The first bytes of a file (a path as the C library takes it) say what it is.
enum class Magic { Other, Nup, Nsp };
Magic MagicOf(const std::string& path) {
    Magic is = Magic::Other;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        char head[4] = {};
        const auto at = [&](long where, const char* word) {
            return std::fseek(f, where, SEEK_SET) == 0 && std::fread(head, 1, 4, f) == 4 && std::memcmp(head, word, 4) == 0;
        };
        is = at(0, "NUP\x01") ? Magic::Nup : at(0, "PFS0") || at(0x100, "HEAD") || at(0x1100, "HEAD") ? Magic::Nsp : Magic::Other;
        std::fclose(f);
    }
    return is;
}

/// Whether a name has one of these words, set apart from the rest.
bool HasWord(const std::string& name, std::initializer_list<const char*> words) {
    std::string word;
    for (const char c : Lower(name) + " ") {
        if (std::isalpha(static_cast<unsigned char>(c))) {
            word += c;
            continue;
        }
        if (std::any_of(words.begin(), words.end(), [&](const char* w) { return word == w; })) {
            return true;
        }
        word.clear();
    }
    return false;
}

/// Whether a folder's name says that what is in it is an update: "updates", "Game upd 1.2", or an update's title id (its end is 800).
bool UpdateNamed(const std::string& name) {
    return (IdInName(name) & 0xFFF) == 0x800 || HasWord(name, {"update", "updates", "upd"});
}
/// ... add-on content ("dlc"), or the game itself ("base").
bool AddonNamed(const std::string& name) {
    return HasWord(name, {"dlc", "dlcs", "addon", "addons", "aoc"});
}
bool BaseNamed(const std::string& name) {
    const std::string low = Lower(name);
    return low == "base" || low == "base game" || low == "basegame";
}

/// A game kept as "Game/base/", "Game/updates/" and "Game/dlc/": which of them a path is in, and the game's folder. The names on the way
/// from the games folder say it, the last of them that does ("Updates/Game/base/x.nsp" is a game).
struct Place {
    enum Role { None, Base, Update, Addon } role{None};
    std::string home; // (the game's folder, a path of the card; of None, the folder it is in)
};
Place PlaceOf(const std::string& games_folder, const std::string& path) {
    Place place;
    place.home = path.substr(0, path.rfind('/'));
    for (std::size_t end = place.home.size(); end > games_folder.size();) {
        const std::size_t slash = path.rfind('/', end - 1);
        const std::string name = path.substr(slash + 1, end - slash - 1);
        place.role = BaseNamed(name) ? Place::Base : UpdateNamed(name) ? Place::Update : AddonNamed(name) ? Place::Addon : Place::None;
        if (place.role != Place::None) {
            place.home = path.substr(0, slash);
            break;
        }
        end = slash;
    }
    return place;
}

/// Whether a folder has a game's files: romfs.bin, or loose in romfs/.
bool HasRomfs(const std::string& folder) { return Exists(folder + "/romfs.bin") || IsFolder(folder + "/romfs"); }

/// The containers in a folder and, `deeper` levels down, in the folders in it that aren't one
/// themselves. What a container is, whole or in parts, is for Nup::Entry to say.
/// taken: the files of the containers found until now (a part is listed once, with its first).
/// others: the game folders and NSP files met on the way.
void FindGames(const std::string& folder, int deeper, bool nameless_asked, std::vector<Find>& out, std::set<std::string>& taken,
               std::vector<Other>* others = nullptr, bool files_only = false, bool in_update = false, bool in_addon = false) {
    std::vector<std::string> files;
    const std::vector<std::string> folders = ListFolders(folder, &files);
    const std::string dir = OnCard(folder);
    const std::string here = folder == "/" ? std::string{} : folder;
    if (others) {
        for (const std::string& file : files) {
            if (file[0] == '.') {
                continue; // (hidden: a Mac leaves a "._Game.nsp" beside each file it copies)
            }
            if (NspNamed(file) || PackedNamed(file)) {
                others->push_back({here + "/" + file, false, {}});
                continue;
            }
            // (an NSP or a game card's dump in parts: listed by its first; its parts aren't asked about as a NUP's)
            std::vector<Nup::Part> parts;
            const int n = Nup::OtherEntry(dir, file, parts);
            if (n > 1) {
                for (const Nup::Part& part : parts) {
                    taken.insert(part.path);
                }
                others->push_back({here + "/" + file, false, std::move(parts)});
            } else if (n < 0) {
                taken.insert(dir + "/" + file);
            }
        }
    }
    const auto take = [&](Find& one) {
        if (taken.count(one.found.parts[0].path) != 0) {
            return;
        }
        for (const Nup::Part& part : one.found.parts) {
            taken.insert(part.path);
        }
        out.push_back(std::move(one));
    };
    for (const std::string& file : files) {
        // Every nameless file of a folder ("00", "01") is the same question, whether this folder
        // is a game's parts: asked once, and not at all in a folder that was found not to be
        // one on the way here. Such a folder may hold thousands of them.
        const bool nameless = Nup::NamelessPart(file);
        if ((nameless && nameless_asked) || taken.count(dir + "/" + file) != 0) {
            continue;
        }
        nameless_asked = nameless_asked || nameless;
        Find one;
        if (Nup::Entry(dir, file, false, one.found) > 0) {
            take(one);
        }
    }
    if (files_only) {
        return;
    }
    for (const std::string& name : folders) {
        const std::string inside = (folder == "/" ? std::string{} : folder) + "/" + name;
        if (name[0] == '.' || inside == kCovers || inside == kCache) {
            continue; // (hidden, or the menu's own pictures: no game is there)
        }
        if (IsGameFolder(inside)) {
            // (and the containers at its top, if any: a mod's exefs/ and romfs/ put beside a game's NSP hid it)
            const std::size_t had = out.size() + (others ? others->size() : 0);
            FindGames(inside, 0, true, out, taken, others, true);
            if (others && (out.size() + others->size() == had || ReadFolderGame(inside).title_id)) {
                others->push_back({inside, true, {}});
            }
            continue;
        }
        const bool of_update = in_update || UpdateNamed(name); // ("updates/1.2/" is one too)
        if (others && of_update && (Exists(inside + "/exefs/main") || Exists(inside + "/romfs.bin") || IsFolder(inside + "/romfs"))) {
            others->push_back({inside, true, {}, false, true}); // (an unpacked update of its code alone, or its files alone)
            continue;
        }
        const bool of_addon = in_addon || (AddonNamed(name) && !UpdateNamed(name));
        if (others && of_addon && HasRomfs(inside)) {
            continue; // (unpacked add-on content, "dlc/<its title id>/romfs/": its game's, PairFolders. No game is among its files)
        }
        Find one;
        const int n = Nup::Entry(dir, name, true, one.found);
        if (n > 0) {
            // What looks like parts is only that: a look. A folder with an NSP in parts, or with a stray file named "1", isn't a
            // NUP container, and taking it for one hid every game in it.
            const bool nameless = one.found.nameless;
            const Magic magic = MagicOf(one.found.parts[0].path);
            if (magic == Magic::Nup || (one.found.called_nup && magic != Magic::Nsp)) {
                one.own_folder = inside;
                take(one);
            } else if (nameless && (magic == Magic::Nsp || NspNamed(name)) && others) {
                // (an NSP or a dump as a folder of parts, "Game.nsp/00", "Game.nsp/01")
                for (const Nup::Part& part : one.found.parts) {
                    taken.insert(part.path);
                }
                others->push_back({inside, false, one.found.parts, true});
                if (NspNamed(name)) {
                    continue;
                }
            }
        }
        if (n != 0 && deeper > 0) {
            FindGames(inside, deeper - 1, true, out, taken, others, false, of_update, of_addon); // (what else is in it; what was taken isn't listed again)
        }
    }
}

/// A path as the C library takes it, as a path of the card.
std::string CardPath(const std::string& path) {
    return path.substr(g_root.size());
}

std::uint32_t Le32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 | static_cast<std::uint32_t>(p[2]) << 16 |
           static_cast<std::uint32_t>(p[3]) << 24;
}

std::vector<unsigned char> ReadSmall(const std::string& path, std::size_t most) {
    std::vector<unsigned char> out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        out.resize(most);
        out.resize(std::fread(out.data(), 1, most, f));
        std::fclose(f);
    }
    return out;
}

/// The program's number in a main.npdm, or 0.
std::uint64_t NpdmId(const std::vector<unsigned char>& npdm) {
    if (npdm.size() < 0x80 || std::memcmp(npdm.data(), "META", 4) != 0) {
        return 0;
    }
    const std::uint32_t at = Le32(npdm.data() + 0x70);
    if (at + 0x18ull > npdm.size() || std::memcmp(npdm.data() + at, "ACI0", 4) != 0) {
        return 0;
    }
    return Le32(npdm.data() + at + 0x10) | static_cast<std::uint64_t>(Le32(npdm.data() + at + 0x14)) << 32;
}

/// A title id written in a file's name, or 0: "[0100ABCD12345000]", else the same 16 digits set apart in any other way
/// ("(0100ABCD12345000)", "0100ABCD12345000 - Game", "Game_0100abcd12345000").
std::uint64_t IdInName(const std::string& name) {
    for (std::size_t at = name.find('['); at != std::string::npos; at = name.find('[', at + 1)) {
        if (at + 17 < name.size() && name[at + 17] == ']') {
            const std::string hex = name.substr(at + 1, 16);
            if (hex.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
                return std::strtoull(hex.c_str(), nullptr, 16);
            }
        }
    }
    for (std::size_t at = 0; at < name.size();) {
        std::size_t end = at;
        while (end < name.size() && std::isalnum(static_cast<unsigned char>(name[end]))) {
            ++end;
        }
        // (every title's starts with 0: 01 a Switch game's, 04 a Switch 2 game's)
        if (end - at == 16 && name[at] == '0' && name.substr(at, 16).find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
            return std::strtoull(name.substr(at, 16).c_str(), nullptr, 16);
        }
        at = end + 1;
    }
    return 0;
}

/// A file's name without its ending and the tags in brackets ("Game [0100...][v0].nsp" -> "Game").
std::string PlainName(std::string name) {
    const std::string whole = name;
    if (const std::size_t dot = name.rfind('.'); dot != std::string::npos) {
        name.resize(dot);
    }
    for (std::size_t a = name.find_first_of("[("); a != std::string::npos; a = name.find_first_of("[(")) {
        const std::size_t b = name.find_first_of("])", a);
        if (b == std::string::npos) {
            break;
        }
        name.erase(a, b - a + 1);
    }
    name = Trim(name);
    return name.empty() ? whole.substr(0, whole.rfind('.')) : name; // (nothing but tags, "[0100...][v0].nsp": as it is)
}

/// A game folder, as the shelf shows it: info.txt (nx2-flow's), else direct.txt (nx2-layered's), else its program and name.
Game ReadFolderGame(const std::string& card_path) {
    Game game;
    game.form = Game::Form::Folder;
    game.path = card_path;
    game.file = card_path.substr(card_path.rfind('/') + 1);
    game.own_folder = card_path;
    const Settings info = ReadSettings(card_path + "/info.txt");
    const auto get = [&](const char* key) {
        const auto it = info.find(key);
        return it == info.end() ? std::string{} : it->second;
    };
    game.title_id = std::strtoull(get("title_id").c_str(), nullptr, 16);
    game.kind = std::atoi(get("kind").c_str());
    game.title = get("title");
    game.publisher = get("publisher");
    game.version = get("version");
    game.save_size = std::strtoull(get("save").c_str(), nullptr, 10);
    game.journal_size = std::strtoull(get("journal").c_str(), nullptr, 10);
    if (const std::string a = get("aspace"); !a.empty()) {
        game.aspace = std::atoi(a.c_str());
    }
    if (!game.title_id) {
        // (nx2-layered's own folder: "<title id> <kind> <name>", then "save <size> <journal>")
        if (std::FILE* f = std::fopen(OnCard(card_path + "/direct.txt").c_str(), "rb")) {
            char line[512] = {};
            unsigned long long id = 0, save = 0, journal = 0;
            int kind = 0;
            if (std::fgets(line, sizeof line, f)) {
                char name[400] = {};
                if (std::sscanf(line, "%llx %d %399[^\r\n]", &id, &kind, name) >= 2) {
                    game.title_id = id;
                    game.kind = kind;
                    if (game.title.empty()) {
                        game.title = name;
                    }
                }
            }
            if (std::fgets(line, sizeof line, f) && std::sscanf(line, "save %llu %llu", &save, &journal) == 2) {
                game.save_size = save;
                game.journal_size = journal;
            }
            int aspace = -1;
            if (std::fgets(line, sizeof line, f) && std::sscanf(line, "aspace %d", &aspace) == 1) {
                game.aspace = aspace;
            }
            std::fclose(f);
        }
    }
    const std::vector<unsigned char> npdm = ReadSmall(OnCard(card_path + "/exefs/main.npdm"), 1 << 16);
    if (!game.title_id) {
        game.title_id = NpdmId(npdm);
    }
    if (!game.title_id) {
        // (no main.npdm: the folder's name, "Game [0100ABCD12345000]", else that of one of the two it is in, "Game [...]/base"; the game
        // loader does the same)
        std::string at = card_path;
        for (int up = 0; up < 3 && !game.title_id && at.rfind('/') != std::string::npos; ++up) {
            game.title_id = IdInName(at.substr(at.rfind('/') + 1));
            at.resize(at.rfind('/'));
        }
    }
    // (its program's own word: a 32-bit game, whatever else was said, runs only in place of a 32-bit title)
    if (npdm.size() > 0x0C && std::memcmp(npdm.data(), "META", 4) == 0 && !(npdm[0x0C] & 1)) {
        game.kind = 4;
        game.aspace = (npdm[0x0C] >> 1) & 7;
    }
    if (game.title_id) {
        game.id = Hex16(game.title_id);
    } else {
        game.error = "missing title ID (no info.txt or exefs/main.npdm, and no [title id] in the folder's name)";
    }
    if (game.kind == 0 && game.title_id) {
        // (not said: a 04 id is a native game's; a 01 one is taken as a compatibility-mode game's, which a Switch 2 Edition's
        // folder made by hand would be wrong about: its info.txt is to say kind=3)
        game.kind = (game.title_id >> 56) == 0x04 ? 2 : 1;
    }
    if (game.title.empty() || game.publisher.empty()) {
        // (its control data, when the folder has it: control.nacp, at its top or in control/)
        for (const char* nacp_at : {"/control.nacp", "/control/control.nacp"}) {
            const std::vector<unsigned char> nacp = ReadSmall(OnCard(card_path + nacp_at), 1 << 20);
            if (!nacp.empty()) {
                std::string version = game.version;
                Nup::FromNacp(nacp, game.title, game.publisher, version);
                if (game.version.empty()) {
                    game.version = version;
                }
                break;
            }
        }
    }
    if (game.title.empty()) {
        game.title = PlainName(game.file + ".x");
    }
    // its icon: icon.jpg (as unpacked here), icon.png, or the control data's own (icon_<language>.dat, a JPEG), at the folder's
    // top or in control/: for the earlier console's games as for this one's
    std::string icon_at;
    for (const std::string& dir : {card_path, card_path + "/control"}) {
        for (const char* name : {"/icon.jpg", "/icon.png", "/icon.dat", "/icon_AmericanEnglish.dat", "/icon_BritishEnglish.dat"}) {
            if (icon_at.empty() && Exists(dir + name)) {
                icon_at = dir + name;
            }
        }
        if (icon_at.empty()) {
            std::vector<std::string> files;
            ListFolders(dir, &files);
            for (const std::string& f : files) {
                if (icon_at.empty() && f.rfind("icon_", 0) == 0 && f.size() > 4 && f.substr(f.size() - 4) == ".dat") {
                    icon_at = dir + "/" + f;
                }
            }
        }
    }
    if (!game.id.empty() && !icon_at.empty() && !Exists(std::string{kCache} + "/" + game.id + ".jpg")) {
        const std::vector<unsigned char> icon = ReadSmall(OnCard(icon_at), 1 << 20);
        MakeFolders(kCache);
        if (std::FILE* out = std::fopen(OnCard(std::string{kCache} + "/" + game.id + ".jpg").c_str(), "wb")) {
            std::fwrite(icon.data(), 1, icon.size(), out);
            std::fclose(out);
        }
    }
    game.note = "Unpacked";
    struct stat st;
    if (stat(OnCard(card_path + "/romfs.bin").c_str(), &st) == 0) {
        game.size = RomfsBytes(card_path + "/romfs.bin");
        game.loader_folder = game.size && Exists(card_path + "/exefs/main");
        game.mtime = st.st_mtime;
        if (S_ISDIR(st.st_mode)) {
            game.note += " (romfs.bin in parts)";
        }
    }
    else if (stat(OnCard(card_path + "/romfs").c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
        game.loader_folder = Exists(card_path + "/exefs/main"); // (its files loose: the game loader lists them as it starts)
        game.mtime = st.st_mtime;
        game.note += " (loose files)";
    }
    else if (stat(OnCard(card_path + "/rom32.map").c_str(), &st) == 0 || stat(OnCard(card_path + "/romfs.map").c_str(), &st) == 0) {
        // (prepared, not unpacked: the map's own word for the size of the game's files, which stay in its NSP. rom32.map, a 32-bit
        // game's, read by its module; romfs.map, a 64-bit game's, read by the stand-in module, for kaiHEN's LayeredFS only)
        const bool code64 = !Exists(card_path + "/rom32.map");
        const std::vector<unsigned char> head = ReadSmall(OnCard(card_path + (code64 ? "/romfs.map" : "/rom32.map")), 32 + 0x300);
        std::string from = "file"; // (the map's first file: the game's NSP, XCI or NUP)
        if (head.size() >= 32 && std::memcmp(head.data(), "NXR32MAP", 8) == 0) {
            for (int k = 7; k >= 0; --k) {
                game.size = game.size << 8 | head[16 + k];
            }
            if (head.size() == 32 + 0x300) {
                const std::string first{reinterpret_cast<const char*>(head.data() + 32), strnlen(reinterpret_cast<const char*>(head.data() + 32), 0x300)};
                const std::size_t dot = first.rfind('.');
                if (dot != std::string::npos && first.size() - dot == 4) {
                    from = first.substr(dot + 1);
                    for (char& c : from) {
                        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    }
                }
            }
        }
        game.mtime = st.st_mtime;
        game.note = "Prepared (reads its " + from + ")";
        game.prepared = true;
    }
    return game;
}

/// An NSP file, as the shelf shows it: its title id from its ticket's name (or from its own name), its name from its file's.
/// `parts`: its parts, when it is in parts (the first is card_path).
void NspHead(Game& game, const std::vector<unsigned char>& head, std::size_t parts);
Game ReadNspGame(const std::string& card_path, const std::vector<Nup::Part>& parts = {}, bool parts_folder = false) {
    Game game;
    game.form = Game::Form::Nsp;
    game.path = card_path;
    game.file = card_path.substr(card_path.rfind('/') + 1);
    if (parts_folder) {
        game.own_folder = card_path;
    }
    if (parts.size() > 1 || parts_folder) {
        for (const Nup::Part& part : parts) {
            game.parts.push_back({CardPath(part.path), part.size});
            game.size += part.size;
            struct stat st;
            if (stat(part.path.c_str(), &st) == 0) {
                game.mtime = std::max(game.mtime, static_cast<std::int64_t>(st.st_mtime));
            }
        }
    } else {
        game.parts.push_back({card_path, 0});
        struct stat st;
        if (stat(OnCard(card_path).c_str(), &st) == 0) {
            game.size = static_cast<std::uint64_t>(st.st_size);
            game.parts[0].size = game.size;
            game.mtime = st.st_mtime;
        }
    }
    std::vector<Nup::Part> from;
    for (const Game::Part& part : game.parts) {
        from.push_back({OnCard(part.path), part.size});
    }
    std::vector<unsigned char> head(static_cast<std::size_t>(std::min<std::uint64_t>(game.size, 0x10000)));
    if (head.empty() || !Nup::Reader{std::move(from)}.ReadAt(0, head.data(), head.size())) {
        head.clear();
    }
    NspHead(game, head, parts.size());
    if (parts_folder && !NspNamed(game.file)) {
        game.error = "an NSP or XCI in parts: rename its folder to end in .nsp or .xci"; // (the game loader goes by the name)
    }
    return game;
}

/// The rest of it, from its file's first bytes (game.file and game.size known).
void NspHead(Game& game, const std::vector<unsigned char>& head, std::size_t parts) {
    // the PFS0's names: "<rights id>.tik", whose first 16 digits are the title's
    // (a dump may have the card's 4 KB key area first: everything is that much further on)
    if ((head.size() >= 0x104 && std::memcmp(head.data() + 0x100, "HEAD", 4) == 0) ||
        (head.size() >= 0x1104 && std::memcmp(head.data() + 0x1100, "HEAD", 4) == 0)) {
        // a game card's dump (XCI): which game (or games) it holds is read when it is unpacked, with the keys
        game.card_dump = true;
        game.note = "Game card dump (.xci)";
    } else if (head.size() >= 16 && std::memcmp(head.data(), "PFS0", 4) == 0) {
        const std::uint32_t n = Le32(head.data() + 4), strsize = Le32(head.data() + 8);
        const std::size_t names = 16 + 24 * static_cast<std::size_t>(n);
        if (n < 1024 && names + strsize <= head.size()) {
            for (std::size_t at = names; at < names + strsize;) {
                const char* text = reinterpret_cast<const char*>(head.data() + at);
                const std::string name{text, strnlen(text, names + strsize - at)};
                if (name.size() == 36 && EndsWith(name, ".tik")) {
                    // (a file with the game and its update or add-on content: the game's own)
                    const std::uint64_t id = std::strtoull(name.substr(0, 16).c_str(), nullptr, 16);
                    if (!game.title_id || (id & 0xFFF) == 0) {
                        game.title_id = id;
                    }
                }
                at += name.size() + 1;
            }
        } else {
            game.error = "invalid NSP header";
        }
    } else {
        game.error = "invalid NSP (missing PFS0 header)";
    }
    if (!game.title_id) {
        game.title_id = IdInName(game.file);
    }
    if (game.title_id) {
        game.id = Hex16(game.title_id);
    }
    game.kind = 1; // (an NSP is a Switch game's: it runs in the compatibility mode)
    // (of parts, "Game [id].nsp.001": the ending of the part first)
    game.title = PlainName(parts > 1 && !NspNamed(game.file) ? game.file.substr(0, game.file.rfind('.')) : game.file);
    if (game.note.empty()) {
        game.note = "NSP archive";
    }
    if (parts > 1) {
        game.note += " (" + std::to_string(parts) + " parts)";
    }
}

ContentReader g_contents = nullptr;
std::string g_contents_keys;
std::mutex g_contents_mutex; // (a view's folder and a USB drive are read on threads of their own)

using Kept = std::map<std::string, std::vector<std::string>>;

/// What was read of each file, kept: a line for each (path, size, time, the keys it was read with, then "<title>:<version>:<kind>"
/// for each title, or "!<why>" when it couldn't be read).
Kept KeptContents(const std::string& at) {
    Kept kept;
    std::string text;
    if (std::FILE* f = std::fopen(OnCard(at).c_str(), "rb")) {
        char piece[4096];
        for (std::size_t n; (n = std::fread(piece, 1, sizeof piece, f)) != 0;) {
            text.append(piece, n);
        }
        std::fclose(f);
    }
    for (const std::string& line : Split(text, '\n')) {
        std::vector<std::string> fields = Split(line, '\t');
        if (fields.size() >= 5 && !fields[4].empty()) {
            kept[fields[0]] = std::move(fields);
        }
    }
    return kept;
}

/// What each file holds, read with the keys the first time it is seen. (The files are read with nothing locked: a USB drive's take a
/// while, on a thread, and the menu reads the card's meanwhile.)
void ReadContents(std::vector<Game>& nsps) {
    const std::string at = std::string{kCache} + "/contents.txt";
    ContentReader reader = nullptr;
    std::string keys;
    Kept kept, news;
    {
        std::lock_guard lock{g_contents_mutex};
        reader = g_contents;
        keys = g_contents_keys;
        if (!reader || nsps.empty()) {
            return;
        }
        kept = KeptContents(at);
    }
    for (Game& nsp : nsps) {
        if (!nsp.error.empty()) {
            continue;
        }
        const std::string size = std::to_string(nsp.size), time = std::to_string(nsp.mtime);
        std::vector<std::string> k;
        if (const auto it = kept.find(nsp.path); it != kept.end()) {
            k = it->second;
        }
        if (k.empty() || k[1] != size || k[2] != time || (k[4][0] == '!' && k[3] != keys)) {
            std::vector<Content> found;
            std::string error;
            k = {nsp.path, size, time, keys};
            if (reader(nsp.Remote() ? nsp.path : OnCard(nsp.path), found, error) && !found.empty()) {
                for (const Content& c : found) {
                    k.push_back(Hex16(c.title) + ":" + std::to_string(c.version) + ":" + std::to_string(c.kind));
                }
            } else {
                k.push_back("!" + Flat(error));
            }
            news[nsp.path] = k;
        }
        if (k[4][0] == '!') {
            nsp.note += " - not read: " + k[4].substr(1);
            continue;
        }
        for (std::size_t n = 4; n < k.size(); ++n) {
            unsigned long long title = 0;
            unsigned version = 0;
            int kind = 0;
            if (std::sscanf(k[n].c_str(), "%llx:%u:%d", &title, &version, &kind) == 3) {
                nsp.contents.push_back({title, version, kind});
            }
        }
    }
    if (news.empty()) {
        return;
    }
    std::lock_guard lock{g_contents_mutex};
    kept = KeptContents(at); // (another thread's may be there by now)
    for (auto& [path, fields] : news) {
        kept[path] = std::move(fields);
    }
    MakeFolders(kCache);
    if (std::FILE* f = std::fopen(OnCard(at).c_str(), "wb")) {
        for (const auto& [path, fields] : kept) {
            if (!Nup::RemoteNamed(path) && !Exists(path)) {
                continue; // (deleted since)
            }
            for (std::size_t n = 0; n < fields.size(); ++n) {
                std::fprintf(f, "%s%s", n ? "\t" : "", fields[n].c_str());
            }
            std::fputc('\n', f);
        }
        std::fclose(f);
    }
}

int KindOfId(std::uint64_t id) {
    return (id & 0xFFF) == 0x800 ? Content::Update : (id & 0xFFF) != 0 ? Content::Addon : Content::Base;
}

/// How much of two paths' folders is the same: the closer of two copies of a game takes an update.
std::size_t SharedFolders(const std::string& a, const std::string& b) {
    std::size_t shared = 0;
    for (std::size_t k = 0; k < a.size() && k < b.size() && a[k] == b[k]; ++k) {
        shared = a[k] == '/' ? k + 1 : shared;
    }
    return shared;
}

/// The NSPs of updates and add-on content put with their games', and all that is to be listed moved to `games`. What a file is, its
/// own metas say (ReadContents); its ticket's id or its name, only when they couldn't be read.
void TakeNsps(std::vector<Game>& nsps, std::vector<Game>& games, const std::string& games_folder = {}) {
    ReadContents(nsps);
    for (Game& nsp : nsps) {
        // (not read, for want of a key: the folder it is in says what it is, "Game [0100ABCD12345000]/updates/", if any does)
        if (!nsp.contents.empty() || nsp.Remote()) {
            continue;
        }
        const Place place = PlaceOf(games_folder, nsp.path);
        std::uint64_t id = place.role == Place::None ? 0 : IdInName(place.home.substr(place.home.rfind('/') + 1)) & ~0xFFFull;
        if (!id && place.role == Place::Update) {
            id = nsp.title_id & ~0xFFFull; // (an update's name may have the game's id)
        }
        if (!id) {
            continue;
        }
        if (place.role == Place::Addon) {
            nsp.title_id = (nsp.title_id & ~0xFFFull) == id + 0x1000 ? nsp.title_id : id + 0x1000;
            nsp.contents.push_back({nsp.title_id, ~0u, Content::Addon});
        } else {
            nsp.title_id = place.role == Place::Update ? id | 0x800 : id;
            nsp.contents.push_back({nsp.title_id, ~0u, place.role == Place::Update ? Content::Update : Content::Base});
        }
        nsp.id = Hex16(nsp.title_id);
    }
    std::vector<std::set<std::uint64_t>> addons(nsps.size());
    std::vector<bool> is_base(nsps.size()), taken(nsps.size());
    for (std::size_t n = 0; n < nsps.size(); ++n) {
        Game& nsp = nsps[n];
        if (nsp.contents.empty()) {
            if (nsp.title_id) {
                nsp.contents.push_back({nsp.title_id, 0, KindOfId(nsp.title_id)});
                nsp.contents.back().version = ~0u; // (not known)
            }
        } else {
            // (its own id: its game's, the one its name says when it has several; else its update's, else its first add-on's)
            const Content* own = nullptr;
            for (const Content& c : nsp.contents) {
                if (!own || c.kind < own->kind || (c.kind == own->kind && c.title == nsp.title_id)) {
                    own = &c;
                }
            }
            nsp.title_id = own->title;
            nsp.id = Hex16(nsp.title_id);
        }
        for (const Content& c : nsp.contents) {
            is_base[n] = is_base[n] || c.kind == Content::Base;
        }
        for (const Content& c : nsp.contents) {
            // (the update and add-on content in the game's own file)
            if (is_base[n] && c.kind == Content::Update && (c.title & ~0xFFFull) == (nsp.title_id & ~0xFFFull)) {
                nsp.update_number = std::max<long long>(nsp.update_number, c.version);
            } else if (is_base[n] && c.kind == Content::Addon && (c.title & ~0xFFFull) == (nsp.title_id & ~0xFFFull) + 0x1000) {
                addons[n].insert(c.title);
            }
        }
    }
    for (std::size_t n = 0; n < nsps.size(); ++n) {
        if (is_base[n]) {
            continue;
        }
        const Game& nsp = nsps[n];
        for (const Content& c : nsp.contents) {
            const std::uint64_t of = (c.title & ~0xFFFull) - (c.kind == Content::Addon ? 0x1000 : 0);
            std::size_t closest = 0;
            for (std::size_t b = 0; b < nsps.size(); ++b) {
                if (is_base[b] && (nsps[b].title_id & ~0xFFFull) == of) {
                    closest = std::max(closest, SharedFolders(nsps[b].path, nsp.path));
                }
            }
            for (std::size_t b = 0; b < nsps.size(); ++b) {
                Game& base = nsps[b];
                if (!is_base[b] || (base.title_id & ~0xFFFull) != of || SharedFolders(base.path, nsp.path) != closest) {
                    continue;
                }
                taken[n] = true; // (an older update too: not listed by itself)
                if (c.kind == Content::Addon) {
                    addons[b].insert(c.title);
                    if (std::find(base.addon_files.begin(), base.addon_files.end(), nsp.path) == base.addon_files.end()) {
                        base.addon_files.push_back(nsp.path);
                    }
                    continue;
                }
                // (the newest, of several: by their metas' versions, else by the version in their names)
                const long long version = c.version == ~0u ? -1 : static_cast<long long>(c.version);
                if (version >= 0 && base.update_number >= 0 ? version > base.update_number
                                                            : base.update_number < 0 && (version >= 0 || NewerUpdate(base.update, nsp.path))) {
                    base.update = nsp.path;
                    base.update_number = version;
                }
            }
        }
    }
    for (std::size_t n = 0; n < nsps.size(); ++n) {
        Game& nsp = nsps[n];
        if (taken[n]) {
            continue;
        }
        nsp.addons = static_cast<int>(addons[n].size());
        const std::string what = nsp.card_dump ? nsp.note : std::string{"NSP"};
        if (!nsp.update.empty() || nsp.update_number >= 0) {
            nsp.note = what + " + Update";
        }
        if (nsp.addons) {
            nsp.note = (nsp.update.empty() && nsp.update_number < 0 ? what : nsp.note) + " + " + std::to_string(nsp.addons) + " DLC";
        }
        if (nsp.error.empty() && !nsp.contents.empty() && !is_base[n]) {
            nsp.error = nsp.contents[0].kind == Content::Update ? "update NSP (base game NSP missing)" : "add-on content NSP (base game NSP missing)";
        }
        games.push_back(std::move(nsp));
    }
}

/// The part of a path that is under the games folder.
std::string Under(const std::string& games_folder, const std::string& path) {
    const std::size_t n = games_folder == "/" ? 0 : games_folder.size();
    return path.compare(0, n, games_folder) == 0 && path.size() > n ? path.substr(n + 1) : path;
}

/// "Game/base.nsp", "Game/game/", "Game/Base/game.nsp": a name that says nothing of which game it is gives way to its folder's.
/// A name without the version at its end: "Game_v1.1.0", "Game v2.0". ("Game 2" is left as it is.)
std::string WithoutVersion(const std::string& name) {
    const std::size_t at = name.find_last_of(" _-");
    if (at == std::string::npos || at == 0 || at + 2 >= name.size() || (name[at + 1] | 32) != 'v' ||
        name.find_first_not_of("0123456789.", at + 2) != std::string::npos) {
        return name;
    }
    const std::string kept = name.substr(0, name.find_last_not_of(" _-", at) + 1);
    return kept.empty() ? name : kept;
}

void NameFromFolder(Game& game, const std::string& games_folder) {
    static const char* const kSaysNothing[] = {"game", "base", "base game", "basegame", "main", "app", "application", "rom"};
    const std::string own = game.form == Game::Form::Folder ? PlainName(game.file + ".x") : PlainName(game.file);
    if (game.title != own) {
        return; // (told by its own data)
    }
    if (const Place place = PlaceOf(games_folder, game.form == Game::Form::Folder ? game.path + "/" : game.path);
        place.role == Place::Base && place.home.size() > games_folder.size()) {
        game.title = WithoutVersion(PlainName(place.home.substr(place.home.rfind('/') + 1) + ".x")); // ("Game_v1.1.0/base/x.nsp" is Game)
        return;
    }
    std::vector<std::string> on_the_way = Split(Under(games_folder, game.path), '/');
    std::string name = own;
    const auto nothing = [&] {
        const std::string low = Lower(name);
        return std::find(std::begin(kSaysNothing), std::end(kSaysNothing), low) != std::end(kSaysNothing) ||
               (low.size() == 18 && low[0] == '[' && IdInName(low) != 0) || (low.size() == 16 && IdInName(low) != 0);
    };
    while (nothing() && on_the_way.size() > 1) {
        on_the_way.pop_back();
        name = PlainName(on_the_way.back() + ".x");
    }
    if (!nothing()) {
        game.title = name;
    }
}

/// "1.10.0" against "1.9.2": whether the second is the later. Neither known: by their folders' names.
bool LaterVersion(const Game& had, const Game& other) {
    int a[4] = {}, b[4] = {};
    const int na = std::sscanf(had.version.c_str(), "%d.%d.%d.%d", a, a + 1, a + 2, a + 3);
    const int nb = std::sscanf(other.version.c_str(), "%d.%d.%d.%d", b, b + 1, b + 2, b + 3);
    return na > 0 && nb > 0 ? std::lexicographical_compare(a, a + 4, b, b + 4) : NewerUpdate(had.path, other.path);
}

/// An unpacked update put with its unpacked game, as an update's NSP is with its game's: "Game/game/" and "Game/update/", or
/// "Game/[0100...0800]/". An update's main.npdm has the game's own title id, so which one is the update is told by the folders' names.
/// (Not a 32-bit game's, nor a prepared one's: the game loader runs neither, and through LayeredFS each folder is started by itself.)
void PairFolders(std::vector<Game>& games, const std::string& games_folder, const std::set<std::string>& updates_only) {
    const auto pairs = [](const Game& g) { return g.form == Game::Form::Folder && g.kind != 4 && !g.prepared && !g.Nx2Layered() && !g.OnUsb(); };
    const auto update = [&](const Game& g) {
        const std::vector<std::string> names = Split(Under(games_folder, g.path), '/');
        return std::any_of(names.begin(), names.end(), UpdateNamed);
    };
    const auto home = [&](const Game& g) { return PlaceOf(games_folder, g.path + "/").role == Place::None ? g.path.substr(0, g.path.rfind('/')) : PlaceOf(games_folder, g.path + "/").home; };
    std::map<std::size_t, std::size_t> newest; // (a game: its update)
    std::set<std::size_t> gone;
    for (std::size_t u = 0; u < games.size(); ++u) {
        if (!pairs(games[u]) || !update(games[u])) {
            continue;
        }
        std::size_t of = games.size(), closest = 0, beside = 0;
        for (std::size_t b = 0; b < games.size(); ++b) {
            if (!pairs(games[b]) || !games[b].loader_folder || !games[b].title_id || update(games[b])) {
                continue;
            }
            const bool same = games[u].title_id && (games[u].title_id & ~0xFFFull) == (games[b].title_id & ~0xFFFull);
            // (an update that has no main.npdm says no id: it is the one game's that is beside it)
            const bool next = !games[u].title_id && home(games[u]) == home(games[b]) && home(games[u]) != games_folder;
            beside += next;
            const std::size_t shared = SharedFolders(games[u].path, games[b].path);
            if ((same || next) && (of == games.size() || shared > closest)) {
                of = b, closest = shared;
            }
        }
        if (of == games.size() || beside > 1) {
            if (updates_only.count(games[u].path)) {
                games[u].error = "unpacked update (its unpacked game isn't here)";
            }
            continue;
        }
        gone.insert(u);
        const auto it = newest.find(of);
        if (it == newest.end() || LaterVersion(games[it->second], games[u])) {
            newest[of] = u;
        }
    }
    for (const auto& [of, u] : newest) {
        games[of].update_folder = games[u].path;
        games[of].note += " + Update";
        if (!games[u].version.empty()) {
            games[of].version = games[u].version;
        }
    }
    for (Game& game : games) {
        // (its add-on content, "Game/dlc/<title id>/", as in a folder's own aoc/, or named by its number; or "Game/dlc/" itself, of
        // which nothing says the number: the loader takes it for the first)
        if (!pairs(game) || !game.loader_folder || !game.title_id || update(game) || home(game) == games_folder) {
            continue;
        }
        for (const std::string& name : ListFolders(home(game))) {
            const std::string at = home(game) + "/" + name;
            if (!AddonNamed(name) || UpdateNamed(name) || at == game.path) {
                continue;
            }
            for (const std::string& one : ListFolders(at)) {
                const std::uint64_t id = IdInName(one);
                const bool number = !one.empty() && one.size() <= 4 && one.find_first_not_of("0123456789") == std::string::npos &&
                                    std::atoi(one.c_str()) > 0 && std::atoi(one.c_str()) <= 0xFFF;
                const bool its = (id & 0xFFF) && (id & 0x00FFFFFFFFFFF000ull) == ((game.title_id & 0x00FFFFFFFFFFF000ull) + 0x1000);
                game.addons += (number || its) && HasRomfs(at + "/" + one);
            }
            if (!game.addons && HasRomfs(at)) {
                game.addons = 1;
            }
            if (game.addons) {
                game.addon_folder = at;
                game.note += " + " + std::to_string(game.addons) + " DLC";
                break;
            }
        }
    }
    for (auto it = gone.rbegin(); it != gone.rend(); ++it) {
        games.erase(games.begin() + static_cast<std::ptrdiff_t>(*it));
    }
}

} // namespace

void SetContentReader(ContentReader read, std::string keys) {
    std::lock_guard lock{g_contents_mutex};
    g_contents = read;
    g_contents_keys = std::move(keys);
}

bool WriteBeside(const Game& game) {
    if (game.id.empty()) {
        return true;
    }
    const std::string at = game.Folder() + "/beside.txt";
    std::vector<std::string> files = game.addon_files;
    if (!game.update.empty()) {
        files.insert(files.begin(), game.update);
    }
    if (!game.update_folder.empty()) {
        files.insert(files.begin(), game.update_folder);
    }
    if (!game.addon_folder.empty()) {
        files.push_back(game.addon_folder + "/"); // (the "/" at its end says which of the two folders it is)
    }
    if (files.empty()) {
        return !Exists(at) || std::remove(OnCard(at).c_str()) == 0;
    }
    MakeFolders(game.Folder());
    std::FILE* f = std::fopen(OnCard(at).c_str(), "wb");
    if (!f) {
        return false;
    }
    bool ok = true;
    for (const std::string& file : files) {
        ok = std::fprintf(f, "%s\n", (Nup::RemoteNamed(file) ? file : OnCard(file)).c_str()) > 0 && ok;
    }
    return std::fclose(f) == 0 && ok;
}

std::uint64_t RomfsBytes(const std::string& card_path) {
    struct stat st;
    const std::string path = OnCard(card_path);
    if (stat(path.c_str(), &st) != 0) {
        return 0;
    }
    if (!S_ISDIR(st.st_mode)) {
        return static_cast<std::uint64_t>(st.st_size);
    }
    std::uint64_t all = 0;
    for (int k = 0; k < 64; ++k) {
        char name[8];
        std::snprintf(name, sizeof name, "/%02d", k);
        if (stat((path + name).c_str(), &st) != 0) {
            break;
        }
        all += static_cast<std::uint64_t>(st.st_size);
    }
    return all;
}

bool IsGameFolder(const std::string& card_path) {
    return (Exists(card_path + "/exefs/main") || Exists(card_path + "/exefs.nsp")) &&
           (Exists(card_path + "/romfs.bin") || IsFolder(card_path + "/romfs")
            || Exists(card_path + "/rom32.map") // (a 32-bit game prepared: its files read from its NSP, extract.h's StartPrepare)
            || Exists(card_path + "/romfs.map") // (a 64-bit game prepared, the same way: read by the stand-in module)
           );
}

std::string FolderNameFor(const std::string& title, const std::string& fallback) {
    // Only printable ASCII is kept: the console's card refuses some characters in a name (U+A789, the "êž‰" titles use for a
    // colon, and Japanese ones were seen refused), and which are refused isn't known. A colon, or a look-alike of one, is
    // " -"; anything else not ASCII is left out (and a run of spaces is one).
    std::string name;
    auto put = [&name](char ch) {
        if (ch == ' ' && (name.empty() || name.back() == ' ')) {
            return;
        }
        if (name.size() < 80) {
            name += ch;
        }
    };
    for (std::size_t at = 0; at < title.size();) {
        const unsigned char lead = static_cast<unsigned char>(title[at]);
        const std::size_t len = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
        char32_t code = lead < 0x80 ? lead : 0xFFFD; // (a byte that isn't UTF-8 is left out)
        if (len > 1 && at + len <= title.size()) {
            code = lead & (0x7F >> len);
            for (std::size_t k = 1; k < len; ++k) {
                code = (code << 6) | (static_cast<unsigned char>(title[at + k]) & 0x3F);
            }
        }
        at += len > 1 && at + len <= title.size() ? len : 1;
        if (code == U':' || code == 0xA789 || code == 0xFF1A || code == 0xFE13 || code == 0x2236) {
            put(' ');
            put('-');
            put(' ');
        } else if (code >= 0x20 && code < 0x7F && !std::strchr("\\/*?\"<>|", static_cast<char>(code))) {
            put(static_cast<char>(code));
        } else if (code == 0x3000 || code == 0xA0) { // (wide and no-break spaces)
            put(' ');
        } else if (code >= 0xC0 && code <= 0xFF && code != 0xD7 && code != 0xF7) { // (Latin-1's letters: Ã© is e)
            static const char kPlain[] = "AAAAAAACEEEEIIIIDNOOOOO_OUUUUYTsaaaaaaaceeeeiiiidnooooo_ouuuuyty";
            put(kPlain[code - 0xC0]);
        }
    }
    name = Trim(name);
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }
    while (!name.empty() && (name[0] == '.' || name[0] == ' ')) {
        name.erase(0, 1);
    }
    return name.empty() ? fallback : name;
}

bool CardTakesName(const std::string& card_path) {
    const std::string path = OnCard(card_path);
    if (mkdir(path.c_str(), 0777) != 0) {
        return false;
    }
    rmdir(path.c_str());
    return true;
}

int CountGames(const std::string& card_path) {
    std::vector<Find> finds;
    std::set<std::string> taken;
    std::vector<Other> others;
    FindGames(card_path.empty() ? "/" : card_path, 0, false, finds, taken, &others);
    int count = static_cast<int>(others.size());
    for (const Find& find : finds) {
        // (as ScanGames has it: files that only look like parts count when they are a container)
        Nup::Info info;
        std::string error;
        count += find.found.called_nup || (Nup::Read(find.found.parts, info, error), info.container);
    }
    return count;
}

bool RemoveGame(const Game& game) {
    bool ok = true;
    for (const Game::Part& part : game.parts) {
        ok = std::remove(OnCard(part.path).c_str()) == 0 && ok;
    }
    if (ok && !game.own_folder.empty()) {
        rmdir(OnCard(game.own_folder).c_str()); // (refused when anything else is in it: then it stays)
    }
    return ok;
}

bool RemoveWithParts(const std::string& card_path) {
    std::vector<Nup::Part> parts = Nup::PartsOf(OnCard(card_path));
    if (parts.empty()) {
        return std::remove(OnCard(card_path).c_str()) == 0;
    }
    bool ok = true;
    for (const Nup::Part& part : parts) {
        ok = std::remove(part.path.c_str()) == 0 && ok;
    }
    if (ok && IsFolder(card_path)) {
        rmdir(OnCard(card_path).c_str()); // (a folder of parts: refused when anything else is in it)
    }
    return ok;
}

Game FolderGame(const std::string& card_path) {
    return ReadFolderGame(card_path);
}

std::vector<Game> RemoteFiles(const std::vector<std::pair<std::string, std::uint64_t>>& files) {
    std::vector<Game> games, nsps;
    for (const auto& [path, size] : files) {
        Game game;
        game.path = path;
        game.file = path.substr(path.rfind('/') + 1);
        game.size = size;
        game.parts.push_back({path, size});
        if (EndsWith(path, ".nup")) {
            game.form = Game::Form::Nup;
            Nup::Info info;
            std::string error;
            if (Nup::Read(std::vector<Nup::Part>{{path, size}}, info, error)) {
                game.title_id = info.title_id;
                game.id = Hex16(info.title_id);
                game.title = Flat(info.title);
                game.publisher = Flat(info.publisher);
                game.version = Flat(info.display_version);
                if (!info.icon.empty() && !Exists(std::string{kCache} + "/" + game.id + ".jpg")) {
                    MakeFolders(kCache);
                    if (std::FILE* out = std::fopen(OnCard(std::string{kCache} + "/" + game.id + ".jpg").c_str(), "wb")) {
                        std::fwrite(info.icon.data(), 1, info.icon.size(), out);
                        std::fclose(out);
                    }
                }
            } else {
                game.error = error;
            }
            if (game.title.empty()) {
                game.title = PlainName(game.file);
            }
            game.kind = game.title_id == 0 ? 0 : (game.title_id >> 56) == 0x04 ? 2 : 3;
            games.push_back(std::move(game));
            continue;
        }
        game.form = Game::Form::Nsp;
        std::vector<unsigned char> head(static_cast<std::size_t>(std::min<std::uint64_t>(size, 0x10000)));
        Nup::Reader reader{{{path, size}}};
        if (head.empty() || !reader.ReadAt(0, head.data(), head.size())) {
            head.clear();
        }
        NspHead(game, head, 1);
        nsps.push_back(std::move(game));
    }
    TakeNsps(nsps, games);
    return games;
}

std::vector<Game> ScanGames(const std::string& games_folder, bool only_there) {
    std::vector<Game> games;
    std::vector<Find> finds;
    std::set<std::string> taken;
    std::vector<Other> others;
    FindGames(games_folder, kDeepest, false, finds, taken, &others);

    // What was read before: a line for each container (name, size, time, then what it said).
    const std::string cache_path = std::string{kCache} + "/library.txt";
    std::map<std::string, std::vector<std::string>> known;
    if (std::FILE* f = std::fopen(OnCard(cache_path).c_str(), "rb")) {
        char line[2048];
        while (std::fgets(line, sizeof line, f)) {
            // (the line's end only is taken off: its last fields are empty for a game that can
            // be started, and the tabs between them are what makes them nine)
            std::string text = line;
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
                text.pop_back();
            }
            std::vector<std::string> fields = Split(text, '\t');
            if (fields.size() >= 9) {
                known[fields[0]] = std::move(fields);
            }
        }
        std::fclose(f);
    }

    bool changed = false;
    std::vector<std::vector<std::string>> lines;
    for (Find& find : finds) {
        Game game;
        game.path = CardPath(find.found.given);
        game.file = game.path.substr(game.path.rfind('/') + 1);
        game.own_folder = std::move(find.own_folder);
        game.size = find.found.size;
        bool there = false;
        for (const Nup::Part& part : find.found.parts) {
            game.parts.push_back({CardPath(part.path), part.size});
            struct stat st;
            if (stat(part.path.c_str(), &st) == 0) {
                there = true;
                game.mtime = std::max(game.mtime, static_cast<std::int64_t>(st.st_mtime));
            } else if (std::FILE* f = std::fopen(part.path.c_str(), "rb")) {
                // (a name the card won't look up, that it opens all the same: ask the open file for its facts)
                there = true;
                if (fstat(fileno(f), &st) == 0) {
                    game.mtime = std::max(game.mtime, static_cast<std::int64_t>(st.st_mtime));
                    if (game.size == 0) {
                        game.size = static_cast<std::uint64_t>(st.st_size);
                    }
                }
                std::fclose(f);
            }
        }
        if (!there && !find.found.parts.empty()) {
            there = true; // (the folder listing had it: its read says why it can't be opened)
        }
        if (!there) {
            continue;
        }
        const std::string size_text = std::to_string(game.size), time_text = std::to_string(game.mtime);
        const auto it = known.find(game.path);
        // (one that couldn't be read is read again: what was in the way may be gone, or it was this menu that couldn't)
        if (it != known.end() && it->second[1] == size_text && it->second[2] == time_text && it->second[8].empty()) {
            const std::vector<std::string>& k = it->second;
            game.id = k[3];
            game.title_id = std::strtoull(k[3].c_str(), nullptr, 16);
            game.title = k[4];
            game.publisher = k[5];
            game.version = k[6];
            game.note = k[7];
            game.error = k[8];
        } else {
            Nup::Info info;
            std::string error;
            const bool read = Nup::Read(find.found.parts, info, error);
            if (!info.container && !find.found.called_nup) {
                // Files that look like the parts of something ("x.001", "x.002"; "0", "1" in a
                // folder) and aren't called a container's: an archive in volumes, a program's
                // own data. Only a container among those is a game.
                continue;
            }
            changed = true;
            if (read) {
                game.title_id = info.title_id;
                game.id = Hex16(info.title_id);
                game.title = Flat(info.title);
                game.publisher = Flat(info.publisher);
                game.version = Flat(info.display_version);
                if (info.updates != 0) {
                    game.note = std::to_string(info.updates) + (info.updates == 1 ? " update" : " updates");
                }
                if (info.addons != 0) {
                    game.note += (game.note.empty() ? "" : ", ") + std::to_string(info.addons) +
                                 (info.addons == 1 ? " DLC" : " DLCs");
                }
                if (!info.icon.empty()) {
                    MakeFolders(kCache);
                    if (std::FILE* out = std::fopen(OnCard(std::string{kCache} + "/" + game.id + ".jpg").c_str(), "wb")) {
                        std::fwrite(info.icon.data(), 1, info.icon.size(), out);
                        std::fclose(out);
                    }
                }
            } else {
                game.error = WithAsciiHint(error, game.path);
            }
        }
        if (game.title.empty()) {
            // (the file's own name without ".nup"; of parts, what their names have in common, or their folder's name)
            game.title = find.found.name.empty() ? game.file : PlainName(find.found.name + ".x");
        }
        lines.push_back({game.path, size_text, time_text, game.id, game.title, game.publisher, game.version, game.note, game.error});
        // (a NUP holds a native game or an enhanced edition: which, is told by its id; told for sure once it is unpacked)
        game.kind = game.title_id == 0 ? 0 : (game.title_id >> 56) == 0x04 ? 2 : 3;
        games.push_back(std::move(game));
    }
    // the game folders and the NSP files; an NSP that is an update (its id ends 800) goes with its game's, when that is here
    std::vector<Game> nsps;
    std::set<std::string> updates_only;
    for (const Other& other : others) {
        if (other.folder) {
            games.push_back(ReadFolderGame(other.path));
            if (other.update_only) {
                updates_only.insert(other.path);
            }
        } else if (PackedNamed(other.path)) {
            Game packed = ReadNspGame(other.path);
            const bool card = packed.card_dump;
            packed.error = std::string{"compressed file ("} + (card ? "XCZ" : "NSZ") + "): unpack it to " + (card ? "XCI" : "NSP") + " on a computer first (nsz -D)";
            games.push_back(std::move(packed)); // (not among the NSPs: it is no game's update)
        } else {
            nsps.push_back(ReadNspGame(other.path, other.parts, other.parts_folder));
        }
    }
    // nx2-layered's game folders (/nx2/<name>/: exefs/ and romfs.bin, direct.txt), read where they are
    if (games_folder != "/nx2" && !only_there) {
        for (const std::string& name : ListFolders("/nx2")) {
            const std::string at = "/nx2/" + name;
            if (name[0] != '.' && IsGameFolder(at)) {
                games.push_back(ReadFolderGame(at));
            }
        }
    }
    PairFolders(games, games_folder, updates_only);
    TakeNsps(nsps, games, games_folder);
    for (Game& game : games) {
        // (an update or add-on content in an NSP, and its game unpacked: nothing here puts the two together)
        if (game.form == Game::Form::Nsp && !game.contents.empty() && !game.error.empty() && !PackedNamed(game.path) &&
            std::none_of(game.contents.begin(), game.contents.end(), [](const Content& c) { return c.kind == Content::Base; })) {
            const Content& c = game.contents[0];
            const std::uint64_t of = (c.title & ~0xFFFull) - (c.kind == Content::Addon ? 0x1000 : 0);
            if (std::any_of(games.begin(), games.end(), [&](const Game& g) { return g.form == Game::Form::Folder && (g.title_id & ~0xFFFull) == of; })) {
                game.error = std::string{c.kind == Content::Update ? "update" : "add-on content"} + " NSP of an unpacked game: unpack it too, or use the game's NSP";
            }
        }
        if (game.form == Game::Form::Folder || game.form == Game::Form::Nsp) {
            NameFromFolder(game, games_folder);
        }
        game.error = WithAsciiHint(std::move(game.error), game.path);
    }
    if ((changed || lines.size() != known.size()) && !only_there) {
        MakeFolders(kCache);
        if (std::FILE* f = std::fopen(OnCard(cache_path).c_str(), "wb")) {
            for (const auto& fields : lines) {
                for (std::size_t k = 0; k < fields.size(); ++k) {
                    std::fprintf(f, "%s%s", k ? "\t" : "", Flat(fields[k]).c_str());
                }
                std::fputc('\n', f);
            }
            std::fclose(f);
        }
    }
    // One entry for one game: a NUP, NSP or game card's dump of a game whose folder is here already goes with the folder
    // (the first of them, when there are several), to be deleted when the user says so.
    for (Game& folder : games) {
        if (folder.form != Game::Form::Folder || !folder.title_id) {
            continue;
        }
        for (Game& other : games) {
            if (other.form != Game::Form::Folder && other.title_id && other.error.empty() && !other.want &&
                (other.title_id & ~0xFFFull) == (folder.title_id & ~0xFFFull)) {
                // (a prepared game's NSP is the one its files are read from: shown as the folder, never offered for deleting)
                if (!folder.prepared) {
                    folder.dups.push_back(other);
                }
                other.title_id = ~0ull; // (taken: dropped below)
            }
        }
        if (!folder.dups.empty()) {
            std::uint64_t size = 0;
            for (const Game& d : folder.dups) {
                size += d.size;
            }
            folder.note += " - Duplicate archive (" + HumanSize(size) + ")";
        }
    }
    games.erase(std::remove_if(games.begin(), games.end(), [](const Game& g) { return g.title_id == ~0ull; }), games.end());
    std::sort(games.begin(), games.end(), [](const Game& a, const Game& b) {
        const std::string x = Lower(a.title), y = Lower(b.title);
        return x != y ? x < y : a.file < b.file;
    });
    return games;
}

std::uint32_t FolderColorOf(const std::string& said) {
    if (said.size() == 7 && said[0] == '#') {
        return static_cast<std::uint32_t>(std::strtoul(said.c_str() + 1, nullptr, 16));
    }
    for (const FolderColor& fc : kFolderColors) {
        if (Lower(said) == Lower(fc.name)) {
            return fc.rgb;
        }
    }
    return kFolderColors[0].rgb;
}

namespace {

/// How much of a pixel (x, y, its middle at +0.5) a rounded rectangle covers: four samples.
float Cover(float x, float y, float x0, float y0, float x1, float y1, float r) {
    int in = 0;
    for (const float dy : {0.25f, 0.75f}) {
        for (const float dx : {0.25f, 0.75f}) {
            const float px = x + dx, py = y + dy;
            if (px < x0 || px > x1 || py < y0 || py > y1) {
                continue;
            }
            const float cx = px < x0 + r ? x0 + r - px : px > x1 - r ? px - (x1 - r) : 0.0f;
            const float cy = py < y0 + r ? y0 + r - py : py > y1 - r ? py - (y1 - r) : 0.0f;
            in += cx * cx + cy * cy <= r * r ? 1 : 0;
        }
    }
    return in / 4.0f;
}

/// A folder of a colour, drawn on a soft tile of the same colour: the picture of a folder that has none of its own.
void FolderPicture(std::uint32_t rgb, std::vector<SwitchFrontend::Ui::u32>& px, int size, std::uint32_t tile = 0) {
    const float R = static_cast<float>((rgb >> 16) & 0xFF), G = static_cast<float>((rgb >> 8) & 0xFF), B = static_cast<float>(rgb & 0xFF);
    // (the tile's colour: the style's, when it gave one, else the folder's own, very light)
    const bool own = (tile & 0x1000000u) != 0;
    const float TR = own ? static_cast<float>((tile >> 16) & 0xFF) : 255.0f, TG = own ? static_cast<float>((tile >> 8) & 0xFF) : 255.0f,
                TB = own ? static_cast<float>(tile & 0xFF) : 255.0f;
    const float tk = own ? 0.0f : 1.0f;
    px.assign(static_cast<std::size_t>(size) * size, 0);
    const float s = size / 256.0f;
    const auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float fx = static_cast<float>(x), fy = static_cast<float>(y);
            // the tile: the colour, very light, a little darker downwards (or the style's tile, a little darker downwards)
            const float t = fy / size;
            const float k = tk * (0.16f + 0.08f * t);
            const float dim = own ? 1.0f - 0.08f * t : 1.0f;
            float r = mix(TR, R, k) * dim, g = mix(TG, G, k) * dim, b = mix(TB, B, k) * dim;
            const auto over = [&](float cover, float cr, float cg, float cb) {
                r = mix(r, cr, cover), g = mix(g, cg, cover), b = mix(b, cb, cover);
            };
            // its shadow, the back with its tab, a sheet of paper, the front
            over(0.25f * Cover(fx, fy, 40 * s, 80 * s, 222 * s, 214 * s, 16 * s), R * 0.35f, G * 0.35f, B * 0.35f);
            const float back = 0.78f;
            over(Cover(fx, fy, 34 * s, 56 * s, 112 * s, 92 * s, 10 * s), R * back, G * back, B * back);
            over(Cover(fx, fy, 34 * s, 70 * s, 222 * s, 204 * s, 14 * s), R * back, G * back, B * back);
            over(Cover(fx, fy, 50 * s, 80 * s, 206 * s, 170 * s, 6 * s), 250, 250, 246);
            const float lift = 0.12f * (1.0f - std::min(1.0f, std::max(0.0f, (fy - 96 * s) / (110 * s))));
            over(Cover(fx, fy, 26 * s, 96 * s, 230 * s, 208 * s, 14 * s), mix(R, 255, lift), mix(G, 255, lift), mix(B, 255, lift));
            over(0.55f * Cover(fx, fy, 34 * s, 100 * s, 222 * s, 104 * s, 2 * s), mix(R, 255, 0.5f), mix(G, 255, 0.5f), mix(B, 255, 0.5f));
            px[static_cast<std::size_t>(y) * size + x] = SwitchFrontend::Ui::MakeColor(static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g),
                                                                                       static_cast<std::uint8_t>(b));
        }
    }
}

} // namespace

std::string FolderIconName(const std::string& folder) {
    std::string name = folder;
    for (char& ch : name) {
        if (std::strchr("/\\:*?\"<>|", ch) != nullptr) {
            ch = '_';
        }
    }
    return name;
}

namespace {
DiscIconReader g_disc_icon = nullptr;

/// A plugin's disc's icon, from its banner (what it needs of the disc kept in the game's folder by the reader).
bool DiscIconCached(Game& game) {
    if (!g_disc_icon) {
        return false;
    }
    std::string why;
    game.anim = g_disc_icon(game.path, game.Folder(), why);
    if (!game.anim) {
        return false;
    }
    game.anim->Draw(0, game.icon, game.icon_size);
    game.anim_frame = 0;
    return !game.icon.empty();
}
} // namespace

void SetDiscIconReader(DiscIconReader read) {
    g_disc_icon = read;
}

void LoadIcon(Game& game, int& budget) {
    if (game.icon_tried || budget <= 0 ||
        (game.id.empty() && game.form != Game::Form::Homebrew && game.form != Game::Form::Group && game.form != Game::Form::Plugin)) {
        return;
    }
    game.icon_tried = true;
    --budget;
    SwitchFrontend::Ui::Image image;
    if (game.form == Game::Form::Group) {
        // (a folder's own picture, when one was put for it: /nx2-flow/folders/<its name>.png or .jpg, square)
        const std::string base = std::string{kFolderIcons} + "/" + FolderIconName(game.title);
        for (const char* ext : {".png", ".jpg"}) {
            if (Images::LoadFile(OnCard(base + ext), image, 256) && image.w == image.h && image.w > 0) {
                game.icon_size = image.w;
                game.icon = std::move(image.px);
                return;
            }
        }
        // (none: a folder, drawn, of its colour)
        ++budget;
        FolderPicture(game.tint, game.icon, 128, game.tile);
        game.icon_size = 128;
        return;
    }
    if (game.form == Game::Form::Plugin && game.banner_icon && DiscIconCached(game)) {
        return; // (a disc's: its banner's icon)
    }
    if (game.form == Game::Form::Homebrew || game.form == Game::Form::Plugin) {
        // (its icon, a JPEG in its NRO's assets; a plugin's game: its program's)
        if (game.icon_bytes == 0 || game.icon_bytes > (4u << 20)) {
            return;
        }
        std::vector<std::uint8_t> jpeg(static_cast<std::size_t>(game.icon_bytes));
        if (std::FILE* f = std::fopen(OnCard(game.form == Game::Form::Plugin ? game.launcher : game.path).c_str(), "rb")) {
            const bool ok = std::fseek(f, static_cast<long>(game.icon_at), SEEK_SET) == 0 && std::fread(jpeg.data(), 1, jpeg.size(), f) == jpeg.size();
            std::fclose(f);
            if (ok && Images::LoadMemory(jpeg.data(), jpeg.size(), image, 256)) {
                game.icon_size = image.w;
                game.icon = std::move(image.px);
            }
        }
        return;
    }
    if (Images::LoadFile(OnCard(std::string{kCache} + "/" + game.id + ".jpg"), image, 256) && image.w == image.h) {
        game.icon_size = image.w;
        game.icon = std::move(image.px);
    }
}

namespace {

/// One NRO's title, author, version and where its icon is (its assets: "ASET" after the program, nro's size at 0x18).
bool ReadNro(const std::string& card_path, Game& out) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return false;
    }
    std::uint8_t head[0x80] = {};
    bool ok = std::fread(head, 1, sizeof head, f) == sizeof head && std::memcmp(head + 0x10, "NRO0", 4) == 0;
    if (ok) {
        std::uint32_t size = 0;
        std::memcpy(&size, head + 0x18, 4);
        std::uint8_t aset[0x38] = {};
        if (std::fseek(f, static_cast<long>(size), SEEK_SET) == 0 && std::fread(aset, 1, sizeof aset, f) == sizeof aset &&
            std::memcmp(aset, "ASET", 4) == 0) {
            std::uint64_t icon_off = 0, icon_size = 0, nacp_off = 0, nacp_size = 0;
            std::memcpy(&icon_off, aset + 0x08, 8), std::memcpy(&icon_size, aset + 0x10, 8);
            std::memcpy(&nacp_off, aset + 0x18, 8), std::memcpy(&nacp_size, aset + 0x20, 8);
            out.icon_at = size + icon_off;
            out.icon_bytes = icon_size;
            if (nacp_size >= 0x4000 && nacp_size < (1u << 20)) {
                std::vector<std::uint8_t> nacp(static_cast<std::size_t>(nacp_size));
                if (std::fseek(f, static_cast<long>(size + nacp_off), SEEK_SET) == 0 && std::fread(nacp.data(), 1, nacp.size(), f) == nacp.size()) {
                    Nup::FromNacp(nacp, out.title, out.publisher, out.version);
                }
            }
        }
    }
    std::fclose(f);
    return ok;
}

} // namespace

bool NroFacts(const std::string& card_path, Game& out) {
    return ReadNro(card_path, out);
}

std::vector<Game> ScanHomebrew() {
    return ScanHomebrewIn("/switch", 3);
}

bool AppFolder(const std::string& card_path) {
    const std::size_t slash = card_path.rfind('/');
    const std::string name = slash == std::string::npos ? card_path : card_path.substr(slash + 1);
    return !name.empty() && Exists(card_path + "/" + name + ".nro");
}

std::string StarFile(const std::string& card_path) {
    const std::size_t slash = card_path.rfind('/');
    if (slash == std::string::npos) {
        return "." + card_path + ".star";
    }
    return card_path.substr(0, slash) + "/." + card_path.substr(slash + 1) + ".star";
}

bool MoveOnCard(const std::string& from, const std::string& to) {
    if (from.empty() || to.empty() || from == to || Exists(to) || (to.size() > from.size() && to.rfind(from + "/", 0) == 0)) {
        return false; // (not over another, and not into itself)
    }
    return std::rename(OnCard(from).c_str(), OnCard(to).c_str()) == 0;
}

bool RemoveEmptyFolder(const std::string& card_path) {
    return rmdir(OnCard(card_path).c_str()) == 0;
}

std::vector<Game> ScanHomebrewIn(const std::string& in, int depth) {
    const std::string folder = in.size() > 1 && in.back() == '/' ? in.substr(0, in.size() - 1) : in;
    std::vector<Game> out;
    const auto add = [&](const std::string& path, const std::string& name) {
        if (name.size() < 5 || Lower(name.substr(name.size() - 4)) != ".nro") {
            return;
        }
        // (the game loader, which needs a game to be given it, and this menu)
        if (path == kGameNro || path == kMenuNro || Lower(name) == "nx2-game.nro" || Lower(name) == "nx2-flow.nro" ||
            Lower(name) == "nxflow.nro") {
            return;
        }
        Game g;
        g.form = Game::Form::Homebrew;
        g.path = path;
        g.file = name;
        if (!ReadNro(path, g)) {
            return;
        }
        if (g.title.empty()) {
            g.title = name.substr(0, name.size() - 4);
        }
        struct stat st {};
        if (stat(OnCard(path).c_str(), &st) == 0) {
            g.size = static_cast<std::uint64_t>(st.st_size);
        }
        g.star = Exists(StarFile(path));
        out.push_back(std::move(g));
    };
    // (a folder's NROs; then its folders', but not a program's own folder's nor a hidden one's, `depth` levels down)
    const std::function<void(const std::string&, int)> walk = [&](const std::string& dir, int level) {
        std::vector<std::string> files;
        const std::vector<std::string> folders = ListFolders(dir.empty() ? "/" : dir, &files);
        for (const std::string& f : files) {
            add(dir + "/" + f, f);
        }
        if (level >= depth || (level > 0 && AppFolder(dir))) {
            return;
        }
        for (const std::string& d : folders) {
            if (!d.empty() && d[0] != '.') {
                walk(dir + "/" + d, level + 1);
            }
        }
    };
    walk(folder == "/" ? std::string{} : folder, 0);
    std::sort(out.begin(), out.end(), [](const Game& a, const Game& b) { return Lower(a.title) < Lower(b.title); });
    return out;
}

std::vector<std::string> ModSets(const Game& game) {
    return ListFolders(game.Folder() + "/modsets");
}

std::vector<std::string> SaveSlots(const Game& game) {
    return ListFolders(game.Folder() + "/saves");
}

std::string SlotFolder(const Game& game, const std::string& slot) {
    return slot.empty() || slot == "default" ? game.Folder() + "/save" : game.Folder() + "/saves/" + slot;
}

namespace {

// A patch file's name without what makes it one: "<hex>" of "<hex>.ips", ".ips32", or either with ".off" after it. Empty when
// it isn't one. `off`: it has the ".off".
std::string PatchStem(const std::string& file, bool& off) {
    std::string name = Lower(file);
    off = EndsWith(name, ".off");
    if (off) {
        name.resize(name.size() - 4);
    }
    if (EndsWith(name, ".ips32")) {
        name.resize(name.size() - 6);
    } else if (EndsWith(name, ".ips")) {
        name.resize(name.size() - 4);
    } else {
        return {};
    }
    if (name.empty() || name.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return {};
    }
    return name;
}

// What a patch folder's name says it is one of: its own group.txt's first line ("none": no group), else its name's words.
std::string PatchGroup(const std::string& folder, const std::string& name) {
    if (std::FILE* f = std::fopen(OnCard(folder + "/group.txt").c_str(), "rb")) {
        char line[64] = "";
        const bool read = std::fgets(line, sizeof line, f) != nullptr;
        std::fclose(f);
        std::string said = read ? line : "";
        while (!said.empty() && (said.back() == '\n' || said.back() == '\r' || said.back() == ' ')) {
            said.pop_back();
        }
        if (!said.empty()) {
            return Lower(said) == "none" ? std::string{} : said;
        }
    }
    const std::string low = Lower(name);
    if (low.find("fps") != std::string::npos || low.find("framerate") != std::string::npos || low.find("frame-rate") != std::string::npos) {
        return "frame rate";
    }
    if (low.find("4k") != std::string::npos) {
        return "resolution";
    }
    // (a number of three or four digits with a "p" after it: 720p, 1080p, 1440p, 2160p)
    for (std::size_t at = 0; at < low.size(); ++at) {
        std::size_t end = at;
        while (end < low.size() && low[end] >= '0' && low[end] <= '9') {
            ++end;
        }
        const bool digits_start = at == 0 || low[at - 1] < '0' || low[at - 1] > '9';
        if (digits_start && end - at >= 3 && end - at <= 4 && end < low.size() && low[end] == 'p') {
            return "resolution";
        }
        at = end > at ? end - 1 : at;
    }
    return {};
}

} // namespace

bool PatchNameFits(const std::string& file, const std::string& build_id) {
    bool off = false;
    const std::string stem = PatchStem(file, off);
    if (stem.empty() || stem.size() > build_id.size() || build_id.compare(0, stem.size(), stem) != 0) {
        return false;
    }
    // (what the name leaves out of the id must be its zeros at the end)
    return build_id.find_first_not_of('0', stem.size()) == std::string::npos;
}

std::vector<PatchFolder> PatchFolders(const std::string& patches_dir, const std::vector<std::string>& build_ids, bool loose) {
    std::vector<PatchFolder> out;
    const auto look = [&](const std::string& path, const std::string& name) {
        PatchFolder p;
        p.name = name;
        p.path = path;
        std::vector<std::string> files;
        ListFolders(path, &files);
        int fits = 0;
        for (const std::string& f : files) {
            bool off = false;
            if (PatchStem(f, off).empty()) {
                continue;
            }
            if (off && std::find(files.begin(), files.end(), f.substr(0, f.size() - 4)) != files.end()) {
                continue; // (an old copy, off, beside the same file on: the one on is what counts)
            }
            (off ? p.off : p.on)++;
            for (const std::string& id : build_ids) {
                if (PatchNameFits(f, id)) {
                    ++fits;
                    break;
                }
            }
        }
        p.matching = build_ids.empty() ? -1 : fits;
        if (!name.empty()) {
            p.group = PatchGroup(path, name);
        }
        return p;
    };
    if (loose) {
        if (PatchFolder p = look(patches_dir, {}); p.on + p.off > 0) {
            out.push_back(std::move(p));
        }
    }
    for (const std::string& sub : ListFolders(patches_dir)) {
        if (sub.empty() || sub[0] == '.') {
            continue;  // (the game loader passes over a folder whose name begins with a dot)
        }
        if (PatchFolder p = look(patches_dir + "/" + sub, sub); p.on + p.off > 0) {
            out.push_back(std::move(p));
        }
    }
    return out;
}

bool SwitchPatches(const PatchFolder& folder, bool on, std::string& why) {
    std::vector<std::string> files;
    ListFolders(folder.path, &files);
    bool ok = true;
    for (const std::string& f : files) {
        bool off = false;
        if (PatchStem(f, off).empty() || off == !on) {
            continue;  // (not a patch, or already as wanted)
        }
        const std::string to = on ? f.substr(0, f.size() - 4) : f + ".off";
        if (Exists(folder.path + "/" + to)) {
            if (on) {
                continue; // (this file is there on as well: on already)
            }
            // (an old copy, off, in the way: kept, renamed aside, as <name>.off.prev, .prev2...)
            std::string aside = folder.path + "/" + to + ".prev";
            for (int n = 2; Exists(aside) && n < 100; ++n) {
                aside = folder.path + "/" + to + ".prev" + std::to_string(n);
            }
            if (std::rename(OnCard(folder.path + "/" + to).c_str(), OnCard(aside).c_str()) != 0) {
                why = "could not rename " + folder.path + "/" + to + " (" + std::strerror(errno) + ")";
                ok = false;
                continue;
            }
        }
        if (std::rename(OnCard(folder.path + "/" + f).c_str(), OnCard(folder.path + "/" + to).c_str()) != 0) {
            why = "could not rename " + folder.path + "/" + f + " (" + std::strerror(errno) + ")";
            ok = false;
        }
    }
    return ok;
}

std::vector<std::string> GameBuildIds(const Game& game) {
    std::vector<std::string> ids;
    if (game.form != Game::Form::Folder || game.OnUsb()) {
        return ids;  // (only a game folder on the card has its modules where they can be read)
    }
    static const char* const kModules[] = {"main", "subsdk0", "subsdk1", "subsdk2", "subsdk3", "subsdk4", "subsdk5",
                                           "subsdk6", "subsdk7", "subsdk8", "subsdk9", "sdk"};
    for (const char* module : kModules) {
        std::FILE* f = std::fopen(OnCard(game.path + "/exefs/" + module).c_str(), "rb");
        if (!f) {
            continue;
        }
        unsigned char head[0x60] = {};
        const bool read = std::fread(head, 1, sizeof head, f) == sizeof head;
        std::fclose(f);
        if (!read || std::memcmp(head, "NSO0", 4) != 0) {
            continue;
        }
        // (an NSO's module id, its build id, is at 0x40: 32 bytes)
        char hex[65];
        for (int k = 0; k < 32; ++k) {
            std::snprintf(hex + 2 * k, 3, "%02x", head[0x40 + k]);
        }
        ids.emplace_back(hex, 64);
    }
    return ids;
}

std::string CleanSlotName(const std::string& typed) {
    std::string name;
    for (const char ch : typed) {
        const bool fine = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' ||
                          ch == '_' || ch == '.';
        if (!fine || name.size() >= 32 || (ch == ' ' && !name.empty() && name.back() == ' ')) {
            continue; // (what is left out may leave two spaces together: one is kept)
        }
        name += ch;
    }
    // (a folder's name neither begins nor ends with a space or a dot on this kind of card)
    while (!name.empty() && (name.back() == ' ' || name.back() == '.')) {
        name.pop_back();
    }
    std::size_t first = 0;
    while (first < name.size() && (name[first] == ' ' || name[first] == '.')) {
        ++first;
    }
    name = name.substr(first);
    return Lower(name) == "default" ? std::string{} : name;
}

namespace {

bool CopyFileAtomic(const std::string& src_path, const std::string& dst_path,
                    const std::string& name, std::vector<char>& block, std::string& error) {
    std::FILE* in = std::fopen(src_path.c_str(), "rb");
    if (!in) {
        error = "could not read " + name;
        return false;
    }
    const std::string tmp_path = dst_path + ".tmp";
    std::FILE* out = std::fopen(tmp_path.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        error = "could not write " + name;
        return false;
    }
    bool ok = true;
    for (;;) {
        const std::size_t got = std::fread(block.data(), 1, block.size(), in);
        if (got == 0) {
            ok = std::ferror(in) == 0;
            break;
        }
        if (std::fwrite(block.data(), 1, got, out) != got) {
            ok = false;
            break;
        }
    }
    std::fclose(in);
    if (ok && (std::fflush(out) != 0 || std::ferror(out) != 0)) {
        ok = false;
    }
    if (std::fclose(out) != 0) {
        ok = false;
    }
    if (!ok) {
        std::remove(tmp_path.c_str());
        error = "could not copy " + name + " (check free SD card space)";
        return false;
    }
    if (std::rename(tmp_path.c_str(), dst_path.c_str()) != 0) {
        const int err = errno;
        bool renamed = false, removed = false;
        // Horizon OS (fsFsRenameFile) and Windows refuse rename() onto an existing file.
        if (err == EEXIST
#ifdef _WIN32
            || err == EACCES
#endif
        ) {
            if (std::remove(dst_path.c_str()) == 0) {
                removed = true;
                renamed = std::rename(tmp_path.c_str(), dst_path.c_str()) == 0;
            }
        }
        if (!renamed) {
            // (With the old file already gone, the whole new copy is all there is of it: kept, under its ".tmp" name.)
            if (!removed) {
                std::remove(tmp_path.c_str());
            }
            error = removed ? "copied " + name + ", but rename failed (kept as " + name + ".tmp)"
                            : "could not copy " + name + " (check free SD card space)";
            return false;
        }
    }
    return true;
}

} // namespace

bool CopyFolder(const std::string& from_card_path, const std::string& to_card_path, std::string& error) {
    MakeFolders(to_card_path);
    std::vector<std::string> files;
    const std::vector<std::string> folders = ListFolders(from_card_path, &files);
    std::vector<char> block(1 << 20);
    for (const std::string& name : files) {
        if (!CopyFileAtomic(OnCard(from_card_path + "/" + name), OnCard(to_card_path + "/" + name),
                            name, block, error)) {
            return false;
        }
    }
    for (const std::string& name : folders) {
        if (!CopyFolder(from_card_path + "/" + name, to_card_path + "/" + name, error)) {
            return false;
        }
    }
    return true;
}

bool RemoveFolder(const std::string& card_path) {
    std::vector<std::string> files;
    const std::vector<std::string> folders = ListFolders(card_path, &files);
    bool ok = true;
    for (const std::string& name : files) {
        ok = std::remove(OnCard(card_path + "/" + name).c_str()) == 0 && ok;
    }
    for (const std::string& name : folders) {
        ok = RemoveFolder(card_path + "/" + name) && ok;
    }
    return rmdir(OnCard(card_path).c_str()) == 0 && ok;
}

// ---------------------------------------------------------------- save manager (backups of a slot)

std::string BackupsFolder(const Game& game) {
    return game.Folder() + "/save-backups";
}

std::string BackupStamp(std::time_t when) {
    std::tm tm{};
    if (!gmtime_r(&when, &tm)) {
        return std::string{};
    }
    char buf[32];
    if (!std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", &tm)) {
        return std::string{};
    }
    return buf;
}

namespace {

// A backup's name as (stamp, k) for a stable newest-first order: "20261202-030405" â†’ (â€¦, 1), "â€¦-2" â†’ (â€¦, 2). The plain
// name sorts wrongly past a tenth backup in the same second ("-9" > "-10"), so the number is read out.
std::pair<std::string, int> BackupOrder(const std::string& name) {
    const std::size_t dash = name.rfind('-');
    // (the stamp itself has a dash; a suffix only follows a 15-char stamp and a second dash)
    if (dash == 15 && name.size() > 16) {
        bool digits = true;
        for (std::size_t k = 16; k < name.size(); ++k) {
            digits = digits && name[k] >= '0' && name[k] <= '9';
        }
        if (digits) {
            return {name.substr(0, 15), std::atoi(name.c_str() + 16)};
        }
    }
    return {name, 1};
}

// Where a restore's staging and set-aside copies live: `<game>/save-backups/.restore`. It is out of <game>/saves and
// lfs-saves, so a set-aside copy never shows up as a slot that could be chosen or deleted; and it holds no .meta, so it
// is never listed as a backup.
std::string RestoreArea(const Game& game) {
    return BackupsFolder(game) + "/.restore";
}

// A name for a slot's folder that is safe as one path part and tells two folders apart. A FNV-1a hash of the whole path
// is always kept at the end: a readable head alone would let "slot 2" and "slot_2" share a name.
std::string SlotTag(const std::string& folder) {
    std::string head;
    for (const char ch : folder) {
        const bool fine = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
                          ch == '.';
        head += fine ? ch : '_';
    }
    if (head.size() > 80) {
        head = head.substr(0, 80);
    }
    std::uint32_t hash = 2166136261u; // (the same path gives the same name every time)
    for (const char ch : folder) {
        hash = (hash ^ static_cast<std::uint8_t>(ch)) * 16777619u;
    }
    char buf[16];
    std::snprintf(buf, sizeof buf, "%08x", hash);
    return head + "-" + buf;
}

// A free set-aside name in the restore area, so an earlier restore's copy is kept rather than overwritten.
std::string FreeAside(const std::string& base) {
    if (!Exists(base)) {
        return base;
    }
    for (int k = 2;; ++k) {
        const std::string name = base + "-" + std::to_string(k);
        if (!Exists(name)) {
            return name;
        }
    }
}

} // namespace

std::vector<std::string> ListBackups(const Game& game) {
    std::vector<std::string> files;
    std::vector<std::string> names = ListFolders(BackupsFolder(game), &files);
    // (only a backup that was fully made counts: its sidecar holds the slot, and it is written last; a copy cut off
    // before that is left out rather than offered as something to put back)
    std::vector<std::string> out;
    for (const std::string& name : names) {
        // (a name with a leading dot is the restore area or something else set aside, never a backup)
        if (name.empty() || name[0] == '.') {
            continue;
        }
        if (!BackupSlot(game, name).empty()) {
            out.push_back(name);
        }
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        const auto [sa, ka] = BackupOrder(a);
        const auto [sb, kb] = BackupOrder(b);
        return sa != sb ? sa > sb : ka > kb;
    });
    return out;
}

std::string BackupSlot(const Game& game, const std::string& backup) {
    const Settings meta = ReadSettings(BackupsFolder(game) + "/" + backup + ".meta");
    const auto it = meta.find("slot");
    return it == meta.end() ? std::string{} : it->second;
}

std::string BackupFrom(const Game& game, const std::string& backup) {
    const Settings meta = ReadSettings(BackupsFolder(game) + "/" + backup + ".meta");
    const auto it = meta.find("folder");
    return it == meta.end() ? std::string{} : it->second;
}

std::string BackupWhen(const Game& game, const std::string& backup) {
    const Settings meta = ReadSettings(BackupsFolder(game) + "/" + backup + ".meta");
    const auto it = meta.find("when");
    return it == meta.end() ? std::string{} : it->second;
}

bool MakeBackup(const Game& game, const std::string& slot, const std::string& from_folder, std::string& name,
                std::string& error) {
    name.clear();
    if (!IsFolder(from_folder)) {
        error = "the slot has no saved data to back up";
        return false;
    }
    std::vector<std::string> files;
    if (ListFolders(from_folder, &files).empty() && files.empty()) {
        // (nothing saved yet: a backup of nothing would only be offered to put back over a slot that has since filled)
        error = "the slot has nothing saved yet";
        return false;
    }
    const std::string stamp = BackupStamp(std::time(nullptr));
    if (stamp.empty()) {
        error = "the time couldn't be read";
        return false;
    }
    // (a backup made twice in the same second: the later one gets a -2, -3 ... so neither is lost)
    const std::string folder = BackupsFolder(game);
    std::string candidate = stamp;
    for (int k = 2; Exists(folder + "/" + candidate) || Exists(folder + "/" + candidate + ".meta"); ++k) {
        candidate = stamp + "-" + std::to_string(k);
    }
    if (!CopyFolder(from_folder, folder + "/" + candidate, error)) {
        RemoveFolder(folder + "/" + candidate); // (a half-written backup is not kept)
        return false;
    }
    Settings meta;
    meta["slot"] = slot.empty() || slot == "default" ? "default" : slot;
    meta["folder"] = from_folder; // (the game loader's slots and LayeredFS's have the same names, in folders of their own)
    meta["when"] = stamp;
    meta["title"] = game.title;
    if (!WriteSettings(folder + "/" + candidate + ".meta", meta)) {
        RemoveFolder(folder + "/" + candidate);
        error = "the backup's note couldn't be written";
        return false;
    }
    name = candidate;
    return true;
}

bool RecoverSlot(const Game& game, const std::string& folder) {
    const std::string base = RestoreArea(game) + "/" + SlotTag(folder);
    const std::string pending = base + ".pending";
    // (a restore cut off between moving the slot aside and putting the backup in place: the slot's own saves are still
    // in `.pending`, and the slot itself is gone; put them back rather than leave nothing there)
    if (!IsFolder(folder) && IsFolder(pending)) {
        return rename(OnCard(pending).c_str(), OnCard(folder).c_str()) == 0;
    }
    return true;
}

namespace {

// Whether `folder` is one of this game's own slots of saved data, as the menu locates them: the game loader's (`save`,
// `saves/<name>`) or LayeredFS's (`lfs-save`, `lfs-saves/<name>`, nx2-layered's `save-lfs`, `save-lfs-<name>`). A restore
// moves the folder it is given aside and puts a copy in its place, so it is only ever done to a folder that is one of these:
// the folder comes from what a backup's note says, and a note that names anything else (a path that climbs out of the
// game's folder with `..`, or another game's) must not have a folder moved aside for it.
bool IsSlotFolder(const Game& game, const std::string& folder) {
    if (folder.empty() || folder.find('\\') != std::string::npos || folder.find("//") != std::string::npos ||
        folder.back() == '/') {
        return false;
    }
    // (a `..` or `.` part reaches outside the folder it is meant to be under, or is a name no slot has)
    for (std::size_t at = 0; at < folder.size();) {
        const std::size_t end = folder.find('/', at);
        const std::string part = folder.substr(at, end == std::string::npos ? end : end - at);
        if (part == "." || part == "..") {
            return false;
        }
        if (end == std::string::npos) {
            break;
        }
        at = end + 1;
    }
    // (`root` alone, or `root/<name>` with the one name a slot has: no '/' in it)
    const auto under = [](const std::string& rest, const std::string& root, bool named) {
        if (rest == root) {
            return !named;
        }
        const std::string head = root + "/";
        return rest.size() > head.size() && rest.compare(0, head.size(), head) == 0 &&
               rest.find('/', head.size()) == std::string::npos;
    };
    const std::string own = game.Folder();
    if (folder.compare(0, own.size() + 1, own + "/") == 0) {
        const std::string rest = folder.substr(own.size() + 1);
        if (under(rest, "save", false) || under(rest, "saves", true) || under(rest, "lfs-save", false) ||
            under(rest, "lfs-saves", true)) {
            return true;
        }
    }
    // (nx2-layered's own folder of a game: its slots are beside its files, save-lfs and save-lfs-<name>)
    if (game.Nx2Layered() && folder.compare(0, game.path.size() + 1, game.path + "/") == 0) {
        const std::string rest = folder.substr(game.path.size() + 1);
        return rest == "save-lfs" ||
               (rest.size() > 9 && rest.compare(0, 9, "save-lfs-") == 0 && rest.find('/') == std::string::npos);
    }
    return false;
}

} // namespace

std::vector<std::string> ListAsides(const Game& game, const std::string& folder) {
    std::vector<std::string> out;
    const std::string tag = SlotTag(folder);
    const std::string head = tag + ".old";
    std::vector<std::string> files;
    for (const std::string& name : ListFolders(RestoreArea(game), &files)) {
        // (a set-aside copy of this slot's saves: <tag>.old, then <tag>.old-2, <tag>.old-3 ... as they were made; a
        // `.pending` is a copy a restore was cut off with, `.new` one that couldn't be put in place: not listed)
        if (name.compare(0, head.size(), head) != 0) {
            continue;
        }
        const std::string number = name.substr(head.size());
        if (number.empty() ||
            (number[0] == '-' && number.size() > 1 && number.find_first_not_of("0123456789", 1) == std::string::npos)) {
            out.push_back(name);
        }
    }
    // (the newest first: the higher number was made later)
    std::sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) {
        const auto n = [&](const std::string& name) {
            return name.size() > head.size() ? std::atoi(name.c_str() + head.size() + 1) : 1;
        };
        return n(a) > n(b);
    });
    return out;
}

bool RestoreAside(const Game& game, const std::string& folder, std::string& error) {
    if (!IsSlotFolder(game, folder)) {
        error = "that isn't one of this game's slots of saved data";
        return false;
    }
    const std::string base = RestoreArea(game) + "/" + SlotTag(folder);
    const std::string staging = base + ".new";
    const std::string pending = base + ".pending";
    // (a restore cut off between moving the slot aside and putting a copy in its place: the slot is gone and its own saves
    // wait as `.pending`. Putting them back is the recovery itself.)
    if (!IsFolder(folder) && IsFolder(pending)) {
        const std::size_t slash = folder.rfind('/');
        if (slash != std::string::npos) {
            MakeFolders(folder.substr(0, slash));
        }
        if (rename(OnCard(pending).c_str(), OnCard(folder).c_str()) != 0) {
            error = "the slot's saves couldn't be put back";
            return false;
        }
        return true;
    }
    const std::vector<std::string> asides = ListAsides(game, folder);
    if (asides.empty()) {
        error = "there are no saves from before to put back";
        return false;
    }
    RemoveFolder(staging); // (an earlier copy that couldn't be put in place)
    if (IsFolder(staging)) {
        error = "an earlier copy couldn't be cleared";
        return false;
    }
    // (a leftover `.pending` with the slot there: an earlier restore got its copy in but was cut off before it set the
    // slot's own saves aside; keep them as a `.old` rather than overwrite them)
    if (IsFolder(pending) && IsFolder(folder)) {
        rename(OnCard(pending).c_str(), OnCard(FreeAside(base + ".old")).c_str());
    }
    // (the newest copy is put back. It stays where it is, so what is in the slot now is kept beside it in its turn: nothing
    // is deleted here either)
    if (!CopyFolder(RestoreArea(game) + "/" + asides.front(), staging, error)) {
        RemoveFolder(staging);
        return false;
    }
    const bool had_old = IsFolder(folder);
    if (had_old && rename(OnCard(folder).c_str(), OnCard(pending).c_str()) != 0) {
        RemoveFolder(staging);
        error = "the slot's current data couldn't be moved aside";
        return false;
    }
    if (rename(OnCard(staging).c_str(), OnCard(folder).c_str()) != 0) {
        if (had_old) {
            rename(OnCard(pending).c_str(), OnCard(folder).c_str());
        }
        RemoveFolder(staging);
        error = "the saves from before couldn't be put in place";
        return false;
    }
    if (had_old) {
        rename(OnCard(pending).c_str(), OnCard(FreeAside(base + ".old")).c_str());
    }
    return true;
}


bool RestoreBackup(const Game& game, const std::string& backup, const std::string& to_folder, std::string& error) {
    if (backup.empty() || backup[0] == '.' || backup.find('/') != std::string::npos) {
        error = "that isn't a backup";
        return false;
    }
    const std::string from = BackupsFolder(game) + "/" + backup;
    if (!IsFolder(from)) {
        error = "the backup isn't there";
        return false;
    }
    if (BackupSlot(game, backup).empty()) {
        error = "the backup wasn't fully made (its note is missing)";
        return false;
    }
    if (to_folder.empty()) {
        error = "the backup doesn't say which slot it is from";
        return false;
    }
    if (!IsSlotFolder(game, to_folder)) {
        error = "the backup's note doesn't name one of this game's slots: it can't be put back";
        return false;
    }
    const std::string to = to_folder;
    // (the slot's own saves are moved to `.pending` in the game's restore area, off <game>/saves so they never show up as
    // a slot; once the backup is in place they are kept as `.old` beside it, so a wrong choice can be undone. They are
    // never deleted. RecoverSlot puts a `.pending` back if a cut-off restore left the slot gone.)
    const std::string base = RestoreArea(game) + "/" + SlotTag(to);
    const std::string staging = base + ".new";
    const std::string pending = base + ".pending";
    RemoveFolder(staging); // (an earlier cut-off restore's copy, if any)
    if (IsFolder(staging)) {
        error = "an earlier restore's copy couldn't be cleared";
        return false;
    }
    // (a slot moved aside by a cut-off restore, and the slot is gone now: bring it back before this one)
    if (!RecoverSlot(game, to)) {
        error = "the slot's saves couldn't be brought back from beside it";
        return false;
    }
    // (a leftover `.pending` with the slot now present: an earlier restore got the backup in but was cut off before it
    // set the old saves aside; keep them as `.old` rather than overwrite them)
    if (IsFolder(pending) && IsFolder(to)) {
        rename(OnCard(pending).c_str(), OnCard(FreeAside(base + ".old")).c_str());
    }
    if (!CopyFolder(from, staging, error)) {
        RemoveFolder(staging);
        return false;
    }
    const bool had_old = IsFolder(to);
    if (had_old && rename(OnCard(to).c_str(), OnCard(pending).c_str()) != 0) {
        RemoveFolder(staging);
        error = "the slot's current data couldn't be moved aside";
        return false;
    }
    if (rename(OnCard(staging).c_str(), OnCard(to).c_str()) != 0) {
        // (the backup's copy couldn't be put in place: the slot gets its own saves back)
        if (had_old) {
            rename(OnCard(pending).c_str(), OnCard(to).c_str());
        }
        RemoveFolder(staging);
        error = "the backup couldn't be put in place";
        return false;
    }
    if (had_old) {
        // (the slot's saves from before this restore, kept beside the slot's new ones; it is fine to leave them as
        // `.pending` if this fails, the next restore sets them aside then)
        rename(OnCard(pending).c_str(), OnCard(FreeAside(base + ".old")).c_str());
    }
    return true;
}

bool DeleteBackup(const Game& game, const std::string& backup) {
    if (backup.empty() || backup[0] == '.' || backup.find('/') != std::string::npos) {
        return false; // (not a backup: the restore area, or a name that would reach outside the folder)
    }
    const std::string folder = BackupsFolder(game);
    const std::string dir = folder + "/" + backup;
    const std::string meta = dir + ".meta";
    if (IsFolder(dir) && !RemoveFolder(dir)) {
        // (what is left of it can't be put back as a whole one: its sidecar is set apart under a name no listing reads,
        // so the remains stay out of the list until a later delete finishes the job)
        rename(OnCard(meta).c_str(), OnCard(meta + ".incomplete").c_str());
        return false;
    }
    if (Exists(meta) && std::remove(OnCard(meta).c_str()) != 0) {
        return false;
    }
    if (Exists(meta + ".incomplete")) {
        std::remove(OnCard(meta + ".incomplete").c_str()); // (a set-apart sidecar from an earlier failed delete)
    }
    return true;
}

} // namespace Flow
