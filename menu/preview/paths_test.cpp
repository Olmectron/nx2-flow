// SPDX-License-Identifier: GPL-2.0-or-later

// Host unit tests for where nx2-flow keeps its files on the card:
//   - a new card uses /config/nx2-flow/ and /switch/nx2-flow/;
//   - a card that already has /nx2-flow/ with our files keeps that folder;
//   - an empty leftover /nx2-flow/ is not enough to keep the old layout;
//   - the loader's helper finds a game's folder the same way.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include "library.h"
#include "nx2_paths.h"

namespace {

int g_checked = 0;
int g_failed = 0;
std::string g_tmp;

void Check(bool held, const std::string& what) {
    ++g_checked;
    if (!held) {
        ++g_failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

void MakeDir(const std::string& path) {
    std::string at;
    for (char c : path) {
        at.push_back(c);
        if (c == '/') {
            mkdir(at.c_str(), 0777);
        }
    }
    mkdir(path.c_str(), 0777);
}

bool WriteFile(const std::string& path, const std::string& text) {
    const std::size_t slash = path.rfind('/');
    if (slash != std::string::npos) {
        MakeDir(path.substr(0, slash));
    }
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = text.empty() || std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

bool PathExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool IsDir(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

void RemoveTree(const std::string& path) {
    // The pretend cards are small: `rm -rf` is enough here.
    const std::string cmd = "rm -rf \"" + path + "\"";
    std::system(cmd.c_str());
}

std::string Card(const std::string& name) {
    const std::string at = g_tmp + "/" + name;
    RemoveTree(at);
    MakeDir(at);
    return at;
}

void ExpectNew(const std::string& where) {
    Check(std::string{Flow::kHome} == "/switch/nx2-flow", where + ": kHome is /switch/nx2-flow");
    Check(std::string{Flow::kDefaultGames} == "/switch/nx2-flow/games", where + ": default games");
    Check(std::string{Flow::kConfig} == "/config/nx2-flow", where + ": kConfig");
    Check(std::string{Flow::kMenuCfg} == "/config/nx2-flow/menu.cfg", where + ": menu.cfg");
    Check(std::string{Flow::kCovers} == "/config/nx2-flow/covers", where + ": covers");
    Check(std::string{Flow::kCache} == "/config/nx2-flow/cache", where + ": cache");
    Check(std::string{Flow::kTransferLog} == "/config/nx2-flow/transfer.log", where + ": transfer.log");
}

void ExpectLegacy(const std::string& where) {
    Check(std::string{Flow::kHome} == "/nx2-flow", where + ": kHome is /nx2-flow");
    Check(std::string{Flow::kDefaultGames} == "/nx2-flow/games", where + ": default games");
    Check(std::string{Flow::kConfig} == "/nx2-flow", where + ": kConfig");
    Check(std::string{Flow::kMenuCfg} == "/nx2-flow/menu.cfg", where + ": menu.cfg");
    Check(std::string{Flow::kCovers} == "/nx2-flow/covers", where + ": covers");
    Check(std::string{Flow::kCache} == "/nx2-flow/cache", where + ": cache");
    Check(std::string{Flow::kTransferLog} == "/nx2-flow/transfer.log", where + ": transfer.log");
}

} // namespace

int main() {
    char tmpl[] = "/tmp/nx2-flow-paths-XXXXXX";
    if (!mkdtemp(tmpl)) {
        std::printf("could not make a temporary folder\n");
        return 1;
    }
    g_tmp = tmpl;

    // A new card: nothing of ours at the root.
    {
        const std::string card = Card("fresh");
        Flow::SetCardRoot(card);
        ExpectNew("fresh card");
        Check(!nx2_flow_legacy_used(card.c_str()), "fresh card: legacy helper is clear");
        Flow::MakeFolders(Flow::kDefaultGames);
        Flow::WriteSettings(Flow::kMenuCfg, {{"style", "Showroom"}});
        Check(IsDir(card + "/switch/nx2-flow/games"), "fresh card: games folder made under /switch/nx2-flow");
        Check(PathExists(card + "/config/nx2-flow/menu.cfg"), "fresh card: menu.cfg written under /config/nx2-flow");
        Check(!PathExists(card + "/nx2-flow"), "fresh card: no folder made at the card's root");
        char home[64];
        Check(nx2_flow_game_home(home, sizeof home, card.c_str(), "0400f00000001000") == 0 &&
                  std::string{home} == "/switch/nx2-flow/0400f00000001000",
              "fresh card: a game's folder is under /switch/nx2-flow");
    }

    // An empty leftover /nx2-flow/ is not enough to keep the old layout.
    {
        const std::string card = Card("empty-legacy");
        MakeDir(card + "/nx2-flow");
        Flow::SetCardRoot(card);
        ExpectNew("empty leftover /nx2-flow");
        Check(!nx2_flow_legacy_used(card.c_str()), "empty leftover /nx2-flow: helper is clear");
    }

    // A card that already has the old settings file keeps the old layout.
    {
        const std::string card = Card("legacy-cfg");
        WriteFile(card + "/nx2-flow/menu.cfg", "style=Coverflow\n");
        Flow::SetCardRoot(card);
        ExpectLegacy("legacy menu.cfg");
        Flow::WriteSettings(Flow::kMenuCfg, {{"style", "Coverflow"}, {"theme", "light"}});
        Check(PathExists(card + "/nx2-flow/menu.cfg"), "legacy menu.cfg: settings stay there");
        Check(!PathExists(card + "/config/nx2-flow/menu.cfg"), "legacy menu.cfg: nothing written under /config");
    }

    // A card that already has the old games folder keeps the old layout.
    {
        const std::string card = Card("legacy-games");
        MakeDir(card + "/nx2-flow/games");
        Flow::SetCardRoot(card);
        ExpectLegacy("legacy games folder");
    }

    // A game's folder already at the old path is found there, even for that game alone.
    {
        const std::string card = Card("legacy-title");
        MakeDir(card + "/nx2-flow/0400f00000001000");
        Flow::SetCardRoot(card);
        ExpectLegacy("legacy game folder");
        char home[64];
        Check(nx2_flow_game_home(home, sizeof home, card.c_str(), "0400f00000001000") == 0 &&
                  std::string{home} == "/nx2-flow/0400f00000001000",
              "legacy game folder: that game stays under /nx2-flow");
        Check(nx2_flow_game_home(home, sizeof home, card.c_str(), "0400f00000002000") == 0 &&
                  std::string{home} == "/nx2-flow/0400f00000002000",
              "legacy game folder: a new game is kept with the others");
    }


    // A copy of .layered at the old path, kept so nx2-layered sees it, is not the old layout.
    {
        const std::string card = Card("layered-lock");
        WriteFile(card + "/nx2-flow/.layered", "nx2-flow layered 1\n");
        WriteFile(card + "/config/nx2-flow/.layered", "nx2-flow layered 1\n");
        Flow::SetCardRoot(card);
        ExpectNew("LayeredFS lock at /nx2-flow/.layered");
        Check(!nx2_flow_legacy_used(card.c_str()), "LayeredFS lock: helper is clear");
    }

    // next.txt is read from the old place first, then from the config folder.
    {
        const std::string card = Card("next-old");
        WriteFile(card + "/nx2-flow/next.txt", "sdmc:/nx2-flow/games/Old.nup\n");
        WriteFile(card + "/config/nx2-flow/next.txt", "sdmc:/switch/nx2-flow/games/New.nup\n");
        FILE* f = nx2_flow_open_next(card.c_str(), "r");
        Check(f != nullptr, "next.txt: opened the old file when both were there");
        char line[128] = {};
        Check(f && std::fgets(line, sizeof line, f) && std::strstr(line, "Old.nup"),
              "next.txt: the old file is the one read");
        if (f) {
            std::fclose(f);
        }
        const std::string only = Card("next-new");
        WriteFile(only + "/config/nx2-flow/next.txt", "sdmc:/switch/nx2-flow/games/New.nup\n");
        f = nx2_flow_open_next(only.c_str(), "r");
        line[0] = 0;
        Check(f && std::fgets(line, sizeof line, f) && std::strstr(line, "New.nup"),
              "next.txt: the new file is read when the old one isn't there");
        if (f) {
            std::fclose(f);
        }
    }

    RemoveTree(g_tmp);
    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed ? 1 : 0;
}
