// SPDX-License-Identifier: GPL-2.0-or-later
// How NSP and XCI files are found and told apart, on a PC: the library (source/library.cpp) and what reads each file's content metas
// (source/extract.cpp's Contents) on a pretend card of tools/make_nsp_card.py's. `make nspscantest` builds it all and runs it.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "extract.h"
#include "library.h"

// (the 32-bit module the menu has built in: not asked for here)
extern "C" const unsigned char kRom32Nso[1] = {}, kRom32NsoEnd[1] = {};

namespace {
int g_checks = 0, g_failed = 0, g_reads = 0;
std::string g_keys;
void Check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

bool Read(const std::string& path, std::vector<Flow::Content>& out, std::string& error) {
    ++g_reads;
    std::vector<Extract::Held> held;
    if (!Extract::Contents(path, g_keys, held, error)) {
        return false;
    }
    for (const Extract::Held& h : held) {
        out.push_back({h.title, h.version, h.kind});
    }
    return true;
}

struct Want {
    const char *path, *id, *title, *update;
    int dlc;
    std::size_t parts;
    bool starts;
    long long version; // (its update's)
    const char* update_folder = "";
    const char* addon_folder = "";
};
const Want kWanted[] = {
    {"Plain/one.nsp", "0100000000010000", "one", "Plain/a new.nsp", 2, 1, true, 131072},
    {"Folders/Base/game.nsp", "0100000000020000", "Folders", "Folders/Update/x.nsp", 2, 1, true, 65536},
    {"Whole/All.nsp", "0100000000030000", "All", "", 1, 1, true, 65536},
    {"Named/Game [0100000000040000].nsp", "0100000000040000", "Named", "Named/Game update [0100000000040000].nsp", 0, 1, true, 65536},
    {"Parts/G.nsp.001", "0100000000050000", "G", "Parts/U.nsp.00", 0, 2, true, 65536},
    {"Big 1.0 [0100000000060000].nsp", "0100000000060000", "Big 1.0", "", 0, 2, true, -1},
    {"Stray/S.nsp", "0100000000070000", "S", "", 0, 1, true, -1},
    {"Mod/M.nsp", "0100000000080000", "M", "", 0, 1, true, -1},
    {"Card/dump.xci", "0100000000090000", "dump", "Card/u.nsp", 0, 1, true, 65536},
    {"Collection/G.nsp", "01000000001b0000", "G", "Collection/U.nsp", 0, 1, true, 65536},
    {"Alone/u.nsp", "01000000000a0800", "u", "", 0, 1, false, -1},
    {"Alone/a.nsp", "01000000000a1001", "a", "", 0, 1, false, -1},
    {"Unpacked (01000000000B0000)", "01000000000b0000", "Unpacked", "", 0, 0, true, -1},
    {"Loose Game/game", "01000000000c0000", "Loose Game", "", 0, 0, true, -1, "Loose Game/[01000000000C0800]"},
    {"Image Game/base", "01000000000d0000", "Its own", "", 0, 0, true, -1, "Image Game/update 1"},
    {"Code Game/Game", "01000000000e0000", "Code Game", "", 0, 0, true, -1, "Code Game/Update"},
    {"No Game/Update", "", "Update", "", 0, 0, false, -1},
    {"Two/One [01000000000F0000]", "01000000000f0000", "One", "", 0, 0, true, -1},
    {"Two/Two [0100000000100000]", "0100000000100000", "Two", "", 0, 0, true, -1},
    {"Packed/Party.nsp", "0100000000120000", "Party", "", 0, 1, true, -1},
    {"Packed/Party update.nsz", "0100000000120800", "Party update", "", 0, 1, false, -1},
    {"Kept NSP [0100000000130000]/base/x.nsp", "0100000000130000", "Kept NSP", "Kept NSP [0100000000130000]/updates/2.nsp", 2, 1, true, 131072},
    {"Kept Loose [0100000000140000]/base", "0100000000140000", "Kept Loose", "", 2, 0, true, -1, "Kept Loose [0100000000140000]/updates",
     "Kept Loose [0100000000140000]/dlc"},
    {"Kept Bare [0100000000150000]/base", "0100000000150000", "Kept Bare", "", 0, 0, true, -1, "Kept Bare [0100000000150000]/updates/1.1"},
    {"Kept Unread [0100000000160000]/base/x.nsp", "0100000000160000", "Kept Unread", "Kept Unread [0100000000160000]/updates/x [0100000000160000].nsp",
     1, 1, true, -1},
    {"Kept Mixed [0100000000170000]/base", "0100000000170000", "Kept Mixed", "", 0, 0, true, -1},
    {"Kept Mixed [0100000000170000]/updates/x.nsp", "0100000000170800", "x", "", 0, 1, false, -1},
    {"LooseById_v1.1.0/base", "0100000000180000", "LooseById", "", 2, 0, true, -1, "LooseById_v1.1.0/updates", "LooseById_v1.1.0/dlc"},
    {"Loose By Number v2.0/base", "0100000000190000", "Loose By Number", "", 2, 0, true, -1, "Loose By Number v2.0/updates", "Loose By Number v2.0/dlc"},
    {"Loose ROM/base", "01000000001a0000", "Loose ROM", "", 1, 0, true, -1, "Loose ROM/updates", "Loose ROM/dlc"},
    {"Whole Update", "0100000000110000", "Whole Update", "", 0, 0, true, -1},
};

void Compare(const std::vector<Flow::Game>& games, const char* when) {
    const std::string dir = std::string{Flow::kDefaultGames} + "/";
    Check(games.size() == std::size(kWanted), std::to_string(games.size()) + " listed, " + std::to_string(std::size(kWanted)) + " expected (" + when + ")");
    for (const Flow::Game& g : games) {
        Check(std::any_of(std::begin(kWanted), std::end(kWanted), [&](const Want& w) { return g.path == dir + w.path; }), g.path + " isn't expected");
    }
    for (const Want& w : kWanted) {
        const std::string at = std::string{w.path} + " (" + when + ")";
        const auto it = std::find_if(games.begin(), games.end(), [&](const Flow::Game& g) { return g.path == dir + w.path; });
        Check(it != games.end(), at + " is listed");
        if (it == games.end()) {
            continue;
        }
        Check(it->id == w.id, at + " id " + it->id);
        Check(it->title == w.title, at + " title \"" + it->title + "\"");
        Check(it->update == (*w.update ? dir + w.update : std::string{}), at + " update " + it->update);
        Check(it->update_folder == (*w.update_folder ? dir + w.update_folder : std::string{}), at + " update's folder " + it->update_folder);
        Check(it->addon_folder == (*w.addon_folder ? dir + w.addon_folder : std::string{}), at + " DLC's folder " + it->addon_folder);
        Check(it->form != Flow::Game::Form::Folder || it->loader_folder == w.starts, at + " the game loader runs it");
        Check(it->addons == w.dlc, at + " DLC " + std::to_string(it->addons));
        Check(it->parts.size() == w.parts, at + " parts " + std::to_string(it->parts.size()));
        Check(it->error.empty() == w.starts, at + " error \"" + it->error + "\"");
        Check(it->update_number == w.version, at + " update's version " + std::to_string(it->update_number));
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return std::printf("nsp_scan_test <card folder>\n"), 1;
    }
    Flow::SetCardRoot(argv[1]);
    // Keys that aren't this card's first: nothing is told of the files, all of them are listed. Then the right ones: read again.
    g_keys = Flow::OnCard("/switch/wrong.keys");
    Flow::SetContentReader(Read, "wrong");
    std::vector<Flow::Game> games = Flow::ScanGames(Flow::kDefaultGames);
    const auto blind = std::find_if(games.begin(), games.end(), [](const Flow::Game& g) { return g.file == "one.nsp"; });
    Check(blind != games.end() && blind->id.empty() && blind->note.find("prod.keys") != std::string::npos, "with wrong keys, why it isn't read is said");
    g_keys = Flow::OnCard("/switch/prod.keys");
    Flow::SetContentReader(Read, "right");
    games = Flow::ScanGames(Flow::kDefaultGames);
    Compare(games, "first look");
    g_reads = 0;
    Compare(Flow::ScanGames(Flow::kDefaultGames), "from the cache");
    Check(g_reads == 0, std::to_string(g_reads) + " files read again");

    // What the game loader is told of (loader/tests/nsp_beside_test.c goes on from these files)
    for (const Flow::Game& g : games) {
        Check(Flow::WriteBeside(g), g.path + " told to the loader");
        Check(Flow::Exists(g.Folder() + "/beside.txt") == (!g.update.empty() || !g.addon_files.empty() || !g.update_folder.empty() || !g.addon_folder.empty()), g.path + " beside.txt");
    }
    Check(Flow::NewerUpdate("/a/G v65536.nsp", "/a/G v131072.nsp") && !Flow::NewerUpdate("/a/G [v131072].nsp", "/a/G [v65536].nsp"),
          "versions in names are numbers");
    // A collection unpacked with its update: the update's program of the same number as the game's largest, not the update's largest
    {
        const std::string at = Flow::OnCard(std::string{Flow::kDefaultGames} + "/Collection/");
        const std::string into = Flow::OnCard("/collection");
        std::string error;
        Check(Extract::StartNsp(at + "G.nsp", at + "U.nsp", g_keys, into, 0, error), "a collection is unpacked: " + error);
        while (!Extract::Look().finished) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        Check(Extract::Look().error.empty(), "a collection is unpacked: " + Extract::Look().error);
        Extract::Clear();
        std::ifstream info{into + "/info.txt"};
        const std::string text{std::istreambuf_iterator<char>{info}, {}};
        Check(text.find("title_id=01000000001b0003") != std::string::npos, "a collection's update is of the game's program: " + text);
        std::ifstream main{into + "/exefs/main", std::ios::binary | std::ios::ate};
        Check(main && main.tellg() == 0x1000, "a collection's code is its update's");
    }
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
