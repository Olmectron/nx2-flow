// SPDX-License-Identifier: GPL-2.0-or-later

// A game's report (report.h). Everything in it is read from files already on the card: the game's own folder
// (/nx2-flow/<title id>: game.cfg, log.txt, crash.txt, layered-log.txt) and what the library knows of the game. The logs are
// the game loader's and LayeredFS's own, which hold no personal data (crash.txt says so as it is written); the report adds
// nothing from the console: no serial number, no user's name, no account.

#include "report.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>
#include <vector>

#include <sys/stat.h>

#ifndef NX2FLOW_VERSION
#define NX2FLOW_VERSION "dev"
#endif

namespace Flow {
namespace {

constexpr std::size_t kLineMost = 300;     // (a line longer than this is cut: a log's lines of bytes in hex can be long)
constexpr std::size_t kTailLines = 80;     // (the last lines of a log: where it ended)
constexpr std::size_t kFactLines = 60;     // (the lines that say what the game is and how it was set up)
constexpr std::size_t kTroubleLines = 40;  // (the lines that say something went wrong, each kind once)

// What a log's lines are read for: those that say what was started and how, those that say what went wrong, and the end.
struct LogLook {
    bool found{};
    std::int64_t mtime{};
    std::vector<std::string> head;  // (crash.txt: its own header, above its line of dashes)
    std::vector<std::string> facts;
    std::vector<std::string> trouble;
    std::deque<std::string> tail;
    std::size_t lines{};
    // What the report's own header says, when the log tells it.
    std::string loader, main_build, display_version, ended, record, written;
};

bool StartsWith(const std::string& s, const char* with) { return s.compare(0, std::strlen(with), with) == 0; }

std::string Lower(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return s;
}

// (what follows a word in a line, to its end or to `until`)
std::string After(const std::string& line, const char* word, char until = 0) {
    const std::size_t at = line.find(word);
    if (at == std::string::npos) {
        return {};
    }
    std::string rest = line.substr(at + std::strlen(word));
    if (until) {
        rest = rest.substr(0, rest.find(until));
    }
    const std::size_t from = rest.find_first_not_of(' ');
    return from == std::string::npos ? std::string{} : rest.substr(from);
}

// The lines that tell what the game is and how it was started: the game loader's own kinds of line, as log.c and game.c
// write them, and LayeredFS's. The calls, the system calls and the watch's lines (most of a log) are left out.
bool FactLine(const std::string& line) {
    static const char* const kKinds[] = {"[nsp]", "[game]", "[compat]", "[nx2]", "[mods]", "[overlay]", "[save]", "[start]", "[rom]",
                                         "[patch]", "[ips]", "[lfs]", "[layered]"};
    for (const char* kind : kKinds) {
        if (StartsWith(line, kind)) {
            return true;
        }
    }
    return StartsWith(line, "[load] done");
}

bool TroubleLine(const std::string& line) {
    static const char* const kWords[] = {"abort", "error", "fail", "refused", "missing", "not found", "fault", "panic", "couldn't",
                                         "could not", "can't", "cannot", "unknown", "stuck", "2168-", "2011-", "2001-"};
    const std::string low = Lower(line);
    // (a call's name is no trouble: "_ZN2nn4diag...AbortObserver" is the game asking for its own abort's handler)
    if (StartsWith(low, "[call]") || StartsWith(low, "[from]")) {
        return false;
    }
    for (const char* word : kWords) {
        if (low.find(word) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// (a line of trouble said once by its kind: its first words, the numbers in it left out, so that the same refusal at many
// addresses counts once)
std::string TroubleKind(const std::string& line) {
    std::string kind;
    for (char ch : line.substr(0, 70)) {
        // (a digit, or a hex letter right after one: an address or a size)
        const bool hex_letter = ((ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) && !kind.empty() && kind.back() == '#';
        if ((ch >= '0' && ch <= '9') || hex_letter) {
            if (kind.empty() || kind.back() != '#') {
                kind += '#';
            }
            continue;
        }
        kind += ch;
    }
    return kind;
}

LogLook ReadLog(const std::string& card_path, bool crash_file) {
    LogLook look;
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return look;
    }
    look.found = true;
    struct stat st {};
    if (stat(OnCard(card_path).c_str(), &st) == 0) {
        look.mtime = static_cast<std::int64_t>(st.st_mtime);
    }
    bool in_head = crash_file;
    std::set<std::string> kinds;
    std::size_t trouble_more = 0;
    static char buf[4096];
    while (std::fgets(buf, sizeof buf, f)) {
        std::string line = buf;
        const bool whole = !line.empty() && line.back() == '\n';
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
            line.pop_back();
        }
        if (!whole) {  // (the rest of a line longer than the buffer: passed over)
            int ch;
            while ((ch = std::fgetc(f)) != EOF && ch != '\n') {
            }
        }
        if (line.size() > kLineMost) {
            line.resize(kLineMost);
            line += " ...";
        }
        if (in_head) {
            if (StartsWith(line, "-----")) {
                in_head = false;
            } else if (!line.empty() && !StartsWith(line, "To report this")) {
                look.head.push_back(line);
                if (StartsWith(line, "ended:")) {
                    look.ended = After(line, "ended:");
                } else if (StartsWith(line, "written:")) {
                    look.written = After(line, "written:");
                } else if (StartsWith(line, "console's record:")) {
                    look.record = After(line, "console's record:");
                }
            }
            continue;
        }
        look.lines++;
        if (look.loader.empty() && line.find("game loader ") != std::string::npos && StartsWith(line, "[nx2]")) {
            look.loader = After(line, "game loader ");
        }
        if (look.main_build.empty() && StartsWith(line, "[game] main:")) {
            look.main_build = After(line, "build ", ')');
        }
        if (look.display_version.empty() && line.find("display version") != std::string::npos) {
            look.display_version = After(line, "\"", '"');
        }
        if (FactLine(line) && look.facts.size() < kFactLines) {
            look.facts.push_back(line);
        } else if (TroubleLine(line)) {
            if (kinds.insert(TroubleKind(line)).second && look.trouble.size() < kTroubleLines) {
                look.trouble.push_back(line);
            } else {
                trouble_more++;
            }
        }
        look.tail.push_back(line);
        if (look.tail.size() > kTailLines) {
            look.tail.pop_front();
        }
    }
    std::fclose(f);
    if (trouble_more) {
        look.trouble.push_back("(" + std::to_string(trouble_more) + " more lines like these, or of the same kind, left out)");
    }
    return look;
}

std::string When(std::int64_t t) {
    if (!t) {
        return "not known";
    }
    const std::time_t when = static_cast<std::time_t>(t);
    std::tm tm{};
    char buf[40] = "";
    if (gmtime_r(&when, &tm)) {
        std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S UTC", &tm);
    }
    return buf;
}

const char* FormName(const Game& game) {
    switch (game.form) {
    case Game::Form::Nup:
        return "NUP file";
    case Game::Form::Nsp:
        return "NSP or XCI file";
    case Game::Form::Folder:
        return "game folder";
    case Game::Form::Installed:
        return "installed title";
    default:
        return "other";
    }
}

void Section(std::string& out, const std::string& title) {
    out += "\n== " + title + " ";
    out += std::string(title.size() < 70 ? 70 - title.size() : 4, '=');
    out += "\n";
}

void Lines(std::string& out, const std::vector<std::string>& lines, const char* none) {
    if (lines.empty()) {
        out += std::string{"  "} + none + "\n";
    }
    for (const std::string& line : lines) {
        out += line + "\n";
    }
}

void LogSections(std::string& out, const std::string& name, const LogLook& look) {
    Section(out, name + ": what was started");
    Lines(out, look.facts, "(none of these lines)");
    Section(out, name + ": what went wrong");
    Lines(out, look.trouble, "(nothing said to have gone wrong)");
    Section(out, name + ": its last " + std::to_string(look.tail.size()) + " of " + std::to_string(look.lines) + " lines");
    Lines(out, std::vector<std::string>(look.tail.begin(), look.tail.end()), "(empty)");
}

} // namespace

std::string GameReportText(const Game& game, const std::string& started_by, std::time_t now) {
    const std::string folder = game.Folder();
    const LogLook crash = ReadLog(folder + "/crash.txt", true);
    const LogLook log = ReadLog(folder + "/log.txt", false);
    const LogLook layered = ReadLog(folder + "/layered-log.txt", false);
    // (crash.txt is of a run before the last one when the console closed it for a fault: it is written as the game next starts)
    const LogLook& facts_from = log.found ? log : crash;

    std::string out;
    out += "nx2-flow game report (menu " NX2FLOW_VERSION ")\n";
    out += "made:            " + When(static_cast<std::int64_t>(now)) + " (the console's clock)\n";
    const std::string name = game.own_title.empty() ? game.title : game.title + " (named " + game.own_title + " here)";
    out += "game:            " + (name.empty() ? std::string{"(no name)"} : name) + "\n";
    out += "title id:        " + (game.id.empty() ? std::string{"not known"} : game.id) + "\n";
    std::string version = game.version;
    if (version.empty()) {
        version = facts_from.display_version.empty() ? crash.display_version : facts_from.display_version;
    }
    out += "version:         " + (version.empty() ? std::string{"not known"} : version) + "\n";
    if (!game.note.empty()) {
        out += "with:            " + game.note + "\n";
    }
    out += "kept as:         " + std::string{FormName(game)} + ", " + HumanSize(game.size) + (game.Remote() ? " (on a USB drive or a PC)" : "") + "\n";
    const std::string build = !facts_from.main_build.empty() ? facts_from.main_build : crash.main_build;
    out += "main's build id: " + (build.empty() ? std::string{"not known (in no log yet)"} : build) + "\n";
    out += "started with:    " + started_by + "\n";
    const std::string loader = !log.loader.empty() ? log.loader : crash.loader;
    out += "game loader:     " + (loader.empty() ? std::string{"not known (in no log yet)"} : loader) + "\n";
    if (crash.found) {
        out += "last crash:      " + (crash.ended.empty() ? std::string{"recorded"} : crash.ended) + "\n";
        if (!crash.record.empty()) {
            out += "                 " + crash.record + "\n";
        }
        out += "                 (crash.txt written " + (crash.written.empty() ? When(crash.mtime) : crash.written) + ")\n";
    } else {
        out += "last crash:      none recorded\n";
    }
    out += "detailed log:    " + std::string{Exists(folder + "/debug") ? "on" : "off"} + "\n";

    Section(out, "game.cfg");
    const Settings cfg = ReadSettings(folder + "/game.cfg");
    std::vector<std::string> cfg_lines;
    for (const std::string& key : SettingsOrder(folder + "/game.cfg")) {
        if (const auto at = cfg.find(key); at != cfg.end()) {
            cfg_lines.push_back(key + "=" + at->second);
        }
    }
    Lines(out, cfg_lines, "(none: every setting as it is by default)");

    Section(out, "patches on (exefs_patches)");
    std::vector<std::string> patches;
    for (const PatchFolder& p : PatchFolders(folder + "/exefs_patches", {}, true)) {
        if (p.on > 0) {
            patches.push_back("  " + (p.name.empty() ? std::string{"(loose files)"} : p.name) + ": " + std::to_string(p.on) + " on");
        }
    }
    Lines(out, patches, "(none)");

    if (crash.found) {
        Section(out, "crash.txt: its header");
        Lines(out, crash.head, "(none)");
        LogSections(out, "crash.txt", crash);
    }
    if (log.found) {
        LogSections(out, "log.txt (the last run)", log);
    }
    if (layered.found) {
        Section(out, "layered-log.txt: its last " + std::to_string(layered.tail.size()) + " lines");
        Lines(out, std::vector<std::string>(layered.tail.begin(), layered.tail.end()), "(empty)");
    }
    if (!crash.found && !log.found && !layered.found) {
        out += "\nThis game has no log yet: start it once, then make the report again.\n";
    }
    out += "\n(The whole logs are in " + folder + "/: crash.txt and log.txt. Attach them too when a report asks for more.)\n";
    return out;
}

std::string WriteGameReport(const Game& game, const std::string& started_by, std::string& why) {
    if (game.id.empty()) {
        why = "The game's title id isn't known: it has no folder of its own to read logs from.";
        return {};
    }
    const std::time_t now = std::time(nullptr);
    const std::string text = GameReportText(game, started_by, now);
    MakeFolders(kReports);
    const std::string stamp = BackupStamp(now);
    const std::string path = std::string{kReports} + "/" + game.id + "-" + (stamp.empty() ? std::string{"report"} : stamp) + ".txt";
    std::FILE* f = std::fopen(OnCard(path).c_str(), "wb");
    if (!f) {
        why = "Could not write " + path + ".";
        return {};
    }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) != 0 || !ok) {
        std::remove(OnCard(path).c_str());
        why = "Could not write all of " + path + " (is the card full?).";
        return {};
    }
    return path;
}

} // namespace Flow
