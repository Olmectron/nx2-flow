// SPDX-License-Identifier: GPL-2.0-or-later

// Renders the menu on a PC, to pictures. The menu draws on a plain canvas and is told what was
// pressed (source/app.h), so what comes out here is what the console shows: handy when nobody
// is in front of one. After toronja's tools/ui-preview.
//
//   make preview                       (from menu/: builds this and a pretend card, and runs it)
//   ./preview <card folder> <output folder>
//
// Output: one binary PPM per scene (tools/ppm_to_png.py makes PNGs of them).
//
// The receiver of files from a computer is a stand-in here: it says what the scene needs it to
// say, and opens no port on the PC. The receiver itself runs on a PC too, for trying it against
// a sender: transfer_test.cpp.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "compat_extract.h"
#include "app.h"
#include "platform.h"
#include "transfer.h"

namespace {
std::string g_address = "192.168.0.50";
std::string g_typed; // What the keyboard "gives"; empty: no name given.
Transfer::State g_transfer;
Flow::HostInfo g_host = [] {
    Flow::HostInfo info;
    info.available = true;
    info.program_id = 0x0400F00000001000ull;
    info.total_memory = 9120ull << 20;
    info.remote_gpu_memory = 192ull << 20;
    info.has_remote_gpu = true;
    info.sysres_memory = 64ull << 20;
    info.has_sysres = true;
    return info;
}();
} // namespace

namespace Platform {
Flow::HostInfo QueryHost() {
    return g_host;
}
bool HasNetwork() {
    return false;
}
bool Download(const std::string&, const std::string&, std::string&, const std::string&) {
    return false;
}
bool Download(const std::string&, const std::string&, std::string&) {
    return false;
}
bool StartNetwork() {
    return true;
}
std::string Address() {
    return g_address;
}
void KeepAwake(bool) {}
int Battery() {
    return 76;
}
bool AskText(const std::string&, const std::string&, std::string& out) {
    out = g_typed;
    return !g_typed.empty();
}
// (kaiHEN's LayeredFS is the console's: here it says it has it, and starts nothing)
LayeredSupport LayeredFs() {
    LayeredSupport s;
    s.answered = s.usable = true;
    s.protocol = 13;
    return s;
}
// (PREVIEW_STUCK: a game left in a title's place that can't be put back, for the question that offers to delete it)
int g_stuck = -1, g_stuck_cleared = 0;
bool PutBackLayered(std::string& said) {
    if (g_stuck < 0) {
        g_stuck = std::getenv("PREVIEW_STUCK") != nullptr;
    }
    if (g_stuck) {
        said = "The game left in a title's place could not be moved back to its folder (romfs.bin: there is one there already).";
    }
    return !g_stuck;
}
bool LayeredStuck(std::string& where, std::string& list, int& only) {
    if (g_stuck <= 0) {
        return false;
    }
    where = "sdmc:/kaihen/contents/0400F00000011000";
    list = "exefs (4 MB), romfs.bin (6.2 GB; THE ONLY COPY: it will be lost)";
    only = 1;
    return true;
}
bool ClearLayeredStuck(std::string& said) {
    g_stuck = 0;
    ++g_stuck_cleared;
    said = "Deleted 2 things from the title's place, and the record of that session is cleared.";
    return true;
}
int StartLayered(const LayeredStart&, std::string& message) {
    message = "Not on a PC.";
    return -1;
}
LayeredPreview PreviewLayered(const LayeredStart&) {
    LayeredPreview p;
    p.ok = true;
    p.donor = 0x0100000000010000ull;
    p.name = "Sample Donor Title";
    p.small = 1;
    p.save = 512 << 10, p.journal = 512 << 10, p.need = 4 << 20, p.need_journal = 2 << 20;
    return p;
}
LeftGame LeftInPlace() {
    return {};
}
bool LeftFits(const std::string&) {
    return false;
}
bool PutLeftBack(const std::string&, std::string& message) {
    message = "Not on a PC.";
    return false;
}
bool EnlargeSave(std::string& message) {
    message = "Not on a PC.";
    return false;
}
std::vector<std::pair<std::string, std::string>> Users() {
    return {{"0123456789abcdef0123456789abcdef", "Player"}};
}
void EndNow() {
    std::exit(0);
}
// (no USB drive on a PC, and no console's network: pretend ones when the pictures of them are made, with game folders of
// games that don't exist)
bool g_pretend_drive = false, g_pretend_pc = false, g_pretend_wifi = false;
bool g_pretend_stock = false; // (a card whose kaiHEN reads games from the SD card only)
const char* const kPretendGames[] = {"Lantern Harbor", "Paper Comet", "Quiet Tides"};
std::vector<UsbEntry> PretendList(const std::string& path) {
    std::vector<UsbEntry> out;
    if (path == "/") {
        for (const char* name : kPretendGames) {
            out.push_back({name, true, 0});
        }
    } else if (path.find('/', 1) == std::string::npos) {
        out = {{"exefs", true, 0}, {"info.txt", false, 96}, {"romfs.bin", false, 1800ull << 20}};
    }
    return out;
}
/// (of a pretend game's files only its info.txt is made: its name on the shelf)
bool PretendCopy(const std::string& from, const std::string& to_card_path) {
    if (from.size() < 9 || from.compare(from.size() - 9, 9, "/info.txt") != 0) {
        return false;
    }
    const std::string title = from.substr(1, from.size() - 10);
    std::FILE* f = std::fopen(Flow::OnCard(to_card_path).c_str(), "wb");
    if (!f) {
        return false;
    }
    std::fprintf(f, "title_id=0100aabb%08x\nkind=1\ntitle=%s\npublisher=Driftwood Works\nversion=1.0.0\n",
                 static_cast<unsigned>(std::hash<std::string>{}(title) & 0xfffff000u), title.c_str());
    std::fclose(f);
    return true;
}
bool UsbOpen(std::string& why) {
    why = g_pretend_drive ? "" : "no USB drive on a PC";
    return g_pretend_drive;
}
void UsbClose() {}
UsbSpeed UsbMeasured() {
    return g_pretend_drive ? UsbSpeed{38.0, 21.0, 1024} : UsbSpeed{};
}
void UsbReadForm(unsigned& urb_size, unsigned& urbs) {
    urb_size = 0x1000, urbs = 4;
}
bool UsbChanged() {
    return false;
}
std::vector<UsbEntry> UsbList(const std::string& path) {
    return g_pretend_drive ? PretendList(path) : std::vector<UsbEntry>{};
}
std::uint64_t UsbImageSize(const std::string&) {
    return g_pretend_drive ? 1800ull << 20 : 0;
}
Nup::ReadFn UsbReader(const std::string&, std::uint64_t&) {
    return {};
}
Nup::ReadFn PcReader(const std::string&, std::uint64_t&) {
    return {};
}
bool UsbCopy(const std::string& from, const std::string& to, std::string& why) {
    why = "no USB drive on a PC";
    return g_pretend_drive && PretendCopy(from, to);
}
bool HenReadsUsb() {
    return !g_pretend_stock;
}
// (no console's network on a PC)
bool PcFind(std::string& host, std::string& why) {
    why = g_pretend_pc ? "" : "not on a console";
    host = g_pretend_pc ? "192.168.0.67:28380" : "";
    return g_pretend_pc;
}
bool PcOpen(const std::string&, std::string& why) {
    why = g_pretend_pc ? "" : "not on a console";
    return g_pretend_pc;
}
void PcClose() {}
std::vector<UsbEntry> PcList(const std::string& path) {
    return g_pretend_pc ? PretendList(path) : std::vector<UsbEntry>{};
}
std::uint64_t PcImageSize(const std::string&) {
    return g_pretend_pc ? 1800ull << 20 : 0;
}
bool PcCopy(const std::string& from, const std::string& to, std::string& why) {
    why = "not on a console";
    return g_pretend_pc && PretendCopy(from, to);
}
double PcMeasure(const std::string&) {
    return g_pretend_pc ? (g_pretend_wifi ? 14.0 : 58.0) : 0;
}
bool PcWifi(unsigned& strength) {
    strength = 2;
    return g_pretend_wifi;
}
bool HenReadsNet() {
    return !g_pretend_stock;
}
// (made-up titles: the preview has no console)
std::vector<InstalledTitle> InstalledTitles() {
    return {{0x0400F00000001000ull, 2, 1, "A native title", "Sample Studio", "1.2.0"},
            {0x0100F00000002000ull, 1, 1, "An earlier console's title", "Sample Studio", "1.0.3"},
            {0x0100F00000003000ull, 1, 2, "A game card's title", "Another Studio", "2.0.0"}};
}
int ConsoleSaves(std::uint64_t) {
    return 1;
}
int CopyConsoleSaves(std::uint64_t, const std::string&, std::string& message) {
    message = "Not on a PC.";
    return -1;
}
std::vector<std::pair<std::uint64_t, std::string>> DonorTitles(int, int, std::uint64_t, bool) {
    return {{0x0400F00000001000ull, "A native title"}};
}
} // namespace Platform

// (unpacking is the console's too: zstd and its AES)
namespace CompatExtract {
bool Start(std::string& error) {
    error = "not on a PC";
    return false;
}
State Look() {
    return {};
}
void Clear() {}
} // namespace CompatExtract

namespace Extract {
bool StartNup(const std::vector<Nup::Part>&, const std::string&, std::string& error) {
    error = "not on a PC";
    return false;
}
bool StartNsp(const std::string&, const std::string&, const std::string&, const std::string&, std::uint64_t, std::string& error) {
    error = "not on a PC";
    return false;
}
bool CanPrepare(const std::string&, const std::string&) {
    return false;
}
bool CanPrepareNup(const std::vector<Nup::Part>&) {
    return std::getenv("PREVIEW_WIKI") != nullptr; // (the question alone, for its picture)
}
bool StartPrepareNup(const std::vector<Nup::Part>&, const std::string&, std::string& error) {
    error = "not on a PC";
    return false;
}
bool NupPrepareSize(const std::vector<Nup::Part>&, std::uint64_t& size, std::string& error) {
    size = 4096;
    error = "not on a PC";
    return std::getenv("PREVIEW_WIKI") != nullptr;
}
bool StartPrepare(const std::string&, const std::string&, const std::string&, const std::string&, std::uint64_t, std::string& error,
                  bool) {
    error = "not on a PC";
    return false;
}
bool Games(const std::string&, const std::string&, std::vector<Title>&, std::string& error) {
    error = "not on a PC";
    return false;
}
bool Peek(const std::string&, const std::string&, ContainerFacts&, std::string& error, std::uint64_t) {
    error = "not on a PC";
    return false;
}
Progress Look() {
    return {};
}
bool CardLook(CardFacts&, std::string& error) {
    error = "there is no game card slot on a PC";
    return false;
}
bool StartXci(const std::string&, std::string& error) {
    error = "not on a PC";
    return false;
}
void CardDone() {}
void SetRomfsAlwaysInParts(bool) {}
void Cancel() {}
void Clear() {}
std::uint64_t FreeSpace(const std::string&) {
    return 64ull << 30;
}
bool NupSize(const std::vector<Nup::Part>& parts, std::uint64_t& size, std::string&) {
    size = 0;
    for (const Nup::Part& p : parts) {
        size += p.size;
    }
    return true;
}
} // namespace Extract

namespace Transfer {
void SetCardKind(const std::string&) {}
void Start(const Tuning& tuning) {
    g_transfer.running = g_transfer.listening = true;
    g_transfer.queue_size = tuning.queue;
    g_transfer.lines = {"Listening on port 28302"};
}
void Stop() {
    g_transfer.running = g_transfer.listening = g_transfer.connected = g_transfer.busy = false;
}
State Look() {
    return g_transfer;
}
} // namespace Transfer

namespace {

using namespace SwitchFrontend::Ui;

void Save(Canvas& c, const std::string& dir, const char* name) {
    const std::string path = dir + "/" + name + ".ppm";
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::printf("can't write %s\n", path.c_str());
        return;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", c.Width(), c.Height());
    const u32* px = c.Data();
    for (int i = 0; i < c.Width() * c.Height(); ++i) {
        const unsigned char rgb[3] = {static_cast<unsigned char>(px[i] & 0xFF), static_cast<unsigned char>((px[i] >> 8) & 0xFF),
                                      static_cast<unsigned char>((px[i] >> 16) & 0xFF)};
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    std::printf("%s\n", path.c_str());
}

struct Run {
    Flow::App app;
    Canvas canvas;
    std::string out;
    Flow::Request last;

    /// A press, then time for what it set moving to come to rest (and for covers to be decoded).
    void Press(Flow::Input in, int frames = 90) {
        last = app.Update(in, 1.0f / 60);
        app.Draw(canvas);
        for (int k = 1; k < frames; ++k) {
            app.Update({}, 1.0f / 60);
            app.Draw(canvas);
        }
    }

    /// A few of the same press.
    void Press(Flow::Input in, int times, int frames) {
        for (int k = 0; k < times; ++k) {
            Press(in, frames);
        }
    }

    /// Time alone: for a note to go.
    void Wait() {
        Press({}, 400);
    }

    /// A button's work chosen on the shelf (as moving onto it and pressing A).
    void Act(const char* action, int frames = 90) {
        last = app.Act(action);
        Press({}, frames);
    }

    /// Moves the active menu cursor to the row with the given label (or label prefix).
    void ToRow(const char* label, int frames = 15) {
        if (!app.SelectRow(label)) {
            std::fprintf(stderr, "preview: row not found: \"%s\"\n", label);
            Shot("zz-row-not-found");
            std::exit(1);
        }
        Press({}, frames);
    }

    void Shot(const char* name) {
        app.Draw(canvas);
        Save(canvas, out, name);
    }
    /// The screen of a long piece of work, as the console shows it while a start is put in place.
    void ProgressShot(const char* name) {
        app.DrawProgress(canvas, "Starting game...",
                         "Copying save data from sdmc:/nx2-flow/0100aabb00001000/save-lfs (user 1 of 2)", 214, 1.3f);
        Save(canvas, out, name);
    }
};

Flow::Input Key(char which) {
    Flow::Input in;
    switch (which) {
    case 'a': in.a = true; break;
    case 'b': in.b = true; break;
    case 'x': in.x = true; break;
    case 'y': in.y = true; break;
    case 'l': in.l = true; break;
    case 'r': in.r = true; break;
    case 'z': in.zl = true; break;
    case 'Z': in.zr = true; break;
    case 'S': in.lstick = true; break;
    case '+': in.plus = true; break;
    case '-': in.minus = true; break;
    case 'U': in.up = true; break;
    case 'D': in.down = true; break;
    case 'L': in.left = true; break;
    case 'R': in.right = true; break;
    default: break;
    }
    return in;
}

/// The pictures of docs/wiki that show the menu's words and buttons, under their names there (half a minute, not the whole tour).
void WikiPictures(Run& run, const std::string& card) {
    run.Act("select:0400f00000001000", 90);
    run.Shot("shelf");
    run.Press(Key('a'), 70);
    run.Shot("zoom");
    run.Press(Key('b'), 60);
    run.Act("options", 30);
    run.Shot("start-settings");
    run.ToRow("Mods", 10);
    run.Shot("options");
    run.ToRow("Saved data", 10);
    run.Press(Key('a'), 30);
    run.Shot("slots");
    run.Press(Key('b'), 30);
    run.Press(Key('y'), 60);
    run.Act("select:0100f00000002000", 90); // (no whole cover: its back says what it is)
    run.Press(Key('y'), 60);
    run.Shot("flipped");
    run.Press(Key('y'), 60);
    run.Act("options", 30);
    run.ToRow("CPU cores", 10);
    run.Shot("options-performance");
    run.Press(Key('y'), 60);
    run.Act("extraction", 30);
    run.Shot("23b-extraction");
    run.Press(Key('D'), 2, 10);
    run.Press(Key('a'), 30);
    run.Shot("unpack-question");
    run.Press(Key('b'), 20);
    run.Press(Key('b'), 30);
    run.Act("settings", 30);
    static const char* const kPages[] = {"views", "settings", "settings-sources", "start", "settings-covers", "transfer", "settings-more",
                                         "sound"};
    for (const char* page : kPages) {
        run.Shot((std::string_view{page}.substr(0, 8) == "settings" ? std::string{page} : std::string{"settings-"} + page).c_str());
        run.Press(Key('r'), 20);
    }
    run.ToRow("Style", 20);
    run.Press(Key('a'), 30);
    run.Shot("style-screen");
    run.Press(Key('b'), 30);
    run.ToRow("Receive files from a computer", 20);
    run.Press(Key('a'), 30);
    run.Shot("transfer");
    run.Press(Key('b'), 30);
    run.Press(Key('b'), 30);
    run.Press(Key('b'), 30);
    run.Press(Key('b'), 60);
    run.Press(Key('D'), 30);
    run.Press(Key('R'), 30);
    run.Shot("focus-buttons");
    run.Press(Key('b'), 30);
    run.Press(Key('r'), 20);
    run.Shot("views");
    Flow::SetCardRoot(card + "/empty");
    Run none;
    none.out = run.out;
    none.app.Start();
    none.Press({}, 30);
    none.Shot("sources-welcome");
    none.Press(Key('b'), 60);
    none.Shot("no-games");
}

} // namespace

/// What is asked before a start with the game loader (PREVIEW_LOADER): a save left by LayeredFS, and a host that isn't a Switch 2 game.
void LoaderQuestions(Run& run, const std::string& card) {
    const auto check = [](bool ok, const char* what) {
        std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
        if (!ok) {
            std::exit(1);
        }
    };
    const auto write = [&](const std::string& path, const std::string& text) {
        std::filesystem::create_directories(std::filesystem::path(card + path).parent_path());
        if (std::FILE* f = std::fopen((card + path).c_str(), "wb")) {
            std::fwrite(text.data(), 1, text.size(), f);
            std::fclose(f);
        }
    };
    const auto read = [&](const std::string& path) {
        std::string s;
        if (std::FILE* f = std::fopen((card + path).c_str(), "rb")) {
            for (int c; (c = std::fgetc(f)) != EOF;) {
                s += static_cast<char>(c);
            }
            std::fclose(f);
        }
        return s;
    };
    // (the second pretend game, its options asking for another slot; two users, the second's the newer)
    const std::string home = "/nx2-flow/0400f00000011000";
    const std::string one = home + "/lfs-saves/trial/0123456789abcdef0123456789abcdef", two = home + "/lfs-saves/trial/fedcba9876543210fedcba9876543210";
    std::filesystem::remove_all(card + home);
    write(home + "/game.cfg", "save=trial\n");
    write(one + "/progress.bin", "old");
    write(one + "/profile/settings.bin", "mine");
    write(two + "/progress.bin", "new");
    write(home + "/lfs-saves/trial/device/shared.bin", "console");
    std::filesystem::last_write_time(card + one + "/progress.bin", std::filesystem::file_time_type::clock::now() - std::chrono::hours(48));
    std::filesystem::last_write_time(card + one + "/profile/settings.bin", std::filesystem::file_time_type::clock::now() - std::chrono::hours(47));
    write(home + "/lfs-saves/trial/0123456789abcdef0123456789abcdef.before-copy/progress.bin", "older");

    run.Act("select:0400f00000011000", 60);
    run.Act("game:0400f00000011000", 30);
    run.Shot("loader-1-old-save");
    check(run.last.kind == Flow::Request::Kind::None && read(home + "/saves/trial/progress.bin").empty(), "a save left by LayeredFS is asked about first");
    run.Press(Key('b'), 20);
    check(run.last.kind == Flow::Request::Kind::None && read(home + "/saves/trial/progress.bin").empty(), "B copies and starts nothing");
    run.Act("game:0400f00000011000", 30);
    run.last = run.app.Update(Key('a'), 1.0f / 60);
    check(run.last.kind == Flow::Request::Kind::Launch, "A starts it");
    check(read(home + "/saves/trial/progress.bin") == "new" && read(home + "/saves/trial/shared.bin") == "console", "with the newest user's save, and the console's");
    check(read(two + "/progress.bin") == "new" && !std::filesystem::exists(card + home + "/save.copying"), "the original kept, nothing half made left");
    run.last = run.app.Act("game:0400f00000011000");
    check(run.last.kind == Flow::Request::Kind::Launch, "not asked again once the loader has a save");

    run.Act("options", 30);
    run.ToRow("Saved data", 10);
    run.Press(Key('a'), 30);
    run.ToRow("Import LayeredFS save: Player", 10);
    run.Shot("loader-2-slots");
    run.Press(Key('a'), 20);
    run.Shot("loader-3-import");
    run.Press(Key('a'), 20);
    check(read(home + "/saves/trial/progress.bin") == "old" && read(home + "/saves/trial/profile/settings.bin") == "mine", "the other user's taken from Saved data");
    check(read(home + "/save.before-copy/progress.bin") == "new", "what the slot had is kept aside");
    run.Press(Key('b'), 20);
    run.Press(Key('b'), 20);

    const Flow::HostInfo was = g_host;
    g_host.program_id = 0x0100AABB00001000ull;
    g_host.total_memory = 6900ull << 20;
    Run other;
    other.out = run.out;
    other.app.Start();
    other.Press({}, 120);
    other.Act("select:0400f00000011000", 60);
    other.Act("game:0400f00000011000", 30);
    other.Shot("loader-4-host");
    check(other.last.kind == Flow::Request::Kind::None, "over a Switch game, a Switch 2 game is asked about");
    other.last = other.app.Update(Key('a'), 1.0f / 60);
    check(other.last.kind == Flow::Request::Kind::Launch, "A starts it anyway");
    write(home + "/game.cfg", "save=trial\nstart=loader\n");
    Run said;
    said.out = run.out;
    said.app.Start();
    said.Press({}, 120);
    said.Act("select:0400f00000011000", 60);
    said.last = said.app.Act("game:0400f00000011000");
    check(said.last.kind == Flow::Request::Kind::Launch, "not asked when its options say the game loader");
    g_host = was;
    // a card of 0.9.0's: "start=layered" was written there by itself
    write("/nx2-flow/menu.cfg", "style=Coverflow\nusb=on\nnetwork=on\nstart=layered\nstart_switch=loader\n");
    write(home + "/game.cfg", "save=trial\n");
    Run old;
    old.out = run.out;
    old.app.Start();
    old.Press({}, 120);
    old.Act("select:0400f00000011000", 60);
    old.last = old.app.Act("game:0400f00000011000");
    check(old.last.kind == Flow::Request::Kind::Launch, "0.9.0's menu.cfg: the game loader too");
    std::filesystem::remove_all(card + home);
}

/// Each built-in style alone (PREVIEW_STYLES; PREVIEW_STYLE_IDS: some of them, by id, comma-separated): as its layout.js draws
/// it ("s-<id>"), and the native ones as the software draws them ("n-<id>").
void StylesAlone(Run& run, const char*) {
    std::vector<std::string> ids = {"showroom", "coverflow", "shelf", "carousel", "arc", "stack", "spotlight", "bookshelf", "pile",
                                    "channels", "waves", "tiles", "glass", "pastel", "home", "list", "grid", "cards", "details",
                                    "showcase", "cartridges", "pixel-list", "super", "boxes", "front", "homebrew"};
    if (const char* some = std::getenv("PREVIEW_STYLE_IDS")) {
        ids.clear();
        std::string s = some;
        for (std::size_t at = 0; at <= s.size();) {
            const std::size_t comma = std::min(s.find(',', at), s.size());
            if (comma > at) {
                ids.push_back(s.substr(at, comma - at));
            }
            at = comma + 1;
        }
    }
    const bool natives = std::getenv("PREVIEW_NATIVE") != nullptr;
    for (const std::string& id : ids) {
        run.app.ForceScriptLayouts(true);
        // (the homebrew view's own style is used by no other view: shown there)
        run.Act(id == "homebrew" ? "view:Homebrew" : "view:All games", 10);
        run.app.UseStyleNamed(id);
        run.Press({}, 200);
        run.Shot(("s-" + id).c_str());
        if (natives) {
            run.app.ForceScriptLayouts(false);
            run.Press({}, 60);
            run.Shot(("n-" + id).c_str());
        }
    }
}

/// The homebrew view in its own style: the card's /switch with its folders, one opened, a program's options and the folders
/// it can be moved to (PREVIEW_HOMEBREW alone, and in the whole run).
void HomebrewTour(Run& run) {
    run.app.ForceScriptLayouts(true);
    run.Act("view:Homebrew", 200);
    run.Shot("hb-1-switch");
    run.Act("select:Tools", 30);
    run.Press(Key('a'), 120);
    run.Shot("hb-2-folder");
    run.Act("select:File Browser", 30);
    run.Act("options", 30);
    run.Shot("hb-3-options");
    run.ToRow("Move to a folder");
    run.Press(Key('a'), 30);
    run.Shot("hb-4-move-to");
    run.Press(Key('b'), 10);
    run.Press(Key('b'), 30);
    run.Press(Key('b'), 120);
    run.Act("select:Emulators", 30);
    run.Act("options", 30);
    run.Shot("hb-5-folder-options");
    run.Press(Key('b'), 30);
    run.Act("view:All games", 60);
    run.app.ForceScriptLayouts(false);
}

/// The views' manager: a view's own page, a folder of games of its own, its layout from the styles' miniatures, and the
/// view shown with what its folder has (read by its thread).
void ViewsManager(Run& run) {
    run.app.UseStyleNamed("coverflow");
    run.Act("settings");
    run.ToRow("All games", 10);
    run.Shot("96a-settings-views");
    run.Press(Key('a'), 20);
    run.Shot("96c-view-page");
    run.ToRow("Add a folder", 10);
    g_typed = std::getenv("PREVIEW_VIEW_FOLDER") ? std::getenv("PREVIEW_VIEW_FOLDER") : "/nx2-flow/games";
    run.Press(Key('a'), 20);
    g_typed.clear();
    run.Shot("96d-view-folder");
    run.ToRow("Layout", 10);
    run.Press(Key('a'), 20);
    run.Press({}, 40); // (a miniature made a frame)
    run.Shot("96e-layouts");
    run.Press(Key('R'), 3, 10);
    run.Press(Key('a'), 20);
    run.ToRow("SHOW THIS VIEW", 10);
    run.Press(Key('a'), 2);
    run.Shot("96f-view-reading");
    run.Press({}, 90);
    run.Shot("96g-view-own-folder");
    if (std::getenv("PREVIEW_PLUGIN_VIEW")) {
        // (a plugin's view: its plugin's layout when none is chosen; the layouts kept as zips or elsewhere listed too)
        run.Act("settings");
        run.ToRow("Test emu", 12);
        run.Shot("96h-plugin-view-row");
        run.Press(Key('a'), 20);
        run.Shot("96i-plugin-view-page");
        run.ToRow("Layout", 10);
        run.Press(Key('a'), 20);
        run.Press({}, 40);
        run.Shot("96j-plugin-layouts");
        run.Press(Key('D'), 12, 6);
        run.Press({}, 40);
        run.Shot("96k-layouts-end");
        run.Press(Key('b'), 10);
        run.ToRow("SHOW THIS VIEW", 10);
        run.Press(Key('a'), 2);
        run.Press({}, 90);
        run.Shot("96l-plugin-view-shown");
    }
}

/// A PNG of RGBA pixels (stored, not compressed: a picture a few hundred bytes long).
void WritePng(const std::string& path, int w, int h, const std::vector<std::uint32_t>& rgba) {
    std::uint32_t table[256];
    for (std::uint32_t n = 0; n < 256; ++n) {
        std::uint32_t c = n;
        for (int k = 0; k < 8; ++k) {
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        table[n] = c;
    }
    const auto be32 = [](std::string& s, std::uint32_t v) {
        for (int k = 3; k >= 0; --k) {
            s += static_cast<char>((v >> (k * 8)) & 0xFF);
        }
    };
    std::string png = "\x89PNG\r\n\x1a\n";
    const auto chunk = [&](const char* type, const std::string& data) {
        be32(png, static_cast<std::uint32_t>(data.size()));
        const std::string body = std::string(type, 4) + data;
        std::uint32_t crc = 0xFFFFFFFFu;
        for (unsigned char ch : body) {
            crc = table[(crc ^ ch) & 0xFF] ^ (crc >> 8);
        }
        png += body;
        be32(png, crc ^ 0xFFFFFFFFu);
    };
    std::string head;
    be32(head, static_cast<std::uint32_t>(w));
    be32(head, static_cast<std::uint32_t>(h));
    head += std::string("\x08\x06\x00\x00\x00", 5); // (8 bits, RGBA)
    chunk("IHDR", head);
    std::string raw;
    for (int y = 0; y < h; ++y) {
        raw += '\0';
        for (int x = 0; x < w; ++x) {
            const std::uint32_t p = rgba[static_cast<std::size_t>(y) * w + x]; // (0xAABBGGRR, as the canvas)
            raw += static_cast<char>(p & 0xFF), raw += static_cast<char>((p >> 8) & 0xFF);
            raw += static_cast<char>((p >> 16) & 0xFF), raw += static_cast<char>(p >> 24);
        }
    }
    std::string z = "\x78\x01";
    std::uint32_t a = 1, b = 0;
    for (std::size_t at = 0; at < raw.size() || at == 0;) {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - at);
        z += static_cast<char>(at + n >= raw.size() ? 1 : 0);
        z += static_cast<char>(n & 0xFF), z += static_cast<char>(n >> 8);
        z += static_cast<char>(~n & 0xFF), z += static_cast<char>((~n >> 8) & 0xFF);
        z += raw.substr(at, n);
        at += n;
        if (n == 0) {
            break;
        }
    }
    for (unsigned char ch : raw) {
        a = (a + ch) % 65521, b = (b + a) % 65521;
    }
    be32(z, b << 16 | a);
    chunk("IDAT", z);
    chunk("IEND", "");
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(png.data(), 1, png.size(), f);
        std::fclose(f);
    }
}

/// Two styles of the card's own, on a built-in layout: one with the hand in colours of its own, one with a picture of its
/// folder (a red ring, its point in its middle), as a user's style sets its pointer.
void PutPointerStyles(const std::string& card) {
    const std::string root = card + "/nx2-flow/styles/";
    std::filesystem::create_directories(root + "my-hand");
    std::filesystem::create_directories(root + "my-picture");
    const auto put = [](const std::string& path, const char* text) {
        if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
            std::fputs(text, f);
            std::fclose(f);
        }
    };
    put(root + "my-hand/style.json",
        "{\n  \"name\": \"My hand\",\n  \"layout\": \"builtin:grid\",\n  \"navigation\": {\"type\": \"grid\"},\n"
        "  \"cursor\": {\"shape\": \"hand\", \"size\": 80, \"color\": \"#FFE9A8\", \"outline\": \"#7A3A10\",\n"
        "             \"player\": true, \"playerText\": \"P2\", \"playerColor\": \"#E04040\"}\n}\n");
    put(root + "my-picture/style.json",
        "{\n  \"name\": \"My picture\",\n  \"layout\": \"builtin:grid\",\n  \"navigation\": {\"type\": \"grid\"},\n"
        "  \"cursor\": {\"image\": \"ring.png\", \"hotspot\": [16, 16], \"size\": 64}\n}\n");
    std::vector<std::uint32_t> ring(32 * 32, 0);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            const float d = std::hypot(x - 15.5f, y - 15.5f);
            if (d > 10.0f && d < 15.0f) {
                ring[static_cast<std::size_t>(y) * 32 + x] = 0xFF3030E0u;
            } else if (d < 2.5f) {
                ring[static_cast<std::size_t>(y) * 32 + x] = 0xFFFFFFFFu;
            }
        }
    }
    WritePng(root + "my-picture/ring.png", 32, 32, ring);
}

/// The pointer (a Joy-Con 2 as a mouse) on each built-in style, and on the card's two of PutPointerStyles: drawn over its
/// games, the game it rests on the one it selects (in a grid or a list), and a click on what is under it the one chosen
/// (on a shelf, brought to the front). Each style a picture (97-pointer-<style>) and a line of what happened; a line with
/// FAIL is a style the pointer doesn't work in.
int PointerEveryStyle(Run& run, const std::string& card) {
    std::vector<std::string> ids;
    for (const auto& e : std::filesystem::directory_iterator("styles")) {
        if (std::filesystem::exists(e.path() / "style.json")) {
            ids.push_back(e.path().filename().string());
        }
    }
    std::sort(ids.begin(), ids.end());
    for (const char* own : {"my-hand", "my-picture"}) {
        if (std::filesystem::exists(card + "/nx2-flow/styles/" + own + "/style.json")) {
            ids.push_back(own);
        }
    }
    if (std::getenv("PREVIEW_POINTER_ROWS")) {
        ids.clear(); // (the list screen's part alone)
    }
    // (sent every frame, as the console does while a Joy-Con lies on a table)
    const auto hold = [&](Flow::Input in, int frames) {
        for (int k = 0; k < frames; ++k) {
            run.last = run.app.Update(in, 1.0f / 60);
            run.app.Draw(run.canvas);
            in.click = in.right_click = false;
            in.wheel = 0;
        }
    };
    int failed = 0;
    for (const std::string& id : ids) {
        // (a style made for one kind of view, the homebrew one's, is tried in that view: elsewhere the menu refuses it)
        const bool homebrew = id == "homebrew";
        if (homebrew) {
            run.Act("view:Homebrew");
            run.Press({}, 60);
        }
        run.app.UseStyleNamed(id);
        run.Press({}, 60);
        if (run.app.StyleInUse() != id) {
            std::printf("pointer %-12s FAIL: the style isn't in use (%s is)\n", id.c_str(), run.app.StyleInUse().c_str());
            ++failed;
            if (homebrew) {
                run.Act("view:All games");
            }
            continue;
        }
        Flow::Input point;
        point.pointer = true;
        point.px = 200, point.py = 200;
        hold(point, 2);
        point.px = 202;
        hold(point, 30); // (drawn by its layout.js now, which records where each game is)
        // a game other than the selected one, nearest the middle of the screen
        const int was = run.app.SelectedGame();
        std::array<int, 3> pick{-1, -1, -1};
        long best = -1;
        for (const auto& t : run.app.PointerTargets()) {
            const long d = static_cast<long>(t[0] - 640) * (t[0] - 640) + static_cast<long>(t[1] - 360) * (t[1] - 360);
            if (t[2] >= 0 && t[2] != was && t[0] >= 0 && t[0] < 1280 && t[1] >= 0 && t[1] < 720 && (best < 0 || d < best)) {
                best = d, pick = t;
            }
        }
        if (pick[2] < 0) {
            std::printf("pointer %-12s FAIL: no other game to point at (%zu places)\n", id.c_str(), run.app.PointerTargets().size());
            ++failed;
            continue;
        }
        point.px = pick[0], point.py = pick[1];
        hold(point, 40);
        const int hovered = run.app.SelectedGame();
        // (what is under it now: in a list that scrolls to its selection, another may have slid there)
        const int under = run.app.GameUnderPointer();
        run.Shot(("97-pointer-" + id).c_str());
        // a click: the game under it is the one chosen (on a shelf, brought to the front); in the homebrew view a folder is
        // opened by it
        const std::string folder_was = run.app.OpenFolder();
        point.click = true;
        hold(point, 40);
        const int clicked = run.app.SelectedGame();
        const bool opened = homebrew && run.app.OpenFolder() != folder_was;
        // (between two, where a list slid it: a click there does nothing)
        const bool ok = opened || (under >= 0 ? clicked == under : clicked == hovered);
        std::printf("pointer %-12s %s: pointed at game %d at %d,%d (selected %d before), selected %d, under it %d, clicked %d%s\n",
                    id.c_str(), ok ? "ok" : "FAIL", pick[2], pick[0], pick[1], was, hovered, under, clicked,
                    opened ? " (a folder: opened)" : "");
        failed += ok ? 0 : 1;
        // (back to the shelf: whatever the click opened, closed)
        run.Press(Key('b'), 30);
        run.Press(Key('b'), 30);
        if (homebrew) {
            run.Act("view:All games");
            run.Press({}, 60);
        }
    }
    // a list screen (Settings): a click on a row chooses that row, not the one that had the focus
    {
        run.Act("settings");
        run.Press({}, 30);
        run.Press(Key('R'), 20); // (from the categories to the page's rows)
        Flow::Input point;
        point.pointer = true;
        point.px = 100, point.py = 100;
        hold(point, 2);
        run.Shot("97-pointer-rows-before");
        const auto rows = run.app.RowTargets();
        const int before = run.app.RowCursor();
        int target = -1;
        std::array<int, 3> at{};
        for (const auto& r : rows) {
            if (r[2] == before + 2) {
                at = r, target = r[2];
            }
        }
        if (target < 0) {
            std::printf("pointer rows         FAIL: no row two under the focus (%zu rows, focus %d)\n", rows.size(), before);
            ++failed;
        } else {
            point.px = at[0], point.py = at[1];
            hold(point, 10);
            point.click = true;
            hold(point, 1);
            run.Press({}, 10);
            run.Shot("97-pointer-rows"); // (what that row opens: on the card, View: Switch 1)
            run.Press(Key('b'), 20);    // (back on the list: its focus is where the click put it)
            const int now = run.app.RowCursor();
            const bool ok = now == target;
            std::printf("pointer rows         %s: focus %d, clicked row %d at %d,%d, focus then %d\n", ok ? "ok" : "FAIL", before, target,
                        at[0], at[1], now);
            failed += ok ? 0 : 1;
        }
        run.Press(Key('b'), 30);
        run.Press(Key('b'), 30);
    }
    std::printf("pointer: %zu styles, %d failed\n", ids.size(), failed);
    return failed;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::printf("preview <card folder> <output folder>\n");
        return 1;
    }
    Flow::SetCardRoot(argv[1]);
    Run run;
    run.out = argv[2];
    if (std::getenv("PREVIEW_POINTER")) {
        PutPointerStyles(argv[1]); // (the card's own styles, for that part alone: the other pictures stay as they are)
    }
    run.app.Start();
    run.Press({}, 240);
    if (std::getenv("PREVIEW_STUCK")) { // (that part alone)
        const auto check = [](bool ok, const char* what) {
            std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
            if (!ok) {
                std::exit(1);
            }
        };
        run.Shot("stuck-1-told");
        run.Press(Key('x'), 30);
        run.Shot("stuck-2-sure");
        check(Platform::g_stuck_cleared == 0, "X asks first");
        run.Press(Key('a'), 30);
        check(Platform::g_stuck_cleared == 0, "A deletes nothing");
        run.Press(Key('x'), 30);
        check(Platform::g_stuck_cleared == 0, "nor does X again");
        run.Shot("stuck-3-still");
        run.Press(Key('y'), 30);
        check(Platform::g_stuck_cleared == 1, "Y deletes and clears");
        run.Shot("stuck-4-done");
        run.Press(Key('a'), 30);
        run.Press(Key('y'), 30);
        check(Platform::g_stuck_cleared == 1, "once");
        return 0;
    }
    run.Press(Key('R'), 2, 90);
    run.Shot("01-shelf");
    if (std::getenv("PREVIEW_GPU_SHARED")) {
        // Exercise the actual options row on a disposable fake card.
        const std::string dir = "/nx2-flow/0100f00000002000";
        const std::string cfg = dir + "/game.cfg";
        const std::string marker = Flow::OnCard(dir + "/gpu_shared");
        const auto check = [](bool ok, const char* message) {
            std::printf("%s: %s\n", ok ? "ok" : "FAILED", message);
            if (!ok) std::exit(1);
        };
        std::filesystem::remove(marker);
        check(Flow::WriteSettings(cfg, {{"start", "loader"}, {"memory", "4000"}}), "prepare fake game");
        run.Act("select:0100f00000002000", 60);
        run.Act("options");
        run.ToRow("GPU compatibility fix");
        run.Press(Key('a'), 10);
        check(Flow::ReadSettings(cfg).at("gpu_shared") == "on", "enable from default Off");
        check(!std::filesystem::exists(marker), "no marker created");
        check(Flow::ReadSettings(cfg).at("memory") == "4000", "other setting preserved");
        run.Shot("gpu-compatibility-on");
        run.Press(Key('L'), 10);
        check(Flow::ReadSettings(cfg).at("gpu_shared") == "off", "disable with Left");
        run.Shot("gpu-compatibility-off");

        // Restart the menu with an old marker, but an explicit Off saved by the user.
        if (std::FILE* f = std::fopen(marker.c_str(), "wb")) std::fclose(f);
        check(std::filesystem::exists(marker), "prepare legacy marker");
        Run reopened;
        reopened.out = argv[2];
        reopened.app.Start();
        reopened.Press({}, 120);
        reopened.Act("select:0100f00000002000", 60);
        reopened.Act("options");
        reopened.ToRow("GPU compatibility fix");
        reopened.Press(Key('a'), 10);
        check(Flow::ReadSettings(cfg).at("gpu_shared") == "on", "saved Off overrides legacy marker");
        reopened.Press(Key('a'), 10);
        check(Flow::ReadSettings(cfg).at("gpu_shared") == "off", "disable without removing legacy marker");
        check(std::filesystem::exists(marker), "legacy marker left untouched");
        return 0;
    }
    if (std::getenv("PREVIEW_VIEWS")) {
        ViewsManager(run); // (that part alone)
        return 0;
    }
    if (std::getenv("PREVIEW_CASES")) {
        // (that part alone: the views of PREVIEW_CASES's plugins, "Test <case>", a comma-separated list of cases (a card with
        // plugins' games of other consoles), its game brought forward, then turned by the right stick, then let go)
        std::vector<std::string> cases;
        for (std::string list = std::getenv("PREVIEW_CASES"); !list.empty();) {
            const std::size_t comma = list.find(',');
            cases.push_back(list.substr(0, comma));
            list = comma == std::string::npos ? std::string{} : list.substr(comma + 1);
        }
        for (const std::string& at : cases) {
            run.Act(("view:Test " + at).c_str(), 200);
            run.Shot(("cases-" + at + "-shelf").c_str());
            run.Press(Key('a'), 90);
            run.Shot(("cases-" + at + "-zoom").c_str());
            Flow::Input turn;
            turn.rsx = 0.8f;
            turn.rsy = 0.4f;
            for (int k = 0; k < 30; ++k) {
                run.Press(turn, 1);
            }
            run.Shot(("cases-" + at + "-turned").c_str());
            run.Press({}, 60);
            run.Shot(("cases-" + at + "-let-go").c_str());
            run.Press(Key('b'), 60);
        }
        return 0;
    }
    if (std::getenv("PREVIEW_STYLES")) {
        // (that part alone: each built-in style as its layout.js draws it, and as the software draws the native ones)
        StylesAlone(run, argv[1]);
        return 0;
    }
    if (std::getenv("PREVIEW_MEDIA_EMPTY")) {
        // (that part alone, on a card with no movies: the Media tab says so, and how to get back to the games)
        run.app.UseStyleNamed("front");
        run.Press({}, 40);
        run.Act("media");
        run.Press({}, 60);
        run.Shot("94z-media-empty");
        return 0;
    }
    if (std::getenv("PREVIEW_WIKI")) {
        WikiPictures(run, argv[1]); // (that part alone)
        return 0;
    }
    if (std::getenv("PREVIEW_LOADER")) {
        LoaderQuestions(run, argv[1]); // (that part alone)
        return 0;
    }
    if (std::getenv("PREVIEW_HOMEBREW")) {
        HomebrewTour(run); // (that part alone)
        return 0;
    }
    if (std::getenv("PREVIEW_POINTER")) {
        return PointerEveryStyle(run, argv[1]) == 0 ? 0 : 1; // (that part alone)
    }
    // A on a game: brought forward, as WiiFlow does, with its Start and Options buttons; halfway there, then there
    run.Press(Key('a'), 6);
    run.Shot("01a-zoom-moving");
    run.Press({}, 60);
    run.Shot("01a-zoom");
    run.Press(Key('R'), 20);
    run.Shot("01a-zoom-options-focused");
    run.Press(Key('a'), 30); // (its options, over it; Y closes them, back to it)
    run.Shot("01a-zoom-options-open");
    run.Press(Key('y'), 30);
    run.Press(Key('y'), 60); // (Y: the case turned round; X opens its options)
    run.Shot("01a-zoom-flipped");
    run.Press(Key('b'), 60);
    run.Shot("01a-zoom-back");
    // the options on their Start page (ZR), with what a start through LayeredFS would do; Y back to the shelf
    run.Act("start_settings", 30);
    run.Shot("01b-start-settings");
    // a Switch game through the game loader: CPU cores on six, then all back as it was
    run.ToRow("Start with", 10);
    run.Press(Key('R'), 2, 10);
    run.ToRow("CPU cores", 10);
    run.Press(Key('R'), 10);
    run.Shot("01c-options-performance");
    run.Press(Key('R'), 10);
    // its overlay's choices: the panel's opacity, one step and back
    run.ToRow("Panel opacity", 10);
    run.Press(Key('R'), 10);
    run.Shot("01d-options-overlay");
    run.Press(Key('L'), 10);
    run.ToRow("Start with", 10);
    run.Press(Key('L'), 2, 10);
    run.Press(Key('y'), 30);
    // the endless shelf: left past the first game, the last ones come on that side; then back
    run.Press(Key('L'), 4, 30);
    run.Press({}, 60);
    run.Shot("01c-endless-left");
    run.Press(Key('R'), 4, 30);
    run.Press({}, 60);
    run.Act("flip");
    run.Shot("02-flipped");
    run.Act("flip");
    // every way the games can stand
    for (int k = 1; k < static_cast<int>(ShelfStyle::Count); ++k) {
        run.Press(Key('S'), 400); // (long enough for the note that names it to go)
        char name[64];
        std::snprintf(name, sizeof name, "03-style-%d", k);
        run.Shot(name);
    }
    run.app.UseStyleNamed("coverflow");
    run.Wait();

    // a game's options: the second game of the pretend card has two sets of mods and three slots of saved data
    run.Act("select:0400f00000001000", 90);
    run.Shot("04-shelf-slot-in-use");
    run.Act("options");
    run.Shot("05-options");
    run.ToRow("Mods", 10);
    run.Shot("05b-options-mods");
    run.Press(Key('a'));
    run.ToRow("Mod set", 10);
    run.Press(Key('R'));
    run.Shot("06-options-changed");
    // a patch of a group turned on: the other of the group goes off (one resolution at a time)
    run.ToRow("Patch: 1440p", 10);
    run.Press(Key('a'), 20);
    run.Shot("06b-options-patch-group");
    run.Wait();
    // B: the focus to the categories; down one, and in again
    run.Press(Key('b'), 20);
    run.Press(Key('D'), 20);
    run.Shot("06c-options-categories");
    run.Press(Key('a'), 20);

    // its slots of saved data
    run.ToRow("Saved data", 10);
    run.Shot("07-options-saved-data");
    run.Press(Key('a'));
    run.Shot("08-slots");
    run.ToRow("New empty slot", 20);
    g_typed = "Hard mode / try 2"; // (the slash can't be in a folder's name: it is left out)
    run.Press(Key('a'), 30);
    run.Shot("09-slots-new-named");
    run.Wait();
    run.ToRow("Duplicate", 20);
    g_typed.clear();            // no name comes back from the keyboard
    run.Press(Key('a'), 30);
    run.Shot("10-slots-no-name-given");
    run.Press(Key('a'), 1); // yes: one frame, the one that says it is copying
    run.Shot("11-slots-copying");
    run.Press({}, 30);
    run.Shot("12-slots-copied");
    run.Wait();
    run.Press(Key('x'), 30);
    run.Shot("13-slots-delete-question");
    run.Press(Key('a'), 30);
    run.Shot("14-slots-deleted");
    run.Wait();
    run.ToRow("default", 20);
    run.Press(Key('x'), 30);
    run.Shot("15-slots-default-stays");
    run.Wait();
    run.ToRow("Hard mode try 2", 20);
    run.Press(Key('a'), 30); // another slot is put in use
    run.Shot("16-slots-picked");
    run.Wait();
    run.Press(Key('b'));

    // set to Game loader so launch hands over the NUP (and the advanced options, the game loader's, are listed)
    run.ToRow("Start", 10);
    run.Press(Key('R'), 2, 10);
    run.Shot("20a-options-game-loader");
    // the advanced options, behind their warning
    run.ToRow("Advanced", 10);
    run.Press(Key('a'), 30);
    run.Shot("17-advanced-warning");
    run.Press(Key('a'));
    run.Shot("18-advanced");
    run.ToRow("Reported RAM", 10);
    run.Press(Key('L'), 6, 10); // memory: from automatic down from the top
    run.ToRow("Loader memory reserve", 10);
    run.Press(Key('R'), 9, 10); // room: from automatic up from the bottom
    run.Shot("19-advanced-set");
    run.Press(Key('b'));
    run.Shot("20-options-advanced-set");
    run.Press(Key('y'));
    // what starting the game would hand over: A brings it forward, A on Start
    run.Press(Key('a'), 30);
    run.Shot("20b-zoom-game-loader");
    run.Press(Key('a'), 1);
    std::printf("launch: kind %d, nup \"%s\", room \"%s\"\n", static_cast<int>(run.last.kind), run.last.nup.c_str(), run.last.room.c_str());
    // and back to automatic, with X
    run.Act("options");
    run.ToRow("Advanced", 10);
    run.Press(Key('a'), 30);
    run.Press(Key('a'));
    run.ToRow("Reported RAM", 10);
    run.Press(Key('x'), 30);
    run.Shot("21-advanced-reset");
    run.ToRow("Loader memory reserve", 10);
    run.Press(Key('x'), 30);
    run.Wait();
    run.Press(Key('b'));
    run.Press(Key('y'));
    run.Press(Key('a'), 30);
    run.Press(Key('a'), 1);
    std::printf("launch: kind %d, nup \"%s\", room \"%s\"\n", static_cast<int>(run.last.kind), run.last.nup.c_str(), run.last.room.c_str());

    // the file that isn't a container
    run.Press(Key('R'), 2, 60);
    run.Press(Key('a'), 30);
    run.Shot("22-not-a-container");
    run.Press(Key('R'), 4, 60);
    run.Shot("23-no-cover");
    run.Wait();

    // the extraction screen: the NUP, NSP and game card files; an NSP in parts, its joining asked; back to the shelf
    run.Act("extraction", 30);
    run.Shot("23b-extraction");
    run.Press(Key('D'), 2, 20);
    run.Shot("23c-extraction-file");
    for (int k = 0; k < 2; ++k) { // (down to the NSP in parts)
        run.Press(Key('D'), 10);
    }
    run.Shot("23d-extraction-parts");
    run.Press(Key('x'), 30);
    run.Shot("23e-extraction-join-question");
    run.Press(Key('b'), 30);
    run.Press(Key('b'), 30);

    // the menu's own settings, and the folder picker
    run.Act("settings");
    run.Shot("24-settings");
    run.ToRow("Download missing covers", 20);
    run.Press(Key('a'), 30);
    run.Shot("25-settings-download");
    run.Wait();
    run.ToRow("Transfer speed limit", 20);
    run.Press(Key('R'), 4, 20);
    run.Shot("26-settings-receiver-pace");
    run.Press(Key('L'), 4, 20);
    // (the overlay's buttons: the list, one's time held, its buttons, a new one)
    run.ToRow("Overlay buttons", 20);
    run.Press(Key('a'), 20);
    run.Shot("26b-overlay-keys");
    run.Press(Key('D'), 20);
    run.Press(Key('L'), 20);
    run.Press(Key('R'), 3, 20);
    run.Shot("26c-overlay-keys-held");
    run.Press(Key('a'), 20);
    run.Shot("26d-overlay-combo-buttons");
    run.Press(Key('b'), 20);
    run.Press(Key('D'), 20);
    run.Press(Key('a'), 20);
    run.Press(Key('a'), 20);
    run.Press(Key('b'), 20);
    run.Shot("26e-overlay-combo-too-few");
    run.Press(Key('a'), 20);
    run.Press(Key('D'), 4, 20);
    run.Press(Key('a'), 20);
    run.Press(Key('D'), 1, 20);
    run.Press(Key('a'), 20);
    run.Shot("26f-overlay-combo-new");
    run.Press(Key('b'), 20);
    run.Shot("26g-overlay-keys-added");
    run.Press(Key('b'), 20);
    run.ToRow("Games folder", 20);
    run.Press(Key('a'));
    run.Shot("27-picker");
    run.Press(Key('b'));
    run.Shot("28-picker-up");
    run.Press(Key('b'));
    run.Shot("29-picker-root");
    run.Press(Key('b'));

    // files from a computer
    run.ToRow("Receive files from a computer", 20);
    run.Press(Key('a'), 30);
    run.Shot("35-transfer-waiting");
    g_transfer.connected = g_transfer.busy = true;
    g_transfer.current = "Receiving /nx2-flow/games/Pretend Game Seven [0400F00000071000].nup";
    g_transfer.total = 6200ull << 20;
    g_transfer.queue_now = 1;
    g_transfer.files = 2;
    g_transfer.bytes = 181ull << 20;
    g_transfer.lines.push_back("192.168.0.20 connected");
    g_transfer.lines.push_back("PUT /nx2-flow/covers/ids.txt: 212 B (0.1 MB/s)");
    g_transfer.lines.push_back("PUT /nx2-flow/games/Another Pretend Game.nup: 180.6 MiB in 6.9 s (26.2 MB/s)");
    for (int k = 1; k <= 40; ++k) { // (some seconds of a steady pace, for the figure to settle)
        g_transfer.done = static_cast<std::uint64_t>(k) * (27ull << 20) / 4 + (2600ull << 20);
        run.Press({}, 15);
    }
    run.Shot("36-transfer-receiving");
    run.Press(Key('b'), 30);
    run.Shot("37-transfer-leave-question");
    run.Press(Key('b'), 30);
    g_transfer.busy = false;
    g_transfer.connected = false;
    g_transfer.files = 3;
    g_transfer.bytes = 6381ull << 20;
    g_transfer.lines.push_back("PUT /nx2-flow/games/Pretend Game Seven [0400F00000071000].nup: 6200.0 MiB in 238.4 s (26.0 MB/s)");
    g_address.clear();
    run.Press({}, 200);
    run.Shot("38-transfer-no-network");
    g_address = "192.168.0.50";
    g_transfer.files = 0;
    run.Press(Key('b'));
    run.Wait();

    // the light theme
    run.app.UseStyleNamed("showroom");
    run.ToRow("Theme", 20);
    run.Press(Key('R'));
    run.Shot("39-settings-light");
    run.Press(Key('b'));
    run.Press(Key('L'), 8, 30);
    run.Press(Key('R'), 90);
    run.Shot("40-shelf-light");
    run.Act("select:0400f00000001000", 60); // (set to the game loader above: its options have Advanced)
    run.Act("options");
    run.Shot("41-options-light");
    run.ToRow("Saved data", 10);
    run.Press(Key('a'));
    run.Shot("42-slots-light");
    run.Press(Key('b'));
    run.ToRow("Advanced", 10);
    run.Press(Key('a'), 30);
    run.Shot("43-advanced-warning-light");
    run.Press(Key('b'));
    run.Press(Key('y'));
    run.Act("transfer");
    run.Shot("44-transfer-light");
    run.Press(Key('b'));
    // restore dark theme in menu.cfg before subsequent runs
    run.Act("settings");
    run.ToRow("Theme", 10);
    run.Press(Key('L'));
    run.Press(Key('b'));

    // a card with no games
    Flow::SetCardRoot(std::string{argv[1]} + "/empty");
    Run none;
    none.out = argv[2];
    none.app.Start();
    none.Press({}, 30);
    none.Shot("45-no-games");

    // in-app crash report viewer + Switch 1 host warning on the Game Sheet
    Flow::SetCardRoot(argv[1]);
    g_host.program_id = 0x0100AABB00001000ull;
    g_host.total_memory = 6900ull << 20;
    g_host.remote_gpu_memory = 96ull << 20;
    g_host.sysres_memory = 0;
    Run diag;
    diag.out = argv[2];
    diag.app.Start();
    diag.Press({}, 120);
    diag.Act("select:0400f00000001000", 60); // Lantern Harbor (has crash.txt and log.txt)
    diag.Act("options");
    diag.Shot("46-sheet-host-warning");
    diag.ToRow("View crash log", 10);
    diag.Press(Key('a'), 30);
    diag.Shot("47-crash-viewer");
    diag.Press(Key('x'), 30); // switch to log.txt
    diag.Shot("48-log-viewer");
    // restore Switch 2 host for remaining runs
    g_host.program_id = 0x0400F00000001000ull;
    g_host.total_memory = 9120ull << 20;
    g_host.remote_gpu_memory = 192ull << 20;
    g_host.sysres_memory = 64ull << 20;

    // container health check: healthy game (via X on the game sheet)
    Flow::SetCardRoot(argv[1]);
    run.Act("options");
    run.Press(Key('x'), 30);
    run.Shot("46-health-ok");
    run.Press(Key('b'));
    run.Press(Key('y'));

    // container health check: oversized zstd warning + pre-launch confirmation dialog
    const std::string warn_card = std::string{argv[1]} + "/health_warn";
    std::error_code ec;
    std::filesystem::create_directories(warn_card + "/nx2-flow/games", ec);
    std::filesystem::create_directories(warn_card + "/switch/nx2-flow", ec);
    Flow::SetCardRoot(warn_card);
    if (std::FILE* f = std::fopen(Flow::OnCard("/switch/nx2-flow/nx2-game.nro").c_str(), "wb")) {
        std::fputs("preview stub\n", f);
        std::fclose(f);
    }
    if (std::FILE* f = std::fopen(Flow::OnCard("/nx2-flow/menu.cfg").c_str(), "wb")) {
        std::fputs("start\tloader\n", f);
        std::fclose(f);
    }
    // Minimal NUP with a 320 MiB Zstandard entry ("Data/World.pack") to preview the warning UI.
    {
        auto wr32 = [](std::vector<unsigned char>& b, std::size_t o, std::uint32_t v) {
            for (int i = 0; i < 4; ++i) b[o + i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
        };
        auto wr64 = [](std::vector<unsigned char>& b, std::size_t o, std::uint64_t v) {
            for (int i = 0; i < 8; ++i) b[o + i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
        };
        const std::string fname = "Data/World.pack";
        const std::string title = "Big Pack Adventure";
        const std::string pub = "Preview Studio";
        const std::string ver = "1.0.0";
        std::vector<unsigned char> meta;
        auto add_fact = [&](std::uint16_t k, const std::string& v) {
            const std::size_t at = meta.size();
            meta.resize(at + 8 + v.size(), 0);
            meta[at] = static_cast<unsigned char>(k & 0xFF);
            meta[at + 1] = static_cast<unsigned char>(k >> 8);
            wr32(meta, at + 4, static_cast<std::uint32_t>(v.size()));
            std::memcpy(meta.data() + at + 8, v.data(), v.size());
        };
        add_fact(1, std::string{"META"} + std::string(0x7C, '\0'));
        add_fact(4, ver);
        add_fact(5, title);
        add_fact(6, pub);

        const std::uint64_t pool_at = 0x30 + 0x40 + 0x18 + 0x50;
        const std::uint64_t toc_size = pool_at + fname.size();
        const std::uint64_t meta_at = 0x80 + toc_size;
        const std::uint64_t file_at = meta_at + meta.size();
        const std::uint64_t kept = 4096;
        std::vector<unsigned char> nup(static_cast<std::size_t>(file_at + kept), 0);
        std::memcpy(nup.data(), "NUP\x01", 4);
        wr64(nup, 0x08, 0x80);
        wr64(nup, 0x10, toc_size);
        wr64(nup, 0x38, file_at + kept);
        wr32(nup, 0x48, 1);
        std::memcpy(nup.data() + 0x80, "TOC\x01", 4);
        wr32(nup, 0x80 + 0x04, 1);
        wr64(nup, 0x80 + 0x08, 1);
        wr64(nup, 0x80 + 0x10, 1);
        wr64(nup, 0x80 + 0x18, pool_at);
        wr64(nup, 0x80 + 0x20, fname.size());
        const std::size_t pkg = 0x80 + 0x30;
        wr64(nup, pkg + 0x00, 0x0400F00000009000ull);
        wr32(nup, pkg + 0x0C, 0);
        wr64(nup, pkg + 0x20, meta_at);
        wr32(nup, pkg + 0x28, static_cast<std::uint32_t>(meta.size()));
        const std::size_t fe = 0x80 + 0x30 + 0x40 + 0x18;
        wr32(nup, fe + 0x00, 0);
        wr32(nup, fe + 0x04, static_cast<std::uint32_t>(fname.size()));
        wr64(nup, fe + 0x08, 320ull << 20);
        wr64(nup, fe + 0x10, file_at);
        wr64(nup, fe + 0x18, kept);
        nup[fe + 0x40] = 1; // zstd
        std::memcpy(nup.data() + 0x80 + pool_at, fname.data(), fname.size());
        std::memcpy(nup.data() + meta_at, meta.data(), meta.size());
        if (std::FILE* f = std::fopen(Flow::OnCard("/nx2-flow/games/Big Pack Adventure.nup").c_str(), "wb")) {
            std::fwrite(nup.data(), 1, nup.size(), f);
            std::fclose(f);
        }
    }
    Run warn;
    warn.out = argv[2];
    warn.app.Start();
    warn.Press({}, 30);
    warn.Act("options");
    warn.Press(Key('x'), 30);
    warn.Shot("47-health-zstd-warning");
    warn.Press(Key('b'));
    warn.Press(Key('y'));
    warn.Press(Key('a'), 30); // (brought forward, then Start)
    warn.Press(Key('a'), 30);
    warn.Shot("48-launch-warning");

    // every style drawn by its layout.js (as on the GPU), and the list of styles
    Run scripts;
    scripts.out = argv[2];
    Flow::SetCardRoot(argv[1]);
    scripts.app.ForceScriptLayouts(true);
    scripts.app.Start();
    scripts.Press({}, 60);
    scripts.Press(Key('R'), 2, 90);
    // a game brought forward as its layout.js drew it: from the place it had
    scripts.Press(Key('a'), 8);
    scripts.Shot("50a-script-zoom-moving");
    scripts.Press({}, 60);
    scripts.Shot("50a-script-zoom");
    scripts.Press(Key('b'), 60);
    for (int k = 0; k < 25; ++k) {
        char name[64];
        std::snprintf(name, sizeof name, "50-script-%02d", k);
        scripts.Press({}, 400);
        scripts.Shot(name);
        scripts.Press(Key('S'), 1);
    }
    scripts.Act("settings", 30);
    scripts.ToRow("Style", 20);
    scripts.Press(Key('a'), 30);
    scripts.Shot("51-styles");
    // views: the next one with the left stick (homebrew among them), and the views screen
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('b'), 30);
    for (int k = 0; k < 4; ++k) {
        scripts.Press(Key('r'), 90);
        char name[64];
        std::snprintf(name, sizeof name, "52-view-%d", k);
        scripts.Shot(name);
    }
    // an installed title (the view the loop ends on): its options, and its saved data: the console's own, or a slot
    scripts.Act("options", 30);
    scripts.Shot("54-installed-options");
    scripts.ToRow("Saved data", 10);
    scripts.Press(Key('a'), 30);
    scripts.Shot("55-installed-saves");
    scripts.ToRow("Copy the console", 20);
    g_typed = "console";
    scripts.Press(Key('a'), 1); // (one frame: the one that says it is copying)
    scripts.Shot("56-installed-copying");
    scripts.Press({}, 30);
    scripts.Shot("57-installed-copy-not-on-a-pc");
    g_typed.clear();
    scripts.Press(Key('a'), 30);
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('b'), 30);
    scripts.Act("settings", 30); // (Settings opens on its Views section, the first)
    scripts.Shot("53-views");
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('b'), 30);
    // where the games are read from: the SD card, a (pretend) USB drive, a (pretend) PC on the network
    {
        Run from;
        from.out = argv[2];
        from.app.Start();
        from.Press({}, 240);
        from.Act("settings", 30);
        from.ToRow("Games from", 20);
        from.Shot("70-games-from-sd");
        // with a kaiHEN that reads games from the SD card only: neither can be chosen, and it is said
        Platform::g_pretend_stock = true;
        from.Press(Key('R'), 1, 30);
        from.Shot("69-games-from-refused");
        from.Press(Key('L'), 1, 30);
        from.Press({}, 300);
        Platform::g_pretend_stock = false;
        Platform::g_pretend_drive = true;
        from.Press(Key('R'), 240); // (a USB drive: read on its thread, then listed)
        from.Shot("71-games-from-usb");
        from.ToRow("USB drive speed", 20);
        from.Shot("72-usb-speed");
        from.ToRow("Games from", 20);
        Platform::g_pretend_pc = true;
        from.Press(Key('R'), 240); // (a PC)
        from.Shot("73-games-from-pc");
        from.ToRow("PC speed", 20);
        from.Shot("74-pc-speed");
        from.ToRow("PC address", 20);
        from.Shot("75-pc-address");
        from.Press(Key('b'), 20);
        from.Press(Key('b'), 60);
        from.Press({}, 400);
        from.Shot("76-shelf-from-pc");
        // over Wi-Fi: measured again, and asked before a start
        Platform::g_pretend_wifi = true;
        from.Act("settings", 30);
        from.ToRow("PC speed", 20);
        from.Press(Key('a'), 240);
        from.Shot("77-pc-speed-wifi");
        from.Press(Key('b'), 20);
        from.Press(Key('b'), 60);
        from.Press(Key('L'), 3, 30); // (onto one of the PC's games)
        from.Press({}, 400);
        from.Shot("78-shelf-pc-game");
        from.Press(Key('a'), 60);
        from.Shot("79-start-over-wifi");
        from.Press(Key('a'), 60);
        from.Shot("80-start-over-wifi-2");
        Platform::g_pretend_drive = Platform::g_pretend_pc = Platform::g_pretend_wifi = false;
    }
    for (const char* id : {"cartridges", "pixel-list", "super", "pastel", "cards", "details", "boxes", "channels", "glass", "front"}) {
        scripts.app.UseStyleNamed(id);
        scripts.Press({}, 120);
        scripts.Shot((std::string{"54-"} + id).c_str());
    }
    // the sources: asked as the menu first starts (the USB drive turned on, the PC left off), then the settings' corner
    {
        scripts.app.OpenSources(true);
        scripts.Press({}, 30);
        scripts.Shot("92-sources-welcome");
        scripts.Press(Key('R'), 20);
        scripts.Press(Key('D'), 1, 20);
        scripts.Press(Key('R'), 20);
        scripts.Shot("92b-sources-welcome-usb-off-pc-on");
        scripts.Press(Key('L'), 20);
        scripts.Press(Key('U'), 1, 20);
        scripts.Press(Key('L'), 20);
        scripts.Press(Key('b'), 30);
        scripts.Act("settings", 30);
        scripts.Shot("93-settings-categories");
        scripts.Press(Key('D'), 3, 20);
        scripts.Shot("93a-settings-look");
        scripts.ToRow("USB drive", 20);
        scripts.Shot("93b-settings-sources");
        scripts.Press(Key('b'), 20);
        scripts.Press(Key('b'), 30);
    }
    // the launch screens: Channels' banner (a game with a picture of its own, then the next, with its icon floating), its
    // Start (the intro, halfway), then each other kind of intro halfway, stopped with B before the start
    {
        scripts.app.UseStyleNamed("channels");
        scripts.Press({}, 60);
        scripts.Press(Key('a'), 40);
        scripts.Shot("90-launch-banner");
        scripts.Press(Key('r'), 40);
        scripts.Shot("90b-launch-banner-next");
        scripts.Press(Key('R'), 10);
        scripts.Shot("90c-launch-banner-options-focused");
        scripts.Press(Key('L'), 10);
        scripts.Press(Key('a'), 25);
        scripts.Shot("90d-launch-intro-fade");
        scripts.Press(Key('b'), 20);
        scripts.Press(Key('b'), 30);
        const std::pair<const char*, int> kIntros[] = {{"waves", 50}, {"tiles", 45}, {"cartridges", 32}, {"pixel-list", 20}, {"grid", 22}};
        for (const auto& [id, frames] : kIntros) {
            scripts.app.UseStyleNamed(id);
            scripts.Press({}, 60);
            scripts.Press(Key('a'), frames);
            scripts.Shot((std::string{"91-intro-"} + id).c_str());
            scripts.Press(Key('b'), 30);
        }
        // (a shelf's: its case brought forward first, then the intro)
        scripts.app.UseStyleNamed("coverflow");
        scripts.Press({}, 60);
        scripts.Press(Key('a'), 60);
        scripts.Press(Key('a'), 25);
        scripts.Shot("91-intro-coverflow");
        scripts.Press(Key('b'), 30);
    }
    // Media: Front's tabs reached with Up, its Media tab pressed with A (its movies, each by a picture of it and its name), the
    // next movie, then one played (its controls, a jump ahead, paused), and its Games tab again
    {
        scripts.Press(Key('b'), 2, 30); // (the case Coverflow brought forward, put back)
        scripts.app.UseStyleNamed("front");
        scripts.Press({}, 40);
        scripts.Act("media", 60);
        scripts.Shot("94a-media-movies");
        scripts.Press(Key('R'), 40);
        scripts.Shot("94b-media-next");
        scripts.Press(Key('a'), 30);
        scripts.Shot("95-player");
        scripts.Press(Key('R'), 15);
        scripts.Shot("95a-player-jump");
        scripts.Press(Key('a'), 30);
        scripts.Shot("95b-player-paused");
        scripts.Press(Key('b'), 30);
        scripts.Act("games", 40);
        scripts.Shot("94c-media-games-again");
    }
    // a folder made on an empty place of Glass, then a game carried onto it (A held, then A on the folder)
    {
        scripts.app.UseStyleNamed("glass");
        scripts.Press({}, 30);
        scripts.Press(Key('D'), 2, 10); // (the third row: an empty place)
        scripts.Press(Key('R'), 2, 10);
        g_typed = "Favourites";
        scripts.Press(Key('a'), 30);
        g_typed.clear();
        scripts.Shot("58-folder-made");
        scripts.Press(Key('U'), 2, 10);
        Flow::Input hold = Key('a');
        hold.hold_a = true;
        scripts.Press(hold, 1);
        Flow::Input held;
        held.hold_a = true;
        scripts.Press(held, 40, 1);
        scripts.Press({}, 10);
        scripts.Press(Key('D'), 2, 10);
        scripts.Shot("59-folder-carry");
        scripts.Press(Key('a'), 40);
        scripts.Shot("60-folder-dropped");
        scripts.Press(Key('a'), 40);
        scripts.Shot("63-folder-open");
        scripts.Press(Key('b'), 30);
    }
    // the pointer (a Joy-Con 2 as a mouse): hovering a tile of Channels (a hand, "P1"), then the arrow on Coverflow
    Flow::Input point;
    point.pointer = true;
    scripts.app.UseStyleNamed("channels");
    scripts.Press({}, 60);
    for (int k = 0; k < 20; ++k) {
        point.px = 300 + k * 20, point.py = 160 + k * 6;
        scripts.Press(point, 1);
    }
    scripts.Shot("55-pointer-hand");
    scripts.app.UseStyleNamed("coverflow");
    point.px = 900, point.py = 260;
    scripts.Press(point, 30);
    point.px = 901;
    scripts.Press(point, 1);
    scripts.Shot("56-pointer-arrow");
    // the focus moved down off the games onto the buttons, then along them
    scripts.Press({}, 30);
    scripts.Press(Key('D'), 30);
    scripts.Press(Key('R'), 30);
    scripts.Shot("57-focus-buttons");
    scripts.ProgressShot("64-progress");
    // right held past the last game: still on the games (the buttons are only up and down); then the way out, asked first
    scripts.Press(Key('b'), 30);
    scripts.Press(Key('R'), 40, 4);
    scripts.Shot("61-right-at-the-end");
    scripts.Act("exit", 30);
    scripts.Shot("62-exit-question");
    scripts.Press(Key('b'), 30);
    ViewsManager(scripts);
    PointerEveryStyle(scripts, argv[1]);
    return 0;
}
