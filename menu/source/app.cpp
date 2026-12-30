// SPDX-License-Identifier: GPL-2.0-or-later

#include "app.h"
#include "modern_ffi.h"
#include "standin.h"
#include "banner.h"
#include "sound.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

#include <sys/stat.h>

#include "compat_extract.h"
#include "covers.h"
#include "media.h"
#include "platform.h"
#include "transfer.h"

namespace Flow {

using namespace SwitchFrontend::Ui;

namespace {

constexpr int kRowH = 52;
constexpr int kRowGap = 8;
constexpr int kPickerRows = 8;
constexpr int kSettingsVisible = 7;
constexpr int kSavesVisible = 6;
constexpr int kLogVisible = 21;

// The rows of a game's options, of the settings.
enum SheetRow { kSheetLog, kSheetModsOn, kSheetMods, kSheetHooks, kSheetSaves, kSheetStart, kSheetDonor, kSheetSelf, kSheetWhole, kSheetAdvanced, kSheetViewLog, kSheetPlace = 40 };
constexpr int kSheetOverlay = 156;  // (the game loader's overlay: on, off, or as the game's kind says)
constexpr int kSheetCheck = 157;    // (the NUP file checked: the "Check file" screen)
constexpr int kSheetNoPatches = 158; // (a game with no patch folder: where they go)
constexpr int kSheetName = 160;       // (its name on the shelf: its own, or one the user gave it)
constexpr int kSheetCoverNow = 161;   // (its cover: what there is)
constexpr int kSheetCoverCode = 162;  // (GameTDB's code for it, in covers/ids.txt)
constexpr int kSheetCoverGet = 163;   // (its cover downloaded, if it has none)
constexpr int kSheetCoverForce = 164; // (its cover downloaded again)
// The categories of a game's options, in their order: how it starts first.
// Performance and Overlay are the game loader's: listed only for a game it starts.
enum SheetCat { kCatStart, kCatPerf, kCatOverlay, kCatMods, kCatSaves, kCatTrouble, kCatLibrary, kCatCovers, kCatCount };
constexpr const char* kCatNames[kCatCount] = {"Start", "Performance", "Overlay", "Mods", "Saved data", "Troubleshooting", "Library", "Covers"};
constexpr int kSheetCfgItem = 500;   // (a row for each of kCfgOptions: kSheetCfgItem + its place)
constexpr int kSheetPluginItem = 700; // (a row for each of a plugin's options, for one of its games: kSheetPluginItem + its place)

// The game loader's choices kept in a game's game.cfg, each a key and its values ("" is the default: the key left out).
// A key "show:<item>" is one item of the comma list show= (on or off). (loader/runtime/game.c reads them all at the start.)
struct CfgOption {
    int cat;
    const char* key;
    const char* label;
    int count;
    const char* values[10];
    const char* shown[10];
    const char* help;
    bool switch1_only;
};
constexpr CfgOption kCfgOptions[] = {
    // (a help's part after a \x02 is its warning, drawn in the warnings' colours: DrawHelp)
    {kCatPerf, "framerate", "Frame rate limit", 6, {"", "unlocked", "30", "40", "60", "120"},
     {"Game's own", "Unlocked", "30 fps", "40 fps", "60 fps", "120 fps"},
     "The most frames a second, in place of the game's own limit. A game with a limit of its own besides, or too heavy for the console, "
     "stays below. Experimental."
     "\x02Many games count their time in frames: they run too fast or too slow, or misbehave. Set it back if this one does.", false},
    {kCatPerf, "refresh", "Screen refresh rate", 3, {"", "60", "120"}, {"Automatic", "60 Hz", "120 Hz"},
     "How often the screen refreshes: it isn't the game's fps. Automatic: 120 Hz with a limit of 40 or 120 fps, else as the console has it. "
     "A screen that can't do 120 Hz stays at 60. Experimental.", true},
    {kCatPerf, "over60", "Over 60 fps (EXPERIMENTAL)", 2, {"", "on"}, {"Off", "On"},
     "Off: a Switch game is shown at most 60 times a second, as always, whatever the frame rate limit. On: with a limit of Unlocked or "
     "120 fps (or Force frame rate at 90 or 120) and a 120 Hz screen, it may be shown at up to 120."
     "\x02\x03" "COMPLETELY EXPERIMENTAL: most Switch games count their time in frames and run TOO FAST above 60 (twice as fast at 120), "
     "or only parts of them do (characters, camera, effects ahead of the music). Only for a game known to keep its speed, or with a mod "
     "made for it.", true},
    {kCatPerf, "resolution", "3D resolution (EXPERIMENTAL)", 9, {"", "360", "480", "540", "720", "900", "1080", "1440", "2160"},
     {"Game's own", "360p", "480p", "540p", "720p", "900p", "1080p", "1440p", "2160p (4K)"},
     "The size the game's 3D is drawn at; the picture the TV gets keeps its size. More: sharper and slower. Less: faster. "
     "The overlay's Experimental page changes it while playing."
     "\x02\x03" "COMPLETELY EXPERIMENTAL: it may CRASH the game or break its picture. A Switch 2 game gives its own memory for it: above 720p "
     "it may not work. Set it back to Game's own if anything goes wrong.", false},
    {kCatPerf, "forcefps", "Force frame rate (EXPERIMENTAL)", 4, {"", "60", "90", "120"}, {"Off", "60 fps", "90 fps", "120 fps"},
     "Past the game's own limit, for a game that waits for the screen. Over 60 fps only a 120 Hz screen shows them."
     "\x02\x03" "COMPLETELY EXPERIMENTAL: a game that counts its time in frames runs much too fast, and some can't be forced at all.", false},
    {kCatPerf, "boost", "CPU boost", 2, {"", "always"}, {"Game's own", "Always"},
     "A faster CPU all the time, not only while the game loads."
     "\x02The console slows the GPU down for it, so most games LOSE frames. Only for a game held back by the CPU.", false},
    {kCatPerf, "cores", "CPU cores", 2, {"", "wide"}, {"Three (as made)", "Six (wide)"},
     "A Switch game is made for three cores. Six: its main thread keeps a core to itself and its other threads also run on the Switch "
     "2's cores 3 to 5. The overlay switches it too (More CPU cores)."
     "\x02If the game doesn't start, or crashes, with Six, set it back to Three.", true},
    {kCatPerf, "mode", "Console mode", 3, {"", "handheld", "docked"}, {"Console's", "Handheld", "Docked"},
     "Changes only the picture the game makes (its size and detail), as it would in that mode. It doesn't change the console's "
     "speeds: that is Docked speeds in handheld."
     "\x02" "Docked while in handheld: a larger picture at the handheld speeds. Some games show fewer frames.", false},
    {kCatPerf, "handheldboost", "Docked speeds in handheld", 2, {"", "on"}, {"Off", "On a charger"},
     "In handheld on a charger, the speeds the console uses docked: a faster GPU. It does nothing docked or on the battery, and it "
     "isn't Nintendo's Handheld Mode Boost."
     "\x02More heat, and the charger may not keep the battery up.", false},
    {kCatPerf, "fsr", "FSR 1 (sharper picture)", 4, {"", "on", "sharper", "none"}, {"Off", "On", "On, sharper", "Off, no memory kept"},
     "AMD's FSR 1 on the finished picture: a game that shows 720p is made 1080p and sharpened, one at 1080p is sharpened only. "
     "It costs some GPU. The overlay switches it too; the last choice gives the game the 16 MB it keeps ready.", true},
    {kCatPerf, "compat_memory", "Compat memory", 3, {"", "2048", "1536"}, {"Automatic (up to 3072 MB)", "2048 MB", "1536 MB"},
     "Memory kept for the Switch 2's Switch graphics code. Less gives the game more, for heavy texture mods; it adds no frames."
     "\x02Too little may break the graphics or CRASH the game, even hours into it: save often.", true},
    {kCatPerf, "vrr", "Variable refresh (VRR)", 3, {"", "on", "off"}, {"Unchanged", "On", "Off"},
     "The screen's variable refresh while the game runs."
     "\x02Some screens flicker with it when the frame rate jumps: set it to Off then.", false},
    {kCatOverlay, "fps", "Frame rate panel", 2, {"", "on"}, {"Off", "On"},
     "Shows the panel with the frame rate at the top left from the start.", false},
    {kCatOverlay, "panelshown", "Panel on the screen", 2, {"", "off"}, {"Shown", "Hidden"},
     "Hidden: the panel stays off until the overlay's menu turns it on; what it shows is kept. The overlay's Performance panel row "
     "is this one.", false},
    {kCatOverlay, "opacity", "Panel opacity", 4, {"", "75", "50", "25"}, {"Solid", "75%", "50%", "25%"},
     "How see-through the panel is.", false},
    {kCatOverlay, "panel", "Panel", 5, {"", "fps", "compact", "full", "graphs"}, {"Default", "Frame rate only", "Compact", "Full", "Graphs"},
     "How much the panel shows, and how.", false},
    {kCatOverlay, "show:cpu", "Panel shows CPU", 2, {"", "on"}, {"Off", "On"}, "The CPU's load, besides the frame rate.", false},
    {kCatOverlay, "show:gpu", "Panel shows GPU", 2, {"", "on"}, {"Off", "On"}, "The GPU's load, besides the frame rate.", false},
    {kCatOverlay, "show:ram", "Panel shows memory", 2, {"", "on"}, {"Off", "On"}, "The memory the game has used, of all it can use, besides the frame rate.", false},
    {kCatOverlay, "show:res", "Panel shows resolution", 2, {"", "on"}, {"Off", "On"}, "The game's resolution, besides the frame rate.",
     false},
    {kCatOverlay, "show:mode", "Panel shows console mode", 2, {"", "on"}, {"Off", "On"}, "Handheld or docked, besides the frame rate.",
     false},
    {kCatOverlay, "panelback", "Panel background", 2, {"", "lines"}, {"One box", "A box under each line"},
     "One box under the whole panel, or a box under each of its lines.", false},
    {kCatOverlay, "gputime", "GPU frame time", 2, {"", "off"}, {"Measured", "Not measured"},
     "Not measured: the GPU's time for each frame isn't timed (the panel shows no GPU time).", false},
    {kCatTrouble, "launch_screen", "Launch screen", 2, {"", "off"}, {"Shown", "Skipped"},
     "The style's screen and intro when this game is chosen. Skipped: A on it starts it at once.", false},
};
constexpr int kCfgCount = static_cast<int>(sizeof kCfgOptions / sizeof *kCfgOptions);
// (an option the game loader has on this console: a Switch 1's has no FSR or compat memory, which are for Switch games on a
// Switch 2, and its screen no 120 Hz, no variable refresh and no docked speeds on a charger; game.c leaves them out there)
// (the options a 32-bit game has, given by its 32-bit modules rather than the game loader: ovl32 draws the overlay, rom32 answers the
// console mode. The others need the game loader: refresh and VRR (through the Switch 2's code for Switch games), compat memory,
// resolution, forced frame rate, FSR, CPU cores, docked speeds in handheld)
bool For32Bit(const CfgOption& o) {
    for (const char* key : {"framerate", "boost", "mode", "fps", "panelshown", "opacity", "panel", "show:cpu", "show:gpu", "show:ram",
                            "show:res", "show:mode", "panelback", "gputime"}) {
        if (std::strcmp(o.key, key) == 0) {
            return true;
        }
    }
    return false;
}
// (what a 32-bit game's row adds to the option's help)
std::string Help32Bit(const CfgOption& o) {
    const std::string key = o.key;
    std::string help = o.help;
    if (key == "framerate") {
        help += " A 32-bit game: 40 fps is taken as 30, 120 as 60.";
    } else if (key == "mode") {
        help += " A 32-bit game is told it at its start: changed in the overlay, it needs a restart.";
    }
    return help;
}

bool OnThisConsole(const CfgOption& o) {
#ifdef NX2FLOW_SWITCH1
    for (const char* key : {"refresh", "over60", "handheldboost", "fsr", "compat_memory", "vrr"}) {
        if (std::strcmp(o.key, key) == 0) {
            return false;
        }
    }
#else
    (void)o;
#endif
    return true;
}

// Where a choice of kCfgOptions stands in game.cfg: the place of its value (0, the default, when the key is left out).
int CfgChoice(const Settings& cfg, const CfgOption& o) {
    const std::string key = o.key;
    if (key.rfind("show:", 0) == 0) {
        const auto it = cfg.find("show");
        return it != cfg.end() && it->second.find(key.substr(5)) != std::string::npos ? 1 : 0;
    }
    const auto it = cfg.find(key);
    if (it == cfg.end() || it->second.empty()) {
        return 0;
    }
    for (int k = 1; k < o.count; ++k) {
        if (it->second == o.values[k]) {
            return k;
        }
    }
    return -1; // (a value of its own, written by hand: shown as it is)
}

// Puts a choice of kCfgOptions in game.cfg: the default leaves the key out; show's items keep the list's order.
void SetCfgChoice(Settings& cfg, const CfgOption& o, int k) {
    const std::string key = o.key;
    if (key.rfind("show:", 0) == 0) {
        static const char* const kItems[] = {"cpu", "gpu", "ram", "res", "mode"};
        const std::string item = key.substr(5);
        const std::string was = cfg.count("show") ? cfg["show"] : "";
        std::string list;
        for (const char* it : kItems) {
            const bool on = it == item ? k == 1 : was.find(it) != std::string::npos;
            if (on) {
                list += (list.empty() ? "" : ",") + std::string{it};
            }
        }
        if (list.empty()) {
            cfg.erase("show");
        } else {
            cfg["show"] = list;
        }
        return;
    }
    if (k <= 0) {
        cfg.erase(key);
    } else {
        cfg[key] = o.values[k];
    }
}
constexpr int kSheetPatchItem = 300; // (a row for each of the game's patch folders: kSheetPatchItem + its place, at most 100)
constexpr int kSheetKaiItem = 400;   // (a row for each of kaiHEN's own, for a start through LayeredFS)
// kaiHEN's own patches, for every title it starts (a game's own are copied into nx2-flow/ there while it runs through LayeredFS)
constexpr const char* kKaihenPatches = "/kaihen/exefs_patches";

constexpr int kOverlayMb = 13;      // (the memory the loader's overlay takes from the game: loader/runtime/nx2.h NX2_OVERLAY_POOL)

// What the whole-RomFS option does, for the settings and a game's options.
constexpr const char* kWholeHelp =
    "Requires a kaiHEN fork that supports Whole RomFS (stock kaiHEN ignores it and runs as Off). Serves romfs.bin as the entire "
    "RomFS instead of layering individual files, allowing games with thousands of files to start (not used for unpacked romfs/ "
    "folders). Recommended: On, with the latest fork (20261208 or newer keeps romfs.bin open: smoother videos, faster starts).";

// The Start page's button.
constexpr int kSheetGo = 101;

// The red question before a title's save is enlarged.
constexpr const char* kEnlargeText =
    "Expands the donor title's save data for every console user. This writes to system save storage, cannot be undone, and has "
    "been tried on a few saves only. Existing saves are backed up to /nx2/.donor-saves/<title>/before-enlarge/, but power loss, "
    "SD removal, or an error can corrupt that title's save or, in the worst case, the console's save storage. Continue at your "
    "own risk?";

// The red question before a 32-bit game starts in place of a title whose kind can't be read.
constexpr const char* kBitsSure =
    "This game is 32-bit, and the donor title's architecture could not be verified. Over a 64-bit donor, the game will close on "
    "launch (nothing is damaged) and keep its save swap active until you reopen nx2-flow. If the screen stays black, open the host title plainly "
    "(press A), close it, then reopen it holding R.";

/// All the files of a folder of the card, and of the folders in it, in bytes.
std::uint64_t TreeSize(const std::string& card_path, int depth = 0) {
    std::vector<std::string> files;
    const std::vector<std::string> folders = ListFolders(card_path, &files);
    std::uint64_t total = 0;
    for (const std::string& f : files) {
        struct stat st {};
        if (stat(OnCard(card_path + "/" + f).c_str(), &st) == 0) {
            total += static_cast<std::uint64_t>(st.st_size);
        }
    }
    if (depth < 8) {
        for (const std::string& d : folders) {
            total += TreeSize(card_path + "/" + d, depth + 1);
        }
    }
    return total;
}

// Where the console's keys are looked for, to unpack an NSP file (Lockpick_RCM writes them there).
constexpr const char* kKeys = "/switch/prod.keys";

/// The folder of a game's saves while it runs through LayeredFS (one folder per user in it): apart from the game loader's,
/// which keeps one save for all.
/// (an installed title's first entry in its list of slots: the console's own saved data, nothing swapped)
const char* const kConsoleSlot = "\x01" "console";
std::string LayeredSlotFolder(const Game& game, const std::string& slot) {
    if (game.Nx2Layered()) {
        // (nx2-layered's own folder: its slots, save-lfs and save-lfs-<N>, so that both tools go on from the same saves)
        return slot.empty() || slot == "default" ? game.path + "/save-lfs" : game.path + "/save-lfs-" + slot;
    }
    return slot.empty() || slot == "default" ? game.Folder() + "/lfs-save" : game.Folder() + "/lfs-saves/" + slot;
}

/// The same game's NUP file, listed with its folder, or null.
const Game* NupDup(const Game& game) {
    for (const Game& d : game.dups) {
        if (d.form == Game::Form::Nup) {
            return &d;
        }
    }
    return nullptr;
}

std::string OneLine(std::string s) {
    for (char& ch : s) {
        if (ch == '\n') {
            ch = ' ';
        }
    }
    return s;
}

// The folder of a mod set, as the loader picks it: mods/ for none, modsets/<name>/ for one.
static std::string folder_of_set(const Game& game, const std::string& set) {
    return game.Folder() + (set.empty() ? "/mods" : "/modsets/" + set);
}

// The mods checked for a start through LayeredFS (game.cfg's modson: names of folders of modsets/, a | between them).
constexpr int kSheetModItem = 200;  // (a row for each mod set: kSheetModItem + its place in mod_sets)
constexpr int kSheetSdSaves = 150;  // (the game's saves straight on the card, or swapped with the title's)
constexpr int kSheetStandin = 151;  // (the service stand-in module, put in the game's code or not)
constexpr int kSheetLanguage = 153;  // (the language the game is told of, game.cfg's language=; the game loader)
constexpr int kSheetDlc = 154;       // (its add-on content, given to it or not)
constexpr int kSheetPerfReset = 155; // (the performance options back to their defaults)
constexpr int kSheetGpu = 152;      // (graphics memory, main.npdm's word 0x10: the game's own, or forced; LayeredFS)
// (each row of a game's options has a number of its own: two with the same one did each other's work, the overlay's
// switch changing the game's language. The compiler checks it; the rows made in numbers are kSheetModItem and up)
constexpr int kSheetIds[] = {kSheetLog, kSheetModsOn, kSheetMods, kSheetHooks, kSheetSaves, kSheetStart, kSheetDonor, kSheetSelf, kSheetWhole,
                             kSheetAdvanced, kSheetViewLog, kSheetPlace, kSheetGo, kSheetSdSaves, kSheetStandin, kSheetGpu, kSheetLanguage,
                             kSheetDlc, kSheetPerfReset, kSheetOverlay, kSheetCheck, kSheetNoPatches, kSheetName, kSheetCoverNow,
                             kSheetCoverCode, kSheetCoverGet, kSheetCoverForce};
constexpr bool SheetIdsApart() {
    for (int a : kSheetIds) {
        int same = 0;
        for (int b : kSheetIds) {
            same += a == b;
        }
        if (same != 1 || a >= kSheetModItem) {
            return false;
        }
    }
    return true;
}
static_assert(SheetIdsApart(), "two rows of a game's options have the same number");
// (Graphics memory, forced: the numbers offered, in MB; 0 the game's own)
constexpr int kGpuChoices[] = {0, 32, 48, 64, 96, 128, 192, 256, 384, 512};
int GpuForced(const std::string& said) {
    const int mb = std::atoi(said.c_str());
    return mb > 0 && mb <= 4096 ? mb : 0;
}
// The languages offered for Game language (menu.cfg's language=, a game's own in its game.cfg): the console's language codes. Only
// the game loader answers the game's question of its language, so only its starts follow this. (From pull request #120.)
struct GameLanguage {
    const char* code;
    const char* name;
};
constexpr GameLanguage kGameLanguages[] = {
    {"", "Default"},      // (a game's own row only: it follows Settings)
    {"system", "System"}, // (the host game's own answer)
    {"ja", "Japanese"},
    {"en-US", "English (US)"},
    {"en-GB", "English (UK)"},
    {"fr", "French"},
    {"fr-CA", "French (Canada)"},
    {"de", "German"},
    {"it", "Italian"},
    {"es", "Spanish"},
    {"es-419", "Spanish (Latin America)"},
    {"nl", "Dutch"},
    {"pt", "Portuguese"},
    {"pt-BR", "Portuguese (Brazil)"},
    {"ru", "Russian"},
    {"ko", "Korean"},
    {"zh-Hans", "Chinese (Simplified)"},
    {"zh-Hant", "Chinese (Traditional)"},
};
constexpr int kGameLanguageCount = static_cast<int>(sizeof kGameLanguages / sizeof *kGameLanguages);
// Where a language= is in the list; -1 for one put in by hand that isn't there.
static int GameLanguageAt(const std::string& said) {
    for (int k = 0; k < kGameLanguageCount; ++k) {
        if (said == kGameLanguages[k].code) {
            return k;
        }
    }
    return -1;
}
// The menu's own choice, named: nothing said is the host game's answer.
static std::string GameLanguageName(const std::string& said) {
    const int at = said.empty() ? 1 : GameLanguageAt(said);
    return at >= 0 ? std::string{kGameLanguages[at].name} : said;
}
// The service stand-in (game.cfg's standin=on|off): on by default (since the module loads in native games too: tried with
// several, 2026-12-01), and to be turned off for a game that closes as it starts. Never for a 32-bit game (the module is
// 64-bit code).
// (a 32-bit game's stand-in is the 32-bit module, rom32: its saves on the card, on by default too)
static bool standin_default(int kind) { (void)kind; return true; }
static bool standin_on(const std::string& said, int kind) {
    return said == "on" || (said != "off" && standin_default(kind));
}
static std::vector<std::string> mods_checked(const std::string& said) {
    std::vector<std::string> names;
    std::size_t at = 0;
    while (at <= said.size()) {
        const std::size_t bar = said.find('|', at);
        const std::string name = said.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        if (!name.empty()) {
            names.push_back(name);
        }
        if (bar == std::string::npos) {
            break;
        }
        at = bar + 1;
    }
    return names;
}

enum AdvancedRow { kAdvancedMemory, kAdvancedRoom, kAdvancedLearn };
enum SourceRow { kSrcUsb, kSrcNet, kSrcFrom, kSrcUsbSpeed, kSrcPcSpeed, kSrcPcHost, kSrcDone };
enum SettingRow { kSetFolder, kSetSource, kSetSources, kSetStart, kSetStart1, kSetLanguage, kSetWhole, kSetShelf, kSetCovers, kSetCases, kSetTheme, kSetDownload, kSetTransfer, kSetCap, kSetRescan, kSetDups, kSetFiles,
                  kSetRenderer, kSetFps, kSetEndless, kSetViews, kSetDump, kSetSounds, kSetMusic, kSetLabels, kSetProgress,
                  kSetOverlayKeys, kSetReturn, kSetLookEdit, kSetCoverForce, kSetCoverMatch, kSetCoverRegion, kSetCoverKind, kSetCoverQuality, kSetCoverBackgrounds, kSetSgdbKey,
                  kSetRowCount };
constexpr int kSetSourceRow = 100; // (a row of USB drive and PC: kSetSourceRow + its SourceRow)
constexpr int kSetViewRow = 1000;  // (a row of Views: kSetViewRow + its row in ViewsRows)
// The settings' categories, and where each row is
// (what the games are, where they come from and how they start first; then how the menu looks and sounds, from kSetCatFirstLook)
enum SetCat { kSetCatViews, kSetCatLibrary, kSetCatSources, kSetCatStart, kSetCatCovers, kSetCatTransfer, kSetCatLook, kSetCatSound, kSetCatCount };
constexpr int kSetCatFirstLook = kSetCatLook;
constexpr const char* kSetCatNames[kSetCatCount] = {"Views", "Library", "USB drive and PC", "Starting games", "Covers", "Transfer", "Look", "Sound"};
constexpr int kSetCatOf[kSetRowCount] = {
    kSetCatLibrary,  // kSetFolder
    kSetCatSources,  // kSetSource
    kSetCatSources,  // kSetSources
    kSetCatStart,    // kSetStart
    kSetCatStart,    // kSetStart1
    kSetCatStart,    // kSetLanguage
    kSetCatStart,    // kSetWhole
    kSetCatLook,     // kSetShelf
    kSetCatCovers,   // kSetCovers
    kSetCatCovers,   // kSetCases
    kSetCatLook,     // kSetTheme
    kSetCatCovers,   // kSetDownload
    kSetCatTransfer, // kSetTransfer
    kSetCatTransfer, // kSetCap
    kSetCatLibrary,  // kSetRescan
    kSetCatLibrary,  // kSetDups
    kSetCatLibrary,  // kSetFiles
    kSetCatLook,     // kSetRenderer
    kSetCatLook,     // kSetFps
    kSetCatLook,     // kSetEndless
    kSetCatViews,    // kSetViews (not listed: the views' own rows are)
    kSetCatLibrary,  // kSetDump
    kSetCatSound,    // kSetSounds
    kSetCatSound,    // kSetMusic
    kSetCatLook,     // kSetLabels
    kSetCatStart,    // kSetProgress
    kSetCatStart,    // kSetOverlayKeys
    kSetCatStart,    // kSetReturn
    kSetCatLook,     // kSetLookEdit
    kSetCatCovers,   // kSetCoverForce
    kSetCatCovers,   // kSetCoverMatch
    kSetCatCovers,   // kSetCoverRegion
    kSetCatCovers,   // kSetCoverKind
    kSetCatCovers,   // kSetCoverQuality
    kSetCatCovers,   // kSetCoverBackgrounds
    kSetCatCovers,   // kSetSgdbKey
};

// The buttons a combination that opens the game loader's overlay may have: the names menu.cfg's overlay_keys uses (and the
// loader reads, loader/runtime/game.c), what they are called on screen, and the controller's bit for each.
struct ComboButton {
    const char* key;
    const char* name;
    std::uint32_t bit;
};
constexpr ComboButton kComboButtons[] = {
    {"a", "A", 1u << 0},        {"b", "B", 1u << 1},           {"x", "X", 1u << 2},          {"y", "Y", 1u << 3},
    {"l", "L", 1u << 6},        {"r", "R", 1u << 7},           {"zl", "ZL", 1u << 8},        {"zr", "ZR", 1u << 9},
    {"plus", "Plus", 1u << 10}, {"minus", "Minus", 1u << 11},  {"up", "Up", 1u << 13},       {"down", "Down", 1u << 15},
    {"left", "Left", 1u << 12}, {"right", "Right", 1u << 14},  {"lstick", "Left stick", 1u << 4}, {"rstick", "Right stick", 1u << 5},
};
std::string LowerCase(std::string s);  // (below)
constexpr int kComboMax = 8;     // (the most the loader keeps)
constexpr int kComboWaitMax = 10;  // (seconds)
constexpr const char* kComboDefault = "plus+minus/2,l+up+rstick/0";

static std::string ComboName(std::uint32_t buttons) {
    std::string out;
    for (const ComboButton& b : kComboButtons) {
        if (buttons & b.bit) {
            out += (out.empty() ? "" : " + ") + std::string{b.name};
        }
    }
    return out.empty() ? std::string{"No buttons"} : out;
}

static std::string ComboWait(int wait) {
    return wait <= 0 ? std::string{"At once"} : "Held " + std::to_string(wait) + " s";
}

// "plus+minus/2,l+up+rstick/0": what is not understood, has fewer than two buttons or is there twice is left out
template <class Combo>
static std::vector<Combo> ParseCombos(const std::string& text) {
    std::vector<Combo> out;
    std::size_t at = 0;
    while (at <= text.size() && static_cast<int>(out.size()) < kComboMax) {
        std::size_t end = text.find(',', at);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string one = text.substr(at, end - at);
        at = end + 1;
        const std::size_t slash = one.find('/');
        const std::string names = one.substr(0, slash);
        int wait = 0;
        if (slash != std::string::npos) {
            wait = std::clamp(std::atoi(one.c_str() + slash + 1), 0, kComboWaitMax);
        }
        std::uint32_t buttons = 0;
        bool known = !names.empty();
        std::size_t from = 0;
        while (known && from <= names.size()) {
            std::size_t plus = names.find('+', from);
            if (plus == std::string::npos) {
                plus = names.size();
            }
            const std::string name = LowerCase(names.substr(from, plus - from));
            from = plus + 1;
            known = false;
            for (const ComboButton& b : kComboButtons) {
                if (name == b.key) {
                    buttons |= b.bit, known = true;
                }
            }
        }
        const bool twice = std::any_of(out.begin(), out.end(), [&](const Combo& c) { return c.buttons == buttons; });
        if (known && __builtin_popcount(buttons) >= 2 && !twice) {
            out.push_back({buttons, wait});
        }
    }
    return out;
}

template <class Combo>
static std::string CombosText(const std::vector<Combo>& combos) {
    std::string out;
    for (const Combo& c : combos) {
        std::string names;
        for (const ComboButton& b : kComboButtons) {
            if (c.buttons & b.bit) {
                names += (names.empty() ? "" : "+") + std::string{b.key};
            }
        }
        out += (out.empty() ? "" : ",") + names + "/" + std::to_string(c.wait);
    }
    return out;
}

// What the two advanced numbers may be (docs/layout.md), and the steps the pad takes.
constexpr int kMemoryLow = 2048, kMemoryHigh = 12288, kMemoryStep = 128, kMemoryConsole = 8992;
constexpr int kRoomLow = 128, kRoomHigh = 2048, kRoomStep = 64, kRoomDefault = 1024;

// The paces the receiver can be held to, KB a second (0: none). Any other number can be
// written in menu.cfg by hand.
constexpr int kCapChoices[] = {0, 512, 1024, 2048, 3072, 4096, 6144, 8192, 12288, 16384, 24576, 32768, 49152};

std::string LowerCase(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return s;
}

std::string Value(const Settings& cfg, const char* key) {
    const auto it = cfg.find(key);
    return it == cfg.end() ? std::string{} : it->second;
}

int Number(const std::string& text, int fallback) {
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos || text.size() > 7) {
        return fallback;
    }
    return std::atoi(text.c_str());
}

/// A number one step on, between two ends, with "automatic" (empty) beyond both of them.
std::string Step(const std::string& now, int dir, int lowest, int highest, int step) {
    if (now.empty()) {
        return std::to_string(dir > 0 ? lowest : highest);
    }
    const int v = std::clamp(Number(now, lowest), lowest, highest);
    if (dir > 0) {
        return v >= highest ? std::string{} : std::to_string(std::min(highest, lowest + ((v - lowest) / step + 1) * step));
    }
    return v <= lowest ? std::string{} : std::to_string(std::max(lowest, lowest + ((v - lowest + step - 1) / step - 1) * step));
}

std::string CapText(int kbps) {
    if (kbps <= 0) {
        return "No limit";
    }
    if (kbps % 1024 == 0) {
        return std::to_string(kbps / 1024) + " MB/s";
    }
    if (kbps == 512) {
        return "0.5 MB/s";
    }
    return std::to_string(kbps) + " KB/s";
}

std::string Megabytes(double bytes) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f MB", bytes / 1048576.0);
    return text;
}

std::string Count(std::size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

void Dim(Canvas& c) {
    c.FillRect(0, 0, c.Width(), c.Height(), g_theme_light ? MakeColor(0xF2, 0xF2, 0xF2, 0xC8) : MakeColor(0x10, 0x11, 0x13, 0xC8));
}

/// Wraps pre-sanitized log lines to `max_w`, preserving blank lines and hard-breaking
/// space-free tokens (paths, hex dumps, separator rules) on UTF-8 codepoint boundaries.
std::vector<std::string> WrapLogLines(Font& font, const std::vector<std::string>& raw_lines, int size, int max_w) {
    std::vector<std::string> out;
    out.reserve(raw_lines.size());
    for (const std::string& raw : raw_lines) {
        if (raw.empty()) {
            out.emplace_back();
            continue;
        }
        if (font.Measure(raw, size) <= max_w) {
            out.push_back(raw);
            continue;
        }
        std::size_t pos = 0;
        while (pos < raw.size()) {
            std::size_t end = pos;
            std::size_t last_space = std::string::npos;
            while (end < raw.size()) {
                std::size_t next = end + 1;
                while (next < raw.size() && (static_cast<unsigned char>(raw[next]) & 0xC0) == 0x80) {
                    ++next;
                }
                if (font.Measure(std::string_view(raw).substr(pos, next - pos), size) > max_w) {
                    break;
                }
                if (raw[end] == ' ') {
                    last_space = end;
                }
                end = next;
            }
            if (end == pos) {
                // Ensure forward progress even if a single glyph exceeds max_w.
                end = pos + 1;
                while (end < raw.size() && (static_cast<unsigned char>(raw[end]) & 0xC0) == 0x80) {
                    ++end;
                }
            } else if (end < raw.size() && last_space != std::string::npos && last_space > pos) {
                end = last_space;
            }
            out.push_back(raw.substr(pos, end - pos));
            pos = end;
            if (pos < raw.size() && raw[pos] == ' ') {
                ++pos;
            }
        }
    }
    return out;
}

std::vector<Nup::Part> NupPartsOf(const Game& game) {
    std::vector<Nup::Part> out;
    out.reserve(game.parts.size());
    for (const Game::Part& part : game.parts) {
        out.push_back({OnCard(part.path), part.size});
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------------------------------------
// Settings and the library

void App::PreStart() {
    if (pre_started) {
        return;
    }
    pre_started = true;
    // (a plugin's disc's icon, from its banner)
    SetDiscIconReader([](const std::string& path, const std::string& cache, std::string& why) {
        return Banner::DiscIcon(path, cache, why);
    });
    font.InitLibrary();
    LoadSettings();
    ApplyTheme(light);
}

void App::Start() {
    PreStart();
    host = Platform::QueryHost();
    lfs = Platform::LayeredFs();
    // (a game an earlier start put in a title's place, and its saves, put back before anything else: whatever kaiHEN is now)
    if (std::string said; !Platform::PutBackLayered(said)) {
        // (issue 171: when what blocks it is something left in the title's place, the way out is offered: deleting it)
        std::string where, list;
        int only = 0;
        if (Platform::LayeredStuck(where, list, only)) {
            PutQuestion(Ask::StuckFix, "Could not restore previous session",
                        said + " Possible fix: delete the game files left in " + where + " and clear the record of that session.", "OK", "Back", true);
            ask_x = "Possible fix";
        } else {
            PutQuestion(Ask::Told, "Could not restore previous session", said, "OK", "Back", true);
        }
    }
    LoadSettings();
    LoadAllStyles();
    LoadAllModernThemes();
    if (!Sound::Start(sound_why)) {
        sound_why = "No sound: " + sound_why + ".";
    }
    ApplyLook();
    Covers::EnsureFolders();
    if (games_folder == kDefaultGames) {
        MakeFolders(kDefaultGames); // (so that there is somewhere to put the first game)
    }
    Rescan();
    if (source_usb || source_pc) {
        StartUsbScan(); // (the drive's games, or the PC's: listed when its thread has read it)
    }
    NoteCard(true);
    ResumeCut();
    if (!sources_known) {
        OpenSources(true); // (asked once: where the games are)
    }
}

void App::NoteCard(bool ask) {
    const std::string path = std::string{kCache} + "/card.txt";
    const Settings was = ReadSettings(path);
    std::uint64_t total = 0, free = 0;
    Parts::CardSpace(OnCard("/"), total, free);
    if (card_kind <= 0 && Value(was, "size") == std::to_string(total) && !Value(was, "fs").empty()) {
        // (the same card as last time: its kind as it was found then)
        const std::string fs = Value(was, "fs");
        card_kind = fs == "exfat" ? 2 : fs == "fat32" ? 1 : 0;
    }
    if (card_kind <= 0 && ask) {
        MakeFolders(kCache);
        card_kind = Parts::CardKind(OnCard(kCache));
    }
    const std::string fs = card_kind == 2 ? "exfat" : card_kind == 1 ? "fat32" : "";
    Transfer::SetCardKind(fs);
    Settings now;
    now["fs"] = fs.empty() ? "unknown" : fs;
    now["size"] = std::to_string(total);
    now["free"] = std::to_string(free);
    now["by"] = std::string{kName} + " " + kVersion;
    if (now != was) {
        MakeFolders(kCache);
        WriteSettings(path, now);
    }
}

void App::LoadSettings() {
    const Settings cfg = ReadSettings(kMenuCfg);
    if (const std::string v = Value(cfg, "games"); !v.empty()) {
        games_folder = v;
        while (games_folder.size() > 1 && games_folder.back() == '/') {
            games_folder.pop_back();
        }
    }
    style_wanted = Value(cfg, "style"); // (its id; an earlier version wrote the flow's name, which is the same in lower case)
    menu_style = Value(cfg, "menu_style");
    styles_off.clear();
    for (std::string list = Value(cfg, "styles_off"); !list.empty();) {
        const std::size_t comma = list.find(',');
        styles_off.insert(list.substr(0, comma));
        list = comma == std::string::npos ? std::string{} : list.substr(comma + 1);
    }
    start_layered = Value(cfg, "start_switch2") == "layered";
    start1_layered = Value(cfg, "start_switch") == "layered";
#ifdef NX2FLOW_SWITCH1
    // (the Switch 1's menu: games start with the game loader, for now; its LayeredFS goes through kaiHEN, a Switch 2's)
    start_layered = start1_layered = false;
#endif
    game_language = Value(cfg, "language");
    {
        Covers::Options co;
        co.region = Value(cfg, "cover_region").empty() ? std::string{"auto"} : Value(cfg, "cover_region");
        co.front_only = Value(cfg, "cover_kind") == "front";
        co.match_names = Value(cfg, "cover_match") != "off";
        const std::string q = Value(cfg, "cover_quality");
        co.quality = q == "low" ? 0 : q == "medium" ? 1 : q == "high" ? 2 : co.quality;
        co.backgrounds = Value(cfg, "backgrounds") != "off";
        co.sgdb_key = Value(cfg, "sgdb_key");
        Covers::SetOptions(co);
    }
    source_usb = Value(cfg, "source") == "usb";
    source_pc = Value(cfg, "source") == "pc";
    pc_host = Value(cfg, "pc_host");
    // (the sources turned on: one in use from before is on)
    sources_known = !Value(cfg, "usb").empty() || !Value(cfg, "network").empty();
    use_usb = Value(cfg, "usb") == "on" || source_usb;
    use_net = Value(cfg, "network") == "on" || source_pc;
    whole_romfs = Value(cfg, "whole") != "off";
    renderer = Value(cfg, "renderer");
#ifdef __SWITCH2__
    if (renderer != "modern" && renderer != "gpu" && renderer != "software" && renderer != "auto") {
        renderer = "modern";
    }
#else
    if (renderer != "gpu" && renderer != "software") {
        renderer = "auto";
    }
#endif
    show_fps = Value(cfg, "fps") == "on";
    endless = Value(cfg, "endless") != "off";
    show_labels = Value(cfg, "labels") != "off";
    progress_screens = Value(cfg, "progress") != "off";
    overlay_combos = ParseCombos<OverlayCombo>(Value(cfg, "overlay_keys"));
    if (overlay_combos.empty()) {
        overlay_combos = ParseCombos<OverlayCombo>(kComboDefault);
    }
#ifdef NX2FLOW_SWITCH1
    unpack_keep = Value(cfg, "unpack_keep") != "off"; // (the Switch 1's: a 32-bit game's start is experimental there, so its file is kept unless asked)
#else
    unpack_keep = Value(cfg, "unpack_keep") == "on";
#endif
    romfs_parts = Value(cfg, "romfs_parts") == "always";
    Extract::SetRomfsAlwaysInParts(romfs_parts);
    const auto level = [&](const char* key) {
        const std::string v = Value(cfg, key);
        return v == "off" ? 0 : v == "low" ? 1 : v == "high" ? 3 : 2;
    };
    sound_level = level("sounds");
    music_level = level("music");
    covers_shown = Value(cfg, "covers") != "hidden";
    cases = Value(cfg, "cases") != "off";
    light = Value(cfg, "theme") == "light";
    const std::string mlayout = Value(cfg, "modern_layout");
    if (mlayout == "grid") {
        modern_layout = 0;
    } else if (mlayout == "compact") {
        modern_layout = 1;
    } else if (mlayout == "docket") {
        modern_layout = 2;
    } else if (mlayout == "carousel") {
        modern_layout = 3;
    } else if (mlayout == "list") {
        modern_layout = 4;
    } else {
        modern_layout = Value(cfg, "modern_grid") == "compact" ? 1 : 0;
    }
    modern_theme_id = Value(cfg, "modern_theme");
    if (modern_theme_id.empty()) {
        modern_theme_id = "default";
    }
    transfer_kbps = Number(Value(cfg, "transfer_kbps"), 0);
    transfer_block_kb = Number(Value(cfg, "transfer_block_kb"), 1024);
    transfer_queue = Number(Value(cfg, "transfer_queue"), 8);
    transfer_rcvbuf_kb = Number(Value(cfg, "transfer_rcvbuf_kb"), 256);
    // (written by hand, to try a file in parts on a card that takes it whole: the menu never sets it)
    transfer_split_mb = Number(Value(cfg, "split"), 0);
}

void App::SaveSettings() {
    Settings cfg = ReadSettings(kMenuCfg); // (a key this version doesn't know is kept)
    cfg["games"] = games_folder;
    cfg["start_switch2"] = start_layered ? "layered" : "loader";
    cfg["start_switch"] = start1_layered ? "layered" : "loader";
    if (game_language.empty() || game_language == "system") {
        cfg.erase("language");
    } else {
        cfg["language"] = game_language;
    }
    cfg["source"] = source_pc ? "pc" : source_usb ? "usb" : "sd";
    cfg["pc_host"] = pc_host;
    if (sources_known) {
        cfg["usb"] = use_usb ? "on" : "off";
        cfg["network"] = use_net ? "on" : "off";
    }
    cfg["whole"] = whole_romfs ? "on" : "off";
    cfg["renderer"] = renderer;
    cfg["fps"] = show_fps ? "on" : "off";
    cfg["endless"] = endless ? "on" : "off";
    cfg["labels"] = show_labels ? "on" : "off";
    cfg["progress"] = progress_screens ? "on" : "off";
    cfg["overlay_keys"] = CombosText(overlay_combos);
    cfg["unpack_keep"] = unpack_keep ? "on" : "off";
    cfg["romfs_parts"] = romfs_parts ? "always" : "auto";
    static const char* const kLevels[] = {"off", "low", "medium", "high"};
    cfg["sounds"] = kLevels[std::clamp(sound_level, 0, 3)];
    cfg["music"] = kLevels[std::clamp(music_level, 0, 3)];
    cfg["view"] = std::to_string(view);
    if (style >= 0 && style < static_cast<int>(styles.size())) {
        cfg["style"] = styles[style].id;
    }
    if (!menu_style.empty()) {
        cfg["menu_style"] = menu_style;
    }
    std::string off;
    for (const std::string& id : styles_off) {
        off += (off.empty() ? "" : ",") + id;
    }
    cfg["styles_off"] = off;
    cfg["covers"] = covers_shown ? "shown" : "hidden";
    cfg["cover_region"] = Covers::GetOptions().region;
    cfg["cover_kind"] = Covers::GetOptions().front_only ? "front" : "full";
    cfg["cover_match"] = Covers::GetOptions().match_names ? "on" : "off";
    cfg["cover_quality"] = Covers::QualityName(Covers::GetOptions().quality);
    cfg["backgrounds"] = Covers::GetOptions().backgrounds ? "on" : "off";
    if (!Covers::GetOptions().sgdb_key.empty()) {
        cfg["sgdb_key"] = Covers::GetOptions().sgdb_key;
    } else {
        cfg.erase("sgdb_key");
    }
    cfg["cases"] = cases ? "on" : "off";
    cfg["theme"] = light ? "light" : "dark";
    static const char* const kModernLayoutKeys[] = {"grid", "compact", "docket", "carousel", "list"};
    cfg["modern_layout"] = kModernLayoutKeys[std::clamp(modern_layout, 0, kModernLayoutCount - 1)];
    cfg["modern_theme"] = modern_theme_id.empty() ? std::string{"default"} : modern_theme_id;
    cfg.erase("modern_grid");
    // The receiver's four numbers are always written, so that whoever opens the file finds them.
    cfg["transfer_kbps"] = std::to_string(transfer_kbps);
    cfg["transfer_block_kb"] = std::to_string(transfer_block_kb);
    cfg["transfer_queue"] = std::to_string(transfer_queue);
    cfg["transfer_rcvbuf_kb"] = std::to_string(transfer_rcvbuf_kb);
    if (!WriteSettings(kMenuCfg, cfg)) {
        Notice("Could not save settings to SD card", true);
    }
    settings_changed = false;
}

void App::Finish() {
    nx2_mtp_stop();
    Media::Close();
    Media::StopPictures();
    StopUsbScan();
    StopViewScan();
    if (settings_changed) {
        SaveSettings();
    }
}

// What an NSP (or a game card's dump) holds that its file's header doesn't say: its icon and whether its program is 32-bit.
// Read with the console's keys the first time it is seen, and kept: the icon as kCache/<id>.jpg (where every game's icon is
// looked for), the rest in kCache/<id>.nspfacts (by the file's size, so that another dump of the same game is read again).
// A 32-bit game is kind 4: never offered to the game loader, which runs 64-bit code only (a 32-bit game read as 64-bit ended
// in a data abort before its first line; 2026-12-13).
static std::string FileOf(const Game& game) {
    return game.Remote() ? game.File() : OnCard(game.File());
}
static void NspFacts(std::vector<Game>& games) {
    const bool keys = Exists(kKeys);
    // (the NSPs a folder took as its duplicates first: they were folded into it before this, and one read as 64-bit there was
    // offered to the game loader, a 32-bit game's NSP too; 2026-12-16)
    for (Game& game : games) {
        if (!game.dups.empty()) {
            NspFacts(game.dups);
        }
    }
    for (Game& game : games) {
        if (game.form != Game::Form::Nsp || game.id.empty() || (game.error.size() && !game.title_id)) {
            continue;
        }
        const std::string facts_at = std::string{kCache} + "/" + game.id + ".nspfacts";
        const std::string size = std::to_string(game.size);
        Settings facts = ReadSettings(facts_at);
        if (Value(facts, "size") != size && keys) {
            Extract::ContainerFacts read;
            std::string error;
            facts.clear();
            facts["size"] = size;
            if (Extract::Peek(FileOf(game), OnCard(kKeys), read, error, game.want)) {
                facts["bits"] = std::to_string(read.bits);
                facts["aspace"] = std::to_string(read.aspace);
                facts["publisher"] = read.publisher;
                facts["version"] = read.version;
                facts["title"] = read.title;
                const std::string icon_at = std::string{kCache} + "/" + game.id + ".jpg";
                if (!read.icon.empty() && !Exists(icon_at)) {
                    MakeFolders(kCache);
                    if (std::FILE* out = std::fopen(OnCard(icon_at).c_str(), "wb")) {
                        std::fwrite(read.icon.data(), 1, read.icon.size(), out);
                        std::fclose(out);
                    }
                }
            } else {
                facts["error"] = error;
            }
            MakeFolders(kCache);
            WriteSettings(facts_at, facts);
        }
        if (Value(facts, "bits") == "32") {
            game.kind = 4;
            game.aspace = std::atoi(Value(facts, "aspace").c_str());
        }
        if (game.publisher.empty()) {
            game.publisher = Value(facts, "publisher");
        }
        // (its name as its own control data says it, read with the keys; the file's name, without its ending and its tags,
        // until then or when it has none)
        if (!Value(facts, "title").empty() && !game.want) {
            game.title = Value(facts, "title");
        }
        // (the version an update beside it brings, read once and kept with the rest: the base's alone said 1.0.0)
        if (!game.update.empty() && keys && Value(facts, "update_of") != game.update) {
            Extract::ContainerFacts read;
            std::string error;
            facts["update_of"] = game.update;
            facts["update_version"] = Extract::Peek(game.Remote() ? game.update : OnCard(game.update), OnCard(kKeys), read, error) ? read.version : "";
            MakeFolders(kCache);
            WriteSettings(facts_at, facts);
        }
        if (game.version.empty()) {
            game.version = Value(facts, "version");
        }
        if (!game.update.empty() && !Value(facts, "update_version").empty()) {
            game.version = Value(facts, "update_version");
        }
    }
}

// A game card's dump (XCI) says nothing of its games in the open: which it holds, and their names, are read with the console's
// keys the first time it is seen and kept in kCache/<its path's hash>.xcigames (by its size). One that holds several games is
// listed as that many, each with its title id after a # (Game::want).
static void CardGames(std::vector<Game>& games) {
    const bool keys = Exists(kKeys);
    std::vector<Game> out;
    for (Game& game : games) {
        if (game.form != Game::Form::Nsp || !game.card_dump || game.want || !game.error.empty()) {
            out.push_back(std::move(game));
            continue;
        }
        std::uint64_t hash = 0xcbf29ce484222325ull;
        for (const char ch : game.path) {
            hash = (hash ^ static_cast<unsigned char>(ch)) * 0x100000001b3ull;
        }
        char name[40];
        std::snprintf(name, sizeof name, "/%016llx.xcigames", static_cast<unsigned long long>(hash));
        const std::string kept_at = std::string{kCache} + name;
        Settings kept = ReadSettings(kept_at);
        if (Value(kept, "size") != std::to_string(game.size) && keys) {
            std::vector<Extract::Title> found;
            std::string error;
            kept.clear();
            kept["size"] = std::to_string(game.size);
            if (Extract::Games(FileOf(game), OnCard(kKeys), found, error)) {
                for (const Extract::Title& t : found) {
                    char id[24];
                    std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(t.title));
                    kept[id] = OneLine(t.name);
                }
            } else {
                kept["error"] = OneLine(error);
            }
            MakeFolders(kCache);
            WriteSettings(kept_at, kept);
        }
        std::vector<std::pair<std::uint64_t, std::string>> inside;
        for (const auto& [key, value] : kept) {
            if (key.size() == 16 && (key[0] == '0')) {
                inside.push_back({std::strtoull(key.c_str(), nullptr, 16), value});
            }
        }
        if (inside.empty()) {
            out.push_back(std::move(game)); // (as before: what it holds is asked when it is unpacked)
            continue;
        }
        for (std::size_t k = 0; k < inside.size(); ++k) {
            Game one = game;
            char id[24];
            std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(inside[k].first));
            one.title_id = inside[k].first;
            one.id = id;
            if (!inside[k].second.empty()) {
                one.title = inside[k].second;
            }
            if (inside.size() > 1) {
                one.want = one.title_id;
                one.path += std::string{"#"} + id;
                one.note = "Game card dump (.xci), one of its " + std::to_string(inside.size()) + " games";
                if (one.title_id != game.title_id) {
                    // (an update and DLC the library gave the dump by the one id in its name are that game's alone)
                    one.update.clear();
                    one.addons = 0;
                }
                if (!one.update.empty()) {
                    one.note += " + Update";
                }
                if (one.addons) {
                    one.note += " + " + std::to_string(one.addons) + " DLC";
                }
            }
            out.push_back(std::move(one));
        }
    }
    // The updates and DLC of a card's games: the library (TakeNsps) puts them with their games by the id in the file's name, and a
    // card that holds several has no one id there ("[A+B+C]"), so they were listed by themselves ("base game NSP missing") and
    // LayeredFS got no update. Now that its games are known, each takes its own (the game loader finds them beside it anyway).
    std::vector<bool> taken(out.size());
    for (Game& game : out) {
        if (game.form != Game::Form::Nsp || !game.card_dump || !game.title_id || (game.title_id & 0xFFF) != 0) {
            continue;
        }
        const std::string had = game.update;
        const int had_addons = game.addons;
        for (std::size_t k = 0; k < out.size(); ++k) {
            const Game& nsp = out[k];
            if (taken[k] || nsp.form != Game::Form::Nsp || nsp.card_dump || (nsp.title_id & ~0xFFFull) == 0) {
                continue;
            }
            if (nsp.title_id == (game.title_id | 0x800)) {
                if (NewerUpdate(game.update, nsp.path)) {
                    game.update = nsp.path; // (the newest, of several)
                }
                taken[k] = true;
            } else if ((nsp.title_id & 0xFFF) != 0 && (nsp.title_id & 0xFFF) != 0x800 &&
                       (nsp.title_id & ~0xFFFull) == game.title_id + 0x1000) {
                game.addons++;
                taken[k] = true;
            }
        }
        if (had.empty() && !game.update.empty()) {
            game.note += " + Update";
        }
        if (game.addons != had_addons) {
            game.note += " + " + std::to_string(game.addons - had_addons) + " DLC";
        }
    }
    games.clear();
    for (std::size_t k = 0; k < out.size(); ++k) {
        if (!taken[k]) {
            games.push_back(std::move(out[k]));
        }
    }
}

namespace {
bool IsSwitch2(const Game& g);
} // namespace

// The names the user gave games (a game's settings, Name), kept in /nx2-flow/names.txt: <key>=<name>, the key its title id (one
// game wherever its file is), else its path (a plugin's game, a folder).
constexpr const char* kNamesFile = "/nx2-flow/names.txt";
static Settings g_names;
static bool g_names_read;
static std::string NameKey(const Game& game) {
    if (!game.id.empty() && game.form != Game::Form::Plugin && game.form != Game::Form::Homebrew && game.form != Game::Form::Group) {
        return game.id + (game.want ? "#" + std::to_string(game.want) : std::string{});
    }
    return game.path;
}
void App::GivenNames(std::vector<Game>& list) {
    if (!g_names_read) {
        g_names = ReadSettings(kNamesFile);
        g_names_read = true;
    }
    if (g_names.empty()) {
        return;
    }
    for (Game& game : list) {
        if (const auto it = g_names.find(NameKey(game)); it != g_names.end() && !it->second.empty() && it->second != game.title) {
            if (game.own_title.empty()) {
                game.own_title = game.title;
            }
            game.title = it->second;
        }
    }
}
bool App::GiveName(const Game& game, const std::string& name) {
    if (!g_names_read) {
        g_names = ReadSettings(kNamesFile);
        g_names_read = true;
    }
    const std::string own = game.own_title.empty() ? game.title : game.own_title;
    if (name.empty() || name == own) {
        g_names.erase(NameKey(game)); // (its own name back)
    } else {
        g_names[NameKey(game)] = name;
    }
    return WriteSettings(kNamesFile, g_names);
}

void App::Rescan() {
    const std::string keep = Selected() ? Selected()->path : std::string{};
    if (source_usb || source_pc) {
        library = UsbGames(); // (its files' facts were read by the scan's thread, while it had the drive)
        GivenNames(library);
    } else {
        library = ScanGames(games_folder);
        CardGames(library);
        NspFacts(library);
        GivenNames(library);
        std::sort(library.begin(), library.end(), [](const Game& a, const Game& b) {
            const std::string x = LowerCase(a.title), y = LowerCase(b.title);
            return x != y ? x < y : a.path < b.path;
        });
    }
    for (Game& game : library) {
        if (!game.id.empty()) {
            game.slot = Value(ReadSettings(game.Folder() + "/game.cfg"), "save");
        }
    }
    std::vector<Game> homebrew = ScanHomebrew();
    library.insert(library.end(), std::make_move_iterator(homebrew.begin()), std::make_move_iterator(homebrew.end()));
    // (the games of the plugins' programs: their files, by what the plugins say)
    plugins = Plugins::Load();
    // (a plugin with folders of a USB drive or a PC: its view, with none of its own, reads all its folders on its thread; the
    // card's that aren't there are left out, as the library's reading leaves them)
    plugin_from.clear();
    for (const Plugins::Plugin& p : plugins) {
        if (p.usb_folders.empty() && p.pc_folders.empty()) {
            continue;
        }
        std::vector<ViewDef::From>& from = plugin_from[p.id];
        for (const std::string& f : p.folders) {
            if (Exists(f)) {
                from.push_back({"sd", f});
            }
        }
        for (const std::string& f : p.usb_folders) {
            from.push_back({"usb", f});
        }
        for (const std::string& f : p.pc_folders) {
            from.push_back({"pc", f});
        }
    }
    if (!styles.empty()) {
        AddPluginStyles();
    }
    hbmenu_standin = !plugins.empty() && Flow::StandIn::Installed(); // (only asked with a plugin: it reads hbmenu.nro)
    std::vector<Game> plugged = Plugins::Scan(plugins);
    library.insert(library.end(), std::make_move_iterator(plugged.begin()), std::make_move_iterator(plugged.end()));
    // (the titles installed on the console: read once per run, since reading every one's name takes a moment)
    if (!installed_read) {
        installed_read = true;
        for (const Platform::InstalledTitle& t : Platform::InstalledTitles()) {
            Game g;
            g.form = Game::Form::Installed;
            char id[24];
            std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(t.id));
            g.title_id = t.id;
            g.id = id;
            g.path = std::string{"installed:"} + id;
            g.file = id;
            g.title = t.title.empty() ? std::string{id} : t.title;
            g.publisher = t.publisher;
            g.version = t.version;
            g.kind = t.kind;
            g.note = t.where == 2 ? "On a game card" : t.where == 1 ? "Installed" : "On the console";
            installed.push_back(std::move(g));
        }
        std::sort(installed.begin(), installed.end(), [](const Game& a, const Game& b) { return LowerCase(a.title) < LowerCase(b.title); });
    }
    library.insert(library.end(), installed.begin(), installed.end());
#ifdef NX2FLOW_SWITCH1
    // (the Switch 1's menu: no Switch 2 game listed, from the card, a USB drive or a PC; a Switch 1 one of theirs is. Only what
    // is surely a Switch 2 game is left out, its id 04..: a NUP of a 0100 id, or of none, is a Switch 1 game converted for the
    // game loader as often as an edition's, and the loader says which when it opens it)
    library.erase(std::remove_if(library.begin(), library.end(),
                                 [](const Game& g) { return g.IsGame() && (g.id.rfind("04", 0) == 0 || g.kind == 2); }),
                  library.end());
#endif
    Covers::Reset();
    LoadAllModernThemes();
    made.clear();
    made_under.clear();
    if (views.empty()) {
        LoadViews();
    }
    AddPluginViews();
    if (!views.empty() && !ViewMissing(views[view]).empty()) {
        // (the view it was left in is a plugin's whose program is gone: the first that can be shown, instead)
        for (std::size_t k = 0; k < views.size(); ++k) {
            if (!views[k].hidden && ViewMissing(views[k]).empty()) {
                view = static_cast<int>(k);
                break;
            }
        }
    }
    // (the first time: the view the menu opens in takes its own layout, as when it is switched to; later, the one in use stays)
    FitStyle(!view_fitted);
    view_fitted = true;
    BuildView(keep);
}

void App::AddPluginViews() {
    // (a plugin's view is added once: deleted by the user, it stays deleted)
    Settings cfg = ReadSettings(kMenuCfg);
    bool added = false;
    for (const Plugins::Plugin& p : plugins) {
        const std::string source = "plugin:" + p.id, mark = "plugin_view_" + p.id;
        if (Value(cfg, mark.c_str()) == "added" ||
            std::any_of(views.begin(), views.end(), [&](const ViewDef& v) { return v.source == source; })) {
            continue;
        }
        views.push_back({p.name, source, {}, {}, {}, false, {}});
        cfg[mark] = "added";
        added = true;
    }
    if (added) {
        WriteSettings(kMenuCfg, cfg);
        SaveViews();
    }
}

// ---------------------------------------------------------------------------------------------
// Games on a USB drive (Settings > Games from)

//
// The drive is read on a thread of its own: opening it waits for the drive, measures it and copies each game's small files
// to the card, which takes seconds, and the menu keeps drawing and answering meanwhile. While that thread runs
// (usb_scanning) the menu's own thread never calls the drive; it takes the thread's result in PollUsbScan.

namespace {
struct UsbScanResult {
    std::vector<UsbFound> found;
    std::vector<Game> files; // (NUP, NSP and XCI files, for the game loader)
    std::string why;
    Platform::UsbSpeed speed;
    // (a PC's: where it is, and how the console reaches it)
    std::string host;
    bool wifi{};
    unsigned bars{};
};
// What a USB drive must read at, in MB/s in a row. Under kUsbTooSlow no game is worth starting (minutes of loading, sound
// and video that stop, a game that gives up). A game of the first Switch is made for its game card and a microSD card (some
// 25 to 90 MB/s): from kUsbSwitch1Fine on it loads as it does there. A Switch 2 game is made for storage that reads
// hundreds of MB/s (the console's own, a microSD Express card, its game card): under kUsbSwitch2Slow, which is every drive on
// a USB 2.0 link, it is warned of in full; under kUsbSwitch2Fine it is said.
constexpr double kUsbTooSlow = 10, kUsbSwitch1Fine = 25, kUsbSwitch2Slow = 100, kUsbSwitch2Fine = 300;

/// How a drive's speed sits with a game: 0 nothing to say, 1 said, 2 warned of, 3 too slow for any game.
int UsbSpeedLevel(double mbs, bool switch2) {
    if (mbs <= 0) {
        return 0; // (not measured: nothing known)
    }
    if (mbs < kUsbTooSlow) {
        return 3;
    }
    if (switch2) {
        return mbs < kUsbSwitch2Slow ? 2 : mbs < kUsbSwitch2Fine ? 1 : 0;
    }
    return mbs < kUsbSwitch1Fine ? 1 : 0;
}

std::string SpeedText(double mbs) {
    char text[32];
    std::snprintf(text, sizeof text, mbs < 10 ? "%.1f MB/s" : "%.0f MB/s", mbs);
    return text;
}

const char* UsbLinkName(unsigned packet) {
    return packet >= 1024 ? "USB 3" : packet == 512 ? "USB 2.0" : packet ? "USB 1.1" : "";
}

/// What the measured speed means for games, in a sentence.
std::string UsbSpeedVerdict(double mbs) {
    if (mbs < kUsbTooSlow) {
        return "Too slow for games: use a faster drive, a USB 3 one if the port takes it, or the SD card.";
    }
    if (mbs < kUsbSwitch1Fine) {
        return "Slow: games of the first Switch load slowly and may pause; Switch 2 games aren't advised from it.";
    }
    if (mbs < kUsbSwitch2Slow) {
        return "Fine for games of the first Switch. Switch 2 games are made for much faster storage: they load slowly from it and "
               "may fail.";
    }
    if (mbs < kUsbSwitch2Fine) {
        return "Good for games of the first Switch; Switch 2 games may load slowly.";
    }
    return "Good for games of both consoles.";
}
std::thread g_usb_thread;
std::atomic<bool> g_usb_done{false}, g_usb_cancel{false};
UsbScanResult g_usb_result; // (the thread's; the menu reads it once g_usb_done is set)
// What the thread reads: a USB drive, or a PC at g_scan_host (empty: found by asking the network). Set before it starts.
bool g_scan_pc = false;
std::string g_scan_host;

/// The games of a USB drive or a PC (open) under `roots` ("": its top) and a few folders down: folders with a romfs.bin
/// into r.found (what the shelf shows of each copied to the card), NUP, NSP and XCI files into r.files. `step` is told each
/// root as it is read.
// The first line of a small file of the card, its end of line taken off ("" when it isn't there).
std::string FirstLine(const std::string& card_path) {
    char line[1024] = {0};
    if (std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb")) {
        if (!std::fgets(line, sizeof line, f)) {
            line[0] = 0;
        }
        std::fclose(f);
    }
    std::string s = line;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
        s.pop_back();
    }
    return s;
}

void WalkRemote(bool pc, const std::vector<std::string>& roots, UsbScanResult& r, const std::atomic<bool>& cancel,
                const std::function<void(const std::string&)>& step) {
    const auto list_of = [pc](const std::string& path) { return pc ? Platform::PcList(path) : Platform::UsbList(path); };
    // the game folders: a romfs.bin (a file, or a folder of parts), with its exefs/ beside it or in its folder on the card
    // (copied there by hand), at the drive's root and a few folders down
    std::vector<std::pair<std::string, bool>> found; // (the folder, and whether its exefs/ is there)
    std::vector<std::pair<std::string, std::uint64_t>> files;
    const auto is_container = [](const std::string& name) {
        const std::string end = name.size() > 4 ? LowerCase(name.substr(name.size() - 4)) : std::string{};
        return name[0] != '.' && (end == ".nup" || end == ".nsp" || end == ".xci");
    };
    for (const std::string& root : roots) {
    if (step) {
        step(root);
    }
    std::vector<std::pair<std::string, int>> todo{{root, 0}};
    while (!todo.empty() && found.size() < 300 && !cancel) {
        const auto [dir, depth] = todo.back();
        todo.pop_back();
        const std::vector<Platform::UsbEntry> list = list_of(dir.empty() ? "/" : dir);
        bool exefs = false, romfs = false;
        for (const Platform::UsbEntry& e : list) {
            exefs = exefs || (e.folder && e.name == "exefs");
            romfs = romfs || e.name == "romfs.bin";
        }
        if (romfs && !dir.empty()) {
            found.push_back({dir, exefs});
            continue;
        }
        for (const Platform::UsbEntry& e : list) {
            // (one in parts is a folder of its name, with 00, 01... in it: read as one file, as a romfs.bin in parts is)
            if (files.size() < 300 && !e.name.empty() && is_container(e.name)) {
                const std::string at = dir + "/" + e.name;
                const std::uint64_t size = !e.folder ? e.size : pc ? Platform::PcImageSize(at) : Platform::UsbImageSize(at);
                if (size) {
                    files.push_back({(pc ? "net:" : "usb:") + at, size});
                }
            }
        }
        if (depth < 4) {
            for (const Platform::UsbEntry& e : list) {
                if (e.folder && is_container(e.name.empty() ? std::string{"."} : e.name)) {
                    continue;
                }
                if (e.folder && !e.name.empty() && e.name[0] != '.' && e.name != "System Volume Information") {
                    todo.push_back({dir + "/" + e.name, depth + 1});
                }
            }
        }
    }
    }
    std::set<std::string> names;
    for (const auto& [dir, code_there] : found) {
        if (cancel) {
            break;
        }
        // its folder on the card: the drive's folder's name (another of the same name gets the one above it too)
        std::string name = FolderNameFor(dir.substr(dir.rfind('/') + 1), "game");
        if (names.count(name)) {
            const std::size_t up = dir.rfind('/', dir.rfind('/') - 1);
            name = FolderNameFor(dir.substr(up + 1, dir.rfind('/') - up - 1) + " - " + name, "game");
        }
        // (another scan, of other folders of the same drive, may have given that name to another folder of it: the card's
        // folder says whose it is, in remote.txt; one of another folder gets the name with the folder above it, or a number)
        const std::string base = std::string{pc ? kPcGames : kUsbGames} + "/";
        const auto whose = [&](const std::string& n) {
            const std::string kept = FirstLine(base + n + "/remote.txt");
            return kept.empty() || kept == dir;
        };
        if (!whose(name)) {
            const std::size_t up = dir.rfind('/', dir.rfind('/') - 1);
            const std::string other = FolderNameFor(dir.substr(up + 1, dir.rfind('/') - up - 1) + " - " + name, "game");
            std::string pick = other;
            for (int k = 2; !whose(pick) && k < 100; ++k) {
                pick = other + " " + std::to_string(k);
            }
            name = pick;
        }
        names.insert(name);
        const std::string home = base + name;
        MakeFolders(home + "/exefs");
        if (FirstLine(home + "/remote.txt").empty()) {
            if (std::FILE* f = std::fopen(OnCard(home + "/remote.txt").c_str(), "wb")) {
                std::fputs((dir + "\n").c_str(), f);
                std::fclose(f);
            }
        }
        // what the shelf shows of it, copied once: its program's header (its id and kind), its name, its icon
        std::string why;
        for (const char* file : {"/exefs/main.npdm", "/info.txt", "/control.nacp", "/icon.jpg", "/icon.png"}) {
            const std::string at = dir + file;
            const std::string folder = at.substr(0, at.rfind('/'));
            bool there = false;
            std::uint64_t size = 0;
            for (const Platform::UsbEntry& e : list_of(folder)) {
                if (!e.folder && "/" + e.name == at.substr(at.rfind('/'))) {
                    there = true, size = e.size;
                }
            }
            struct stat st;
            const bool have = stat(OnCard(home + file).c_str(), &st) == 0 && static_cast<std::uint64_t>(st.st_size) == size;
            if (there && !have) {
                if (pc) {
                    Platform::PcCopy(at, home + file, why);
                } else {
                    Platform::UsbCopy(at, home + file, why);
                }
            }
        }
        r.found.push_back({dir, home, code_there,
                           pc ? Platform::PcImageSize(dir + "/romfs.bin") : Platform::UsbImageSize(dir + "/romfs.bin")});
    }
    if (!files.empty() && !cancel) {
        std::vector<Game> listed = RemoteFiles(files);
        CardGames(listed);
        NspFacts(listed);
        r.files.insert(r.files.end(), std::make_move_iterator(listed.begin()), std::make_move_iterator(listed.end()));
    }
}

/// The thread: the drive opened and measured, its game folders found, and what the shelf shows of each copied to the card.
void ScanUsbDrive() {
    UsbScanResult r;
    const bool pc = g_scan_pc;
    r.host = g_scan_host;
    const bool open = pc ? (!r.host.empty() || Platform::PcFind(r.host, r.why)) && Platform::PcOpen(r.host, r.why)
                         : Platform::UsbOpen(r.why);
    if (open) {
        if (pc) {
            r.wifi = Platform::PcWifi(r.bars);
        } else {
            r.speed = Platform::UsbMeasured();
        }
        WalkRemote(pc, {std::string{}}, r, g_usb_cancel, {});
        if (r.found.empty() && r.files.empty() && !g_usb_cancel) {
            r.why = "no games on it (.nup, .nsp and .xci files, or folders with a romfs.bin and its exefs/)";
        }
        if (pc) {
            // how fast the PC serves, read as a game reads: of the first game's image
            if (!g_usb_cancel && (!r.found.empty() || !r.files.empty())) {
                r.speed.row = Platform::PcMeasure(!r.found.empty() ? r.found.front().dir + "/romfs.bin" : r.files.front().File().substr(4));
            }
            Platform::PcClose(); // (a start connects again for the game's code; HEN makes its own connection for the image)
        }
    }
    g_usb_result = std::move(r);
    g_usb_done = true;
}
} // namespace

void App::StartUsbScan() {
    if (view_scanning && (view_job_parts & 6)) {
        StopViewScan(); // (one reader of the drive or the PC at a time: the view's own folders are read again after)
    }
    if (usb_scanning) {
        // (the one running is of a drive or a choice that changed: once more as it ends)
        usb_stale = true;
        g_usb_cancel = true;
        return;
    }
    usb_stale = false;
    g_usb_done = false;
    g_usb_cancel = false;
    usb_scanning = true;
    g_scan_pc = source_pc;
    g_scan_host = pc_host;
    Nup::SetRemote([](const std::string& path, std::uint64_t& size) {
        return path[0] == 'n' ? Platform::PcReader(path.substr(4), size) : Platform::UsbReader(path.substr(4), size);
    });
    g_usb_thread = std::thread{ScanUsbDrive};
    Notice(source_pc ? "Looking for the PC's games..." : "Reading the USB drive...");
}

void App::StopUsbScan() {
    if (!usb_scanning) {
        return;
    }
    g_usb_cancel = true;
    g_usb_thread.join(); // (it ends at its next step: a second or two at most)
    usb_scanning = usb_stale = false;
}

void App::PollUsbScan() {
    if (!usb_scanning) {
        return;
    }
    if (!g_usb_done) {
        if ((source_usb || source_pc) && notice_left < 1.0f) {
            Notice(g_scan_pc ? "Looking for the PC's games..." : "Reading the USB drive..."); // (said for as long as it takes)
        }
        return;
    }
    g_usb_thread.join();
    usb_scanning = false;
    if ((g_scan_pc ? !source_pc : !source_usb) || usb_stale) {
        // (another source was chosen meanwhile, or this one is to be read once more)
        if (!g_scan_pc) {
            Platform::UsbClose();
        }
        usb_stale = false;
        if (source_usb || source_pc) {
            StartUsbScan();
        }
        return;
    }
    usb_found = std::move(g_usb_result.found);
    usb_files = std::move(g_usb_result.files);
    usb_why = std::move(g_usb_result.why);
    usb_speed = g_usb_result.speed;
    usb_watch = 0.5f;
    if (source_pc) {
        pc_found = g_usb_result.host;
        pc_wifi = g_usb_result.wifi;
        pc_bars = g_usb_result.bars;
        Rescan();
        if (!usb_why.empty()) {
            Notice("PC: " + usb_why, true);
        } else {
            Notice("Games from the PC at " + pc_found + ": " + Count(usb_found.size() + usb_files.size(), "game", "games") +
                   (usb_speed.row > 0 ? ". It serves at " + SpeedText(usb_speed.row) : "") +
                   (pc_wifi ? " over Wi-Fi" : " over the cable"));
        }
        return;
    }
    Rescan();
    if (!usb_why.empty()) {
        Notice("USB drive: " + usb_why, true);
    } else {
        Notice("Games from the USB drive: " + Count(usb_found.size() + usb_files.size(), "game", "games") +
               (usb_speed.row > 0 ? ". It reads at " + SpeedText(usb_speed.row) : ""));
    }
}

namespace {
/// A drive's or a PC's games as a thread found them, each read again from its small folder on the card.
std::vector<Game> RemoteGames(const std::vector<UsbFound>& found, const std::vector<Game>& files, bool pc, const std::string& host) {
    std::vector<Game> out;
    for (const UsbFound& f : found) {
        Game game = FolderGame(f.home);
        game.usb_image = "usb:" + f.dir + "/romfs.bin";
        game.usb_code = f.code ? f.dir + "/exefs" : std::string{};
        game.size = f.size;
        const std::string where = pc ? "the PC" : "the USB drive";
        if (pc) {
            game.net_host = host;
        }
        game.note = "On " + where + " (" + f.dir + ")";
        if (!game.size && game.error.empty()) {
            game.error = "its romfs.bin on " + where + " can't be read";
        }
        if (!f.code && !Exists(f.home + "/exefs/main") && game.error.empty()) {
            game.error = "its code isn't on " + where + " (exefs/ beside romfs.bin) or in " + f.home + "/exefs";
        }
        // (the game loader reads the drive or the PC itself, with no kaiHEN fork: game.cfg start=loader)
        game.loader_folder = game.size != 0 && (f.code || Exists(f.home + "/exefs/main"));
        out.push_back(std::move(game));
    }
    for (Game game : files) {
        if (pc) {
            game.net_host = host;
        }
        game.note += (game.note.empty() ? "On " : ", on ") + std::string{pc ? "the PC" : "the USB drive"} + " (" +
                     game.File().substr(4) + ")";
        if (game.kind == 4 && game.error.empty()) {
            game.error = "a 32-bit game: only LayeredFS runs it, from the SD card";
        }
        out.push_back(std::move(game));
    }
    std::sort(out.begin(), out.end(), [](const Game& a, const Game& b) { return LowerCase(a.title) < LowerCase(b.title); });
    return out;
}
} // namespace

std::vector<Game> App::UsbGames() const {
    return RemoteGames(usb_found, usb_files, source_pc, pc_found);
}

// ---------------------------------------------------------------------------------------------
// A view's own folders (Settings > Views: a view's "Folders of games"), read as the view opens
//
// On a thread of their own, as the drive's: the SD card's first, then the USB drive's, then the PC's; what each gives is
// listed as it comes (PollViewScan). One reader of the drive or the PC at a time: this thread doesn't start while the
// menu's own source is being read (usb_scanning), and that reading stops this one first.

namespace {
struct ViewJob {
    std::vector<std::pair<std::string, std::string>> from; // (where, folder)
    int parts{};
    std::string source;
    std::vector<Plugins::Plugin> plugins;
    std::string pc_host;
    bool usb_on{}, pc_on{};
};
struct ViewNews {
    std::vector<Game> found;
    std::string line;
    std::vector<std::string> why;
    int failed{};
};
std::thread g_view_thread;
std::atomic<bool> g_view_done{false}, g_view_cancel{false};
std::mutex g_view_mutex;
ViewNews g_view_news; // (the thread's, under g_view_mutex)

void ScanViewFolders(ViewJob job) {
    const auto tell = [](const std::string& line) {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        g_view_news.line = line;
    };
    const auto give = [](std::vector<Game>& found) {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        g_view_news.found.insert(g_view_news.found.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    };
    const auto fail = [](int part, const std::string& why) {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        g_view_news.failed |= part;
        g_view_news.why.push_back(why);
    };
    // (said, with what was read listed all the same: 16, nothing to try again)
    const auto told = [](const std::string& why) {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        g_view_news.failed |= 16;
        g_view_news.why.push_back(why);
    };
    const std::string& s = job.source;
    const bool any = s == "all" || s == "picks";
    const bool games = any || s == "games" || s == "switch2" || s == "switch1";
    const bool homebrew = any || s == "homebrew";
    const bool plugged = any || s == "plugins" || s.rfind("plugin:", 0) == 0;
    int total = 0, n = 0;
    for (const auto& [where, path] : job.from) {
        total += (job.parts & (where == "pc" ? 4 : where == "usb" ? 2 : 1)) != 0;
    }
    const auto count = [&] { return "  (" + std::to_string(++n) + " of " + std::to_string(total) + ")"; };
    // the SD card's
    if (job.parts & 1) {
        for (const auto& [where, path] : job.from) {
            if (where != "sd" || g_view_cancel) {
                continue;
            }
            tell("Reading the SD card: " + path + count());
            struct stat st {};
            if (stat(OnCard(path).c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                fail(1, "SD card: " + path + " isn't there");
                continue;
            }
            std::vector<Game> found;
            if (games) {
                found = ScanGames(path, true);
                CardGames(found);
                NspFacts(found);
            }
            if (homebrew) {
                std::vector<Game> nros = ScanHomebrewIn(path);
                found.insert(found.end(), std::make_move_iterator(nros.begin()), std::make_move_iterator(nros.end()));
            }
            if (plugged) {
                for (const Plugins::Plugin& p : job.plugins) {
                    if (s.rfind("plugin:", 0) == 0 && s.substr(7) != p.id) {
                        continue;
                    }
                    std::vector<Game> theirs = Plugins::ScanFolders(p, {path}, p.depth);
                    found.insert(found.end(), std::make_move_iterator(theirs.begin()), std::make_move_iterator(theirs.end()));
                }
            }
            give(found);
        }
    }
    // a USB drive's, then a PC's
    for (const bool pc : {false, true}) {
        const int part = pc ? 4 : 2;
        if (!(job.parts & part) || g_view_cancel) {
            continue;
        }
        std::vector<std::string> roots;
        for (const auto& [where, path] : job.from) {
            if (where == (pc ? "pc" : "usb")) {
                roots.push_back(path == "/" ? std::string{} : path);
            }
        }
        if (roots.empty()) {
            continue;
        }
        const std::string name = pc ? "PC" : "USB drive";
        if (!(pc ? job.pc_on : job.usb_on)) {
            fail(part | 8, name + ": turned off in Settings > USB drive and PC");
            continue;
        }
        // (the plugins whose games are looked for there: those whose programs can be given one of them; why not the others',
        // in a view of plugins' games: not in one of everything, where most may be of the card only)
        std::vector<const Plugins::Plugin*> readers;
        std::vector<const Plugins::Plugin*> others;
        if (plugged) {
            for (const Plugins::Plugin& p : job.plugins) {
                if (s.rfind("plugin:", 0) == 0 && s.substr(7) != p.id) {
                    continue;
                }
                (Plugins::CantRead(p, pc).empty() ? readers : others).push_back(&p);
            }
        }
        std::string cant;
        if (!any && others.size() == 1) {
            cant = Plugins::CantRead(*others[0], pc);
        } else if (!any && others.size() > 1) {
            std::string names;
            for (std::size_t k = 0; k < others.size(); ++k) {
                names += (k == 0 ? "" : k + 1 == others.size() ? " and " : ", ") + others[k]->name;
            }
            cant = names + ": their programs can't be given a game on " + (pc ? "a PC" : "a USB drive") + " (their plugins have no " +
                   (pc ? "pc" : "usb") + " = line), so their games there aren't listed";
        }
        if (!games && readers.empty()) {
            fail(part | 8, !cant.empty() ? cant
                                         : name + ": only games are read from it (the menu's own, and those of plugins whose programs "
                                                  "read one)");
            continue;
        }
        tell(pc ? "Looking for the PC..." : "Opening the USB drive...");
        UsbScanResult r;
        r.host = job.pc_host;
        std::string why;
        const bool open = pc ? (!r.host.empty() || Platform::PcFind(r.host, why)) && Platform::PcOpen(r.host, why) : Platform::UsbOpen(why);
        if (!open) {
            fail(part, name + ": " + (why.empty() ? std::string{"not found"} : why));
            continue;
        }
        if (games) {
            WalkRemote(pc, roots, r, g_view_cancel, [&](const std::string& root) {
                tell((pc ? "Reading the PC: " : "Reading the USB drive: ") + (root.empty() ? std::string{"/"} : root) + count());
            });
            std::vector<Game> found = RemoteGames(r.found, r.files, pc, r.host);
            give(found);
        }
        // (plugins' games: their files there, each read where it is for what it tells of itself; started with the program's
        // own name of the drive or the PC)
        const Plugins::ListFn list = [pc](const std::string& path) {
            std::vector<Plugins::Entry> out;
            for (const Platform::UsbEntry& e : pc ? Platform::PcList(path) : Platform::UsbList(path)) {
                out.push_back({e.name, e.folder, e.size});
            }
            return out;
        };
        const Nup::OpenFn open_file = [pc](const std::string& path, std::uint64_t& size) {
            return pc ? Platform::PcReader(path, size) : Platform::UsbReader(path, size);
        };
        for (const Plugins::Plugin* p : readers) {
            if (g_view_cancel) {
                break;
            }
            tell((pc ? "Reading the PC: " : "Reading the USB drive: ") + p->name);
            std::vector<Game> theirs = Plugins::ScanRemote(*p, pc, roots, p->depth, list, open_file, r.host, &g_view_cancel);
            give(theirs);
        }
        if (!cant.empty() && !g_view_cancel) {
            told(cant);
        }
        if (pc) {
            Platform::PcClose(); // (as the menu's own reading does: a start connects again)
        }
    }
    g_view_done = true;
}

void SetRemoteReader() {
    Nup::SetRemote([](const std::string& path, std::uint64_t& size) {
        return path[0] == 'n' ? Platform::PcReader(path.substr(4), size) : Platform::UsbReader(path.substr(4), size);
    });
}
} // namespace

const std::vector<App::ViewDef::From>& App::ViewFrom(const ViewDef& v) const {
    if (v.from.empty() && v.source.rfind("plugin:", 0) == 0) {
        if (const auto it = plugin_from.find(v.source.substr(7)); it != plugin_from.end()) {
            return it->second;
        }
    }
    return v.from;
}

std::string App::ViewFromKey(const ViewDef& v) const {
    std::string key = v.source;
    for (const ViewDef::From& f : ViewFrom(v)) {
        key += "|" + f.where + ":" + f.path;
    }
    return key;
}

bool App::ViewUses(const char* where) const {
    if (views.empty() || view >= static_cast<int>(views.size()) || views[view].source == "installed") {
        return false;
    }
    for (const ViewDef::From& f : ViewFrom(views[view])) {
        if (f.where == where) {
            return true;
        }
    }
    return false;
}

void App::StartViewScan(int parts) {
    if (views.empty()) {
        return;
    }
    const ViewDef& v = views[view];
    StopViewScan();
    if (parts == 7) {
        view_games.clear(); // (all of it read again)
        view_failed = 0;
    }
    view_failed &= ~(parts | 8 | 16); // (8: a failure no retry mends, such as the PC turned off in Settings; 16: told)
    view_games_for = ViewFromKey(v);
    int need = 0;
    for (const ViewDef::From& f : ViewFrom(v)) {
        need |= f.where == "pc" ? 4 : f.where == "usb" ? 2 : 1;
    }
    parts &= need;
    if (parts == 0) {
        return;
    }
    if ((parts & 6) && usb_scanning) {
        view_pending = true; // (after the menu's own source is read: one reader of the drive or the PC at a time)
        view_pending_parts = parts;
        return;
    }
    ViewJob job;
    for (const ViewDef::From& f : ViewFrom(v)) {
        job.from.push_back({f.where, f.path});
    }
    job.parts = parts;
    job.source = v.source;
    job.plugins = plugins;
    job.pc_host = !pc_found.empty() ? pc_found : pc_host;
    job.usb_on = use_usb;
    job.pc_on = use_net;
    {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        g_view_news = {};
    }
    if (parts & 6) {
        SetRemoteReader();
    }
    g_view_done = false;
    g_view_cancel = false;
    view_scanning = true;
    view_job_parts = parts;
    view_line = "Reading this view's folders...";
    g_view_thread = std::thread{ScanViewFolders, std::move(job)};
}

void App::StopViewScan() {
    view_pending = false;
    if (!view_scanning) {
        return;
    }
    g_view_cancel = true;
    g_view_thread.join(); // (it ends at its next step)
    view_scanning = false;
    view_line.clear();
    view_games_for.clear(); // (read in part: read again when the view is built)
}

void App::PollViewScan(float dt) {
    if (view_pending && !usb_scanning && !view_scanning) {
        view_pending = false;
        StartViewScan(view_pending_parts);
        return;
    }
    if (!view_scanning) {
        // (a PC that didn't answer, tried again now and then while its view is open; a USB drive put in is heard by usb:hs)
        if ((view_failed & 4) && !(view_failed & 8) && mode == Mode::Shelf && !usb_scanning && (view_retry -= dt) <= 0.0f) {
            view_retry = 15.0f;
            StartViewScan(4);
        }
        return;
    }
    const bool done = g_view_done; // (read first: whatever it gave before it ended is in the news below)
    ViewNews news;
    {
        std::lock_guard<std::mutex> hold(g_view_mutex);
        news.found.swap(g_view_news.found);
        news.why.swap(g_view_news.why);
        news.line = g_view_news.line;
        news.failed = g_view_news.failed;
        g_view_news.failed = 0;
    }
    if (!news.line.empty()) {
        view_line = news.line;
    }
    view_failed |= news.failed;
    if (!news.why.empty()) {
        Notice(news.why.back(), true);
    }
    bool more = false;
    for (Game& g : news.found) {
        if (std::none_of(view_games.begin(), view_games.end(), [&](const Game& h) { return h.path == g.path; })) {
            if (!g.id.empty()) {
                g.slot = Value(ReadSettings(g.Folder() + "/game.cfg"), "save");
            }
            view_games.push_back(std::move(g));
            more = true;
        }
    }
    if (done) {
        g_view_thread.join();
        view_scanning = false;
        view_line.clear();
        view_retry = 15.0f;
    }
    if (more) {
        std::stable_sort(view_games.begin(), view_games.end(), [](const Game& a, const Game& b) {
            const std::string x = LowerCase(a.title), y = LowerCase(b.title);
            return x != y ? x < y : a.path < b.path;
        });
        // (the shelf of the view whose they are: listed as they come, the game selected kept)
        if (!views.empty() && view_games_for == ViewFromKey(views[view]) && !media_on) {
            BuildView(Selected() ? Selected()->path : std::string{});
        }
    }
    if (done && !views.empty() && view_games_for == ViewFromKey(views[view]) && view_failed == 0 && mode == Mode::Shelf) {
        Notice(views[view].name + ": " + Count(games.size(), "item", "items"));
    }
}

void App::DrawLoadingLine(Canvas& c) {
    const std::string text = view_scanning ? view_line
                             : usb_scanning ? std::string{source_pc ? "Looking for the PC's games..." : "Reading the USB drive..."}
                                            : std::string{};
    if (text.empty()) {
        return;
    }
    // (a line along the top that runs while it reads, and what it is reading)
    const int W = c.Width();
    const float t = std::fmod(time * 0.7f, 1.0f);
    const int bw = W / 4, bx = static_cast<int>((W + bw) * t) - bw;
    c.FillRect(0, 0, W, 4, WithAlpha(kColAccent, 0x50));
    const int x0 = std::max(0, bx), x1 = std::min(W, bx + bw);
    if (x1 > x0) {
        c.FillRect(x0, 0, x1 - x0, 4, kColAccent);
    }
    const std::string shown = font.Truncate(text, 16, W / 2);
    const int tw = font.Measure(shown, 16);
    c.FillRoundRect(12, 10, tw + 28, 28, 14, WithAlpha(kColBg, 0xE0));
    font.Draw(c, 26, 30, shown, 16, kColTextDim);
}

bool App::SourceLayered(int which) const {
    return which == 0 || (which == 1 ? Platform::HenReadsUsb() : Platform::HenReadsNet());
}

void App::SetSource(int which, int step) {
    // (one turned off in Settings > USB drive and PC: passed over without a word. The game loader reads both by itself; only a
    // start through LayeredFS needs the kaiHEN that reads games from them: StartsLayered)
    for (int tries = 0; tries < 3 && !SourceOn(which); ++tries) {
        which = (which + (step < 0 ? 2 : 1)) % 3;
    }
    if (!SourceOn(which)) {
        which = 0;
    }
    if (which == Source()) {
        return;
    }
    if (view_scanning && (view_job_parts & 6)) {
        StopViewScan(); // (the drive may be let go below)
    }
    const bool was_usb = source_usb;
    source_usb = which == 1;
    source_pc = which == 2;
    settings_changed = true;
    usb_found.clear();
    usb_why.clear();
    usb_speed = {};
    pc_found.clear();
    if (which != 0) {
        if (!usb_scanning && was_usb) {
            Platform::UsbClose(); // (before Rescan, whose view may start reading the drive again)
        }
        Rescan(); // (nothing of the drive or the PC yet: what else the shelf shows)
        StartUsbScan(); // (its games: listed when the thread has read it; one running for another source ends first)
        return;
    }
    if (usb_scanning) {
        g_usb_cancel = true; // (its thread is let end; the drive is let go then, in PollUsbScan)
    } else if (was_usb) {
        Platform::UsbClose();
    }
    // (listing the card can take a few seconds: said first, done the next frame)
    Notice("Reading the SD card...");
    source_pending = true;
}

void App::FinishSource() {
    source_pending = false;
    Rescan();
    if (!source_usb) {
        Notice("Games from the SD card: " + Count(games.size(), "game", "games"));
    }
}

// ---------------------------------------------------------------------------------------------
// Views and their folders

namespace {
constexpr const char* kViewsFile = "/nx2-flow/views.txt";

bool IsSwitch2(const Game& g) {
    return g.id.rfind("04", 0) == 0 || g.kind == 2 || g.kind == 3 || (g.form == Game::Form::Nup && g.id.empty());
}
bool IsSwitch1(const Game& g) {
    return g.IsGame() && !IsSwitch2(g);
}
} // namespace

void App::LoadViews() {
    views.clear();
    // views.txt, lines of fields apart by tabs: "view <name> <source> [style]", then its "pick <path>" lines, and its
    // "folder <name>" lines each followed by its "in <path>" lines
    if (std::FILE* f = std::fopen(OnCard(kViewsFile).c_str(), "rb")) {
        char line[1200];
        while (std::fgets(line, sizeof line, f)) {
            std::string text = line;
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
                text.pop_back();
            }
            std::vector<std::string> field;
            for (std::size_t at = 0;;) {
                const std::size_t tab = text.find('\t', at);
                field.push_back(text.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
                if (tab == std::string::npos) {
                    break;
                }
                at = tab + 1;
            }
            if (field[0] == "view" && field.size() >= 3) {
                auto trim_ws = [](std::string s) {
                    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
                    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
                    return s;
                };
                ViewDef v;
                v.name = trim_ws(field[1]);
                v.source = trim_ws(field[2]);
                v.style = field.size() >= 4 ? field[3] : std::string{};
                v.hidden = field.size() >= 5 && field[4] == "hidden";
                views.push_back(std::move(v));
            } else if (views.empty()) {
                continue;
            } else if (field[0] == "pick" && field.size() >= 2) {
                views.back().picks.push_back(field[1]);
            } else if (field[0] == "folder" && field.size() >= 2) {
                views.back().folders.push_back({field[1], {}, field.size() >= 3 ? field[2] : std::string{}});
            } else if (field[0] == "from" && field.size() >= 3 && views.back().from.size() < kMaxViewFrom && !field[2].empty()) {
                const std::string where = field[1] == "usb" || field[1] == "pc" ? field[1] : std::string{"sd"};
                views.back().from.push_back({where, field[2]});
            } else if (field[0] == "in" && field.size() >= 2 && !views.back().folders.empty()) {
                views.back().folders.back().members.push_back(field[1]);
            }
        }
        std::fclose(f);
    }
#ifdef NX2FLOW_SWITCH1
    // (a card from a Switch 2: its view of Switch 2 games, which this menu doesn't list, left out)
    views.erase(std::remove_if(views.begin(), views.end(), [](const ViewDef& v) { return v.source == "switch2"; }), views.end());
#endif
    bool healed_views = false;
    for (ViewDef& v : views) {
        if (LowerCase(v.name) == "everything" && v.source == "picks" && v.picks.empty() && v.from.empty()) {
            v.source = "all";
            healed_views = true;
        }
    }
    if (healed_views) {
        SaveViews();
    }
    if (views.empty()) {
#ifdef NX2FLOW_SWITCH1
        views = {{"All games", "games", {}, {}, {}, false, {}}, {"Homebrew", "homebrew", {}, {}, {}, false, {}},
                 {"Installed", "installed", {}, {}, {}, false, {}}, {"Everything", "all", {}, {}, {}, false, {}}};
#else
        views = {{"All games", "games", {}, {}, {}, false, {}}, {"Switch 2", "switch2", {}, {}, {}, false, {}}, {"Switch 1", "switch1", {}, {}, {}, false, {}},
                 {"Homebrew", "homebrew", {}, {}, {}, false, {}}, {"Installed", "installed", {}, {}, {}, false, {}}, {"Everything", "all", {}, {}, {}, false, {}}};
#endif
    }
    // (views kept from before installed titles were shown: theirs is added once, at the end)
    if (std::none_of(views.begin(), views.end(), [](const ViewDef& v) { return v.source == "installed"; }) &&
        Value(ReadSettings(kMenuCfg), "installed_view") != "added") {
        views.push_back({"Installed", "installed", {}, {}, {}, false, {}});
        Settings cfg = ReadSettings(kMenuCfg);
        cfg["installed_view"] = "added";
        WriteSettings(kMenuCfg, cfg);
        SaveViews();
    }
    view = std::clamp(Number(Value(ReadSettings(kMenuCfg), "view"), 0), 0, static_cast<int>(views.size()) - 1);
}

void App::SaveViews() {
    MakeFolders(kHome);
    std::FILE* f = std::fopen(OnCard(kViewsFile).c_str(), "wb");
    if (!f) {
        Notice("Could not write views to the SD card", true);
        return;
    }
    std::fprintf(f, "# nx2-flow's views: view<tab>name<tab>source (games, switch2, switch1, homebrew, all, picks, plugins, plugin:<id>)[<tab>style[<tab>hidden]],\n"
                    "# then from<tab>sd|usb|pc<tab>folder lines (its own folders of games, up to 10), pick<tab>path lines (picks), and\n"
                    "# folder<tab>name[<tab>colour] lines each followed by in<tab>path lines.\n");
    for (const ViewDef& v : views) {
        std::fprintf(f, "view\t%s\t%s", v.name.c_str(), v.source.c_str());
        if (!v.style.empty() || v.hidden) {
            std::fprintf(f, "\t%s", v.style.c_str());
        }
        std::fprintf(f, "%s\n", v.hidden ? "\thidden" : "");
        for (const ViewDef::From& fr : v.from) {
            std::fprintf(f, "from\t%s\t%s\n", fr.where.c_str(), fr.path.c_str());
        }
        for (const std::string& p : v.picks) {
            std::fprintf(f, "pick\t%s\n", p.c_str());
        }
        for (const ViewDef::Folder& fo : v.folders) {
            std::fprintf(f, "folder\t%s%s%s\n", fo.name.c_str(), fo.color.empty() ? "" : "\t", fo.color.c_str());
            for (const std::string& p : fo.members) {
                std::fprintf(f, "in\t%s\n", p.c_str());
            }
        }
    }
    std::fclose(f);
}

std::string App::ViewKey() const {
    std::string key = views.empty() ? std::string{"all"} : views[view].name;
    if (!open_group.empty()) {
        key += "-" + open_group;
    }
    for (char& ch : key) {
        if (!std::isalnum(static_cast<unsigned char>(ch))) {
            ch = '_';
        }
    }
    return key;
}

void App::BuildView(const std::string& keep) {
    games.clear();
    if (media_on) {
        FillMovies();
    } else if (views.empty()) {
        games = library;
    } else {
        const ViewDef& v = views[view];
        // (a view with folders of its own: their games, read by a thread as it opens and listed as they are found)
        const bool own = !ViewFrom(v).empty() && v.source != "installed";
        if (own && view_games_for != ViewFromKey(v)) {
            StartViewScan(7);
        }
        const std::vector<Game>& pool = own ? view_games : library;
        const auto listed = [&](const Game& g) {
            if (v.source == "games") {
                return g.IsGame();
            }
            if (v.source == "switch2") {
                return g.IsGame() && IsSwitch2(g);
            }
            if (v.source == "switch1") {
                return IsSwitch1(g);
            }
            if (v.source == "homebrew") {
                return g.form == Game::Form::Homebrew;
            }
            if (v.source == "plugins") {
                return g.form == Game::Form::Plugin;
            }
            if (v.source.rfind("plugin:", 0) == 0) {
                return g.form == Game::Form::Plugin && g.plugin == v.source.substr(7);
            }
            if (v.source == "installed") {
                return g.form == Game::Form::Installed;
            }
            if (v.source == "picks") {
                return std::find(v.picks.begin(), v.picks.end(), g.path) != v.picks.end();
            }
            return g.form != Game::Form::Installed; // (all: what is on the card. The installed titles have their own view)
        };
        // (a plugin's game whose program isn't on the card: in no view, as it couldn't be started; Settings > Views says what is
        // missing)
        const auto shown = [&](const Game& g) {
            if (g.form == Game::Form::Plugin) {
                const Plugins::Plugin* p = Plugins::Find(plugins, g.plugin);
                if (p && p->missing) {
                    return false;
                }
            }
            return listed(g);
        };
        // (folders, where the style shows them: what is in one isn't at the top)
        // (folders only in a grid style that says it shows them)
        const bool shows_folders = modern_now
            ? true
            : (!styles.empty() && styles[style].folders && (styles[style].arrange || styles[style].navigation == "grid"));
        const bool folders = shows_folders && !v.folders.empty();
        const std::string root = CardRoot();
        if (shows_folders && !root.empty()) {
            BuildCardView(pool, root); // (the homebrew view: the card's folders, as the homebrew menu shows them)
        } else if (folders && !open_group.empty()) {
            for (const ViewDef::Folder& fo : v.folders) {
                if (fo.name == open_group) {
                    for (const Game& g : pool) {
                        if (std::find(fo.members.begin(), fo.members.end(), g.path) != fo.members.end()) {
                            games.push_back(g);
                        }
                    }
                }
            }
        } else {
            open_group.clear();
            std::set<std::string> inside;
            if (folders) {
                for (const ViewDef::Folder& fo : v.folders) {
                    Game group;
                    group.form = Game::Form::Group;
                    group.title = fo.name;
                    group.path = "folder:" + fo.name;
                    group.members = fo.members;
                    group.tint = FolderColorOf(fo.color);
                    group.note = Count(fo.members.size(), "item", "items");
                    games.push_back(std::move(group));
                    inside.insert(fo.members.begin(), fo.members.end());
                }
            }
            for (const Game& g : pool) {
                if (shown(g) && !inside.count(g.path)) {
                    games.push_back(g);
                }
            }
        }
    }
    if (!media_on) {
        GivenNames(games); // (a view's own folders' games, a plugin's: the names given them too)
    }
    selected = 0;
    for (std::size_t k = 0; k < games.size(); ++k) {
        if (games[k].path == keep) {
            selected = static_cast<int>(k);
        }
    }
    position = static_cast<float>(selected);
    ResetModernScroll(true);
    lap = 0;
    flipped = false;
    flip = 0.0f;
    slots_for.clear();
}

void App::SetView(int index) {
    if (views.empty() || index < 0 || index >= static_cast<int>(views.size())) {
        return;
    }
    if (index == view || views[index].hidden || !ViewMissing(views[index]).empty()) {
        return;
    }
    StopViewScan();
    view = index;
    open_group.clear();
    BuildView();
    if (!modern_now) {
        FitStyle(true);
    }
    settings_changed = true;
    Notice("View: " + views[view].name + " (" + Count(games.size(), "item", "items") + ")");
}

void App::StepView(int dir) {
    if (views.empty()) {
        return;
    }
    const int n = static_cast<int>(views.size());
    int next = view;
    for (int k = 0; k < n; ++k) {
        next = ((next + dir) % n + n) % n;
        if (!views[next].hidden && ViewMissing(views[next]).empty()) {
            break; // (a hidden one is passed over; a plugin's whose program isn't on the card too)
        }
    }
    SetView(next);
}

bool App::ShelfLoops() const {
    if (modern_now) {
        return false;
    }
    // (endless where the games run from side to side; not a pile, whose games go under the floor)
    return endless && games.size() > 1 && !styles.empty() && styles[style].endless;
}

void App::Notice(std::string text, bool error) {
    if (error) {
        Sound::Effect("error");
    }
    notice = std::move(text);
    notice_error = error;
    notice_left = 5.0f;
}

Game* App::Selected() {
    return selected >= 0 && selected < static_cast<int>(games.size()) ? &games[selected] : nullptr;
}

float App::FramePause() const {
    if (mode == Mode::Transfer) {
        return Transfer::Look().busy ? 0.08f : 0.02f;
    }
    if (mode == Mode::Unpack || mode == Mode::Cutting) {
        return 0.1f; // (the thread that unpacks has the processor)
    }
    return 0.0f;
}

void App::SetRenderer(bool on_gpu, const std::string& why_not, bool on_modern) {
    gpu_now = on_gpu;
    modern_now = on_modern;
    gpu_why_not = why_not;
    if (!on_gpu && renderer != "software" && !why_not.empty()) {
        Notice("Using software renderer: " + why_not, true);
    }
}

// ---------------------------------------------------------------------------------------------
// What was pressed

Request App::Update(const Input& in, float dt) {
    // (the effect for what this changes, once the outermost Update is done: inner ones are this one's own work)
    struct Watch {
        App& app;
        const Input& in;
        SoundState before;
        ~Watch() {
            if (--app.update_depth == 0) {
                app.SoundsFor(before, in);
                app.UpdateJingle();
            }
        }
    } watch{*this, in, update_depth == 0 ? SoundNow() : SoundState{}};
    ++update_depth;
    if (update_depth == 1 && mode != Mode::Player && !styles.empty() && !CurStyle().music_per_game.empty()) {
        // (a style with each game's own music: changed once the selection has stayed a moment)
        const std::string now = Selected() ? Selected()->path : std::string{};
        music_wait = now == music_for ? 0.0f : music_wait + dt;
        if (music_wait > 0.6f) {
            music_wait = 0.0f;
            ApplySound();
        }
    }
    return UpdateInner(in, dt);
}

Request App::UpdateInner(const Input& in, float dt) {
    time += dt;
    last_dt = dt;
    if (compat_running) { // (the Switch modules being taken out: nothing else until then)
        const CompatExtract::State now = CompatExtract::Look();
        if (!now.finished) {
            busy = "Getting the Switch modules ready... " + std::to_string(now.percent) + "%";
            return {};
        }
        compat_running = false;
        busy.clear();
        CompatExtract::Clear();
        if (now.error.empty()) {
            PutQuestion(Ask::Told, "Switch modules ready",
                        "The three modules the game loader needs for Switch games were not on the card. nx2-flow took them out of your console's "
                        "memory, checked them and put them in /nx2-flow/compat/. It won't be needed again. Now start the game once more.",
                        "OK", "Back", false);
        } else {
            PutQuestion(Ask::NoCompat, "Switch modules not written", "They couldn't be put on the card: " + now.error + ".", "", "Back", true);
        }
        return {};
    }
    const bool pad_used = in.a || in.b || in.x || in.y || in.l || in.r || in.zl || in.zr ||
                          in.plus || in.minus || in.lstick || in.rstick ||
                          in.left || in.right || in.up || in.down;
    // the pointer: shown while it is used, hidden after a while still or when the pad is used
    pointer_moved = in.pointer && (in.px != pointer_x || in.py != pointer_y || !pointer_on);
    if (in.pointer && (in.px != pointer_x || in.py != pointer_y || in.click || in.right_click || in.wheel)) {
        pointer_on = true;
        pointer_idle = 0.0f;
        pointer_x = in.px, pointer_y = in.py;
    } else if (pointer_on) {
        pointer_idle += dt;
        if (!in.pointer || pointer_idle > 8.0f || pad_used) {
            pointer_on = false;
        }
    }
    if (ask != Ask::None && pointer_on && (in.click || in.right_click)) {
        // (a question: a click answers on its buttons only; the other button is B)
        Input as;
        as.b = in.right_click;
        if (!as.b && !AnswerAt(pointer_x, pointer_y, as)) {
            return {};
        }
        return Update(as, 0.0f);
    }
    if (mode == Mode::Player) {
        UpdatePlayer(in); // (a movie playing: its own keys, its own taps)
        return {};
    }
    if (modern_now && mode == Mode::Shelf && ask == Ask::None) {
        UpdateModernScrollPhysics(dt, pad_used);
    }
    if (in.touch || touch_was) {
        const bool released = !in.touch && touch_was;
        if (Request r = UpdateTouch(in); r.kind != Request::Kind::None) {
            return r;
        }
        if (in.touch || released) {
            return {};
        }
    }
    if (mode == Mode::Launch && !launch_intro && pointer_on && ask == Ask::None) {
        for (const Hit& h : hits) {
            if (pointer_x >= h.x0 && pointer_x <= h.x1 && pointer_y >= h.y0 && pointer_y <= h.y1) {
                launch_focus = h.action == "launch_back" ? 0 : h.action == "launch_start" ? 1 : h.action == "launch_options" ? 2 : launch_focus;
            }
        }
        if (in.click) {
            return LaunchAt(pointer_x, pointer_y);
        }
        if (in.right_click) {
            mode = Mode::Shelf;
            return {};
        }
    }
    if (mode == Mode::Zoom && pointer_on && ask == Ask::None) {
        // (a game brought forward: the button pointed at has the focus; a click on one presses it, beside them goes back)
        for (const Hit& h : hits) {
            if (pointer_x >= h.x0 && pointer_x <= h.x1 && pointer_y >= h.y0 && pointer_y <= h.y1) {
                zoom_focus = h.action == "zoom_start" ? 0 : h.action == "zoom_options" ? 1 : zoom_focus;
            }
        }
        if (in.click) {
            return ZoomAt(pointer_x, pointer_y);
        }
        if (in.right_click) {
            zoom_out = true;
            return {};
        }
    }
    if (mode == Mode::Styles && modern_now && pointer_on && in.click && ask == Ask::None) {
        for (const Hit& h : hits) {
            if (!h.action.empty() && pointer_x >= h.x0 && pointer_x <= h.x1 && pointer_y >= h.y0 && pointer_y <= h.y1) {
                return DoAction(h.action);
            }
        }
    }
    if ((mode == Mode::Settings || mode == Mode::Sheet) && modern_now && pointer_on && in.click && ask == Ask::None) {
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (!it->action.empty() && pointer_x >= it->x0 && pointer_x <= it->x1 && pointer_y >= it->y0 && pointer_y <= it->y1) {
                if (it->action == "cat_prev") {
                    if (mode == Mode::Settings) StepSettingsCat(-1); else StepSheetCat(-1);
                    return {};
                }
                if (it->action == "cat_next") {
                    if (mode == Mode::Settings) StepSettingsCat(1); else StepSheetCat(1);
                    return {};
                }
                if (it->action.rfind("cat:", 0) == 0) {
                    const int idx = std::atoi(it->action.c_str() + 4);
                    const std::vector<int> cats = (mode == Mode::Settings) ? SettingsCats() : SheetCats();
                    if (idx >= 0 && idx < static_cast<int>(cats.size())) {
                        if (mode == Mode::Settings) {
                            settings_cat = cats[idx];
                            settings_cursor = 0;
                        } else {
                            sheet_cat = cats[idx];
                            sheet_cursor = 0;
                        }
                        Sound::Effect("move");
                    }
                    return {};
                }
            }
        }
    }
    if (mode != Mode::Shelf && pointer_on && in.click && row_lists_active == 1 && !row_hits.empty()) {
        // (a list screen: a click is on the row under it, brought to the focus first; beside the rows it does nothing, so that
        // a click never does the row that merely had the focus)
        for (const RowHit& r : row_hits) {
            if (pointer_x >= r.x0 && pointer_x < r.x1 && pointer_y >= r.y0 && pointer_y < r.y1) {
                const int steps = r.index - r.cursor;
                // (the pointer still where it is, as the pad's steps and the press are given: it stays shown)
                Input still;
                still.pointer = in.pointer;
                still.px = in.px, still.py = in.py;
                for (int k = 0; k < std::abs(steps); ++k) {
                    Input step = still;
                    step.down = steps > 0;
                    step.up = steps < 0;
                    Update(step, 0.0f);
                }
                Input as = still;
                as.a = true;
                return Update(as, 0.0f);
            }
        }
        return {};
    }
    if (mode != Mode::Shelf && pointer_on && (in.click || in.right_click || in.wheel)) {
        // (on the screens over the shelf: a click is A, the other button B, the wheel up and down)
        Input as = in;
        as.a = in.click;
        as.b = in.right_click;
        as.up = in.wheel > 0;
        as.down = in.wheel < 0;
        as.click = as.right_click = false;
        as.wheel = 0;
        return Update(as, 0.0f);
    }
    const float ease = std::min(1.0f, dt * 11.0f);
    if (!ShelfLoops() && lap != 0) {
        // (no longer endless: back to the games' own places, at once)
        lap = 0;
        position = static_cast<float>(selected);
    }
    const float target = static_cast<float>(selected + lap * static_cast<int>(games.size()));
    if (!(modern_now && mode == Mode::Shelf)) {
        position += (target - position) * ease;
    }
    if (Arranged() && !slots.empty()) {
        const int pp = CurStyle().arrange_columns * CurStyle().arrange_rows;
        page_pos += (static_cast<float>(slot_sel / pp) - page_pos) * std::min(1.0f, dt * 8.0f);
    }
    flip += ((flipped ? 1.0f : 0.0f) - flip) * std::min(1.0f, dt * 9.0f);
    {
        // (a game brought forward: there while its own screen or its options opened from it are; put back when it is left)
        const bool forward = (mode == Mode::Zoom && !zoom_out) || (mode == Mode::Sheet && sheet_back == Mode::Zoom);
        zoom = mode == Mode::Zoom || forward ? zoom + ((forward ? 1.0f : 0.0f) - zoom) * std::min(1.0f, dt * 8.0f) : 0.0f;
        zoom_flip += ((zoom_flipped ? 1.0f : 0.0f) - zoom_flip) * std::min(1.0f, dt * 7.0f);
        // (the right stick turns it while it is held, as far as the stick is pushed; let go, it turns back)
        const bool spin = TurnsByStick();
        const float ease = std::min(1.0f, dt * 10.0f);
        zoom_spin_yaw += ((spin ? in.rsx * 1.35f : 0.0f) - zoom_spin_yaw) * ease;
        zoom_spin_pitch += ((spin ? -in.rsy * 0.55f : 0.0f) - zoom_spin_pitch) * ease;
        if (mode == Mode::Zoom && zoom_out && zoom < 0.03f) {
            mode = Mode::Shelf;
            zoom = 0.0f;
            zoom_out = false;
        }
    }
    if (notice_left > 0.0f) {
        notice_left -= dt;
    }
    if (Covers::TakeChanged()) {
        Covers::Reset();
        Notice(Covers::Status());
    }
    PollUsbScan();
    PollViewScan(dt);
    if (!copy_to.empty()) {
        FinishCopy(); // (the frame that says "copying" has been shown)
        return {};
    }
    if (!console_to.empty()) {
        FinishConsoleCopy();
        return {};
    }
    if (health_pending) {
        FinishHealthCheck(); // (the frame that says "checking" has been shown)
        return {};
    }
    if (layered_pending) {
        DoLayeredStart(); // (the frame that says "putting it in place" has been shown)
        return {};
    }
    if (source_pending) {
        FinishSource(); // (the frame that says "reading" has been shown)
        return {};
    }
    if (mode == Mode::Unpack && ask == Ask::None) {
        UpdateUnpack(in);
        return {};
    }
    if (mode == Mode::Cutting && ask == Ask::None) {
        UpdateCutting(in);
        return {};
    }
    if (ask != Ask::None) {
        if (mode == Mode::Unpack) {
            const Extract::Progress p = Extract::Look();
            if (p.finished) { // (it ended while the question was up)
                ask = Ask::None;
                FinishUnpack(p);
                return {};
            }
        }
        return UpdateAsk(in);
    }
    if ((source_usb || ViewUses("usb")) && !usb_scanning && !view_scanning && mode == Mode::Shelf && (usb_watch -= dt) <= 0.0f) {
        usb_watch = 0.5f;
        if (Platform::UsbChanged()) {
            Platform::UsbClose();
            view_games_for.clear(); // (the open view's own folders read again too)
            if (source_usb) {
                usb_found.clear();
                usb_speed = {};
                Rescan();
                StartUsbScan();
            } else {
                BuildView(Selected() ? Selected()->path : std::string{});
            }
            return {};
        }
    }
    switch (mode) {
    case Mode::Shelf:
        return UpdateShelf(in);
    case Mode::Sheet:
        return UpdateSheet(in);
    case Mode::Zoom:
        return UpdateZoom(in);
    case Mode::Launch:
        return UpdateLaunch(in);
    case Mode::Player:
        break; // (UpdatePlayer, above)
    case Mode::Advanced:
        UpdateAdvanced(in);
        break;
    case Mode::Saves:
        UpdateSaves(in);
        break;
    case Mode::Backups:
        UpdateBackups(in);
        break;
    case Mode::Settings:
        UpdateSettings(in);
        break;
    case Mode::Picker:
        UpdatePicker(in);
        break;
    case Mode::OverlayKeys:
        UpdateOverlayKeys(in);
        break;
    case Mode::Sources:
        UpdateSources(in);
        break;
    case Mode::ComboButtons:
        UpdateComboButtons(in);
        break;
    case Mode::Transfer:
        UpdateTransfer(in, dt);
        break;
    case Mode::LogViewer:
        UpdateLogViewer(in);
        break;
    case Mode::Health:
        UpdateHealth(in);
        break;
    case Mode::Unpack:
        break;
    case Mode::PickGame:
        UpdatePickGame(in);
        break;
    case Mode::PickFolder:
        UpdatePickFolder(in);
        break;
    case Mode::Dups:
        UpdateDups(in);
        break;
    case Mode::Files:
        UpdateFiles(in);
        break;
    case Mode::Cutting:
        break;
    case Mode::Styles:
        UpdateStyles(in);
        break;
    case Mode::Views:
        UpdateViews(in);
        break;
    case Mode::StyleLook:
        UpdateLook(in);
        break;
    case Mode::ViewEdit:
        UpdateViewEdit(in);
        break;
    case Mode::Layouts:
        UpdateLayouts(in);
        break;
    case Mode::Place:
        UpdatePlace(in);
        break;
    case Mode::Nro:
        return UpdateNro(in);
    }
    return {};
}

Request App::BuildLaunchRequest(const Game& game) const {
    // The room the loader keeps is the one setting it must be told as an argument: it
    // needs it before it can read a file.
    std::string room;
    if (!game.id.empty()) {
        const int mb = Number(Value(ReadSettings(game.Folder() + "/game.cfg"), "room"), 0);
        if (mb >= kRoomLow && mb <= kRoomHigh) {
            room = std::to_string(mb);
        }
    }
    Request request{Request::Kind::Launch, game.path, room, {}};
    const auto where = [&] { // (how the loader reaches the PC, or reads the drive)
        if (!game.net_host.empty()) {
            request.args += " \"pc=" + game.net_host + "\"";
        } else {
            unsigned urb = 0x1000, urbs = 4;
            Platform::UsbReadForm(urb, urbs);
            request.args += " \"usb_urb=" + std::to_string(urb) + "\" \"usb_urbs=" + std::to_string(urbs) + "\"";
        }
    };
    if (game.Remote()) {
        where();
    } else if (game.OnUsb()) {
        // (the folder on the drive or the PC, where the loader reads romfs.bin and exefs/; its folder on the card has the rest)
        const std::string suffix = "/romfs.bin";
        std::string folder = game.usb_image.substr(4);  // ("usb:" taken off: the drive's own path)
        if (folder.size() > suffix.size() && folder.compare(folder.size() - suffix.size(), suffix.size(), suffix) == 0) {
            folder.resize(folder.size() - suffix.size());
        }
        request.nup = (game.net_host.empty() ? "usb:" : "net:") + folder;
        request.args = " \"home=" + OnCard(game.path) + "\"";
        where();
    }
    return request;
}

Request App::UpdateShelf(const Input& in) {
    if (pointer_on) {
        if (Request r = UpdatePointer(in); r.kind != Request::Kind::None || in.click || in.right_click || in.wheel) {
            return r;
        }
    }
    if (modern_now) {
        // CocoonFE-style home: unified bottom control bar, no endless bounce, no dock focus trap.
        modern_dock_focus = -1;
        if (in.l || in.r) {
            StepView(in.r ? 1 : -1);
            return {};
        }
        if (in.minus) {
            return DoAction("settings");
        }
        if (in.plus) {
            return DoAction("transfer");
        }
        if (in.rstick) {
            StepModernLayout(1);
            return {};
        }
        if (in.lstick) {
            OpenAppearance(1, Mode::Shelf);
            return {};
        }
        if (in.b && !open_group.empty()) {
            const std::string was = GroupOut();
            BuildView(was);
            return {};
        }
        const int count = static_cast<int>(games.size());
        if (count == 0) {
            return {};
        }
        selected = std::clamp(selected, 0, count - 1);
        if (in.x) {
            return DoAction("modern_options");
        } else if (in.y) {
            return DoAction("modern_info");
        } else if (in.a) {
            return ChooseGame(games[selected]);
        }
        if (modern_layout == 2 || modern_layout == 3) {
            // Docket / Cover Flow: horizontal 1D strip, strictly clamped (no endless bounce).
            if (in.left || in.right) {
                selected = std::clamp(selected + (in.right ? 1 : -1), 0, count - 1);
                flipped = false;
            } else if (in.zl || in.zr) {
                selected = std::clamp(selected + (in.zr ? 5 : -5), 0, count - 1);
                flipped = false;
            }
            return {};
        }
        if (modern_layout == 4) {
            // List Detail: vertical 1D browser.
            if (in.up && selected > 0) {
                --selected;
                flipped = false;
            } else if (in.down && selected < count - 1) {
                ++selected;
                flipped = false;
            } else if (in.zl || in.zr) {
                selected = std::clamp(selected + (in.zr ? 10 : -10), 0, count - 1);
                flipped = false;
            }
            return {};
        }
        const int cols = ModernCols();
        const int rows = ModernRows();
        if (in.left && selected > 0) {
            --selected;
            flipped = false;
        } else if (in.right && selected < count - 1) {
            ++selected;
            flipped = false;
        } else if (in.up) {
            if (selected >= cols) {
                selected -= cols;
                flipped = false;
            }
        } else if (in.down) {
            const int cur_row = selected / cols;
            const int last_row = (count - 1) / cols;
            if (cur_row < last_row) {
                selected = std::min(count - 1, selected + cols);
                flipped = false;
            }
        } else if (in.zl || in.zr) {
            const int page = cols * rows;
            selected = std::clamp(selected + (in.zr ? page : -page), 0, count - 1);
            flipped = false;
        }
        return {};
    }
    if (in.lstick || in.rstick) {
        StepStyle(1); // (a stick pressed in: the next style)
        Notice(std::string{"Style: "} + CurStyle().name);
        return {};
    }
    if ((in.l || in.r) && media_on) {
        ShowMedia(false); // (the movies: L and R back to the games, and their views)
        return {};
    }
    if (in.l || in.r) {
        StepView(in.r ? 1 : -1); // (L and R: the views, always: all games, Switch 2, Switch 1, installed...)
        return {};
    }
    if (in.minus && carry < 0) {
        return DoAction("settings"); // (Minus: the menu's own settings, wherever the focus is)
    }
    if (in.plus && carry < 0) {
        return DoAction("transfer"); // (Plus: instant access to Transfer Hub & Switch 2 USB MTP)
    }
    if (focus_buttons) {
        return UpdateButtonFocus(in);
    }
    if (in.b && carry < 0 && !open_group.empty()) {
        // out of the folder, back to the view's top (a folder of the card's: one level up) with the folder selected
        const std::string was = GroupOut();
        BuildView(was);
        return {};
    }
    const int count = static_cast<int>(games.size());
    const int dx = in.left ? -1 : in.right ? 1 : 0, dy = in.up ? -1 : in.down ? 1 : 0;
    if (count == 0) {
        if (dx || dy) {
            FocusTowards(dx, dy);
        }
        return {};
    }
    const int was_selected = selected, was_lap = lap, was_slot = slot_sel;
    if (Arranged() && carry < 0 && (in.x || in.y)) {
        const std::string act = in.x ? CurStyle().key_x : CurStyle().key_y;
        if (slots[slot_sel] >= 0) {
            return DoAction(act);
        }
    }
    if (Arranged()) {
        if (Request r = UpdateArranged(in); r.kind != Request::Kind::None) {
            return r;
        }
    } else {
        // (a grid style: up and down a row; a vertical one: up and down the list; a shelf from side to side: left and right)
        const std::string nav = styles.empty() ? std::string{"line"} : CurStyle().navigation;
        const int columns = styles.empty() ? 1 : std::max(1, CurStyle().columns);
        if (nav == "grid" && dy) {
            const int to = selected + dy * columns;
            if (to >= 0 && to < count) {
                selected = to;
                flipped = false;
            } else if (dy > 0 && selected / columns < (count - 1) / columns) {
                selected = count - 1; // (the last row, shorter: its last game)
                flipped = false;
            }
        } else if (nav == "vertical" && dy) {
            if (dy < 0 && selected > 0) {
                --selected;
            } else if (dy > 0 && selected < count - 1) {
                ++selected;
            }
            flipped = false;
        }
        if (dx < 0 && selected > 0) {
            --selected;
            flipped = false;
        } else if (dx < 0 && ShelfLoops()) {
            selected = count - 1; // (endless: the last game comes next, on the left)
            --lap;
            flipped = false;
        }
        if (dx > 0 && selected < count - 1) {
            ++selected;
            flipped = false;
        } else if (dx > 0 && ShelfLoops()) {
            selected = 0;
            ++lap;
            flipped = false;
        }
        // ZL and ZR: several at once (a page of a grid, a screenful of a list); X and Y: the next or previous first letter
        if (in.zl || in.zr) {
            const int page = nav == "grid" ? columns * 3 : nav == "vertical" ? 6 : 5;
            Jump(in.zr ? page : -page);
        }
        if (in.x || in.y) {
            const std::string act = styles.empty() ? std::string{in.x ? "options" : "flip"}
                                                   : (in.x ? CurStyle().key_x : CurStyle().key_y);
            return DoAction(act);
        }
        if (in.a) {
            return ChooseGame(games[selected]);
        }
    }
    // a way the games go no further: to the buttons drawn that way. Up and down only, unless the style has buttons at its sides:
    // held left or right, the games stay left and right
    const int fdx = !styles.empty() && CurStyle().focus_sides ? dx : 0;
    if ((fdx || dy) && selected == was_selected && lap == was_lap && slot_sel == was_slot) {
        FocusTowards(fdx, dy);
    }
    return {};
}

void App::Jump(int n, int letter) {
    const int count = static_cast<int>(games.size());
    if (count == 0) {
        return;
    }
    if (Arranged() && !slots.empty()) {
        // (a page of places, either way)
        const int pp = CurStyle().arrange_columns * CurStyle().arrange_rows;
        const int pages = static_cast<int>(slots.size()) / pp;
        const int page = std::clamp(slot_sel / pp + (n > 0 ? 1 : n < 0 ? -1 : 0), 0, pages - 1);
        slot_sel = page * pp + slot_sel % pp;
        if (slots[slot_sel] >= 0) {
            selected = slots[slot_sel];
        }
        return;
    }
    int to = selected;
    if (letter) {
        const auto first = [&](int k) {
            const std::string& t = games[k].title;
            return t.empty() ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(t[0])));
        };
        const char now = first(selected);
        for (int step = 1; step < count; ++step) {
            const int k = ((selected + letter * step) % count + count) % count;
            if (first(k) != now) {
                to = k;
                if (letter < 0) { // (to the first game of that letter)
                    while (first(((to - 1) % count + count) % count) == first(k) && ((to - 1 + count) % count) != selected) {
                        to = ((to - 1) % count + count) % count;
                    }
                }
                break;
            }
        }
    } else if (ShelfLoops()) {
        const int target = selected + lap * count + n;
        to = ((target % count) + count) % count;
        lap = (target - to) / count;
    } else {
        to = std::clamp(selected + n, 0, count - 1);
    }
    selected = to;
    flipped = false;
}

bool App::Focused(float cx, float cy) const {
    return focus_buttons && std::abs(cx - focus_cx) < 3.0f && std::abs(cy - focus_cy) < 3.0f;
}

namespace {
/// The best of `hits` from (x, y) towards (dx, dy): ahead of it that way, the nearest, straight ahead counting most.
template <typename Hits, typename Keep>
int Nearest(const Hits& hits, float x, float y, int dx, int dy, Keep keep) {
    int best = -1;
    float best_score = 1e30f;
    for (std::size_t k = 0; k < hits.size(); ++k) {
        if (!keep(hits[k])) {
            continue;
        }
        const float cx = (hits[k].x0 + hits[k].x1) / 2, cy = (hits[k].y0 + hits[k].y1) / 2;
        const float ahead = dx ? (cx - x) * dx : (cy - y) * dy;
        const float side = dx ? std::abs(cy - y) : std::abs(cx - x);
        if (ahead < 6.0f) {
            continue;
        }
        const float score = ahead + side * 2.2f;
        if (score < best_score) {
            best_score = score;
            best = static_cast<int>(k);
        }
    }
    return best;
}
} // namespace

bool App::FocusTowards(int dx, int dy) {
    // (from the selected game where it was drawn, else the middle of the screen)
    float x = 640.0f, y = 360.0f;
    const int chosen = Arranged() ? -1 : selected + lap * static_cast<int>(games.size());
    for (const Hit& h : hits) {
        if ((Arranged() && h.slot == slot_sel && h.slot >= 0) || (!Arranged() && h.place == chosen && h.action.empty())) {
            x = (h.x0 + h.x1) / 2, y = (h.y0 + h.y1) / 2;
        }
    }
    const int k = Nearest(hits, x, y, dx, dy, [](const Hit& h) { return !h.action.empty(); });
    if (k < 0) {
        return false;
    }
    focus_buttons = true;
    focus_action = hits[k].action;
    focus_cx = (hits[k].x0 + hits[k].x1) / 2, focus_cy = (hits[k].y0 + hits[k].y1) / 2;
    return true;
}

Request App::UpdateButtonFocus(const Input& in) {
    // (a button no longer drawn there: back to the games)
    const bool there = std::any_of(hits.begin(), hits.end(), [&](const Hit& h) {
        return !h.action.empty() && std::abs((h.x0 + h.x1) / 2 - focus_cx) < 3.0f && std::abs((h.y0 + h.y1) / 2 - focus_cy) < 3.0f;
    });
    if (!there && !hits.empty()) {
        focus_buttons = false;
        return {};
    }
    if (in.b) {
        focus_buttons = false;
        return {};
    }
    if (in.a) {
        for (const Hit& h : hits) {
            if (h.action == focus_action && std::abs((h.x0 + h.x1) / 2 - focus_cx) < 3.0f && std::abs((h.y0 + h.y1) / 2 - focus_cy) < 3.0f) {
                Pressed(h.x0, h.y0, h.x1, h.y1);
            }
        }
        return DoAction(focus_action);
    }
    const int dx = in.left ? -1 : in.right ? 1 : 0, dy = in.up ? -1 : in.down ? 1 : 0;
    if (!dx && !dy) {
        return {};
    }
    const int k = Nearest(hits, focus_cx, focus_cy, dx, dy, [](const Hit& h) { return !h.action.empty() || h.place >= 0 || h.slot >= 0; });
    if (k < 0) {
        return {};
    }
    if (hits[k].action.empty()) {
        focus_buttons = false; // (onto a game: it is selected)
        SelectHit(hits[k]);
    } else {
        focus_action = hits[k].action;
        focus_cx = (hits[k].x0 + hits[k].x1) / 2, focus_cy = (hits[k].y0 + hits[k].y1) / 2;
    }
    return {};
}

void App::SelectHit(const Hit& h) {
    const int count = static_cast<int>(games.size());
    if (modern_now) {
        modern_dock_focus = -1;
    }
    if (!modern_now && Arranged() && h.slot >= 0 && h.slot < static_cast<int>(slots.size())) {
        slot_sel = h.slot;
        if (slots[slot_sel] >= 0 && carry < 0) {
            selected = slots[slot_sel];
            position = static_cast<float>(selected);
        }
        return;
    }
    if (h.place < 0 || count == 0) {
        return;
    }
    // (a place round an endless shelf: its game, and the lap it is on)
    const int game = ((h.place % count) + count) % count;
    lap = (h.place - game) / count;
    selected = game;
    flipped = false;
}

bool App::AnswerAt(int x, int y, Input& as) {
    for (const AskHit& h : ask_hits) {
        if (x >= h.x0 && x < h.x1 && y >= h.y0 && y < h.y1) {
            as.a = h.key == 'a';
            as.x = h.key == 'x';
            as.y = h.key == 'y';
            as.b = h.key == 'b';
            Pressed(static_cast<float>(h.x0), static_cast<float>(h.y0), static_cast<float>(h.x1), static_cast<float>(h.y1));
            return true;
        }
    }
    return false;
}

float App::ModernMaxScroll() const {
    const int count = static_cast<int>(games.size());
    if (count <= 0) {
        return 0.0f;
    }
    if (modern_layout == 4) {
        return static_cast<float>(std::max(0, count - 10));
    }
    if (modern_layout == 0 || modern_layout == 1) {
        const int cols = ModernCols();
        const int vis = ModernRows();
        const int total_rows = (count + cols - 1) / cols;
        return static_cast<float>(std::max(0, total_rows - vis));
    }
    return static_cast<float>(std::max(0, count - 1));
}

float App::ModernTargetScroll() const {
    const int count = static_cast<int>(games.size());
    if (count <= 0) {
        return 0.0f;
    }
    const int sel = std::clamp(selected, 0, count - 1);
    if (modern_layout == 4) {
        return static_cast<float>(std::clamp(sel - 5, 0, std::max(0, count - 10)));
    }
    if (modern_layout == 0 || modern_layout == 1) {
        const int cols = ModernCols();
        const int vis = ModernRows();
        const int total_rows = (count + cols - 1) / cols;
        const int sel_row = sel / cols;
        return static_cast<float>(std::clamp(sel_row - vis / 2, 0, std::max(0, total_rows - vis)));
    }
    return static_cast<float>(sel);
}

void App::ResetModernScroll(bool snap) {
    touch_coast_active = false;
    touch_vel = 0.0f;
    modern_scroll_free = false;
    if (snap) {
        position = static_cast<float>(selected);
        modern_scroll = ModernTargetScroll();
    }
}

void App::UpdateModernScrollPhysics(float dt, bool pad_used) {
    if (pad_used) {
        touch_coast_active = false;
        touch_vel = 0.0f;
        modern_scroll_free = false;
    }
    const int count = static_cast<int>(games.size());
    if (count == 0) {
        modern_scroll = 0.0f;
        touch_coast_active = false;
        return;
    }
    if (modern_layout == 2 || modern_layout == 3) {
        const float max_p = static_cast<float>(count - 1);
        if (touch_was && touch_dragging && touch_axis == 1) {
            return;
        }
        if (touch_coast_active && !touch_coast_vertical) {
            position += touch_vel * dt;
            const bool oob = position < 0.0f || position > max_p;
            if (oob) {
                position = std::clamp(position, -0.38f, max_p + 0.38f);
                touch_vel *= std::exp(-22.0f * dt);
            } else {
                touch_vel *= std::exp(-4.0f * dt);
            }
            selected = std::clamp(static_cast<int>(std::lround(position)), 0, count - 1);
            flipped = false;
            if ((oob && std::fabs(touch_vel) < 1.2f) || (!oob && std::fabs(touch_vel) < 0.32f)) {
                touch_coast_active = false;
                touch_vel = 0.0f;
                selected = std::clamp(static_cast<int>(std::lround(position)), 0, count - 1);
            }
        } else {
            const float target = static_cast<float>(std::clamp(selected, 0, count - 1));
            position += (target - position) * std::min(1.0f, dt * 13.0f);
            if (std::fabs(target - position) < 0.002f) {
                position = target;
            }
        }
    } else {
        const float max_s = ModernMaxScroll();
        if (touch_was && touch_dragging && touch_axis == 2) {
            return;
        }
        if (touch_coast_active && touch_coast_vertical) {
            modern_scroll += touch_vel * dt;
            const bool oob = modern_scroll < 0.0f || modern_scroll > max_s;
            if (oob) {
                modern_scroll = std::clamp(modern_scroll, -0.38f, max_s + 0.38f);
                touch_vel *= std::exp(-22.0f * dt);
            } else {
                touch_vel *= std::exp(-3.8f * dt);
            }
            if ((oob && std::fabs(touch_vel) < 0.8f) || (!oob && std::fabs(touch_vel) < 0.15f)) {
                touch_coast_active = false;
                touch_vel = 0.0f;
            }
        } else if (modern_scroll_free) {
            const float clamped = std::clamp(modern_scroll, 0.0f, max_s);
            modern_scroll += (clamped - modern_scroll) * std::min(1.0f, dt * 16.0f);
            if (std::fabs(clamped - modern_scroll) < 0.002f) {
                modern_scroll = clamped;
            }
        } else {
            const float target_s = ModernTargetScroll();
            modern_scroll += (target_s - modern_scroll) * std::min(1.0f, dt * 12.0f);
            if (std::fabs(target_s - modern_scroll) < 0.002f) {
                modern_scroll = target_s;
            }
        }
    }
}

Request App::UpdateTouch(const Input& in) {
    if (modern_now) {
        if (in.touch) {
            const float dt = std::max(last_dt, 0.004f);
            if (!touch_was) {
                touch_x0 = touch_prev_x = touch_x = in.tx;
                touch_y0 = touch_prev_y = touch_y = in.ty;
                touch_time = 0.0f;
                touch_edge = 0.0f;
                touch_axis = 0;
                touch_dragging = false;
                touch_list_accum = 0.0f;
                if (mode == Mode::Shelf && ask == Ask::None && touch_coast_active) {
                    touch_coast_active = false;
                    touch_vel = 0.0f;
                    touch_caught = true;
                } else {
                    touch_caught = false;
                }
            }
            const int dx = in.tx - touch_prev_x;
            const int dy = in.ty - touch_prev_y;
            touch_prev_x = touch_x = in.tx;
            touch_prev_y = touch_y = in.ty;
            touch_time += last_dt;
            touch_was = true;
            if (ask != Ask::None) {
                return {};
            }
            const int mx = touch_x - touch_x0;
            const int my = touch_y - touch_y0;
            if (mode == Mode::Shelf) {
                const bool on_bar = (touch_y0 < 54 || touch_y0 > 666);
                if (!touch_dragging) {
                    const int thresh = on_bar ? 24 : 12;
                    if (std::max(std::abs(mx), std::abs(my)) > thresh) {
                        if (modern_layout == 2 || modern_layout == 3) {
                            if (std::abs(mx) >= std::abs(my) * 0.7f) {
                                touch_axis = 1;
                                touch_dragging = true;
                            }
                        } else {
                            if (std::abs(my) >= std::abs(mx) * 0.85f) {
                                touch_axis = 2;
                                touch_dragging = true;
                            } else {
                                touch_axis = 1;
                                touch_dragging = true;
                            }
                        }
                    }
                }
                if (touch_dragging && !games.empty()) {
                    if ((modern_layout == 2 || modern_layout == 3) && touch_axis == 1) {
                        const float step_px = (modern_layout == 3) ? 240.0f : 153.6f;
                        float delta = -static_cast<float>(dx) / step_px;
                        const float max_p = static_cast<float>(games.size() - 1);
                        if ((position < 0.0f && delta < 0.0f) || (position > max_p && delta > 0.0f)) {
                            delta *= 0.28f;
                        }
                        position = std::clamp(position + delta, -0.45f, max_p + 0.45f);
                        if (dx != 0) {
                            const float iv = std::clamp(delta / dt, -28.0f, 28.0f);
                            touch_vel = touch_vel * 0.50f + iv * 0.50f;
                        } else {
                            touch_vel *= std::exp(-18.0f * dt);
                        }
                        selected = std::clamp(static_cast<int>(std::lround(position)), 0, static_cast<int>(games.size()) - 1);
                        flipped = false;
                    } else if ((modern_layout == 0 || modern_layout == 1 || modern_layout == 4) && touch_axis == 2) {
                        modern_scroll_free = true;
                        const float row_px = (modern_layout == 0) ? 204.8f : (modern_layout == 1) ? 152.0f : 57.6f;
                        float delta = -static_cast<float>(dy) / row_px;
                        const float max_s = ModernMaxScroll();
                        if ((modern_scroll < 0.0f && delta < 0.0f) || (modern_scroll > max_s && delta > 0.0f)) {
                            delta *= 0.28f;
                        }
                        modern_scroll = std::clamp(modern_scroll + delta, -0.45f, max_s + 0.45f);
                        if (dy != 0) {
                            const float iv = std::clamp(delta / dt, -32.0f, 32.0f);
                            touch_vel = touch_vel * 0.50f + iv * 0.50f;
                        } else {
                            touch_vel *= std::exp(-18.0f * dt);
                        }
                    }
                }
                return {};
            }
            // Non-shelf modern screens (Settings, Sheet, Styles, lists, LogViewer)
            if (!touch_dragging && std::max(std::abs(mx), std::abs(my)) > 14) {
                touch_axis = (std::abs(my) >= std::abs(mx)) ? 2 : 1;
                touch_dragging = true;
            }
            if (touch_dragging && touch_axis == 2) {
                touch_list_accum += static_cast<float>(dy);
                while (touch_list_accum >= 42.0f) {
                    touch_list_accum -= 42.0f;
                    Input step;
                    step.up = true;
                    Update(step, 0.0f);
                }
                while (touch_list_accum <= -42.0f) {
                    touch_list_accum += 42.0f;
                    Input step;
                    step.down = true;
                    Update(step, 0.0f);
                }
            }
            return {};
        }
        if (!touch_was) {
            return {};
        }
        touch_was = false;
        const int mx = touch_x - touch_x0;
        const int my = touch_y - touch_y0;
        if (ask != Ask::None) {
            if (std::abs(mx) < 24 && std::abs(my) < 24) {
                Input as;
                return AnswerAt(touch_x, touch_y, as) ? Update(as, 0.0f) : Request{};
            }
            return {};
        }
        if (mode == Mode::Shelf) {
            if (touch_dragging) {
                touch_dragging = false;
                if (modern_layout == 2 || modern_layout == 3) {
                    if (touch_axis == 1 && !games.empty()) {
                        const float max_p = static_cast<float>(games.size() - 1);
                        if (std::fabs(touch_vel) > 0.60f && position >= 0.0f && position <= max_p) {
                            touch_coast_active = true;
                            touch_coast_vertical = false;
                        } else {
                            selected = std::clamp(static_cast<int>(std::lround(position)), 0, static_cast<int>(games.size()) - 1);
                            touch_vel = 0.0f;
                        }
                    }
                } else {
                    if (touch_axis == 2) {
                        const float max_s = ModernMaxScroll();
                        if (std::fabs(touch_vel) > 0.35f && modern_scroll >= 0.0f && modern_scroll <= max_s) {
                            touch_coast_active = true;
                            touch_coast_vertical = true;
                        } else {
                            touch_vel = 0.0f;
                        }
                    } else if (touch_axis == 1 && std::abs(mx) > 72 && std::abs(mx) > std::abs(my) * 1.4f) {
                        StepView(mx > 0 ? -1 : 1);
                    }
                }
                return {};
            }
            if (touch_caught) {
                touch_caught = false;
                return {};
            }
            const Hit* under = nullptr;
            for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
                if (touch_x >= it->x0 && touch_x <= it->x1 && touch_y >= it->y0 && touch_y <= it->y1) {
                    under = &*it;
                    break;
                }
            }
            if (!under) {
                return {};
            }
            Pressed(under->x0, under->y0, under->x1, under->y1);
            if (!under->action.empty()) {
                return DoAction(under->action);
            }
            if (under->place >= 0 && !games.empty()) {
                const int target_idx = std::clamp(under->place, 0, static_cast<int>(games.size()) - 1);
                if (target_idx == selected) {
                    return ChooseGame(games[selected]);
                }
                SelectHit(*under);
                return {};
            }
            return {};
        }
        // Non-shelf modern screen release
        if (touch_dragging) {
            touch_dragging = false;
            if (touch_axis == 1 && std::abs(mx) > 64 && std::abs(mx) > std::abs(my) * 1.3f) {
                if (mode == Mode::Settings || mode == Mode::Sheet || mode == Mode::Styles) {
                    Input sw;
                    sw.l = mx > 0;
                    sw.r = mx < 0;
                    return Update(sw, 0.0f);
                }
            }
            return {};
        }
        // Tap on non-shelf screen: check category tabs & action hits first, then row hits.
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            if (!it->action.empty() && touch_x >= it->x0 && touch_x <= it->x1 && touch_y >= it->y0 && touch_y <= it->y1) {
                if (mode == Mode::Settings || mode == Mode::Sheet) {
                    if (it->action == "cat_prev") {
                        if (mode == Mode::Settings) StepSettingsCat(-1); else StepSheetCat(-1);
                        return {};
                    }
                    if (it->action == "cat_next") {
                        if (mode == Mode::Settings) StepSettingsCat(1); else StepSheetCat(1);
                        return {};
                    }
                    if (it->action.rfind("cat:", 0) == 0) {
                        const int idx = std::atoi(it->action.c_str() + 4);
                        const std::vector<int> cats = (mode == Mode::Settings) ? SettingsCats() : SheetCats();
                        if (idx >= 0 && idx < static_cast<int>(cats.size())) {
                            if (mode == Mode::Settings) {
                                settings_cat = cats[idx];
                                settings_cursor = 0;
                            } else {
                                sheet_cat = cats[idx];
                                sheet_cursor = 0;
                            }
                            Sound::Effect("move");
                        }
                        return {};
                    }
                }
                Pressed(it->x0, it->y0, it->x1, it->y1);
                return DoAction(it->action);
            }
        }
        if (row_lists_active == 1 && !row_hits.empty()) {
            for (const RowHit& r : row_hits) {
                if (touch_x >= r.x0 && touch_x < r.x1 && touch_y >= r.y0 && touch_y < r.y1) {
                    const int steps = r.index - r.cursor;
                    for (int k = 0; k < std::abs(steps); ++k) {
                        Input step;
                        step.down = steps > 0;
                        step.up = steps < 0;
                        Update(step, 0.0f);
                    }
                    Input as;
                    as.a = true;
                    return Update(as, 0.0f);
                }
            }
        }
        return {};
    }
    // a finger: a tap is a click where it touched; a slide from side to side moves the games, up and down a list or a grid
    if (in.touch) {
        if (!touch_was) {
            touch_x0 = in.tx, touch_y0 = in.ty;
            touch_time = 0.0f;
            touch_edge = 0.0f;
        }
        touch_x = in.tx, touch_y = in.ty;
        touch_time += last_dt;
        touch_was = true;
        if (mode == Mode::Shelf && ask == Ask::None && Arranged() && !slots.empty()) {
            const auto under = [&](int x, int y) -> const Hit* {
                for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
                    if (it->slot >= 0 && x >= it->x0 && x <= it->x1 && y >= it->y0 && y <= it->y1) {
                        return &*it;
                    }
                }
                return nullptr;
            };
            if (!touch_carry && carry < 0 && touch_time > 0.5f && std::abs(touch_x - touch_x0) < 24 && std::abs(touch_y - touch_y0) < 24) {
                // held half a second on a game, without moving: picked up
                if (const Hit* h = under(touch_x0, touch_y0); h && h->slot < static_cast<int>(slots.size()) && slots[h->slot] >= 0) {
                    slot_sel = h->slot;
                    selected = slots[slot_sel];
                    carry = slot_sel;
                    touch_carry = true;
                    Pressed(h->x0, h->y0, h->x1, h->y1);
                }
            }
            if (touch_carry) {
                // the place under the finger is where it would go; held at a side of the screen, the page turns
                if (const Hit* h = under(touch_x, touch_y); h && h->slot < static_cast<int>(slots.size())) {
                    slot_sel = h->slot;
                }
                const int side = touch_x < 48 ? -1 : touch_x > 1280 - 48 ? 1 : 0;
                touch_edge = side ? touch_edge + last_dt : 0.0f;
                if (side && touch_edge > 0.7f) {
                    touch_edge = 0.0f;
                    Jump(side);
                }
            }
        }
        return {};
    }
    if (!touch_was) {
        return {};
    }
    touch_was = false;
    if (touch_carry) {
        // let go: put down where it is (on a folder: in it), as A does
        touch_carry = false;
        if (carry >= 0 && Arranged()) {
            Input drop;
            drop.a = true;
            return UpdateArranged(drop);
        }
        return {};
    }
    const int mx = touch_x - touch_x0, my = touch_y - touch_y0;
    if (std::abs(mx) < 24 && std::abs(my) < 24) {
        if (ask != Ask::None) {
            // (a question: a tap answers on its buttons only)
            Input as;
            return AnswerAt(touch_x, touch_y, as) ? Update(as, 0.0f) : Request{};
        }
        if (mode == Mode::Zoom) {
            return ZoomAt(touch_x, touch_y);
        }
        if (mode != Mode::Shelf) {
            Input tap;
            tap.a = true;
            return Update(tap, 0.0f);
        }
        pointer_x = touch_x, pointer_y = touch_y;
        Input click;
        click.click = true;
        focus_buttons = false;
        const bool was = pointer_on;
        pointer_on = true;
        Request r = UpdatePointer(click);
        pointer_on = was;
        return r;
    }
    const std::string nav = styles.empty() ? std::string{"line"} : CurStyle().navigation;
    if (mode != Mode::Shelf || nav == "vertical" || nav == "grid" || Arranged()) {
        Input step;
        if (std::abs(my) > std::abs(mx)) {
            step.up = my > 0, step.down = my < 0; // (the finger pulls the list)
        } else {
            step.left = mx > 0, step.right = mx < 0;
        }
        const int n = std::max(1, std::abs(std::abs(my) > std::abs(mx) ? my : mx) / 90);
        for (int k = 0; k < n; ++k) {
            if (mode == Mode::Shelf && Arranged() && !step.up && !step.down) {
                Jump(step.right ? 1 : -1); // (a page of an arranged style)
                break;
            }
            Update(step, 0.0f);
        }
        return {};
    }
    Jump(-mx / 110); // (the shelf follows the finger)
    return {};
}

void App::OpenDump() {
    Extract::CardFacts facts;
    std::string error;
    if (!Extract::CardLook(facts, error)) {
        PutQuestion(Ask::Told, "Cannot back up game card", "Could not read game card: " + error + ".", "OK", "Back", true);
        return;
    }
    // its game's name, when the console's keys can read it (the largest game of a card that has several)
    const bool keys = Exists(kKeys);
    std::string name;
    unpack_want = 0;
    unpack_games = 1;
    if (keys) {
        std::vector<Extract::Title> found;
        if (Extract::Games(Extract::kCard, OnCard(kKeys), found, error) && !found.empty()) {
            const Extract::Title* most = &found[0];
            for (const Extract::Title& t : found) {
                most = t.size > most->size ? &t : most;
            }
            name = most->name;
            unpack_games = static_cast<int>(found.size());
            unpack_want = most->title;
        }
    }
    unpacking = Game{};
    unpacking.title = name.empty() ? "Game card" : name;
    unpacking.form = Game::Form::Nsp;
    unpacking.size = facts.size;
    const std::uint64_t free = Extract::FreeSpace(OnCard("/"));
    PutQuestion(Ask::Dump, "Back up game card?",
                "The card is only read: nothing is written to it. Card size: " + HumanSize(facts.size) + " (" + HumanSize(free) + " free on SD). Save to " + games_folder +
                    " as an .xci file" +
                    (keys ? std::string{" or extract directly to a LayeredFS folder"} +
                                (unpack_games > 1 ? " (largest of " + std::to_string(unpack_games) + " titles)." : ".")
                          : std::string{" (place keys at "} + kKeys + " to extract directly).") +
                    " Keep it for yourself: a backup is only for the console that owns the card.",
                "XCI file", "Back");
    if (keys) {
        ask_x = "LayeredFS folder";
    }
}

void App::BeginDump(bool layered) {
    const std::string name = FolderNameFor(unpacking.title, "Game card");
    std::string into = games_folder + "/" + name + (layered ? "" : ".xci");
    if (Exists(into)) {
        into = games_folder + "/" + name + " [" + std::to_string(static_cast<long long>(time * 1000)) + "]" + (layered ? "" : ".xci");
    }
    if (!CardTakesName(into)) { // (a name the card refuses: a plain one, which it takes)
        into = games_folder + "/Game card [" + std::to_string(static_cast<long long>(time * 1000)) + "]" + (layered ? "" : ".xci");
    }
    const std::uint64_t need = unpacking.size + (64ull << 20);
    const std::uint64_t free = Extract::FreeSpace(OnCard("/"));
    if (free && free < need) {
        Extract::CardDone();
        PutQuestion(Ask::Told, "Not enough space on SD card",
                    "Backup requires about " + HumanSize(unpacking.size) + " free (" + HumanSize(free) + " available).", "OK", "Back", true);
        return;
    }
    unpack_into = into;
    std::string error;
    const bool ok = layered ? Extract::StartNsp(Extract::kCard, std::string{}, OnCard(kKeys), OnCard(into), unpack_want, error)
                            : Extract::StartXci(OnCard(into), error);
    if (!ok) {
        Extract::CardDone();
        Notice("Could not back up game card: " + error, true);
        return;
    }
    dumping = true;
    dump_xci = !layered;
    Platform::KeepAwake(true);
    unpack_since = time;
    mode = Mode::Unpack;
}

// ---------------------------------------------------------------------------------------------
// Starting a game

// An NSP of a Switch game's, or a game card's dump (not a 32-bit game's): the game loader can run it in place, with its update NSP
// beside it, through the Switch 2's own code for Switch games (/nx2-flow/compat/, the console's keys). A dump only once it is known
// which game it holds (CardGames, with the keys).
static bool NspByLoader(const Game& game) {
    return game.form == Game::Form::Nsp && game.kind == 1 && (!game.card_dump || game.title_id);
}
// An unpacked game (a folder with exefs/main and romfs.bin, not a 32-bit game's): the game loader reads its files where they are.
static bool FolderByLoader(const Game& game) {
    return game.form == Game::Form::Folder && game.loader_folder && game.kind != 4;
}
// The same game's file listed with its folder that the game loader runs: its NUP file, else its NSP.
static const Game* LoaderDup(const Game& game) {
    if (const Game* nup = NupDup(game)) {
        return nup;
    }
    for (const Game& d : game.dups) {
        if (NspByLoader(d)) {
            return &d;
        }
    }
    return nullptr;
}
// Whether the game loader can start a game: a NUP file, an NSP it reads, an unpacked folder, or a folder with one of those.
static bool ByLoader(const Game& game) {
    // (a 32-bit game never, whatever file of it sits beside it: the game loader runs 64-bit code only, and refuses it)
    if (game.kind == 4) {
        return false;
    }
    return game.form == Game::Form::Nup || LoaderDup(game) || NspByLoader(game) || FolderByLoader(game);
}
static const char* const kCompatFiles[] = {"/nx2-flow/compat/compat0.nso.zst", "/nx2-flow/compat/compat1.nso.zst", "/nx2-flow/compat/compat2.nso.zst"};

// The overlay's risk in a game that maps its memory as it goes (a Switch 2 game's): told by the game's last log, the memory that
// was free when it mapped more, and whether it was ever refused some.
static std::string OverlayRisk(const Game& game) {
    std::FILE* f = std::fopen(OnCard(game.Folder() + "/log.txt").c_str(), "rb");
    if (!f) {
        return "Risk not known yet: this game has no log. Start it once without the overlay, and this message compares the memory it "
               "had to spare.";
    }
    long least_kb = -1, refused = 0;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        if (!std::strstr(line, "MapPhysicalMemory")) {
            continue;
        }
        if (std::strstr(line, "(REFUSED)")) {
            refused++;
        }
        if (const char* at = std::strstr(line, "the process has ")) {
            const long kb = std::strtol(at + 16, nullptr, 10);
            if (least_kb < 0 || kb < least_kb) {
                least_kb = kb;
            }
        }
    }
    std::fclose(f);
    const std::string need = std::to_string(kOverlayMb) + " MB";
    if (refused) {
        return "HIGH RISK: in its last run this game asked for more memory than there was (" + std::to_string(refused) +
               (refused == 1 ? " refusal" : "+ refusals") + "). The overlay's " + need +
               " come out of that same memory: the game may stutter more or close with an error.";
    }
    if (least_kb < 0) {
        return "Risk not known: the game's last log has no memory figures. The overlay takes " + need + " of the game's memory.";
    }
    const long mb = least_kb / 1024;
    if (mb < 4 * kOverlayMb) {
        return "HIGH RISK: in its last run this game had only about " + std::to_string(mb) + " MB to spare; the overlay takes " + need + ".";
    }
    if (mb < 256) {
        return "Some risk: in its last run this game had about " + std::to_string(mb) + " MB to spare; the overlay takes " + need + ".";
    }
    return "Low risk: in its last run this game had at least about " + std::to_string(mb) + " MB to spare; the overlay takes " + need + ".";
}
// (the same, read once a game: the sheet's rows are made at every frame)
static std::string OverlayRiskSeen(const Game& game) {
    static std::string folder, said;
    if (folder != game.Folder()) {
        folder = game.Folder(), said = OverlayRisk(game);
    }
    return said;
}

bool App::StartsLayered(const Game& game) const {
    if (game.form == Game::Form::Plugin) {
        return false; // (its own program starts it)
    }
#ifdef NX2FLOW_SWITCH1
    // (the Switch 1's menu: the game loader, which runs 64-bit games only. A 32-bit game is unpacked on the card and started in place of
    // an installed title through Atmosphère's contents folder, its own main.npdm making the process 32-bit: lfs_run.c)
    return game.kind == 4 && !game.Remote();
#endif
    if (game.Remote()) {
        return false; // (a file of a USB drive or a PC: read where it is)
    }
    if (!ByLoader(game)) {
        return true;
    }
    if (game.OnUsb() && !SourceLayered(game.net_host.empty() ? 1 : 2)) {
        return false; // (this card's kaiHEN reads games from the SD card only)
    }
    const std::string said = game.id.empty() ? std::string{} : Value(ReadSettings(game.Folder() + "/game.cfg"), "start");
    return said.empty() ? DefaultLayered(game) : said == "layered";
}

// How a game starts when its options don't say: with the game loader, unless Settings say otherwise. (A 32-bit Switch game only has LayeredFS: ByLoader.)
bool App::DefaultLayered(const Game& game) const {
    return IsSwitch1(game) ? start1_layered : start_layered;
}

// The console's modules for Switch games, which the game loader needs for one. Not on the card: taken out of this program's own
// memory when the menu was opened over a Switch game (the only place the console puts them), else how to do it is said.
bool App::CompatReady(const Game&) {
#ifdef NX2FLOW_SWITCH1
    // (on a Switch 1 a Switch game runs on its own SDK, this console's: the game loader there takes none of the Switch 2's modules)
    return true;
#endif
    if (std::all_of(std::begin(kCompatFiles), std::end(kCompatFiles), [](const char* file) { return Exists(file); })) {
        return true;
    }
    if (ClassifyHost(host) == HostKind::Switch1Title) {
        std::string error;
        if (CompatExtract::Start(error)) {
            compat_running = true;
            busy = "Getting the Switch modules ready...";
            return false;
        }
        PutQuestion(Ask::NoCompat, "Switch modules not found",
                    "The game loader runs Switch games with three modules of your own console. They couldn't be taken out: " + error + ".",
                    "", "Back", true);
    } else {
        PutQuestion(Ask::NoCompat, "Switch modules needed (only once)",
                    "The game loader runs Switch games with three modules of your own console, which it only loads with a SWITCH game. "
                    "Now nx2-flow is open over a Switch 2 game. Close it (HOME, X), start any Switch game holding R, open nx2-flow there and start "
                    "this game again: nx2-flow takes the modules out and keeps them on the card. nx2-compat-extract.nro, run the same way, "
                    "does it too.",
                    "", "Back", true);
    }
    if (lfs.usable) {
        ask_x = "Use LayeredFS";
    }
    return false;
}

Request App::StartGame(Game& game) {
    if (game.form == Game::Form::Group) {
        const std::string root = CardRoot();
        if (game.path.rfind("dir:", 0) == 0 && !root.empty() && game.path.size() > root.size() + 5) {
            open_group = game.path.substr(4 + root.size() + 1); // (a folder of the card's: its path under the view's)
        } else {
            open_group = game.title; // (a folder: opened)
        }
        BuildView();
        return {};
    }
    if (game.form == Game::Form::Homebrew) {
        Finish();
        return {Request::Kind::Homebrew, game.path, {}};
    }
    if (game.form == Game::Form::Plugin) {
        // (a plugin's game: its program started, the game named in the arguments its plugin gives it)
        const Plugins::Plugin* p = Plugins::Find(plugins, game.plugin);
        if (!p || !p->error.empty() || !Exists(game.launcher)) {
            Notice(p && !p->error.empty() ? p->error : "Its program isn't on the SD card: " + game.launcher, true);
            return {};
        }
        std::string why;
        const std::string options = Plugins::WriteOptions(*p, game, ReadSettings(game.Folder() + "/game.cfg"), why);
        if (!why.empty()) {
            Notice(why, true);
            return {};
        }
        Finish();
        const std::string args = Plugins::Arguments(*p, game, self_nro.empty() ? OnCard(kMenuNro) : self_nro) + options;
        return {Request::Kind::Homebrew, game.launcher, {}, args.empty() ? std::string{} : " " + args, true};
    }
    if (game.form == Game::Form::Installed) {
        // (a title installed on the console: started as itself, with its mods laid over it. Never in place of another title)
        layered_start = LayeredFor(game);
        if (!lfs.usable && !layered_start.mods.empty()) {
            Notice("LayeredFS unavailable (" + lfs.why + "): starting without mods", true);
            layered_start.mods.clear();
        }
        prestart_passed = false;
        layered_pending = true;
        busy = "Starting...";
        return {};
    }
    if (!game.error.empty()) {
        Notice("Cannot start game: " + game.error, true);
        return {};
    }
    if ((!StartsLayered(game) || !lfs.usable) && AskBeforeLoader(game)) {
        return {};
    }
    if (game.form == Game::Form::Folder) {
        // a game folder with its NUP or NSP file still here: the game loader runs that file where LayeredFS isn't to be used
        if (const Game* nup = LoaderDup(game); nup && (!StartsLayered(game) || !lfs.usable)) {
            Game copy = *nup;
            return StartGame(copy);
        }
        // the same game's file besides the folder: deleted to keep room, if the user says so (asked until it is kept)
        if (lfs.usable && !game.dups.empty() && Value(ReadSettings(game.Folder() + "/game.cfg"), "keep_file") != "on") {
            std::uint64_t size = 0;
            std::string names;
            for (const Game& d : game.dups) {
                size += d.size;
                names += (names.empty() ? "" : ", ") + d.path + (d.update.empty() ? "" : " (+ " + d.update + ")");
            }
            PutQuestion(Ask::DeleteDups, "Delete duplicate archive?",
                        "Unpacked files already exist in " + game.path + "/. Delete " + names + " (" + HumanSize(size) +
                            ") to free space? Saves and settings are kept, and the game loader can still start the unpacked folder.",
                        "Delete and start", "Back");
            ask_x = "Keep and start";
            return {};
        }
    }
    if (StartsLayered(game)) {
        if (!lfs.usable) {
            if (game.form != Game::Form::Nup && !NspByLoader(game) && !FolderByLoader(game)) {
#ifdef NX2FLOW_SWITCH1
                PutQuestion(Ask::Told, "Atmosphère required",
                            "This is a 32-bit game, which the game loader can't run: it starts in place of an installed title through "
                            "Atmosphère's contents folder. " + lfs.why, "OK", "Back", true);
#else
                PutQuestion(Ask::Told, "LayeredFS required",
                            "This game requires kaiHEN LayeredFS (kaiHEN 20261128.1 or later). " + lfs.why, "OK", "Back",
                            true);
#endif
                return {};
            }
            Notice("LayeredFS unavailable; starting with game loader");
        } else if (game.form == Game::Form::Folder) {
            Launch(game);
            return {};
        } else {
            AskUnpack(game);
            return {};
        }
    }
    // the game loader, as before
    if (!Exists(kGameNro)) {
        Notice(std::string{"Game loader missing: "} + kGameNro, true);
        return {};
    }
    if (game.Remote() && usb_scanning) {
        Notice(game.net_host.empty() ? "The USB drive is still being read: try again in a moment"
                                     : "The PC's games are still being read: try again in a moment", true);
        return {};
    }
    if (game.form == Game::Form::Nsp) {  // (a Switch game's NSP, read in place: the console's keys and the compat code needed)
        if (!Exists(kKeys)) {
            Notice(std::string{"Keys missing: "} + kKeys + " (the game loader opens the file with them)", true);
            return {};
        }
        if (!CompatReady(game)) {
            return {};
        }
        Finish();
        return BuildLaunchRequest(game);
    }
    if (game.form == Game::Form::Folder) {  // (an unpacked game, its files read in place; a Switch game's needs the compat code)
        if (game.OnUsb() && usb_scanning) {
            Notice(game.net_host.empty() ? "The USB drive is still being read: try again in a moment"
                                         : "The PC's games are still being read: try again in a moment", true);
            return {};
        }
        if ((game.title_id >> 56) == 0x01 && !CompatReady(game)) {
            return {};
        }
        Finish();
        return BuildLaunchRequest(game);
    }
    if (game.Remote()) {
        Finish();
        return BuildLaunchRequest(game);
    }
    const Nup::HealthReport report = Nup::CheckHealth(NupPartsOf(game));
    Request req = BuildLaunchRequest(game);
    // (Asked only for a file that looks broken. What the check merely warns of, a large packed file or parts of
    // unequal sizes, the loader reads as any other: those are said on the "Check file" screen, not at every start.)
    if (report.status != Nup::HealthStatus::Error) {
        Finish();
        return req;
    }
    pending_launch = std::move(req);
    const std::string title = report.status == Nup::HealthStatus::Error ? "Incomplete NUP archive" : report.summary;
    std::string body = !report.issues.empty() ? report.issues.front() : report.summary;
    if (!report.advice.empty()) {
        body += " " + report.advice;
    }
    PutQuestion(Ask::LaunchWarning, title, body, "Launch anyway", "Back", true);
    return {};
}

bool App::AskBeforeLoader(const Game& game) {
    if (!ByLoader(game) || game.id.empty()) {
        return false; // (a 32-bit game: LayeredFS only, said further on)
    }
    const Settings cfg = ReadSettings(game.Folder() + "/game.cfg");
#ifndef NX2FLOW_SWITCH1
    // A Switch 2 game runs as the title the homebrew menu was opened over: over a Switch title it has that one's memory. Not asked of a
    // game whose own options say the game loader.
    if (!IsSwitch1(game) && HostNeedsWarning(host) && Value(cfg, "start") != "loader" && host_answered != game.id) {
        const bool other_way = lfs.usable && !game.Remote();
        PutQuestion(Ask::HostSure, "Open nx2-flow over a Switch 2 game",
                    "The game loader runs a Switch 2 game with the memory of the title the homebrew menu was opened over, and this one "
                    "doesn't have enough for many of them. Best: close it, and hold R while you start a Switch 2 game." +
                        std::string{other_way ? " Or start this game through LayeredFS, from now on." : ""},
                    "Start anyway", "Back", true);
        if (other_way) {
            ask_x = "Use LayeredFS";
        }
        return true;
    }
#endif
    // The two ways keep their saves apart: a game played through LayeredFS would seem to have lost its own here.
    const std::string slot = Value(cfg, "save").empty() ? std::string{"default"} : Value(cfg, "save");
    if (saves_answered == game.id || TreeSize(SlotFolder(game, slot)) > 0) {
        return false;
    }
    const std::vector<LayeredSave> saves = LayeredSaves(game, slot);
    if (saves.empty()) {
        return false;
    }
    taking = saves.front();
    PutQuestion(Ask::OldSaves, "Bring your LayeredFS save?",
                "You played this game through LayeredFS, which keeps its saves apart from the game loader's. Copy " +
                    std::string{saves.size() > 1 ? "the newest one, " : "the one of "} + taking.name +
                    (saves.size() > 1 ? "'s (the others are in its options > Saved data)" : "") + ", and go on from there? The original is kept.",
                "Copy and start", "Back");
    ask_x = "Start without it";
    return true;
}

Platform::LayeredStart App::LayeredFor(const Game& game) const {
    const Settings cfg = ReadSettings(game.Folder() + "/game.cfg");
    Platform::LayeredStart s;
    s.home = OnCard(game.path);
    s.data = OnCard(game.Folder());
    s.saves = OnCard(LayeredSlotFolder(game, Value(cfg, "save")));
    if (Value(cfg, "mods") != "off") {
        const std::string set = Value(cfg, "modset");
        s.mods = OnCard(game.Folder() + (set.empty() ? "/mods" : "/modsets/" + set));
        // (mods checked one by one: those, each a folder of modsets/, in the order game.cfg has them; a later one's file is the one
        // used when two have it. lfs_run.c takes them with a newline between them)
        const std::vector<std::string> checked = mods_checked(Value(cfg, "modson"));
        if (!checked.empty()) {
            std::string all;
            const std::vector<std::string> there = ModSets(game);
            for (const std::string& name : checked) {
                if (std::find(there.begin(), there.end(), name) != there.end()) {
                    all += (all.empty() ? "" : "\n") + OnCard(game.Folder() + "/modsets/" + name);
                }
            }
            if (!all.empty()) {
                s.mods = all;
            }
        }
    }
    s.name = game.title;
    s.title = game.title_id;
    s.kind = game.kind ? game.kind : 1;
    s.aspace = game.aspace;
    s.save = game.save_size;
    s.journal = game.journal_size;
    const std::string donor = Value(cfg, "donor");
    s.mode = donor == "current" ? 1 : donor == "random" ? 2 : donor.size() == 16 ? 3 : 0;
    s.chosen = s.mode == 3 ? std::strtoull(donor.c_str(), nullptr, 16) : 0;
    s.self = Value(cfg, "self") != "off";
    const std::string whole = Value(cfg, "whole");
    s.whole = whole.empty() ? whole_romfs : whole == "on";
    // (in place of itself: the console's saves, unless a slot was chosen for that; game.cfg's selfsave, the slot's name)
    if (const std::string self_save = Value(cfg, "selfsave"); !self_save.empty()) {
        s.self_saves = OnCard(LayeredSlotFolder(game, self_save));
    }
    s.card_save = CardSave(game);
    s.ngc = Value(cfg, "ngc") != "off";
    s.standin = standin_on(Value(cfg, "standin"), s.kind);  // (the game's options: Service stand-in)
    s.sdsaves = s.standin && Value(cfg, "sdsaves") != "off";  // (Saves on the card: done by the stand-in)
    // (a 32-bit game's overlay: the 32-bit module, on unless the game's options say off; 40 and 120 fps it hasn't: 30 and 60)
    s.overlay = s.kind == 4 && Value(cfg, "overlay") != "off";
    const std::string fr = Value(cfg, "framerate");
    s.ovl_limit = fr == "unlocked" ? 1 : fr == "30" || fr == "40" ? 30 : fr == "60" || fr == "120" ? 60 : 0;
    s.ovl_boost = Value(cfg, "boost") == "always";
    s.ovl_counter = Value(cfg, "fps") == "on";
    s.ovl_keys = CombosText(overlay_combos);
    s.console_mode = Value(cfg, "mode") == "handheld" ? 1 : Value(cfg, "mode") == "docked" ? 2 : 0;
    s.noaoc = Value(cfg, "aoc") == "off";  // (game.cfg's aoc=off: the title's add-on content, as before, not the game folder's aoc/)
    s.gpu_mb = static_cast<unsigned>(GpuForced(Value(cfg, "gpu")));  // (the game's options: Graphics memory)
    s.usb_image = game.usb_image, s.usb_code = game.usb_code;
    s.net_host = game.net_host;
    if (game.form == Game::Form::Installed) {
        s.installed = true;
        s.home = s.data; // (nothing of a game's code or files is used)
        s.mode = 3, s.chosen = game.title_id, s.self = true;
        s.whole = false, s.standin = false, s.sdsaves = false, s.gpu_mb = 0, s.overlay = false;
        s.usb_image.clear(), s.usb_code.clear(), s.net_host.clear();
    }
#ifdef NX2FLOW_SWITCH1
    // (Atmosphère: the game's own main.npdm and RomFS image as they are; kaiHEN's whole-RomFS mark, name filter and stand-in module
    // aren't Atmosphère's; a 32-bit game's stand-in is the 32-bit module of a prepared game, which serves its saves from the card)
    s.whole = false, s.ngc = false, s.gpu_mb = 0;
    if (s.kind != 4) s.standin = false, s.sdsaves = false;
#endif
    return s;
}

std::uint64_t App::CardSave(const Game& game) const {
    std::uint64_t most = 0;
    std::vector<std::string> slots{"default"};
    const std::vector<std::string> more = SlotNames(game);
    slots.insert(slots.end(), more.begin(), more.end());
    for (const std::string& slot : slots) {
        const std::string folder = LayeredSlotFolder(game, slot);
        for (const std::string& user : ListFolders(folder)) {
            if (user.size() == 32) { // (a user's folder)
                most = std::max(most, TreeSize(folder + "/" + user));
            }
        }
    }
    if (!game.Nx2Layered()) {
        // (the game loader's saves of it, one for all users: the same game's files)
        std::vector<std::string> loader{"default"};
        const std::vector<std::string> named = SaveSlots(game);
        loader.insert(loader.end(), named.begin(), named.end());
        for (const std::string& slot : loader) {
            most = std::max(most, TreeSize(SlotFolder(game, slot)));
        }
    }
    return most;
}

bool App::AskUsbSpeed(const Game& game) {
    const bool switch2 = IsSwitch2(game);
    const int level = UsbSpeedLevel(usb_speed.row, switch2);
    if (level == 0) {
        return false;
    }
    const std::string link = UsbLinkName(usb_speed.packet);
    const std::string read = "This USB drive read at " + SpeedText(usb_speed.row) + (link.empty() ? "" : " (a " + link + " link)") + ". ";
    usb_ask_path = game.path;
    usb_ask_prestart = prestart_passed;
    if (level == 3) {
        PutQuestion(Ask::UsbSpeed, "This USB drive is too slow for games",
                    read + "Under " + SpeedText(kUsbTooSlow) + " a game takes minutes at every loading screen, its sound and video "
                           "stop, and it may freeze or close with an error" +
                        (switch2 ? ", a Switch 2 game most of all" : "") +
                        ". Use a faster drive (a USB 3 one, if the port takes it) or keep the game on the SD card.",
                    "", "Back", true);
        ask_x = "Start it all the same";
    } else if (switch2 && level == 2) {
        PutQuestion(Ask::UsbSpeed, "A Switch 2 game from a slow USB drive",
                    read + "Switch 2 games are made for storage that reads hundreds of MB/s (the console's own, a microSD Express "
                           "card): from this drive expect long loading screens and pauses, and the game may freeze or close with "
                           "an error. Games of the first Switch are the ones advised from a USB drive. Start it all the same?",
                    "Start it", "Back", true);
    } else if (switch2) {
        PutQuestion(Ask::UsbSpeed, "A Switch 2 game from a USB drive",
                    read + "That is less than the storage Switch 2 games are made for: its loading screens may take longer, and it "
                           "may pause now and then. Start it?",
                    "Start it", "Back");
    } else {
        PutQuestion(Ask::UsbSpeed, "This USB drive is slow",
                    read + "Games of the first Switch load as from their own card from " + SpeedText(kUsbSwitch1Fine) +
                        " on: from this drive loading takes longer, and video or music may pause. Start it?",
                    "Start it", "Back");
    }
    return true;
}

bool App::AskPcSpeed(const Game& game) {
    const bool switch2 = IsSwitch2(game);
    const int level = UsbSpeedLevel(usb_speed.row, switch2);
    if (level == 0 && !pc_wifi) {
        return false;
    }
    const std::string how = pc_wifi ? " over Wi-Fi" : " over the cable";
    const std::string read = usb_speed.row > 0 ? "The PC served this console at " + SpeedText(usb_speed.row) + how + ". "
                                               : "The console reaches the PC" + how + ". ";
    usb_ask_path = game.path;
    usb_ask_prestart = prestart_passed;
    if (level == 3) {
        PutQuestion(Ask::UsbSpeed, "The PC serves too slowly for games",
                    read + "Under " + SpeedText(kUsbTooSlow) + " a game takes minutes at every loading screen, its sound and video "
                           "stop, and it may freeze or close with an error" +
                        (switch2 ? ", a Switch 2 game most of all" : "") + ". " +
                        (pc_wifi ? "Bring the console nearer the router, or better, use a network cable to the PC."
                                 : "See that the cable and the PC's port are of a gigabit network, and that the PC isn't busy."),
                    "", "Back", true);
        ask_x = "Start it all the same";
    } else if (pc_wifi) {
        PutQuestion(Ask::UsbSpeed, switch2 ? "A Switch 2 game from a PC over Wi-Fi" : "A game from a PC over Wi-Fi",
                    read + "Over Wi-Fi the speed goes up and down, and a signal lost for more than a few seconds makes the game's "
                           "reads fail: it may freeze or close with an error, and what wasn't saved is lost. The PC must stay on "
                           "and serving all the while. The console is also on a network that reaches the internet as it plays. " +
                        (switch2 ? "Switch 2 games read far more than those of the first Switch, so they are the most at risk. " : "") +
                        "A network cable to the PC is what is advised. Start it all the same?",
                    "Start it", "Back", true);
    } else if (switch2 && level == 2) {
        PutQuestion(Ask::UsbSpeed, "A Switch 2 game from a PC",
                    read + "Switch 2 games are made for storage that reads hundreds of MB/s (the console's own, a microSD Express "
                           "card): from this PC expect long loading screens and pauses, and the game may freeze or close with an "
                           "error. The PC must stay on and serving all the while. Start it all the same?",
                    "Start it", "Back", true);
    } else if (switch2) {
        PutQuestion(Ask::UsbSpeed, "A Switch 2 game from a PC",
                    read + "That is less than the storage Switch 2 games are made for: its loading screens may take longer, and it "
                           "may pause now and then. Start it?",
                    "Start it", "Back");
    } else {
        PutQuestion(Ask::UsbSpeed, "The PC serves slowly",
                    read + "Games of the first Switch load as from their own card from " + SpeedText(kUsbSwitch1Fine) +
                        " on: from this PC loading takes longer, and video or music may pause. Start it?",
                    "Start it", "Back");
    }
    return true;
}

void App::UsbSpeedAccepted() {
    for (Game& game : games) {
        if (game.path == usb_ask_path) {
            usb_speed_passed = true;
            prestart_passed = usb_ask_prestart;
            Launch(game);
            usb_speed_passed = false;
            prestart_passed = false;
            return;
        }
    }
}

void App::Launch(Game& game) {
    if (game.OnUsb()) {
        if (usb_scanning) {
            Notice(game.net_host.empty() ? "The USB drive is still being read: try again in a moment"
                                         : "The PC's games are still being read: try again in a moment", true);
            return;
        }
        if (!usb_speed_passed && (game.net_host.empty() ? AskUsbSpeed(game) : AskPcSpeed(game))) {
            return; // (asked first: Ask::UsbSpeed)
        }
    }
    layered_start = LayeredFor(game);
    // (passed the screen: what it said of the title's save was seen, and Start pressed all the same)
    layered_start.warned = prestart_passed && preview.small != 0;
    layered_start.svc_ok = prestart_passed && !preview.services.empty();
    prestart_passed = false;
    layered_pending = true;
    busy = "Starting...";
}

void App::OpenPrestart() {
    OpenSheet(kCatStart, true); // (the focus on the Start button)
}

void App::RefreshPreview() {
    preview = {};
    if (const Game* game = Selected(); game && lfs.usable) {
        preview = Platform::PreviewLayered(LayeredFor(*game));
    }
}

void App::PrestartStart() {
    Game* game = Selected();
    if (!game) {
        return;
    }
    mode = Mode::Shelf;
    if (preview.ok && preview.bits_unknown && game->form == Game::Form::Folder) {
        // (a 32-bit game over a title whose kind can't be read: said on the screen in yellow, now the red question, as
        // nx2-layered asks it)
        layered_start = LayeredFor(*game);
        layered_start.warned = preview.small != 0;
        layered_start.svc_ok = !preview.services.empty();
        PutQuestion(Ask::BitsSure, "32-bit compatibility risk", kBitsSure, "", "Cancel", true);
        ask_x = "Start anyway";
        return;
    }
    prestart_passed = true;
    StartGame(*game);
    prestart_passed = false; // (used, or not needed: a file to unpack first, a question)
}

void App::DoLayeredStart() {
    layered_pending = false;
    if (!layered_start.usb_image.empty()) {
        StopUsbScan(); // (the start itself opens the drive, on this thread)
        StopViewScan();
    }
    std::string said;
    if (enlarge_pending) {
        enlarge_pending = false;
        const bool ok = Platform::EnlargeSave(said);
        busy.clear();
        const bool on_screen = mode == Mode::Sheet;
        if (on_screen) {
            RefreshPreview(); // (the screen before the start: what it says of the save, again)
        }
        PutQuestion(Ask::Told, ok ? "Donor save data expanded" : "Save expansion incomplete",
                    said + (ok ? (on_screen ? " Press + to start." : " Press A to start.") : ""), "OK", "Back", !ok);
        return;
    }
    // (written before the start, not after: once the system is asked for the title this program may be closed at any moment,
    // and the style and view chosen since the menu opened were lost)
    if (settings_changed) {
        SaveSettings();
        settings_changed = false;
    }
    const int rc = Platform::StartLayered(layered_start, said);
    busy.clear();
    if (rc == 0) {
        Finish();
        Platform::EndNow();
    }
    if (rc == 3) {
        // (nx2-layered's two questions: this note, then, if it goes on, the red one)
        PutQuestion(Ask::Bits, "Donor architecture unknown", said + " Start anyway?", "Start anyway", "Back", true);
        ask_x = "Start settings";
        return;
    }
    if (rc == 5) {
        AskLeftGame(said);
        return;
    }
    if (rc == 4) {
        PutQuestion(Ask::Services, "Missing donor service permissions", said + " Start anyway?", "Start anyway",
                    "Back", true);
        ask_x = "Start settings";
        return;
    }
    if (rc == 2) {
        PutQuestion(Ask::SmallSave, "Donor save size too small", said + " Start anyway?", "Start anyway", "Back", true);
        ask_x = "Expand save";
    } else if (rc == 1) {
        PutQuestion(Ask::CardOut, "Start from HOME menu", OneLine(said), "OK", "Back", false);
        if (!layered_start.installed) {
            ask_x = "Start settings";
        }
    } else {
        PutQuestion(Ask::Told, "Could not start game", said, "OK", "Back", true);
    }
}

void App::AskUnpack(const Game& game) {
    const bool nsp = game.form == Game::Form::Nsp;
    if (nsp && !Exists(kKeys)) {
        PutQuestion(Ask::Told, "Console keys required",
                    std::string{"Unpacking an NSP or XCI requires "} + kKeys +
                        " (dumped with Lockpick_RCM). Copy it to the SD card and try again.",
                    "OK", "Back", true);
        return;
    }
    std::uint64_t size = 0;
    std::string error;
    const bool card = game.card_dump;
    if (card && game.want) { // (chosen already: it is listed by itself)
        unpacking = game;
        unpack_want = game.want;
        unpack_games = 2;
    } else if (card && (unpacking.path != game.path || unpack_want == 0)) {
        // a game card's dump: which games it holds (a collection's has several), read with the keys
        std::vector<Extract::Title> found;
        if (!Extract::Games(OnCard(game.path), OnCard(kKeys), found, error)) {
            PutQuestion(Ask::Told, "Could not read game card dump", "Failed to read archive: " + error + ".", "OK", "Back", true);
            return;
        }
        unpacking = game;
        unpack_games = static_cast<int>(found.size());
        unpack_want = found.size() == 1 ? found[0].title : 0;
        if (found.size() > 1) {
            pick_games = std::move(found);
            pick_cursor = 0;
            mode = Mode::PickGame;
            return;
        }
        if (!found.empty() && !found[0].name.empty()) {
            unpacking.title = found[0].name;
        }
    } else if (!card) {
        unpack_want = 0;
        unpack_games = 1;
    }
    // (a 32-bit game's NSP or XCI on the SD card, whole: prepared, its code only (about 30 MB), with the 32-bit module that reads its
    // files from the NSP as it runs. The file stays where it is: moved or deleted, the game can't start. Both consoles: on a Switch 2
    // the module opens the card through kaiHEN, as it does for the saves)
    const bool can_prepare = nsp && Extract::CanPrepare(OnCard(game.File()), game.update.empty() ? std::string{} : OnCard(game.update));
    unpack_prepare = can_prepare && game.kind == 4;
    // (a 64-bit game's, a Switch game's or a Switch 2 game's, for kaiHEN's LayeredFS: prepared the same way, its code only, and a map
    // of its files in the NSP, by which the stand-in module that goes in with it at each start reads them. Unpacking it all is
    // still offered (X): a prepared game's RomFS mods aren't laid over it. Not on a Switch 1, whose 64-bit games the game loader runs)
#ifndef NX2FLOW_SWITCH1
    // (a NUP's the same way: the files it keeps whole or in LZ4 blocks are read from it; its Zstandard ones are written again in LZ4
    // blocks, to romfs.extra)
    const bool can_prepare_nup = !nsp && !card && Extract::CanPrepareNup(NupPartsOf(game));
    unpack_prepare64 = (can_prepare || can_prepare_nup) && game.kind >= 1 && game.kind <= 3;
#else
    unpack_prepare64 = false;
#endif
    std::uint64_t whole_size = 0; // (unpacked: what the X answer needs)
    if (unpack_prepare64 && !nsp) {
        if (!Extract::NupSize(NupPartsOf(game), whole_size, error) || !Extract::NupPrepareSize(NupPartsOf(game), size, error)) {
            Notice("Could not read NUP: " + error, true);
            return;
        }
    } else if (unpack_prepare64) {
        whole_size = game.size;
        size = 256ull << 20;
    } else if (unpack_prepare) {
        size = 64ull << 20;
    } else if (nsp) {
        size = game.size; // (about the game folder's size: an NSP's program and files; one compressed in it is checked as it is unpacked)
    } else if (!Extract::NupSize(NupPartsOf(game), size, error)) {
        Notice("Could not read NUP: " + error, true);
        return;
    }
    const std::uint64_t free = Extract::FreeSpace(OnCard("/"));
    if (free && free < size + (64ull << 20)) {
        PutQuestion(Ask::Told, "Not enough space on SD card",
                    "Unpacking requires " + HumanSize(size) + " free (" + HumanSize(free) +
                        " available). The source file is deleted only after unpacking completes.",
                    "OK", "Back", true);
        return;
    }
    if (!card) {
        unpacking = game;
    }
    if (card_kind <= 0) {
        NoteCard(true);
    }
    const std::string in_parts =
        romfs_parts || (card_kind == 1 && size >= (4ull << 30))
            ? std::string{" Writes romfs.bin as 4 GB parts (romfs.bin/00, 01...)"} +
                  (romfs_parts ? " per Extraction settings" : " for FAT32") +
                  " (requires kaiHEN 20261201+; not tried on FAT32 yet)."
            : std::string{};
    const bool keep = (card && unpack_games > 1) || unpack_keep;
    const std::string what = card  ? "XCI file"
                             : nsp ? (game.update.empty() ? "NSP file" : "NSP and update files")
                                   : "NUP file";
    // (X, unpacked it all in place of prepared: as any unpacked game, its source then deleted unless kept)
    auto instead = [&](bool whole_fits) {
        return whole_fits ? " X unpacks it all instead (" + HumanSize(whole_size) + ")" +
                                (keep ? std::string{} : ", then deletes the " + what) +
                                (nsp ? std::string{"; DLC is not unpacked."} : std::string{"."}) +
                                (romfs_parts || (card_kind == 1 && whole_size >= (4ull << 30))
                                     ? std::string{" It writes romfs.bin as 4 GB parts."}
                                     : std::string{})
                          : std::string{};
    };
    if (unpack_prepare64 && !nsp) {
        const bool whole_fits = !free || free >= whole_size + (64ull << 20);
        PutQuestion(Ask::Unpack, "Prepare for LayeredFS?",
                    "Writes the game's code into a game folder with a map of its files in its NUP file. The files the NUP keeps "
                    "whole or in LZ4 blocks are read from it as the game runs; those it keeps in Zstandard are written again, in "
                    "LZ4 blocks (" + HumanSize(size) + " at the most, with the code). The service stand-in module "
                    "(/nx2-flow/standin.nso) reads them, even with Service stand-in off. Experimental. The NUP file is kept and must "
                    "stay where it is: moved or deleted, the game can't start. RomFS mods are not applied to a prepared game." +
                    instead(whole_fits),
                    "Prepare", "Back");
        if (whole_fits) {
            ask_x = "Unpack instead";
        }
        return;
    }
    if (unpack_prepare64) {
        const bool whole_fits = !free || free >= whole_size + (64ull << 20);
        PutQuestion(Ask::Unpack, "Prepare for LayeredFS?",
                    "Writes the game's code into a game folder with a map of its files in its " + what + ": nothing unpacked. "
                    "The service stand-in module (/nx2-flow/standin.nso) reads the files from the " + what + " as the game runs, "
                    "even with Service stand-in off. Experimental. The " + what + (game.update.empty() ? " is" : " are") + " kept and must stay where it is: moved or "
                    "deleted, the game can't start. RomFS mods are not applied to a prepared game; DLC is not served from the " +
                    what + "." + instead(whole_fits),
                    "Prepare", "Back");
        if (whole_fits) {
            ask_x = "Unpack instead";
        }
        return;
    }
    if (unpack_prepare) {
#ifdef NX2FLOW_SWITCH1
        const std::string via = "Atmosphère";
#else
        const std::string via = "kaiHEN LayeredFS";
#endif
        PutQuestion(Ask::Unpack, "Prepare this 32-bit game?",
                    "The game loader runs 64-bit games only. Writes the game's code (about 30 MB) into a game folder with a 32-bit "
                    "module that reads the game's files from its " + what + " as it runs, nothing unpacked; the game then starts "
                    "in place of an installed title through " + via + ". Experimental. The " + what + " is kept, and must stay where "
                    "it is: moved or deleted, the game can't start. DLC is not served.",
                    "Prepare", "Back");
        return;
    }
#ifdef NX2FLOW_SWITCH1
    PutQuestion(Ask::Unpack, "Unpack this 32-bit game?",
                "The game loader runs 64-bit games only. Extracts " + HumanSize(size) +
                    " into a game folder (exefs/ and romfs.bin), which then starts in place of an installed title through "
                    "Atmosphère" +
#else
    PutQuestion(Ask::Unpack, "Unpack for LayeredFS?",
                "Extracts " + HumanSize(size) + " into a LayeredFS folder" +
#endif
                    (keep ? (card && unpack_games > 1 ? " (source multi-game XCI is kept)."
                                                      : " (source " + what + " is kept per Extraction settings).")
                          : " and deletes the source " + what +
                                " afterward.") +
                    // (ExtractNupAddons puts a NUP's DLC in the folder's aoc/; the NSP and XCI reader takes none)
                    (nsp || card ? " DLC is NOT unpacked: if this file has the game's DLC, keep a copy of it." : "") +
                    in_parts,
                "Unpack", "Back");
}

void App::BeginUnpack() {
    std::string name = FolderNameFor(unpacking.title, unpacking.id.empty() ? std::string{"game"} : unpacking.id);
    std::string into = games_folder + "/" + name;
    if (Exists(into)) {
        into += " [" + (unpacking.id.empty() ? std::to_string(static_cast<long long>(time * 1000)) : unpacking.id) + "]";
    }
    if (!CardTakesName(into)) { // (a name the card refuses: the game's id, or a time, which it takes)
        into = games_folder + "/" + (unpacking.id.empty() ? "game" : unpacking.id);
        if (Exists(into)) {
            into += " [" + std::to_string(static_cast<long long>(time * 1000)) + "]";
        }
    }
    unpack_into = into;
    std::string error;
    const std::string update = unpacking.update.empty() ? std::string{} : OnCard(unpacking.update);
    const bool ok = unpack_prepare64 && unpacking.form != Game::Form::Nsp
                        ? Extract::StartPrepareNup(NupPartsOf(unpacking), OnCard(into), error)
                    : unpack_prepare || unpack_prepare64
                        ? Extract::StartPrepare(OnCard(unpacking.File()), update, OnCard(kKeys), OnCard(into), unpack_want, error,
                                                unpack_prepare64)
                    : unpacking.form == Game::Form::Nsp
                        ? Extract::StartNsp(OnCard(unpacking.File()), update, OnCard(kKeys), OnCard(into), unpack_want, error)
                        : Extract::StartNup(NupPartsOf(unpacking), OnCard(into), error);
    if (!ok) {
        Notice("Could not unpack: " + error, true);
        return;
    }
    Platform::KeepAwake(true);
    unpack_since = time;
    mode = Mode::Unpack;
}

void App::UpdateUnpack(const Input& in) {
    const Extract::Progress p = Extract::Look();
    if (p.finished) {
        FinishUnpack(p);
        return;
    }
    if (in.b) {
        if (dumping) {
            PutQuestion(Ask::StopUnpack, "Cancel backup?", "Partial files will be deleted.", "Cancel backup", "Continue", true);
        } else {
            PutQuestion(Ask::StopUnpack, "Cancel unpacking?", "Partial files will be deleted and the source archive kept.", "Cancel unpack", "Continue", true);
        }
    }
}

void App::FinishUnpack(const Extract::Progress& p) {
    Platform::KeepAwake(false);
    Extract::Clear();
    mode = Mode::Shelf;
    const bool prepared = unpack_prepare || unpack_prepare64;
    unpack_prepare = unpack_prepare64 = false;
    if (dumping) {
        dumping = false;
        Extract::CardDone();
        unpack_want = 0;
        unpack_games = 1;
        if (!p.error.empty()) {
            if (p.error == "canceled") {
                Notice("Backup canceled");
                return;
            }
            PutQuestion(Ask::Told, "Backup failed", "Could not back up game card: " + p.error + ".", "OK", "Back", true);
            return;
        }
        std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
        const std::string made = unpack_into;
        Rescan();
        for (std::size_t k = 0; k < games.size(); ++k) {
            if (games[k].path == made) {
                selected = static_cast<int>(k);
                position = static_cast<float>(selected);
                lap = 0;
            }
        }
        Notice(dump_xci ? "Saved as XCI" : "Backed up and unpacked");
        return;
    }
    if (!p.error.empty()) {
        if (p.error == "canceled") {
            Rescan();
            if (files_return) {
                files_return = false;
                OpenFiles();
            }
            Notice("Unpack canceled");
            return;
        }
        PutQuestion(Ask::Told, prepared ? "Prepare failed" : "Unpack failed",
                    (prepared ? "Could not prepare game: " : "Could not unpack game: ") + p.error + ".", "OK", "Back", true);
        Rescan();
        if (files_return) {
            files_return = false;
            OpenFiles();
        }
        return;
    }
    // the container, deleted now that the folder is whole (an NSP's update with it); a game card's dump of several games is kept,
    // and every file when the extraction screen says so
    const bool multi_card = unpack_games > 1;
    const bool keep = multi_card || unpack_keep || prepared; // (a prepared game's files are read from its file: never deleted)
    bool removed = keep || RemoveGame(unpacking);
    if (!keep && !unpacking.update.empty()) {
        removed = RemoveWithParts(unpacking.update) && removed;
    }
    unpack_want = 0;
    unpack_games = 1;
    std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
    const std::string made = unpack_into;
    Rescan();
    for (std::size_t k = 0; k < games.size(); ++k) {
        if (games[k].path == made) {
            selected = static_cast<int>(k);
            position = static_cast<float>(selected);
            lap = 0;
        }
    }
    if (files_return) {
        files_return = false;
        OpenFiles();
    }
    if (prepared) {
        Notice("Prepared: its files stay in the " + std::string{unpacking.card_dump ? "XCI" : "NSP"} + " file. Press A to start.");
        return;
    }
    Notice(removed ? (keep && !multi_card ? "Unpacked (source file kept). Press A to start." : "Unpacked. Press A to start.")
                   : "Unpacked (could not delete all source files).",
           !removed);
}

void App::UpdatePickGame(const Input& in) {
    const int n = static_cast<int>(pick_games.size());
    if (in.b) {
        mode = Mode::Shelf;
        unpack_want = 0;
        return;
    }
    if (in.up && pick_cursor > 0) {
        --pick_cursor;
    }
    if (in.down && pick_cursor < n - 1) {
        ++pick_cursor;
    }
    if (in.a && pick_cursor < n) {
        const Extract::Title& t = pick_games[pick_cursor];
        unpack_want = t.title;
        Game game = unpacking;
        if (!t.name.empty()) {
            unpacking.title = t.name;
        }
        mode = Mode::Shelf;
        AskUnpack(game);
    }
}

void App::DrawPickGame(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 60, h = 560;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, unpacking, "Select title to unpack");
    std::vector<Row> rows;
    for (const Extract::Title& t : pick_games) {
        char id[20];
        std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(t.title));
        rows.push_back({t.name.empty() ? id : t.name, HumanSize(t.size), std::string{"Title "} + id});
    }
    DrawRows(c, x + 28, y + 96 + 12, w - 56, rows, pick_cursor, 7);
    DrawHints(c, {{"A", "Unpack"}, {"B", "Back"}});
}

// ---------------------------------------------------------------------------------------------
// A game left in a title's place with no record of it (a start found it where its own game was to go)

// The game folders of the card: the games folder's and nx2-layered's own (those with a direct.txt).
static std::vector<std::string> game_folders_of(const std::string& games_folder) {
    std::vector<std::string> out;
    for (const std::string& name : ListFolders(games_folder)) {
        out.push_back(games_folder + "/" + name);
    }
    for (const std::string& name : ListFolders("/nx2")) {
        if (!name.empty() && name[0] != '.' && Exists("/nx2/" + name + "/direct.txt")) {
            out.push_back("/nx2/" + name);
        }
    }
    return out;
}

void App::AskLeftGame(const std::string& said) {
    const Platform::LeftGame left = Platform::LeftInPlace();
    left_home.clear();
    if (!left.found) {
        PutQuestion(Ask::Told, "Could not start game", said, "OK", "Back", true);
        return;
    }
    // Whose it is: the folder its nx2.ini names, else the one folder of the card whose game has its id and lacks what was left.
    std::string home = left.home;
    if (home.empty() && left.title) {
        int found = 0;
        for (const std::string& folder : game_folders_of(games_folder)) {
            if (FolderGame(folder).title_id == left.title && Platform::LeftFits(folder)) {
                home = folder;
                ++found;
            }
        }
        if (found != 1) {
            home.clear();
        }
    }
    if (!home.empty() && Platform::LeftFits(home)) {
        left_home = home;
        PutQuestion(Ask::LeftGame, "Unrestored game files in donor slot",
                    said + " Restore those files back to " + home + ", then start this game again?", "Restore here", "Back",
                    true);
        ask_x = "Choose folder";
    } else {
        PutQuestion(Ask::LeftGame, "Unrestored game files in donor slot",
                    said + " Choose an empty folder (or create a new one) to restore those files into, then start this game again.",
                    "Choose folder", "Back", true);
    }
}

void App::OpenPickFolder() {
    left_folders = game_folders_of(games_folder);
    left_fits.clear();
    for (const std::string& folder : left_folders) {
        left_fits.push_back(Platform::LeftFits(folder));
    }
    left_cursor = 0;
    mode = Mode::PickFolder;
}

void App::PutLeftBackTo(const std::string& card_path) {
    std::string said;
    const bool ok = Platform::PutLeftBack(card_path, said);
    mode = Mode::Shelf;
    Rescan();
    PutQuestion(Ask::Told, ok ? "Game files restored" : "Could not restore game files",
                said + (ok ? " You can now start your game again." : ""), "OK", "Back", !ok);
}

void App::UpdatePickFolder(const Input& in) {
    const int n = static_cast<int>(left_folders.size()) + 1;  // (the first row: a new folder)
    if (in.b) {
        mode = Mode::Shelf;
        return;
    }
    if (in.up && left_cursor > 0) {
        --left_cursor;
    }
    if (in.down && left_cursor < n - 1) {
        ++left_cursor;
    }
    if (!in.a) {
        return;
    }
    if (left_cursor == 0) {
        std::string name;
        if (!Platform::AskText("New folder name", "", name) || name.empty()) {
            return;
        }
        for (char& ch : name) {  // (what a folder's name can't have)
            if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
                ch = ' ';
            }
        }
        const std::string into = games_folder + "/" + name;
        if (Exists(into) || IsFolder(into)) {
            Notice("A folder with that name already exists; select it below or choose another name", true);
            return;
        }
        PutLeftBackTo(into);
        return;
    }
    const std::size_t at = static_cast<std::size_t>(left_cursor - 1);
    if (!left_fits[at]) {
        Notice("That folder already contains game files", true);
        return;
    }
    PutLeftBackTo(left_folders[at]);
}

void App::DrawPickFolder(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 60, h = 560;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    Game head;
    head.title = "Unrestored game files";
    DrawGameHead(c, x, y, w, head, "Select destination folder");
    std::vector<Row> rows;
    rows.push_back({"New folder", "A", "Create a new folder in " + games_folder + "."});
    for (std::size_t k = 0; k < left_folders.size(); ++k) {
        const std::string& folder = left_folders[k];
        const std::size_t cut = folder.rfind('/');
        rows.push_back({cut == std::string::npos ? folder : folder.substr(cut + 1),
                        left_fits[k] ? "Available" : "Occupied", folder});
    }
    DrawRows(c, x + 28, y + 96 + 12, w - 56, rows, left_cursor, 7);
    DrawHints(c, {{"A", left_cursor == 0 ? "Create" : "Restore here"}, {"B", "Back"}});
}

// ---------------------------------------------------------------------------------------------
// Duplicates: the files of games that are unpacked already

void App::OpenDups() {
    dup_list.clear();
    for (const Game& g : library) {
        for (const Game& d : g.dups) {
            dup_list.push_back({d, g.path, false});
        }
    }
    dup_cursor = 0;
    mode = Mode::Dups;
}

void App::UpdateDups(const Input& in) {
    const int n = static_cast<int>(dup_list.size());
    if (in.b) {
        mode = Mode::Settings;
        return;
    }
    if (in.up && dup_cursor > 0) {
        --dup_cursor;
    }
    if (in.down && dup_cursor < n - 1) {
        ++dup_cursor;
    }
    if (in.a && dup_cursor < n) {
        dup_list[dup_cursor].marked = !dup_list[dup_cursor].marked;
    }
    if (in.y && n) {
        const bool all = std::all_of(dup_list.begin(), dup_list.end(), [](const Dup& d) { return d.marked; });
        for (Dup& d : dup_list) {
            d.marked = !all;
        }
    }
    if (in.x) {
        std::size_t count = 0;
        std::uint64_t size = 0;
        for (const Dup& d : dup_list) {
            if (d.marked) {
                ++count;
                size += d.file.size;
            }
        }
        if (!count) {
            Notice("Mark at least one file first", true);
            return;
        }
        PutQuestion(Ask::DeleteMarked, "Delete " + Count(count, "file", "files") + "?",
                    "Deletes " + Count(count, "marked archive", "marked archives") + " (" + HumanSize(size) +
                        "). Unpacked LayeredFS folders, saves, and settings are kept, but without its .nup file a game can no "
                        "longer start with the game loader.",
                    "Delete", "Back", true);
    }
}

void App::DeleteMarked() {
    int done = 0, failed = 0;
    for (const Dup& d : dup_list) {
        if (!d.marked) {
            continue;
        }
        bool ok = RemoveGame(d.file);
        if (!d.file.update.empty()) {
            ok = RemoveWithParts(d.file.update) && ok;
        }
        ok ? ++done : ++failed;
    }
    std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
    Rescan();
    OpenDups();
    Notice(failed ? Count(static_cast<std::size_t>(done), "file", "files") + " deleted (" + std::to_string(failed) + " failed)"
                  : Count(static_cast<std::size_t>(done), "file", "files") + " deleted",
           failed != 0);
}

void App::DrawDups(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 960, x = (W - w) / 2, y = 40, h = 600;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 44, "Duplicates", 26, kColText);
    std::size_t marked = 0;
    std::uint64_t size = 0;
    for (const Dup& d : dup_list) {
        if (d.marked) {
            ++marked;
            size += d.file.size;
        }
    }
    const std::string said = dup_list.empty() ? "No duplicate archives found for unpacked games."
                                              : Count(dup_list.size(), "duplicate archive", "duplicate archives") + " - " +
                                                    std::to_string(marked) + " marked (" + HumanSize(size) + ")";
    font.Draw(c, x + 28, y + 74, font.Truncate(said, 17, w - 56), 17, kColTextDim);
    std::vector<Row> rows;
    for (const Dup& d : dup_list) {
        Row row;
        row.label = d.file.title + "  -  " + d.file.file;
        row.value = HumanSize(d.file.size);
        row.check = d.marked;
        row.help = d.file.path + (d.file.update.empty() ? "" : " and " + d.file.update) + "   (unpacked in " + d.folder + "/)";
        rows.push_back(std::move(row));
    }
    if (!rows.empty()) {
        DrawRows(c, x + 28, y + 96, w - 56, rows, dup_cursor, 7);
        if (dup_cursor < static_cast<int>(rows.size())) {
            DrawHelp(c, x + 34, y + 96 + 7 * (kRowH + kRowGap) + 12, w - 68, rows[dup_cursor].help);
        }
        DrawHints(c, {{"A", "Mark"}, {"Y", "Mark all"}, {"X", "Delete marked"}, {"B", "Back"}});
    } else {
        DrawHints(c, {{"B", "Back"}});
    }
}

// ---------------------------------------------------------------------------------------------
// Extraction: the NUP, NSP and game card files on the card

namespace {

/// Where a cut or a join writes down what it is doing (Parts: finished by the next start when it was cut short).
const char* const kPartsJournal = "/nx2-flow/cache/parts-work.txt";

/// The rows of the extraction screen before its files: what is done with a file once it is unpacked, and romfs.bin in parts.
constexpr int kFilesTop = 2;

/// The kind of file a game is, in a word.
std::string FileKindName(const Game& g) {
    return g.form == Game::Form::Nup ? "NUP" : g.card_dump ? "XCI" : "NSP";
}

} // namespace

void App::OpenFiles() {
    if (mode != Mode::Files && mode != Mode::Cutting && mode != Mode::Unpack) {
        files_back = mode == Mode::Shelf ? Mode::Shelf : Mode::Settings;
    }
    files_list.clear();
    for (const Game& g : library) {
        if ((g.form == Game::Form::Nup || g.form == Game::Form::Nsp) && !g.Remote() &&
            (!g.want || std::none_of(files_list.begin(), files_list.end(), [&](const FileRow& r) { return r.game.File() == g.File(); }))) {
            files_list.push_back({g, {}}); // (a dump of several games: its file once)
        }
        // (a folder deleted since the games were read: its files are not unpacked any more)
        const bool folder_there = g.dups.empty() || Exists(g.path);
        for (const Game& d : g.dups) {
            files_list.push_back({d, folder_there ? g.path : std::string{}});
        }
    }
    std::stable_sort(files_list.begin(), files_list.end(), [](const FileRow& a, const FileRow& b) {
        return LowerCase(a.game.title) < LowerCase(b.game.title);
    });
    if (card_kind <= 0) {
        NoteCard(true);
    }
    files_cursor = std::clamp(files_cursor, 0, static_cast<int>(files_list.size()) + kFilesTop - 1);
    mode = Mode::Files;
}

void App::UpdateFiles(const Input& in) {
    const int n = static_cast<int>(files_list.size()) + kFilesTop;
    if (in.b) {
        mode = files_back;
        return;
    }
    if (in.up && files_cursor > 0) {
        --files_cursor;
    }
    if (in.down && files_cursor < n - 1) {
        ++files_cursor;
    }
    if (files_cursor < kFilesTop) {
        if (in.a || in.left || in.right) {
            if (files_cursor == 0) {
                unpack_keep = !unpack_keep;
            } else {
                romfs_parts = !romfs_parts;
                Extract::SetRomfsAlwaysInParts(romfs_parts);
            }
            // (written now: a menu closed with HOME never gets to Finish)
            SaveSettings();
        }
        return;
    }
    const FileRow& row = files_list[static_cast<std::size_t>(files_cursor - kFilesTop)];
    const Game& g = row.game;
    if (in.a) {
        if (!row.folder.empty()) {
            Notice("Unpacked already, in " + row.folder + "/");
        } else if (!g.error.empty()) {
            Notice("It can't be unpacked: " + g.error, true);
        } else {
            files_return = true;
            AskUnpack(g);
            if (ask == Ask::None && mode != Mode::PickGame) {
                files_return = false; // (it was told why not, at once)
            }
        }
        return;
    }
    if (in.x) {
        if (g.parts.size() > 1) {
            std::uint64_t largest = 0;
            for (std::size_t k = 1; k < g.parts.size(); ++k) {
                largest = std::max(largest, g.parts[k].size);
            }
            if (g.size >= (4ull << 30) && card_kind == 1) {
                Notice("The card is of the FAT32 kind: it takes no file of 4 GB or more, so this one stays in parts", true);
                return;
            }
            PutQuestion(Ask::Join, "Join its " + std::to_string(g.parts.size()) + " parts?",
                        "Its parts are added to the end of the first, one at a time, each deleted once it is there: the card needs room "
                        "for its largest part (" + HumanSize(largest) + ") besides them. " + HumanSize(g.size) +
                            " in all: some minutes. Don't turn the console off; if it is, the joining is finished the next time "
                            "nx2-flow opens.",
                        "Join them", "Back");
        } else if (g.size <= Parts::kPartSize) {
            Notice("It is under 4 GB: a card of any kind takes it whole");
        } else if (g.form == Game::Form::Folder) {
            Notice("A game folder isn't cut in parts", true);
        } else {
            const std::uint64_t count = (g.size + Parts::kPartSize - 1) / Parts::kPartSize;
            PutQuestion(Ask::Cut, "Cut it in " + std::to_string(count) + " parts?",
                        "For a card of the FAT32 kind, which takes no file of 4 GB or more: " + g.file + " becomes " + g.file +
                            ".001, .002... of 4 GB at most, which nx2-flow" + (g.form == Game::Form::Nup ? " and its game loader read" : " reads") +
                            " as the one file. The card needs room for one part (4 GB) besides it. Some minutes; don't turn the "
                            "console off (if it is, the cutting is finished the next time nx2-flow opens).",
                        "Cut it", "Back");
        }
        return;
    }
    if (in.y) {
        PutQuestion(Ask::DeleteFile, "Delete " + g.file + "?",
                    HumanSize(g.size) + (g.parts.size() > 1 ? " in " + std::to_string(g.parts.size()) + " parts" : std::string{}) +
                        (g.update.empty() ? std::string{} : ", and its update's file") + ". " +
                        (row.folder.empty() ? "It isn't unpacked: the game is gone from the card with it (its saves and settings stay)."
                                            : "Its game stays, unpacked in " + row.folder + "/."),
                    "Delete", "Back", true);
    }
}

void App::BeginCut(bool join) {
    if (files_cursor < kFilesTop || files_cursor >= kFilesTop + static_cast<int>(files_list.size())) {
        return;
    }
    cutting = files_list[static_cast<std::size_t>(files_cursor - kFilesTop)].game;
    MakeFolders(kCache);
    std::string error;
    bool ok;
    if (join) {
        std::vector<Nup::Part> parts;
        for (const Game::Part& p : cutting.parts) {
            parts.push_back({OnCard(p.path), p.size});
        }
        ok = Parts::StartJoin(parts, OnCard(kPartsJournal), error);
    } else {
        ok = Parts::StartSplit(OnCard(cutting.File()), OnCard(kPartsJournal), error);
    }
    if (!ok) {
        PutQuestion(Ask::Told, join ? "The parts weren't joined" : "The file wasn't cut", "It can't be done: " + error + ".", "OK", "Back", true);
        return;
    }
    Platform::KeepAwake(true);
    cut_since = time;
    mode = Mode::Cutting;
}

void App::ResumeCut() {
    const std::string pending = Parts::Pending(OnCard(kPartsJournal));
    if (pending.empty()) {
        return;
    }
    std::string error;
    if (!Parts::Resume(OnCard(kPartsJournal), error)) {
        PutQuestion(Ask::Told, "A file was left half cut or joined", "It can't be finished: " + error + ". The file: " + pending, "OK", "Back", true);
        return;
    }
    cutting = Game{};
    cutting.title = "Finishing what was cut short";
    cutting.file = pending.substr(pending.rfind('/') + 1);
    cutting.path = pending;
    files_back = Mode::Shelf;
    Platform::KeepAwake(true);
    cut_since = time;
    mode = Mode::Cutting;
}

void App::UpdateCutting(const Input& in) {
    const Parts::Progress p = Parts::Look();
    if (p.finished) {
        FinishCutting(p);
        return;
    }
    if (in.b) {
        Notice("It can't be stopped half way: the file would be neither whole nor in parts");
    }
}

void App::FinishCutting(const Parts::Progress& p) {
    Platform::KeepAwake(false);
    Parts::Clear();
    std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
    Rescan();
    OpenFiles();
    if (!p.error.empty()) {
        PutQuestion(Ask::Told, p.joining ? "The parts weren't all joined" : "The file wasn't all cut",
                    "It " + p.error + ". Nothing of the game is lost: what is to be done is written down, and is finished the next "
                    "time nx2-flow opens.",
                    "OK", "Back", true);
        return;
    }
    Notice(p.joining ? "Joined into one file" : "Cut in parts: nx2-flow reads them as the one file");
}

void App::DrawFiles(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 1000, x = (W - w) / 2, y = 34, h = 616;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 44, "Extraction", 26, kColText);
    std::size_t unpacked = 0, in_parts = 0;
    for (const FileRow& r : files_list) {
        unpacked += r.folder.empty() ? 0 : 1;
        in_parts += r.game.parts.size() > 1 ? 1 : 0;
    }
    const std::uint64_t free = Extract::FreeSpace(OnCard("/"));
    const std::string card = std::string{"Card: "} + Parts::CardKindName(card_kind) + (free ? ", " + HumanSize(free) + " free" : std::string{});
    const int cw = font.Measure(card, 17);
    font.Draw(c, x + w - 28 - cw, y + 44, card, 17, card_kind == 1 ? kColWarnText : kColTextDim);
    const std::string said = files_list.empty() ? "No NUP, NSP or game card file is on the card."
                                                : Count(files_list.size(), "file", "files") + ": " + std::to_string(unpacked) +
                                                      " unpacked already, " + std::to_string(in_parts) + " in parts";
    font.Draw(c, x + 28, y + 74, font.Truncate(said, 17, w - 56), 17, kColTextDim);
    std::vector<Row> rows;
    rows.push_back({"Once a file is unpacked", unpack_keep ? "Keep the file" : "Delete the file",
                    "What is done with a NUP, NSP or game card file once its game is unpacked for LayeredFS. Deleted, it keeps room; "
                    "kept, a NUP can still start with the game loader. A game card's dump of several games is always kept.",
                    true});
    rows.push_back({"A game's files (romfs.bin)", romfs_parts ? "Always in parts" : "In parts when the card needs it",
                    "Unpacked, a game's files are one image, romfs.bin. On a card of the FAT32 kind, which takes no file of 4 GB or more, "
                    "a larger one is written as a folder of parts (romfs.bin/00, 01... of 4 GB), which kaiHEN 20261201 and later reads "
                    "as one. Always: in parts on any card. Not tried on a FAT32 card yet.",
                    true});
    for (const FileRow& r : files_list) {
        Row row;
        row.label = r.game.title + "  -  " + r.game.file;
        std::string value = FileKindName(r.game) + "  " + HumanSize(r.game.size);
        if (r.game.parts.size() > 1) {
            value += "  " + std::to_string(r.game.parts.size()) + " parts";
        }
        value += r.folder.empty() ? "  -  not unpacked" : "  -  unpacked";
        row.value = value;
        row.check = !r.folder.empty();
        std::string help = r.game.path;
        if (!r.game.update.empty()) {
            help += " and its update " + r.game.update;
        }
        if (!r.folder.empty()) {
            help += "   (unpacked in " + r.folder + "/)";
        }
        if (!r.game.error.empty()) {
            help += "   It can't be unpacked: " + r.game.error;
        } else if (r.game.size >= (4ull << 30) && r.game.parts.size() <= 1 && card_kind == 1) {
            help += "   Over 4 GB on a card of the FAT32 kind: X cuts it in parts.";
        }
        row.help = help;
        rows.push_back(std::move(row));
    }
    DrawRows(c, x + 28, y + 96, w - 56, rows, files_cursor, 7);
    if (files_cursor < static_cast<int>(rows.size())) {
        DrawHelp(c, x + 34, y + 96 + 7 * (kRowH + kRowGap) + 12, w - 68, rows[files_cursor].help);
    }
    if (files_cursor < kFilesTop) {
        DrawHints(c, {{"A", "Change"}, {"B", "Back"}});
    } else {
        const Game& g = files_list[static_cast<std::size_t>(files_cursor - kFilesTop)].game;
        const bool unpacked_here = !files_list[static_cast<std::size_t>(files_cursor - kFilesTop)].folder.empty();
        std::vector<std::pair<const char*, const char*>> hints;
        if (!unpacked_here) {
            hints.push_back({"A", "Unpack"});
        }
        if (g.parts.size() > 1) {
            hints.push_back({"X", "Join parts"});
        } else if (g.size > Parts::kPartSize) {
            hints.push_back({"X", "Cut in parts"});
        }
        hints.push_back({"Y", "Delete"});
        hints.push_back({"B", "Back"});
        DrawHints(c, hints, unpacked_here ? -1 : 0);
    }
}

void App::DrawCutting(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 150, h = 330;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    const Parts::Progress p = Parts::Look();
    DrawGameHead(c, x, y, w, cutting, p.joining ? "Joining its parts" : "Cutting it in parts");
    const double part = p.total ? std::min(1.0, static_cast<double>(p.done) / static_cast<double>(p.total)) : 0.0;
    int ty = y + 96 + 46;
    font.Draw(c, x + 34, ty, font.Truncate(p.stage, 20, w - 68), 20, kColText);
    ty += 26;
    const int bx = x + 34, bw = w - 68;
    c.FillRoundRect(bx, ty, bw, 14, 7, kColRail);
    if (part > 0.0) {
        c.FillRoundRect(bx, ty, std::max(14, static_cast<int>(bw * part)), 14, 7, kColAccent);
    }
    ty += 44;
    const float seconds = time - cut_since;
    std::string said = HumanSize(p.done) + " of " + HumanSize(p.total);
    if (seconds > 2.0f && p.done) {
        said += "   " + Megabytes(static_cast<double>(p.done) / seconds) + "/s";
    }
    font.Draw(c, x + 34, ty, said, 17, kColTextDim);
    ty += 30;
    font.Draw(c, x + 34, ty, font.Truncate("Don't turn the console off. If it is, this is finished the next time nx2-flow opens.", 15, w - 68), 15,
              kColTextDim);
}

void App::LookAtDonors() {
    donors.clear();
    donors_asked = true;
    const Game* game = Selected();
    if (game && lfs.usable) {
        donors = Platform::DonorTitles(game->kind ? game->kind : 1, game->aspace, game->title_id, Value(game_cfg, "self") != "off");
    }
}

void App::PutQuestion(Ask what, std::string title, std::string text, std::string yes, std::string no, bool warning) {
    ask = what;
    ask_title = std::move(title);
    ask_text = std::move(text);
    ask_yes = std::move(yes);
    ask_no = std::move(no);
    ask_warning = warning;
    ask_x.clear();
    ask_x_is_y = false;
}

Request App::UpdateAsk(const Input& in) {
    if (in.b) {
        if (ask == Ask::Dump) {
            Extract::CardDone();
        }
        ask = Ask::None;
        pending_launch = {};
        return {};
    }
    if ((ask_x_is_y ? in.y : in.x) && !ask_x.empty()) {
        const Ask what = ask;
        ask = Ask::None;
        if (what == Ask::StuckFix) {
            std::string where, list;
            int only = 0;
            if (!Platform::LayeredStuck(where, list, only)) {
                Notice("Nothing left to delete", true);
                return {};
            }
            PutQuestion(Ask::StuckSure, "Delete leftover game files?",
                        "This deletes from " + where + ": " + list + ". Nothing in the game's own folder is touched, and saves are put back as usual. " +
                            (only ? "What is marked THE ONLY COPY is not in the game's folder: copy it to a computer first if you want to keep it. "
                                  : "The game's folder still has its own copy of each. ") +
                            "It cannot be undone.",
                        "", "Cancel", true);
            ask_x = "Delete and clear";
            ask_x_is_y = true; // (not A, and not the X that opened this)
            return {};
        }
        if (what == Ask::StuckSure) {
            std::string said;
            const bool ok = Platform::ClearLayeredStuck(said);
            PutQuestion(Ask::Told, ok ? "Previous session cleared" : "Could not clear previous session", said, "OK", "Back", !ok);
            return {};
        }
        if (what == Ask::NoCompat) {
            if (Game* game = Selected()) { // (this game through LayeredFS from now on: its option says it)
                Settings cfg = ReadSettings(game->Folder() + "/game.cfg");
                cfg["start"] = "layered";
                MakeFolders(game->Folder());
                WriteSettings(game->Folder() + "/game.cfg", cfg);
                return StartGame(*game);
            }
            return {};
        }
        if (what == Ask::HostSure) { // (this game through LayeredFS from now on, as above)
            if (Game* game = Selected()) {
                Settings cfg = ReadSettings(game->Folder() + "/game.cfg");
                cfg["start"] = "layered";
                MakeFolders(game->Folder());
                WriteSettings(game->Folder() + "/game.cfg", cfg);
                return StartGame(*game);
            }
            return {};
        }
        if (what == Ask::OldSaves) {
            if (Game* game = Selected()) {
                saves_answered = game->id;
                return StartGame(*game);
            }
            return {};
        }
        if (what == Ask::Dump) {
            BeginDump(true);
            return {};
        }
        if (what == Ask::Unpack) { // (a 64-bit game's NSP: unpacked it all, in place of prepared)
            unpack_prepare64 = false;
            BeginUnpack();
            return {};
        }
        if (what == Ask::LeftGame) {
            OpenPickFolder();
            return {};
        }
        if (what == Ask::BitsSure) {
            layered_start.bits_ok = true;
            layered_pending = true;
            busy = "Starting...";
            return {};
        }
        if (what == Ask::UsbSpeed) {
            UsbSpeedAccepted();
            return {};
        }
        if (what == Ask::CardOut || what == Ask::Bits || what == Ask::Services) {
            // the screen before its start through LayeredFS: another title chosen there, and Start
            OpenPrestart();
        } else if (what == Ask::SmallSave) {
            PutQuestion(Ask::Enlarge, "Expand donor save data?", kEnlargeText, "", "No", true);
            ask_x = "Yes, expand";
        } else if (what == Ask::DeleteDups) {
            if (Game* game = Selected()) {
                Settings cfg = ReadSettings(game->Folder() + "/game.cfg");
                cfg["keep_file"] = "on";
                MakeFolders(game->Folder());
                WriteSettings(game->Folder() + "/game.cfg", cfg);
                Launch(*game);
            }
        } else if (what == Ask::DeleteMarkedSure) {
            DeleteMarked();
        } else if (what == Ask::DeleteFileSure && files_cursor >= kFilesTop && files_cursor < kFilesTop + static_cast<int>(files_list.size())) {
            const Game& g = files_list[static_cast<std::size_t>(files_cursor - kFilesTop)].game;
            bool ok = RemoveGame(g);
            if (!g.update.empty()) {
                ok = RemoveWithParts(g.update) && ok;
            }
            std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
            Rescan();
            OpenFiles();
            Notice(ok ? "Deleted" : "Not all of it could be deleted", !ok);
        } else if (what == Ask::Enlarge) {
            busy = "Expanding save data. Do not power off...";
            layered_pending = true;
            layered_start.warned = false;
            enlarge_pending = true;
        }
        return {};
    }
    if (!in.a || ask_yes.empty()) {
        return {}; // (a question whose yes is X alone: A says nothing)
    }
    const Ask what = ask;
    ask = Ask::None;
    Game* game = Selected();
    switch (what) {
    case Ask::OpenAdvanced:
        advanced_cursor = 0;
        mode = Mode::Advanced;
        break;
    case Ask::DeleteSlot:
        if (game) {
            const bool in_use = SlotInUse() == ask_name;
            if (!RemoveFolder(SlotDir(*game, ask_name))) {
                Notice("Could not delete all of \"" + ask_name + "\"", true);
            } else if (in_use) {
                Notice("\"" + ask_name + "\" deleted (reverted to default)");
            } else {
                Notice("\"" + ask_name + "\" deleted");
            }
            if (in_use && game->form == Game::Form::Installed) {
                game_cfg["selfsave"].clear();
                WriteGameCfg();
            } else if (in_use) {
                game_cfg["save"].clear();
                game->slot.clear();
                WriteGameCfg();
            }
            LookAtSlots();
            saves_cursor = std::min(saves_cursor, static_cast<int>(save_slots.size()) - 1);
        }
        break;
    case Ask::RestoreBackup:
        if (game) {
            const std::string slot = BackupSlot(*game, ask_name);
            if (slot.empty()) {
                Notice("This backup doesn't say which slot it is from: it can't be put back", true);
                break;
            }
            // (where it was copied from, whichever way the game starts now)
            const std::string noted = BackupFrom(*game, ask_name);
            const std::string to = noted.empty() ? SlotDir(*game, slot) : noted;
            std::string error;
            if (RestoreBackup(*game, ask_name, to, error)) {
                Notice("The backup " + ask_name + " was put back");
                LookAtBackups();
            } else {
                Notice("The backup couldn't be put back: " + error, true);
            }
        }
        break;
    case Ask::DeleteBackup:
        if (game) {
            if (DeleteBackup(*game, ask_name)) {
                Notice("The backup " + ask_name + " was deleted");
            } else {
                Notice("The backup couldn't be deleted", true);
            }
            LookAtBackups();
        }
        break;
    case Ask::RestoreAside:
        if (game) {
            std::string error;
            if (RestoreAside(*game, SlotDir(*game, SlotInUse()), error)) {
                Notice("The saves from before are back in \"" + SlotInUse() + "\"");
            } else {
                Notice("The saves from before couldn't be put back: " + error, true);
            }
            LookAtBackups();
        }
        break;
    case Ask::MakeSlot:
        if (ask_console) {
            ask_console = false;
            StartConsoleCopy(ask_name);
        } else {
            MakeSlot(ask_name, ask_copy);
        }
        break;
    case Ask::LeaveTransfer:
        LeaveTransfer();
        break;
    case Ask::LaunchWarning: {
        Request req = std::move(pending_launch);
        pending_launch = {};
        if (req.kind == Request::Kind::Launch) {
            Finish();
            return req;
        }
        break;
    }
    case Ask::Unpack:
        BeginUnpack();
        break;
    case Ask::Dump:
        BeginDump(false);
        break;
    case Ask::DeleteFile:
        PutQuestion(Ask::DeleteFileSure, "Sure? This can't be undone",
                    "The file is deleted for good: there is no bin to take it back from. Its saves and settings stay.", "", "No, keep it", true);
        ask_x = "Yes, delete it";
        break;
    case Ask::Cut:
        BeginCut(false);
        break;
    case Ask::Join:
        BeginCut(true);
        break;
    case Ask::Exit:
        Finish();
        return {Request::Kind::Exit, {}, {}};
    case Ask::DeleteNro:
        if (Game* g = NroItem(); g && g->form == Game::Form::Homebrew) {
            const std::string path = g->path, title = g->title;
            const std::string parent = path.substr(0, path.rfind('/'));
            const bool own = AppFolder(parent) && parent.substr(parent.rfind('/') + 1) + ".nro" == g->file;
            const bool ok = std::remove(OnCard(path).c_str()) == 0;
            if (ok) {
                std::remove(OnCard(StarFile(path)).c_str());
                if (own) {
                    RemoveEmptyFolder(parent); // (its own folder, when nothing else is left in it)
                }
                const auto gone = [&](const Game& x) { return x.path == path; };
                library.erase(std::remove_if(library.begin(), library.end(), gone), library.end());
                view_games.erase(std::remove_if(view_games.begin(), view_games.end(), gone), view_games.end());
                const int was = selected;
                BuildView();
                selected = std::clamp(was, 0, std::max(0, static_cast<int>(games.size()) - 1));
                position = static_cast<float>(selected);
                slots_for.clear();
            }
            mode = Mode::Shelf;
            Notice(ok ? "Deleted " + title : "Could not delete " + path, !ok);
        }
        break;
    case Ask::UngroupFolder:
        if (Game* g = NroItem(); g && g->path.rfind("dir:", 0) == 0) {
            const std::string dir = g->path.substr(4), parent = dir.substr(0, dir.rfind('/'));
            std::vector<std::string> files;
            std::vector<std::string> inside = ListFolders(dir, &files);
            inside.insert(inside.end(), files.begin(), files.end());
            int stuck = 0;
            for (const std::string& e : inside) {
                if (e.size() > 5 && e[0] == '.' && e.substr(e.size() - 5) == ".star") {
                    std::remove(OnCard(dir + "/" + e).c_str()); // (a star: kept by what it stars, as it moves)
                    continue;
                }
                if (MoveOnCard(dir + "/" + e, parent + "/" + e)) {
                    CardMoved(dir + "/" + e, parent + "/" + e);
                } else {
                    ++stuck;
                }
            }
            const bool gone = stuck == 0 && RemoveEmptyFolder(dir);
            if (gone) {
                std::remove(OnCard(StarFile(dir)).c_str());
            }
            mode = Mode::Shelf;
            BuildView();
            slots_for.clear();
            Notice(gone ? "Folder deleted: what was in it is in sdmc:" + parent + "/"
                        : Count(static_cast<std::size_t>(stuck), "thing", "things") + " could not be moved out (one of that name is there)", !gone);
        }
        break;
    case Ask::ProgressOff:
        progress_screens = false;
        settings_changed = true;
        break;
    case Ask::StandInOn:
    case Ask::StandInOff: {
        std::string why;
        const bool on = what == Ask::StandInOn;
        if (on ? Flow::StandIn::Install(why) : Flow::StandIn::Remove(why)) {
            Notice(on ? "nx2-flow comes back here after plugins" : "The homebrew menu is back as sdmc:/hbmenu.nro");
        } else {
            Notice(why, true);
        }
        hbmenu_standin = Flow::StandIn::Installed();
        break;
    }
    case Ask::SmallSave:
        layered_start.warned = true;
        layered_pending = true;
        busy = "Starting...";
        break;
    case Ask::LeftGame:
        if (!left_home.empty()) {
            PutLeftBackTo(left_home);
        } else {
            OpenPickFolder();
        }
        break;
    case Ask::Services:
        layered_start.svc_ok = true;
        layered_pending = true;
        busy = "Starting...";
        break;
    case Ask::StopUnpack:
        Extract::Cancel();
        break;
    case Ask::UseLoaderSaves:
        UseLoaderSaves();
        break;
    case Ask::HostSure:
        if (game) {
            host_answered = game->id;
            return StartGame(*game);
        }
        break;
    case Ask::OldSaves:
        if (game) {
            const std::string slot = Value(ReadSettings(game->Folder() + "/game.cfg"), "save");
            std::string error;
            if (!TakeLayeredSave(*game, slot.empty() ? "default" : slot, taking, error)) {
                Notice("The save wasn't copied, and the game wasn't started: " + error, true);
                break;
            }
            return StartGame(*game);
        }
        break;
    case Ask::UseLayeredSaves:
        if (game) {
            std::string error;
            const std::string in_use = SlotInUse();
            const bool ok = TakeLayeredSave(*game, in_use, taking, error);
            LookAtSlots();
            Notice(ok ? "Imported " + taking.name + "'s LayeredFS save into \"" + in_use + "\"" : "Copy failed: " + error, !ok);
        }
        break;
    case Ask::Bits:
        PutQuestion(Ask::BitsSure, "32-bit compatibility risk", kBitsSure, "", "Cancel", true);
        ask_x = "Start anyway";
        break;
    case Ask::DeleteMarked:
        // (the second question: yes is X alone, so that two presses of A don't delete)
        PutQuestion(Ask::DeleteMarkedSure, "Delete permanently?",
                    "Permanently delete the marked files from the SD card?", "", "Cancel", true);
        ask_x = "Delete";
        break;
    case Ask::DeleteDups:
        if (game) {
            bool removed = true;
            for (const Game& d : game->dups) {
                removed = RemoveGame(d) && removed;
                if (!d.update.empty()) {
                    removed = RemoveWithParts(d.update) && removed;
                }
            }
            game->dups.clear();
            for (Game& in_library : library) {
                if (in_library.path == game->path) {
                    in_library.dups.clear();
                }
            }
            std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
            if (!removed) {
                Notice("Could not delete all archive files", true);
            }
            Launch(*game);
        }
        break;
    case Ask::UsbSpeed:
        UsbSpeedAccepted();
        break;
    case Ask::OverlaySure:
        game_cfg["overlay"] = "on";
        WriteGameCfg();
        break;
    case Ask::NoCompat:
    case Ask::Told:
    case Ask::BitsSure:
    case Ask::DeleteFileSure:
    case Ask::DeleteMarkedSure:
    case Ask::CardOut:
    case Ask::Enlarge:
    case Ask::None:
        break;
    }
    return {};
}

// ---------------------------------------------------------------------------------------------
// A game's options

void App::OpenSheet(int cat, bool on_start) {
    Game* game = Selected();
    if (!game || (game->id.empty() && game->form != Game::Form::Plugin)) {
        Notice("Unreadable game file", true);
        return;
    }
    sheet_back = mode == Mode::Zoom ? Mode::Zoom : mode == Mode::Launch ? Mode::Launch : Mode::Shelf;
    game_cfg = ReadSettings(game->Folder() + "/game.cfg");
    mod_sets = ModSets(*game);
    {  // (the mods checked in their own order, which says whose file is used when two have it, then the others by name)
        std::vector<std::string> in_order;
        for (const std::string& name : mods_checked(Value(game_cfg, "modson"))) {
            if (std::find(mod_sets.begin(), mod_sets.end(), name) != mod_sets.end()) {
                in_order.push_back(name);
            }
        }
        for (const std::string& name : mod_sets) {
            if (std::find(in_order.begin(), in_order.end(), name) == in_order.end()) {
                in_order.push_back(name);
            }
        }
        mod_sets = std::move(in_order);
    }
    donors.clear();
    donors_asked = false; // (asked when the row is first changed: reading every title's name takes a moment)
    LookAtPatches();
    preview = {};
    if (StartsLayered(*game) && lfs.usable) {
        RefreshPreview(); // (what a start through LayeredFS would do: said on the Start page)
    }
    mode = Mode::Sheet;
    sheet_cat = cat;
    sheet_on_cats = false;
    sheet_cursor = 0;
    if (on_start) {
        const int n = static_cast<int>(SheetPage().size());
        sheet_cursor = n > 0 ? n - 1 : 0; // (the page's last row: its Start button)
    }
}

bool App::WriteGameCfg() {
    const Game* game = Selected();
    if (!game) {
        return false;
    }
    MakeFolders(game->Folder());
    if (!WriteSettings(game->Folder() + "/game.cfg", game_cfg)) {
        Notice("Could not write to SD card", true);
        return false;
    }
    return true;
}

std::vector<int> App::SheetCats() {
    std::vector<int> cats;
    for (const Row& row : SheetRows()) {
        if (std::find(cats.begin(), cats.end(), row.cat) == cats.end()) {
            cats.push_back(row.cat);
        }
    }
    std::sort(cats.begin(), cats.end());
    return cats;
}

std::vector<App::Row> App::SheetPage() {
    std::vector<Row> page;
    for (Row& row : SheetRows()) {
        if (row.cat == sheet_cat) {
            page.push_back(std::move(row));
        }
    }
    return page;
}

void App::StepSheetCat(int dir) {
    const std::vector<int> cats = SheetCats();
    if (cats.empty()) {
        return;
    }
    auto at = std::find(cats.begin(), cats.end(), sheet_cat);
    int k = at == cats.end() ? 0 : static_cast<int>(at - cats.begin());
    k = std::clamp(k + dir, 0, static_cast<int>(cats.size()) - 1);
    if (cats[k] != sheet_cat) {
        sheet_cat = cats[k];
        sheet_cursor = 0;
    }
}

void App::LookAtPatches() {
    patch_folders.clear();
    kaihen_patches.clear();
    build_ids.clear();
    const Game* game = Selected();
    if (!game || game->id.empty()) {
        return;
    }
    build_ids = GameBuildIds(*game);
    patch_folders = PatchFolders(game->Folder() + "/exefs_patches", build_ids, true);
    if (StartsLayered(*game)) {
        // (kaiHEN's own, which it applies to every title it starts: those for this game, when its modules are known; all of
        // them when they aren't. nx2-flow/ is the copy of a game's own patches made while it runs)
        for (PatchFolder& p : PatchFolders(kKaihenPatches, build_ids, false)) {
            if (p.name != "nx2-flow" && (build_ids.empty() || p.matching != 0)) {
                kaihen_patches.push_back(std::move(p));
            }
        }
    }
}

void App::SwitchPatch(bool kaihen, int index) {
    std::vector<PatchFolder>& list = kaihen ? kaihen_patches : patch_folders;
    if (index < 0 || index >= static_cast<int>(list.size())) {
        return;
    }
    const PatchFolder p = list[static_cast<std::size_t>(index)];
    const bool on = !(p.on > 0 && p.off == 0); // (mixed or off: all on)
    const std::string name = p.name.empty() ? std::string{"Loose patches"} : p.name;
    std::string why;
    bool ok = true;
    std::string turned_off;
    if (on && !p.group.empty()) {
        // one of its group at a time: the others turned off first
        for (const PatchFolder& other : list) {
            if (other.path != p.path && other.on > 0 && LowerCase(other.group) == LowerCase(p.group)) {
                if (SwitchPatches(other, false, why)) {
                    turned_off += (turned_off.empty() ? "" : ", ") + other.name;
                } else {
                    ok = false;
                }
            }
        }
    }
    if (!SwitchPatches(p, on, why)) {
        ok = false;
    }
    LookAtPatches();
    if (!ok) {
        Notice("Patch not switched: " + why, true);
    } else if (!turned_off.empty()) {
        Notice(name + " on; " + turned_off + " off (one " + p.group + " patch at a time)");
    } else {
        Notice(name + (on ? " on" : " off"));
    }
}

std::vector<App::Row> App::SheetRows() {
    std::vector<Row> rows;
    const Game* game = Selected();
    if (!game) {
        return rows;
    }
    const auto add = [&](int cat, int id, Row row) {
#ifdef NX2FLOW_SWITCH1
        // (a 32-bit game through Atmosphère: kaiHEN's own options and patches aren't Atmosphère's, and the game's own main.npdm
        // is used as it is: not shown)
        if (id == kSheetStandin || id == kSheetWhole || id == kSheetSdSaves || id == kSheetGpu ||
            (id >= kSheetKaiItem && id < kSheetKaiItem + 100)) {
            return;
        }
#endif
        row.cat = cat;
        row.id = id;
        rows.push_back(std::move(row));
    };
    // (a patch folder's row: on, off, or some of its files of each)
    const auto patch_row = [](const PatchFolder& p, bool kaihen) {
        Row row;
        const int total = p.on + p.off;
        row.label = kaihen ? "kaiHEN patch: " + p.name : p.name.empty() ? std::string{"Patches in exefs_patches/"} : "Patch: " + p.name;
        row.value = p.off == 0 ? "On" : p.on == 0 ? "Off" : "Some on (" + std::to_string(p.on) + " of " + std::to_string(total) + ")";
        row.arrows = true;
        row.check = p.on > 0 && p.off == 0;
        std::string help;
        if (p.matching == 0) {
            help = "NOT FOR THIS VERSION: none of its files is named for this game's modules, so it changes nothing. ";
        }
        if (!p.group.empty()) {
            help += "One " + p.group + " patch at a time: turning this on turns the others off. ";
        }
        help += Count(static_cast<std::size_t>(total), "patch file", "patch files") + " in " + p.path + "/ (Off renames them to .ips.off). ";
        help += kaihen ? "kaiHEN applies it to every title it starts that it is made for, not only through nx2-flow."
                       : "Used by the game loader and, through LayeredFS, by kaiHEN (copied to " + std::string{kKaihenPatches} + "/nx2-flow/).";
        row.help = help;
        return row;
    };

    if (game->form == Game::Form::Plugin) {
        // (a plugin's game: the options its plugin offers, written for its program as it starts; and its Start button)
        const Plugins::Plugin* p = Plugins::Find(plugins, game->plugin);
        if (p) {
            std::string group;
            for (std::size_t k = 0; k < p->options.size() && k < 100; ++k) {
                const Plugins::Plugin::Option& o = p->options[k];
                const std::string now = Plugins::OptionValue(o, game_cfg);
                // (where it goes: the file of the game's options, or the program's arguments)
                std::string where;
                if (!o.section.empty()) {
                    where = "[" + o.section + "] " + o.ini_key;
                }
                if (!o.argument.empty()) {
                    where += (where.empty() ? "" : ", and ") + o.argument;
                }
                std::string help = o.help.empty() ? std::string{} : o.help + " ";
                help += o.type == "text"     ? "A types it; nothing: "
                        : o.type == "number" ? "Left and right change it, A types it (" + Plugins::OptionShown(o, std::to_string(static_cast<long long>(o.min))) + " to " +
                                                   std::to_string(static_cast<long long>(o.max)) + "); "
                                             : "";
                help += "Program's own: what " + p->name + "'s program has for it. Another value is given to it for this game only (" +
                        where + ").";
                // (a group's heading: its first option's label says it)
                const std::string in = o.group.empty() ? std::string{} : o.group;
                std::string label = o.label;
                if (!in.empty() && in != group) {
                    label = in + ": " + label;
                }
                group = in;
                add(kCatStart, kSheetPluginItem + static_cast<int>(k),
                    {label, Plugins::OptionShown(o, now), help, o.type != "text"});
            }
        }
        Row go{"START GAME", "", "", false};
        go.primary = true;
        go.help = p && !p->error.empty() ? p->error : "Starts it with " + game->launcher + ".";
        add(kCatStart, kSheetGo, std::move(go));
        add(kCatLibrary, kSheetPlace, {"Views and folders", "A", "Add or remove this game from custom views and folders."});
        for (Row& row : NameAndCoverRows(*game)) {
            rows.push_back(std::move(row));
        }
        return rows;
    }
    if (game->form == Game::Form::Installed) {
        // (a title installed on the console: it starts as itself, so only its mods and its saved data are to choose)
        const bool on = Value(game_cfg, "mods") != "off";
        add(kCatMods, kSheetModsOn,
            {"Mods", on ? "On" : "Off",
             "Lays mods over this title's own files through kaiHEN LayeredFS when it starts: " + game->Folder() +
                 "/mods, or the sets checked below (" + game->Folder() + "/modsets/<name>). The title's code and files are never replaced. "
                 "Mods already in kaiHEN's own folder for it are set aside while nx2-flow's are in place.",
             true});
        const std::vector<std::string> checked = mods_checked(Value(game_cfg, "modson"));
        for (std::size_t k = 0; k < mod_sets.size(); ++k) {
            const bool set_on = std::find(checked.begin(), checked.end(), mod_sets[k]) != checked.end();
            Row mod{"Mod: " + mod_sets[k], !on ? "Off" : set_on ? "On" : "Off",
                    "Overlays /modsets/" + mod_sets[k] + " via LayeredFS. Lower checked mods override higher ones.", true};
            mod.check = set_on && on;
            add(kCatMods, kSheetModItem + static_cast<int>(k), std::move(mod));
        }
        const std::string slot = SlotInUse();
        add(kCatSaves, kSheetSaves,
            {"Saved data", slot == kConsoleSlot ? "Console saves" : slot,
             "Console saves: the title's own, as they are. Or copy them to the card as a slot, and start the title with a slot "
             "swapped in (the console's own come back when nx2-flow opens again)."});
        add(kCatLibrary, kSheetPlace, {"Views and folders", "A", "Add or remove this title from custom views and folders."});
        for (Row& row : NameAndCoverRows(*game)) {
            rows.push_back(std::move(row));
        }
        return rows;
    }
    const std::string folder = game->Folder();
    const int game_kind = game->kind ? game->kind : 1;
    const bool layered = StartsLayered(*game);
    const bool self = layered && preview.ok && preview.self; // (in place of its own installed copy)

    // ---- Start: how the game starts, first of all; then what that way of starting takes
    const bool only_layered = !ByLoader(*game) && !game->Remote();
    const std::string said = Value(game_cfg, "start");
    std::string start = game->Remote()    ? "Game loader"
                        : only_layered    ? "LayeredFS"
                        : said.empty()    ? std::string{"Default ("} + (DefaultLayered(*game) ? "LayeredFS)" : "Game loader)")
                        : said == "layered" ? "LayeredFS"
                                            : "Game loader";
    std::string start_help = only_layered
#ifdef NX2FLOW_SWITCH1
                                 ? "A 32-bit game: the game loader runs 64-bit games only, so it is unpacked once and runs in place of an "
                                   "installed title through Atmosphère's contents folder (no overlay)."
#else
                                 ? "Runs in place of an installed title via kaiHEN LayeredFS."
#endif
                                 : game->Remote()
                                     ? "Read straight from where it is, with the game loader. For LayeredFS, copy it to the SD card."
                                 : game->form == Game::Form::Nsp
                                     ? "Game loader: straight from the .nsp or .xci file (and its update beside it), through the Switch 2's compatibility "
                                       "modules in /nx2-flow/compat/. LayeredFS: in place of an installed title (unpacks once), for a game that fails "
                                       "with the game loader."
                                 : game->form == Game::Form::Folder && !LoaderDup(*game)
                                     ? "Game loader: reads exefs/ and romfs.bin where they are (a Switch game's through the Switch 2's compatibility "
                                       "modules in /nx2-flow/compat/). LayeredFS: in place of an installed title, for a game that fails with the "
                                       "game loader."
                                 : game->form == Game::Form::Folder && LoaderDup(*game)->form == Game::Form::Nsp
                                     ? "Game loader: from the game's own file beside this folder. LayeredFS: in place of an installed title, for a game "
                                       "that fails with the game loader."
                                     : "Game loader: straight from its file. LayeredFS: in place of an installed title (unpacks once), for a game that "
                                       "fails with the game loader.";
    if (!lfs.usable) {
        start_help += " " + lfs.why;
    }
    start_help += " The other options follow from this one.";
    add(kCatStart, kSheetStart, {"Start with", start, start_help, !only_layered && !game->Remote()});
    const bool standin_now = standin_on(Value(game_cfg, "standin"), game_kind);
    if (layered) {
        std::string donor = Value(game_cfg, "donor"), donor_said = "Automatic";
        if (donor == "current") {
            donor_said = "Current host title";
        } else if (donor == "random") {
            donor_said = "Random";
        } else if (donor.size() == 16) {
            donor_said = donor;
            for (const auto& [id, name] : donors) {
                if (id == std::strtoull(donor.c_str(), nullptr, 16)) {
                    donor_said = name;
                }
            }
        }
        const char* kind_rule = game->kind == 2   ? "Requires a native Switch 2 title."
                                : game->kind == 3 ? "Requires a Switch 2 Edition or 64-bit Switch 1 title."
#ifdef NX2FLOW_SWITCH1
                                : game->kind == 4 ? "Any installed Switch title with a RomFS of its own (most games): Atmosphère makes the process from this game's main.npdm. A prepared game's saves stay in its slot on the card (Saves on the card); an unpacked one's are swapped into that title's while it runs."
#endif
                                : game->kind == 4 ? "Requires a 32-bit Switch 1 title with matching address space (or a 64-bit Switch 1 title with a scanned main.npdm on kaiHEN 20261201+). Never a native Switch 2 title or a Switch 2 Edition."
                                                  : "Requires a Switch 1 title.";
        add(kCatStart, kSheetDonor,
            {"In place of", donor_said,
             std::string{"Installed donor title replaced at launch. With Saves on the card off, its saves are swapped with the game's "
                         "while it runs and restored when nx2-flow reopens. "} + kind_rule,
             true});
        add(kCatStart, kSheetSelf,
            {"May replace its own copy", Value(game_cfg, "self") == "off" ? "No" : "Yes",
             "Allow running over this game's own installed copy. It then uses the installed update, DLC and saves, which may not match "
             "the version unpacked here.",
             true});
        add(kCatStart, kSheetStandin,
            {"Service stand-in",
             self ? "Not used (in place of itself)" : standin_now ? (game_kind == 4 ? "On (32-bit module)" : "On") : "Off",
             game_kind == 4 ? "IF THE GAME CLOSES WITH AN ERROR ON LAUNCH, SET THIS TO OFF. A 32-bit module that enables Saves on the card; "
                              "turning it Off swaps saves with the donor title instead."
                            : "IF THE GAME CLOSES WITH AN ERROR ON LAUNCH, SET THIS TO OFF. Provides missing system services and enables "
                              "Saves on the card; turning it Off swaps saves with the donor title instead.",
             true});
        const std::string whole = Value(game_cfg, "whole");
        add(kCatStart, kSheetWhole,
            {"Whole RomFS",
             whole.empty() ? std::string{"Default ("} + (whole_romfs ? "On)" : "Off)") : whole == "on" ? "On" : "Off", kWholeHelp, true});
        if (game_kind == 4) {
            // (a 32-bit game's overlay: the 32-bit module ovl32, put in its code at the start (lfs_run.c), with these options)
            const std::string ov = Value(game_cfg, "overlay");
            add(kCatOverlay, kSheetOverlay,
                {"Overlay", ov.empty() ? "Default (On)" : ov == "on" ? "On" : "Off",
                 "Hold + and - for two seconds in the game (or the buttons of Settings > Overlay buttons): frame rate limit, console mode, "
                 "CPU boost and the performance panel. A 32-bit module: what needs the game loader (refresh rate, VRR, FSR, resolution) "
                 "isn't there. On by default."
                 "\x02Set it to Off if the game stutters or closes.",
                 true});
            if (ov != "off") {
                for (int k = 0; k < kCfgCount; ++k) {
                    const CfgOption& o = kCfgOptions[k];
                    if (For32Bit(o) && OnThisConsole(o)) {
                        const int at = CfgChoice(game_cfg, o);
                        add(o.cat, kSheetCfgItem + k, {o.label, at < 0 ? Value(game_cfg, o.key) : o.shown[at], Help32Bit(o), true});
                    }
                }
            }
        }
    } else {
        const std::string lang = Value(game_cfg, "language");
        add(kCatStart, kSheetLanguage,
            {"Game language", lang.empty() ? "Default (" + GameLanguageName(game_language) + ")" : GameLanguageName(lang),
             "The language this game is told the console has. Default: the one in Settings. System: what the game nx2-flow is open over "
             "answers. The game must have the language.",
             true});
        // (the game loader's overlay: on by default for a Switch game, off for a Switch 2 game's)
        const bool s1 = !IsSwitch2(*game) || Exists(folder + "/compat");
        const std::string ov = Value(game_cfg, "overlay");
        for (int k = 0; k < kCfgCount; ++k) {
            const CfgOption& o = kCfgOptions[k];
            if (o.cat == kCatPerf && (s1 || !o.switch1_only) && OnThisConsole(o)) {
                const int at = CfgChoice(game_cfg, o);
                add(kCatPerf, kSheetCfgItem + k, {o.label, at < 0 ? Value(game_cfg, o.key) : o.shown[at], o.help, true});
            }
        }
        add(kCatPerf, kSheetPerfReset,
            {"Restore defaults", "A",
             std::string{"All the options of this page back to their defaults. Nothing else of the game is changed."} +
                 (s1 ? "" : "\x02Switch 2 games: few have been tried with these options. Change one at a time, and come back here if the game "
                            "misbehaves.")});
        add(kCatOverlay, kSheetOverlay,
            {"Overlay",
             ov.empty() ? std::string{"Default ("} + (s1 ? "On)" : "Off)") : ov == "on" ? "On" : "Off",
             s1 ? "Hold + and - for two seconds in the game: frame rate, console mode, VRR and the performance panel. On by default "
                  "for Switch games."
                : "Hold + and - for two seconds in the game: frame rate, console mode, VRR and the performance panel. Off by default "
                  "for Switch 2 games."
                  "\x02\x03" + OverlayRiskSeen(*game) + " Set it back to Off if the game stutters or closes.",
             true});
        // (the panel's choices, while the overlay is on: off, it shows nothing)
        if (ov == "on" || (ov.empty() && s1)) {
            for (int k = 0; k < kCfgCount; ++k) {
                const CfgOption& o = kCfgOptions[k];
                if (o.cat == kCatOverlay) {
                    const int at = CfgChoice(game_cfg, o);
                    add(kCatOverlay, kSheetCfgItem + k, {o.label, at < 0 ? Value(game_cfg, o.key) : o.shown[at], o.help, true});
                }
            }
        }
    }
    if (!layered || game_kind != 4) {
        // (given by the game loader, or through LayeredFS by the stand-in module)
        const bool dlc_on = Value(game_cfg, layered ? "aoc" : "dlc") != "off";
        add(kCatStart, kSheetDlc,
            {"Add-on content (DLC)", layered && !standin_now ? "The donor title's" : dlc_on ? "On" : "Off",
             layered ? "Gives the game the DLC unpacked in its folder (aoc/), through the Service stand-in. Off: it sees the donor title's DLC, if "
                       "that has any."
                     : "Gives the game the DLC in its own file, or beside it. Off: it is told it has none.",
             !layered || standin_now});
    }
    {
        // (the button of the page: A on it, or + anywhere in the options, starts the game)
        Row go{"START GAME", "", "", false};
        go.primary = true;
        if (!layered) {
            go.help = "Starts the game with the game loader.";
        } else if (!lfs.usable) {
            go.help = "LayeredFS unavailable: " + lfs.why;
        } else if (!preview.ok) {
            go.help = "Cannot start. " + preview.why;
        } else if (preview.self) {
            go.help = Value(game_cfg, "selfsave").empty() ? "Starts over this game's own installed copy using its console saves."
                                                          : "Starts over this game's own installed copy using the selected SD save slot.";
        } else {
            bool saves_on_card = standin_now && Value(game_cfg, "sdsaves") != "off";
#ifdef NX2FLOW_SWITCH1
            saves_on_card = saves_on_card && game->prepared;  // (a prepared 32-bit game's: served by its module, rom32)
#endif
            go.help = "Starts in place of " + preview.name + (preview.random ? " (or another random donor)" : "") +
                      (saves_on_card ? " with SD card saves (donor saves untouched)." : " by swapping saves with the donor.");
        }
        add(kCatStart, kSheetGo, std::move(go));
    }

    // ---- Mods: the files laid over the game's, its code mods, and its patches, each switched here
    const bool mods_on = Value(game_cfg, "mods") != "off";
    add(kCatMods, kSheetModsOn,
        {"Mods", mods_on ? "On" : "Off",
         "Loads the mod set's files for this game. Off: the game starts with its own files only and no mod code is loaded; the mod set "
         "is kept. ExeFS patches are switched one by one below.",
         true});
    const std::string set = Value(game_cfg, "modset");
    const bool there = set.empty() || std::find(mod_sets.begin(), mod_sets.end(), set) != mod_sets.end();
    add(kCatMods, kSheetMods,
        {"Mod set", set.empty() ? "mods (default)" : there ? set : set + " (missing)", "Active mod folder (" + folder + "/mods or /modsets/<name>).",
         true});
    const std::vector<std::string> checked = mods_checked(Value(game_cfg, "modson"));
    {
        // (a row for each mod set, to check several at once)
        for (std::size_t k = 0; k < mod_sets.size(); ++k) {
            const bool on = std::find(checked.begin(), checked.end(), mod_sets[k]) != checked.end();
            Row mod{"Mod: " + mod_sets[k], !mods_on ? "Off" : on ? "On" : "Off",
                    "Lays /modsets/" + mod_sets[k] + " over the game's files. Several can be on, in place of the mod set above: of two that "
                    "have the same file, the lower one's is used.", true};
            mod.check = on && mods_on;
            add(kCatMods, kSheetModItem + static_cast<int>(k), std::move(mod));
        }
    }
    if (!layered) {
        // (the set's Code/ folder: hook files, .nxh, code made for one game and one version of it that the loader maps as the game starts)
        long hook_files = 0;
        for (const std::string& one : checked.empty() ? std::vector<std::string>{set} : checked) {
            std::vector<std::string> code_files;
            ListFolders(folder_of_set(*game, one) + "/Code", &code_files);
            hook_files += std::count_if(code_files.begin(), code_files.end(), [](const std::string& name) {
                return name.size() > 4 && name.compare(name.size() - 4, 4, ".nxh") == 0;
            });
        }
        const bool hooks_on = Value(game_cfg, "hooks") != "off";
        const std::string files_said = hook_files == 0 ? "none" : std::to_string(hook_files) + (hook_files == 1 ? " file" : " files");
        add(kCatMods, kSheetHooks,
            {"Code mods", !mods_on ? "Off" : (hooks_on ? "On (" : "Off (") + files_said + ")",
             "Loads .nxh code hooks from the Code/ folder of the mods in use. They must be made for this game and this version of it.",
             true});
    }
    for (std::size_t k = 0; k < patch_folders.size() && k < 100; ++k) {
        add(kCatMods, kSheetPatchItem + static_cast<int>(k), patch_row(patch_folders[k], false));
    }
    for (std::size_t k = 0; k < kaihen_patches.size() && k < 100; ++k) {
        add(kCatMods, kSheetKaiItem + static_cast<int>(k), patch_row(kaihen_patches[k], true));
    }
    if (patch_folders.empty()) {
        add(kCatMods, kSheetNoPatches,
            {"ExeFS patches", "None",
             "IPS patches for the game's code go in " + folder + "/exefs_patches/<name>/<build id>.ips (or .ips32), one folder for each "
             "patch: each folder is then switched on or off here."});
    }

    // ---- Saved data
    {
        Row saves{"Saved data", SlotInUse(), "Active SD card save slot (" + SlotDir(*game, SlotInUse()) + "/). Left and right switch slots; A manages them.",
                  true};
        if (self) {
            // (in place of itself: its saves on the console are its own; a slot of the card only if chosen for that)
            const std::string self_save = Value(game_cfg, "selfsave");
            saves.label = "Saves (own copy)";
            saves.value = self_save.empty() ? "Console saves" : "Slot " + self_save;
            saves.help = "Console saves (recommended): the installed copy's own. With an SD card slot, the console's saves are set aside and "
                         "restored the next time nx2-flow opens.";
        }
        add(kCatSaves, kSheetSaves, std::move(saves));
    }
    if (layered) {
        // (through LayeredFS: the game's saves read and written straight in its slot on the card, or swapped with the title's)
        add(kCatSaves, kSheetSdSaves,
            {"Saves on the card",
             self ? "Not used (in place of itself)" : !standin_now ? "Off (requires stand-in)" : Value(game_cfg, "sdsaves") == "off" ? "Off" : "On",
             "Reads and writes saves directly in " + SlotDir(*game, SlotInUse()) +
                 "/ without touching donor saves (requires kaiHEN 20261201+ with the modified HEN and Service stand-in; for a 32-bit game, its "
                 "32-bit module). Set it to Off if a game has trouble saving.",
             standin_now});
    }

    // ---- Troubleshooting
    add(kCatTrouble, kSheetLog,
        {"Detailed log", Exists(folder + "/debug") ? "On" : "Off", "Logs every system call for troubleshooting. Slows down loading.", true});
    const bool has_crash = Exists(folder + "/crash.txt");
    const bool has_log = Exists(folder + "/log.txt");
    if (has_crash || has_log) {
        add(kCatTrouble, kSheetViewLog,
            {has_crash ? "View crash log" : "View last log", has_crash ? "crash.txt" : "log.txt",
             has_crash && has_log ? "Open crash.txt on screen (press X inside to view log.txt)." : "Open log on screen."});
    }
    if ((game->form == Game::Form::Nup && !game->Remote()) || NupDup(*game)) {
        add(kCatTrouble, kSheetCheck, {"Check file", "A", "Reads the whole NUP file and says whether it is complete and how it is packed."});
    }
    if (!layered) {
        std::string advanced;
        if (const std::string memory = Value(game_cfg, "memory"); !memory.empty()) {
            advanced = memory + " MB RAM";
        }
        if (const std::string room = Value(game_cfg, "room"); !room.empty()) {
            advanced += (advanced.empty() ? "" : ", ") + room + " MB reserve";
        }
        add(kCatTrouble, kSheetAdvanced,
            {"Advanced", advanced.empty() ? "Automatic" : advanced, "Override reported RAM and loader memory reserve (game loader only)."});
    } else {
        const int gpu = GpuForced(Value(game_cfg, "gpu"));
        add(kCatTrouble, kSheetGpu,
            {"Graphics memory", gpu ? "Forced: " + std::to_string(gpu) + " MB" : std::string{"The game's own"},
             "Through LayeredFS, the title's main.npdm gets the game's graphics memory (its word 0x10) where the game's is "
             "larger: the game's own, the default. Forced: exactly that many MB, larger or smaller, in any title's place "
             "(kaiHEN 20261201 or later). Too little closes the game as it starts (at 1 MB a game did); nothing else is harmed.",
             true});
    }

    for (int k = 0; k < kCfgCount; ++k) {
        const CfgOption& o = kCfgOptions[k];
        if (o.cat == kCatTrouble) {
            const int at = CfgChoice(game_cfg, o);
            add(kCatTrouble, kSheetCfgItem + k, {o.label, at < 0 ? Value(game_cfg, o.key) : o.shown[at], o.help, true});
        }
    }

    // ---- Library
    add(kCatLibrary, kSheetPlace, {"Views and folders", "A", "Add or remove this game from custom views and folders."});
    for (Row& row : NameAndCoverRows(*game)) {
        rows.push_back(std::move(row));
    }
    return rows;
}

// A game's name (Library) and its cover (Covers), in every game's options.
std::vector<App::Row> App::NameAndCoverRows(const Game& game) {
    std::vector<Row> rows;
    const auto add = [&](int cat, int id, Row row) {
        row.cat = cat;
        row.id = id;
        rows.push_back(std::move(row));
    };
    const std::string own = game.own_title.empty() ? game.title : game.own_title;
    add(kCatLibrary, kSheetName,
        {"Name", game.title,
         std::string{"Its name on the shelf. A to type another; an empty one gives it back its own"} +
             (game.own_title.empty() ? std::string{" (it has it now)."} : ": " + own + ".") +
             " Its own is the one its data says (read with the keys for an NSP), else its file's name.",
         false});
    bool wrap = false;
    const std::string file = Covers::FileOf(game, wrap);
    add(kCatCovers, kSheetCoverNow,
        {"Cover", file.empty() ? std::string{"None (its icon)"} : wrap ? std::string{"Whole case"} : std::string{"Front"},
         file.empty() ? std::string{"No cover file for it in /nx2-flow/covers: its icon is shown."} : "The file: " + file + ".", false});
    if (game.form != Game::Form::Plugin) {
        const std::string code = Covers::CodeFor(game);
        add(kCatCovers, kSheetCoverCode,
            {"GameTDB code", code.empty() ? std::string{"Not known"} : code,
             "The code GameTDB files its covers under (five letters and digits, as in art.gametdb.com/switch/cover/US/<code>.jpg), "
             "kept in /nx2-flow/covers/ids.txt. Not known: looked up by its name when covers are downloaded (Settings, Covers: Find by "
             "name). A to type it; an empty one forgets it.",
             false});
    } else {
        const std::string code = Covers::CodeFor(game);
        add(kCatCovers, kSheetCoverCode,
            {"GameTDB code", code.empty() ? std::string{"Not known"} : code,
             game.cover_site.empty()
                 ? std::string{"Its plugin says of no GameTDB site for its games' covers (covers = in its file)."}
                 : (code == game.cover_code && !code.empty() ? std::string{"Read from its file. "}
                    : code.empty()                           ? std::string{"Not read from its file: looked up by its name when covers are downloaded. "}
                                                             : std::string{"Kept in /nx2-flow/covers/ids.txt. "}) +
                       "Its plugin's games are filed by it on GameTDB's " + game.cover_site + " site (art.gametdb.com/" + game.cover_site +
                       "/cover/US/<code>). A to type another; an empty one goes back to its file's.",
             false});
    }
    const std::string status = Covers::Status();
    add(kCatCovers, kSheetCoverGet,
        {"Download its cover", Covers::Downloading() ? "Working..." : "A",
         file.empty() ? "Its cover from GameTDB, if it has one. " + status : "It has one: Download it again, below, to replace it. " + status, false});
    add(kCatCovers, kSheetCoverForce,
        {"Download it again", Covers::Downloading() ? "Working..." : "A",
         "Its cover from GameTDB again, over the one it has (also one put there by hand), as Settings, Covers says (region, kind).",
         false});
    return rows;
}

void App::ChangeSheet(int row, int dir, bool press) {
    Game* game = Selected();
    if (!game) {
        return;
    }
    if (row >= kSheetPatchItem && row < kSheetPatchItem + 100) {
        SwitchPatch(false, row - kSheetPatchItem);
        return;
    }
    if (row >= kSheetKaiItem && row < kSheetKaiItem + 100) {
        SwitchPatch(true, row - kSheetKaiItem);
        return;
    }
    if (row >= kSheetPluginItem && row < kSheetPluginItem + 100 && game->form == Game::Form::Plugin) {
        // (a plugin's option: "Program's own", then each of its choices, round)
        const Plugins::Plugin* p = Plugins::Find(plugins, game->plugin);
        const std::size_t k = static_cast<std::size_t>(row - kSheetPluginItem);
        if (!p || k >= p->options.size()) {
            return;
        }
        const Plugins::Plugin::Option& o = p->options[k];
        const std::string key = Plugins::OptionKey(o);
        std::string now = Value(game_cfg, key.c_str());
        if (press && (o.type == "text" || o.type == "number")) {
            // (typed: nothing is the program's own again)
            std::string typed;
            if (!Platform::AskText(o.label, now, typed)) {
                return;
            }
            if (o.type == "number" && !typed.empty()) {
                char* end = nullptr;
                const double v = std::strtod(typed.c_str(), &end);
                if (end == typed.c_str() || v < o.min || v > o.max) {
                    Notice(o.label + ": a number from " + std::to_string(static_cast<long long>(o.min)) + " to " +
                               std::to_string(static_cast<long long>(o.max)),
                           true);
                    return;
                }
            }
            now = typed;
        } else if (o.type != "text") {
            now = Plugins::OptionNext(o, Plugins::OptionValue(o, game_cfg), dir < 0 ? -1 : 1);
            if (now.empty() && !o.fallback.empty()) {
                now = Plugins::OptionNext(o, now, dir < 0 ? -1 : 1); // (empty would show the default again)
            }
        } else {
            return;
        }
        if (now.empty()) {
            game_cfg.erase(key);
        } else {
            game_cfg[key] = now;
        }
        WriteGameCfg();
        return;
    }
    if (row >= kSheetCfgItem && row < kSheetCfgItem + kCfgCount) {
        const CfgOption& o = kCfgOptions[row - kSheetCfgItem];
        // (through LayeredFS only a 32-bit game's overlay options: its 32-bit module's, ovl32)
        const std::string key = o.key;
        if (StartsLayered(*game) && ((game->kind ? game->kind : 1) != 4 || !For32Bit(o))) {
            return;
        }
        const int at = std::max(0, CfgChoice(game_cfg, o));
        SetCfgChoice(game_cfg, o, (at + (dir < 0 ? o.count - 1 : 1)) % o.count);
        WriteGameCfg();
        return;
    }
    if (row == kSheetGpu) {
        constexpr int n = static_cast<int>(sizeof kGpuChoices / sizeof *kGpuChoices);
        const int now = GpuForced(Value(game_cfg, "gpu"));
        int k = 0;
        while (k < n && kGpuChoices[k] != now) {
            ++k;
        }
        const int to = kGpuChoices[((k == n ? 0 : k) + (dir < 0 ? n - 1 : 1)) % n];
        if (to) {
            game_cfg["gpu"] = std::to_string(to);
        } else {
            game_cfg.erase("gpu");
        }
        WriteGameCfg();
        return;
    }
    if (row == kSheetPerfReset) {
        if (!press) {
            return;
        }
        bool any = false;
        for (const CfgOption& o : kCfgOptions) {
            if (o.cat == kCatPerf) {
                any = game_cfg.erase(o.key) != 0 || any;
            }
        }
        if (any) {
            WriteGameCfg();
        }
        Notice(any ? "Performance options back to their defaults" : "The performance options are the defaults already");
        return;
    }
    if (row == kSheetDlc) {
        const bool layered = StartsLayered(*game);
        if (layered && !standin_on(Value(game_cfg, "standin"), game->kind ? game->kind : 1)) {
            return;
        }
        const char* key = layered ? "aoc" : "dlc";
        if (Value(game_cfg, key) == "off") {
            game_cfg.erase(key);
        } else {
            game_cfg[key] = "off";
        }
        WriteGameCfg();
        return;
    }
    if (row == kSheetLanguage) {
        const int now = std::max(0, GameLanguageAt(Value(game_cfg, "language")));
        const int to = (now + (dir < 0 ? kGameLanguageCount - 1 : 1)) % kGameLanguageCount;
        if (to) {
            game_cfg["language"] = kGameLanguages[to].code;
        } else {
            game_cfg.erase("language");
        }
        WriteGameCfg();
        return;
    }
    if (row == kSheetStandin) {
        const int kind = game->kind ? game->kind : 1;
        // (the other of what it is now; said in game.cfg only when it isn't the default for the game's kind)
        const bool to = !standin_on(Value(game_cfg, "standin"), kind);
        if (to == standin_default(kind)) {
            game_cfg.erase("standin");
        } else {
            game_cfg["standin"] = to ? "on" : "off";
        }
        WriteGameCfg();
        return;
    }
    if (row == kSheetSdSaves) {
        if (!standin_on(Value(game_cfg, "standin"), game->kind ? game->kind : 1)) {
            return;  // (locked while the stand-in is off)
        }
        if (Value(game_cfg, "sdsaves") == "off") {
            game_cfg.erase("sdsaves");
        } else {
            game_cfg["sdsaves"] = "off";
        }
        WriteGameCfg();
        return;
    }
    if (row >= kSheetModItem && row < kSheetModItem + static_cast<int>(mod_sets.size())) {
        // a mod checked or not: the names kept in the folder's order
        const std::string& name = mod_sets[static_cast<std::size_t>(row - kSheetModItem)];
        std::vector<std::string> checked = mods_checked(Value(game_cfg, "modson"));
        const auto found = std::find(checked.begin(), checked.end(), name);
        if (found != checked.end()) {
            checked.erase(found);
        } else {
            checked.push_back(name);
        }
        std::string said;
        for (const std::string& set : mod_sets) {
            if (std::find(checked.begin(), checked.end(), set) != checked.end()) {
                said += (said.empty() ? "" : "|") + set;
            }
        }
        if (said.empty()) {
            game_cfg.erase("modson");
        } else {
            game_cfg["modson"] = said;
            game_cfg.erase("mods");  // (checking one turns the mods on)
        }
        WriteGameCfg();
        return;
    }
    const std::string folder = game->Folder();
    switch (row) {
    case kSheetLog: {
        const std::string file = folder + "/debug";
        if (Exists(file)) {
            std::remove(OnCard(file).c_str());
        } else {
            MakeFolders(folder);
            if (std::FILE* f = std::fopen(OnCard(file).c_str(), "wb")) {
                std::fclose(f);
            } else {
                Notice("Could not write to SD card", true);
            }
        }
        break;
    }
    case kSheetModsOn:
    case kSheetHooks: {
        const char* key = row == kSheetModsOn ? "mods" : "hooks";
        if (Value(game_cfg, key) == "off") {
            game_cfg.erase(key);
        } else {
            game_cfg[key] = "off";
        }
        WriteGameCfg();
        break;
    }
    case kSheetMods: {
        std::vector<std::string> choices{""};
        choices.insert(choices.end(), mod_sets.begin(), mod_sets.end());
        const std::string now = Value(game_cfg, "modset");
        int at = 0;
        for (std::size_t k = 0; k < choices.size(); ++k) {
            if (choices[k] == now) {
                at = static_cast<int>(k);
            }
        }
        const int n = static_cast<int>(choices.size());
        game_cfg["modset"] = choices[(at + dir + n) % n];
        WriteGameCfg();
        break;
    }
    case kSheetSaves:
        if (!press) {
            // (Left and Right go through the slots; in place of itself, the console's saves first)
            LookAtSlots();
            const bool self = StartsLayered(*game) && preview.ok && preview.self;
            std::vector<std::string> choices;
            if (self) {
                choices.push_back("");
            }
            choices.insert(choices.end(), save_slots.begin(), save_slots.end());
            const char* key = self ? "selfsave" : "save";
            std::string now = Value(game_cfg, key);
            if (!self && now.empty()) {
                now = "default";
            }
            int at = 0;
            for (std::size_t k = 0; k < choices.size(); ++k) {
                if (choices[k] == now) {
                    at = static_cast<int>(k);
                }
            }
            const int n = static_cast<int>(choices.size());
            const std::string next = choices[(at + (dir < 0 ? -1 : 1) + n) % n];
            game_cfg[key] = !self && next == "default" ? "" : next;
            WriteGameCfg();
            game->slot = Value(game_cfg, "save"); // (the shelf says the slot in use)
            break;
        }
        LookAtSlots();
        saves_cursor = 0;
        for (std::size_t k = 0; k < save_slots.size(); ++k) {
            if (save_slots[k] == SlotInUse()) {
                saves_cursor = static_cast<int>(k);
            }
        }
        mode = Mode::Saves;
        break;
    case kSheetStart: {
        if (!ByLoader(*game) || game->Remote()) {
            break;
        }
        static const char* const choices[] = {"", "layered", "loader"};
        const std::string now = Value(game_cfg, "start");
        int at = now == "layered" ? 1 : now == "loader" ? 2 : 0;
        at = (at + (dir < 0 ? 2 : 1)) % 3;
        game_cfg["start"] = choices[at];
        WriteGameCfg();
        break;
    }
    case kSheetDonor: {
        if (!StartsLayered(*game)) {
            break;
        }
        if (!donors_asked) {
            LookAtDonors();
        }
        // Automatic, the title the menu is opened over, at random, then each title that fits
        std::vector<std::string> choices{"", "current", "random"};
        for (const auto& [id, name] : donors) {
            char hex[20];
            std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(id));
            choices.push_back(hex);
        }
        const std::string now = Value(game_cfg, "donor");
        int at = 0;
        for (std::size_t k = 0; k < choices.size(); ++k) {
            if (choices[k] == now) {
                at = static_cast<int>(k);
            }
        }
        const int n = static_cast<int>(choices.size());
        game_cfg["donor"] = choices[(at + (dir < 0 ? -1 : 1) + n) % n];
        WriteGameCfg();
        if (donors.empty() && lfs.usable) {
            Notice("No compatible donor title installed", true);
        }
        break;
    }
    case kSheetSelf:
        if (!StartsLayered(*game)) {
            break;
        }
        game_cfg["self"] = Value(game_cfg, "self") == "off" ? "" : "off";
        WriteGameCfg();
        donors_asked = false;
        break;
    case kSheetWhole: {
        if (!StartsLayered(*game)) {
            break;
        }
        static const char* const choices[] = {"", "on", "off"};
        const std::string now = Value(game_cfg, "whole");
        int at = now == "on" ? 1 : now == "off" ? 2 : 0;
        at = (at + (dir < 0 ? 2 : 1)) % 3;
        game_cfg["whole"] = choices[at];
        WriteGameCfg();
        break;
    }
    case kSheetAdvanced:
        if (press) {
            PutQuestion(Ask::OpenAdvanced, "Advanced options",
                        "Incorrect values can prevent games from starting. Press X in Advanced options to reset any setting to its "
                        "default.",
                        "Continue", "Back", true);
        }
        break;
    case kSheetViewLog:
        if (press) {
            OpenLogViewer(Exists(folder + "/crash.txt"));
        }
        break;
    case kSheetCheck:
        if (press) {
            BeginHealthCheck();
        }
        break;
    case kSheetPlace:
        if (press) {
            OpenPlace();
        }
        break;
    case kSheetName:
        if (press) {
            if (Game* g = Selected()) {
                std::string name;
                if (Platform::AskText("Game name", g->title, name) && name != g->title) {
                    const std::string own = g->own_title.empty() ? g->title : g->own_title;
                    if (!GiveName(*g, name)) {
                        Notice("Could not save the name on the SD card", true);
                        break;
                    }
                    const std::string keep = g->path;
                    Rescan(); // (its new name everywhere it is listed, and its place in the order by name)
                    Notice(name.empty() || name == own ? "Its own name back: " + own : "Renamed to " + name);
                    (void)keep;
                }
            }
        }
        break;
    case kSheetCoverCode:
        if (press) {
            if (Game* g = Selected(); g && (g->form != Game::Form::Plugin || !g->cover_site.empty())) {
                std::string code;
                if (Platform::AskText("GameTDB code", Covers::CodeFor(*g), code)) {
                    std::string clean;
                    for (const char ch : code) {
                        if (std::isalnum(static_cast<unsigned char>(ch))) {
                            clean += static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                        }
                    }
                    Notice(!Covers::SetCode(*g, clean) ? std::string{"Could not save it in /nx2-flow/covers/ids.txt"}
                           : clean.empty()             ? std::string{"Code forgotten: looked up by its name next time"}
                                                       : "GameTDB code " + clean + ": Download it again for its cover");
                }
            }
        }
        break;
    case kSheetCoverGet:
    case kSheetCoverForce:
        if (press) {
            if (Game* g = Selected()) {
                Covers::SetBackgroundFolders(BackgroundFolders());
                if (!Covers::StartDownload({*g}, row == kSheetCoverForce)) {
                    const std::string said = Covers::Status();
                    Notice(said, said.rfind("Every game", 0) != 0);
                } else {
                    Notice("Downloading its cover...");
                }
            }
        }
        break;
    case kSheetOverlay: {
        if (StartsLayered(*game) && (game->kind ? game->kind : 1) != 4) {
            break;  // (through LayeredFS, only a 32-bit game has one: the 32-bit module's)
        }
        static const char* const choices[] = {"", "on", "off"};
        const std::string now = Value(game_cfg, "overlay");
        int at = now == "on" ? 1 : now == "off" ? 2 : 0;
        at = (at + (dir < 0 ? 2 : 1)) % 3;
        // (on, for a Switch 2 game too: its help says in red what its last run says of its memory)
        game_cfg["overlay"] = choices[at];
        WriteGameCfg();
        break;
    }
    default:
        break;
    }
}

Request App::SheetStart() {
    Game* game = Selected();
    if (!game) {
        return {};
    }
    const bool seen = sheet_cat == kCatStart; // (the Start page says what a start through LayeredFS would do, its warnings too)
    mode = Mode::Shelf;
    zoom = 0.0f;
    zoom_out = false;
    if (StartsLayered(*game) && lfs.usable && seen) {
        PrestartStart();
        return {};
    }
    return StartGame(*game);
}

Request App::UpdateSheet(const Input& in) {
    const std::vector<int> cats = SheetCats();
    if (!cats.empty() && std::find(cats.begin(), cats.end(), sheet_cat) == cats.end()) {
        sheet_cat = cats.front();
        sheet_cursor = 0;
    }
    const std::vector<Row> rows = SheetPage();
    const int count = static_cast<int>(rows.size());
    if (count > 0 && sheet_cursor >= count) {
        sheet_cursor = count - 1;
    }
    if (in.y || in.b && (modern_now || sheet_on_cats)) {
        mode = sheet_back; // (back where they were opened from: the shelf, or the game's case brought forward)
        return {};
    }
    if (modern_now) {
        sheet_on_cats = false;
    }
    if (in.b) {
        sheet_on_cats = true; // (from the rows, B goes to the categories first)
        return {};
    }
    if (in.l || in.r || in.zl || in.zr) {
        StepSheetCat(in.r || in.zr ? 1 : -1);
        return {};
    }
    if (in.plus) {
        return SheetStart();
    }
    if (in.x) {
        const Game* game = Selected();
        if (game && sheet_cat == kCatStart && StartsLayered(*game) && preview.ok && preview.small) {
            PutQuestion(Ask::Enlarge, "Expand donor save data?", kEnlargeText, "", "No", true);
            ask_x = "Yes, expand";
        } else if (game && (game->form == Game::Form::Nup || NupDup(*game))) {
            BeginHealthCheck();
        }
        return {};
    }
    const Settings before = game_cfg;
    if (sheet_on_cats) {
        if (in.up) {
            StepSheetCat(-1);
        }
        if (in.down) {
            StepSheetCat(1);
        }
        if (in.a || in.right) {
            sheet_on_cats = false;
            sheet_cursor = 0;
        }
        return {};
    }
    if (in.up && sheet_cursor > 0) {
        --sheet_cursor;
    }
    if (in.down && sheet_cursor < count - 1) {
        ++sheet_cursor;
    }
    const Row* row = sheet_cursor < count ? &rows[sheet_cursor] : nullptr;
    const int id = row ? row->id : -1;
    if (in.a && id == kSheetGo) {
        return SheetStart();
    }
    if (in.left) {
        if (row && row->arrows) {
            ChangeSheet(id, -1, false);
        } else if (!modern_now) {
            sheet_on_cats = true; // (a row that changes with A alone: left goes to the categories)
        }
    }
    if (in.right) {
        ChangeSheet(id, 1, false);
    }
    if (in.a) {
        ChangeSheet(id, 1, true);
    }
    if (mode != Mode::Sheet) {
        return {};
    }
    if (Value(before, "start") != Value(game_cfg, "start")) {
        LookAtPatches(); // (kaiHEN's own patches are listed for a start through LayeredFS only)
    }
    // (what a start through LayeredFS would do, asked again when the way, the title, the saves or the stand-in changed)
    for (const char* key : {"start", "donor", "save", "selfsave", "standin", "sdsaves", "self"}) {
        if (Value(before, key) != Value(game_cfg, key)) {
            RefreshPreview();
            break;
        }
    }
    return {};
}

void App::BeginHealthCheck() {
    const Game* game = Selected();
    if (!game || (game->form != Game::Form::Nup && !NupDup(*game))) {
        return;
    }
    health_pending = true;
    busy = "Checking file...";
}

void App::FinishHealthCheck() {
    health_pending = false;
    busy.clear();
    const Game* game = Selected();
    const Game* nup = game ? (game->form == Game::Form::Nup ? game : NupDup(*game)) : nullptr;
    if (!nup) {
        return;
    }
    health_report = Nup::CheckHealth(NupPartsOf(*nup));
    mode = Mode::Health;
}

void App::UpdateHealth(const Input& in) {
    if (in.b || in.y) {
        mode = Mode::Sheet;
    }
}

void App::OpenLogViewer(bool crash) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    const std::string folder = game->Folder();
    const bool has_crash = Exists(folder + "/crash.txt");
    const bool has_log = Exists(folder + "/log.txt");
    log_is_crash = crash && has_crash;
    log_can_switch = has_crash && has_log;
    log_card_path = folder + (log_is_crash ? "/crash.txt" : "/log.txt");
    log_preview = ReadLogPreview(OnCard(log_card_path));
    log_wrapped = WrapLogLines(font, log_preview.lines, 15, 1140 - 96);
    const int max_scroll = std::max(0, static_cast<int>(log_wrapped.size()) - kLogVisible);
    // Start at the top for crash.txt (summary header first) and at the tail for log.txt.
    log_scroll = log_is_crash ? 0 : max_scroll;
    mode = Mode::LogViewer;
}

void App::UpdateLogViewer(const Input& in) {
    if (in.b) {
        mode = Mode::Sheet;
        return;
    }
    if (in.x && log_can_switch) {
        OpenLogViewer(!log_is_crash);
        return;
    }
    const int max_scroll = std::max(0, static_cast<int>(log_wrapped.size()) - kLogVisible);
    if (in.up && log_scroll > 0) {
        --log_scroll;
    }
    if (in.down && log_scroll < max_scroll) {
        ++log_scroll;
    }
    constexpr int page = kLogVisible - 2;
    if (in.l || in.zl || in.left) {
        log_scroll = std::max(0, log_scroll - page);
    }
    if (in.r || in.zr || in.right) {
        log_scroll = std::min(max_scroll, log_scroll + page);
    }
}

std::vector<App::Row> App::AdvancedRows() {
    std::vector<Row> rows;
    const std::string memory = Value(game_cfg, "memory");
    // (what the game loader told the game at its last start, and what it learned: told-last and told-learned, the loader's)
    std::string last, learned;
    bool short_of = false;
    if (const Game* game = Selected()) {
        const Settings told = ReadSettings(game->Folder() + "/told-last");
        last = Value(told, "mb");
        short_of = Value(told, "short") == "1";
        learned = Value(ReadSettings(game->Folder() + "/told-learned"), "mb");
    }
    std::string shown;
    if (!memory.empty()) {
        shown = memory + " MB" + (!last.empty() && last != memory ? " (last start: " + last + " MB)" : "");
    } else if (!learned.empty()) {
        shown = "Automatic (" + learned + " MB learned)";
    } else {
        shown = last.empty() ? "Automatic" : "Automatic (last start: " + last + " MB)";
    }
    if (short_of) {
        shown += ", ran short";  // (the last start had a mapping refused for lack of memory: told of more than there was)
    }
    rows.push_back({"Reported RAM", shown,
                    "Memory reported to the game (" + std::to_string(kMemoryLow) + "-" + std::to_string(kMemoryHigh) +
                        " MB). Automatic is right for nearly every game. \"Ran short\" means the last run exhausted real host RAM.",
                    true});
    const std::string room = Value(game_cfg, "room");
    rows.push_back({"Loader memory reserve", room.empty() ? "Automatic (" + std::to_string(kRoomDefault) + " MB)" : room + " MB",
                    "RAM reserved for the direct NUP loader (" + std::to_string(kRoomLow) + "-" + std::to_string(kRoomHigh) + " MB).",
                    true});
    rows.push_back({"Auto-raise RAM on stall", Value(game_cfg, "memory_learn") == "on" ? "On" : "Off",
                    "Automatically report more RAM (8992 MB, then 9600 MB) on next launch if startup stalls on a black screen.",
                    true});
    return rows;
}

void App::ChangeAdvanced(int row, int dir) {
    if (row == kAdvancedLearn) {
        // (off by default: on, a start that stands still with no picture is told of more memory the next time)
        const bool on = Value(game_cfg, "memory_learn") == "on";
        if (dir == 0) {
            bool forgot = false;
            if (const Game* game = Selected()) {
                forgot = std::remove(OnCard(game->Folder() + "/told-learned").c_str()) == 0;
            }
            if (!on) {
                if (forgot) {
                    Notice("Cleared learned RAM value");
                }
                return;
            }
            game_cfg["memory_learn"].clear();
            WriteGameCfg();
            Notice("Auto-raise RAM reset to Off");
            return;
        }
        game_cfg["memory_learn"] = on ? "" : "on";
        if (on) {
            if (const Game* game = Selected()) {
                std::remove(OnCard(game->Folder() + "/told-learned").c_str());
            }
        }
        WriteGameCfg();
        return;
    }
    const char* key = row == kAdvancedMemory ? "memory" : "room";
    const std::string now = Value(game_cfg, key);
    if (dir == 0) {
        bool forgot = false;
        if (row == kAdvancedMemory) {
            if (const Game* game = Selected()) {
                forgot = std::remove(OnCard(game->Folder() + "/told-learned").c_str()) == 0;
            }
        }
        if (now.empty()) {
            if (forgot) {
                Notice("Cleared learned RAM value");
            }
            return;
        }
        game_cfg[key].clear();
        Notice(std::string{row == kAdvancedMemory ? "Reported RAM" : "Loader memory reserve"} + " reset to Automatic");
    } else if (row == kAdvancedMemory) {
        // (from automatic, the first step is the console's own 8992; and 8992 is a stop on the way, off the steps of 128)
        if (now.empty()) {
            game_cfg[key] = std::to_string(kMemoryConsole);
        } else {
            const int v = Number(now, kMemoryConsole);
            std::string next = Step(now, dir, kMemoryLow, kMemoryHigh, kMemoryStep);
            const int n = Number(next, 0);
            if (!next.empty() && ((dir > 0 && v < kMemoryConsole && n > kMemoryConsole) || (dir < 0 && v > kMemoryConsole && n < kMemoryConsole))) {
                next = std::to_string(kMemoryConsole);
            }
            game_cfg[key] = next;
        }
    } else {
        game_cfg[key] = Step(now, dir, kRoomLow, kRoomHigh, kRoomStep);
    }
    WriteGameCfg();
}

void App::UpdateAdvanced(const Input& in) {
    if (in.b) {
        mode = Mode::Sheet;
        return;
    }
    if (in.up && advanced_cursor > 0) {
        --advanced_cursor;
    }
    if (in.down && advanced_cursor < 2) {
        ++advanced_cursor;
    }
    if (in.left) {
        ChangeAdvanced(advanced_cursor, -1);
    }
    if (in.right) {
        ChangeAdvanced(advanced_cursor, 1);
    }
    if (in.x) {
        ChangeAdvanced(advanced_cursor, 0);
    }
}

// ---------------------------------------------------------------------------------------------
// Slots of saved data

std::string App::SlotInUse() const {
    // (an installed title runs as itself: its slot is the one swapped in for that, game.cfg's selfsave; none: the console's own)
    const Game* game = const_cast<App*>(this)->Selected();
    if (game && game->form == Game::Form::Installed) {
        const std::string slot = Value(game_cfg, "selfsave");
        return slot.empty() ? kConsoleSlot : slot;
    }
    const std::string slot = Value(game_cfg, "save");
    return slot.empty() ? "default" : slot;
}

std::vector<App::LayeredSave> App::LayeredSaves(const Game& game, const std::string& slot) const {
    std::vector<LayeredSave> out;
    const std::string folder = LayeredSlotFolder(game, slot);
    for (const std::string& id : ListFolders(folder)) {
        // (a user's folder is named by their id; "device", the console's own save, goes with any of them)
        if (id.size() != 32 || id.find_first_not_of("0123456789abcdef") != std::string::npos) {
            continue;
        }
        LayeredSave s;
        s.id = id;
        bool any = false;
        const std::function<void(const std::string&, int)> look = [&](const std::string& dir, int depth) {
            std::vector<std::string> files;
            const std::vector<std::string> folders = ListFolders(dir, &files);
            for (const std::string& f : files) {
                struct stat st {};
                any = true;
                if (stat(OnCard(dir + "/" + f).c_str(), &st) == 0) {
                    s.when = std::max(s.when, static_cast<std::int64_t>(st.st_mtime));
                }
            }
            if (depth < 8) {
                for (const std::string& d : folders) {
                    look(dir + "/" + d, depth + 1);
                }
            }
        };
        look(folder + "/" + id, 0);
        if (any) {
            out.push_back(std::move(s));
        }
    }
    if (out.empty()) {
        return out;
    }
    const auto users = Platform::Users();
    for (LayeredSave& s : out) {
        s.name = "user " + s.id.substr(0, 8);
        for (const auto& [id, name] : users) {
            if (id == s.id && !name.empty()) {
                s.name = name;
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const LayeredSave& a, const LayeredSave& b) { return a.when > b.when; });
    return out;
}

bool App::TakeLayeredSave(const Game& game, const std::string& slot, const LayeredSave& from, std::string& error) {
    const std::string folder = LayeredSlotFolder(game, slot), to = SlotFolder(game, slot);
    // (made whole beside the slot, then put in its place: a copy cut off leaves the slot as it was)
    const std::string made = game.Folder() + "/save.copying", aside = game.Folder() + "/save.before-copy";
    RemoveFolder(made);
    if (IsFolder(made)) {
        error = "can't clear " + made;
        return false;
    }
    if ((IsFolder(folder + "/device") && !CopyFolder(folder + "/device", made, error)) || !CopyFolder(folder + "/" + from.id, made, error)) {
        RemoveFolder(made);
        return false;
    }
    if (IsFolder(to)) {
        RemoveFolder(aside);
        if (std::rename(OnCard(to).c_str(), OnCard(aside).c_str()) != 0) {
            error = "can't set aside " + to;
            RemoveFolder(made);
            return false;
        }
    } else {
        MakeFolders(to.substr(0, to.rfind('/')));
    }
    if (std::rename(OnCard(made).c_str(), OnCard(to).c_str()) != 0) {
        error = "can't write " + to;
        std::rename(OnCard(aside).c_str(), OnCard(to).c_str());
        return false;
    }
    return true;
}

void App::LookAtSlots() {
    save_slots.assign(1, "default");
    layered_saves.clear();
    console_savers = -1;
    if (const Game* game = Selected()) {
        if (game->form == Game::Form::Installed) {
            // (the console's own first; "default" only when a slot of that name was made, by a copy of the game on the card)
            save_slots.assign(1, kConsoleSlot);
            if (IsFolder(SlotDir(*game, "default"))) {
                save_slots.push_back("default");
            }
        }
        if (StartsLayered(*game) && game->title_id) {
            console_savers = Platform::ConsoleSaves(game->title_id);
        }
        const std::vector<std::string> more = SlotNames(*game);
        save_slots.insert(save_slots.end(), more.begin(), more.end());
        if (!StartsLayered(*game) && game->form != Game::Form::Installed) {
            layered_saves = LayeredSaves(*game, SlotInUse());
        }
    }
    // (a slot game.cfg names and nobody has made yet: the loader makes it when the game runs)
    if (std::find(save_slots.begin(), save_slots.end(), SlotInUse()) == save_slots.end()) {
        save_slots.push_back(SlotInUse());
    }
}

std::string App::NextSlotName() const {
    for (int n = 2;; ++n) {
        const std::string name = "slot " + std::to_string(n);
        const bool taken = std::any_of(save_slots.begin(), save_slots.end(), [&](const std::string& s) { return LowerCase(s) == name; });
        if (!taken) {
            return name;
        }
    }
}

std::vector<App::Row> App::SaveRows() {
    std::vector<Row> rows;
    const Game* game = Selected();
    if (!game) {
        return rows;
    }
    const std::string in_use = SlotInUse();
    for (const std::string& slot : save_slots) {
        if (slot == kConsoleSlot) {
            Row row;
            row.label = "Console saves";
            row.check = slot == in_use;
            row.value = row.check ? "Active" : "";
            row.help = "The title's own saved data on the console, as it is: nothing is swapped.";
            rows.push_back(std::move(row));
            continue;
        }
        const std::string folder = SlotDir(*game, slot);
        const bool there = IsFolder(folder);
        Row row;
        row.label = slot;
        row.check = slot == in_use;
        row.value = row.check ? (there ? "Active" : "Active (empty)") : (there ? "" : "Empty");
        row.help = folder + "/";
        rows.push_back(std::move(row));
    }
    rows.push_back({"New empty slot", "A", "The game starts from scratch in it."});
    rows.push_back({"Duplicate \"" + (in_use == kConsoleSlot ? std::string{"Console saves"} : in_use) + "\"", "A",
                    in_use == kConsoleSlot ? "Copy the console's saved data into a new slot (the same as the last row)."
                                           : "Copy the active save slot into a new slot."});
    if (StartsLayered(*game)) {
        const std::string from = IsFolder(SlotFolder(*game, in_use)) ? SlotFolder(*game, in_use) : SlotFolder(*game, "default");
        rows.push_back({"Import game loader saves", IsFolder(from) ? "A" : "None",
                        "Copy saves from " + from + "/ into \"" + in_use + "\" for each console user."});
        rows.push_back({"Copy the console's saved data", console_savers > 0 ? "A" : console_savers == 0 ? "None" : "A",
                        "Copies each user's saved data of this title from the console into a new slot, which you name. The console's "
                        "own is only read. Account saves only (not device or cache data)."});
    }
    for (const LayeredSave& s : layered_saves) {
        rows.push_back({"Import LayeredFS save: " + s.name, "A",
                        "Copy what " + s.name + " saved through LayeredFS into \"" + in_use + "\". The game loader keeps one save for all users."});
    }
    return rows;
}

std::string App::SlotDir(const Game& game, const std::string& slot) const {
    return StartsLayered(game) ? LayeredSlotFolder(game, slot) : SlotFolder(game, slot);
}

std::vector<std::string> App::SlotNames(const Game& game) const {
    if (!StartsLayered(game)) {
        return SaveSlots(game);
    }
    if (!game.Nx2Layered()) {
        return ListFolders(game.Folder() + "/lfs-saves");
    }
    // nx2-layered's folder: save-lfs-<N>, by N
    std::vector<std::string> out;
    for (const std::string& name : ListFolders(game.path)) {
        if (name.rfind("save-lfs-", 0) == 0 && name.size() > 9 && name.find('.') == std::string::npos) {
            out.push_back(name.substr(9));
        }
    }
    return out;
}

void App::UseLoaderSaves() {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    const std::string in_use = SlotInUse();
    const std::string from = IsFolder(SlotFolder(*game, in_use)) ? SlotFolder(*game, in_use) : SlotFolder(*game, "default");
    const std::string to = SlotDir(*game, in_use);
    const auto users = Platform::Users();
    if (users.empty()) {
        Notice("Could not read console user profiles", true);
        return;
    }
    std::string error;
    int done = 0;
    for (const auto& [id, name] : users) {
        const std::string mine = to + "/" + id;
        if (IsFolder(mine)) {
            RemoveFolder(mine + ".before-copy");
            std::rename(OnCard(mine).c_str(), OnCard(mine + ".before-copy").c_str());
        }
        if (!CopyFolder(from, mine, error)) {
            Notice("Copy failed for " + name + ": " + error, true);
            return;
        }
        ++done;
    }
    LookAtSlots();
    Notice("Imported game loader saves into \"" + in_use + "\" for " + Count(static_cast<std::size_t>(done), "user", "users"));
}

void App::BeginNewSlot(bool copy) {
    const std::string suggestion = NextSlotName();
    std::string typed;
    if (!Platform::AskText("New slot name", suggestion, typed)) {
        // No name: the user backed out of the keyboard, or it couldn't be shown. Which of the
        // two can't be told, so it is asked rather than guessed.
        ask_name = suggestion;
        ask_copy = copy;
        PutQuestion(Ask::MakeSlot, "Use default slot name?", "Create slot \"" + suggestion + "\"?", "Create", "Cancel");
        return;
    }
    const std::string name = CleanSlotName(typed);
    if (name.empty()) {
        Notice("Invalid slot name. Use letters, digits, spaces, - _ . (not \"default\").", true);
        return;
    }
    const bool taken = std::any_of(save_slots.begin(), save_slots.end(), [&](const std::string& s) { return LowerCase(s) == LowerCase(name); });
    if (taken) {
        Notice("A slot with that name already exists", true);
        return;
    }
    MakeSlot(name, copy);
}

void App::MakeSlot(const std::string& name, bool copy) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    const std::string from = SlotDir(*game, SlotInUse()), to = SlotDir(*game, name);
    if (copy && IsFolder(from)) {
        copy_from = from;
        copy_to = to;
        copy_name = name;
        busy = "Copying save slot...";
        return;
    }
    MakeFolders(to);
    if (!IsFolder(to)) {
        Notice("Could not write to SD card", true);
        return;
    }
    LookAtSlots();
    for (std::size_t k = 0; k < save_slots.size(); ++k) {
        if (save_slots[k] == name) {
            saves_cursor = static_cast<int>(k);
        }
    }
    Notice("\"" + name + "\" created (press A to use)");
}

void App::FinishCopy() {
    std::string error;
    const bool ok = CopyFolder(copy_from, copy_to, error);
    const std::string name = copy_name;
    copy_from.clear();
    copy_to.clear();
    copy_name.clear();
    busy.clear();
    LookAtSlots();
    for (std::size_t k = 0; k < save_slots.size(); ++k) {
        if (save_slots[k] == name) {
            saves_cursor = static_cast<int>(k);
        }
    }
    if (ok) {
        Notice("\"" + name + "\" duplicated from \"" + SlotInUse() + "\" (press A to use)");
    } else {
        Notice("Copy failed: " + error, true);
    }
}

void App::BeginConsoleCopy() {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    if (console_savers == 0) {
        Notice("No user has saved data of this title on the console", true);
        return;
    }
    const bool taken_console = std::any_of(save_slots.begin(), save_slots.end(), [](const std::string& s) { return LowerCase(s) == "console"; });
    const std::string suggestion = taken_console ? NextSlotName() : std::string{"console"};
    std::string typed;
    if (!Platform::AskText("Name for the copy of the console's saved data", suggestion, typed)) {
        ask_name = suggestion;
        ask_copy = false;
        ask_console = true;
        PutQuestion(Ask::MakeSlot, "Use default slot name?", "Copy the console's saved data into slot \"" + suggestion + "\"?", "Copy", "Cancel");
        return;
    }
    const std::string name = CleanSlotName(typed);
    if (name.empty()) {
        Notice("Invalid slot name. Use letters, digits, spaces, - _ . (not \"default\").", true);
        return;
    }
    const bool taken = std::any_of(save_slots.begin(), save_slots.end(), [&](const std::string& s) { return LowerCase(s) == LowerCase(name); });
    if (taken) {
        Notice("A slot with that name already exists", true);
        return;
    }
    StartConsoleCopy(name);
}

void App::StartConsoleCopy(const std::string& name) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    console_to = SlotDir(*game, name);
    console_name = name;
    busy = "Copying the console's saved data...";
}

void App::FinishConsoleCopy() {
    const Game* game = Selected();
    const std::string to = console_to, name = console_name;
    console_to.clear();
    console_name.clear();
    busy.clear();
    if (!game) {
        return;
    }
    std::string said;
    const int users = Platform::CopyConsoleSaves(game->title_id, to, said);
    LookAtSlots();
    for (std::size_t k = 0; k < save_slots.size(); ++k) {
        if (save_slots[k] == name) {
            saves_cursor = static_cast<int>(k);
        }
    }
    if (users > 0) {
        Notice("\"" + name + "\": the console's saved data of " + std::to_string(users) + (users == 1 ? " user" : " users") +
               " copied (press A to use)");
    } else {
        PutQuestion(Ask::Told, "Could not copy the console's saved data", said, "OK", "Back", true);
    }
}

void App::UpdateSaves(const Input& in) {
    Game* game = Selected();
    const int slots = static_cast<int>(save_slots.size());
    const bool layered = game && StartsLayered(*game);
    const int count = slots + (layered ? 4 : 2) + static_cast<int>(layered_saves.size());
    const bool is_installed = game && game->form == Game::Form::Installed;
    if (in.b || !game) {
        mode = Mode::Sheet;
        return;
    }
    if (in.a && layered && saves_cursor == slots + 3) {
        ask_console = false;
        BeginConsoleCopy();
        return;
    }
    if (in.a && layered && saves_cursor == slots + 2 && is_installed && SlotInUse() == kConsoleSlot) {
        Notice("Choose a slot first: saves are imported into the active slot", true);
        return;
    }
    if (in.a && layered && saves_cursor == slots + 2) {
        const std::string in_use = SlotInUse();
        const std::string from = IsFolder(SlotFolder(*game, in_use)) ? SlotFolder(*game, in_use) : SlotFolder(*game, "default");
        if (!IsFolder(from)) {
            Notice("No game loader saves found", true);
        } else {
            PutQuestion(Ask::UseLoaderSaves, "Import game loader saves?",
                        "Copies saves from " + from + "/ into \"" + in_use +
                            "\" for each console user (existing saves are backed up as <user>.before-copy).",
                        "Import", "Back");
        }
        return;
    }
    if (in.a && !layered && saves_cursor >= slots + 2 && saves_cursor < count) {
        taking = layered_saves[static_cast<std::size_t>(saves_cursor - slots - 2)];
        PutQuestion(Ask::UseLayeredSaves, "Import LayeredFS save?",
                    "Copies what " + taking.name + " saved through LayeredFS into \"" + SlotInUse() +
                        "\". What the slot has now is kept as save.before-copy in the game's folder; the original stays where it is.",
                    "Import", "Back");
        return;
    }
    if (in.up && saves_cursor > 0) {
        --saves_cursor;
    }
    if (in.down && saves_cursor < count - 1) {
        ++saves_cursor;
    }
    if (in.a) {
        if (saves_cursor < slots) {
            const std::string& slot = save_slots[saves_cursor];
            if (is_installed) {
                game_cfg["selfsave"] = slot == kConsoleSlot ? std::string{} : slot;
                if (WriteGameCfg()) {
                    Notice(slot == kConsoleSlot ? std::string{"Saved data: the console's own"}
                                                : "Slot \"" + slot + "\" is swapped in when it starts; the console's own come back when nx2-flow opens again");
                }
                return;
            }
            game_cfg["save"] = slot == "default" ? std::string{} : slot;
            if (WriteGameCfg()) {
                game->slot = game_cfg["save"];
                for (Game& in_library : library) { // (the library's own copy too: the views are made from it)
                    if (in_library.path == game->path) {
                        in_library.slot = game->slot;
                    }
                }
                Notice("Active save slot: \"" + slot + "\"");
            }
        } else if (saves_cursor == slots + 1 && SlotInUse() == kConsoleSlot) {
            ask_console = false;
            BeginConsoleCopy();
        } else {
            ask_console = false;
            BeginNewSlot(saves_cursor == slots + 1);
        }
    }
    if (in.x && saves_cursor < slots) {
        const std::string& slot = save_slots[saves_cursor];
        if (slot == kConsoleSlot) {
            Notice("The console's own saved data isn't deleted from here", true);
        } else if (slot == "default" && !is_installed) {
            Notice("The default slot cannot be deleted", true);
        } else if (!IsFolder(SlotDir(*game, slot))) {
            Notice("Slot \"" + slot + "\" has no saved files to delete", true);
        } else {
            ask_name = slot;
            PutQuestion(Ask::DeleteSlot, "Delete \"" + slot + "\"?",
                        "Permanently delete all save data in this slot?" +
                            std::string{slot == SlotInUse() ? " Active slot will revert to default." : ""},
                        "Delete", "Cancel", true);
        }
    }
    if (in.y) {
        OpenBackups();
    }
}

void App::LookAtBackups() {
    backups_cursor = 0;
    backup_slots.clear();
    backup_layered.clear();
    if (const Game* game = Selected()) {
        backup_list = ListBackups(*game);
        // (each sidecar read once here rather than on every frame the screen is drawn)
        for (const std::string& backup : backup_list) {
            backup_slots.push_back(BackupSlot(*game, backup));
            backup_layered.push_back(BackupFrom(*game, backup).find("lfs") != std::string::npos);
        }
        backups_aside = !ListAsides(*game, SlotDir(*game, SlotInUse())).empty();
    } else {
        backup_list.clear();
        backups_aside = false;
    }
}

void App::OpenBackups() {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    if (SlotInUse() == kConsoleSlot) {
        Notice("These are the console's own saves: duplicate them into a slot, and back that up", true);
        return;
    }
    // (a restore cut off last time left the slot's own saves in the restore area: put them back before they are needed)
    RecoverSlot(*game, SlotDir(*game, SlotInUse()));
    LookAtBackups();
    mode = Mode::Backups;
}

void App::UpdateBackups(const Input& in) {
    Game* game = Selected();
    if (!game) {
        mode = Mode::Saves;
        return;
    }
    const std::string slot = SlotInUse();
    const std::string folder = SlotDir(*game, slot);
    // (the copies of the slot's saves that earlier restores set aside: the last row, under the backups)
    const int n = static_cast<int>(backup_list.size());
    const bool aside_row = backups_aside;
    const int rows = n + (aside_row ? 1 : 0);
    if (in.b) {
        LookAtSlots(); // (a restore may have brought a slot back: the slots list is read once more)
        saves_cursor = std::min(saves_cursor, static_cast<int>(save_slots.size()) - 1);
        mode = Mode::Saves;
        return;
    }
    if (in.up && backups_cursor > 0) {
        --backups_cursor;
    }
    if (in.down && backups_cursor < rows - 1) {
        ++backups_cursor;
    }
    if (in.y) {
        // (a new backup of the slot in use, beside the ones it has)
        std::string name, error;
        if (MakeBackup(*game, slot, folder, name, error)) {
            Notice("Backed up \"" + slot + "\" as " + name);
        } else {
            Notice(error.empty() ? "The backup couldn't be made" : "The backup couldn't be made: " + error, true);
        }
        LookAtBackups();
        return;
    }
    if (backups_cursor >= rows) {
        return;
    }
    if (backups_cursor == n) {
        // (the newest of the copies set aside, back in the slot)
        if (in.a) {
            PutQuestion(Ask::RestoreAside, "Put back the saves from before?",
                        "What was saved in \"" + slot + "\" before the last restore is put back, and what is in the slot now is kept "
                        "beside it in " + BackupsFolder(*game) + "/.restore/ (nothing is deleted).",
                        "Put them back", "Back", true);
        }
        return;
    }
    const std::string& backup = backup_list[backups_cursor];
    const std::string& from = backup_slots[backups_cursor];
    if (in.a) {
        if (from.empty()) {
            Notice("This backup doesn't say which slot it is from: it can't be put back", true);
            return;
        }
        PutQuestion(Ask::RestoreBackup, "Put back " + backup + "?",
                    "Everything saved in \"" + from + "\" now is kept aside on the card (in " + BackupsFolder(*game) +
                        "/.restore/), and this backup's saves take its place. If it isn't the right one, the saves from before can be put "
                        "back from there.",
                    "Put it back", "Back", true);
        ask_name = backup;
    }
    if (in.x) {
        PutQuestion(Ask::DeleteBackup, "Delete the backup " + backup + "?",
                    "The backup is deleted from the card. It can't be brought back. The slot's saves are not touched.",
                    "Delete it", "Back", true);
        ask_name = backup;
    }
}

// ---------------------------------------------------------------------------------------------
// The settings

std::vector<App::Row> App::SettingsRows() {
    std::vector<Row> rows;
    rows.push_back({"Games folder", games_folder, "SD card folder scanned for games (.nup, .nsp, .xci, and unpacked folders).", false});
    rows.push_back({"Games from", source_pc ? "PC (network)" : source_usb ? "USB drive" : "SD card",
                    std::string{"Where the games listed are: the card's games folder, or a USB drive or a PC turned on in "
                                "USB drive and PC (the next row). Y anywhere in the settings goes to the next."} +
                        (!use_usb && !use_net ? " Now: only the SD card is turned on." : "") +
                        ((source_usb || source_pc) && !usb_why.empty() ? " Now: " + usb_why + "." : ""),
                    true});
    rows.push_back({"USB drive and PC", SourcesText(),
                    "Games from a USB drive, or from a PC on the same network that serves them with the nx2-flow companion: "
                    "each turned on or off, their speed and the PC's address. A to open.",
                    false});
    std::string start_help = "How Switch 2 games start unless their own options say otherwise. Game loader (default): straight from the file or folder, "
                             "nothing unpacked. LayeredFS: in place of an installed title; only needed for a game that fails with the game loader.";
    if (!lfs.usable) {
        start_help += " " + lfs.why;
    }
#ifdef NX2FLOW_SWITCH1
    rows.push_back({"Switch 2 games", "-", "This is nx2-flow for the Switch 1: Switch 2 games aren't listed.", false});
    rows.push_back({"Switch games", "Game loader",
                    "Switch games start with the game loader, from the NSP, XCI or folder as it is, with the overlay and the performance "
                    "options. Starting them through LayeredFS isn't there yet on the Switch 1.",
                    false});
    rows.push_back({"32-bit Switch games", lfs.usable ? "Atmosphère" : "-",
                    "The game loader runs 64-bit games only. A 32-bit game is unpacked on the SD card once, then started in place of a "
                    "title installed on the console: its code and files go in atmosphere/contents/<title>/ (exefs/ and romfs.bin) and "
                    "its own main.npdm makes the process 32-bit. Its saves are swapped into the title's, and the title's own are kept "
                    "on the card; the next start of nx2-flow puts everything back. No overlay. Experimental." +
                        (lfs.usable ? std::string{} : " " + lfs.why),
                    false});
#else
    rows.push_back({"Switch 2 games", start_layered ? "LayeredFS" : "Game loader", start_help, true});
    rows.push_back({"Switch games", start1_layered ? "LayeredFS" : "Game loader",
                    "How Switch games start unless their own options say otherwise. Game loader: from the NSP, XCI or folder as it is, with the "
                    "overlay and the performance options. 32-bit games always start through LayeredFS.",
                    true});
#endif
    rows.push_back({"Game language", GameLanguageName(game_language),
                    "The language games are told the console has, with the game loader, unless a game's own options say another. System: what "
                    "the game nx2-flow is open over answers. The game must have the language.",
                    true});
    rows.push_back({"Whole RomFS", whole_romfs ? "On" : "Off", kWholeHelp, true});
    if (modern_now) {
        rows.push_back({"Layout", ModernLayoutName(modern_layout),
                        "Modern home screen view (Grid, Compact, Docket, Cover Flow, List Detail). Also press R-Stick or L-Stick on the home screen.", true});
    } else {
        rows.push_back({"Style", styles.empty() ? std::string{"-"} : CurStyle().name,
                        "Library layout and theme. Press A to manage styles or export one to /nx2-flow/styles/.", true});
    }
    rows.push_back({"Covers", covers_shown ? "Shown" : "Hidden", "Show box art from /nx2-flow/covers/ or game icons only.", true});
    rows.push_back({"Covers as cases", cases ? "On" : "Off", "Render covers as 3D cases or flat cards.", true});
    rows.push_back({"Theme", light ? "Light" : "Dark", "", true});
    const std::string status = Covers::Status();
    std::size_t with_cover = 0, listed = 0;
    for (const Game& g : library) {
        if (g.IsGame() || g.form == Game::Form::Plugin) {
            ++listed;
            with_cover += Covers::HasFile(g) ? 1 : 0;
        }
    }
    rows.push_back({"Download missing covers", Covers::Downloading() ? "Working..." : std::to_string(with_cover) + " of " + std::to_string(listed),
                    status.empty() ? std::string{"Download from GameTDB the covers the games don't have yet. A game GameTDB's code isn't "
                                                 "known for is looked up by its name (Find by name, below)."}
                                   : status,
                    false});
    rows.push_back({"Receive files from a computer", "A", "Receive files over Wi-Fi on port 28302.", false});
    rows.push_back({"Transfer speed limit", CapText(transfer_kbps), "Cap Wi-Fi receive speed if SD card writes stall.", true});
    rows.push_back({"Rescan library", "A", Count(games.size(), "item", "items") + " in " + games_folder + ".", false});
    std::size_t dups = 0;
    std::uint64_t dup_size = 0;
    for (const Game& g : library) {
        for (const Game& d : g.dups) {
            ++dups;
            dup_size += d.size;
        }
    }
    rows.push_back({"Check for duplicates", dups ? Count(dups, "file", "files") + " (" + HumanSize(dup_size) + ")" : "None",
                    "Find and delete source archives for games that are already unpacked.", false});
    std::size_t files = 0;
    for (const Game& g : library) {
        files += (g.form == Game::Form::Nup || g.form == Game::Form::Nsp ? 1 : 0) + g.dups.size();
    }
    rows.push_back({"Extraction", Count(files, "file", "files"),
                    "Unpack NUP, NSP, and XCI archives, split or join files for FAT32, or delete source files.",
                    false});
#ifdef __SWITCH2__
    const std::string renderer_name = renderer == "modern" ? "Modern" : renderer == "gpu" ? "Classic GPU" : renderer == "software" ? "Software" : "Automatic";
    std::string renderer_help = "Modern: native 1080p Rust GLES2 UI (recommended). Classic GPU/Software: original nx2-flow UI. Takes effect next launch.";
    if (!gpu_now && !gpu_why_not.empty()) {
        renderer_help += " (" + gpu_why_not + ")";
    }
    rows.push_back({"Renderer", renderer_name + (modern_now ? " (Rust GPU)" : gpu_now ? " (GPU)" : " (Software)"), renderer_help, true});
#else
    const std::string renderer_name = renderer == "gpu" ? "GPU" : renderer == "software" ? "Software" : "Automatic";
    std::string renderer_help = "Automatic: the GPU, unless it failed before. Software: never the GPU. Takes effect next time nx2-flow opens.";
    if (!gpu_now && !gpu_why_not.empty()) {
        renderer_help += " (" + gpu_why_not + ")";
    }
    rows.push_back({"Renderer", renderer_name + (gpu_now ? " (GPU)" : " (Software)"), renderer_help, true});
#endif
    rows.push_back({"Show frame rate", show_fps ? "On" : "Off", "", true});
    rows.push_back({"Endless shelf", endless ? "On" : "Off", "Wrap around when scrolling past the end of horizontal shelves.", true});
    {
        Row manage{"Views: games, folders and layouts", "",
                   "Which views L-Stick goes through, what each shows, the folders of the SD card, a USB drive or a PC its games are "
                   "read from, and its layout. Now: " + (views.empty() ? std::string{"-"} : views[view].name) + ".",
                   false};
        manage.primary = true;
        rows.push_back(std::move(manage));
    }
    rows.push_back({"Back up a game card", "A", "Dump the inserted game card to .xci or an unpacked LayeredFS folder. Only for the console that owns the card.", false});
    static const char* const kLevelNames[] = {"Off", "Low", "Medium", "High"};
    const std::string sound_help = sound_why.empty() ? std::string{} : " " + sound_why;
    rows.push_back({"Sounds", kLevelNames[std::clamp(sound_level, 0, 3)], "Menu sounds (moving, choosing, going back). A style may have its own." + sound_help, true});
    rows.push_back({"Music", kLevelNames[std::clamp(music_level, 0, 3)], "Music of the styles that have one (a WAV file in the style's folder)." + sound_help, true});
    rows.push_back({"Button labels", show_labels ? "On" : "Off", "Show controller button badges on on-screen controls.", true});
    rows.push_back({"Loading screens", progress_screens ? "On" : "Off",
                    "Show progress while preparing or restoring LayeredFS files.", true});
    rows.push_back({"Overlay buttons",
                    overlay_combos.size() == 1 ? ComboName(overlay_combos[0].buttons)
                                               : std::to_string(overlay_combos.size()) + " combinations",
                    "The buttons that open the game loader's overlay menu while a game runs, each held for a time of its own "
                    "(none, or up to 10 seconds). For games started with the game loader. A to change them.",
                    false});
    rows.push_back({"Back here after plugins", hbmenu_standin ? "On" : "Off",
                    "Programs started by a plugin (an emulator) end in the homebrew menu. On: nx2-flow puts a small program of its "
                    "own in place of sdmc:/hbmenu.nro, which comes back here after them and opens the homebrew menu (kept as "
                    "/nx2-flow/hbmenu.nro) the rest of the time. Off puts the homebrew menu back.",
                    false});
    if (modern_now) {
        const ModernTheme& mt = CurModernTheme();
        rows.push_back({"Theme pack", mt.name,
                        mt.description + "  (< > to switch, A to browse or export theme packs in /nx2-flow/themes/.)",
                        true});
    } else {
        std::string said = "The layout's own";
        if (!styles.empty()) {
            if (const auto it = looks.find(CurStyle().id); it != looks.end() && !it->second.Empty()) {
                said = "Changed";
            }
        }
        rows.push_back({"Colours and fonts", (styles.empty() ? std::string{"-"} : CurStyle().name) + ": " + said,
                        "The layout in use with colours of your own (its background, accent, text, panels), its font and the size "
                        "of its text, and its glass, without making a layout of your own: the layout itself stays as it is. A to open.",
                        false});
    }
    {
        const Covers::Options& co = Covers::GetOptions();
        rows.push_back({"Download all covers again", Covers::Downloading() ? "Working..." : "A",
                        "Every game's cover downloaded again, over the one it has (one put there by hand too), and GameTDB's list of "
                        "names read again. For covers of the wrong game or region, or a smaller one than GameTDB has now.",
                        false});
        rows.push_back({"Find by name", co.match_names ? "On" : "Off",
                        "GameTDB files covers under a code of its own, which a game's file doesn't have. On: a game with no code in "
                        "/nx2-flow/covers/ids.txt is looked up by its name in GameTDB's list of games (downloaded once), and the code "
                        "found is kept. A game's own settings (Covers) can give its code by hand.",
                        true});
        rows.push_back({"Cover region", co.region == "auto" ? std::string{"By the game"} : co.region,
                        "The region GameTDB's art is tried in first. By the game: as its code says (US, then Europe, then Japan).", true});
        rows.push_back({"Cover kind", co.front_only ? "Front only" : "Whole case, else front",
                        "Whole case: the back, the spine and the front, which a case on the shelf turns to; the front alone when GameTDB "
                        "has no more. Front only: never the whole case.",
                        true});
        const char* const quality_names[] = {"Low", "Medium", "High"};
        rows.push_back({"Cover quality", quality_names[std::clamp(co.quality, 0, 2)],
                        "How large the pictures are downloaded: low (GameTDB's small ones), medium or high (its largest), and the "
                        "backgrounds the same way. A size GameTDB doesn't have, the next smaller. Larger pictures take more of the "
                        "console's memory: medium is the Switch 1's own, high the Switch 2's. Downloading all again brings them in it.",
                        true});
        rows.push_back({"Backgrounds", !co.backgrounds ? std::string{"Off"} : co.sgdb_key.empty() ? std::string{"On (needs a key)"} : std::string{"On"},
                        "With a game's cover, its own background for the layouts that show one behind it (SteamGridDB's, by the "
                        "game's name, into /nx2-flow/backgrounds). GameTDB has none: it needs a SteamGridDB key, the row below.",
                        true});
        rows.push_back({"SteamGridDB key", co.sgdb_key.empty() ? std::string{"None"} : "Set (" + co.sgdb_key.substr(0, 4) + "...)",
                        "Your own key for SteamGridDB, where the backgrounds come from: steamgriddb.com, Preferences, API. Kept in "
                        "/nx2-flow/menu.cfg. A to type it; empty takes it out.",
                        false});
    }
    // (pushed in SettingRow's order: each its id and its category; Games from and USB drive and PC give way to the rows of
    // the sources, in their own category)
    std::vector<Row> out;
    for (std::size_t k = 0; k < rows.size() && k < static_cast<std::size_t>(kSetRowCount); ++k) {
        const int id = static_cast<int>(k);
        if (id == kSetSource || id == kSetSources || id == kSetViews || (id == kSetReturn && plugins.empty()) ||
            (modern_now && id == kSetEndless)) {
            continue; // (the way back after plugins: only with a plugin on the card; endless shelf: Classic only)
        }
        rows[k].id = id;
        rows[k].cat = kSetCatOf[id];
        out.push_back(std::move(rows[k]));
    }
    const bool welcome = sources_welcome;
    sources_welcome = false;
    for (Row& row : SourcesRows()) {
        row.id += kSetSourceRow;
        row.cat = kSetCatSources;
        out.push_back(std::move(row));
    }
    sources_welcome = welcome;
    for (Row& row : ViewsRows()) {
        row.id += kSetViewRow;
        row.cat = kSetCatViews;
        out.push_back(std::move(row));
    }
    return out;
}

std::vector<int> App::SettingsCats() {
    std::vector<int> cats;
    for (const Row& row : SettingsRows()) {
        if (std::find(cats.begin(), cats.end(), row.cat) == cats.end()) {
            cats.push_back(row.cat);
        }
    }
    std::sort(cats.begin(), cats.end());
    return cats;
}

std::vector<App::Row> App::SettingsPage() {
    std::vector<Row> page;
    for (Row& row : SettingsRows()) {
        if (row.cat == settings_cat) {
            page.push_back(std::move(row));
        }
    }
    return page;
}

void App::StepSettingsCat(int dir) {
    const std::vector<int> cats = SettingsCats();
    if (cats.empty()) {
        return;
    }
    auto at = std::find(cats.begin(), cats.end(), settings_cat);
    int k = at == cats.end() ? 0 : static_cast<int>(at - cats.begin());
    k = std::clamp(k + dir, 0, static_cast<int>(cats.size()) - 1);
    if (cats[k] != settings_cat) {
        settings_cat = cats[k];
        settings_cursor = 0;
        Sound::Effect("move");
    }
}

void App::OpenSettings() {
    mode = Mode::Settings;
    settings_cursor = 0;
    settings_on_cats = !modern_now; // (modern Cocoon UI: tabs across the top, rows focused right away)
}

void App::ChangeSetting(int row, int dir, bool press) {
    if (row >= kSetSourceRow) {
        ChangeSources(row - kSetSourceRow, dir, press);
        return;
    }
    switch (row) {
    case kSetFolder:
        if (press) {
            OpenPicker();
        }
        return;
    case kSetSource:
        CycleSource(press || dir > 0 ? 1 : -1);
        return;
    case kSetSources:
        if (press) {
            OpenSources(false);
        }
        return;
#ifdef NX2FLOW_SWITCH1
    case kSetStart:
    case kSetStart1:
        return; // (the game loader only, on the Switch 1)
#else
    case kSetStart:
        start_layered = !start_layered;
        break;
    case kSetStart1:
        start1_layered = !start1_layered;
        break;
#endif
    case kSetLanguage: {
        // (the entries from System on: Default is for a game's own row)
        const int n = kGameLanguageCount - 1;
        const int now = game_language.empty() ? 1 : std::max(1, GameLanguageAt(game_language));
        const int to = 1 + ((now - 1) + (dir < 0 ? n - 1 : 1)) % n;
        game_language = to == 1 ? std::string{} : std::string{kGameLanguages[to].code};
        break;
    }
    case kSetWhole:
        whole_romfs = !whole_romfs;
        break;
    case kSetShelf: {
        if (modern_now) {
            if (press) {
                OpenAppearance(0, Mode::Settings);
            } else {
                StepModernLayout(dir < 0 ? -1 : 1);
            }
            return;
        }
        if (press) {
            OpenStyles();
            return;
        }
        StepStyle(dir);
        break;
    }
    case kSetCovers:
        covers_shown = !covers_shown;
        break;
    case kSetCases:
        cases = !cases;
        ApplyLook();
        break;
    case kSetTheme:
        light = !light;
        ApplyLook();
        made.clear();
        made_under.clear();
        break;
    case kSetDownload:
    case kSetCoverForce:
        if (press) {
            std::vector<Game> all;
            for (const Game& g : library) {
                if (g.IsGame() || g.form == Game::Form::Plugin) {
                    all.push_back(g);
                }
            }
            Covers::SetBackgroundFolders(BackgroundFolders());
            if (!Covers::StartDownload(all, row == kSetCoverForce)) {
                const std::string said = Covers::Status();
                Notice(said, said.rfind("Every game", 0) != 0);
            }
        }
        return;
    case kSetCoverMatch:
    case kSetCoverRegion:
    case kSetCoverKind: {
        Covers::Options co = Covers::GetOptions();
        if (row == kSetCoverMatch) {
            co.match_names = !co.match_names;
        } else if (row == kSetCoverKind) {
            co.front_only = !co.front_only;
        } else {
            const std::vector<std::string>& regions = Covers::Regions();
            const auto it = std::find(regions.begin(), regions.end(), co.region);
            const int n = static_cast<int>(regions.size());
            const int at = it == regions.end() ? 0 : static_cast<int>(it - regions.begin());
            co.region = regions[static_cast<std::size_t>(((at + (dir < 0 ? -1 : 1)) % n + n) % n)];
        }
        Covers::SetOptions(co);
        settings_changed = true;
        return;
    }
    case kSetCoverQuality: {
        Covers::Options co = Covers::GetOptions();
        co.quality = (std::clamp(co.quality, 0, 2) + (dir < 0 ? 2 : 1)) % 3; // (A and right: up, and round; left: down)
        Covers::SetOptions(co);
        Covers::Reset(); // (the covers decoded again, at the size this quality keeps)
        settings_changed = true;
        return;
    }
    case kSetCoverBackgrounds: {
        Covers::Options co = Covers::GetOptions();
        co.backgrounds = !co.backgrounds;
        Covers::SetOptions(co);
        settings_changed = true;
        return;
    }
    case kSetSgdbKey:
        if (press) {
            Covers::Options co = Covers::GetOptions();
            std::string typed;
            if (Platform::AskText("SteamGridDB API key", co.sgdb_key, typed)) {
                std::string key;
                for (const char c : typed) {
                    if (std::isalnum(static_cast<unsigned char>(c))) {
                        key += c;
                    }
                }
                co.sgdb_key = key;
                Covers::SetOptions(co);
                settings_changed = true;
            }
        }
        return;
    case kSetTransfer:
        if (press) {
            OpenTransfer();
        }
        return;
    case kSetCap: {
        // The choice at or just under what is set, then one step: a number written by hand
        // that isn't one of the choices moves to the nearest.
        const int n = static_cast<int>(std::size(kCapChoices));
        int at = 0;
        for (int k = 0; k < n; ++k) {
            if (kCapChoices[k] <= transfer_kbps) {
                at = k;
            }
        }
        if (dir < 0 && kCapChoices[at] != transfer_kbps) {
            ++at; // (so that one step down lands on the choice just under)
        }
        transfer_kbps = kCapChoices[std::clamp(at + dir, 0, n - 1)];
        break;
    }
    case kSetDups:
        if (press) {
            OpenDups();
        }
        return;
    case kSetFiles:
        if (press) {
            OpenFiles();
        }
        return;
    case kSetRenderer: {
#ifdef __SWITCH2__
        static const char* const choices[] = {"modern", "auto", "gpu", "software"};
        int at = renderer == "modern" ? 0 : renderer == "auto" ? 1 : renderer == "gpu" ? 2 : 3;
        at = (at + (dir < 0 ? 3 : 1)) % 4;
        renderer = choices[at];
        if (renderer == "modern" || renderer == "auto") {
            std::remove(OnCard("/nx2-flow/.modern-failed").c_str());
        } else if (renderer == "gpu") {
            std::remove(OnCard("/nx2-flow/.gpu-failed").c_str());
        }
#else
        static const char* const choices[] = {"auto", "gpu", "software"};
        int at = renderer == "gpu" ? 1 : renderer == "software" ? 2 : 0;
        at = (at + (dir < 0 ? 2 : 1)) % 3;
        renderer = choices[at];
        if (renderer == "gpu") {
            std::remove(OnCard("/nx2-flow/.gpu-failed").c_str()); // (tried again: a failure before is forgotten)
        }
#endif
        Notice("Renderer change takes effect on next launch");
        break;
    }
    case kSetFps:
        show_fps = !show_fps;
        break;
    case kSetEndless:
        endless = !endless;
        break;
    case kSetViews:
        if (press) {
            OpenViews();
        }
        return;
    case kSetDump:
        if (press) {
            OpenDump();
        }
        return;
    case kSetLabels:
        show_labels = !show_labels;
        break;
    case kSetProgress:
        if (progress_screens) {
            PutQuestion(Ask::ProgressOff, "Hide loading screens?",
                        "While preparing or restoring LayeredFS files, the screen will remain black for several seconds instead of "
                        "showing progress. It can look as if the console had frozen: it hasn't.",
                        "Hide", "Back", true);
            return;
        }
        progress_screens = true;
        break;
    case kSetSounds:
    case kSetMusic: {
        int& level = row == kSetSounds ? sound_level : music_level;
        level = press ? (level + 1) % 4 : std::clamp(level + (dir < 0 ? -1 : 1), 0, 3); // (A goes round)
        ApplySound();
        break;
    }
    case kSetOverlayKeys:
        if (press) {
            OpenOverlayKeys();
        }
        return;
    case kSetLookEdit:
        if (modern_now) {
            if (press) {
                OpenStyles();
            } else {
                StepModernTheme(dir < 0 ? -1 : 1);
            }
            return;
        }
        if (press) {
            OpenLook();
        }
        return;
    case kSetReturn:
        if (hbmenu_standin) {
            PutQuestion(Ask::StandInOff, "Stop coming back here after plugins?",
                        "The homebrew menu goes back to sdmc:/hbmenu.nro, and programs started by a plugin end there again.", "Turn off",
                        "Back");
        } else if (!Flow::StandIn::Available()) {
            Notice("This build of nx2-flow doesn't have the stand-in in it", true);
        } else {
            PutQuestion(Ask::StandInOn, "Come back here after plugins?",
                        "sdmc:/hbmenu.nro is copied to /nx2-flow/hbmenu.nro, and a small program of nx2-flow's takes its place: after "
                        "a plugin's program it starts nx2-flow, otherwise the homebrew menu as before. A homebrew menu copied over it "
                        "later undoes it. Turn it off here to put things back.",
                        "Turn on", "Back", true);
        }
        return;
    case kSetRescan:
        if (press && (source_usb || source_pc)) {
            if (!usb_scanning) {
                if (source_usb) {
                    StopViewScan(); // (one reader of the drive at a time)
                    Platform::UsbClose(); // (the drive read again, on its thread: listed when that ends)
                }
                StartUsbScan();
            }
            return;
        }
        if (press) {
            std::remove(OnCard(std::string{kCache} + "/library.txt").c_str());
            Rescan();
            Notice(Count(games.size(), "game", "games") + " found");
        }
        return;
    default:
        return;
    }
    settings_changed = true;
}

void App::UpdateSettings(const Input& in) {
    const std::vector<int> cats = SettingsCats();
    if (!cats.empty() && std::find(cats.begin(), cats.end(), settings_cat) == cats.end()) {
        settings_cat = cats.front();
        settings_cursor = 0;
    }
    const std::vector<Row> rows = SettingsPage();
    const int count = static_cast<int>(rows.size());
    settings_cursor = std::clamp(settings_cursor, 0, std::max(0, count - 1));
    if (in.minus || (in.b && (modern_now || settings_on_cats))) {
        mode = Mode::Shelf;
        Finish();
        if (!views.empty() && view_games_for.empty() && !ViewFrom(views[view]).empty()) {
            BuildView(Selected() ? Selected()->path : std::string{}); // (a view's folders cut short by Finish: read again)
        }
        return;
    }
    if (modern_now) {
        settings_on_cats = false;
    }
    if (in.b) {
        settings_on_cats = true; // (from the rows, B goes to the categories first)
        return;
    }
    if (!settings_on_cats && settings_cat == kSetCatViews && count > 0 && (in.a || in.x || in.y || in.left || in.right)) {
        // (a view's row, or a folder's: as on the views' screen; left on a row that has no arrows: the categories)
        const int k = rows[settings_cursor].id - kSetViewRow;
        if (in.left && !rows[settings_cursor].arrows) {
            if (!modern_now) {
                settings_on_cats = true;
            }
            return;
        }
        Input act;
        act.a = in.a, act.x = in.x, act.y = in.y, act.left = in.left, act.right = in.right;
        ActOnViewRow(k, act);
        SaveViews();
        if (mode == Mode::Settings) {
            settings_cursor = std::clamp(settings_cursor, 0, std::max(0, static_cast<int>(SettingsPage().size()) - 1));
        }
        return;
    }
    if (in.y) {
        CycleSource(1); // (the corner's: where the games are from)
        return;
    }
    if (in.l || in.r || in.zl || in.zr) {
        StepSettingsCat(in.r || in.zr ? 1 : -1);
        return;
    }
    if (settings_on_cats) {
        if (in.up) {
            StepSettingsCat(-1);
        }
        if (in.down) {
            StepSettingsCat(1);
        }
        if ((in.a || in.right) && count > 0) {
            settings_on_cats = false;
            settings_cursor = 0;
            Sound::Effect("select");
        }
        return;
    }
    if (in.up && settings_cursor > 0) {
        --settings_cursor;
    }
    if (in.down && settings_cursor < count - 1) {
        ++settings_cursor;
    }
    if (count == 0) {
        return;
    }
    const Row& row = rows[settings_cursor];
    if (in.left) {
        if (row.arrows) {
            ChangeSetting(row.id, -1, false);
        } else if (!modern_now) {
            settings_on_cats = true; // (a row that changes with A alone: left goes to the categories)
        }
    }
    if (in.right) {
        ChangeSetting(row.id, 1, false);
    }
    if (in.a) {
        ChangeSetting(row.id, 1, true);
    }
}

// ---------------------------------------------------------------------------------------------
// Settings > USB drive and PC: which sources may be read games from (asked once, as the menu first starts)

void App::CycleSource(int dir) {
    if (!use_usb && !use_net) {
        Notice("Games from the SD card only: turn on a USB drive or a PC in Settings, USB drive and PC");
        return;
    }
    SetSource(((Source() + dir) % 3 + 3) % 3, dir);
}

std::string App::SourcesText() const {
    return !use_usb && !use_net ? std::string{"Off (SD card only)"} : use_usb && use_net ? std::string{"USB drive, PC"}
                                                                     : use_usb           ? std::string{"USB drive"}
                                                                                         : std::string{"PC"};
}

void App::OpenSources(bool welcome) {
    sources_welcome = welcome;
    sources_cursor = 0;
    mode = Mode::Sources;
}

std::vector<App::Row> App::SourcesRows() {
    std::vector<Row> rows;
    const auto add = [&](int id, Row row) {
        row.id = id;
        rows.push_back(std::move(row));
    };
    const auto fork = [this](int which) {
        return std::string{" The game loader reads them with any kaiHEN; LayeredFS needs the nx2 fork's files (hen/main and ro/main)"} +
               (SourceLayered(which) ? ", which this card has." : ", which this card doesn't have.") + " Experimental.";
    };
    add(kSrcUsb, {"USB drive", use_usb ? "On" : "Off",
                  "Games from a USB drive (NUP, NSP and XCI files, and unpacked folders), read from it as they run." + fork(1),
                  true});
    add(kSrcNet, {"PC on the network", use_net ? "On" : "Off",
                  "Games from a PC on the same network that serves them with the nx2-flow companion, read from there as they "
                  "run. A cable is advised; Wi-Fi is slow for most games." + fork(2),
                  true});
    if (sources_welcome) {
        Row go{"Continue", "", "Both can be turned on or off later, with their speed and the PC's address: Settings, USB drive and PC.",
               false};
        go.primary = true;
        add(kSrcDone, go);
        return rows; // (asked as the menu first starts: only which)
    }
    if (use_usb || use_net) {
        add(kSrcFrom, {"Games from", source_pc ? "PC (network)" : source_usb ? "USB drive" : "SD card",
                       "Where the games listed now are: the SD card or one of those turned on. Y anywhere in the settings goes "
                       "to the next.",
                       true});
    }
    if (use_usb) {
        std::string value = source_usb ? "No drive" : "Not in use";
        std::string help = "How fast the USB drive reads, measured each time it is opened: what games may be run from it. Games of "
                           "the first Switch are the ones advised from a USB drive; Switch 2 games are made for storage many "
                           "times faster, and from most drives they load slowly and may fail. Under " +
                           SpeedText(kUsbTooSlow) + " is too slow for any game. A measures it again.";
        if (source_usb && usb_scanning) {
            value = "Measuring...";
        } else if (source_usb && usb_speed.row > 0) {
            const std::string link = UsbLinkName(usb_speed.packet);
            value = SpeedText(usb_speed.row) + (link.empty() ? "" : " (" + link + ")");
            help = "Now: " + SpeedText(usb_speed.row) + " in a row" +
                   (usb_speed.apart > 0 ? ", " + SpeedText(usb_speed.apart) + " at places apart" : "") + ". " +
                   UsbSpeedVerdict(usb_speed.row) + " " + help;
        }
        add(kSrcUsbSpeed, {"USB drive speed", value, help, false});
    }
    if (use_net) {
        std::string value = source_pc ? "No PC" : "Not in use";
        std::string help = "How fast the PC serves this console, measured each time its games are listed, as a game reads: what "
                           "games may be run from it. Under " + SpeedText(kUsbTooSlow) + " is too slow for any game. A measures "
                           "it again.";
        if (source_pc && usb_scanning) {
            value = "Measuring...";
        } else if (source_pc && usb_speed.row > 0) {
            value = SpeedText(usb_speed.row) + (pc_wifi ? " (Wi-Fi)" : " (cable)");
            help = "Now: " + SpeedText(usb_speed.row) + (pc_wifi ? " over Wi-Fi. " : " over the cable. ") +
                   UsbSpeedVerdict(usb_speed.row) + " " + help;
        }
        add(kSrcPcSpeed, {"PC speed", value, help, false});
        add(kSrcPcHost, {"PC address", !pc_host.empty() ? pc_host : pc_found.empty() ? "Found by itself" : pc_found + " (found)",
                         "The PC that serves games. Left to itself, the console asks the network which PC is serving, each "
                         "time the games are listed. A types an address instead, like 192.168.0.67 (with :port after it when "
                         "the companion says another than 28380); typing auto leaves it to itself again.",
                         false});
    }
    return rows;
}

void App::ChangeSources(int id, int dir, bool press) {
    switch (id) {
    case kSrcUsb:
    case kSrcNet: {
        bool& on = id == kSrcUsb ? use_usb : use_net;
        on = !on;
        sources_known = true;
        settings_changed = true;
        Sound::Effect("toggle");
        if (!on && Source() == (id == kSrcUsb ? 1 : 2)) {
            SetSource(0); // (the one turned off was in use: the SD card's games)
        }
        return;
    }
    case kSrcFrom:
        CycleSource(press || dir > 0 ? 1 : -1);
        return;
    case kSrcUsbSpeed:
    case kSrcPcSpeed:
        if (press) {
            if (Source() != (id == kSrcUsbSpeed ? 1 : 2)) {
                Notice(id == kSrcUsbSpeed ? "Games from is not the USB drive: set it to the drive to measure it"
                                          : "Games from is not the PC: set it to the PC to measure it");
            } else if (!usb_scanning) {
                if (source_usb) {
                    StopViewScan(); // (one reader of the drive at a time)
                    Platform::UsbClose(); // (opened again: measured again)
                }
                StartUsbScan();
            }
        }
        return;
    case kSrcPcHost:
        if (press) {
            std::string typed;
            if (Platform::AskText("The PC's address (auto: found by itself)", pc_host, typed)) {
                pc_host = typed == "auto" || typed == "Auto" || typed == "AUTO" ? std::string{} : typed;
                settings_changed = true;
                if (source_pc) {
                    StartUsbScan(); // (its games listed again, from there)
                }
            }
        }
        return;
    default:
        return;
    }
}

void App::UpdateSources(const Input& in) {
    const std::vector<Row> rows = SourcesRows();
    const int count = static_cast<int>(rows.size());
    sources_cursor = std::clamp(sources_cursor, 0, count - 1);
    const bool done = (sources_welcome && (in.plus || (in.a && rows[sources_cursor].id == kSrcDone))) || in.b;
    if (done) {
        sources_known = true;
        settings_changed = true;
        if (sources_welcome) {
            SaveSettings(); // (asked once: the answer kept at once)
            settings_changed = false;
            mode = Mode::Shelf;
            sources_welcome = false;
        } else {
            mode = Mode::Settings;
        }
        return;
    }
    if ((in.r || in.l) && !sources_welcome) {
        CycleSource(in.r ? 1 : -1);
    }
    if (in.up && sources_cursor > 0) {
        --sources_cursor;
        Sound::Effect("move");
    }
    if (in.down && sources_cursor < count - 1) {
        ++sources_cursor;
        Sound::Effect("move");
    }
    const Row& row = rows[sources_cursor];
    if (in.left || in.right) {
        if (row.arrows) {
            ChangeSources(row.id, in.left ? -1 : 1, false);
        }
    } else if (in.a) {
        ChangeSources(row.id, 1, true);
    }
}

void App::DrawSources(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, sources_welcome ? "Where are your games?" : "USB drive and PC", 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    int top = y + 76;
    if (sources_welcome) {
        top += DrawBanner(c, font, x + 28, top, w - 56, "The SD card is always read",
                          "nx2-flow lists the games of the card's games folder. It can also list games from a USB drive, or from "
                          "a PC on the same network that serves them with the nx2-flow companion. Turn on what you use; it can "
                          "be changed later in Settings.",
                          true) +
               14;
    }
    const std::vector<Row> rows = SourcesRows();
    const int cursor = std::clamp(sources_cursor, 0, static_cast<int>(rows.size()) - 1);
    const int visible = sources_welcome ? 5 : kSettingsVisible;
    DrawRows(c, x + 28, top, w - 56, rows, mode == Mode::Sources ? cursor : -1, visible);
    const int shown = std::min(visible, static_cast<int>(rows.size()));
    DrawHelp(c, x + 34, top + shown * (kRowH + kRowGap) + 14, w - 68, rows[cursor].help);
    if (mode == Mode::Sources) {
        std::vector<std::pair<const char*, const char*>> hints;
        if (rows[cursor].arrows) {
            hints.push_back({"< >", "Change"});
        } else {
            hints.push_back({"A", rows[cursor].primary ? "Continue" : "Select"});
        }
        if ((use_usb || use_net) && !sources_welcome) {
            hints.push_back({"L R", "Games from"});
        }
        hints.push_back({"B", sources_welcome ? "Continue" : "Back"});
        DrawHints(c, hints);
    }
}

// ---------------------------------------------------------------------------------------------
// Settings > Overlay buttons: the combinations that open the game loader's overlay menu

void App::OpenOverlayKeys() {
    keys_cursor = 0;
    mode = Mode::OverlayKeys;
}

std::vector<App::Row> App::OverlayKeysRows() const {
    std::vector<Row> rows;
    for (const OverlayCombo& combo : overlay_combos) {
        rows.push_back({ComboName(combo.buttons), ComboWait(combo.wait),
                        "Left and right: how long the buttons are held before the menu opens (at once, or 1 to 10 seconds). "
                        "A: its buttons. X: take it away.",
                        true});
    }
    if (static_cast<int>(overlay_combos.size()) < kComboMax) {
        rows.push_back({"Add a combination", "A", "Two buttons or more, held together.", false});
    }
    rows.push_back({"Back to the defaults", "A", "Plus + Minus held 2 seconds, and L + Up + Right stick at once.", false});
    return rows;
}

void App::UpdateOverlayKeys(const Input& in) {
    const int combos = static_cast<int>(overlay_combos.size());
    const int count = static_cast<int>(OverlayKeysRows().size());
    if (in.b) {
        mode = Mode::Settings;
        return;
    }
    if (in.up && keys_cursor > 0) {
        --keys_cursor;
    }
    if (in.down && keys_cursor < count - 1) {
        ++keys_cursor;
    }
    keys_cursor = std::clamp(keys_cursor, 0, count - 1);
    if (keys_cursor < combos) {
        OverlayCombo& combo = overlay_combos[keys_cursor];
        if (in.left || in.right) {
            const int was = combo.wait;
            combo.wait = std::clamp(combo.wait + (in.left ? -1 : 1), 0, kComboWaitMax);
            settings_changed = settings_changed || combo.wait != was;
        }
        if (in.a) {
            combo_editing = keys_cursor;
            combo_draft = combo.buttons;
            combo_cursor = 0;
            mode = Mode::ComboButtons;
        } else if (in.x) {
            if (combos <= 1) {
                Notice("At least one combination is kept: without one the overlay menu couldn't be opened", true);
            } else {
                overlay_combos.erase(overlay_combos.begin() + keys_cursor);
                keys_cursor = std::min(keys_cursor, static_cast<int>(OverlayKeysRows().size()) - 1);
                settings_changed = true;
            }
        }
        return;
    }
    if (!in.a) {
        return;
    }
    if (keys_cursor == combos && combos < kComboMax) {
        combo_editing = combos;
        combo_draft = 0;
        combo_cursor = 0;
        mode = Mode::ComboButtons;
    } else {
        overlay_combos = ParseCombos<OverlayCombo>(kComboDefault);
        keys_cursor = 0;
        settings_changed = true;
        Notice("The overlay's buttons are the defaults again");
    }
}

void App::UpdateComboButtons(const Input& in) {
    const int count = static_cast<int>(std::size(kComboButtons));
    if (in.up && combo_cursor > 0) {
        --combo_cursor;
    }
    if (in.down && combo_cursor < count - 1) {
        ++combo_cursor;
    }
    if (in.a) {
        combo_draft ^= kComboButtons[combo_cursor].bit;
    }
    if (!in.b && !in.plus) {
        return;
    }
    mode = Mode::OverlayKeys;
    const bool fresh = combo_editing >= static_cast<int>(overlay_combos.size());
    if (__builtin_popcount(combo_draft) < 2) {
        Notice(fresh ? "Not added: a combination needs two buttons or more" : "Not changed: a combination needs two buttons or more", true);
        return;
    }
    for (int k = 0; k < static_cast<int>(overlay_combos.size()); ++k) {
        if (k != combo_editing && overlay_combos[k].buttons == combo_draft) {
            Notice("That combination is there already", true);
            return;
        }
    }
    if (fresh) {
        overlay_combos.push_back({combo_draft, 0});
        keys_cursor = static_cast<int>(overlay_combos.size()) - 1;
    } else {
        overlay_combos[combo_editing].buttons = combo_draft;
    }
    settings_changed = true;
}

void App::DrawOverlayKeys(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, "Overlay buttons", 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    const std::vector<Row> rows = OverlayKeysRows();
    const int rows_y = y + 76;
    const int cursor = std::clamp(keys_cursor, 0, static_cast<int>(rows.size()) - 1);
    DrawRows(c, x + 28, rows_y, w - 56, rows, mode == Mode::OverlayKeys ? cursor : -1, kSettingsVisible);
    const int shown = std::min(kSettingsVisible, static_cast<int>(rows.size()));
    DrawHelp(c, x + 34, rows_y + shown * (kRowH + kRowGap) + 14, w - 68,
             rows[cursor].help + " These open the overlay in every game started with the game loader; they take effect at the "
                                 "next start.");
    if (mode == Mode::OverlayKeys) {
        if (cursor < static_cast<int>(overlay_combos.size())) {
            DrawHints(c, {{"< >", "Time held"}, {"A", "Buttons"}, {"X", "Take away"}, {"B", "Back"}});
        } else {
            DrawHints(c, {{"A", "Select"}, {"B", "Back"}});
        }
    }
}

void App::DrawComboButtons(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 760, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    const bool fresh = combo_editing >= static_cast<int>(overlay_combos.size());
    font.Draw(c, x + 28, y + 46, fresh ? "A new combination" : "The combination's buttons", 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    const std::string now = ComboName(combo_draft);
    font.Draw(c, x + 28, y + 96, font.Truncate(now, 20, w - 56), 20, __builtin_popcount(combo_draft) >= 2 ? kColAccent : kColTextDim);
    std::vector<Row> rows;
    for (const ComboButton& b : kComboButtons) {
        Row row{b.name, combo_draft & b.bit ? "In it" : "", "", false};
        row.check = (combo_draft & b.bit) != 0;
        rows.push_back(row);
    }
    DrawRows(c, x + 28, y + 116, w - 56, rows, combo_cursor, 7);
    font.Draw(c, x + 34, y + h - 24, "Two buttons or more. They are held together, all at the same time.", 16, kColTextDim);
    DrawHints(c, {{"A", "In or out"}, {"B", "Done"}});
}

void App::OpenPicker() {
    picker_path = IsFolder(games_folder) ? games_folder : std::string{};
    if (picker_path == "/") {
        picker_path.clear();
    }
    PickerLook();
    mode = Mode::Picker;
}

void App::PickerLook() {
    picker_folders = ListFolders(picker_path);
    // (a game here may be a whole file, a file in parts, or a folder of parts)
    picker_nups = CountGames(picker_path);
    picker_cursor = 0;
}

void App::UpdatePicker(const Input& in) {
    const int count = static_cast<int>(picker_folders.size());
    if (in.up && picker_cursor > 0) {
        --picker_cursor;
    }
    if (in.down && picker_cursor < count - 1) {
        ++picker_cursor;
    }
    if (in.a && picker_cursor < count) {
        picker_path += "/" + picker_folders[picker_cursor];
        PickerLook();
        return;
    }
    if (in.b) {
        if (picker_path.empty()) {
            mode = Mode::Settings;
        } else {
            const std::size_t slash = picker_path.rfind('/');
            const std::string left = picker_path.substr(slash + 1);
            picker_path.resize(slash);
            PickerLook();
            for (std::size_t k = 0; k < picker_folders.size(); ++k) {
                if (picker_folders[k] == left) {
                    picker_cursor = static_cast<int>(k);
                }
            }
        }
        return;
    }
    if (in.x) {
        games_folder = picker_path.empty() ? "/" : picker_path;
        SaveSettings();
        Rescan();
        mode = Mode::Settings;
        Notice(Count(games.size(), "game", "games") + " found in " + games_folder);
    }
}

// ---------------------------------------------------------------------------------------------
// Files from a computer

void App::OpenTransfer() {
    transfer_back = mode == Mode::Settings ? Mode::Settings : Mode::Shelf;
    Finish();
    Platform::StartNetwork();
    Transfer::Tuning tuning;
    tuning.block_kb = transfer_block_kb;
    tuning.queue = transfer_queue;
    tuning.kbps = transfer_kbps;
    tuning.rcvbuf_kb = transfer_rcvbuf_kb;
    tuning.split_mb = transfer_split_mb;
    Transfer::Start(tuning);
#ifdef __SWITCH2__
    {
        char mtp_err[96] = {};
        if (nx2_mtp_start(0x2C, -2, mtp_err, sizeof(mtp_err)) != 0 && mtp_err[0] != '\0') {
            Notice(std::string("USB MTP: ") + mtp_err, true);
        }
    }
#endif
    Platform::KeepAwake(true);
    const Transfer::State state = Transfer::Look();
    transfer_files_before = state.files;
    transfer_bytes_before = state.bytes;
    transfer_seen = 0;
    transfer_speed = 0.0f;
    transfer_since = 0.0f;
    address = Platform::Address();
    address_age = 0.0f;
    mode = Mode::Transfer;
}

void App::LeaveTransfer() {
    Nx2MtpStatus mtp{};
    nx2_mtp_get_status(&mtp);
    const std::uint32_t mtp_files = static_cast<std::uint32_t>(mtp.total_files);
    nx2_mtp_stop();
    const std::uint32_t files = (Transfer::Look().files - transfer_files_before) + mtp_files;
    Transfer::Stop();
    Platform::KeepAwake(false);
    mode = transfer_back;
    if (files != 0) {
        // A game may be among what came, or a cover.
        Rescan();
        Notice(Count(files, "file", "files") + " received - " + Count(games.size(), "game", "games") + " in library");
    }
}

void App::UpdateTransfer(const Input& in, float dt) {
    address_age += dt;
    if (address_age > 2.0f) {
        address = Platform::Address();
        address_age = 0.0f;
    }
    const Transfer::State state = Transfer::Look();
    // The pace, over about a second: what the bar moved by, smoothed.
    transfer_since += dt;
    if (!state.busy) {
        transfer_seen = 0;
        transfer_speed = 0.0f;
        transfer_since = 0.0f;
    } else if (transfer_since >= 0.25f) {
        const std::uint64_t moved = state.done >= transfer_seen ? state.done - transfer_seen : state.done;
        const float now = static_cast<float>(moved) / transfer_since;
        transfer_speed = transfer_speed == 0.0f ? now : transfer_speed + (now - transfer_speed) * 0.3f;
        transfer_seen = state.done;
        transfer_since = 0.0f;
    }
#ifdef __SWITCH2__
    if (in.y) {
        if (nx2_mtp_is_active()) {
            nx2_mtp_stop();
            Notice("USB MTP stopped");
        } else {
            char mtp_err[96] = {};
            if (nx2_mtp_start(0x2C, -2, mtp_err, sizeof(mtp_err)) == 0) {
                Notice("USB MTP started");
            } else {
                Notice(std::string("USB MTP: ") + (mtp_err[0] ? mtp_err : "failed to start"), true);
            }
        }
    }
#endif
    if (in.b || in.zl) {
        if (state.busy) {
            PutQuestion(Ask::LeaveTransfer, "Transfer in progress",
                        "Leaving now cancels the current transfer and deletes the partial file.", "Stop transfer", "Stay", true);
        } else {
            LeaveTransfer();
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Drawing

void App::Draw(Canvas& c) {
    hits.clear();
    row_hits.clear();
    row_lists_active = 0;
    ++SwitchFrontend::Ui::g_draw_frame;
    if (mode == Mode::Player) {
        DrawPlayer(c);
    } else if (mode == Mode::Transfer) {
        // (no shelf behind this one: drawing it would take time from the threads at work)
        DrawBackdrop(c);
        DrawTransfer(c);
    } else {
        if (mode == Mode::Launch || (mode == Mode::Sheet && sheet_back == Mode::Launch)) {
            DrawLaunch(c);
        } else {
            DrawShelfScreen(c);
        }
        if (mode == Mode::Zoom || (mode == Mode::Sheet && sheet_back == Mode::Zoom)) {
            DrawZoom(c);
        }
        switch (mode) {
        case Mode::Sheet:
            DrawSheet(c);
            break;
        case Mode::Advanced:
            DrawAdvanced(c);
            break;
        case Mode::Saves:
            DrawSaves(c);
            break;
        case Mode::Backups:
            DrawBackups(c);
            break;
        case Mode::Settings:
            DrawSettings(c);
            break;
        case Mode::Picker:
            DrawPicker(c);
            break;
        case Mode::OverlayKeys:
            DrawOverlayKeys(c);
            break;
        case Mode::Sources:
            DrawSources(c);
            break;
        case Mode::ComboButtons:
            DrawComboButtons(c);
            break;
        case Mode::LogViewer:
            DrawLogViewer(c);
            break;
        case Mode::Health:
            DrawHealth(c);
            break;
        case Mode::Unpack:
            DrawUnpack(c);
            break;
        case Mode::PickGame:
            DrawPickGame(c);
            break;
        case Mode::PickFolder:
            DrawPickFolder(c);
            break;
        case Mode::Dups:
            DrawDups(c);
            break;
        case Mode::Files:
            DrawFiles(c);
            break;
        case Mode::Cutting:
            DrawCutting(c);
            break;
        case Mode::Styles:
            DrawStyles(c);
            break;
        case Mode::Views:
            DrawViews(c);
            break;
        case Mode::ViewEdit:
            DrawViewEdit(c);
            break;
        case Mode::Layouts:
            DrawLayouts(c);
            break;
        case Mode::StyleLook:
            DrawLook(c);
            break;
        case Mode::Place:
            DrawPlace(c);
            break;
        case Mode::Nro:
            DrawNro(c);
            break;
        default:
            break;
        }
    }
    if (mode == Mode::Shelf && (view_scanning || usb_scanning)) {
        DrawLoadingLine(c);
    }
    if (ask != Ask::None) {
        DrawAsk(c);
    }
    DrawPressed(c);
    if (!busy.empty()) {
        DrawBusy(c);
    }
    DrawNotice(c);
    DrawCursor(c);
    if (show_fps) {
        const std::string text = std::to_string(static_cast<int>(frame_rate + 0.5f)) + " fps" + (gpu_now ? "  GPU" : "  software");
        const int w = font.Measure(text, 15);
        c.FillRoundRect(c.Width() - w - 40, 60, w + 16, 24, 8, WithAlpha(kColBg, 0xC0));
        font.Draw(c, c.Width() - w - 32, 77, text, 15, kColAccent);
        if (!pointer_note.empty()) { // (the Joy-Con mouse, under it: which one, on a table or not, where it points)
            const int nw = font.Measure(pointer_note, 15);
            c.FillRoundRect(c.Width() - nw - 40, 88, nw + 16, 24, 8, WithAlpha(kColBg, 0xC0));
            font.Draw(c, c.Width() - nw - 32, 105, pointer_note, 15, kColAccent);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Clean read-only helpers shared with modern_ui.cpp

const char* App::SheetCatName(int cat) const {
    return (cat >= 0 && cat < kCatCount) ? kCatNames[cat] : "";
}

const char* App::SettingsCatName(int cat) const {
    return (cat >= 0 && cat < kSetCatCount) ? kSetCatNames[cat] : "";
}

bool App::SettingsCatHasSep(int cat) const {
    return cat == kSetCatFirstLook;
}

bool App::IsSheetStartCat(int cat) const {
    return cat == kCatStart;
}

bool App::IsSheetTroubleCat(int cat) const {
    return cat == kCatTrouble;
}

bool App::IsSettingsViewsCat(int cat) const {
    return cat == kSetCatViews;
}

std::string App::ModernTransferCapText() const {
    return CapText(transfer_kbps);
}

std::string App::ModernHostSummary(bool& warn) const {
    warn = HostNeedsWarning(host);
    return FormatHostSummary(host);
}

std::string App::ModernSheetTag(int cat) const {
    if (cat != kCatPerf && cat != kCatOverlay) {
        return {};
    }
    if (selected < 0 || selected >= static_cast<int>(games.size())) {
        return "Game loader";
    }
    const Game& g = games[selected];
    return StartsLayered(g) && (g.kind ? g.kind : 1) == 4 ? "32-bit module" : "Game loader";
}

std::string App::ModernSheetBanner(std::string& head, std::string& body, int& tone) const {
    head.clear();
    body.clear();
    tone = 0;
    if (selected < 0 || selected >= static_cast<int>(games.size())) {
        return {};
    }
    const Game& game = games[selected];
    if (!StartsLayered(game)) {
        return {};
    }
    const auto kb = [](std::uint64_t b) { return std::to_string(b >> 10) + " KB"; };
    if (!lfs.usable) {
        head = "LayeredFS unavailable", body = lfs.why, tone = 3;
    } else if (!preview.ok) {
        head = "No compatible donor title", body = preview.why, tone = 3;
    } else if (preview.standin_old == 2) {
        head = "Outdated standin.nso on SD card";
        body = "Copy standin.nso from this release's zip to /nx2-flow/ or set Service stand-in to Off.";
        tone = 3;
    } else if (preview.small == 1) {
        head = "Donor save size too small";
        body = "Save data for " + preview.name + " (" + kb(preview.save) + ") is smaller than required (" + kb(preview.need) +
               "). Press X to expand it, + to start anyway, or choose another donor title.";
        tone = 2;
    } else if (preview.small == 2) {
        head = "Required save size unknown";
        body = "No control metadata or SD save found. Press X to expand to " + std::to_string(preview.need >> 20) +
               " MB or choose another donor title.";
        tone = 2;
    } else if (!preview.services.empty()) {
        head = "Missing donor service permissions";
        body = preview.name + " lacks permissions for: " + preview.services + ". Enable Service stand-in or choose another donor.";
        tone = 2;
    } else if (preview.bits_unknown) {
        head = "Donor architecture unknown";
        body = "Could not verify if " + preview.name + " is 32-bit.";
        tone = 2;
    } else if (preview.standin_old) {
        head = "Outdated standin.nso on SD card";
        body = "Copy standin.nso from this release's zip to /nx2-flow/. This game can still start.";
        tone = 2;
    } else {
        std::string line = preview.self ? "Runs in place of: " + preview.name + " (own installed copy)"
                                        : (preview.random ? "Runs in place of (random): " : "Runs in place of: ") + preview.name;
        if (preview.card_out) {
            line += " (game card not inserted)";
        }
        return line;
    }
    return {};
}

std::vector<App::Row> App::BuildFilesRows() const {
    std::vector<Row> rows;
    rows.push_back({"Once a file is unpacked", unpack_keep ? "Keep the file" : "Delete the file",
                    "What is done with a NUP, NSP or game card file once its game is unpacked for LayeredFS.", true});
    rows.push_back({"A game's files (romfs.bin)", romfs_parts ? "Always in parts" : "In parts when the card needs it",
                    "On FAT32 cards, images over 4 GB are written as romfs.bin/00, 01... parts.", true});
    for (const FileRow& r : files_list) {
        Row row;
        row.label = r.game.title + "  -  " + r.game.file;
        std::string value = FileKindName(r.game) + "  " + HumanSize(r.game.size);
        if (r.game.parts.size() > 1) {
            value += "  " + std::to_string(r.game.parts.size()) + " parts";
        }
        value += r.folder.empty() ? "  -  not unpacked" : "  -  unpacked";
        row.value = value;
        row.check = !r.folder.empty();
        row.help = r.game.path + (r.folder.empty() ? "" : "   (unpacked in " + r.folder + "/)");
        rows.push_back(std::move(row));
    }
    return rows;
}

std::vector<App::Row> App::BuildDupsRows() const {
    std::vector<Row> rows;
    for (const Dup& d : dup_list) {
        Row row;
        row.label = d.file.title + "  -  " + d.file.file;
        row.value = HumanSize(d.file.size);
        row.check = d.marked;
        row.help = d.file.path + "   (unpacked in " + d.folder + "/)";
        rows.push_back(std::move(row));
    }
    return rows;
}

std::vector<App::Row> App::BuildBackupsRows() const {
    std::vector<Row> rows;
    for (std::size_t k = 0; k < backup_list.size(); ++k) {
        Row row;
        const std::string& name = backup_list[k];
        row.label = name.size() >= 15 ? name.substr(0, 4) + "-" + name.substr(4, 2) + "-" + name.substr(6, 2) + "  " +
                                            name.substr(9, 2) + ":" + name.substr(11, 2) + ":" + name.substr(13, 2) + " UTC" + name.substr(15)
                                      : name;
        row.value = "from " + backup_slots[k] + (backup_layered[k] ? " (LayeredFS)" : "");
        row.help = "A puts it back in the slot it was made from. What is in that slot then is kept on the card too.";
        rows.push_back(std::move(row));
    }
    if (backups_aside) {
        const std::string slot = SlotInUse();
        rows.push_back({"The saves from before", "in \"" + slot + "\"",
                        "What was saved in \"" + slot + "\" before the last restore. A puts the newest back.", false});
    }
    return rows;
}

std::vector<App::Row> App::BuildPickGameRows() const {
    std::vector<Row> rows;
    for (const Extract::Title& t : pick_games) {
        char id[20];
        std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(t.title));
        rows.push_back({t.name.empty() ? id : t.name, HumanSize(t.size), std::string{"Title "} + id});
    }
    return rows;
}

std::vector<App::Row> App::BuildPickFolderRows() const {
    std::vector<Row> rows;
    rows.push_back({"New folder", "A", "Create a new folder in " + games_folder + "."});
    for (std::size_t k = 0; k < left_folders.size(); ++k) {
        const std::string& folder = left_folders[k];
        const std::size_t cut = folder.rfind('/');
        rows.push_back({cut == std::string::npos ? folder : folder.substr(cut + 1),
                        left_fits[k] ? "Available" : "Occupied", folder});
    }
    return rows;
}

std::vector<App::Row> App::BuildPlaceRows() const {
    std::vector<Row> rows;
    if (selected < 0 || selected >= static_cast<int>(games.size())) {
        return rows;
    }
    const Game& g = games[selected];
    for (const ViewDef& v : views) {
        if (v.source == "picks") {
            const bool in = std::find(v.picks.begin(), v.picks.end(), g.path) != v.picks.end();
            rows.push_back({"View: " + v.name, "", "", false, in});
        }
    }
    if (!views.empty()) {
        for (const ViewDef::Folder& fo : views[view].folders) {
            const bool in = std::find(fo.members.begin(), fo.members.end(), g.path) != fo.members.end();
            rows.push_back({"Folder: " + fo.name, "", "", false, in});
        }
    }
    return rows;
}

std::vector<App::Row> App::BuildComboButtonsRows() const {
    std::vector<Row> rows;
    for (const ComboButton& b : kComboButtons) {
        Row row{b.name, combo_draft & b.bit ? "In it" : "", "", false};
        row.check = (combo_draft & b.bit) != 0;
        rows.push_back(std::move(row));
    }
    return rows;
}

std::vector<std::pair<std::string, int>> App::BuildHealthLines() const {
    std::vector<std::pair<std::string, int>> out;
    const Nup::HealthReport& r = health_report;
    const int sum_tone = r.status == Nup::HealthStatus::Ok ? 1 : 2;
    out.emplace_back(r.summary, sum_tone);
    if (r.status == Nup::HealthStatus::Ok) {
        out.emplace_back("All referenced tables and file data are present on the card.", 4);
    }
    std::string container_val = Nup::FormatBytes(r.total_size);
    if (r.parts > 1) {
        container_val += " in " + std::to_string(r.parts) + " parts";
    }
    out.emplace_back("Container: " + container_val, 0);
    if (r.packages > 0) {
        out.emplace_back("Contents: " + Count(r.packages, "package", "packages") + ", " +
                             Count(static_cast<std::size_t>(r.dirs), "folder", "folders") + ", " +
                             Count(static_cast<std::size_t>(r.files), "file", "files"), 0);
    }
    if (r.furthest_data > 0) {
        out.emplace_back("Verified data: " + Nup::FormatBytes(r.furthest_data) + " of " + Nup::FormatBytes(r.total_size) +
                             (r.missing_bytes > 0 ? " (" + Nup::FormatBytes(r.missing_bytes) + " missing)" : " (complete)"),
                         r.missing_bytes > 0 ? 3 : 0);
    }
    for (const std::string& issue : r.issues) {
        out.emplace_back("- " + issue, 2);
    }
    if (!r.advice.empty()) {
        out.emplace_back("", 0);
        out.emplace_back(r.advice, 4);
    }
    return out;
}

const char* App::ModernLayoutName(int mode) {
    static const char* const kNames[] = {"Grid", "Compact", "Docket", "Cover Flow", "List Detail"};
    return kNames[std::clamp(mode, 0, kModernLayoutCount - 1)];
}

void App::StepModernLayout(int dir) {
    modern_layout = (modern_layout + (dir < 0 ? kModernLayoutCount - 1 : 1)) % kModernLayoutCount;
    modern_dock_focus = -1;
    ResetModernScroll(true);
    settings_changed = true;
    SaveSettings();
    Notice(std::string{"Layout: "} + ModernLayoutName(modern_layout));
}

void App::LoadAllModernThemes() {
    EnsureModernThemesFolder();
    modern_themes = LoadModernThemes();
    modern_theme = 0;
    for (std::size_t k = 0; k < modern_themes.size(); ++k) {
        if (modern_themes[k].id == modern_theme_id && modern_themes[k].problem.empty()) {
            modern_theme = static_cast<int>(k);
            break;
        }
    }
    if (!modern_themes.empty()) {
        modern_theme_id = modern_themes[modern_theme].id;
    }
}

const ModernTheme& App::CurModernTheme() const {
    static const ModernTheme kFallback{};
    if (modern_themes.empty()) {
        return kFallback;
    }
    const int idx = std::clamp(modern_theme, 0, static_cast<int>(modern_themes.size()) - 1);
    return modern_themes[idx];
}

void App::UseModernTheme(int idx, bool apply_default_layout) {
    if (modern_themes.empty()) {
        return;
    }
    const int clamped = std::clamp(idx, 0, static_cast<int>(modern_themes.size()) - 1);
    const ModernTheme& mt = modern_themes[clamped];
    if (!mt.problem.empty()) {
        Notice("Cannot use theme: " + mt.problem, true);
        return;
    }
    modern_theme = clamped;
    modern_theme_id = mt.id;
    if (apply_default_layout && mt.default_layout >= 0 && mt.default_layout < kModernLayoutCount) {
        modern_layout = mt.default_layout;
        ResetModernScroll(true);
    }
    settings_changed = true;
    SaveSettings();
    Notice("Theme: " + mt.name);
}

void App::StepModernTheme(int dir) {
    if (modern_themes.empty()) {
        return;
    }
    const int n = static_cast<int>(modern_themes.size());
    int next = modern_theme;
    for (int step = 0; step < n; ++step) {
        next = (next + (dir < 0 ? n - 1 : 1)) % n;
        if (modern_themes[next].problem.empty()) {
            UseModernTheme(next, false);
            return;
        }
    }
}

int App::ModernHeroCache(const Game& game, std::string& out_path) const {
    out_path.clear();
    if (game.form == Game::Form::Group) {
        return 0;
    }
    const std::vector<std::string> dirs = BackgroundFolders();
    const std::vector<std::string> names = {game.id, game.title};
    const char* const exts[] = {".jpg", ".png", ".jpeg"};
    for (const std::string& dir : dirs) {
        for (const std::string& name : names) {
            if (name.empty()) {
                continue;
            }
            for (const char* ext : exts) {
                const std::string cand = dir + "/" + name + ext;
                if (Exists(cand)) {
                    out_path = cand;
                    return 1;
                }
            }
        }
    }
    return 0;
}

void App::DrawBackdrop(Canvas& c) {
    FillGradientV(c, 0, 0, c.Width(), c.Height(), kColShelfTop, kColShelfHorizon);
}

void App::DrawShelfScreen(Canvas& c) {
    const int W = c.Width(), H = c.Height();
    const int count = static_cast<int>(games.size());

    ShelfView shelf;
    shelf.x = 0;
    shelf.y = 58;
    shelf.w = W;
    shelf.h = H - 58 - 164;
    shelf.style = NativeStyle();
    shelf.position = position;
    shelf.loop = ShelfLoops();
    shelf.chosen = selected + lap * count;
    if (Arranged() && slots_for != CurStyle().id + "|" + ViewKey() + "|" + std::to_string(games.size())) {
        MakeSlots(); // (the first time this style is drawn, or after the games changed)
    }
    if (Arranged() && !slots.empty()) {
        // (an empty place selected: no game is)
        shelf.chosen = slot_sel < static_cast<int>(slots.size()) && slots[slot_sel] >= 0 && carry < 0 ? slots[slot_sel] : -1;
    }
    shelf.count = count;
    shelf.flip = flip;
    shelf.time = time;

    // Backdrop: a wall that brightens towards the horizon, then a floor that takes the
    // reflections and falls away into the bottom of the screen.
    const int floor = static_cast<int>(ShelfFloorY(shelf));
    Style* look = styles.empty() ? nullptr : &CurStyle();
    std::shared_ptr<const Covers::Art> hero; // (the selected game's cover, for a style's background)
    if (look && count > 0 && covers_shown && games[selected].form != Game::Form::Movie) {
        int one = 1;
        hero = Covers::Get(games[selected], one);
    }
    StyleSelected sel;
    if (count > 0) {
        sel.cover = hero ? &hero->image : nullptr;
        if (const auto pic = movie_pics.find(games[selected].path); games[selected].form == Game::Form::Movie && pic != movie_pics.end()) {
            sel.cover = &pic->second; // (a movie: its picture, whole)
        }
        sel.id = games[selected].id;
        sel.name = games[selected].title;
    }
    if (!look || !DrawStyleBackground(c, *look, time, static_cast<float>(floor), sel)) {
        FillGradientV(c, 0, 0, W, floor, kColShelfTop, kColShelfHorizon);
        FillGradientV(c, 0, floor, W, H - floor, kColFloorNear, kColFloorFar);
    }

    // (a style's pixel font, and the user's heavier text and shadow: for the shelf's own text, not the screens over it)
    font.pixel = look ? look->pixel_font : 0;
    font.bold = look && look->text_bold;
    font.shadow = look ? look->text_shadow : 0u;
    g_glass = look ? look->glass : GlassLook{};
    // (a colour made the tint of a pane of glass that didn't say it was one: an opaque one as see-through as the style's glass)
    const auto glass_tint = [&](u32 color, u32 tint) {
        return (color >> 24) >= 0xC0 ? (color & 0x00FFFFFFu) | (tint & 0xFF000000u) : color;
    };
    if (look) {
        // its own boxes and pictures, then its words: drawn under the games
        for (Style::Panel& p : look->panels) {
            if (p.shadow) {
                FillRoundRectShaded(c, p.x + 2, p.y + 4, p.w, p.h, p.radius, 0x18000000u, 0x30000000u);
            }
            if (p.kind == "image") {
                if (const Image* img = StylePicture(*look, p.file, p.img, p.loaded)) {
                    if (GpuSink* gpu = GpuFor(c)) {
                        gpu->Picture(*img, p.x, p.y, p.x + p.w, p.y + p.h, 0, 0, 1, 1, p.alpha);
                    } else {
                        Image scaled;
                        scaled.w = static_cast<int>(p.w), scaled.h = static_cast<int>(p.h);
                        for (int yy = 0; yy < scaled.h; ++yy) {
                            for (int xx = 0; xx < scaled.w; ++xx) {
                                const u32 px = img->px[static_cast<std::size_t>(yy * img->h / scaled.h) * img->w + xx * img->w / scaled.w];
                                c.Blend(static_cast<int>(p.x) + xx, static_cast<int>(p.y) + yy, px | 0xFF000000u,
                                        static_cast<u8>(((px >> 24) & 0xFF) * p.alpha));
                            }
                        }
                    }
                }
                continue;
            }
            if (!look->glass_off && (p.glass || (look->glass_panels && p.kind == "box"))) {
                FillGlass(c, p.x, p.y, p.w, p.h, p.radius, p.glass ? p.top : glass_tint(p.top, g_glass.top),
                          p.glass ? p.bottom : glass_tint(p.bottom, g_glass.bottom));
            } else {
                FillRoundRectShaded(c, p.x, p.y, p.w, p.h, p.radius, p.top, p.bottom);
            }
            if (p.kind == "battery") {
                const int pct = std::clamp(Platform::Battery(), 0, 100);
                const float bw = p.w * 0.36f, bh = p.h * 0.30f, bx = p.x + (p.w - bw) / 2, by = p.y + p.h * 0.16f;
                c.FillRoundRect(static_cast<int>(bx), static_cast<int>(by), static_cast<int>(bw), static_cast<int>(bh), 3, kColTextDim);
                c.FillRoundRect(static_cast<int>(bx + 2), static_cast<int>(by + 2), static_cast<int>(bw - 4), static_cast<int>(bh - 4), 2,
                                kColSurfaceHi);
                c.FillRect(static_cast<int>(bx + 3), static_cast<int>(by + 3), static_cast<int>((bw - 6) * pct / 100), static_cast<int>(bh - 6),
                           pct <= 15 ? kColError : MakeColor(76, 200, 72));
                c.FillRect(static_cast<int>(bx + bw), static_cast<int>(by + bh * 0.3f), 3, static_cast<int>(bh * 0.4f), kColTextDim);
            }
        }
        for (const Style::Text& tx : look->texts) {
            if (tx.y < 58 && mode != Mode::Shelf) {
                continue;
            }
            if (tx.blink > 0.0f && std::fmod(time, tx.blink) > tx.blink * 0.6f) {
                continue;
            }
            const std::string text = StyleWords(tx.text);
            const int tw = font.Measure(text, tx.size);
            const int x = tx.x < 0 ? (W - tw) / 2 : tx.align == "center" ? tx.x - tw / 2 : tx.align == "right" ? tx.x - tw : tx.x;
            font.Draw(c, x, tx.y, text, tx.size, tx.color ? tx.color : kColText);
        }
        if (mode == Mode::Shelf && look->show_battery) {
            if (const int pct = Platform::Battery(); pct >= 0) {
                const std::string b = std::to_string(pct) + "%";
                const int bx = look->battery_x, by = look->battery_y;
                const int bw = 34, bh = 16;
                c.FillRoundRect(bx, by - bh, bw, bh, 3, kColTextDim);
                c.FillRoundRect(bx + 2, by - bh + 2, bw - 4, bh - 4, 2, kColBg);
                c.FillRect(bx + 3, by - bh + 3, (bw - 6) * std::clamp(pct, 0, 100) / 100, bh - 6, pct <= 15 ? kColError : kColText);
                c.FillRect(bx + bw, by - bh + 5, 3, bh - 10, kColTextDim);
                font.Draw(c, bx + bw + 10, by, b, look->battery_size, kColText);
            }
        }
    }
    // Top line: the menu on the left, subtle host summary in the middle, library position on the right.
    if (mode == Mode::Shelf && (!look || look->show_header) && (open_group.empty() || (look && !look->folder_title))) {
        font.Draw(c, 28, 40, kName, 24, kColText);
        if (!views.empty()) {
            const std::string where = views[view].name + (open_group.empty() ? "" : "  /  " + open_group);
            font.Draw(c, 28 + font.Measure(kName, 24) + 16, 40, where, 17, kColTextDim);
        }
    }
    int right_edge = W - 28;
    if (mode == Mode::Shelf && count > 0 && (!look || look->show_counter)) {
        const std::string counter = std::to_string(selected + 1) + " of " + std::to_string(count);
        const int cw = font.Measure(counter, 17);
        font.Draw(c, W - 28 - cw, 38, counter, 17, kColTextDim);
        right_edge = W - 28 - cw - 28;
    }
    if (mode == Mode::Shelf && look && look->show_clock) {
        const std::time_t now = std::time(nullptr);
        char clock[16] = "";
        if (const std::tm* tm = std::localtime(&now)) {
            std::strftime(clock, sizeof clock, "%H:%M", tm);
        }
        const int cw = font.Measure(clock, look->clock_size);
        font.Draw(c, look->clock_x < 0 ? (W - cw) / 2 : look->clock_x, look->clock_y, clock, look->clock_size,
                  look->clock_color ? look->clock_color : kColText);
    }
    if (mode == Mode::Shelf && (!look || look->show_host) && HostNeedsWarning(host)) {
        if (const std::string host_line = HostWarningTitle(host); !host_line.empty()) {
            const int left_edge = 28 + font.Measure(kName, 24) + 28;
            const int room = right_edge - left_edge;
            if (room > 160) {
                const std::string shown = font.Truncate(host_line, 15, room);
                const int hw = font.Measure(shown, 15);
                const int hx = std::clamp((W - hw) / 2, left_edge, right_edge - hw);
                font.Draw(c, hx, 38, shown, 15, kColWarnText);
            }
        }
    }

    const int radius = 30;
    const int bar_y = H - 22 - radius;
    if (count == 0) {
        const bool own_folders = !views.empty() && !ViewFrom(views[view]).empty() && views[view].source != "installed";
        const bool all_games = views.empty() || (views[view].source == "games" && open_group.empty() && !own_folders);
        // (a card folder opened in the homebrew view, with nothing in it: said so, and the way back)
        const bool empty_folder = !views.empty() && views[view].source == "homebrew" && !open_group.empty();
        const char* heading = empty_folder ? "This folder is empty"
                              : media_on ? "No movies found"
                              : view_scanning ? "Reading this view's folders..."
                              : usb_scanning ? (source_pc ? "Looking for the PC's games..." : "Reading the USB drive...")
                              : all_games  ? "No games found"
                                           : "Nothing in this view";
        const std::string sub = empty_folder ? std::string{"B: back to the folder it is in."}
                                : media_on ? "Add mp4 or mkv files to " + styles[style].media.folder + "; L or R: back to the games."
                                : view_scanning || usb_scanning ? std::string{}
                                : own_folders && open_group.empty() ? std::string{"Nothing found in its folders (Settings > Views). L-Stick: another view."}
                                : !all_games ? std::string{"Press L-Stick to switch views."}
                                : source_pc  ? (!usb_why.empty() ? "PC: " + usb_why
                                                                 : std::string{"Serve NSP, XCI or NUP files, or unpacked game folders, from the Companion App, or change Settings > Games from."})
                                : source_usb ? (!usb_why.empty() ? "USB drive: " + usb_why
                                                                 : std::string{"Add NSP, XCI or NUP files, or unpacked game folders, to the USB drive, or change Settings > Games from."})
                                             : "Add games to " + games_folder + " or open Settings > Receive files from a computer.";
        font.Draw(c, (W - font.Measure(heading, 28)) / 2, H / 2 - 36, heading, 28, kColText);
        if (!sub.empty()) {
            int line_y = H / 2 + 8;
            for (const std::string& line : WrapLines(font, sub, 19, W - 240)) {
                font.Draw(c, (W - font.Measure(line, 19)) / 2, line_y, line, 19, kColTextDim);
                line_y += 28;
            }
        }
        if (!all_games && !usb_scanning && mode == Mode::Shelf && ask == Ask::None) {
            const std::string key = Labels() ? std::string{"L R"} : std::string{};
            const int pw = PillWidth(font, key, "Switch view");
            const int px = (W - pw) / 2;
            DrawPill(c, font, px, bar_y - 17, key, "Switch view", Focused(px + pw / 2.0f, static_cast<float>(bar_y)));
            AddButtonHit(static_cast<float>(px), static_cast<float>(bar_y - 17), static_cast<float>(px + pw), static_cast<float>(bar_y + 17), "L R");
        }
    } else {
        // What the shelf shows of each game: its cover when there is one and covers are shown,
        // the icon its file has otherwise. A few are decoded a frame, so a new library doesn't
        // stall the menu; what isn't ready yet shows as a case with the game's name.
        int budget = 2;
        std::vector<std::shared_ptr<const Covers::Art>> held; // (kept until the frame is drawn)
        const auto get = [&](int index) { return ItemFor(games[index], budget, held); };
        // (the menu's own drawing of a built-in style when it draws in software; else the style's layout.js)
        const bool native = NativeStyle() != ShelfStyle::Count && !gpu_now && !force_scripts && !pointer_on;
        if (native || !DrawStyleShelf(c, shelf, get)) {
            DrawShelf(c, font, shelf, get);
        }

        // Title block, centred under the shelf.
        if (mode == Mode::Shelf) {
            const bool on_empty = Arranged() && !slots.empty() && carry < 0 && slots[slot_sel] < 0;
            const Game& game = games[selected];
            const int text_w = W - 2 * 220;
            const int title_size = look ? look->title_size : 28, sub_size = look ? look->subtitle_size : 17;
            const int title_y = look ? (look->title_y < 0 ? H + look->title_y : look->title_y) : H - 126;
            const int sub_y = look ? (look->subtitle_y < 0 ? H + look->subtitle_y : look->subtitle_y) : H - 100;
            const std::string title = font.Truncate(game.title, title_size, text_w);
            if (carry >= 0) {
                const std::string moving = font.Truncate("Moving " + games[slots[carry]].title + ": press A to place, B to cancel", 19, W - 160);
                font.Draw(c, (W - font.Measure(moving, 19)) / 2, title_y, moving, 19, kColAccent);
            } else if (on_empty) {
                const char* empty = "Empty slot: hold A on a game to move it";
                font.Draw(c, (W - font.Measure(empty, 19)) / 2, title_y, empty, 19, kColTextDim);
            } else if (!look || look->show_title) {
                const u32 tcolor = look && look->title_color ? look->title_color : kColText;
                const std::string talign = look ? look->title_align : std::string{"center"};
                const int tx = look && look->title_x >= 0 ? look->title_x : W / 2;
                std::vector<std::string> lines{title};
                if (look && look->title_width > 0 && look->title_lines > 1) {
                    lines = WrapLines(font, game.title, title_size, look->title_width);
                    if (static_cast<int>(lines.size()) > look->title_lines) {
                        lines.resize(static_cast<std::size_t>(look->title_lines));
                        lines.back() = font.Truncate(lines.back() + "...", title_size, look->title_width);
                    }
                }
                int ly = title_y;
                for (const std::string& l : lines) {
                    const int lw = font.Measure(l, title_size);
                    const int lx = talign == "left" ? tx : talign == "right" ? tx - lw : tx - lw / 2;
                    font.Draw(c, lx, ly, l, title_size, tcolor);
                    ly += title_size * 6 / 5;
                }
            }
            std::string under = game.publisher;
            if (!game.version.empty()) {
                under += (under.empty() ? "" : "   ") + std::string{"v"} + game.version;
            }
            if (!game.slot.empty()) {
                under += (under.empty() ? "" : "   ") + std::string{"Slot: "} + game.slot;
            }
            if (!game.error.empty()) {
                under = "Cannot start: " + game.error;
            }
            under = font.Truncate(under, sub_size, text_w);
            if ((!look || look->show_subtitle) && !on_empty && carry < 0) {
                const int sw = font.Measure(under, sub_size);
                const int sx = look && look->subtitle_x >= 0 ? look->subtitle_x : W / 2;
                const std::string salign = look ? look->subtitle_align : std::string{"center"};
                const u32 scolor = !game.error.empty() ? kColError : look && look->subtitle_color ? look->subtitle_color : kColTextDim;
                font.Draw(c, salign == "left" ? sx : salign == "right" ? sx - sw : sx - sw / 2, sub_y, under, sub_size, scolor);
            }
        }

        // (a button's words are on its own fill: the shelf's shadow, made for text over the backdrop, would smear them)
        font.shadow = 0;
        if (mode == Mode::Shelf && ask == Ask::None && (!look || look->show_pills)) {
            // (the style says which buttons are shown, and their words: what each does stays the menu's)
            struct Pill {
                std::string hint;
                std::string label;
                std::string action;
            };
            static const std::pair<const char*, std::pair<const char*, const char*>> kActions[] = {
                {"play", {"A", "Play"}}, {"flip", {"Y", "Flip"}}, {"options", {"X", "Game settings"}},
                {"start_settings", {"X", "Game settings"}}, {"shelf", {"RS", "Style"}}, {"style", {"RS", "Style"}}, {"settings", {"-", "Settings"}},
                {"transfer", {"ZL", "Receive"}}, {"exit", {"+", "Exit"}}, {"views", {"L R", "Views"}}, {"dump", {"D", "Back up card"}},
                {"extraction", {"E", "Extraction"}}, {"source", {"@source", "SD / USB / PC"}}};
            std::vector<Pill> pills;
            if (look && !look->pills.empty()) {
                for (const StylePill& sp : look->pills) {
                    for (const auto& [action, hl] : kActions) {
                        if (sp.action == action) {
                            pills.push_back({hl.first, sp.label.empty() ? hl.second : sp.label, action});
                        }
                    }
                }
            } else {
                pills = {{"A", "Play", "play"},          {"X", "Game settings", "options"}, {"Y", "Flip", "flip"},
                         {"L R", "Views", "views"}, {"RS", "Style", "shelf"}};
            }
            // (no button's name on them: the pad moves onto them, A does their work)
            int total = 0;
            for (const Pill& p : pills) {
                total += PillWidth(font, Labels() ? KeyFor(p.action) : std::string{}, p.label) + 10;
            }
            int px = (W - (total - 10)) / 2;
            for (const Pill& p : pills) {
                const std::string key = Labels() ? KeyFor(p.action) : std::string{};
                const int pw = PillWidth(font, key, p.label);
                const bool lit = Focused(px + pw / 2.0f, static_cast<float>(bar_y));
                DrawPill(c, font, px, bar_y - 17, key, p.label, lit);
                AddButtonHit(static_cast<float>(px), static_cast<float>(bar_y - 17), static_cast<float>(px + pw), static_cast<float>(bar_y + 17), p.hint);
                px += pw + 10;
            }
        }
    }
    if (look && !look->button_row.empty()) {
        // a style's row of round buttons: each a button's own work, the button's name on it
        static const struct {
            const char* name;
            Icon icon;
            const char* hint;
        } kRow[] = {{"settings", Icon::Gear, "-"},        {"transfer", Icon::Link, "ZL"}, {"style", Icon::Shelf, "RS"},
                    {"options", Icon::Info, "X"},         {"start_settings", Icon::Info, "X"}, {"flip", Icon::Flip, "Y"},
                    {"exit", Icon::Power, "+"},           {"shelf", Icon::Shelf, "RS"}, {"play", Icon::Check, "A"},
                    {"views", Icon::Search, "L R"},        {"dump", Icon::Refresh, "D"},
                    {"extraction", Icon::More, "E"},     {"source", Icon::Refresh, "@source"}};
        const int n = static_cast<int>(look->button_row.size());
        int bx = W / 2 - (n - 1) * look->button_row_gap / 2;
        for (const std::string& name : look->button_row) {
            for (const auto& b : kRow) {
                if (name == b.name) {
                    DrawRoundButton(c, font, b.icon, bx, look->button_row_y, 34, Labels() ? KeyFor(name) : std::string{},
                                    Focused(static_cast<float>(bx), static_cast<float>(look->button_row_y)));
                    AddButtonHit(static_cast<float>(bx - 34), static_cast<float>(look->button_row_y - 34), static_cast<float>(bx + 34),
                                 static_cast<float>(look->button_row_y + 34), b.hint);
                }
            }
            bx += look->button_row_gap;
        }
    }
    if (look) {
        // the style's own buttons, where it put them
        static const struct {
            const char* name;
            Icon icon;
        } kIcons[] = {{"gear", Icon::Gear}, {"power", Icon::Power}, {"link", Icon::Link}, {"info", Icon::Info}, {"shelf", Icon::Shelf},
                      {"flip", Icon::Flip}, {"check", Icon::Check}, {"search", Icon::Search}, {"refresh", Icon::Refresh},
                      {"back", Icon::Back}, {"left", Icon::Left}, {"right", Icon::Right}, {"mail", Icon::Mail},
                      {"play", Icon::Play}, {"user", Icon::User}, {"warning", Icon::Warning}, {"more", Icon::More}};
        for (Style::Button& b : look->buttons) {
            const float bw = b.w > 0 ? b.w : b.size, bh = b.h > 0 ? b.h : b.size;
            const float half = std::min(bw, bh) / 2, hw = bw / 2, hh = bh / 2;
            hits.push_back({b.x - hw, b.y - hh, b.x + hw, b.y + hh, -1, -1, b.action});
            const float r = b.shape == "circle" ? half : b.shape == "rounded" ? std::min(bw, bh) * 0.24f : 2.0f;
            if (Focused(b.x, b.y)) {
                FillRoundRectShaded(c, b.x - hw - 5, b.y - hh - 5, bw + 10, bh + 10, r + 5, kColAccent, kColAccent);
            }
            if (b.shadow) {
                FillRoundRectShaded(c, b.x - hw + 1, b.y - hh + 3, bw, bh, r, 0x22000000u, 0x22000000u);
            }
            if (b.ring != 0u && b.ring_width > 0.0f) {
                const float rw = b.ring_width;
                FillRoundRectShaded(c, b.x - hw - rw, b.y - hh - rw, bw + 2 * rw, bh + 2 * rw, r + rw, b.ring, b.ring);
            }
            const bool tab_on = (b.action == "media" && media_on) || (b.action == "games" && !media_on);
            const u32 b_back = tab_on && b.active_background ? b.active_background : b.background;
            const u32 b_color = tab_on && b.active_color ? b.active_color : b.color;
            if (!look->glass_off && (b.glass || look->glass_buttons)) {
                const u32 tint = b.glass ? b_back : glass_tint(b_back, g_glass.top);
                FillGlass(c, b.x - hw, b.y - hh, bw, bh, r, tint, b.glass ? b_back : glass_tint(b_back, g_glass.bottom));
            } else {
                FillRoundRectShaded(c, b.x - hw, b.y - hh, bw, bh, r, b_back, b_back);
            }
            if (const Image* img = StylePicture(*look, b.file, b.img, b.loaded)) {
                const float in = b.size * 0.14f;
                if (GpuSink* gpu = GpuFor(c)) {
                    gpu->Picture(*img, b.x - half + in, b.y - half + in, b.x + half - in, b.y + half - in, 0, 0, 1, 1, 1.0f);
                } else {
                    c.BlitIcon(img->px, img->w, static_cast<int>(b.x - half + in), static_cast<int>(b.y - half + in), static_cast<int>(b.size - 2 * in));
                }
            } else {
                const bool words = !b.text.empty();
                for (const auto& ic : kIcons) {
                    if (b.icon == ic.name) {
                        DrawIcon(c, ic.icon, b.x, words ? b.y - b.size * 0.12f : b.y, b.size * (words ? 0.40f : 0.56f), b_color);
                    }
                }
            }
            if (!b.text.empty()) {
                const std::string said = StyleWords(b.text);
                const int ts = static_cast<int>(b.text_size);
                const bool under = (!b.icon.empty() || !b.file.empty()) && bw <= bh * 1.5f;
                font.Draw(c, static_cast<int>(b.x) - font.Measure(said, ts) / 2,
                          static_cast<int>(under ? b.y + bh * 0.32f : b.y + ts * 0.36f), said, ts, b_color);
            }
            if (const std::string key = b.hint && Labels() ? KeyFor(b.action) : std::string{}; !key.empty()) {
                // (the pad's button that does its work, on a small badge)
                const int tw = std::max(22, font.Measure(key, 14) + 12);
                c.FillRoundRect(static_cast<int>(b.x + hw - tw + 6), static_cast<int>(b.y - hh - 8), tw, 20, 10, kColBadge);
                font.Draw(c, static_cast<int>(b.x + hw - tw + 6 + (tw - font.Measure(key, 14)) / 2), static_cast<int>(b.y - hh + 7), key, 14,
                          kColText);
            }
        }
    }
    if (look && look->start_hint && mode == Mode::Shelf && ask == Ask::None && count > 0) {
        const std::string key = Labels() ? std::string{"A"} : std::string{};
        const int pw = PillWidth(font, key, "Start");
        DrawPill(c, font, W - 40 - pw, bar_y - 17, key, "Start", Focused(W - 40 - pw / 2.0f, static_cast<float>(bar_y)));
        AddButtonHit(static_cast<float>(W - 40 - pw), static_cast<float>(bar_y - 17), static_cast<float>(W - 40), static_cast<float>(bar_y + 17), "A");
    }
    font.pixel = 0;
    font.bold = false;
    font.shadow = 0;
    if (look && !look->show_corners && mode == Mode::Shelf) {
        // (a style that hides the corners and has no button for one of these: a small one of the menu's, up on the right)
        static const struct {
            const char* action;
            Icon icon;
            const char* hint;
        } kNeeded[] = {{"exit", Icon::Power, "+"}, {"settings", Icon::Gear, "-"}, {"options", Icon::Info, "X"}};
        int nx = W - 40;
        for (const auto& need : kNeeded) {
            const bool has = std::any_of(hits.begin(), hits.end(), [&](const Hit& h) { return h.action == need.action; });
            if (!has) {
                DrawRoundButton(c, font, need.icon, nx, 96, 20, "", Focused(static_cast<float>(nx), 96.0f));
                AddButtonHit(static_cast<float>(nx - 20), 76.0f, static_cast<float>(nx + 20), 116.0f, need.hint);
                nx -= 52;
            }
        }
    }
    if (mode == Mode::Shelf && !open_group.empty() && (!look || look->folder_title)) {
        // an open folder: its name, and an arrow back out of it (A on it, a tap, or B)
        const int size = look ? look->folder_size : 24;
        const int fx = look ? look->folder_x : 32, fy = look ? look->folder_y : 30;
        const u32 color = look && look->folder_color ? look->folder_color : kColText;
        const u32 back = look && look->folder_background ? look->folder_background : kColSurface;
        const std::string name = font.Truncate(open_group, size, 640);
        const int h = size + 20, pad = 14, arrow = size;
        const int w = pad + arrow + 12 + font.Measure(name, size) + pad + (Labels() ? font.Measure("B", 14) + 22 : 0);
        const float cx = fx + w / 2.0f, cy = fy + h / 2.0f;
        const bool lit = Focused(cx, cy);
        if (lit) {
            FillRoundRectShaded(c, fx - 4.0f, fy - 4.0f, w + 8.0f, h + 8.0f, h / 2.0f + 4, kColAccent, kColAccent);
        }
        FillRoundRectShaded(c, static_cast<float>(fx), static_cast<float>(fy), static_cast<float>(w), static_cast<float>(h), h / 2.0f, back, back);
        DrawIcon(c, Icon::Back, fx + pad + arrow / 2.0f, cy, arrow * 0.9f, color);
        font.Draw(c, fx + pad + arrow + 12, static_cast<int>(cy + size * 0.36f), name, size, color);
        if (Labels()) {
            const int kx = fx + w - pad - font.Measure("B", 14) - 10;
            c.FillRoundRect(kx, static_cast<int>(cy) - 10, font.Measure("B", 14) + 10, 20, 10, kColBadge);
            font.Draw(c, kx + 5, static_cast<int>(cy) + 5, "B", 14, kColText);
        }
        hits.push_back({static_cast<float>(fx), static_cast<float>(fy), static_cast<float>(fx + w), static_cast<float>(fy + h), -1, -1, "back"});
    }
    // The bar's corners: the settings and the receiver on the left, the way out on the right.
    if (!look || look->show_corners) {
        DrawRoundButton(c, font, Icon::Gear, 26 + radius, bar_y, radius, "",
                        mode == Mode::Settings || mode == Mode::Picker || mode == Mode::OverlayKeys || mode == Mode::ComboButtons ||
                            mode == Mode::Sources ||
                            Focused(26.0f + radius, static_cast<float>(bar_y)));
        DrawRoundButton(c, font, Icon::Link, 26 + radius + 2 * radius + 22, bar_y, radius, "", Focused(26.0f + 3 * radius + 22, static_cast<float>(bar_y)));
        DrawRoundButton(c, font, Icon::Power, W - 26 - radius, bar_y, radius, "", Focused(static_cast<float>(W - 26 - radius), static_cast<float>(bar_y)));
        AddButtonHit(26.0f, static_cast<float>(bar_y - radius), 26.0f + 2 * radius, static_cast<float>(bar_y + radius), "-");
        AddButtonHit(26.0f + 2 * radius + 22, static_cast<float>(bar_y - radius), 26.0f + 4 * radius + 22, static_cast<float>(bar_y + radius), "ZL");
        AddButtonHit(static_cast<float>(W - 26 - 2 * radius), static_cast<float>(bar_y - radius), static_cast<float>(W - 26),
                     static_cast<float>(bar_y + radius), "+");
    }
}

// ---------------------------------------------------------------------------------------------
// A game brought forward (a style that goes from side to side, as WiiFlow's): its case large, and Start and Options

ShelfItem App::ItemFor(Game& game, int& budget, std::vector<std::shared_ptr<const Covers::Art>>& held) {
    ShelfItem item;
    if (game.form == Game::Form::Movie) {
        // (a movie: its picture, cut square, as its icon; its name)
        MovieArt(game, budget);
        if (!game.icon.empty()) {
            item.icon = &game.icon;
            item.icon_size = game.icon_size;
        }
        item.title = game.title;
        item.back_text = {game.file, HumanSize(game.size)};
        return item;
    }
    if (covers_shown) {
        if (auto art = Covers::Get(game, budget)) {
            item.cover = &art->image;
            item.full_wrap = art->full_wrap;
            held.push_back(std::move(art));
        }
    }
    if (game.form == Game::Form::Plugin) {
        // (its cases' own shape: a Wii case's, a 3DS one's, a CD's... with its cover, or with its icon on the front)
        if (const Plugins::Plugin* p = Plugins::Find(plugins, game.plugin)) {
            item.case_aspect = p->case_aspect;
            item.case_depth = p->case_depth;
            item.case_depth_own = Plugins::OwnCaseDepth();
            item.case_color = p->case_color;
            item.case_box = p->case_box;
        }
    } else if ((game.IsGame() || game.form == Game::Form::Installed) && IsSwitch2(game)) {
        static const u32 red = Plugins::CaseColor("switch2"); // (a Switch 2 game's own case; a Switch game's is clear)
        item.case_color = red;
    }
    LoadIcon(game, budget);
    // (a case of its own, from its icon and its name: once its icon was looked for, when it has one to look for; it is kept)
    const bool has_icon_to_read = !game.id.empty() || game.form == Game::Form::Homebrew || game.form == Game::Form::Group ||
                                  game.form == Game::Form::Plugin;
    if (!item.cover && (game.icon_tried || !has_icon_to_read)) {
        item.cover = MadeCover(game);
    }
    StepIcon(game);
    if (!game.icon.empty()) {
        item.icon = &game.icon;
        item.icon_size = game.icon_size;
    }
    item.title = game.title;
    item.publisher = game.publisher;
    item.badge = game.version;
    if (!game.version.empty()) {
        item.back_text.push_back("v" + game.version);
    }
    if (!game.note.empty()) {
        item.back_text.push_back(game.note);
    }
    if (!game.id.empty()) {
        item.back_text.push_back(game.id);
        if (!game.slot.empty()) {
            item.back_text.push_back("Slot: " + game.slot);
        }
    }
    item.back_text.push_back(game.file);
    // (a file cut in parts, for a card that takes none of 4 GB or more: the size is of them all)
    item.back_text.push_back(HumanSize(game.size) + (game.parts.size() > 1 ? " (" + std::to_string(game.parts.size()) + " parts)" : ""));
    if (!game.error.empty()) {
        item.back_text.push_back("Error: " + game.error);
    }
    return item;
}

bool App::ZoomStyle() const {
    if (styles.empty() || Arranged()) {
        return false;
    }
    const Style& s = styles[static_cast<std::size_t>(style)];
    return s.select == "zoom" || (s.select.empty() && s.navigation == "line");
}

Request App::ChooseGame(Game& game) {
    if (game.form == Game::Form::Movie) {
        return OpenPlayer(game);
    }
    if (modern_now) {
        return StartGame(game);
    }
    const Plugins::Plugin* plugged = game.form == Game::Form::Plugin ? Plugins::Find(plugins, game.plugin) : nullptr;
    if ((!game.IsGame() && game.form != Game::Form::Installed && game.form != Game::Form::Plugin) || !game.error.empty() ||
        (plugged && plugged->direct)) {
        return StartGame(game); // (a folder opened, a program started, a game that can't be: said)
    }
    const std::string screen = LaunchScreen(game);
    if (screen == "none") {
        return StartGame(game);
    }
    if (screen == "banner") {
        OpenLaunch();
        return {};
    }
    if (screen == "zoom") {
        OpenZoom();
        return {};
    }
    launch_from_banner = false;
    return BeginIntro(game);
}

// What a game chosen shows first: the style's launch screen (banner, intro, zoom, none), "none" for a game whose options
// skip it.
std::string App::LaunchScreen(const Game& game) {
    if (Value(ReadSettings(game.Folder() + "/game.cfg"), "launch_screen") == "off" || styles.empty()) {
        return "none";
    }
    const std::string& screen = CurStyle().launch.screen;
    if (screen == "banner" || screen == "intro" || screen == "none") {
        return screen;
    }
    if (screen == "zoom") {
        return Arranged() ? "intro" : "zoom";
    }
    return ZoomStyle() ? "zoom" : "intro";
}

Banner::Moving* App::LaunchBanner(const Game& game) {
    if (launch_banner_for != game.path) {
        launch_banner_for = game.path;
        launch_banner.reset();
        launch_banner_tex.clear();
        launch_banner_soft = {};
        launch_banner_soft_frame = -1;
        if (game.form == Game::Form::Plugin && game.banner_icon) {
            std::string why;
            launch_banner = Banner::DiscBanner(game.path, game.Folder(), 608, why);
            if (launch_banner) {
                launch_banner_tex.resize(static_cast<std::size_t>(launch_banner->Textures()));
                for (int k = 0; k < launch_banner->Textures(); ++k) {
                    Image& t = launch_banner_tex[static_cast<std::size_t>(k)];
                    launch_banner->Texture(k, t.px, t.w, t.h);
                }
            }
        }
    }
    return launch_banner.get();
}

void App::DrawLaunchBanner(Canvas& c, int x0, int y0, int x1, int y1, float alpha) {
    Banner::Moving* b = launch_banner.get();
    if (!b) {
        return;
    }
    // (60 frames a second from when the screen opened, as the Wii's: its start once, then its loop)
    const int frame = b->Frames() > 0 ? std::max(0, static_cast<int>((time - launch_at) * 60.0f)) : 0;
    // (as wide as fits: a Wii banner is made for a 16:9 screen, its 608 by 456 widened to it; a 3DS game's is as it is drawn)
    const bool soft = b->Soft();
    const float aspect = soft ? b->Aspect() : b->Aspect() * (16.0f / 9.0f) / (4.0f / 3.0f);
    const float rw = static_cast<float>(x1 - x0), rh = static_cast<float>(y1 - y0);
    float w = rw, h = rw / aspect;
    if (h > rh) {
        h = rh, w = rh * aspect;
    }
    const float bx = (x0 + x1) / 2.0f - w / 2, by = (y0 + y1) / 2.0f - h / 2;
    if (GpuSink* gpu = soft ? nullptr : GpuFor(c)) {
        std::vector<Banner::Piece> pieces;
        b->Pieces(frame, pieces);
        const int clip[4] = {static_cast<int>(std::ceil(bx)), static_cast<int>(std::ceil(by)), static_cast<int>(bx + w),
                             static_cast<int>(by + h)};
        for (Banner::Piece& p : pieces) {
            float xy[8];
            for (int k = 0; k < 4; ++k) {
                xy[2 * k] = bx + p.xy[2 * k] * w, xy[2 * k + 1] = by + p.xy[2 * k + 1] * h;
                p.colors[4 * k + 3] *= alpha;
            }
            const Image* tex = p.texture >= 0 && p.texture < static_cast<int>(launch_banner_tex.size())
                                   ? &launch_banner_tex[static_cast<std::size_t>(p.texture)]
                                   : nullptr;
            gpu->Piece(tex, xy, p.st, p.colors, p.black, p.white, p.wrap_s, p.wrap_t, clip);
        }
        return;
    }
    // (no GPU: a frame drawn by the CPU now and then, every fourth; a 3DS game's, drawn by threads of its own on the other
    // cores, taken at each of its 60 a second, as Toronja Loader shows it)
    const int every = soft ? 1 : 4;
    if (launch_banner_soft.Empty() || frame / every != launch_banner_soft_frame) {
        launch_banner_soft_frame = frame / every;
        b->DrawFrame(frame, launch_banner_soft.px, launch_banner_soft.w, launch_banner_soft.h);
        launch_banner_soft.gpu_stale = true;
    }
    DrawFitted(c, launch_banner_soft, bx, by, bx + w, by + h, alpha, false);
}

// A banner's sound, while its banner is shown: on the banner screen, or beside its case on the zoom screen.
void App::UpdateJingle() {
    std::string want;
    const Game* game = Selected();
    if (game && !styles.empty() && CurStyle().launch.banner_sound && launch_banner && launch_banner_for == game->path) {
        const bool banner_screen = mode == Mode::Launch && !launch_intro;
        const bool beside = (mode == Mode::Zoom || (mode == Mode::Sheet && zoom > 0.0f)) && CurStyle().launch.banner == "beside";
        if (banner_screen || beside) {
            want = game->path;
        }
    }
    if (want == jingle_for) {
        return;
    }
    jingle_for = want;
    if (want.empty()) {
        Sound::StopJingle();
        return;
    }
    std::vector<std::int16_t> pcm;
    int rate = 0;
    long long loop_from = -1;
    std::string why;
    if (Banner::DiscSound(game->path, game->Folder(), pcm, rate, loop_from, why)) {
        Sound::Jingle(pcm.data(), pcm.size() / 2, rate, loop_from, 1.0f);
    } else {
        Sound::StopJingle();
    }
}

void App::OpenLaunch() {
    launch_intro = false;
    launch_from_banner = true;
    launch_focus = 1;
    launch_at = time;
    focus_buttons = false;
    flipped = false;
    mode = Mode::Launch;
    Sound::Effect("open");
}

// The intro before the start (the style's), then the start itself; none, at once.
Request App::BeginIntro(Game& game) {
    zoom = 0.0f;
    const std::string intro = styles.empty() ? std::string{"none"} : CurStyle().launch.intro;
    if (intro == "none" || intro.empty() || Value(ReadSettings(game.Folder() + "/game.cfg"), "launch_screen") == "off") {
        mode = Mode::Shelf;
        return StartGame(game);
    }
    launch_intro = true;
    launch_at = time;
    mode = Mode::Launch;
    Sound::Effect(CurStyle().launch.sound.empty() ? std::string{"start"} : CurStyle().launch.sound);
    return {};
}

Request App::UpdateLaunch(const Input& in) {
    Game* game = Selected();
    if (!game) {
        mode = Mode::Shelf;
        return {};
    }
    if (launch_intro) {
        if (in.b) { // (stopped: back where it was chosen)
            launch_intro = false;
            mode = launch_from_banner ? Mode::Launch : Mode::Shelf;
            return {};
        }
        if (time - launch_at >= CurStyle().launch.seconds) {
            launch_intro = false;
            mode = Mode::Shelf;
            return StartGame(*game);
        }
        return {};
    }
    const StyleLaunch& L = CurStyle().launch;
    if (in.b) {
        mode = Mode::Shelf;
        Sound::Effect("close");
        return {};
    }
    if (L.arrows && (in.l || in.r || in.zl || in.zr)) {
        const int dir = in.r || in.zr ? 1 : -1;
        if (Arranged() && !slots.empty()) {
            const int n = static_cast<int>(slots.size());
            for (int step = 1; step < n; ++step) {
                const int at = ((slot_sel + dir * step) % n + n) % n;
                if (slots[at] >= 0) {
                    slot_sel = at;
                    selected = slots[at];
                    break;
                }
            }
        } else {
            Jump(dir);
        }
        launch_at = time;
        Sound::Effect("move");
        if (Game* now = Selected(); now && ((!now->IsGame() && now->form != Game::Form::Installed && now->form != Game::Form::Plugin) ||
                                            !now->error.empty())) {
            mode = Mode::Shelf; // (a folder, a program: not one of the games)
        }
        return {};
    }
    const int last = L.gear ? 2 : 1;
    if (in.left && launch_focus > 0) {
        --launch_focus;
        Sound::Effect("focus");
    }
    if (in.right && launch_focus < last) {
        ++launch_focus;
        Sound::Effect("focus");
    }
    if (in.x || (in.a && launch_focus == 2)) {
        OpenSheet(); // (its options; B there comes back here)
        return {};
    }
    if (in.a && launch_focus == 0) {
        mode = Mode::Shelf;
        Sound::Effect("close");
        return {};
    }
    if (in.a || in.plus) {
        launch_from_banner = true;
        return BeginIntro(*game);
    }
    return {};
}

Request App::LaunchAt(int x, int y) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (x < it->x0 || x > it->x1 || y < it->y0 || y > it->y1 || it->action.rfind("launch_", 0) != 0) {
            continue;
        }
        Pressed(it->x0, it->y0, it->x1, it->y1);
        Input press;
        if (it->action == "launch_prev" || it->action == "launch_next") {
            press.l = it->action == "launch_prev";
            press.r = it->action == "launch_next";
        } else {
            launch_focus = it->action == "launch_back" ? 0 : it->action == "launch_start" ? 1 : 2;
            press.a = true;
        }
        return UpdateLaunch(press);
    }
    return {};
}

namespace {
float Ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
// (a see-through shade from top to bottom, always on the canvas: over the pictures the GPU draws under it)
void ShadeV(Canvas& c, int x, int y, int w, int h, u32 top, u32 bottom) {
    for (int row = 0; row < h; ++row) {
        c.FillRect(x, y + row, w, 1, MixColor(top, bottom, h <= 1 ? 0.0f : row / float(h - 1)));
    }
}
// (a triangle filled on the canvas, row by row: the banner's arrows)
void FillTriangle(Canvas& c, float ax, float ay, float bx, float by, float cx, float cy, u32 color) {
    const float y0 = std::min({ay, by, cy}), y1 = std::max({ay, by, cy});
    for (int y = static_cast<int>(y0); y <= static_cast<int>(y1); ++y) {
        float lo = 1e9f, hi = -1e9f;
        const float py = y + 0.5f;
        const float xs[3][4] = {{ax, ay, bx, by}, {bx, by, cx, cy}, {cx, cy, ax, ay}};
        for (const auto& e : xs) {
            if ((py >= e[1] && py <= e[3]) || (py >= e[3] && py <= e[1])) {
                if (std::abs(e[3] - e[1]) < 1e-3f) {
                    continue;
                }
                const float x = e[0] + (e[2] - e[0]) * (py - e[1]) / (e[3] - e[1]);
                lo = std::min(lo, x), hi = std::max(hi, x);
            }
        }
        if (hi >= lo) {
            c.FillRect(static_cast<int>(lo), y, std::max(1, static_cast<int>(hi - lo)), 1, color);
        }
    }
}
// (the corners of a rounded frame cut out: what is outside the rounding painted over, and its edge drawn)
void FrameCorners(Canvas& c, int x, int y, int w, int h, int r, u32 outside, u32 edge, int edge_w) {
    for (int k = 0; k < 4; ++k) {
        const int ox = k % 2 ? x + w - r : x, oy = k / 2 ? y + h - r : y;
        const float cx = k % 2 ? static_cast<float>(x + w - r) : static_cast<float>(x + r);
        const float cy = k / 2 ? static_cast<float>(y + h - r) : static_cast<float>(y + r);
        for (int py = oy; py < oy + r; ++py) {
            for (int px = ox; px < ox + r; ++px) {
                const float d = std::hypot(px + 0.5f - cx, py + 0.5f - cy);
                if (d > r) {
                    c.Blend(px, py, outside, static_cast<u8>(std::clamp((d - r) * 255.0f, 0.0f, 255.0f)));
                }
                if (edge_w > 0 && d > r - edge_w && d <= r + 0.5f) {
                    c.Blend(px, py, edge, 0xFF);
                }
            }
        }
    }
    if (edge_w > 0) {
        c.FillRect(x + r, y, w - 2 * r, edge_w, edge);
        c.FillRect(x + r, y + h - edge_w, w - 2 * r, edge_w, edge);
        c.FillRect(x, y + r, edge_w, h - 2 * r, edge);
        c.FillRect(x + w - edge_w, y + r, edge_w, h - 2 * r, edge);
    }
}
} // namespace

void App::DrawLaunch(Canvas& c) {
    Game* game = Selected();
    if (!game || styles.empty()) {
        return;
    }
    Style& st = CurStyle();
    StyleLaunch& L = st.launch;
    const int W = c.Width(), H = c.Height();
    int budget = 1;
    std::vector<std::shared_ptr<const Covers::Art>> held;
    const ShelfItem item = ItemFor(*game, budget, held);
    StyleSelected sel;
    sel.cover = item.cover;
    sel.id = game->id;
    sel.name = game->title;
    const Image* picture = LaunchPicture(st, sel, time);
    // (its face without a picture: its icon, as a picture of its own for the GPU; else its cover)
    LoadIcon(*game, budget);
    if (launch_icon_for != game->path) {
        launch_icon = {};
        launch_icon_for = game->path;
        if (!game->icon.empty() && game->icon_size > 0) {
            launch_icon.w = launch_icon.h = game->icon_size;
            launch_icon.px = game->icon;
        }
    }
    Banner::Moving* moving = launch_intro ? nullptr : LaunchBanner(*game);
    const Image* face = !launch_icon.Empty() && L.fallback != "cover" ? &launch_icon : item.cover && !item.cover->Empty() ? item.cover
                        : !launch_icon.Empty()                        ? &launch_icon
                                                                      : nullptr;
    if (launch_intro) {
        DrawIntro(c, *game, picture, face);
        return;
    }

    // ---- the banner: the game's picture in a rounded frame (or its icon floating), and its buttons on a band below
    const float in_t = Ease((time - launch_at) / 0.35f);
    FillGradientV(c, 0, 0, W, H, L.backdrop, L.backdrop);
    const int fx = 22, fy = 16, fw = W - 44, fh = H - 196, fr = 46;
    if (moving) {
        // (its disc's banner, as the Wii's menu showed it: on black, the whole of it in the frame)
        FillGradientV(c, fx, fy, fw, fh, MakeColor(0, 0, 0), MakeColor(0, 0, 0));
        DrawLaunchBanner(c, fx, fy, fx + fw, fy + fh, in_t);
        picture = nullptr;
    } else if (picture) {
        DrawFitted(c, *picture, static_cast<float>(fx), static_cast<float>(fy), static_cast<float>(fx + fw), static_cast<float>(fy + fh), in_t);
    } else {
        FillGradientV(c, fx, fy, fw, fh, L.frame_top, L.frame_bottom);
        if (face) {
            const float size = 250.0f, bob = std::sin(time * 1.7f) * 10.0f;
            const float cx = W / 2.0f, mid = fy + fh * (L.info ? 0.36f : 0.5f), cy = mid + bob;
            ShadeV(c, static_cast<int>(cx - size * 0.32f), static_cast<int>(mid + size / 2 + 14), static_cast<int>(size * 0.64f), 6,
                          MakeColor(0, 0, 0, static_cast<u8>(0x30 - bob)), MakeColor(0, 0, 0, 0));
            DrawFitted(c, *face, cx - size / 2, cy - size / 2, cx + size / 2, cy + size / 2, in_t, false);
        }
    }
    FrameCorners(c, fx, fy, fw, fh, fr, L.backdrop, L.border, 5);
    if (L.info) {
        std::string facts = game->publisher;
        if (!game->version.empty()) {
            facts += (facts.empty() ? "v" : "   v") + game->version;
        }
        if (moving) {
            // (the banner has its own title: nothing over it)
        } else if (picture) {
            // (on a band at the frame's foot, so that the picture shows above it)
            ShadeV(c, fx + 5, fy + fh - 130, fw - 10, 125, MakeColor(0, 0, 0, 0), MakeColor(0, 0, 0, 0xB0));
            font.Draw(c, fx + 60, fy + fh - 56, font.Truncate(game->title, 30, fw - 120), 30, 0xFFFFFFFFu);
            font.Draw(c, fx + 60, fy + fh - 24, font.Truncate(facts, 18, fw - 120), 18, MakeColor(0xE0, 0xE4, 0xEA));
        } else {
            const std::string title = font.Truncate(game->title, 34, fw - 120);
            font.Draw(c, (W - font.Measure(title, 34)) / 2, fy + static_cast<int>(fh * 0.36f) + 190, title, 34, L.text);
            font.Draw(c, (W - font.Measure(facts, 19)) / 2, fy + static_cast<int>(fh * 0.36f) + 226, facts, 19, L.text_dim);
        }
    }
    if (mode != Mode::Launch) {
        return; // (its options over it: the picture alone behind them, no buttons)
    }
    if (L.arrows && games.size() > 1) {
        const float ay = fy + fh / 2.0f, pulse = 4.0f * std::sin(time * 3.0f);
        FillTriangle(c, 62 - pulse, ay, 88 - pulse, ay - 26, 88 - pulse, ay + 26, L.ring);
        FillTriangle(c, W - 62 + pulse, ay, W - 88 + pulse, ay - 26, W - 88 + pulse, ay + 26, L.ring);
        hits.push_back({40.0f, ay - 40, 110.0f, ay + 40, -1, -1, "launch_prev"});
        hits.push_back({W - 110.0f, ay - 40, W - 40.0f, ay + 40, -1, -1, "launch_next"});
    }
    // the band and its buttons
    const int by = fy + fh + 14, bh = H - by;
    c.FillRect(0, by, W, bh, L.bar);
    const int pw = 330, ph = 92, py = by + (bh - ph) / 2 - 6;
    const int gap = 60, px0 = W / 2 - gap / 2 - pw, px1 = W / 2 + gap / 2;
    const auto button = [&](int x, int y, int w, int h, int r, const std::string& label, bool focused) {
        c.FillRoundRect(x + 2, y + 5, w, h, r, MakeColor(0, 0, 0, 0x28));
        if (focused) {
            c.FillRoundRect(x - 6, y - 6, w + 12, h + 12, r + 6, L.ring);
        }
        c.FillRoundRect(x, y, w, h, r, L.button);
        if (!label.empty()) {
            font.Draw(c, x + (w - font.Measure(label, 32)) / 2, CenterBaseline(y, h, 32), label, 32, L.button_text);
        }
    };
    button(px0, py, pw, ph, ph / 2, L.back_label, launch_focus == 0);
    button(px1, py, pw, ph, ph / 2, L.start_label, launch_focus == 1);
    hits.push_back({static_cast<float>(px0), static_cast<float>(py), static_cast<float>(px0 + pw), static_cast<float>(py + ph), -1, -1, "launch_back"});
    hits.push_back({static_cast<float>(px1), static_cast<float>(py), static_cast<float>(px1 + pw), static_cast<float>(py + ph), -1, -1, "launch_start"});
    if (L.gear) {
        const int gs = 76, gx = W - 60 - gs, gy = by + (bh - gs) / 2 - 6;
        button(gx, gy, gs, gs, gs / 2, "", launch_focus == 2);
        DrawIcon(c, Icon::Gear, gx + gs / 2.0f, gy + gs / 2.0f, gs * 0.52f, L.button_text);
        hits.push_back({static_cast<float>(gx), static_cast<float>(gy), static_cast<float>(gx + gs), static_cast<float>(gy + gs), -1, -1, "launch_options"});
    }
    if (L.arrows && games.size() > 1 && Labels()) {
        const std::string other = "L / R  other games";
        font.Draw(c, 60, by + bh - 18, other, 16, L.text_dim);
    }
}

// The intro as the game starts: the style's kind of it, over `seconds`.
void App::DrawIntro(Canvas& c, Game& game, const Image* picture, const Image* face) {
    const StyleLaunch& L = CurStyle().launch;
    const int W = c.Width(), H = c.Height();
    const float p = std::clamp((time - launch_at) / std::max(0.2f, L.seconds), 0.0f, 1.0f);
    const float out = Ease((p - 0.7f) / 0.3f); // (the last part: to black)
    const std::string& kind = L.intro;
    FillGradientV(c, 0, 0, W, H, 0xFF000000u, 0xFF000000u);
    const auto face_at = [&](float cx, float cy, float size, float alpha) {
        if (face) {
            DrawFitted(c, *face, cx - size / 2, cy - size / 2, cx + size / 2, cy + size / 2, alpha, false);
        }
    };
    if (kind == "zoom") {
        // (its face grows from the middle to past the screen's edges)
        const float s = Ease(p / 0.85f);
        const float size = 220.0f + (H * 2.4f - 220.0f) * s * s;
        face_at(W / 2.0f, H / 2.0f, size, 1.0f - Ease((p - 0.55f) / 0.35f));
    } else if (kind == "waves") {
        // (ribbons of light, the game's picture over them, its icon and its name at the left)
        static StyleLayer grad, waves;
        grad.type = "gradient", grad.top = MakeColor(0x0A, 0x1A, 0x48), grad.bottom = MakeColor(0x02, 0x06, 0x18);
        waves.type = "waves", waves.color = MakeColor(0xB8, 0xD8, 0xFF, 0x70), waves.count = 4, waves.y = 0.55f, waves.speed = 1.6f;
        DrawLayerAlone(c, grad, time);
        DrawLayerAlone(c, waves, time);
        if (picture) {
            DrawFitted(c, *picture, 0, 0, static_cast<float>(W), static_cast<float>(H), 0.75f * Ease(p / 0.4f));
        }
        const float slide = (1.0f - Ease(p / 0.35f)) * 80.0f;
        face_at(230.0f - slide, H / 2.0f, 210.0f, Ease(p / 0.3f));
        font.Draw(c, static_cast<int>(370 - slide), H / 2 - 4, font.Truncate(game.title, 34, W - 420), 34,
                  WithAlpha(0xFFFFFFFFu, static_cast<u8>(255 * Ease(p / 0.3f))));
        font.Draw(c, static_cast<int>(370 - slide), H / 2 + 34, game.publisher, 19,
                  WithAlpha(MakeColor(0xC8, 0xD4, 0xEC), static_cast<u8>(255 * Ease(p / 0.3f))));
    } else if (kind == "hero") {
        // (its picture full, its icon and name at the foot, and a ring turning: starting)
        if (picture) {
            DrawFitted(c, *picture, 0, 0, static_cast<float>(W), static_cast<float>(H), Ease(p / 0.3f));
        } else {
            FillGradientV(c, 0, 0, W, H, MakeColor(0x16, 0x1A, 0x24), MakeColor(0x05, 0x06, 0x0A));
        }
        ShadeV(c, 0, H - 260, W, 260, MakeColor(0, 0, 0, 0), MakeColor(0, 0, 0, 0xE0));
        face_at(150.0f, H - 130.0f, 150.0f, Ease(p / 0.25f));
        font.Draw(c, 250, H - 140, font.Truncate(game.title, 34, W - 520), 34, 0xFFFFFFFFu);
        font.Draw(c, 250, H - 104, "Starting...", 20, MakeColor(0xC8, 0xCC, 0xD4));
        for (int k = 0; k < 10; ++k) {
            const float a = time * 6.0f + k * 0.628f;
            const float alpha = 0.15f + 0.85f * k / 9.0f;
            DrawSoftDisc(c, W - 110 + 26 * std::cos(a), H - 120 + 26 * std::sin(a), 5.0f, MakeColor(0xFF, 0xFF, 0xFF, static_cast<u8>(255 * alpha)),
                         MakeColor(0xFF, 0xFF, 0xFF, 0));
        }
    } else if (kind == "insert") {
        // (its face put in from above, as a cartridge is, then a flash)
        const float drop = Ease(p / 0.45f);
        const float bounce = p > 0.45f && p < 0.6f ? std::sin((p - 0.45f) / 0.15f * 3.14159f) * 14.0f : 0.0f;
        const float cy = -200.0f + (H / 2.0f + 200.0f) * drop - bounce;
        face_at(W / 2.0f, cy, 300.0f, 1.0f);
        const float flash = p > 0.6f ? std::max(0.0f, 1.0f - (p - 0.6f) / 0.2f) : 0.0f;
        if (flash > 0) {
            c.FillRect(0, 0, W, H, WithAlpha(0xFFFFFFFFu, static_cast<u8>(255 * flash)));
        }
    } else if (kind == "flash") {
        // (a white flash, then its face blinking twice)
        const float flash = 1.0f - Ease(p / 0.25f);
        const bool lit = p < 0.25f || static_cast<int>(p * 10) % 2 == 0;
        if (lit) {
            face_at(W / 2.0f, H / 2.0f, 260.0f, 1.0f);
        }
        if (flash > 0) {
            c.FillRect(0, 0, W, H, WithAlpha(0xFFFFFFFFu, static_cast<u8>(255 * flash)));
        }
    } else {
        // fade: its picture (else its face) brought up, then down to black
        if (picture) {
            DrawFitted(c, *picture, 0, 0, static_cast<float>(W), static_cast<float>(H), Ease(p / 0.3f));
        } else {
            face_at(W / 2.0f, H / 2.0f, 260.0f + 40.0f * p, Ease(p / 0.3f));
        }
    }
    if (out > 0) {
        c.FillRect(0, 0, W, H, MakeColor(0, 0, 0, static_cast<u8>(255 * out)));
    }
}

void App::OpenZoom() {
    Game* game = Selected();
    if (!game) {
        return;
    }
    // (where its case is now: the place drawn for it on the last frame; none, the middle of the shelf, found as it is drawn)
    const int chosen = selected + lap * static_cast<int>(games.size());
    zoom_x0 = zoom_y0 = zoom_x1 = zoom_y1 = 0.0f;
    for (const Hit& h : hits) {
        if (h.place == chosen && h.action.empty()) {
            zoom_x0 = h.x0, zoom_y0 = h.y0, zoom_x1 = h.x1, zoom_y1 = h.y1;
        }
    }
    zoom = 0.0f;
    zoom_out = false;
    zoom_focus = 0;
    zoom_flipped = false;
    zoom_flip = 0.0f;
    focus_buttons = false;
    flipped = false;
    // (what is on of its mods, said beside it)
    std::string on;
    for (const PatchFolder& p : PatchFolders(game->Folder() + "/exefs_patches", {}, true)) {
        if (p.on > 0) {
            on += (on.empty() ? "" : ", ") + (p.name.empty() ? std::string{"loose patches"} : p.name);
        }
    }
    const bool mods_off = Value(ReadSettings(game->Folder() + "/game.cfg"), "mods") == "off";
    zoom_mods = std::string{mods_off ? "Off" : "On"} + (on.empty() ? ", no patches on" : "; patches: " + on);
    launch_at = time; // (its banner, beside it: from its start)
    mode = Mode::Zoom;
}

std::vector<std::string> App::BackgroundFolders() const {
    // (each style's "images", for its launch screen and its layers: absolute, or in the style's own folder)
    std::vector<std::string> out{"/nx2-flow/backgrounds"};
    const auto folder_of = [](const Style& st, const std::string& images) {
        return images[0] == '/' ? images : st.folder + "/" + images;
    };
    const auto add = [&](const Style& st, const std::string& images) {
        if (!images.empty() && std::find(out.begin(), out.end(), folder_of(st, images)) == out.end()) {
            out.push_back(folder_of(st, images));
        }
    };
    for (const Style& st : styles) {
        add(st, st.launch.images);
        for (const StyleLayer& l : st.background) {
            add(st, l.images);
        }
    }
    // (the one in use first: what is downloaded goes there)
    if (!styles.empty() && style >= 0 && style < static_cast<int>(styles.size()) && !styles[style].launch.images.empty()) {
        const std::string mine = folder_of(styles[style], styles[style].launch.images);
        out.erase(std::find(out.begin(), out.end(), mine));
        out.insert(out.begin(), mine);
    }
    return out;
}

Request App::UpdateZoom(const Input& in) {
    Game* game = Selected();
    if (!game) {
        mode = Mode::Shelf;
        return {};
    }
    if (zoom_out) {
        return {}; // (going back to its place)
    }
    if (in.b) {
        zoom_out = true;
        return {};
    }
    if (in.left || in.up) {
        zoom_focus = 0;
    }
    if (in.right || in.down) {
        zoom_focus = 1;
    }
    if (in.y) {
        zoom_flipped = !zoom_flipped;
    }
    if (in.x || (in.a && zoom_focus == 1)) {
        OpenSheet(); // (its options; B there comes back here)
        return {};
    }
    if (in.a) {
        launch_from_banner = false;
        return BeginIntro(*game);
    }
    return {};
}

Request App::ZoomAt(int x, int y) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (x < it->x0 || x > it->x1 || y < it->y0 || y > it->y1 || it->action.rfind("zoom_", 0) != 0) {
            continue;
        }
        Pressed(it->x0, it->y0, it->x1, it->y1);
        Input press;
        if (it->action == "zoom_flip") {
            press.x = true;
        } else {
            zoom_focus = it->action == "zoom_options" ? 1 : 0;
            press.a = true;
        }
        return UpdateZoom(press);
    }
    zoom_out = true; // (beside them: back to the shelf)
    return {};
}

namespace {
// A rectangle with round corners, by the GPU: in its order with the rest it draws (a canvas's is over all of it).
void GpuRoundRect(GpuSink& gpu, float x, float y, float w, float h, float r, u32 color) {
    r = std::min({r, w / 2, h / 2});
    std::vector<float> xy;
    const auto tri = [&](float ax, float ay, float bx, float by, float cx, float cy) {
        xy.insert(xy.end(), {ax, ay, bx, by, cx, cy});
    };
    const auto rect = [&](float x0, float y0, float x1, float y1) {
        tri(x0, y0, x1, y0, x0, y1);
        tri(x1, y0, x1, y1, x0, y1);
    };
    rect(x + r, y, x + w - r, y + h);
    rect(x, y + r, x + r, y + h - r);
    rect(x + w - r, y + r, x + w, y + h - r);
    constexpr int kSteps = 6;
    const float corners[4][3] = {{x + r, y + r, 3.14159265f}, {x + w - r, y + r, 4.71238898f}, {x + w - r, y + h - r, 0.0f},
                                 {x + r, y + h - r, 1.57079633f}};
    for (const auto& k : corners) {
        for (int s = 0; s < kSteps; ++s) {
            const float a0 = k[2] + 1.57079633f * s / kSteps, a1 = k[2] + 1.57079633f * (s + 1) / kSteps;
            tri(k[0], k[1], k[0] + r * std::cos(a0), k[1] + r * std::sin(a0), k[0] + r * std::cos(a1), k[1] + r * std::sin(a1));
        }
    }
    std::vector<u32> colors(xy.size() / 2, color);
    gpu.Triangles(xy.data(), colors.data(), static_cast<int>(colors.size()));
}
} // namespace

void App::DrawZoom(Canvas& c) {
    Game* game = Selected();
    if (!game) {
        return;
    }
    const int W = c.Width(), H = c.Height();
    const float t = zoom * zoom * (3.0f - 2.0f * zoom);
    const bool own = mode == Mode::Zoom; // (else under the game's options, opened from here)
    const u8 dim = static_cast<u8>(0xD8 * t);
    // (with the GPU: the dimming, the case and the card drawn by it, in order, so the banner can go over the card; the CPU's
    // drawing of a case this large was what kept this screen under 30 frames a second)
    GpuSink* gpu = GpuFor(c);
    const u32 dim_color = g_theme_light ? MakeColor(0xF2, 0xF2, 0xF2, dim) : MakeColor(0x10, 0x11, 0x13, dim);
    if (gpu) {
        gpu->Gradient(0, 0, W, H, dim_color, dim_color);
    } else {
        c.FillRect(0, 0, W, H, dim_color);
    }

    // the case: from its place on the shelf to the left of the screen, large, turning a little to and fro
    float x0 = zoom_x0, y0 = zoom_y0, x1 = zoom_x1, y1 = zoom_y1;
    if (x1 <= x0 || y1 <= y0) {
        ShelfView v;
        v.x = 0, v.y = 58, v.w = W, v.h = H - 58 - 164;
        const float ch = ShelfCaseHeight(v);
        const float cy = v.y + v.h * 0.47f;
        x0 = W / 2.0f - ch * kCaseAspect / 2, x1 = W / 2.0f + ch * kCaseAspect / 2, y0 = cy - ch / 2, y1 = cy + ch / 2;
    }
    const float big = std::min(H * 0.72f, 540.0f);
    int budget = 1;
    std::vector<std::shared_ptr<const Covers::Art>> held;
    const ShelfItem item = ItemFor(*game, budget, held);
    // (its own shape, another console's case or box as it really is: as large as fits left of the card, in the middle of that
    // room, up and across. From its place on the shelf, where it stood as wide as this console's, on the same floor)
    const float aspect = item.case_aspect > 0.0f ? item.case_aspect : kCaseAspect;
    const float card_left = W * 0.30f + big * kCaseAspect / 2 + 34; // (the card's edge: where it is for this console's case)
    const float room_l = 60.0f, room_r = card_left - 44.0f;
    const float big_h = std::min(big, (room_r - room_l) / aspect);
    const float h0 = (y1 - y0) * kCaseAspect / aspect, cy0 = y1 - h0 / 2;
    BoxPose pose;
    pose.aspect = aspect;
    pose.cx = (x0 + x1) / 2 + ((room_l + room_r) / 2 - (x0 + x1) / 2) * t;
    pose.cy = cy0 + (H * 0.47f - cy0) * t;
    pose.h = h0 + (big_h - h0) * t;
    pose.yaw = 0.16f * std::sin(time * 0.8f) * t * (1.0f - std::min(1.0f, std::abs(zoom_spin_yaw) * 2.0f)) - 3.14159265f * zoom_flip +
               zoom_spin_yaw;
    pose.pitch = 0.035f * std::sin(time * 0.6f) * t + zoom_spin_pitch;
    {
        // (by the GPU when there is one, after the dimming; else on the canvas)
        const Canvas* gpu_canvas = g_gpu_canvas;
        if (!gpu) {
            g_gpu_canvas = nullptr;
        }
        if (g_shelf_cases) {
            DrawCase3D(c, font, item, pose, kColShelfTop, true);
        } else {
            const float turn = std::abs(std::cos(3.14159265f * zoom_flip));
            const float fw = pose.h * aspect * std::max(0.02f, turn);
            const bool back = zoom_flip > 0.5f;
            Quad q;
            q.x0 = pose.cx - fw / 2, q.x1 = pose.cx + fw / 2;
            q.top0 = q.top1 = pose.cy - pose.h / 2;
            q.h0 = q.h1 = pose.h;
            if (item.cover && !(back && !item.full_wrap)) {
                const float u0 = item.full_wrap ? (back ? 0.0f : 1.0f - kWrapFace) : 0.0f;
                const float u1 = item.full_wrap ? (back ? kWrapFace : 1.0f) : 1.0f;
                BlitQuad(c, *item.cover, q, u0, u1, 0.0f, kColShelfTop, false, true);
            } else if (back) {
                DrawTextBack(c, font, item, static_cast<int>(q.x0), static_cast<int>(q.top0), static_cast<int>(fw), static_cast<int>(pose.h));
            }
        }
        g_gpu_canvas = gpu_canvas;
    }
    const float half_w = pose.h * aspect / 2;
    if (own) {
        hits.push_back({pose.cx - half_w, pose.cy - pose.h / 2, pose.cx + half_w, pose.cy + pose.h / 2, -1, -1, "zoom_flip"});
    }
    if (t < 0.2f) {
        return;
    }

    // beside it: what it is, how it starts, and the two buttons
    const int px = static_cast<int>(W * 0.30f + big * kCaseAspect / 2 + 70 + (1.0f - t) * 140), pw = W - 60 - px;
    // (on a card of its own, so the shelf behind doesn't show through the text)
    if (gpu) {
        GpuRoundRect(*gpu, static_cast<float>(px - 36), 96.0f, static_cast<float>(W - 36 - (px - 36)), static_cast<float>(H - 96 - 100),
                     18.0f, WithAlpha(kColBg, static_cast<u8>(0xF4 * t)));
    } else {
        c.FillRoundRect(px - 36, 96, W - 36 - (px - 36), H - 96 - 100, 18, WithAlpha(kColBg, static_cast<u8>(0xF4 * t)));
    }
    int ty = 150;
    // (its moving banner, a Wii disc's, at the top of the card, as WiiFlow shows it beside the case: the style says)
    const bool banner = !styles.empty() && CurStyle().launch.banner == "beside" && LaunchBanner(*game) != nullptr;
    if (banner) {
        const int bw = std::min(pw + 24, 400), bh = bw * 9 / 16;
        const int bx = px - 12 + (pw + 24 - bw) / 2;
        // (behind it: dark for a Wii disc's, which fills its frame; light for a 3DS game's, a model made to be seen on white)
        const u32 frame = launch_banner->Soft() ? WithAlpha(0xFFE6E4E4u, static_cast<u8>(0xFF * t))
                                                : WithAlpha(0xFF000000u, static_cast<u8>(0x60 * t));
        if (gpu) {
            GpuRoundRect(*gpu, static_cast<float>(bx - 4), 108.0f, static_cast<float>(bw + 8), static_cast<float>(bh + 8), 12.0f, frame);
        } else {
            c.FillRoundRect(bx - 4, 112 - 4, bw + 8, bh + 8, 12, frame);
        }
        DrawLaunchBanner(c, bx, 112, bx + bw, 112 + bh, t);
        ty = 112 + bh + 44;
    }
    std::vector<std::string> lines = WrapLines(font, game->title, 32, pw);
    const std::size_t most_lines = banner ? 2 : 3;
    if (lines.size() > most_lines) {
        lines.resize(most_lines);
        lines.back() = font.Truncate(lines.back() + "...", 32, pw);
    }
    for (const std::string& line : lines) {
        font.Draw(c, px, ty, line, 32, kColText);
        ty += 40;
    }
    std::string under = game->publisher;
    if (!game->version.empty()) {
        under += (under.empty() ? "" : "   ") + std::string{"v"} + game->version;
    }
    if (!under.empty()) {
        font.Draw(c, px, ty, font.Truncate(under, 18, pw), 18, kColTextDim);
        ty += 28;
    }
    if (!game->note.empty()) {
        font.Draw(c, px, ty, font.Truncate(game->note, 16, pw), 16, kColTextDim);
        ty += 24;
    }
    ty += 18;
    const bool layered = StartsLayered(*game);
    std::vector<std::pair<const char*, std::string>> facts;
    if (game->form == Game::Form::Plugin) {
        // (a plugin's game: the program that starts it, and its file)
        const Plugins::Plugin* p = Plugins::Find(plugins, game->plugin);
        facts.push_back({"Starts with", !p ? game->plugin : p->program.empty() || p->program == p->name ? p->name : p->program});
        facts.push_back({"Size", HumanSize(game->size)});
    } else {
        facts = {
#ifdef NX2FLOW_SWITCH1
            {"Starts with", layered ? (lfs.usable ? "Atmosphère (in place of a title)" : "Can't start (needs Atmosphère)") : "Game loader"},
#else
            {"Starts with", layered ? (lfs.usable ? "kaiHEN LayeredFS" : "Game loader (LayeredFS unavailable)") : "Game loader"},
#endif
            {"Save slot", game->slot.empty() ? std::string{"default"} : game->slot},
            {"Mods", zoom_mods},
            {"Size", HumanSize(game->size)},
        };
    }
    const int facts_top = ty;
    for (const auto& [label, value] : facts) {
        font.Draw(c, px, ty, label, 16, kColTextDim);
        font.Draw(c, px + 130, ty, font.Truncate(value, 17, pw - 130 - (banner ? 300 : 0)), 17, kColText);
        ty += 28;
    }

    // (under the facts; with the banner over them, at their right, so that the card holds it all)
    const int radius = banner ? 42 : 50;
    const int by = banner ? facts_top + 24 : std::max(ty + 90, static_cast<int>(H * 0.70f));
    const struct {
        Icon icon;
        const char* label;
        const char* action;
    } buttons[] = {{Icon::Play, "Start", "zoom_start"}, {Icon::Gear, "Game settings", "zoom_options"}};
    for (int k = 0; k < 2; ++k) {
        const int bx = banner ? px + pw - radius - 6 - (1 - k) * 140 : px + radius + 10 + k * 190;
        const bool lit = own && zoom_focus == k;
        if (lit) {
            FillDisc(c, static_cast<float>(bx), static_cast<float>(by), radius + 7.0f, kColAccent);
        }
        DrawRoundButton(c, font, buttons[k].icon, bx, by, radius, Labels() && k == 1 ? "Y" : "", lit);
        font.Draw(c, bx - font.Measure(buttons[k].label, 20) / 2, by + radius + 34, buttons[k].label, 20, lit ? kColAccent : kColText);
        if (own) {
            hits.push_back({static_cast<float>(bx - radius - 10), static_cast<float>(by - radius - 10), static_cast<float>(bx + radius + 10),
                            static_cast<float>(by + radius + 44), -1, -1, buttons[k].action});
        }
    }
    if (own) {
        DrawHints(c, {{"A", zoom_focus == 0 ? "Start" : "Game settings"}, {"< >", "Choose"}, {"X", "Game settings"}, {"Y", "Flip"}, {"B", "Back"}}, 0);
    }
}

// ---------------------------------------------------------------------------------------------
// The views screen (Settings > Views) and the place screen (a game's or program's views and folders)

namespace {
#ifdef NX2FLOW_SWITCH1
const char* const kSources[] = {"games", "switch1", "homebrew", "installed", "all", "picks"}; // (no Switch 2 games here)
#else
const char* const kSources[] = {"games", "switch2", "switch1", "homebrew", "installed", "all", "picks"};
#endif
/// The sources a view can have: the menu's own, then every plugin's games together and each plugin's.
std::vector<std::string> SourceList(const std::vector<Plugins::Plugin>& plugins) {
    std::vector<std::string> out(std::begin(kSources), std::end(kSources));
    if (!plugins.empty()) {
        out.push_back("plugins");
    }
    for (const Plugins::Plugin& p : plugins) {
        out.push_back("plugin:" + p.id);
    }
    return out;
}
std::string SourceName(const std::string& s, const std::vector<Plugins::Plugin>& plugins) {
    if (s.rfind("plugin:", 0) == 0) {
        const Plugins::Plugin* p = Plugins::Find(plugins, s.substr(7));
        return p ? p->name : s.substr(7) + " (no plugin)";
    }
    return s == "games"      ? "All games"
           : s == "switch2"  ? "Switch 2"
           : s == "switch1"  ? "Switch 1"
           : s == "homebrew" ? "Homebrew"
           : s == "installed" ? "Installed"
           : s == "all"      ? "All + Homebrew"
           : s == "plugins"  ? "Plugins"
                             : "Custom picks";
}
} // namespace

void App::OpenViews() {
    views_cursor = view;
    mode = Mode::Views;
}

void App::UpdateViews(const Input& in) {
    // rows: each view, then "New view", then each folder of the view in use, then "New folder"
    const int nv = static_cast<int>(views.size());
    const int nf = views.empty() || !CardRoot().empty() ? 0 : static_cast<int>(views[view].folders.size());
    const int count = nv + 1 + nf + 1;
    if (in.b) {
        SaveViews();
        mode = Mode::Settings;
        return;
    }
    if (in.up && views_cursor > 0) {
        --views_cursor;
    }
    if (in.down && views_cursor < count - 1) {
        ++views_cursor;
    }
    ActOnViewRow(views_cursor, in);
}

void App::ActOnViewRow(int k, const Input& in) {
    const int nv = static_cast<int>(views.size());
    const int nf = views.empty() || !CardRoot().empty() ? 0 : static_cast<int>(views[view].folders.size());
    if (k < nv) {
        ViewDef& v = views[k];
        if (in.left || in.right) {
            const std::vector<std::string> sources = SourceList(plugins);
            const int n = static_cast<int>(sources.size());
            int at = 0;
            for (int s = 0; s < n; ++s) {
                if (v.source == sources[s]) {
                    at = s;
                }
            }
            v.source = sources[(at + (in.left ? n - 1 : 1)) % n];
            if (k == view) {
                BuildView();
            }
        }
        if (in.a) {
            OpenViewEdit(k);
            return;
        }
        if (in.y && !ViewMissing(v).empty()) {
            Notice(ViewMissing(v), true); // (its program isn't there: its games couldn't be started)
        } else if (in.y) {
            // (shown now, as before the manager: the view in use)
            view = k;
            open_group.clear();
            BuildView();
            FitStyle(true);
            settings_changed = true;
            Notice("View: " + v.name + " (" + Count(games.size(), "item", "items") + ")");
        }
        if (in.x && nv > 1 && !views[static_cast<std::size_t>(k)].hidden &&
            std::count_if(views.begin(), views.end(), [](const ViewDef& o) { return !o.hidden; }) <= 1) {
            Notice("One view at least stays shown", true);
        } else if (in.x && nv > 1) {
            views.erase(views.begin() + k);
            if (k < view) {
                --view; // (the view in use stays the one in use)
            }
            view = std::min(view, static_cast<int>(views.size()) - 1);
            views_cursor = std::min(views_cursor, static_cast<int>(views.size()) - 1);
            BuildView();
            Notice("View deleted");
        }
    } else if (k == nv && in.a) {
        std::string name;
        if (Platform::AskText("New view name", "", name) && !name.empty()) {
            views.push_back({name, "games", {}, {}, {}, false, {}});
            OpenViewEdit(static_cast<int>(views.size()) - 1);
            return;
        }
    } else if (k > nv && k <= nv + nf && !views.empty()) {
        if (in.left || in.right) {
            ViewDef::Folder& fo = views[view].folders[k - nv - 1];
            const int n = static_cast<int>(std::size(kFolderColors));
            int at = 0;
            for (int c2 = 0; c2 < n; ++c2) {
                if (FolderColorOf(fo.color) == kFolderColors[c2].rgb) {
                    at = c2;
                }
            }
            fo.color = kFolderColors[(at + (in.left ? n - 1 : 1)) % n].name;
            SaveViews();
            BuildView(Selected() ? Selected()->path : std::string{});
        }
        if (in.a) {
            open_group = views[view].folders[k - nv - 1].name;
            BuildView();
            mode = Mode::Shelf;
            SaveViews();
        }
        if (in.x) {
            views[view].folders.erase(views[view].folders.begin() + (k - nv - 1));
            open_group.clear();
            BuildView();
            Notice("Folder deleted");
        }
    } else if (k == nv + nf + 1 && in.a && !views.empty() && !CardRoot().empty()) {
        std::string made;
        if (MakeCardFolder(CardRoot(), made)) {
            BuildView("dir:" + made);
        }
    } else if (k == nv + nf + 1 && in.a && !views.empty()) {
        std::string name;
        if (Platform::AskText("New folder name", "", name)) {
            views[view].folders.push_back({name, {}});
            BuildView();
            Notice(!styles.empty() && CurStyle().folders ? "Folder \"" + name + "\" created"
                                                          : "Folder created (shown in grid styles)");
        }
    }
}

std::string App::ViewMissing(const ViewDef& v) const {
    if (v.source.rfind("plugin:", 0) != 0) {
        return {};
    }
    const Plugins::Plugin* p = Plugins::Find(plugins, v.source.substr(7));
    if (!p || !p->missing) {
        return {};
    }
    if (p->nro_choices.empty()) {
        return "Its plugin (" + std::string{Plugins::kFolder} + "/" + p->id + ".ini) names no program (nro=).";
    }
    std::string where;
    for (std::size_t k = 0; k < p->nro_choices.size(); ++k) {
        const std::string& at = p->nro_choices[k];
        const std::size_t slash = at.rfind('/');
        where += (k == 0 ? "" : k + 1 == p->nro_choices.size() ? " or " : ", ") + at.substr(slash + 1) + " at sdmc:" + at;
    }
    return "Its program isn't on the SD card: put " + where + ". Until then, L and R pass this view over.";
}

std::vector<App::Row> App::ViewsRows() {
    std::vector<Row> rows;
    for (std::size_t k = 0; k < views.size(); ++k) {
        Row r;
        const ViewDef& v = views[k];
        r.label = v.name;
        const std::string missing = ViewMissing(v);
        r.value = SourceName(v.source, plugins) + (v.from.empty() ? "" : ", " + Count(v.from.size(), "folder", "folders")) +
                  (v.hidden ? " (hidden)" : !missing.empty() ? " (program missing)" : "");
        r.arrows = true;
        r.check = static_cast<int>(k) == view;
        const std::string style_name = ViewStyleName(v, false);
        r.help = (missing.empty() ? std::string{} : missing + " ") + "A: its page (what it shows, its folders, its layout: " +
                 style_name + "). Y: shown now.";
        rows.push_back(std::move(r));
    }
    rows.push_back({"New view", "A", "A view of its own: what it shows, from folders of its own (the SD card, a USB drive, a PC), in its own layout."});
    if (!views.empty() && !CardRoot().empty()) {
        rows.push_back({"New folder in " + views[view].name, "A",
                        "A folder of the card's, in sdmc:" + CardRoot() + "/: the homebrew menu shows it too. Its programs are moved into it "
                        "with Y on the shelf (Move to a folder), or carried onto it in a style with pages."});
    } else if (!views.empty()) {
        for (const ViewDef::Folder& fo : views[view].folders) {
            std::string color_name = fo.color.empty() ? kFolderColors[0].name : fo.color;
            for (const FolderColor& fc : kFolderColors) {
                if (FolderColorOf(fo.color) == fc.rgb) {
                    color_name = fc.name;
                }
            }
            Row fr{"Folder: " + fo.name, Count(fo.members.size(), "item", "items") + " - " + color_name,
                   "Folder in " + views[view].name + ".", true};
            rows.push_back(std::move(fr));
        }
        rows.push_back({"New folder in " + views[view].name, "A", "Create a folder for grid styles."});
    }
    for (std::size_t k = 0; k < rows.size(); ++k) {
        rows[k].id = static_cast<int>(k);
    }
    return rows;
}

void App::BackToViews(int k) {
    // (the Views section of the settings, on that row)
    mode = Mode::Settings;
    settings_cat = kSetCatViews;
    settings_on_cats = false;
    settings_cursor = std::max(0, k);
    views_cursor = std::max(0, k);
}

void App::DrawViews(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, "Views and folders", 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    const std::vector<Row> rows = ViewsRows();
    constexpr int kVisible = 7;
    DrawRows(c, x + 28, y + 76, w - 56, rows, views_cursor, kVisible);
    if (views_cursor < static_cast<int>(rows.size())) {
        DrawHelp(c, x + 34, y + 76 + kVisible * (kRowH + kRowGap) + 14, w - 68, rows[views_cursor].help);
    }
    DrawHints(c, {{"A", "Edit"}, {"< >", "Shows"}, {"Y", "Show now"}, {"X", "Delete"}, {"B", "Back"}});
}

namespace {
constexpr int kVeName = 0, kVeShows = 1, kVeHidden = 2, kVeLayout = 3, kVeFrom = 100, kVeAddFrom = 200, kVeOpen = 201, kVeDelete = 202;

std::string WhereName(const std::string& where) {
    return where == "usb" ? "USB drive" : where == "pc" ? "PC" : "SD card";
}

std::string CleanFolder(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    if (path.rfind("sdmc:", 0) == 0) {
        path = path.substr(5);
    }
    if (path.empty() || path[0] != '/') {
        path = "/" + path;
    }
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}
} // namespace

void App::OpenViewEdit(int k) {
    if (k < 0 || k >= static_cast<int>(views.size())) {
        return;
    }
    view_edit = k;
    view_edit_cursor = 0;
    mode = Mode::ViewEdit;
}

std::vector<App::Row> App::ViewEditRows() const {
    std::vector<Row> rows;
    const ViewDef& v = views[static_cast<std::size_t>(view_edit)];
    const auto add = [&](int id, Row r) {
        r.id = id;
        rows.push_back(std::move(r));
    };
    add(kVeName, {"Name", v.name, "A: renamed.", false});
    add(kVeShows, {"Shows", SourceName(v.source, plugins),
                   "What of its games it shows: all games, Switch 2's, Switch 1's, homebrew programs, a plugin's games, picks of yours "
                   "(a game's options, Views and folders)...",
                   true});
    add(kVeHidden, {"In L-Stick's views", v.hidden ? "Hidden" : "Shown",
                    "Hidden: L-Stick passes it over; it stays here, to show again or to open from here.", true});
    const std::string style_name = ViewStyleName(v, true);
    const int own_style = OwnStyleFor(view_edit);
    add(kVeLayout, {"Layout", style_name,
                    own_style >= 0 ? "A: chosen from a miniature of each. Its own: " + styles[static_cast<std::size_t>(own_style)].name +
                                         ", made for this kind of view (no other view can have it)."
                                   : "A: chosen from a miniature of each. The menu's: the one in use stays as it opens.",
                    true});
    for (std::size_t k = 0; k < v.from.size(); ++k) {
        const ViewDef::From& f = v.from[k];
        std::string help = "Left and right: the SD card, a USB drive or a PC (the companion app serves its folders). A: its folder. X: "
                           "taken off.";
        if (f.where == "usb" && !use_usb) {
            help += " USB drives are turned off: Settings > USB drive and PC.";
        } else if (f.where == "pc" && !use_net) {
            help += " The PC is turned off: Settings > USB drive and PC.";
        }
        if (v.source == "homebrew" && f.where != "sd") {
            help += " Only games are read from a USB drive or a PC: the menu's own, and those of plugins whose programs read one.";
        } else if ((v.source == "plugins" || v.source.rfind("plugin:", 0) == 0) && f.where != "sd") {
            for (const Plugins::Plugin& p : plugins) {
                const std::string why = v.source == "plugins" || v.source.substr(7) == p.id ? Plugins::CantRead(p, f.where == "pc")
                                                                                            : std::string{};
                if (!why.empty()) {
                    help += " " + why + ".";
                }
            }
        }
        add(kVeFrom + static_cast<int>(k), {"Folder of games " + std::to_string(k + 1), WhereName(f.where) + ": " + f.path, help, true});
    }
    if (v.from.size() < static_cast<std::size_t>(kMaxViewFrom)) {
        const std::size_t plugin_folders = v.from.empty() ? ViewFrom(v).size() : 0;
        add(kVeAddFrom, {"Add a folder of games", "A",
                         plugin_folders ? "None yet: it reads its plugin's " + Count(plugin_folders, "folder", "folders") +
                                              " as it opens (of the SD card, a USB drive or a PC, as its plugin file says). With "
                                              "folders of its own, it reads those instead: up to 10."
                         : v.from.empty() ? std::string{"None yet: it shows the menu's own games (Settings > Games from). With folders "
                                                        "of its own, it reads those as it opens: up to 10, of the SD card, a USB drive "
                                                        "or a PC. Only what it reads is searched: a view of SD folders alone never "
                                                        "waits for a drive or the network."}
                                          : "Up to 10.",
                         false});
    }
    Row open{"SHOW THIS VIEW", "", "Back to the shelf, with this view.", false};
    open.primary = true;
    add(kVeOpen, std::move(open));
    if (views.size() > 1) {
        add(kVeDelete, {"Delete this view", "A", "Its games stay where they are: only the view goes.", false});
    }
    return rows;
}

void App::UpdateViewEdit(const Input& in) {
    if (view_edit < 0 || view_edit >= static_cast<int>(views.size())) {
        BackToViews(0);
        return;
    }
    ViewDef& v = views[static_cast<std::size_t>(view_edit)];
    const std::vector<Row> rows = ViewEditRows();
    const int count = static_cast<int>(rows.size());
    const auto changed = [&] {
        SaveViews();
        if (view_edit == view) {
            BuildView(Selected() ? Selected()->path : std::string{}); // (its own folders read again if they changed)
        }
    };
    if (in.b) {
        SaveViews();
        BackToViews(view_edit);
        return;
    }
    if (in.up && view_edit_cursor > 0) {
        --view_edit_cursor;
    }
    if (in.down && view_edit_cursor < count - 1) {
        ++view_edit_cursor;
    }
    view_edit_cursor = std::clamp(view_edit_cursor, 0, count - 1);
    const int id = rows[static_cast<std::size_t>(view_edit_cursor)].id;
    const int dir = in.left ? -1 : in.right ? 1 : 0;
    if (id == kVeName && in.a) {
        std::string name;
        if (Platform::AskText("View name", v.name, name) && !name.empty()) {
            v.name = name;
            SaveViews();
        }
    } else if (id == kVeShows && (dir || in.a)) {
        const std::vector<std::string> sources = SourceList(plugins);
        const int n = static_cast<int>(sources.size());
        int at = 0;
        for (int s = 0; s < n; ++s) {
            if (v.source == sources[static_cast<std::size_t>(s)]) {
                at = s;
            }
        }
        v.source = sources[static_cast<std::size_t>((at + (dir < 0 ? n - 1 : 1)) % n)];
        changed();
    } else if (id == kVeHidden && (dir || in.a)) {
        if (!v.hidden && std::count_if(views.begin(), views.end(), [](const ViewDef& o) { return !o.hidden; }) <= 1) {
            Notice("One view at least stays shown", true);
        } else {
            v.hidden = !v.hidden;
            SaveViews();
        }
    } else if (id == kVeLayout && in.a) {
        OpenLayouts();
    } else if (id == kVeLayout && dir) {
        // (the menu's, then each style, round: not one made for another kind of view)
        const int n = static_cast<int>(styles.size()) + 1;
        int at = 0;
        for (std::size_t k = 0; k < styles.size(); ++k) {
            if (styles[k].id == v.style) {
                at = static_cast<int>(k) + 1;
            }
        }
        do {
            at = (at + (dir < 0 ? n - 1 : 1)) % n;
        } while (at > 0 && !StyleFits(at - 1, view_edit));
        v.style = at == 0 ? std::string{} : styles[static_cast<std::size_t>(at - 1)].id;
        SaveViews();
    } else if (id >= kVeFrom && id < kVeFrom + kMaxViewFrom) {
        ViewDef::From& f = v.from[static_cast<std::size_t>(id - kVeFrom)];
        if (dir) {
            static const char* const kWhere[] = {"sd", "usb", "pc"};
            int at = f.where == "usb" ? 1 : f.where == "pc" ? 2 : 0;
            f.where = kWhere[(at + (dir < 0 ? 2 : 1)) % 3];
            changed();
        } else if (in.a) {
            std::string path;
            if (Platform::AskText("Folder of games (" + WhereName(f.where) + ")", f.path, path) && !path.empty()) {
                f.path = CleanFolder(path);
                changed();
            }
        } else if (in.x) {
            v.from.erase(v.from.begin() + (id - kVeFrom));
            changed();
        }
    } else if (id == kVeAddFrom && in.a) {
        std::string path;
        if (Platform::AskText("Folder of games (SD card; left and right change it to a USB drive or a PC)", "/", path) && !path.empty()) {
            v.from.push_back({"sd", CleanFolder(path)});
            view_edit_cursor = std::min(view_edit_cursor, static_cast<int>(ViewEditRows().size()) - 1);
            changed();
        }
    } else if (id == kVeOpen && in.a) {
        SaveViews();
        view = view_edit;
        open_group.clear();
        BuildView();
        FitStyle(true);
        settings_changed = true;
        mode = Mode::Shelf;
        Notice("View: " + v.name + (view_scanning ? std::string{} : " (" + Count(games.size(), "item", "items") + ")"));
    } else if (id == kVeDelete && in.a && views.size() > 1) {
        views.erase(views.begin() + view_edit);
        if (view >= view_edit && view > 0) {
            --view;
        }
        view = std::min(view, static_cast<int>(views.size()) - 1);
        SaveViews();
        BuildView();
        FitStyle(false);
        BackToViews(std::min(view_edit, static_cast<int>(views.size()) - 1));
        Notice("View deleted");
    }
}

void App::DrawViewEdit(Canvas& c) {
    if (view_edit < 0 || view_edit >= static_cast<int>(views.size())) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, font.Truncate("View: " + views[static_cast<std::size_t>(view_edit)].name, 26, w - 56), 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    const std::vector<Row> rows = ViewEditRows();
    constexpr int kVisible = 7;
    DrawRows(c, x + 28, y + 76, w - 56, rows, view_edit_cursor, kVisible);
    if (view_edit_cursor < static_cast<int>(rows.size())) {
        DrawHelp(c, x + 34, y + 76 + kVisible * (kRowH + kRowGap) + 14, w - 68, rows[static_cast<std::size_t>(view_edit_cursor)].help);
    }
    const int id = view_edit_cursor < static_cast<int>(rows.size()) ? rows[static_cast<std::size_t>(view_edit_cursor)].id : -1;
    if (id >= kVeFrom && id < kVeFrom + kMaxViewFrom) {
        DrawHints(c, {{"A", "Folder"}, {"< >", "SD, USB, PC"}, {"X", "Take off"}, {"B", "Back"}});
    } else {
        DrawHints(c, {{"A", "Choose"}, {"< >", "Change"}, {"B", "Back"}});
    }
}

// ---------------------------------------------------------------------------------------------
// Colours and fonts: the user's look of the style in use

namespace {
enum LookRow { kLkStyle, kLkColor, kLkFont = 100, kLkSize, kLkShadow, kLkGlass, kLkBlur, kLkTint, kLkReset };
struct Swatch {
    const char* name;
    u32 color;
};
const Swatch kSwatches[] = {
    {"White", MakeColor(0xFF, 0xFF, 0xFF)},    {"Snow", MakeColor(0xF3, 0xF5, 0xF8)},     {"Silver", MakeColor(0xC9, 0xCE, 0xD6)},
    {"Grey", MakeColor(0x8A, 0x92, 0x9C)},     {"Slate", MakeColor(0x4A, 0x52, 0x5C)},    {"Graphite", MakeColor(0x2A, 0x2F, 0x36)},
    {"Ink", MakeColor(0x15, 0x18, 0x1D)},      {"Black", MakeColor(0x00, 0x00, 0x00)},    {"Navy", MakeColor(0x0E, 0x1A, 0x3A)},
    {"Blue", MakeColor(0x25, 0x63, 0xEB)},     {"Sky", MakeColor(0x38, 0xBD, 0xF8)},      {"Cyan", MakeColor(0x22, 0xD3, 0xEE)},
    {"Teal", MakeColor(0x14, 0xB8, 0xA6)},     {"Green", MakeColor(0x22, 0xC5, 0x5E)},    {"Lime", MakeColor(0xA3, 0xE6, 0x35)},
    {"Forest", MakeColor(0x1F, 0x4D, 0x2E)},   {"Yellow", MakeColor(0xFA, 0xCC, 0x15)},   {"Amber", MakeColor(0xF5, 0x9E, 0x0B)},
    {"Orange", MakeColor(0xF9, 0x73, 0x16)},   {"Red", MakeColor(0xEF, 0x44, 0x44)},      {"Crimson", MakeColor(0x9F, 0x12, 0x39)},
    {"Pink", MakeColor(0xEC, 0x48, 0x99)},     {"Magenta", MakeColor(0xD9, 0x46, 0xEF)},  {"Purple", MakeColor(0x8B, 0x5C, 0xF6)},
    {"Plum", MakeColor(0x3B, 0x13, 0x5C)},     {"Brown", MakeColor(0x7C, 0x4A, 0x2D)},    {"Sand", MakeColor(0xE9, 0xD8, 0xB4)},
    {"Cream", MakeColor(0xFF, 0xF8, 0xE7)},
};
constexpr int kSwatchCount = static_cast<int>(sizeof kSwatches / sizeof kSwatches[0]);

const char* LookColorLabel(const std::string& name) {
    if (name == "background") return "Background";
    if (name == "background2") return "Background, lower";
    if (name == "accent") return "Accent";
    if (name == "text") return "Text";
    if (name == "textDim") return "Secondary text";
    if (name == "panel") return "Panels";
    return nullptr;
}

float LookLuma(u32 c) {
    return (0.299f * (c & 0xFF) + 0.587f * ((c >> 8) & 0xFF) + 0.114f * ((c >> 16) & 0xFF)) / 255.0f;
}

std::string HexOf(u32 c) {
    char buf[12];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF);
    return buf;
}

/// "#RRGGBB" (or "RRGGBB", "#RGB") as a colour; 0 when it isn't one.
u32 ColorOfHex(std::string text) {
    while (!text.empty() && (text[0] == '#' || text[0] == ' ')) {
        text.erase(0, 1);
    }
    while (!text.empty() && text.back() == ' ') {
        text.pop_back();
    }
    if (text.size() == 3) {
        text = std::string{text[0], text[0], text[1], text[1], text[2], text[2]};
    }
    if (text.size() != 6 || text.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
        return 0;
    }
    const unsigned long v = std::strtoul(text.c_str(), nullptr, 16);
    return MakeColor(static_cast<u8>(v >> 16), static_cast<u8>(v >> 8), static_cast<u8>(v));
}

/// The colours a look's screen lists: everyone's six, then the other names of the style's palette.
std::vector<std::string> LookColorNames(const Style& st) {
    std::vector<std::string> names(std::begin(kLookColors), std::end(kLookColors));
    for (const auto& [name, color] : st.palette) {
        (void)color;
        if (std::find(names.begin(), names.end(), name) == names.end() && names.size() < 16) {
            names.push_back(name);
        }
    }
    return names;
}
} // namespace

void App::OpenLook() {
    if (styles.empty()) {
        return;
    }
    look_cursor = 0;
    look_first = 0;
    mode = Mode::StyleLook;
}

std::vector<App::Row> App::LookRows() const {
    std::vector<Row> rows;
    if (styles.empty()) {
        return rows;
    }
    const Style& st = styles[static_cast<std::size_t>(style)];
    const StyleLook* look = nullptr;
    if (const auto it = looks.find(st.id); it != looks.end()) {
        look = &it->second;
    }
    const auto add = [&](int id, Row r) {
        r.id = id;
        rows.push_back(std::move(r));
    };
    add(kLkStyle, {"Layout", st.name, "Left and right: another layout (it is shown at once). Each keeps a look of its own.", true});
    const std::vector<std::string> names = LookColorNames(st);
    for (std::size_t k = 0; k < names.size(); ++k) {
        const std::string& name = names[k];
        const char* label = LookColorLabel(name);
        std::string value = "The layout's";
        if (look) {
            if (const auto it = look->colors.find(name); it != look->colors.end()) {
                value = HexOf(it->second);
                for (const Swatch& sw : kSwatches) {
                    if ((sw.color & 0x00FFFFFFu) == (it->second & 0x00FFFFFFu)) {
                        value = sw.name;
                    }
                }
            }
        }
        std::string help = "Left and right: a colour of the menu's. A: any colour, as #RRGGBB. X: the layout's own again.";
        if (name == "background" || name == "background2") {
            help += " A picture or a video the layout has behind its games stays: only its colours change. When the text is hard "
                    "to read on it, the text's colour changes too (unless you chose one).";
        } else if (name == "text") {
            help += " Hard to read on the background? A shadow is put under it (Text shadow: Automatic).";
        } else if (name == "panel") {
            help += " The boxes and bars of the layout, and the plates behind its games.";
        } else if (!label) {
            help += " A colour the layout names in its palette.";
        }
        add(kLkColor + static_cast<int>(k), {label ? label : "Colour: " + name, value, help, true});
    }
    const auto pick = [&](const std::string& said, std::initializer_list<std::pair<const char*, const char*>> names_of) {
        for (const auto& [key, shown] : names_of) {
            if (said == key) {
                return std::string{shown};
            }
        }
        return std::string{"The layout's"};
    };
    add(kLkFont, {"Font", pick(look ? look->font : "", {{"menu", "The menu's"}, {"bold", "Bold"}, {"pixel", "Pixels"}}),
                  "The font of the shelf's text: the layout's, the menu's, the menu's in bold, or a font of pixels.", true});
    std::string size = "The layout's";
    if (look && look->text_size > 0) {
        size = look->text_size < 0.95f ? "Smaller" : look->text_size < 1.15f ? "Larger" : look->text_size < 1.3f ? "Large" : "Largest";
    }
    add(kLkSize, {"Text size", size, "The size of the shelf's text: its titles, its labels and its words.", true});
    const std::string shadow = look ? look->shadow : std::string{};
    add(kLkShadow, {"Text shadow", shadow == "on" ? "On" : shadow == "off" ? "Off" : "Automatic",
                    "A shadow under the shelf's text. Automatic: when your colours make it hard to read.", true});
    add(kLkGlass, {"Glass", pick(look ? look->glass : "", {{"on", "On"}, {"off", "Off"}}),
                   "Glass: what is behind the layout's panels and the plates of its games, blurred and tinted. On makes all of them glass; "
                   "off, none.",
                   true});
    std::string blur = "The layout's";
    if (look && look->glass_blur >= 0) {
        blur = look->glass_blur < 12 ? "Light" : look->glass_blur < 26 ? "Medium" : "Strong";
    }
    add(kLkBlur, {"Glass blur", blur, "How much what is behind the glass is blurred.", true});
    std::string tint = "The layout's";
    if (look && look->glass_tint) {
        tint = (look->glass_tint & 0x00FFFFFFu) == 0x00FFFFFFu ? ((look->glass_tint >> 24) > 0x50 ? "Frosted" : "Clear")
               : LookLuma(look->glass_tint) < 0.1f                 ? "Smoke"
                                                               : "Accent";
    }
    add(kLkTint, {"Glass tint", tint, "The colour the glass is tinted with.", true});
    add(kLkReset, {"Back to the layout's own look", "A", "Every change of yours to this layout undone.", false});
    return rows;
}

void App::SetLook(const StyleLook& look) {
    if (styles.empty()) {
        return;
    }
    Style& st = CurStyle();
    if (look.Empty()) {
        looks.erase(st.id);
    } else {
        looks[st.id] = look;
    }
    if (!SaveLooks(looks)) {
        Notice("Could not write /nx2-flow/style-looks.json", true);
    }
    Flow::ApplyLook(st, look);
    layout_thumbs.erase(st.id);
    script.Unload();
    ApplyLook();
}

void App::UpdateLook(const Input& in) {
    if (styles.empty()) {
        mode = Mode::Settings;
        return;
    }
    if (in.b) {
        mode = Mode::Settings;
        return;
    }
    const std::vector<Row> rows = LookRows();
    const int count = static_cast<int>(rows.size());
    if (in.up && look_cursor > 0) {
        --look_cursor;
    }
    if (in.down && look_cursor < count - 1) {
        ++look_cursor;
    }
    look_cursor = std::clamp(look_cursor, 0, count - 1);
    const int id = rows[static_cast<std::size_t>(look_cursor)].id;
    const int dir = in.left ? -1 : in.right ? 1 : 0;
    const Style& st = CurStyle();
    StyleLook look;
    if (const auto it = looks.find(st.id); it != looks.end()) {
        look = it->second;
    }
    if (id == kLkStyle) {
        if (dir) {
            StepStyle(dir);
        }
        return;
    }
    if (id >= kLkColor && id < kLkFont) {
        const std::vector<std::string> names = LookColorNames(st);
        const std::string& name = names[static_cast<std::size_t>(id - kLkColor)];
        if (in.x) {
            look.colors.erase(name);
            SetLook(look);
            return;
        }
        if (in.a) {
            std::string typed;
            const u32 now = StyleColor(st, name);
            if (Platform::AskText(std::string{"Colour (#RRGGBB) for "} + (LookColorLabel(name) ? LookColorLabel(name) : name.c_str()),
                                  HexOf(now), typed)) {
                if (const u32 c = ColorOfHex(typed)) {
                    look.colors[name] = c;
                    SetLook(look);
                } else if (!typed.empty()) {
                    Notice("Not a colour: write it as #RRGGBB", true);
                }
            }
            return;
        }
        if (dir) {
            int at = -1;
            if (const auto it = look.colors.find(name); it != look.colors.end()) {
                for (int k = 0; k < kSwatchCount; ++k) {
                    if ((kSwatches[k].color & 0x00FFFFFFu) == (it->second & 0x00FFFFFFu)) {
                        at = k;
                    }
                }
                if (at < 0) {
                    at = 0;
                }
            }
            // (the layout's own, then each of the menu's, round)
            at = (at + 1 + dir + kSwatchCount + 1) % (kSwatchCount + 1) - 1;
            if (at < 0) {
                look.colors.erase(name);
            } else {
                look.colors[name] = kSwatches[at].color;
            }
            SetLook(look);
        }
        return;
    }
    const auto cycle = [&](std::string& value, std::initializer_list<const char*> values) {
        std::vector<std::string> list{""};
        for (const char* v : values) {
            list.push_back(v);
        }
        const int n = static_cast<int>(list.size());
        int at = 0;
        for (int k = 0; k < n; ++k) {
            if (list[static_cast<std::size_t>(k)] == value) {
                at = k;
            }
        }
        value = list[static_cast<std::size_t>((at + (dir < 0 ? n - 1 : 1)) % n)];
    };
    const bool change = dir != 0 || in.a;
    if (in.x && id != kLkReset) {
        switch (id) {
        case kLkFont: look.font.clear(); break;
        case kLkSize: look.text_size = 0; break;
        case kLkShadow: look.shadow.clear(); break;
        case kLkGlass: look.glass.clear(); break;
        case kLkBlur: look.glass_blur = -1; break;
        case kLkTint: look.glass_tint = 0; break;
        default: break;
        }
        SetLook(look);
        return;
    }
    if (!change) {
        return;
    }
    switch (id) {
    case kLkFont:
        cycle(look.font, {"menu", "bold", "pixel"});
        break;
    case kLkSize: {
        static const float kSizes[] = {0, 0.9f, 1.12f, 1.25f, 1.4f};
        int at = 0;
        for (int k = 0; k < 5; ++k) {
            if (std::abs(kSizes[k] - look.text_size) < 0.01f) {
                at = k;
            }
        }
        look.text_size = kSizes[(at + (dir < 0 ? 4 : 1)) % 5];
        break;
    }
    case kLkShadow:
        cycle(look.shadow, {"on", "off"});
        break;
    case kLkGlass:
        cycle(look.glass, {"on", "off"});
        break;
    case kLkBlur: {
        static const float kBlurs[] = {-1, 8, 18, 32};
        int at = 0;
        for (int k = 0; k < 4; ++k) {
            if (std::abs(kBlurs[k] - look.glass_blur) < 0.5f) {
                at = k;
            }
        }
        look.glass_blur = kBlurs[(at + (dir < 0 ? 3 : 1)) % 4];
        break;
    }
    case kLkTint: {
        const u32 accent = StyleColor(st, "accent");
        const u32 kTints[] = {0u, MakeColor(0xFF, 0xFF, 0xFF, 0x38), MakeColor(0xFF, 0xFF, 0xFF, 0x78), MakeColor(0x10, 0x14, 0x1A, 0x70),
                              (accent & 0x00FFFFFFu) | 0x48000000u};
        int at = 0;
        for (int k = 0; k < 5; ++k) {
            if (kTints[k] == look.glass_tint) {
                at = k;
            }
        }
        look.glass_tint = kTints[(at + (dir < 0 ? 4 : 1)) % 5];
        break;
    }
    case kLkReset:
        if (!in.a) {
            return;
        }
        look = StyleLook{};
        Notice(st.name + ": its own look again");
        break;
    default:
        return;
    }
    SetLook(look);
}

void App::DrawLook(Canvas& c) {
    if (styles.empty()) {
        return;
    }
    // (a panel at the side: the layout stays in sight behind it, changing as its look does)
    const int W = c.Width(), H = c.Height();
    const int w = 500, x = W - w - 18, y = 18, h = H - 36;
    FillRoundRectShaded(c, static_cast<float>(x + 2), static_cast<float>(y + 6), static_cast<float>(w), static_cast<float>(h), 18,
                        0x30000000u, 0x30000000u);
    c.FillRoundRect(x, y, w, h, 18, WithAlpha(kColBg, 0xF2));
    font.Draw(c, x + 26, y + 44, "Colours and fonts", 24, kColText);
    const std::string sub = font.Truncate(CurStyle().name + (looks.count(CurStyle().id) ? "  (changed)" : ""), 16, w - 52);
    font.Draw(c, x + 26, y + 68, sub, 16, kColTextDim);
    c.FillRect(x + 26, y + 82, w - 52, 1, kColLine);
    const std::vector<Row> rows = LookRows();
    constexpr int kH = 40, kVisible = 11;
    look_cursor = std::clamp(look_cursor, 0, static_cast<int>(rows.size()) - 1);
    if (look_cursor < look_first) {
        look_first = look_cursor;
    }
    if (look_cursor >= look_first + kVisible) {
        look_first = look_cursor - kVisible + 1;
    }
    const Style& st = CurStyle();
    const std::vector<std::string> names = LookColorNames(st);
    int ry = y + 94;
    for (int k = look_first; k < static_cast<int>(rows.size()) && k < look_first + kVisible; ++k) {
        const Row& row = rows[static_cast<std::size_t>(k)];
        const bool on = k == look_cursor;
        if (on) {
            c.FillRoundRect(x + 14, ry, w - 28, kH - 4, 10, kColAccent);
        }
        const u32 fg = on ? kColOnAccent : kColText, dim = on ? kColOnAccent : kColTextDim;
        font.Draw(c, x + 28, ry + 25, font.Truncate(row.label, 17, 210), 17, fg);
        int vx = x + w - 30;
        if (row.id >= kLkColor && row.id < kLkFont) {
            const u32 col = StyleColor(st, names[static_cast<std::size_t>(row.id - kLkColor)]);
            vx -= 30;
            c.FillRoundRect(vx - 1, ry + 5, 28, 26, 7, on ? kColOnAccent : kColLine);
            c.FillRoundRect(vx + 1, ry + 7, 24, 22, 6, col | 0xFF000000u);
            vx -= 10;
        }
        std::string value = row.arrows ? "< " + row.value + " >" : row.value;
        value = font.Truncate(value, 16, vx - (x + 250));
        font.Draw(c, vx - font.Measure(value, 16), ry + 24, value, 16, dim);
        ry += kH;
    }
    if (look_first + kVisible < static_cast<int>(rows.size())) {
        font.Draw(c, x + w / 2 - 8, ry + 10, "...", 18, kColTextDim);
    }
    const Row& row = rows[static_cast<std::size_t>(look_cursor)];
    int hy = y + h - 118;
    for (const std::string& line : WrapLines(font, row.help, 15, w - 52)) {
        if (hy > y + h - 40) {
            break;
        }
        font.Draw(c, x + 26, hy, line, 15, kColTextDim);
        hy += 20;
    }
    if (row.id >= kLkColor && row.id < kLkFont) {
        DrawHints(c, {{"< >", "Colour"}, {"A", "#RRGGBB"}, {"X", "Layout's"}, {"B", "Back"}});
    } else if (row.id == kLkReset) {
        DrawHints(c, {{"A", "Undo all"}, {"B", "Back"}});
    } else {
        DrawHints(c, {{"< >", "Change"}, {"X", "Layout's"}, {"B", "Back"}});
    }
}

int App::ViewStyleIndex(const ViewDef& v) const {
    const auto fits = [&](const Style& st) { return st.only.empty() || st.only == v.source; };
    if (!v.style.empty()) {
        for (std::size_t k = 0; k < styles.size(); ++k) {
            if (styles[k].id == v.style && fits(styles[k])) {
                return static_cast<int>(k);
            }
        }
        return -1;
    }
    // (none chosen: the one made for its kind, the homebrew view's)
    for (std::size_t k = 0; k < styles.size(); ++k) {
        if (!styles[k].only.empty() && styles[k].only == v.source && styles[k].problem.empty()) {
            return static_cast<int>(k);
        }
    }
    // (else its plugin's, when it names one. A full path not among the styles is read from there, once)
    if (v.source.rfind("plugin:", 0) != 0) {
        return -1;
    }
    const Plugins::Plugin* p = Plugins::Find(plugins, v.source.substr(7));
    if (!p || p->layout.empty()) {
        return -1;
    }
    const int at = FindStyle(styles, p->layout); // (one of a full path outside the styles' folder: read by AddPluginStyles)
    return at >= 0 && styles[static_cast<std::size_t>(at)].problem.empty() ? at : -1;
}

void App::AddPluginStyles() {
    // (a plugin's layout named by a full path, outside /nx2-flow/styles: read from there, and listed with the others)
    for (const Plugins::Plugin& p : plugins) {
        if (p.layout.empty() || FindStyle(styles, p.layout) >= 0) {
            continue;
        }
        Style s;
        std::string why;
        if (!LoadStyleAt(p.layout, s, why)) {
            if (p.layout.find('/') != std::string::npos) {
                Notice(p.name + "'s layout: " + why, true);
            }
            continue;
        }
        for (const Style& other : styles) {
            if (other.id == s.id) {
                s.id += " (" + p.id + ")";
            }
        }
        styles.push_back(std::move(s));
    }
}

std::string App::ViewStyleName(const ViewDef& v, bool capital) const {
    const int at = ViewStyleIndex(v);
    if (at < 0) {
        return capital ? "The menu's" : "the menu's";
    }
    const std::string& name = styles[static_cast<std::size_t>(at)].name;
    if (!v.style.empty()) {
        return name;
    }
    return styles[static_cast<std::size_t>(at)].only.empty() ? (capital ? "Its plugin's: " : "its plugin's: ") + name
                                                             : (capital ? "Its own: " : "its own: ") + name;
}

void App::OpenLayouts() {
    layouts_cursor = 0;
    const std::string& want = views[static_cast<std::size_t>(view_edit)].style;
    for (std::size_t k = 0; k < styles.size(); ++k) {
        if (styles[k].id == want) {
            layouts_cursor = static_cast<int>(k) + 1;
        }
    }
    mode = Mode::Layouts;
}

void App::UpdateLayouts(const Input& in) {
    const int n = static_cast<int>(styles.size()) + 1; // (the menu's first)
    constexpr int kColumns = 4;
    if (in.b) {
        mode = Mode::ViewEdit;
        return;
    }
    if (in.left && layouts_cursor > 0) {
        --layouts_cursor;
    }
    if (in.right && layouts_cursor < n - 1) {
        ++layouts_cursor;
    }
    if (in.up && layouts_cursor >= kColumns) {
        layouts_cursor -= kColumns;
    }
    if (in.down && layouts_cursor + kColumns < n) {
        layouts_cursor += kColumns;
    }
    if (in.a) {
        ViewDef& v = views[static_cast<std::size_t>(view_edit)];
        if (layouts_cursor > 0 && !styles[static_cast<std::size_t>(layouts_cursor - 1)].problem.empty()) {
            Notice("Cannot use style: " + styles[static_cast<std::size_t>(layouts_cursor - 1)].problem, true);
            return;
        }
        if (layouts_cursor > 0 && !StyleFits(layouts_cursor - 1, view_edit)) {
            const Style& only = styles[static_cast<std::size_t>(layouts_cursor - 1)];
            Notice(only.name + " is made for the " + SourceName(only.only, plugins) + " view only", true);
            return;
        }
        v.style = layouts_cursor == 0 ? std::string{} : styles[static_cast<std::size_t>(layouts_cursor - 1)].id;
        SaveViews();
        if (view_edit == view && layouts_cursor > 0) {
            UseStyle(layouts_cursor - 1);
        } else if (view_edit == view) {
            FitStyle(true);
        }
        mode = Mode::ViewEdit;
    }
}

const SwitchFrontend::Ui::Image* App::LayoutThumb(int k, int& budget) {
    if (k < 0 || k >= static_cast<int>(styles.size())) {
        return nullptr;
    }
    Style& st = styles[static_cast<std::size_t>(k)];
    if (const auto it = layout_thumbs.find(st.id); it != layout_thumbs.end()) {
        return it->second.Empty() ? nullptr : &it->second;
    }
    if (budget <= 0) {
        return nullptr;
    }
    --budget;
    // (its background, and its layout.js's places for a dozen games drawn as plain covers: as the shelf would stand)
    Canvas big;
    big.Resize(1280, 720);
    big.Clear(MakeColor(0x24, 0x26, 0x2A));
    ShelfView shelf;
    shelf.x = 0, shelf.y = 58, shelf.w = 1280, shelf.h = 720 - 58 - 164;
    shelf.count = 14;
    const auto color_of = [&](const char* name, u32 fallback) {
        const auto it = st.colors.find(name);
        return it != st.colors.end() ? it->second : fallback;
    };
    if (!DrawStyleBackground(big, st, 0.0f, ShelfFloorY(shelf))) {
        // (a style with no background of its own: its colour, or its theme's)
        big.Clear(color_of("background", st.theme == "light" ? MakeColor(0xEE, 0xEF, 0xF1) : MakeColor(0x1C, 0x1D, 0x20)));
    }
    std::vector<LayoutItem> items;
    StyleScript js;
    std::string error;
    if (st.problem.empty() && js.Load(st, error)) {
        LayoutInput in;
        in.palette = &st.palette;
        in.count = 14;
        in.position = 3;
        in.selected = 3;
        in.x = shelf.x, in.y = shelf.y, in.w = shelf.w, in.h = shelf.h;
        in.case_h = ShelfCaseHeight(shelf);
        in.floor = ShelfFloorY(shelf);
        in.columns = st.columns;
        std::vector<int> slots;
        if (st.arrange) {
            for (int s = 0; s < st.arrange_columns * st.arrange_rows; ++s) {
                slots.push_back(s < 14 ? s : -1);
            }
            in.slots = &slots;
            in.selected_slot = 3;
            in.page_columns = st.arrange_columns;
            in.page_rows = st.arrange_rows;
        }
        js.Layout(in, items, error);
    }
    std::stable_sort(items.begin(), items.end(), [](const LayoutItem& a, const LayoutItem& b) { return a.z < b.z; });
    const u32 accent = color_of("accent", kColAccent);
    static const u32 kCovers[] = {MakeColor(0xD8, 0x4A, 0x3C), MakeColor(0x3C, 0x7E, 0xD8), MakeColor(0x4C, 0xB0, 0x5C),
                                  MakeColor(0xE0, 0xA8, 0x30), MakeColor(0x8E, 0x5C, 0xC8), MakeColor(0x30, 0xB0, 0xB8)};
    for (const LayoutItem& it : items) {
        const float hh = it.h;
        const float ww = hh * it.aspect * std::max(0.18f, std::abs(std::cos(it.yaw)));
        const int x0 = static_cast<int>(it.x - ww / 2), y0 = static_cast<int>(it.y - hh / 2);
        const int bw = std::max(2, static_cast<int>(ww)), bh = std::max(2, static_cast<int>(hh));
        const int r = std::max(1, static_cast<int>(it.radius * hh));
        if (it.empty || it.plate_pad > 0) {
            const int pad = static_cast<int>(it.plate_pad > 0 ? it.plate_pad : 4);
            const u32 plate = it.plate_top ? it.plate_top : WithAlpha(color_of("surface", MakeColor(0xFF, 0xFF, 0xFF)), 0x90);
            if (!st.glass_off && (it.plate_glass || (st.glass_plates && hh >= 30.0f))) {
                FillGlass(big, static_cast<float>(x0 - pad), static_cast<float>(y0 - pad), static_cast<float>(bw + 2 * pad),
                          static_cast<float>(bh + 2 * pad), static_cast<float>(r + pad), (plate >> 24) >= 0xC0 ? WithAlpha(plate, 0x50) : plate,
                          (plate >> 24) >= 0xC0 ? WithAlpha(plate, 0x30) : plate, st.glass);
            } else {
                big.FillRoundRect(x0 - pad, y0 - pad, bw + 2 * pad, bh + 2 * pad, r + pad, plate);
            }
        }
        if (it.empty) {
            continue;
        }
        if (it.outline || (!st.arrange && it.place == 3)) {
            big.FillRoundRect(x0 - 5, y0 - 5, bw + 10, bh + 10, r + 5, accent);
        }
        const int place = ((it.place % 6) + 6) % 6;
        const u32 cover = MixColor(kCovers[place], MakeColor(0, 0, 0), std::clamp(it.shade, 0.0f, 0.8f));
        big.FillRoundRect(x0, y0, bw, bh, r, cover);
        big.FillRect(x0 + bw / 8, y0 + bh / 6, bw * 3 / 4, std::max(1, bh / 10), MixColor(cover, MakeColor(0xFF, 0xFF, 0xFF), 0.45f));
    }
    // (made small: each of its pixels the mean of 5 by 5)
    Image& out = layout_thumbs[st.id];
    out.w = 256, out.h = 144;
    out.px.assign(static_cast<std::size_t>(out.w) * out.h, 0);
    const u32* src = big.Data();
    for (int y = 0; y < out.h; ++y) {
        for (int x = 0; x < out.w; ++x) {
            u32 sum[4] = {};
            for (int dy = 0; dy < 5; ++dy) {
                for (int dx = 0; dx < 5; ++dx) {
                    const u32 q = src[static_cast<std::size_t>(y * 5 + dy) * 1280 + x * 5 + dx];
                    for (int i = 0; i < 4; ++i) {
                        sum[i] += (q >> (8 * i)) & 0xFF;
                    }
                }
            }
            out.px[static_cast<std::size_t>(y) * out.w + x] = (sum[0] / 25) | (sum[1] / 25) << 8 | (sum[2] / 25) << 16 | 0xFFu << 24;
        }
    }
    return &out;
}

void App::DrawLayouts(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 1160, x = (W - w) / 2, y = 24, h = 610;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    const std::string title = "Layout of " + views[static_cast<std::size_t>(view_edit)].name;
    font.Draw(c, x + 28, y + 46, font.Truncate(title, 26, w - 56), 26, kColText);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    constexpr int kColumns = 4, kRows = 3, kCellW = 256, kCellH = 144, kGapX = 22, kStepY = 176;
    const int n = static_cast<int>(styles.size()) + 1;
    const int first_row = std::max(0, layouts_cursor / kColumns - (kRows - 1));
    const int gx = x + (w - (kColumns * kCellW + (kColumns - 1) * kGapX)) / 2, gy = y + 84;
    int budget = 1; // (a miniature made a frame: each takes a moment)
    for (int k = first_row * kColumns; k < n && k < (first_row + kRows) * kColumns; ++k) {
        const int col = k % kColumns, row = k / kColumns - first_row;
        const int cx = gx + col * (kCellW + kGapX), cy = gy + row * kStepY;
        ViewDef bare = views[static_cast<std::size_t>(view_edit)];
        bare.style.clear(); // (the first: what it is with none chosen, its own kind's, its plugin's or the menu's)
        const int own = k == 0 ? ViewStyleIndex(bare) : -1;
        const int st = k == 0 ? (own >= 0 ? own : style) : k - 1;
        if (k == layouts_cursor) {
            c.FillRoundRect(cx - 6, cy - 6, kCellW + 12, kCellH + 12, 12, kColAccent);
        }
        if (const Image* thumb = LayoutThumb(st, budget)) {
            // (copied here, not given to the GPU: the GPU draws under this canvas, and so under the panel drawn on it)
            c.BlitOpaque(thumb->px, thumb->w, thumb->h, cx + (kCellW - thumb->w) / 2, cy + (kCellH - thumb->h) / 2);
        } else {
            c.FillRoundRect(cx, cy, kCellW, kCellH, 8, kColRail);
            const std::string wait = "...";
            font.Draw(c, cx + (kCellW - font.Measure(wait, 22)) / 2, cy + kCellH / 2 + 8, wait, 22, kColTextDim);
        }
        std::string name = own >= 0 ? (styles[static_cast<std::size_t>(own)].only.empty() ? "Its plugin's (" : "Its own (") +
                                          styles[static_cast<std::size_t>(own)].name + ")"
                           : k == 0 ? "The menu's (now " + (styles.empty() ? std::string{"-"} : CurStyle().name) + ")"
                                  : styles[static_cast<std::size_t>(k - 1)].name;
        if (k > 0 && !styles[static_cast<std::size_t>(k - 1)].problem.empty()) {
            name += " (error)";
        } else if (k > 0 && !StyleFits(k - 1, view_edit)) {
            name += " (" + SourceName(styles[static_cast<std::size_t>(k - 1)].only, plugins) + " only)";
        }
        name = font.Truncate(name, 17, kCellW);
        font.Draw(c, cx + (kCellW - font.Measure(name, 17)) / 2, cy + kCellH + 24, name, 17, k == layouts_cursor ? kColText : kColTextDim);
    }
    DrawHints(c, {{"A", "Use"}, {"+", "Move"}, {"B", "Back"}});
}

void App::OpenPlace() {
    if (!Selected() || Selected()->form == Game::Form::Group) {
        Notice("Manage folders in Settings > Views");
        return;
    }
    place_cursor = 0;
    mode = Mode::Place;
}

void App::UpdatePlace(const Input& in) {
    // rows: each view that shows picks, then each folder of the view in use
    std::vector<std::pair<int, int>> rows; // (view, folder or -1)
    for (std::size_t k = 0; k < views.size(); ++k) {
        if (views[k].source == "picks") {
            rows.push_back({static_cast<int>(k), -1});
        }
    }
    if (!views.empty()) {
        for (std::size_t f = 0; f < views[view].folders.size(); ++f) {
            rows.push_back({view, static_cast<int>(f)});
        }
    }
    if (in.b) {
        SaveViews();
        const std::string keep = Selected() ? Selected()->path : std::string{};
        mode = Mode::Shelf;
        BuildView(keep);
        return;
    }
    if (in.up && place_cursor > 0) {
        --place_cursor;
    }
    if (in.down && place_cursor < static_cast<int>(rows.size()) - 1) {
        ++place_cursor;
    }
    const Game* g = Selected();
    if (!g || rows.empty() || !(in.a || in.left || in.right)) {
        return;
    }
    const auto [vk, fk] = rows[place_cursor];
    std::vector<std::string>& list = fk < 0 ? views[vk].picks : views[vk].folders[fk].members;
    if (const auto it = std::find(list.begin(), list.end(), g->path); it != list.end()) {
        list.erase(it);
    } else {
        if (fk >= 0) {
            for (ViewDef::Folder& other : views[vk].folders) { // (in one folder of a view at a time)
                other.members.erase(std::remove(other.members.begin(), other.members.end(), g->path), other.members.end());
            }
        }
        list.push_back(g->path);
    }
}

void App::DrawPlace(Canvas& c) {
    const Game* g = Selected();
    if (!g) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 760, x = (W - w) / 2, y = 60, h = 540;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, font.Truncate(g->title, 26, w - 56), 26, kColText);
    font.Draw(c, x + 28, y + 70, "Views and folders", 16, kColTextDim);
    std::vector<Row> rows;
    for (const ViewDef& v : views) {
        if (v.source == "picks") {
            const bool in = std::find(v.picks.begin(), v.picks.end(), g->path) != v.picks.end();
            rows.push_back({"View: " + v.name, "", "", false, in});
        }
    }
    if (!views.empty()) {
        for (const ViewDef::Folder& fo : views[view].folders) {
            const bool in = std::find(fo.members.begin(), fo.members.end(), g->path) != fo.members.end();
            rows.push_back({"Folder: " + fo.name, "", "", false, in});
        }
    }
    if (rows.empty()) {
        font.Draw(c, x + 28, y + 130, "No custom views or folders yet. Create them in Settings > Views.", 17, kColTextDim);
    } else {
        DrawRows(c, x + 28, y + 96, w - 56, rows, place_cursor, 6);
    }
    DrawHints(c, {{"A", "Toggle"}, {"B", "Back"}});
}

// ---------------------------------------------------------------------------------------------
// The pointer: a Joy-Con 2 slid on a table as a mouse

void App::AddButtonHit(float x0, float y0, float x1, float y1, const std::string& hint) {
    static const std::pair<const char*, const char*> kByHint[] = {{"A", "play"},       {"X", "options"}, {"Y", "flip"},
                                                                  {"RS", "shelf"},      {"-", "settings"}, {"ZL", "transfer"}, {"+", "exit"},
                                                                  {"L R", "views"},     {"D", "dump"},          {"E", "extraction"}};
    if (hint.size() > 1 && hint[0] == '@') {  // (a button no pad button does the work of: its action itself)
        hits.push_back({x0, y0, x1, y1, -1, -1, hint.substr(1)});
        return;
    }
    for (const auto& [h, action] : kByHint) {
        if (hint == h) {
            hits.push_back({x0, y0, x1, y1, -1, -1, action});
        }
    }
}

Request App::DoAction(const std::string& action) {
    focus_buttons = false;
    if (action == "modern_zoom" || action == "modern_layout_next") {
        StepModernLayout(1);
        return {};
    }
    if (action == "modern_layout_prev") {
        StepModernLayout(-1);
        return {};
    }
    if (action == "modern_appearance") {
        OpenAppearance(1, Mode::Shelf);
        return {};
    }
    if (action == "studio_back") {
        mode = modern_studio_back;
        return {};
    }
    if (action == "studio_tab_0") {
        modern_studio_tab = 0;
        styles_cursor = std::clamp(modern_layout, 0, kModernLayoutCount - 1);
        return {};
    }
    if (action == "studio_tab_1") {
        modern_studio_tab = 1;
        styles_cursor = std::clamp(modern_theme, 0, std::max(0, static_cast<int>(modern_themes.size()) - 1));
        return {};
    }
    if (action == "studio_tab_prev" || action == "studio_tab_next") {
        modern_studio_tab ^= 1;
        styles_cursor = modern_studio_tab == 0
                            ? std::clamp(modern_layout, 0, kModernLayoutCount - 1)
                            : std::clamp(modern_theme, 0, std::max(0, static_cast<int>(modern_themes.size()) - 1));
        return {};
    }
    if (action == "modern_view_prev") {
        StepView(-1);
        return {};
    }
    if (action == "modern_view_next") {
        StepView(1);
        return {};
    }
    if (action == "modern_theme") {
        light = !light;
        ApplyLook();
        settings_changed = true;
        SaveSettings();
        Notice(light ? "Theme: Light" : "Theme: Dark");
        return {};
    }
    if (action == "modern_options") {
        if (const Game* g = Selected()) {
            if (g->form == Game::Form::Homebrew || g->path.rfind("dir:", 0) == 0) {
                OpenNro();
            } else {
                OpenSheet(kCatStart);
            }
        }
        return {};
    }
    if (action == "modern_info") {
        if (const Game* g = Selected()) {
            if (g->form == Game::Form::Homebrew || g->path.rfind("dir:", 0) == 0) {
                OpenNro();
            } else {
                OpenSheet(kCatTrouble);
            }
        }
        return {};
    }
    // actions with what they act on after a colon: a game, a program, a style, a view, a folder
    if (const std::size_t colon = action.find(':'); colon != std::string::npos) {
        const std::string kind = action.substr(0, colon), what = action.substr(colon + 1);
        const auto find = [&](std::vector<Game>& list) -> Game* {
            // (by its title id, its path on the card, or its name, in that order)
            for (Game& g : list) {
                if (!g.id.empty() && LowerCase(g.id) == LowerCase(what)) {
                    return &g;
                }
            }
            for (Game& g : list) {
                if (g.path == what) {
                    return &g;
                }
            }
            for (Game& g : list) {
                if (LowerCase(g.title) == LowerCase(what)) {
                    return &g;
                }
            }
            return nullptr;
        };
        if (kind == "game" || kind == "select") {
            for (std::size_t k = 0; k < games.size(); ++k) {
                if (&games[k] == find(games)) {
                    selected = static_cast<int>(k);
                    position = static_cast<float>(selected);
                    lap = 0;
                    if (Arranged()) {
                        for (std::size_t s2 = 0; s2 < slots.size(); ++s2) {
                            if (slots[s2] == selected) {
                                slot_sel = static_cast<int>(s2);
                            }
                        }
                    }
                    break;
                }
            }
            if (kind == "select") {
                return {};
            }
            if (Game* g = find(library)) {
                return StartGame(*g);
            }
            Notice("Game \"" + what + "\" not found", true);
        } else if (kind == "homebrew") {
            if (Exists(what)) {
                return {Request::Kind::Homebrew, what, {}};
            }
            Notice("Homebrew not found: " + what, true);
        } else if (kind == "style") {
            for (std::size_t k = 0; k < styles.size(); ++k) {
                if (styles[k].id == what || LowerCase(styles[k].name) == LowerCase(what)) {
                    UseStyle(static_cast<int>(k));
                    return {};
                }
            }
            Notice("Style \"" + what + "\" not found", true);
        } else if (kind == "view") {
            for (std::size_t k = 0; k < views.size(); ++k) {
                if (LowerCase(views[k].name) == LowerCase(what)) {
                    SetView(static_cast<int>(k));
                    return {};
                }
            }
            Notice("View \"" + what + "\" not found", true);
        } else if (kind == "folder") {
            if (!views.empty()) {
                for (const ViewDef::Folder& fo : views[view].folders) {
                    if (LowerCase(fo.name) == LowerCase(what)) {
                        open_group = fo.name;
                        BuildView();
                        return {};
                    }
                }
            }
            Notice("Folder \"" + what + "\" not found in this view", true);
        } else if (kind == "notice") {
            Notice(StyleWords(what));
        } else if (kind == "sound") {
            Sound::Effect(what);
        }
        return {};
    }
    if (action == "random" || action == "first" || action == "last" || action == "back" || action == "home") {
        const int n = static_cast<int>(games.size());
        if (action == "back" || action == "home") {
            // (out of the folder; home: and the first game)
            if (!open_group.empty()) {
                std::string was = GroupOut();
                if (action == "home") {
                    open_group.clear();
                    was.clear();
                }
                BuildView(was);
            }
            if (action == "back") {
                return {};
            }
        }
        if (n > 0) {
            selected = action == "random" ? static_cast<int>(std::rand() % n) : action == "last" ? n - 1 : 0;
            position = static_cast<float>(selected);
            lap = 0;
            flipped = false;
            for (std::size_t s2 = 0; s2 < slots.size(); ++s2) {
                if (slots[s2] == selected) {
                    slot_sel = static_cast<int>(s2);
                }
            }
        }
        return {};
    }
    if (action == "media" || action == "games") {
        ShowMedia(action == "media");
        return {};
    }
    Game* game = Selected();
    if (action == "play") {
        return game ? ChooseGame(*game) : Request{};
    }
    if (action == "flip") {
        flipped = !flipped;
    } else if (action == "options" && game && game->form == Game::Form::Movie) {
        Notice(game->file + "   " + HumanSize(game->size));
    } else if (action == "options") {
        if (game && (game->IsGame() || game->form == Game::Form::Installed || game->form == Game::Form::Plugin)) {
            OpenSheet();
        } else if (game && (game->form == Game::Form::Homebrew || game->path.rfind("dir:", 0) == 0)) {
            OpenNro(); // (a homebrew program, or a folder of the card's: its options)
        } else if (game) {
            OpenPlace(); // (a folder: its views and folders)
        }
    } else if (action == "start_settings") {
        // (a style's own Start settings button: the game's one list of settings, as X opens it)
        return DoAction("options");
    } else if (action == "page_prev" || action == "page_next" || action == "prev" || action == "next") {
        // (a page of a grid back or on; one game in a line)
        const int sign = action == "page_prev" || action == "prev" ? -1 : 1;
        if (action == "prev" || action == "next") {
            Jump(sign);
        } else if (Arranged()) {
            Jump(sign);
        } else {
            Input step;
            step.zl = sign < 0;
            step.zr = sign > 0;
            UpdateShelf(step);
        }
    } else if (action == "shelf" || action == "style") {
        if (modern_now) {
            StepModernLayout(1);
            return {};
        }
        StepStyle(1);
        Notice(std::string{"Style: "} + CurStyle().name);
    } else if (action == "settings") {
        OpenSettings();
    } else if (action == "transfer") {
        OpenTransfer();
    } else if (action == "exit") {
        PutQuestion(Ask::Exit, "Exit nx2-flow?", "Return to the homebrew menu.", "Exit", "Cancel");
    } else if (action == "extraction") {
        OpenFiles();
    } else if (action == "source") {
        CycleSource(1);
    } else if (action == "views") {
        StepView(1);
    } else if (action == "dump") {
        OpenDump();
    }
    return {};
}

Request App::UpdatePointer(const Input& in) {
    const int count = static_cast<int>(games.size());
    // what is under it: the last drawn on top
    const Hit* under = nullptr;
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (pointer_x >= it->x0 && pointer_x <= it->x1 && pointer_y >= it->y0 && pointer_y <= it->y1) {
            under = &*it;
            break;
        }
    }
    const std::string nav = styles.empty() ? std::string{"line"} : CurStyle().navigation;
    const bool hover_selects = modern_now ? (modern_layout == 0 || modern_layout == 1 || modern_layout == 4)
                                          : (Arranged() || nav == "grid" || nav == "vertical");
    const auto select = [&](const Hit& h) { SelectHit(h); };
    // (in a grid or a list, what it moves onto is selected; once still, what slides under it is left alone: a list that
    // scrolls to its selection would otherwise run on under a pointer at rest)
    if (under && hover_selects && under->action.empty() && pointer_moved) {
        select(*under);
    }
    if (in.wheel) {
        Input step;
        if (modern_now ? hover_selects : (nav == "vertical" || nav == "grid")) {
            step.up = in.wheel > 0, step.down = in.wheel < 0;
        } else {
            step.left = in.wheel > 0, step.right = in.wheel < 0;
        }
        const bool was = pointer_on;
        pointer_on = false;
        UpdateShelf(step);
        pointer_on = was;
        return {};
    }
    if (in.right_click) {
        if (carry >= 0) {
            carry = -1;
        } else if (!open_group.empty()) {
            Input back;
            back.b = true;
            pointer_on = false;
            UpdateShelf(back);
            pointer_on = true;
        }
        return {};
    }
    if (!in.click || !under) {
        return {};
    }
    Pressed(under->x0, under->y0, under->x1, under->y1);
    if (!under->action.empty()) {
        return DoAction(under->action);
    }
    if (modern_now) {
        modern_dock_focus = -1;
    }
    if (hover_selects) {
        select(*under); // (a click is on what is under it now, whatever slid there since it last moved)
    }
    if (!modern_now && Arranged()) {
        // a click: a game started, or (moving one) put down in the place clicked
        if (carry >= 0) {
            std::swap(slots[carry], slots[slot_sel]);
            carry = -1;
            selected = slots[slot_sel] >= 0 ? slots[slot_sel] : selected;
            SaveArrangement();
            return {};
        }
        if (slots[slot_sel] < 0) {
            return {};
        }
        selected = slots[slot_sel];
        return ChooseGame(games[selected]); // (the style's launch screen first)
    }
    const int chosen = selected + lap * count;
    if (under->place == chosen || hover_selects) {
        return ChooseGame(games[selected]); // (the one in front: brought forward, or started)
    }
    select(*under); // (one at a side: brought to the front)
    return {};
}

std::vector<std::array<int, 3>> App::PointerTargets() const {
    std::vector<std::array<int, 3>> out;
    const int count = static_cast<int>(games.size());
    for (std::size_t k = 0; k < hits.size(); ++k) {
        const Hit& h = hits[k];
        // (a point of it nothing drawn later covers, the nearest its middle: its middle, or what shows of one in a pile)
        float cx = 0, cy = 0, best = -1;
        for (int sy = 1; sy < 8; ++sy) {
            for (int sx = 1; sx < 8; ++sx) {
                const float x = h.x0 + (h.x1 - h.x0) * sx / 8, y = h.y0 + (h.y1 - h.y0) * sy / 8;
                bool covered = false;
                for (std::size_t j = k + 1; j < hits.size() && !covered; ++j) {
                    covered = x >= hits[j].x0 - 2 && x <= hits[j].x1 + 2 && y >= hits[j].y0 - 2 && y <= hits[j].y1 + 2;
                }
                const float d = std::fabs(sx - 4.0f) + std::fabs(sy - 4.0f);
                if (!covered && (best < 0 || d < best)) {
                    best = d, cx = x, cy = y;
                }
            }
        }
        if (best < 0) {
            continue;
        }
        int game = -1;
        if (Arranged() && h.slot >= 0 && h.slot < static_cast<int>(slots.size())) {
            game = slots[h.slot];
        } else if (h.place >= 0 && count > 0) {
            game = ((h.place % count) + count) % count;
        } else {
            continue; // (a button)
        }
        out.push_back({static_cast<int>(cx), static_cast<int>(cy), game});
    }
    return out;
}

int App::GameUnderPointer() const {
    const int count = static_cast<int>(games.size());
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (pointer_x >= it->x0 && pointer_x <= it->x1 && pointer_y >= it->y0 && pointer_y <= it->y1) {
            if (Arranged() && it->slot >= 0 && it->slot < static_cast<int>(slots.size())) {
                return slots[it->slot];
            }
            return it->place >= 0 && count > 0 ? ((it->place % count) + count) % count : -1;
        }
    }
    return -1;
}

void App::DrawCursor(Canvas& c) {
    if (!pointer_on) {
        return;
    }
    Style* look = styles.empty() ? nullptr : &CurStyle();
    const float x = static_cast<float>(pointer_x), y = static_cast<float>(pointer_y);
    const Image* img = look ? StyleCursor(*look) : nullptr;
    const int size = look ? look->cursor_size : 48;
    if (img) {
        const float s = static_cast<float>(size) / std::max(img->w, img->h);
        const float x0 = x - look->cursor_hot_x * s, y0 = y - look->cursor_hot_y * s;
        if (GpuSink* gpu = GpuFor(c)) {
            (void)gpu; // (over everything: drawn on the canvas, which the GPU lays over its own drawing)
        }
        for (int yy = 0; yy < static_cast<int>(img->h * s); ++yy) {
            for (int xx = 0; xx < static_cast<int>(img->w * s); ++xx) {
                const u32 p = img->px[static_cast<std::size_t>(std::min(img->h - 1, static_cast<int>(yy / s))) * img->w +
                                      std::min(img->w - 1, static_cast<int>(xx / s))];
                c.Blend(static_cast<int>(x0) + xx, static_cast<int>(y0) + yy, p | 0xFF000000u, static_cast<u8>(p >> 24));
            }
        }
    } else if (look && look->cursor_shape == "hand") {
        // a pointing hand, drawn: a finger up from a rounded palm, an outline round it
        const float u = size / 64.0f;
        const auto box = [&](float bx, float by, float bw, float bh, float r, u32 col) {
            c.FillRoundRect(static_cast<int>(x + bx * u), static_cast<int>(y + by * u), static_cast<int>(bw * u), static_cast<int>(bh * u),
                            static_cast<int>(r * u), col);
        };
        const u32 edge = look->cursor_outline ? look->cursor_outline : MakeColor(70, 70, 80);
        const u32 skin = look->cursor_color ? look->cursor_color : MakeColor(255, 255, 255);
        // (the creases: the fill three quarters, the edge a quarter)
        const auto mix = [](u32 a, u32 b) {
            const auto ch = [&](int s) { return static_cast<u8>((((a >> s) & 0xFF) * 3 + ((b >> s) & 0xFF)) / 4); };
            return MakeColor(ch(0), ch(8), ch(16));
        };
        box(-8, -2, 16, 34, 8, edge);   // the finger's outline
        box(-11, 22, 38, 34, 12, edge); // the palm's
        box(-5, 1, 10, 30, 5, skin);
        box(-8, 25, 32, 28, 10, skin);
        for (int k = 0; k < 3; ++k) { // the folded fingers' creases
            c.FillRect(static_cast<int>(x + (6 + k * 7) * u), static_cast<int>(y + 27 * u), static_cast<int>(1.5f * u + 1),
                       static_cast<int>(9 * u), mix(skin, edge));
        }
    } else {
        // the menu's own arrow
        const float u = size / 48.0f;
        const u32 edge = look && look->cursor_outline ? look->cursor_outline : MakeColor(30, 30, 36);
        const u32 fill = look && look->cursor_color ? look->cursor_color : MakeColor(255, 255, 255);
        for (int row = 0; row < static_cast<int>(34 * u); ++row) {
            const int w = std::min(row, static_cast<int>(22 * u)) * 2 / 3 + 1;
            const bool tail = row > static_cast<int>(22 * u);
            c.FillRect(static_cast<int>(x) - 1, static_cast<int>(y) + row, tail ? 0 : w + 2, 1, edge);
            if (!tail) {
                c.FillRect(static_cast<int>(x), static_cast<int>(y) + row, std::max(0, w - 1), 1, fill);
            }
        }
        c.FillRect(static_cast<int>(x + 6 * u), static_cast<int>(y + 18 * u), static_cast<int>(5 * u), static_cast<int>(16 * u), edge);
        c.FillRect(static_cast<int>(x + 7 * u), static_cast<int>(y + 18 * u), static_cast<int>(3 * u), static_cast<int>(15 * u), fill);
    }
    if (look && look->cursor_player) {
        // the player's number, on a badge by the hand
        const std::string& p = look->cursor_player_text;
        const int tw = font.Measure(p, 15) + 12;
        const int bx = static_cast<int>(x + size * 0.38f), by = static_cast<int>(y + size * 0.62f);
        c.FillRoundRect(bx, by, tw, 22, 11, look->cursor_player_color);
        font.Draw(c, bx + 6, by + 16, p, 15, MakeColor(255, 255, 255));
    }
}

// ---------------------------------------------------------------------------------------------
// A style's own words, filled in

std::string App::StyleWords(const std::string& text) const {
    if (text.find('{') == std::string::npos) {
        return text;
    }
    std::string out;
    const std::time_t now = std::time(nullptr);
    const std::tm* tm = std::localtime(&now);
    for (std::size_t k = 0; k < text.size();) {
        const std::size_t open = text.find('{', k);
        if (open == std::string::npos) {
            out += text.substr(k);
            break;
        }
        out += text.substr(k, open - k);
        const std::size_t close = text.find('}', open);
        if (close == std::string::npos) {
            out += text.substr(open);
            break;
        }
        const std::string key = text.substr(open + 1, close - open - 1);
        char buf[32] = "";
        if (key == "time" && tm) {
            std::strftime(buf, sizeof buf, "%H:%M", tm);
            out += buf;
        } else if (key == "date" && tm) {
            std::strftime(buf, sizeof buf, "%d/%m/%Y", tm);
            out += buf;
        } else if ((key == "weekday" || key == "day" || key == "month" || key == "monthname" || key == "year" || key == "time12" ||
                    key == "ampm" || key == "shortdate") && tm) {
            const char* f = key == "weekday" ? "%a" : key == "day" ? "%d" : key == "month" ? "%m" : key == "monthname" ? "%b"
                            : key == "year" ? "%Y" : key == "time12" ? "%I:%M" : key == "ampm" ? "%p" : "%d/%m";
            std::strftime(buf, sizeof buf, f, tm);
            out += key == "time12" && buf[0] == '0' ? buf + 1 : buf;
        } else if (key == "battery") {
            const int pct = Platform::Battery();
            out += pct >= 0 ? std::to_string(pct) + "%" : std::string{};
        } else if (key == "count") {
            out += std::to_string(games.size());
        } else if (key == "items") {
            out += media_on ? (games.size() == 1 ? "movie" : "movies") : (games.size() == 1 ? "game" : "games");
        } else if (key == "index") {
            out += std::to_string(selected + 1);
        } else if (key == "style" && !styles.empty()) {
            out += styles[style].name;
        } else if (key == "view") {
            out += views.empty() ? std::string{} : views[view].name;
        } else if (key == "folder") {
            // (the folder open: a path of the card's in the homebrew view, else the view's folder's name)
            const std::string root = CardRoot();
            out += !root.empty() ? "sdmc:" + CardHere() + "/" : open_group;
        } else if (key == "source") {
            out += source_pc ? "PC" : source_usb ? "USB" : "SD";
        } else if (!games.empty() && selected < static_cast<int>(games.size())) {
            out += GameFact(games[selected], key); // (title, publisher, version, size, kind, id, slot, start, line)
        }
        k = close + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// What a style's label can say of a game

std::string App::GameFact(const Game& game, const std::string& field) const {
    if (field == "title") {
        return game.title;
    }
    if (field == "publisher") {
        return game.publisher;
    }
    if (field == "version") {
        return game.version.empty() ? std::string{} : "v" + game.version;
    }
    if (field == "size") {
        return game.size ? HumanSize(game.size) : std::string{};
    }
    if (field == "kind" && game.form == Game::Form::Homebrew) {
        return "Homebrew";
    }
    if (field == "path") {
        // (where it is on the card: a homebrew program's file, a folder of the card's)
        if (game.form == Game::Form::Homebrew) {
            return "sdmc:" + game.path;
        }
        if (game.path.rfind("dir:", 0) == 0) {
            return "sdmc:" + game.path.substr(4) + "/";
        }
        return {};
    }
    if (field == "star") {
        return game.star ? "Starred" : std::string{};
    }
    if (field == "kind" && game.form == Game::Form::Plugin) {
        return game.note;
    }
    if (field == "kind" && game.form == Game::Form::Installed) {
        return game.note;
    }
    if (field == "kind" && game.form == Game::Form::Group) {
        return game.note;
    }
    if (field == "slot" && !game.IsGame()) {
        return {};
    }
    if (field == "start" && !game.IsGame()) {
        return {};
    }
    if (field == "kind") {
        const bool card = game.card_dump;
        return game.form == Game::Form::Folder ? "Unpacked"
               : game.form == Game::Form::Nsp  ? (card ? "XCI" : "NSP")
                                               : "NUP";
    }
    if (field == "id") {
        return game.id;
    }
    if (field == "slot") {
        return game.slot.empty() ? std::string{} : "Slot: " + game.slot;
    }
    if (field == "start") {
        return StartsLayered(game) ? "LayeredFS" : "Game loader";
    }
    if (field == "line") {
        // (publisher, version and size on one line)
        std::string out = game.publisher;
        if (!game.version.empty()) {
            out += (out.empty() ? "" : " - ") + std::string{"v"} + game.version;
        }
        if (game.size) {
            out += (out.empty() ? "" : " - ") + HumanSize(game.size);
        }
        return out;
    }
    if (field == "note") {
        return game.note;
    }
    if (field == "error") {
        return game.error;
    }
    return {};
}

// ---------------------------------------------------------------------------------------------
// An arranged style: its pages of places

bool App::Arranged() const {
    return !styles.empty() && styles[style].arrange && !games.empty();
}

void App::MakeSlots() {
    const Style& st = CurStyle();
    const int pp = st.arrange_columns * st.arrange_rows;
    const int count = static_cast<int>(games.size());
    std::vector<int> placed(static_cast<std::size_t>(count), -1);
    std::vector<std::pair<int, int>> wanted; // (place, game)
    // /nx2-flow/arrange/<style>.txt: a line a game, "<place>\t<its path>"
    if (std::FILE* f = std::fopen(OnCard("/nx2-flow/arrange/" + st.id + "@" + ViewKey() + ".txt").c_str(), "rb")) {
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            char* tab = std::strchr(line, '\t');
            if (!tab) {
                continue;
            }
            *tab = 0;
            std::string path = tab + 1;
            while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) {
                path.pop_back();
            }
            const int place = std::atoi(line);
            for (int g = 0; g < count; ++g) {
                if (games[g].path == path && placed[g] < 0 && place >= 0 && place < 4096) {
                    placed[g] = place;
                    wanted.push_back({place, g});
                }
            }
        }
        std::fclose(f);
    }
    int last = -1;
    for (const auto& [place, g] : wanted) {
        last = std::max(last, place);
    }
    const int pages = std::max((last + pp) / pp, (count + pp - 1) / pp) + 1; // (and an empty page at the end)
    slots.assign(static_cast<std::size_t>(pages * pp), -1);
    for (const auto& [place, g] : wanted) {
        if (slots[place] < 0) {
            slots[place] = g;
        } else {
            placed[g] = -1;
        }
    }
    // (the games no line places: in the first empty places, in the library's order)
    int free_at = 0;
    for (int g = 0; g < count; ++g) {
        if (placed[g] >= 0) {
            continue;
        }
        while (free_at < static_cast<int>(slots.size()) && slots[free_at] >= 0) {
            ++free_at;
        }
        if (free_at >= static_cast<int>(slots.size())) {
            slots.resize(slots.size() + pp, -1);
        }
        slots[free_at] = g;
    }
    slots_for = st.id + "|" + ViewKey() + "|" + std::to_string(count);
    slot_sel = 0;
    for (std::size_t k = 0; k < slots.size(); ++k) {
        if (slots[k] == selected) {
            slot_sel = static_cast<int>(k);
        }
    }
    page_pos = static_cast<float>(slot_sel / pp);
    carry = -1;
}

void App::SaveArrangement() {
    MakeFolders("/nx2-flow/arrange");
    if (std::FILE* f = std::fopen(OnCard("/nx2-flow/arrange/" + CurStyle().id + "@" + ViewKey() + ".txt").c_str(), "wb")) {
        for (std::size_t k = 0; k < slots.size(); ++k) {
            if (slots[k] >= 0) {
                std::fprintf(f, "%d\t%s\n", static_cast<int>(k), games[slots[k]].path.c_str());
            }
        }
        std::fclose(f);
    }
}

Request App::UpdateArranged(const Input& in) {
    const Style& st = CurStyle();
    if (slots_for != st.id + "|" + ViewKey() + "|" + std::to_string(games.size())) {
        MakeSlots();
    }
    const int cols = st.arrange_columns, rows = st.arrange_rows, pp = cols * rows;
    const int pages = static_cast<int>(slots.size()) / pp;
    int page = slot_sel / pp, r = (slot_sel % pp) / cols, col = (slot_sel % pp) % cols;
    if (in.left) {
        if (col > 0) {
            --col;
        } else if (page > 0) {
            --page, col = cols - 1;
        }
    }
    if (in.right) {
        if (col < cols - 1) {
            ++col;
        } else if (page < pages - 1) {
            ++page, col = 0;
        }
    }
    if (in.up && r > 0) {
        --r;
    }
    if (in.down && r < rows - 1) {
        ++r;
    }
    slot_sel = page * pp + r * cols + col;
    if (carry < 0 && slots[slot_sel] >= 0 && slots[slot_sel] != selected) {
        selected = slots[slot_sel];
        position = static_cast<float>(selected);
        flipped = false;
    }
    if (carry >= 0) {
        // moving a game: A puts it in the selected place (the game there goes to where it came from), B leaves it
        const int target = slots[slot_sel];
        if (in.a && target >= 0 && slot_sel != carry && target < static_cast<int>(games.size()) &&
            games[target].form == Game::Form::Group && slots[carry] >= 0 && games[slots[carry]].form != Game::Form::Group) {
            // (a game let go on a folder: in it)
            const std::string folder = games[target].title;
            const std::string path = games[slots[carry]].path;
            carry = -1;
            a_armed = false;
            if (games[target].path.rfind("dir:", 0) == 0) {
                // (a folder of the card's: the program moved into it on the card)
                const std::string into = games[target].path;
                if (MoveToCardFolder(path, into.substr(4))) {
                    BuildView(into);
                    slots_for.clear();
                }
                return {};
            }
            for (ViewDef::Folder& fo : views[view].folders) {
                fo.members.erase(std::remove(fo.members.begin(), fo.members.end(), path), fo.members.end()); // (in one folder only)
                if (fo.name == folder) {
                    fo.members.push_back(path);
                }
            }
            SaveViews();
            BuildView(games[target].path);
            slots_for.clear();
            Notice("Moved to \"" + folder + "\"");
            return {};
        }
        if (in.a) {
            std::swap(slots[carry], slots[slot_sel]);
            carry = -1;
            a_armed = false;
            selected = slots[slot_sel];
            SaveArrangement();
            // (a game moved onto the last page: another empty one after it)
            if (slot_sel / pp == pages - 1) {
                slots.resize(slots.size() + pp, -1);
            }
        } else if (in.b) {
            carry = -1;
        }
        return {};
    }
    const bool on_game = slots[slot_sel] >= 0;
    if (in.zl || in.zr) {
        Jump(in.zr ? 1 : -1); // (a page, either way)
        return {};
    }
    if (in.a && !on_game && st.folders && !views.empty() && !CardRoot().empty()) {
        // (A on an empty place of the homebrew view: a new folder of the card's there, named now)
        std::string made;
        if (MakeCardFolder(CardHere(), made)) {
            SaveArrangement();
            const int place = slot_sel;
            BuildView("dir:" + made);
            MakeSlots();
            for (std::size_t k = 0; k < slots.size(); ++k) {
                if (slots[k] >= 0 && games[slots[k]].path == "dir:" + made && place < static_cast<int>(slots.size())) {
                    std::swap(slots[k], slots[place]);
                    slot_sel = place;
                    selected = slots[place];
                }
            }
            SaveArrangement();
        }
        return {};
    }
    if (in.a && !on_game && st.folders && open_group.empty() && !views.empty()) {
        // (A on an empty place: a new folder there, named now)
        std::string name;
        if (Platform::AskText("New folder name", "", name) && !name.empty()) {
            for (const ViewDef::Folder& fo : views[view].folders) {
                if (fo.name == name) {
                    Notice("A folder with that name already exists", true);
                    return {};
                }
            }
            SaveArrangement(); // (the games where they are now: the folder takes an empty place, nothing else moves)
            views[view].folders.push_back({name, {}});
            SaveViews();
            const int place = slot_sel;
            BuildView("folder:" + name);
            MakeSlots();
            // (the new folder in the place chosen: it was put in the first empty one)
            for (std::size_t k = 0; k < slots.size(); ++k) {
                if (slots[k] >= 0 && games[slots[k]].path == "folder:" + name && place < static_cast<int>(slots.size())) {
                    std::swap(slots[k], slots[place]);
                    slot_sel = place;
                    selected = slots[place];
                }
            }
            SaveArrangement();
            Notice("Folder \"" + name + "\" created");
        }
        return {};
    }
    // A: let go soon, the game starts; held half a second, it is picked up to be moved
    if (in.a && on_game) {
        a_armed = true;
        a_hold = 0.0f;
    }
    if (a_armed) {
        if (in.hold_a) {
            a_hold += last_dt;
            if (a_hold >= 0.5f) {
                a_armed = false;
                carry = slot_sel;
            }
        } else {
            a_armed = false;
            if (on_game) {
                selected = slots[slot_sel];
                return ChooseGame(games[selected]); // (the style's launch screen first)
            }
        }
    }
    return {};
}

// ---------------------------------------------------------------------------------------------
// The homebrew view: the card's folders, as the homebrew menu shows them, and a program's options

std::string App::CardRoot() const {
    if (views.empty() || media_on) {
        return {};
    }
    const ViewDef& v = views[static_cast<std::size_t>(view)];
    if (v.source != "homebrew") {
        return {};
    }
    if (v.from.empty()) {
        return "/switch";
    }
    if (v.from.size() == 1 && v.from[0].where == "sd" && v.from[0].path.size() > 1) {
        std::string p = v.from[0].path;
        while (p.size() > 1 && p.back() == '/') {
            p.pop_back();
        }
        return p;
    }
    return {}; // (several folders, or one off the card: its folders are views.txt's)
}

std::string App::CardHere() const {
    const std::string root = CardRoot();
    return open_group.empty() || root.empty() ? root : root + "/" + open_group;
}

void App::BuildCardView(const std::vector<Game>& pool, const std::string& root) {
    std::string here = CardHere();
    if (!open_group.empty() && !IsFolder(here)) {
        open_group.clear(); // (the folder open is gone: the top)
        here = root;
    }
    std::vector<Game> folders, programs;
    for (const std::string& d : ListFolders(here)) {
        const std::string full = here + "/" + d;
        if (d.empty() || d[0] == '.' || AppFolder(full) || full + "/nx2-flow.nro" == kMenuNro || full + "/nx2-game.nro" == kGameNro) {
            continue; // (hidden, or a program's own folder: that program; this menu's, not listed)
        }
        Game group;
        group.form = Game::Form::Group;
        group.title = d;
        group.file = d;
        group.path = "dir:" + full;
        for (const Game& g : pool) {
            if (g.form == Game::Form::Homebrew && g.path.rfind(full + "/", 0) == 0) {
                group.members.push_back(g.path);
            }
        }
        group.note = Count(group.members.size(), "program", "programs");
        group.star = Exists(StarFile(full));
        if (!styles.empty()) {
            // (the folder drawn in the style's "folder" colour, when its palette has one)
            if (const auto it = styles[style].palette.find("folder"); it != styles[style].palette.end()) {
                group.tint = (it->second & 0xFFu) << 16 | (it->second & 0xFF00u) | (it->second >> 16 & 0xFFu);
            }
            // (and on the style's "folderTile", when it has one: a calm tile, not the folder's colour very light)
            if (const auto it = styles[style].palette.find("folderTile"); it != styles[style].palette.end()) {
                group.tile = 0x1000000u | (it->second & 0xFFu) << 16 | (it->second & 0xFF00u) | (it->second >> 16 & 0xFFu);
            }
        }
        folders.push_back(std::move(group));
    }
    for (const Game& g : pool) {
        if (g.form != Game::Form::Homebrew) {
            continue;
        }
        const std::string parent = g.path.substr(0, g.path.rfind('/'));
        const std::string stem = g.file.size() > 4 ? g.file.substr(0, g.file.size() - 4) : g.file;
        if (parent == here || parent == here + "/" + stem) { // (in it, or in its own folder in it)
            programs.push_back(g);
        }
    }
    const auto order = [](const Game& x, const Game& y) {
        return x.star != y.star ? x.star : LowerCase(x.title) < LowerCase(y.title);
    };
    std::stable_sort(folders.begin(), folders.end(), order);
    std::stable_sort(programs.begin(), programs.end(), order);
    games = std::move(folders);
    games.insert(games.end(), std::make_move_iterator(programs.begin()), std::make_move_iterator(programs.end()));
}

std::string App::GroupOut() {
    if (!CardRoot().empty()) {
        const std::string was = "dir:" + CardHere();
        const std::size_t slash = open_group.rfind('/');
        open_group = slash == std::string::npos ? std::string{} : open_group.substr(0, slash);
        return was;
    }
    const std::string was = "folder:" + open_group;
    open_group.clear();
    return was;
}

void App::CardMoved(const std::string& from, const std::string& to) {
    const auto moved = [&](std::string& path) {
        if (path == from) {
            path = to;
            return true;
        }
        if (path.size() > from.size() && path.rfind(from + "/", 0) == 0) {
            path = to + path.substr(from.size());
            return true;
        }
        return false;
    };
    for (std::vector<Game>* list : {&library, &view_games, &games}) {
        for (Game& g : *list) {
            if (g.form == Game::Form::Homebrew && moved(g.path)) {
                g.file = g.path.substr(g.path.rfind('/') + 1);
            }
        }
    }
    bool views_changed = false;
    for (ViewDef& v : views) {
        for (std::string& p : v.picks) {
            views_changed = moved(p) || views_changed;
        }
        for (ViewDef::Folder& fo : v.folders) {
            for (std::string& p : fo.members) {
                views_changed = moved(p) || views_changed;
            }
        }
    }
    if (views_changed) {
        SaveViews();
    }
    if (nro_path.rfind("dir:", 0) == 0) {
        std::string p = nro_path.substr(4);
        if (moved(p)) {
            nro_path = "dir:" + p;
        }
    } else {
        moved(nro_path);
    }
}

bool App::MoveToCardFolder(const std::string& path, const std::string& dir) {
    // (what moves: a folder of the card's; a program in its own folder, that folder; else the program's file)
    std::string from = path.rfind("dir:", 0) == 0 ? path.substr(4) : path;
    if (path.rfind("dir:", 0) != 0) {
        const std::string parent = from.substr(0, from.rfind('/'));
        const std::string file = from.substr(from.rfind('/') + 1);
        if (AppFolder(parent) && parent.substr(parent.rfind('/') + 1) + ".nro" == file && parent != CardRoot()) {
            from = parent;
        }
    }
    const std::string name = from.substr(from.rfind('/') + 1);
    if (from.substr(0, from.rfind('/')) == dir) {
        Notice("It is in that folder already");
        return false;
    }
    if (dir == from || dir.rfind(from + "/", 0) == 0) {
        Notice("A folder can't go into itself", true);
        return false;
    }
    const std::string to = dir + "/" + name;
    if (Exists(to)) {
        Notice("sdmc:" + dir + "/ has a " + name + " already", true);
        return false;
    }
    if (!MoveOnCard(from, to)) {
        Notice("Could not move it to sdmc:" + dir + "/", true);
        return false;
    }
    if (Exists(StarFile(from))) {
        MoveOnCard(StarFile(from), StarFile(to)); // (its star goes with it)
    }
    CardMoved(from, to);
    Notice("Moved to sdmc:" + dir + "/");
    return true;
}

bool App::MakeCardFolder(const std::string& in, std::string& made) {
    std::string name;
    if (!Platform::AskText("New folder name", "", name)) {
        return false;
    }
    while (!name.empty() && name.back() == ' ') {
        name.pop_back();
    }
    if (name.empty() || name[0] == '.' || name.find_first_of("/\\:*?\"<>|") != std::string::npos) {
        Notice("A folder's name can't be empty, start with a dot or have / \\ : * ? \" < > |", true);
        return false;
    }
    made = in + "/" + name;
    if (Exists(made)) {
        Notice("sdmc:" + in + "/ has a " + name + " already", true);
        return false;
    }
    MakeFolders(made);
    if (!IsFolder(made)) {
        Notice("Could not make sdmc:" + made + "/", true);
        return false;
    }
    Notice("Folder sdmc:" + made + "/ made");
    return true;
}

Game* App::NroItem() {
    for (Game& g : games) {
        if (g.path == nro_path) {
            return &g;
        }
    }
    return nullptr;
}

void App::OpenNro() {
    const Game* g = Selected();
    if (!g) {
        return;
    }
    nro_path = g->path;
    nro_cursor = 0;
    nro_page = 0;
    mode = Mode::Nro;
}

namespace {
enum NroRow { kNrStart, kNrStar, kNrMove, kNrNewFolder, kNrRename, kNrPlace, kNrDelete };
}

std::vector<App::Row> App::NroRows() {
    std::vector<Row> rows;
    const Game* g = NroItem();
    if (!g) {
        return rows;
    }
    const bool folder = g->path.rfind("dir:", 0) == 0;
    const bool card = !CardRoot().empty();
    if (nro_page == 1) {
        // (the folders to move it to: the view's top, then each folder of the card's in it, a few levels down)
        const std::string at = folder ? g->path.substr(4) : g->path;
        std::string parent = at.substr(0, at.rfind('/'));
        if (!folder && AppFolder(parent) && parent.substr(parent.rfind('/') + 1) + ".nro" == g->file && parent != CardRoot()) {
            parent = parent.substr(0, parent.rfind('/'));
        }
        for (std::size_t k = 0; k < nro_dirs.size(); ++k) {
            const std::string& d = nro_dirs[k];
            const std::string rel = d.size() > CardRoot().size() ? d.substr(CardRoot().size() + 1) : std::string{};
            const int depth = static_cast<int>(std::count(rel.begin(), rel.end(), '/')) + (rel.empty() ? 0 : 1);
            Row r;
            r.label = rel.empty() ? "sdmc:" + d + "/" : std::string(static_cast<std::size_t>(depth) * 4, ' ') + rel.substr(rel.rfind('/') + 1) + "/";
            r.check = d == parent;
            r.help = "A: moved to sdmc:" + d + "/ on the card. The homebrew menu shows it there too.";
            r.id = static_cast<int>(k);
            rows.push_back(std::move(r));
        }
        Row make;
        make.label = "New folder here, and in it";
        make.value = "A";
        make.help = "A folder made in sdmc:" + CardHere() + "/, named now, and this moved into it.";
        make.id = static_cast<int>(nro_dirs.size());
        rows.push_back(std::move(make));
        return rows;
    }
    const auto add = [&](int id, std::string label, std::string value, std::string help, bool check = false) {
        Row r;
        r.label = std::move(label);
        r.value = std::move(value);
        r.help = std::move(help);
        r.check = check;
        r.id = id;
        rows.push_back(std::move(r));
    };
    if (folder) {
        add(kNrStart, "Open", "A", "What is in it.");
    } else {
        add(kNrStart, "Start", "A", "Started now, as the homebrew menu starts it: nx2-flow closes, and the program runs in its place.");
    }
    add(kNrStar, "Star", g->star ? "On" : "Off",
        "Starred: listed first. The star is the homebrew menu's own (a small file beside it), so the homebrew menu shows it too.", g->star);
    if (card) {
        add(kNrMove, "Move to a folder", "A", "Moved on the card, into another folder of sdmc:" + CardRoot() + "/ (or back to it).");
        add(kNrNewFolder, "New folder here", "A", "A folder of the card's made in sdmc:" + CardHere() + "/, named now.");
    }
    if (folder) {
        add(kNrRename, "Rename", "A", "The folder renamed on the card.");
        add(kNrDelete, "Delete the folder", "A", "What is in it goes up a level; the folder is then deleted. No program is deleted.");
    } else {
        bool picks = false;
        for (const ViewDef& v : views) {
            picks = picks || v.source == "picks";
        }
        if (picks || (!card && !views.empty() && !views[view].folders.empty())) {
            add(kNrPlace, "Views and folders", "A", "In views of picks of yours, and in this view's folders.");
        }
        add(kNrDelete, "Delete", "A", "Its file deleted from the card, for good (its own folder too, when nothing else is in it).");
    }
    return rows;
}

Request App::UpdateNro(const Input& in) {
    Game* g = NroItem();
    if (!g) {
        mode = Mode::Shelf;
        return {};
    }
    const std::vector<Row> rows = NroRows();
    const int n = static_cast<int>(rows.size());
    if (in.b) {
        if (nro_page == 1) {
            nro_page = 0; // (back to the options, on Move to a folder)
            nro_cursor = 0;
            const std::vector<Row> top = NroRows();
            for (std::size_t k = 0; k < top.size(); ++k) {
                if (top[k].id == kNrMove) {
                    nro_cursor = static_cast<int>(k);
                }
            }
        } else {
            mode = Mode::Shelf;
        }
        return {};
    }
    if (in.up && nro_cursor > 0) {
        --nro_cursor;
    }
    if (in.down && nro_cursor < n - 1) {
        ++nro_cursor;
    }
    nro_cursor = std::clamp(nro_cursor, 0, std::max(0, n - 1));
    if (n == 0 || !(in.a || ((in.left || in.right) && rows[nro_cursor].id == kNrStar && nro_page == 0))) {
        return {};
    }
    const int id = rows[nro_cursor].id;
    const bool folder = g->path.rfind("dir:", 0) == 0;
    const std::string item = folder ? g->path.substr(4) : g->path;
    if (nro_page == 1) {
        std::string into;
        if (id >= 0 && id < static_cast<int>(nro_dirs.size())) {
            into = nro_dirs[static_cast<std::size_t>(id)];
        } else {
            std::string made;
            if (!MakeCardFolder(CardHere(), made)) {
                return {};
            }
            into = made;
        }
        const std::string keep = nro_path;
        if (MoveToCardFolder(nro_path, into)) {
            mode = Mode::Shelf;
            BuildView(keep);
            slots_for.clear();
        }
        return {};
    }
    switch (id) {
    case kNrStart: {
        mode = Mode::Shelf;
        return StartGame(*g);
    }
    case kNrStar: {
        const std::string star = StarFile(item);
        const bool on = !g->star;
        if (on) {
            if (std::FILE* f = std::fopen(OnCard(star).c_str(), "wb")) {
                std::fclose(f);
            }
        } else {
            std::remove(OnCard(star).c_str());
        }
        for (std::vector<Game>* list : {&library, &view_games}) {
            for (Game& x : *list) {
                if (x.path == item) {
                    x.star = on;
                }
            }
        }
        const std::string keep = nro_path;
        BuildView(keep);
        slots_for.clear();
        Notice(on ? "Starred: listed first" : "Star taken off");
        break;
    }
    case kNrMove: {
        // (the folders of the card's it can go to)
        nro_dirs.clear();
        const std::string root = CardRoot();
        nro_dirs.push_back(root);
        const std::function<void(const std::string&, int)> walk = [&](const std::string& dir, int level) {
            for (const std::string& d : ListFolders(dir)) {
                const std::string full = dir + "/" + d;
                if (d.empty() || d[0] == '.' || AppFolder(full) || full + "/nx2-flow.nro" == kMenuNro || full + "/nx2-game.nro" == kGameNro ||
                    (folder && (full == item || full.rfind(item + "/", 0) == 0))) {
                    continue;
                }
                nro_dirs.push_back(full);
                if (level < 3) {
                    walk(full, level + 1);
                }
            }
        };
        walk(root, 1);
        nro_page = 1;
        nro_cursor = 0;
        break;
    }
    case kNrNewFolder: {
        std::string made;
        if (MakeCardFolder(CardHere(), made)) {
            mode = Mode::Shelf;
            BuildView("dir:" + made);
            slots_for.clear();
        }
        break;
    }
    case kNrRename: {
        std::string name;
        const std::string old = item.substr(item.rfind('/') + 1);
        if (!Platform::AskText("Folder name", old, name) || name.empty() || name == old) {
            break;
        }
        if (name[0] == '.' || name.find_first_of("/\\:*?\"<>|") != std::string::npos) {
            Notice("A folder's name can't start with a dot or have / \\ : * ? \" < > |", true);
            break;
        }
        const std::string to = item.substr(0, item.rfind('/')) + "/" + name;
        if (!MoveOnCard(item, to)) {
            Notice("Could not rename it (is there one of that name?)", true);
            break;
        }
        if (Exists(StarFile(item))) {
            MoveOnCard(StarFile(item), StarFile(to));
        }
        CardMoved(item, to);
        nro_path = "dir:" + to;
        BuildView(nro_path);
        slots_for.clear();
        Notice("Renamed to " + name);
        break;
    }
    case kNrPlace:
        OpenPlace();
        break;
    case kNrDelete:
        if (folder) {
            std::vector<std::string> files;
            const std::vector<std::string> inside = ListFolders(item, &files);
            const bool empty = inside.empty() &&
                               std::all_of(files.begin(), files.end(), [](const std::string& f) { return f.size() > 5 && f[0] == '.' && f.substr(f.size() - 5) == ".star"; });
            if (empty) {
                for (const std::string& f : files) {
                    std::remove(OnCard(item + "/" + f).c_str());
                }
                const bool ok = RemoveEmptyFolder(item);
                if (ok) {
                    std::remove(OnCard(StarFile(item)).c_str());
                }
                mode = Mode::Shelf;
                BuildView();
                slots_for.clear();
                Notice(ok ? "Folder deleted" : "Could not delete the folder", !ok);
            } else {
                const std::string parent = item.substr(0, item.rfind('/'));
                PutQuestion(Ask::UngroupFolder, "Delete the folder " + g->title + "?",
                            "What is in it (" + Count(inside.size() + files.size(), "thing", "things") + ") goes up to sdmc:" + parent +
                                "/, then the folder is deleted. Nothing in it is deleted.",
                            "Move out and delete", "Cancel");
            }
        } else {
            PutQuestion(Ask::DeleteNro, "Delete " + g->title + "?",
                        "sdmc:" + g->path + " is deleted for good: there is no bin to take it back from. Its settings and data, kept elsewhere, stay.",
                        "Delete", "Cancel", true);
        }
        break;
    default:
        break;
    }
    return {};
}

void App::DrawNro(Canvas& c) {
    const Game* g = NroItem();
    if (!g) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 780, x = (W - w) / 2, y = 60, h = 560;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    const bool folder = g->path.rfind("dir:", 0) == 0;
    font.Draw(c, x + 28, y + 46, font.Truncate(g->title, 26, w - 56), 26, kColText);
    std::string facts = folder ? "Folder - " + g->note : g->publisher;
    if (!folder && !g->version.empty()) {
        facts += (facts.empty() ? "" : " - ") + std::string{"v"} + g->version;
    }
    if (!folder && g->size) {
        facts += (facts.empty() ? "" : " - ") + HumanSize(g->size);
    }
    font.Draw(c, x + 28, y + 72, font.Truncate(facts, 17, w - 56), 17, kColTextDim);
    font.Draw(c, x + 28, y + 96, font.Truncate(GameFact(*g, "path"), 15, w - 56), 15, kColTextDim);
    c.FillRect(x + 28, y + 110, w - 56, 1, kColLine);
    if (nro_page == 1) {
        font.Draw(c, x + 28, y + 140, "Move to", 18, kColText);
    }
    const std::vector<Row> rows = NroRows();
    DrawRows(c, x + 28, y + (nro_page == 1 ? 156 : 126), w - 56, rows, nro_cursor, nro_page == 1 ? 6 : 7);
    DrawHints(c, {{"A", nro_page == 1 ? "Move here" : "OK"}, {"B", "Back"}});
}

bool App::StyleFits(int k, int v) const {
    if (k < 0 || k >= static_cast<int>(styles.size())) {
        return false;
    }
    const std::string& only = styles[static_cast<std::size_t>(k)].only;
    return only.empty() || (v >= 0 && v < static_cast<int>(views.size()) && views[static_cast<std::size_t>(v)].source == only);
}

int App::OwnStyleFor(int v) const {
    if (v < 0 || v >= static_cast<int>(views.size())) {
        return -1;
    }
    for (std::size_t k = 0; k < styles.size(); ++k) {
        if (!styles[k].only.empty() && styles[k].only == views[static_cast<std::size_t>(v)].source && styles[k].problem.empty()) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

void App::FitStyle(bool entering) {
    if (styles.empty() || views.empty()) {
        return;
    }
    const ViewDef& v = views[static_cast<std::size_t>(view)];
    int want = -1;
    if (entering) {
        // (a view opened: its own layout; with none chosen, the one made for its kind (the homebrew view's), or its plugin's)
        want = ViewStyleIndex(v);
        if (want >= 0 && !styles[static_cast<std::size_t>(want)].problem.empty()) {
            want = -1;
        }
    }
    if (want < 0 && !StyleFits(style, view)) {
        // (never a style made for another kind of view: back to the menu's, else the first that suits)
        for (std::size_t k = 0; k < styles.size(); ++k) {
            if (styles[k].id == menu_style && StyleFits(static_cast<int>(k), view) && styles[k].problem.empty()) {
                want = static_cast<int>(k);
            }
        }
        for (std::size_t k = 0; k < styles.size() && want < 0; ++k) {
            if (styles[k].only.empty() && styles[k].problem.empty()) {
                want = static_cast<int>(k);
            }
        }
    }
    if (want >= 0 && want != style) {
        UseStyle(want);
    }
}

// ---------------------------------------------------------------------------------------------
// Styles (style.h)

void App::LoadAllStyles() {
    layout_thumbs.clear(); // (made again from the styles as read now)
    styles = LoadStyles();
    AddPluginStyles();
    looks = LoadLooks();
    style = 0;
    const std::string wanted = LowerCase(style_wanted);
    for (std::size_t k = 0; k < styles.size(); ++k) {
        if (styles[k].problem.empty() && (styles[k].id == style_wanted || LowerCase(styles[k].name) == wanted)) {
            style = static_cast<int>(k);
        }
    }
    script.Unload();
}

void App::UseStyle(int index) {
    if (index < 0 || index >= static_cast<int>(styles.size()) || index == style) {
        return;
    }
    if (!StyleFits(index, view)) {
        Notice(styles[index].name + " is made for the " + SourceName(styles[index].only, plugins) + " view only", true);
        return;
    }
    if (styles[index].only.empty()) {
        menu_style = styles[index].id;
    }
    style = index;
    script.Unload();
    slots_for.clear(); // (an arranged style's places: made again for it)
    carry = -1;
    if (media_on && !styles[style].media.enabled) {
        media_on = false; // (a style without movies: the games again)
        BuildView(media_keep);
    } else if (!library.empty() || media_on) {
        // (a style that shows folders, or one that doesn't: the view made again)
        const std::string keep = Selected() ? Selected()->path : std::string{};
        BuildView(keep);
    }
    ApplyLook();
    if (!ShelfLoops()) {
        lap = 0;
        position = static_cast<float>(selected);
    }
    settings_changed = true;
}

void App::StepStyle(int dir) {
    const int n = static_cast<int>(styles.size());
    for (int step = 1; step <= n; ++step) {
        const int k = ((style + dir * step) % n + n) % n;
        if (styles[k].problem.empty() && styles_off.count(styles[k].id) == 0 && StyleFits(k, view)) {
            UseStyle(k);
            return;
        }
    }
}

// The style's sounds and music, at the menu's levels.
void App::ApplySound() {
    static const float kLevel[] = {0.0f, 0.3f, 0.6f, 1.0f};
    Sound::Levels(kLevel[std::clamp(sound_level, 0, 3)], kLevel[std::clamp(music_level, 0, 3)]);
    if (styles.empty()) {
        return;
    }
    const Style& st = CurStyle();
    const std::string base = st.folder.empty() ? std::string{} : st.folder + "/";
    std::map<std::string, std::string> files;
    if (!base.empty()) {
        for (const auto& [name, file] : st.sounds) {
            files[name] = OnCard(base + file);
        }
    }
    Sound::UseEffects(files, st.sounds_volume);
    std::string music = !base.empty() && !st.music.empty() ? OnCard(base + st.music) : std::string{};
    if (!st.music_per_game.empty()) {
        // (the selected game's own, when its folder has one: <title id>.wav, else <its name>.wav)
        if (const Game* g = Selected()) {
            for (const std::string& name : {g->id, g->title}) {
                if (!name.empty() && Exists(st.music_per_game + "/" + name + ".wav")) {
                    music = OnCard(st.music_per_game + "/" + name + ".wav");
                    break;
                }
            }
        }
        music_for = Selected() ? Selected()->path : std::string{};
    }
    Sound::Music(music_level > 0 ? music : std::string{}, st.music_volume, st.music_loop);
    if (const std::string problems = Sound::Problems(); !problems.empty()) {
        if (std::FILE* f = std::fopen(OnCard("/nx2-flow/style-log.txt").c_str(), "a")) {
            std::fprintf(f, "%s: %s", st.id.c_str(), problems.c_str());
            std::fclose(f);
        }
    }
}

// The pad's button that does an action on the shelf (its label), or nothing.
std::string App::KeyFor(const std::string& action) {
    if (action == "play") {
        return "A";
    }
    if (action == "shelf" || action == "style") {
        return "RS";
    }
    if (action == "views") {
        return "L R";
    }
    if (action == "settings") {
        return "-"; // (Minus on the shelf)
    }
    if (action == "start_settings") {
        return styles.empty() || CurStyle().key_x == "options" ? "X" : std::string{};
    }
    if (!styles.empty()) {
        if (action == CurStyle().key_x) {
            return "X";
        }
        if (action == CurStyle().key_y) {
            return "Y";
        }
    }
    return {};
}

bool App::Labels() {
    return show_labels && (styles.empty() || CurStyle().labels);
}

void App::DrawProgress(Canvas& c, const std::string& title, const std::string& line, int files, float seconds) {
    const int W = c.Width(), H = c.Height();
    FillGradientV(c, 0, 0, W, H, kColBg, kColBg);
    font.Draw(c, 48, 62, "nx2-flow", 26, kColText);
    c.FillRect(48, 84, W - 96, 1, kColLine);
    // (the work at hand, a turning mark beside it)
    const int y = 150;
    c.FillRoundRect(48, y, W - 96, 64, 14, kColSurface);
    c.FillRoundRect(56, y + 14, 5, 36, 2, kColAccent);
    for (int k = 0; k < 8; ++k) {
        const float a = seconds * 6.0f + k * 0.785398f;
        const u8 alpha = static_cast<u8>(40 + 215 * k / 7);
        FillDisc(c, 96 + std::cos(a) * 14.0f, y + 32 + std::sin(a) * 14.0f, 3.2f, WithAlpha(kColAccent, alpha));
    }
    font.Draw(c, 132, y + 40, font.Truncate(title, 22, W - 220), 22, kColText);
    // (what it said last, and how many files so far)
    const int by = y + 92;
    c.FillRoundRect(48, by, W - 96, H - by - 96, 14, kColHintBar);
    int ty = by + 40;
    if (files > 0) {
        font.Draw(c, 72, ty, std::to_string(files) + (files == 1 ? " file" : " files"), 18, kColAccent);
        ty += 34;
    }
    for (const std::string& l : WrapLines(font, line, 17, W - 144)) {
        if (ty > H - 120) {
            break;
        }
        font.Draw(c, 72, ty, l, 17, kColTextDim);
        ty += 26;
    }
}

void App::Pressed(float x0, float y0, float x1, float y1) {
    press_x0 = x0, press_y0 = y0, press_x1 = x1, press_y1 = y1;
    press_at = time;
    press_sounded = true;
    Sound::Effect("select");
}

// The ring round what was just pressed: bright at once, then widening and fading over a quarter of a second.
void App::DrawPressed(Canvas& c) {
    const float t = (time - press_at) / 0.28f;
    if (t < 0.0f || t >= 1.0f) {
        return;
    }
    const float grow = 3.0f + 8.0f * t, w = 4.0f;
    const u8 a = static_cast<u8>(230.0f * (1.0f - t));
    const u32 color = WithAlpha(kColAccent, a);
    const float x0 = press_x0 - grow, y0 = press_y0 - grow, x1 = press_x1 + grow, y1 = press_y1 + grow;
    const float r = std::min(18.0f, std::min(x1 - x0, y1 - y0) / 2);
    FillRoundRectShaded(c, x0, y0, x1 - x0, w, 2.0f, color, color);
    FillRoundRectShaded(c, x0, y1 - w, x1 - x0, w, 2.0f, color, color);
    FillRoundRectShaded(c, x0, y0 + r * 0.3f, w, y1 - y0 - r * 0.6f, 2.0f, color, color);
    FillRoundRectShaded(c, x1 - w, y0 + r * 0.3f, w, y1 - y0 - r * 0.6f, 2.0f, color, color);
    // (and a soft fill over it, the first moment)
    if (t < 0.5f) {
        const u32 fill = WithAlpha(kColAccent, static_cast<u8>(70.0f * (1.0f - 2.0f * t)));
        FillRoundRectShaded(c, press_x0, press_y0, press_x1 - press_x0, press_y1 - press_y0, r, fill, fill);
    }
}

App::SoundState App::SoundNow() const {
    SoundState s;
    s.mode = static_cast<int>(mode);
    s.ask = static_cast<int>(ask);
    s.style = style;
    s.view = view;
    s.carry = carry;
    s.selected = selected;
    s.slot = slot_sel;
    s.page = Arranged() ? slot_sel / std::max(1, styles[style].arrange_columns * styles[style].arrange_rows) : 0;
    s.group = open_group;
    s.focus = focus_action + "@" + std::to_string(static_cast<int>(focus_cx)) + "," + std::to_string(static_cast<int>(focus_cy));
    s.focus_on = focus_buttons;
    s.cursors = styles_cursor + 7L * views_cursor + 31L * place_cursor + 131L * sheet_cursor + 8191L * (sheet_cat + 1) * (sheet_on_cats ? -1 : 1) + 3L * zoom_focus + 521L * advanced_cursor + 2053L * saves_cursor +
                8209L * settings_cursor + 92821L * (settings_cat + 1) * (settings_on_cats ? -1 : 1) + 32771L * picker_cursor + 131101L * pick_cursor + 524309L * dup_cursor +
                2097169L * backups_cursor;
    return s;
}

// One effect for what an Update changed (the first that fits).
void App::SoundsFor(const SoundState& b, const Input& in) {
    const SoundState n = SoundNow();
    const char* effect = nullptr;
    if (press_sounded) {
        press_sounded = false; // (a press made its own already)
        if (n.ask == b.ask && n.mode == b.mode) {
            return;
        }
    }
    if (n.ask != b.ask && n.ask != static_cast<int>(Ask::None)) {
        effect = ask_warning ? "error" : "ask";
    } else if (n.mode != b.mode) {
        effect = n.mode == static_cast<int>(Mode::Shelf) ? "back" : "open";
    } else if (n.ask != b.ask) {
        effect = in.b ? "close" : "select";
    } else if (n.style != b.style) {
        effect = "style";
    } else if (n.view != b.view || n.group != b.group) {
        effect = "page";
    } else if (n.carry != b.carry) {
        effect = n.carry >= 0 ? "carry" : "drop";
    } else if (n.page != b.page) {
        effect = "page";
    } else if (n.selected != b.selected || n.slot != b.slot || n.cursors != b.cursors) {
        effect = "move";
    } else if (n.focus_on != b.focus_on || (n.focus_on && n.focus != b.focus)) {
        effect = "focus";
    } else if (n.mode != static_cast<int>(Mode::Shelf) && (in.left || in.right)) {
        effect = "toggle";
    } else if (in.a || in.click) {
        effect = "select";
    } else if (in.b) {
        effect = "back";
    }
    if (effect) {
        Sound::Effect(effect);
    }
}

void App::ApplyLook() {
    ApplySound();
    if (styles.empty()) {
        ApplyTheme(light);
        g_shelf_cases = cases;
        return;
    }
    const Style& st = CurStyle();
    ApplyTheme(st.theme == "dark" ? false : st.theme == "light" ? true : light);
    ApplyStyleColors(st);
    g_shelf_cases = cases && st.cases;
    g_shelf_reflections = st.reflection;
    g_shelf_floating = st.floating;
    g_pixelate = st.pixelate;
    made.clear();
    made_under.clear(); // (the covers made here take the theme's colours)
}

ShelfStyle App::NativeStyle() const {
    if (styles.empty()) {
        return ShelfStyle::Showroom;
    }
    const std::string& native = styles[style].native;
    for (int k = 0; k < static_cast<int>(ShelfStyle::Count); ++k) {
        if (!native.empty() && LowerCase(ShelfStyleName(static_cast<ShelfStyle>(k))) == native) {
            return static_cast<ShelfStyle>(k);
        }
    }
    return ShelfStyle::Count;
}

void App::StyleFailed(const std::string& error) {
    Style& bad = CurStyle();
    bad.problem = error;
    if (std::FILE* f = std::fopen(OnCard("/nx2-flow/style-log.txt").c_str(), "a")) {
        std::fprintf(f, "%s (%s): %s\n", bad.name.c_str(), bad.id.c_str(), error.c_str());
        std::fclose(f);
    }
    Notice("Style \"" + bad.name + "\" failed: " + error + " (see /nx2-flow/style-log.txt)", true);
    // (back to the last one that ran, else the first that has no problem)
    int back = style_good >= 0 && style_good != style && styles[style_good].problem.empty() ? style_good : -1;
    for (int k = 0; back < 0 && k < static_cast<int>(styles.size()); ++k) {
        if (styles[k].problem.empty()) {
            back = k;
        }
    }
    if (back >= 0) {
        UseStyle(back);
    }
}

bool App::DrawStyleShelf(Canvas& c, const ShelfView& shelf, const std::function<ShelfItem(int)>& get) {
    if (styles.empty()) {
        return false;
    }
    Style& st = CurStyle();
    std::string error;
    if (script.Loaded() != st.id && !script.Load(st, error)) {
        StyleFailed(error);
        return false;
    }
    LayoutInput in;
    in.count = shelf.count;
    in.position = shelf.position;
    in.selected = shelf.chosen; // (the selected game's place: a grid rings it at once, while the rows slide to it)
    in.time = shelf.time;
    in.flip = shelf.flip;
    in.x = shelf.x, in.y = shelf.y, in.w = shelf.w, in.h = shelf.h;
    in.case_h = ShelfCaseHeight(shelf);
    in.floor = ShelfFloorY(shelf);
    in.loop = shelf.loop;
    in.gpu = gpu_now;
    in.columns = st.columns;
    in.palette = &st.palette;
    std::vector<int> shown;
    if (Arranged() && !slots.empty()) {
        shown = slots;
        int carried = -1;
        if (carry >= 0 && carry < static_cast<int>(shown.size())) {
            carried = shown[carry];
            shown[carry] = -1; // (its place empty while it is carried)
        }
        in.slots = &shown;
        in.selected_slot = slot_sel;
        in.carrying = carried;
        in.page = page_pos;
        in.page_columns = st.arrange_columns;
        in.page_rows = st.arrange_rows;
    }
    std::vector<LayoutItem> before;
    before.swap(layout_items);
    if (!script.Layout(in, layout_items, error)) {
        if (error.find("interrupted") != std::string::npos && ++style_slow < 4 && !before.empty()) {
            layout_items.swap(before);
        } else {
            style_slow = 0;
            StyleFailed(error);
            return false;
        }
    } else {
        style_slow = 0;
    }
    style_good = style;
    std::vector<ShelfPlaced> placed;
    placed.reserve(layout_items.size());
    // (a layout that colours its plates by the palette's panel already follows the user's)
    const bool own_panel = st.layout_source.find("$panel") != std::string::npos ||
                           st.layout_source.find("colors.panel") != std::string::npos;
    for (const LayoutItem& it : layout_items) {
        if (!it.empty && !shelf.loop && (it.place < 0 || it.place >= shelf.count)) {
            continue;
        }
        ShelfPlaced p;
        p.place = it.place;
        p.pose.cx = it.x, p.pose.cy = it.y, p.pose.h = it.h;
        p.pose.yaw = it.yaw, p.pose.pitch = it.pitch, p.pose.roll = it.roll;
        p.pose.shade = std::clamp(it.shade, 0.0f, 1.0f);
        p.pose.aspect = std::clamp(it.aspect, 0.05f, 40.0f);
        p.pose.depth = std::clamp(it.depth, 0.0f, 1.0f);
        p.pose.plain = it.plain || !g_shelf_cases;
        p.pose.crop = it.crop;
        p.reflect = it.reflect;
        p.z = it.z;
        p.icon = it.icon;
        p.gloss = it.gloss;
        p.outline = it.outline;
        p.outline_color = st.outline_color;
        p.pose.radius = std::clamp(it.radius, 0.0f, 0.5f);
        p.plate_pad = it.plate_pad, p.plate_pad_y = it.plate_pad_y, p.plate_radius = it.plate_radius;
        p.plate_top = it.plate_top, p.plate_bottom = it.plate_bottom;
        if (st.plate_color && it.h >= 30.0f && it.plate_pad >= 3.0f && !own_panel) {
            // (the user's panel colour, for a layout that gives its plates colours of its own)
            p.plate_top = (p.plate_top & 0xFF000000u) | (st.plate_color & 0x00FFFFFFu);
            p.plate_bottom = (p.plate_bottom & 0xFF000000u) | (MixColor(st.plate_color, MakeColor(0, 0, 0), 0.06f) & 0x00FFFFFFu);
        }
        p.plate_glass = !st.glass_off && (it.plate_glass || (st.glass_plates && (it.plate_pad > 0 || it.plate_pad_y > 0) && it.h >= 30.0f));
        if (p.plate_glass && !it.plate_glass) {
            p.plate_top = (p.plate_top >> 24) >= 0xC0 ? (p.plate_top & 0x00FFFFFFu) | (st.glass.top & 0xFF000000u) : p.plate_top;
            p.plate_bottom = (p.plate_bottom >> 24) >= 0xC0 ? (p.plate_bottom & 0x00FFFFFFu) | (st.glass.bottom & 0xFF000000u) : p.plate_bottom;
        }
        p.empty = it.empty;
        if (!it.model.empty()) {
            if (const auto m = st.models.find(it.model); m != st.models.end() && !m->second.tris.empty()) {
                p.model = &m->second;
            }
        }
        placed.push_back(p);
    }
    // (for the pointer: each game's face, and each empty place's, where it was drawn; in the order they are drawn, from the
    // lowest z, so the one on top is found first from the end)
    std::vector<const LayoutItem*> by_z;
    by_z.reserve(layout_items.size());
    for (const LayoutItem& it : layout_items) {
        by_z.push_back(&it);
    }
    std::stable_sort(by_z.begin(), by_z.end(), [](const LayoutItem* a, const LayoutItem* b) { return a->z < b->z; });
    for (const LayoutItem* item : by_z) {
        const LayoutItem& it = *item;
        // (as wide as it shows: its front, turned, and its side; a spine on a shelf is its side)
        const float front = it.h * std::clamp(it.aspect, 0.05f, 40.0f), side = it.h * std::max(0.0f, it.depth);
        const float w = it.yaw == 0.0f ? front : front * std::fabs(std::cos(it.yaw)) + side * std::fabs(std::sin(it.yaw));
        // (an empty item of no arranged place is a game's panel, drawn behind it: its row, its card; the pointer on it is on
        // that game, its name and facts too)
        const bool panel = it.empty && it.slot < 0;
        if (panel && (it.place < 0 || shelf.count <= 0 || (!shelf.loop && it.place >= shelf.count))) {
            continue;
        }
        hits.push_back({it.x - w / 2 - it.plate_pad, it.y - it.h / 2 - it.plate_pad_y, it.x + w / 2 + it.plate_pad,
                        it.y + it.h / 2 + it.plate_pad_y, it.empty && !panel ? -1 : it.place, it.slot, {}});
    }
    DrawShelfPlaced(c, font, shelf, std::move(placed), get);
    // (the titles a style writes beside its games)
    for (const LayoutItem& it : layout_items) {
        // (an empty item may carry a game's label too: a column of its facts beside it)
        if (!it.label || it.place < 0 || (!shelf.loop && it.place >= shelf.count) || shelf.count <= 0) {
            continue;
        }
        const Game& game = games[ShelfIndex(shelf, it.place)];
        const u8 a = static_cast<u8>(std::clamp(it.label_alpha, 0.0f, 1.0f) * 255.0f);
        const float grow = st.text_scale;
        const auto put = [&](const std::string& text, int size, u32 color0, float dy) {
            const u32 color = it.label_accent && color0 == kColText   ? kColAccent
                              : it.label_color && color0 == kColText     ? it.label_color
                              : it.label_dim && color0 == kColTextDim    ? it.label_dim
                                                                         : color0;
            const std::string shown = font.Truncate(text, size, static_cast<int>(it.label_width));
            const int tw = font.Measure(shown, size);
            const float x = it.x + it.label_dx - (it.label_align == "center" ? tw / 2.0f : it.label_align == "right" ? tw : 0.0f);
            font.Draw(c, static_cast<int>(x), static_cast<int>(it.y + it.label_dy + dy), shown, size, WithAlpha(color, a));
        };
        float dy = 0.0f;
        const int label_size = static_cast<int>(std::lround(it.label_size * grow));
        const int line_size = static_cast<int>(std::lround(it.line_size * grow));
        if (it.label_title) {
            put(game.title, label_size, kColText, 0.0f);
            dy = it.label_gap >= 0.0f ? label_size + it.label_gap * grow : label_size * 1.25f;
        }
        if (it.label_sub && !game.publisher.empty()) {
            put(game.publisher + (game.version.empty() ? "" : "   v" + game.version), std::max(10, label_size * 3 / 4), kColTextDim, dy);
            dy += label_size;
        }
        for (const std::string& field : it.fields) {
            const std::string fact = GameFact(game, field);
            if (fact.empty()) {
                continue;
            }
            put(fact, line_size, field == "error" ? kColError : kColTextDim, dy + (dy > 0 && it.label_gap < 0.0f ? 4.0f : 0.0f));
            dy += line_size * 1.45f;
        }
    }
    return true;
}

void App::OpenAppearance(int tab, Mode back) {
    modern_studio_tab = std::clamp(tab, 0, 1);
    modern_studio_back = back;
    styles_cursor = modern_studio_tab == 0
                        ? std::clamp(modern_layout, 0, kModernLayoutCount - 1)
                        : std::clamp(modern_theme, 0, std::max(0, static_cast<int>(modern_themes.size()) - 1));
    mode = Mode::Styles;
}

void App::OpenStyles() {
    if (modern_now) {
        OpenAppearance(1, Mode::Settings);
        return;
    }
    styles_cursor = style;
    mode = Mode::Styles;
}

void App::UpdateStyles(const Input& in) {
    if (modern_now) {
        if (in.b) {
            mode = modern_studio_back;
            return;
        }
        if (in.l || in.r) {
            modern_studio_tab ^= 1;
            styles_cursor = modern_studio_tab == 0
                                ? std::clamp(modern_layout, 0, kModernLayoutCount - 1)
                                : std::clamp(modern_theme, 0, std::max(0, static_cast<int>(modern_themes.size()) - 1));
            return;
        }
        if (in.zl || in.zr) {
            light = !light;
            ApplyLook();
            settings_changed = true;
            SaveSettings();
            Notice(light ? "Appearance: Light" : "Appearance: Dark");
            return;
        }
        if (modern_studio_tab == 0) {
            styles_cursor = std::clamp(styles_cursor, 0, kModernLayoutCount - 1);
            if (in.up && styles_cursor > 0) {
                --styles_cursor;
            }
            if (in.down && styles_cursor < kModernLayoutCount - 1) {
                ++styles_cursor;
            }
            if (in.a) {
                modern_layout = styles_cursor;
                modern_dock_focus = -1;
                ResetModernScroll(true);
                settings_changed = true;
                SaveSettings();
                Notice(std::string{"Layout: "} + ModernLayoutName(modern_layout));
            }
            return;
        }
        const int n = static_cast<int>(modern_themes.size());
        if (in.y) {
            LoadAllModernThemes();
            styles_cursor = std::min(styles_cursor, std::max(0, static_cast<int>(modern_themes.size()) - 1));
            Notice("Reloaded " + Count(modern_themes.size(), "theme", "themes"));
            return;
        }
        if (n == 0) {
            return;
        }
        styles_cursor = std::clamp(styles_cursor, 0, n - 1);
        if (in.up && styles_cursor > 0) {
            --styles_cursor;
        }
        if (in.down && styles_cursor < n - 1) {
            ++styles_cursor;
        }
        if (in.a) {
            UseModernTheme(styles_cursor, true);
        }
        if (in.x) {
            std::string to, error;
            if (ExportModernTheme(modern_themes[styles_cursor], to, error)) {
                LoadAllModernThemes();
                Notice("Exported to " + to + "/");
            } else {
                Notice(error, true);
            }
        }
        return;
    }
    const int n = static_cast<int>(styles.size());
    if (in.b) {
        mode = Mode::Settings;
        return;
    }
    if (n == 0) {
        return;
    }
    if (in.up && styles_cursor > 0) {
        --styles_cursor;
    }
    if (in.down && styles_cursor < n - 1) {
        ++styles_cursor;
    }
    Style& st = styles[styles_cursor];
    if ((in.left || in.right) && st.problem.empty()) {
        // (in the cycle of L and R, or not: the one in use stays in it)
        if (styles_off.count(st.id)) {
            styles_off.erase(st.id);
        } else if (styles_cursor != style) {
            styles_off.insert(st.id);
        } else {
            Notice("Active style cannot be hidden from L / R");
        }
        settings_changed = true;
    }
    if (in.a) {
        if (!st.problem.empty()) {
            Notice("Cannot use style: " + st.problem, true);
        } else {
            styles_off.erase(st.id);
            UseStyle(styles_cursor);
        }
    }
    if (in.x) {
        std::string to, error;
        if (CopyStyle(st, to, error)) {
            Notice("Exported to " + to + "/");
            const std::string keep = st.id;
            styles = LoadStyles();
            AddPluginStyles();
            for (std::size_t k = 0; k < styles.size(); ++k) {
                if (styles[k].id == keep) {
                    style = static_cast<int>(k);
                }
            }
            script.Unload();
        } else {
            Notice(error, true);
        }
    }
    if (in.y) {
        // (the card's styles read again: one just copied there, or edited on a computer)
        const std::string keep = CurStyle().id;
        style_wanted = keep;
        LoadAllStyles();
        ApplyLook();
        styles_cursor = std::min(styles_cursor, static_cast<int>(styles.size()) - 1);
        Notice("Reloaded " + Count(styles.size(), "style", "styles"));
    }
}

void App::DrawStyles(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 30, h = 598;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, "Styles", 26, kColText);
    const std::string where = "/nx2-flow/styles/";
    font.Draw(c, x + w - 28 - font.Measure(where, 16), y + 44, where, 16, kColTextDim);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);
    std::vector<Row> rows;
    for (std::size_t k = 0; k < styles.size(); ++k) {
        const Style& st = styles[k];
        Row row;
        row.label = st.name + (st.builtin ? "" : "  (custom)");
        row.check = static_cast<int>(k) == style;
        row.arrows = st.problem.empty();
        row.value = !st.problem.empty() ? "Error" : styles_off.count(st.id) ? "Hidden in L / R" : "In L / R";
        if (!st.problem.empty()) {
            row.help = "Cannot use style: " + st.problem;
        } else {
            row.help = st.description;
            if (!st.builtin && !st.author.empty()) {
                row.help += (row.help.empty() ? "" : "  ") + std::string{"By "} + st.author + ".";
            }
            if (!st.builtin) {
                row.help += (row.help.empty() ? "" : "  ") + std::string{"("} + st.folder + "/)";
            }
        }
        rows.push_back(std::move(row));
    }
    constexpr int kVisible = 7;
    DrawRows(c, x + 28, y + 76, w - 56, rows, styles_cursor, kVisible);
    if (styles_cursor < static_cast<int>(rows.size())) {
        DrawHelp(c, x + 34, y + 76 + kVisible * (kRowH + kRowGap) + 14, w - 68, rows[styles_cursor].help);
    }
    DrawHints(c, {{"A", "Apply"}, {"< >", "In L / R"}, {"X", "Export copy"}, {"Y", "Reload"}, {"B", "Back"}});
}

// Where a made cover's icon goes, and how many lines its name takes: a case as tall as the menu's own (520 of 320), or
// shorter, a plugin's case of another shape (a 3DS one's, nearly square).
static void MadeLayout(int h, int& side, int& top, int& lines) {
    if (h >= 520) {
        side = 256, top = 40, lines = 3;
        return;
    }
    top = 24;
    side = std::clamp(h - 174, 96, 256);
    lines = h < 480 ? 2 : 3;
}

void App::StepIcon(Game& game) {
    if (!game.anim || game.anim->Frames() <= 0) {
        return;
    }
    if (time != anim_time) {
        anim_time = time;
        anim_budget = 6; // (icons drawn again a frame, at most: each is drawn by the CPU)
    }
    const int frame = static_cast<int>(time * 30.0f) * 2; // (30 a second, of its 60)
    if (frame == game.anim_frame || anim_budget <= 0) {
        return;
    }
    --anim_budget;
    game.anim->Draw(frame, game.icon, game.icon_size);
    game.anim_frame = frame;
    // (its case: the icon's square drawn again over what is under it)
    const auto it = made.find(game.path);
    const auto under = made_under.find(game.path);
    if (it == made.end() || under == made_under.end() || game.icon.empty()) {
        return;
    }
    Image& image = it->second;
    int side = 0, top = 0, lines = 0;
    MadeLayout(image.h, side, top, lines);
    const int left = (image.w - side) / 2;
    Canvas canvas;
    canvas.Resize(side, side);
    std::copy(under->second.begin(), under->second.end(), canvas.Data());
    canvas.BlitIcon(game.icon, game.icon_size, 0, 0, side);
    for (int y = 0; y < side; ++y) {
        std::copy(canvas.Data() + static_cast<std::size_t>(y) * side, canvas.Data() + static_cast<std::size_t>(y + 1) * side,
                  image.px.begin() + static_cast<long>(static_cast<std::size_t>(top + y) * image.w + left));
    }
    image.gpu_stale = true;
}

const Image* App::MadeCover(Game& game) {
    if (const auto it = made.find(game.path); it != made.end()) {
        return &it->second;
    }
    // (a case's own shape: the menu's, or its plugin's)
    constexpr int W = 320;
    int H = 520;
    if (game.form == Game::Form::Plugin) {
        if (const Plugins::Plugin* p = Plugins::Find(plugins, game.plugin); p && p->case_aspect > 0.0f) {
            H = std::clamp(static_cast<int>(W / p->case_aspect + 0.5f), 300, 900);
        }
    }
    int side = 0, top = 0, most_lines = 0;
    MadeLayout(H, side, top, most_lines);
    Canvas canvas;
    canvas.Resize(W, H);
    // The case takes its colour from the icon: what the icon is, on the whole. With no icon,
    // from the name, so that two such games don't look alike.
    u32 sum[3] = {0x50, 0x58, 0x64};
    if (!game.icon.empty()) {
        u64 total[3] = {0, 0, 0};
        for (const u32 px : game.icon) {
            total[0] += px & 0xFF;
            total[1] += (px >> 8) & 0xFF;
            total[2] += (px >> 16) & 0xFF;
        }
        for (int k = 0; k < 3; ++k) {
            sum[k] = static_cast<u32>(total[k] / game.icon.size());
        }
    } else {
        u32 hash = 2166136261u;
        for (const char ch : game.title) {
            hash = (hash ^ static_cast<u8>(ch)) * 16777619u;
        }
        sum[0] = 0x40 + (hash & 0x7F);
        sum[1] = 0x40 + ((hash >> 8) & 0x7F);
        sum[2] = 0x40 + ((hash >> 16) & 0x7F);
    }
    const u32 base = MakeColor(static_cast<u8>(sum[0]), static_cast<u8>(sum[1]), static_cast<u8>(sum[2]));
    FillGradientV(canvas, 0, 0, W, H, MixColor(base, MakeColor(0, 0, 0), 0.30f), MixColor(base, MakeColor(0, 0, 0), 0.78f));
    if (game.anim && game.anim->Frames() > 0) {
        // (an icon that moves: what is under it kept, for its next frames)
        std::vector<u32>& under = made_under[game.path];
        under.resize(static_cast<std::size_t>(side) * side);
        for (int y = 0; y < side; ++y) {
            std::copy(canvas.Data() + static_cast<std::size_t>(top + y) * W + (W - side) / 2,
                      canvas.Data() + static_cast<std::size_t>(top + y) * W + (W - side) / 2 + side,
                      under.begin() + static_cast<long>(static_cast<std::size_t>(y) * side));
        }
    }
    if (!game.icon.empty()) {
        canvas.BlitIcon(game.icon, game.icon_size, (W - side) / 2, top, side);
    } else {
        FillDisc(canvas, W / 2.0f, top + side / 2.0f, side * 0.42f, MixColor(base, MakeColor(255, 255, 255), 0.18f));
        const std::string initial = game.title.substr(0, game.title.empty() ? 0 : 1);
        font.Draw(canvas, (W - font.Measure(initial, 120)) / 2, top + side / 2 + 42, initial, 120, MakeColor(255, 255, 255));
    }
    std::vector<std::string> lines = WrapLines(font, game.title, 27, W - 40);
    if (lines.size() > static_cast<std::size_t>(most_lines)) {
        lines.resize(static_cast<std::size_t>(most_lines));
        lines.back() = font.Truncate(lines.back() + " ...", 27, W - 40);
    }
    int y = top + side + (H >= 520 ? 54 : 40);
    for (const std::string& line : lines) {
        font.Draw(canvas, (W - font.Measure(line, 27)) / 2, y, line, 27, MakeColor(255, 255, 255));
        y += 34;
    }
    const std::string publisher = font.Truncate(game.publisher, 16, W - 40);
    font.Draw(canvas, (W - font.Measure(publisher, 16)) / 2, H - 26, publisher, 16, MakeColor(255, 255, 255, 0xB0));
    Image image;
    image.w = W;
    image.h = H;
    image.px.assign(canvas.Data(), canvas.Data() + static_cast<std::size_t>(W) * H);
    return &made.emplace(game.path, std::move(image)).first->second;
}

void App::DrawRows(Canvas& c, int x, int y, int w, const std::vector<Row>& rows, int cursor, int visible, int hit_cursor, int hit_offset) {
    const int count = static_cast<int>(rows.size());
    if (visible <= 0 || visible > count) {
        visible = count;
    }
    const int first = std::clamp(cursor - visible / 2, 0, count - visible);
    if (hit_cursor == -2) {
        hit_cursor = cursor >= 0 && cursor < count ? cursor : -1;
    }
    const bool active = hit_cursor >= 0;
    row_lists_active += active && hit_offset == 0 ? 1 : 0;
    for (int k = 0; k < visible; ++k) {
        const int index = first + k;
        const Row& row = rows[index];
        const int ry = y + k * (kRowH + kRowGap);
        if (active) {
            row_hits.push_back({x, ry, x + w, ry + kRowH, hit_offset + index, hit_cursor});
        }
        const bool focused = index == cursor;
        if (row.primary) {
            // (the screen's action: a button in the accent colour, its label in the middle)
            if (focused) {
                DrawFocusRing(c, x, ry, w, kRowH, 10, time, kColAccent);
            } else {
                c.FillRoundRect(x, ry, w, kRowH, 10, kColAccent);
            }
            const std::string text = font.Truncate(row.label, 22, w - 44);
            font.Draw(c, x + (w - font.Measure(text, 22)) / 2, CenterBaseline(ry, kRowH, 22), text, 22, kColOnAccent);
            continue;
        }
        if (focused) {
            DrawFocusRing(c, x, ry, w, kRowH, 10, time, kColSurfaceHi);
        } else {
            c.FillRoundRect(x, ry, w, kRowH, 10, kColSurface);
        }
        int lx = x + 22;
        if (row.check) {
            DrawIcon(c, Icon::Check, lx + 9.0f, ry + kRowH / 2.0f, 20.0f, kColAccent);
            lx += 30;
        }
        const int value_w = font.Measure(row.value, 19);
        const int side = row.arrows ? 64 : 22;
        // The label has what the value leaves; a value that would leave too little is cut from its front.
        const int label_room = std::max(160, w - (lx - x) - 40 - side - std::min(value_w, w / 2));
        const std::string label = font.Truncate(row.label, 19, label_room);
        font.Draw(c, lx, CenterBaseline(ry, kRowH, 19), label, 19, kColText);
        const int room = w - (lx - x) - font.Measure(label, 19) - 40 - side;
        const std::string value = font.TruncateFront(row.value, 19, std::max(60, room));
        const int vw = font.Measure(value, 19);
        int vx = x + w - 22 - vw;
        if (row.arrows) {
            vx -= 30;
            const u32 arrow = focused ? kColText : kColTextDim;
            font.Draw(c, vx - 26, CenterBaseline(ry, kRowH, 19), "<", 19, arrow);
            font.Draw(c, x + w - 22 - font.Measure(">", 19), CenterBaseline(ry, kRowH, 19), ">", 19, arrow);
        }
        font.Draw(c, vx, CenterBaseline(ry, kRowH, 19), value, 19, kColAccent);
    }
    if (visible < count) {
        // More rows than fit: a bar at the right says where in the list we are.
        const int track_h = visible * (kRowH + kRowGap) - kRowGap;
        const int thumb_h = std::max(24, track_h * visible / count);
        const int thumb_y = y + (track_h - thumb_h) * first / (count - visible);
        c.FillRoundRect(x + w + 9, y, 4, track_h, 2, kColSurface);
        c.FillRoundRect(x + w + 9, thumb_y, 4, thumb_h, 2, kColTextDim);
    }
}

// A help text's height: its lines, and those of its warning (what follows a \x02) in their box.
int App::HelpHeight(const std::string& text, int w) {
    const std::size_t at = text.find('\x02');
    const std::size_t from = at != std::string::npos && at + 1 < text.size() && text[at + 1] == '\x03' ? at + 2 : at + 1;
    int h = static_cast<int>(WrapLines(font, text.substr(0, at), 16, w).size()) * 21;
    if (at != std::string::npos) {
        h += 14 + static_cast<int>(WrapLines(font, text.substr(from), 16, w - 56).size()) * 21;
    }
    return h;
}

// (a warning that starts \x02\x03 is drawn in red: one that may crash the game)
void App::DrawHelp(Canvas& c, int x, int y, int w, const std::string& text) {
    const std::size_t at = text.find('\x02');
    const bool red = at != std::string::npos && at + 1 < text.size() && text[at + 1] == '\x03';
    for (const std::string& line : WrapLines(font, text.substr(0, at), 16, w)) {
        font.Draw(c, x, y, line, 16, kColTextDim);
        y += 21;
    }
    if (at != std::string::npos) {
        const std::vector<std::string> lines = WrapLines(font, text.substr(at + (red ? 2 : 1)), 16, w - 56);
        const int h = static_cast<int>(lines.size()) * 21 + 14;
        y -= 10;
        c.FillRoundRect(x - 6, y, w + 12, h, 8, red ? MakeColor(84, 22, 24) : kColWarnBg);
        DrawIcon(c, Icon::Warning, x + 16.0f, y + h / 2.0f, 22.0f, red ? MakeColor(255, 120, 112) : kColWarnText);
        y += 22;
        for (const std::string& line : lines) {
            font.Draw(c, x + 40, y, line, 16, red ? MakeColor(255, 150, 142) : kColWarnText);
            y += 21;
        }
    }
}

void App::DrawHints(Canvas& c, const std::vector<std::pair<const char*, const char*>>& hints, int primary) {
    int total = 0;
    for (const auto& [hint, label] : hints) {
        total += PillWidth(font, hint, label) + 10;
    }
    int px = (c.Width() - (total - 10)) / 2;
    const int y = c.Height() - 22 - 30 - 17;
    int at = 0;
    for (const auto& [hint, label] : hints) {
        px += DrawPill(c, font, px, y, hint, label, at++ == primary) + 10;  // (the action to use, in the accent colour)
    }
}

void App::DrawGameHead(Canvas& c, int x, int y, int w, const Game& game, const char* section) {
    c.FillRoundRect(x, y, w, 96, 16, kColRail);
    c.FillRect(x, y + 80, w, 16, kColRail);
    c.FillRect(x, y + 96, w, 1, kColLine);
    // The game: its icon, its name, and what the file says of it (or which of its pages this is).
    int tx = x + 28;
    if (!game.icon.empty()) {
        c.BlitIcon(game.icon, game.icon_size, x + 24, y + 16, 64);
        tx = x + 24 + 64 + 18;
    }
    font.Draw(c, tx, y + 44, font.Truncate(game.title, 26, x + w - 28 - tx), 26, kColText);
    std::string under = section ? section : game.publisher;
    if (!section) {
        for (const std::string& more : {game.version.empty() ? std::string{} : "v" + game.version, game.note}) {
            if (!more.empty()) {
                under += (under.empty() ? "" : "   ") + more;
            }
        }
    }
    font.Draw(c, tx, y + 72, font.Truncate(under, 17, x + w - 28 - tx), 17, section ? kColAccent : kColTextDim);
}

void App::DrawSheet(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int x = 36, w = W - 72, y = 20, h = 628;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, *game, nullptr);

    // The categories, on the left: the one shown marked, ringed while the focus is on them
    const std::vector<int> cats = SheetCats();
    const int cx = x + 16, cw = 252, ch = 54;
    int cy = y + 96 + 16;
    for (const int cat : cats) {
        const bool shown = cat == sheet_cat;
        if (shown && sheet_on_cats) {
            DrawFocusRing(c, cx, cy, cw, ch - 6, 10, time, kColSurfaceHi);
        } else if (shown) {
            c.FillRoundRect(cx, cy, cw, ch - 6, 10, kColSurface);
        }
        if (shown) {
            c.FillRoundRect(cx + 8, cy + 12, 4, ch - 30, 2, kColAccent);
        }
        font.Draw(c, cx + 24, CenterBaseline(cy, ch - 6, 19), kCatNames[cat], 19, shown ? kColAccent : kColText);
        if (cat == kCatPerf || cat == kCatOverlay) {  // (what the game loader gives: through LayeredFS, a 32-bit game's module's only)
            const Game* tagged = Selected();
            const char* tag = tagged && StartsLayered(*tagged) && (tagged->kind ? tagged->kind : 1) == 4 ? "32-bit module" : "Game loader";
            font.Draw(c, cx + cw - 14 - font.Measure(tag, 13), CenterBaseline(cy, ch - 6, 13), tag, 13, kColTextDim);
        }
        cy += ch;
    }
    if (Labels()) {
        const char* how = "L / R: category";
        font.Draw(c, cx + 24, y + h - 22, how, 15, kColTextDim);
    }
    c.FillRect(cx + cw + 14, y + 96 + 16, 1, h - 96 - 32, kColLine);

    // The rows of the category shown, on the right
    const int rx = cx + cw + 30, rw = x + w - 28 - rx;
    int top = y + 96 + 16;
    const bool layered = StartsLayered(*game);
    if (sheet_cat == kCatStart) {
        if (HostNeedsWarning(host)) {
            top += DrawBanner(c, font, rx, top, rw, HostWarningTitle(host), HostWarningBody(host)) + 10;
        }
        if (layered) {
            // what a start through LayeredFS would do, its warnings first (nx2-layered's)
            const auto kb = [](std::uint64_t b) { return std::to_string(b >> 10) + " KB"; };
            std::string head, body;
            if (!lfs.usable) {
                head = "LayeredFS unavailable", body = lfs.why;
            } else if (!preview.ok) {
                head = "No compatible donor title", body = preview.why;
            } else if (preview.standin_old == 2) {
                head = "Outdated standin.nso on SD card";
                body = "The /nx2-flow/standin.nso on your SD card closes Switch 2 games on launch. Copy standin.nso from this release's zip "
                       "(separate from nx2-flow.nro), or set Service stand-in to Off.";
            } else if (preview.small == 1) {
                head = "Donor save size too small";
                body = "Save data for " + preview.name + " (" + kb(preview.save) + ", journal " + kb(preview.journal) + ") is smaller than this game requires (" +
                       kb(preview.need) + ", journal " + kb(preview.need_journal) + (preview.note == 1 ? ", based on SD card save" : "") +
                       "): the game may close when it saves. Press X to expand it (it asks first), + to start anyway, or choose another donor title.";
            } else if (preview.small == 2) {
                head = "Required save size unknown";
                body = "No control metadata or SD save found. Saving into " + preview.name +
                       (preview.save ? " (" + kb(preview.save) + ", journal " + kb(preview.journal) + ")" : std::string{}) +
                       " may close the game with an error if it is too small. Press X to expand (it asks first) to " + std::to_string(preview.need >> 20) + " MB (journal " +
                       std::to_string(preview.need_journal >> 20) + " MB), + to start anyway, or choose another donor title.";
            } else if (!preview.services.empty()) {
                head = "Missing donor service permissions";
                body = preview.name + " lacks permissions for: " + preview.services +
                       ". Enable Service stand-in, press + to start anyway, or choose another donor title.";
            } else if (preview.bits_unknown) {
                head = "Donor architecture unknown";
                body = "Could not verify if " + preview.name +
                       " is 32-bit. Starting a 32-bit game over a 64-bit donor will close with an error on launch (nothing is damaged).";
            } else if (preview.standin_old) {
                head = "Outdated standin.nso on SD card";
                body = "Copy standin.nso from this release's zip to /nx2-flow/ (separate from nx2-flow.nro). This game can still start.";
            }
            if (!head.empty()) {
                top += DrawBanner(c, font, rx, top, rw, head, body) + 10;
            } else {
                const std::string line = preview.self ? "Runs in place of: " + preview.name + " (own installed copy)"
                                         : (preview.random ? "Runs in place of (random): " : "Runs in place of: ") + preview.name +
                                               (game->kind == 4 || game->kind == 1
                                                    ? (preview.bits == 64 ? " (64-bit)" : preview.bits == 32 ? " (32-bit)" : "")
                                                    : "") +
                                               (preview.card_out ? " (game card not inserted; start from HOME)" : "");
                font.Draw(c, rx + 6, top + 18, font.Truncate(line, 16, rw - 12), 16, preview.self ? kColAccent : kColTextDim);
                top += 32;
            }
            if (lfs.usable && preview.ok && !preview.self && standin_on(Value(game_cfg, "standin"), game->kind ? game->kind : 1)) {
                // (said where it is seen: the one thing to change when a game closes as it starts)
                c.FillRoundRect(rx, top, rw, 32, 8, kColWarnBg);
                font.Draw(c, rx + 14, top + 21,
                          font.Truncate("If the game closes with an error on launch, set Service stand-in to Off and start again.", 15, rw - 28),
                          15, kColWarnText);
                top += 40;
            }
        }
    }

    const std::vector<Row> rows = SheetPage();
    // (the Start page's button stays at the bottom, out of the list, so that the rows show from the first one whatever warning is
    // over them. It is still the last place the focus goes to: Down from the last row)
    const bool button = !rows.empty() && rows.back().primary;
    std::vector<Row> list = rows;
    if (button) {
        list.pop_back();
    }
    const bool facts_shown = sheet_cat == kCatTrouble;
    const int button_y = y + h - 16 - kRowH;
    const int bottom = button ? button_y - 6 : facts_shown ? y + h - 124 : y + h - 14;
    // (room under the list for the page's longest help, so that the list keeps its size as the focus moves)
    int help_room = 46;
    for (const Row& row : list) {
        help_room = std::max(help_room, HelpHeight(row.help, rw - 12));
    }
    const int visible = std::max(3, (bottom - top - help_room - 12) / (kRowH + kRowGap));
    const int cursor = sheet_on_cats ? -1 : sheet_cursor;
    const bool on_button = button && cursor >= static_cast<int>(list.size());
    DrawRows(c, rx, top, rw, list, on_button ? -1 : cursor, visible, cursor);
    if (button) {
        DrawRows(c, rx, button_y, rw, std::vector<Row>{rows.back()}, on_button ? 0 : -1, 1, cursor, static_cast<int>(list.size()));
    }
    const int shown = std::min(static_cast<int>(list.size()), visible);
    const int help_at = sheet_on_cats || sheet_cursor >= static_cast<int>(rows.size()) ? -1 : sheet_cursor;
    if (help_at >= 0) {
        DrawHelp(c, rx + 6, top + shown * (kRowH + kRowGap) + 12, rw - 12, rows[help_at].help);
    }
    if (facts_shown) {
        // Where the game's things are on the card.
        c.FillRect(rx, y + h - 124, rw, 1, kColLine);
        const std::string folder = game->Folder();
        const bool has_crash = Exists(folder + "/crash.txt");
        const auto there = [&](const std::string& path, const char* yes, const char* no) {
            return path + "   " + (Exists(path) ? yes : no);
        };
        // (an installed title: where its mods go, its start's log, and its saved data; it has no file on the card)
        const bool is_installed = game->form == Game::Form::Installed;
        const std::string slot_now = SlotInUse();
        const std::pair<const char*, std::string> facts[] = {
            {"Folder", folder + "/"},
            is_installed ? std::pair<const char*, std::string>{"Mods", there(folder + "/mods", "", "(none yet: make this folder, or modsets/<name>)")}
                         : std::pair<const char*, std::string>{"Log", there(folder + "/log.txt", "", "(none yet)")},
            is_installed ? std::pair<const char*, std::string>{"Start log", there(folder + "/layered-log.txt", "", "(none yet)")}
                         : std::pair<const char*, std::string>{"Crash report", there(folder + "/crash.txt", "(crash recorded - attach to bug reports)", "(none)")},
            {"Saved data", slot_now == kConsoleSlot ? std::string{"The console's own"} : there(SlotDir(*game, slot_now), "", "(none yet)")},
            is_installed ? std::pair<const char*, std::string>{"Title", game->id + "   " + game->note}
                         : std::pair<const char*, std::string>{"File", game->path + "   " + HumanSize(game->size)},
        };
        int fy = y + h - 102;
        for (int k = 0; k < 5; ++k) {
            const auto& [label, value] = facts[k];
            font.Draw(c, rx + 6, fy, label, 15, kColTextDim);
            const u32 val_col = (k == 2 && has_crash && !is_installed) ? kColWarnText : kColText;
            font.Draw(c, rx + 6 + 130, fy, font.TruncateFront(value, 15, rw - 12 - 130), 15, val_col);
            fy += 22;
        }
    }

    std::vector<std::pair<const char*, const char*>> hints;
    if (sheet_on_cats) {
        hints = {{"A", "Open"}, {"+", "Start game"}, {"B", "Close"}};
        DrawHints(c, hints, 0);
        return;
    }
    const int id = help_at >= 0 ? rows[help_at].id : -1;
    const bool arrows = help_at >= 0 && rows[help_at].arrows;
    const bool opens = id == kSheetAdvanced || id == kSheetViewLog || id == kSheetPlace || id == kSheetCheck || id == kSheetName ||
                       id == kSheetCoverCode || id == kSheetCoverGet || id == kSheetCoverForce;
    if (id == kSheetGo) {
        hints.push_back({"A", "Start game"});
    } else {
        if (opens) {
            hints.push_back({"A", "Open"});
        } else if (id == kSheetSaves) {
            hints.push_back({"< >", "Slot"});
            hints.push_back({"A", "Manage"});
        } else if (arrows) {
            hints.push_back({"< >", "Change"});
        }
        hints.push_back({"+", "Start game"});
    }
    if (sheet_cat == kCatStart && layered && preview.ok && preview.small) {
        hints.push_back({"X", "Expand save"});
    }
    hints.push_back({"L R", "Category"});
    hints.push_back({"B", "Categories"});
    DrawHints(c, hints, 0);
}

void App::DrawHealth(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 40, h = 590;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, *game, "Container check");

    int top = y + 96 + 18;
    const Nup::HealthReport& r = health_report;
    if (r.status == Nup::HealthStatus::Ok) {
        c.FillRoundRect(x + 28, top, w - 56, 66, 10, kColSurface);
        DrawIcon(c, Icon::Check, x + 56.0f, top + 33.0f, 26.0f, kColAccent);
        font.Draw(c, x + 84, top + 30, r.summary, 19, kColText);
        font.Draw(c, x + 84, top + 53, "All referenced tables and file data are present on the card.", 15, kColTextDim);
        top += 66 + 18;
    } else {
        const std::string banner_text = !r.issues.empty() ? r.issues.front() : r.advice;
        top += DrawBanner(c, font, x + 28, top, w - 56, r.summary, banner_text) + 18;
    }

    // Structured container facts.
    std::vector<std::pair<const char*, std::string>> facts;
    std::string container_val = Nup::FormatBytes(r.total_size);
    if (r.parts > 1) {
        container_val += " in " + std::to_string(r.parts) + " parts";
        if (r.mismatched_part > 0) {
            container_val += " (part " + std::to_string(r.mismatched_part) + " size differs)";
        }
    } else if (r.parts == 1) {
        container_val += " (single file)";
    }
    facts.push_back({"Container", container_val});

    if (r.packages > 0) {
        facts.push_back({"Contents", Count(r.packages, "package", "packages") + ", " +
                                         Count(static_cast<std::size_t>(r.dirs), "folder", "folders") + ", " +
                                         Count(static_cast<std::size_t>(r.files), "file", "files")});
    }

    if (r.furthest_data > 0) {
        std::string reach = Nup::FormatBytes(r.furthest_data) + " of " + Nup::FormatBytes(r.total_size);
        reach += r.missing_bytes > 0 ? " (" + Nup::FormatBytes(r.missing_bytes) + " missing)" : " (complete)";
        facts.push_back({"Verified data", reach});
    }

    if (r.packages > 0) {
        std::string comp;
        if (r.files == 0) {
            comp = "No file entries";
        } else if (r.zstd_files == 0 && r.lz4b_files == 0 && r.unknown_codec_files == 0) {
            comp = "None (" + Count(static_cast<std::size_t>(r.raw_files), "file", "files") + " stored)";
        } else {
            if (r.lz4b_files > 0) {
                comp = Count(static_cast<std::size_t>(r.lz4b_files), "LZ4B file", "LZ4B files") + " (" +
                       Nup::FormatBytes(r.lz4b_packed_bytes) + " -> " + Nup::FormatBytes(r.lz4b_unpacked_bytes) + ")";
            }
            if (r.zstd_files > 0) {
                if (!comp.empty()) {
                    comp += ", ";
                }
                comp += Count(static_cast<std::size_t>(r.zstd_files), "Zstd file", "Zstd files") + " (" +
                        Nup::FormatBytes(r.zstd_packed_bytes) + " -> " + Nup::FormatBytes(r.zstd_unpacked_bytes) + ")";
            }
            if (r.raw_files > 0) {
                if (!comp.empty()) {
                    comp += ", ";
                }
                comp += std::to_string(r.raw_files) + " stored";
            }
        }
        facts.push_back({"Compression", comp});
    }

    if (r.zstd_files > 0) {
        std::string largest = Nup::FormatBytes(r.largest_zstd_unpacked) + " unpacked (" +
                              Nup::FormatBytes(r.largest_zstd_packed) + " packed)";
        if (!r.largest_zstd_name.empty()) {
            largest += "   " + r.largest_zstd_name;
        }
        facts.push_back({"Largest Zstd", largest});
    }

    for (const auto& [label, value] : facts) {
        font.Draw(c, x + 34, top + 16, label, 16, kColTextDim);
        font.Draw(c, x + 34 + 140, top + 16, font.Truncate(value, 16, w - 68 - 140), 16, kColText);
        top += 28;
    }

    // Extra issues and actionable advice, clipped cleanly above the card footer.
    const int footer_limit = y + h - 46;
    if (!r.advice.empty() || r.issues.size() > 1) {
        top += 10;
        if (top + 24 < footer_limit) {
            c.FillRect(x + 28, top, w - 56, 1, kColLine);
            top += 24;
            for (std::size_t k = 1; k < r.issues.size() && top < footer_limit; ++k) {
                for (const std::string& line : WrapLines(font, "- " + r.issues[k], 16, w - 68)) {
                    if (top >= footer_limit) {
                        break;
                    }
                    font.Draw(c, x + 34, top, line, 16, kColWarnText);
                    top += 21;
                }
            }
            if (!r.advice.empty() && top < footer_limit) {
                for (const std::string& line : WrapLines(font, r.advice, 16, w - 68)) {
                    if (top >= footer_limit) {
                        break;
                    }
                    font.Draw(c, x + 34, top, line, 16, kColTextDim);
                    top += 21;
                }
            }
        }
    }

    font.Draw(c, x + 34, y + h - 22, font.TruncateFront(game->path, 16, w - 68), 16, kColTextDim);
    DrawHints(c, {{"B", "Back"}});
}

void App::DrawAdvanced(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 40, h = 590;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, *game, "Advanced options");
    int top = y + 96 + 18;
    top += DrawBanner(c, font, x + 28, top, w - 56, "Game loader overrides",
                      "Incorrect values can prevent games from starting. Press X on a row to reset it to its default.") +
           18;
    const std::vector<Row> rows = AdvancedRows();
    DrawRows(c, x + 28, top, w - 56, rows, advanced_cursor);
    DrawHelp(c, x + 34, top + static_cast<int>(rows.size()) * (kRowH + kRowGap) + 12, w - 68, rows[advanced_cursor].help);
    font.Draw(c, x + 34, y + h - 24, font.TruncateFront("Written to " + game->Folder() + "/game.cfg", 16, w - 68), 16, kColTextDim);
    DrawHints(c, {{"< >", "Change"}, {"X", "Reset"}, {"B", "Back"}});
}

void App::DrawSaves(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 40, h = 590;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, *game, "Saved data");
    const std::vector<Row> rows = SaveRows();
    const int rows_y = y + 96 + 18;
    DrawRows(c, x + 28, rows_y, w - 56, rows, saves_cursor, kSavesVisible);
    const int shown = std::min(static_cast<int>(rows.size()), kSavesVisible);
    if (saves_cursor < static_cast<int>(rows.size())) {
        DrawHelp(c, x + 34, rows_y + shown * (kRowH + kRowGap) + 12, w - 68, rows[saves_cursor].help);
    }
    if (saves_cursor < static_cast<int>(save_slots.size())) {
        const std::string& slot = save_slots[saves_cursor];
        if (slot != kConsoleSlot && (slot != "default" || game->form == Game::Form::Installed) && IsFolder(SlotDir(*game, slot))) {
            DrawHints(c, {{"A", "Use slot"}, {"X", "Delete"}, {"Y", "Backups"}, {"B", "Back"}});
        } else {
            DrawHints(c, {{"A", "Use slot"}, {"Y", "Backups"}, {"B", "Back"}});
        }
    } else {
        DrawHints(c, {{"A", "Select"}, {"B", "Back"}});
    }
}

void App::DrawBackups(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 40, h = 590;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, *game, "Backups");
    const std::string said = backup_list.empty() ? "No backup yet."
                                                 : Count(backup_list.size(), "backup", "backups") + " on the card";
    font.Draw(c, x + 28, y + 96, font.Truncate(said, 16, w - 56), 16, kColTextDim);
    std::vector<Row> rows;
    for (std::size_t k = 0; k < backup_list.size(); ++k) {
        const std::string& from = backup_slots[k];
        Row row;
        const std::string& name = backup_list[k];
        row.label = name.size() >= 15 ? name.substr(0, 4) + "-" + name.substr(4, 2) + "-" + name.substr(6, 2) + "  " + name.substr(9, 2) + ":" +
                                            name.substr(11, 2) + ":" + name.substr(13, 2) + " UTC" + name.substr(15)
                                      : name;
        row.value = "from " + from + (backup_layered[k] ? " (LayeredFS)" : "");
        row.help = "A puts it back in the slot it was made from. What is in that slot then is kept on the card too.";
        rows.push_back(std::move(row));
    }
    const std::string slot = SlotInUse();
    if (backups_aside) {
        Row row;
        row.label = "The saves from before";
        row.value = "in \"" + slot + "\"";
        row.help = "What was saved in \"" + slot + "\" before the last restore, kept in " + BackupsFolder(*game) +
                   "/.restore/. A puts the newest of them back in the slot; what is in the slot then is kept beside the others.";
        rows.push_back(std::move(row));
    }
    const int rows_y = y + 96 + 26;
    if (!rows.empty()) {
        DrawRows(c, x + 28, rows_y, w - 56, rows, backups_cursor, kSavesVisible);
        const int shown = std::min(static_cast<int>(rows.size()), kSavesVisible);
        if (backups_cursor < static_cast<int>(rows.size())) {
            DrawHelp(c, x + 34, rows_y + shown * (kRowH + kRowGap) + 12, w - 68, rows[backups_cursor].help);
        }
    }
    font.Draw(c, x + 34, y + h - 24, "A backup is a copy of the slot's saves on the card; the slot itself is untouched.", 16, kColTextDim);
    DrawHints(c, {{"Y", "Back up now"}, {"A", "Put one back"}, {"X", "Delete"}, {"B", "Back"}});
}

void App::DrawSettings(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int x = 36, w = W - 72, y = 20, h = 628;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    c.FillRoundRect(x, y, w, 96, 16, kColRail);
    c.FillRect(x, y + 80, w, 16, kColRail);
    c.FillRect(x, y + 96, w, 1, kColLine);
    font.Draw(c, x + 28, y + 50, "Settings", 28, kColText);
    font.Draw(c, x + 28, y + 78, std::string{kName} + " " + kVersion, 16, kColTextDim);
    // (the corner: where the games listed are from; Y for the next turned on)
    const bool more = use_usb || use_net;
    const std::string from = source_pc ? "PC" : source_usb ? "USB drive" : "SD card";
    const int chip_w = 76 + font.Measure(from, 18) + (more && Labels() ? 40 : 0), chip_h = 42;
    const int chip_x = x + w - 28 - chip_w, chip_y = y + (96 - chip_h) / 2;
    c.FillRoundRect(chip_x, chip_y, chip_w, chip_h, chip_h / 2, kColSurface);
    DrawIcon(c, Icon::Refresh, chip_x + 26.0f, chip_y + chip_h / 2.0f, 22.0f, more ? kColAccent : kColTextDim);
    font.Draw(c, chip_x + 48, CenterBaseline(chip_y, chip_h, 18), from, 18, kColText);
    if (more && Labels()) {
        const int bx = chip_x + chip_w - 34;
        c.FillRoundRect(bx - 4, chip_y + 9, 26, 24, 12, kColSurfaceHi);
        font.Draw(c, bx + (18 - font.Measure("Y", 15)) / 2, CenterBaseline(chip_y + 9, 24, 15), "Y", 15, kColText);
    }
    const std::string where = "Games from";
    font.Draw(c, chip_x - 14 - font.Measure(where, 15), CenterBaseline(chip_y, chip_h, 15), where, 15, kColTextDim);

    // The categories, on the left: the one shown marked, ringed while the focus is on them
    const std::vector<int> cats = SettingsCats();
    const int cx = x + 16, cw = 252, ch = 52;
    int cy = y + 96 + 12;
    for (const int cat : cats) {
        if (cat == kSetCatFirstLook && cat != cats.front()) {
            // (the menu's own look and sound, apart from the games and how they start)
            c.FillRect(cx + 12, cy + 4, cw - 24, 1, kColLine);
            cy += 12;
        }
        const bool shown = cat == settings_cat;
        if (shown && settings_on_cats && mode == Mode::Settings) {
            DrawFocusRing(c, cx, cy, cw, ch - 6, 10, time, kColSurfaceHi);
        } else if (shown) {
            c.FillRoundRect(cx, cy, cw, ch - 6, 10, kColSurface);
        }
        if (shown) {
            c.FillRoundRect(cx + 8, cy + 12, 4, ch - 30, 2, kColAccent);
        }
        font.Draw(c, cx + 24, CenterBaseline(cy, ch - 6, 19), kSetCatNames[cat], 19, shown ? kColAccent : kColText);
        cy += ch;
    }
    if (Labels()) {
        font.Draw(c, cx + 24, y + h - 22, "L / R: category", 15, kColTextDim);
    }
    c.FillRect(cx + cw + 14, y + 96 + 16, 1, h - 96 - 32, kColLine);

    // The rows of the category shown, on the right
    const int rx = cx + cw + 30, rw = x + w - 28 - rx;
    const int top = y + 96 + 16;
    const std::vector<Row> rows = SettingsPage();
    const int cursor = std::clamp(settings_cursor, 0, std::max(0, static_cast<int>(rows.size()) - 1));
    DrawRows(c, rx, top, rw, rows, mode == Mode::Settings && !settings_on_cats ? cursor : -1, kSettingsVisible);
    const int shown = std::min(kSettingsVisible, static_cast<int>(rows.size()));
    bool room = true;
    if (!rows.empty() && !settings_on_cats) {
        DrawHelp(c, rx + 6, top + shown * (kRowH + kRowGap) + 14, rw - 12, rows[cursor].help);
        room = WrapLines(font, rows[cursor].help, 16, rw - 12).size() <= 2;
    }
    if (const std::string host_line = FormatHostSummary(host); room && !host_line.empty()) {
        font.Draw(c, rx + 6, y + h - 38, font.Truncate(host_line, 15, rw - 12), 15, HostNeedsWarning(host) ? kColWarnText : kColTextDim);
    }
    if (room && !Exists(kGameNro)) {
        const std::string loader = std::string{"Missing "} + kGameNro;
        font.Draw(c, rx + 6, y + h - 16, font.TruncateFront(loader, 15, rw - 12), 15, kColError);
    }
    if (mode == Mode::Settings) {
        const char* from_hint = more ? "Games from" : nullptr;
        if (settings_on_cats || rows.empty()) {
            std::vector<std::pair<const char*, const char*>> hints{{"A", "Open"}, {"L R", "Category"}};
            if (from_hint) {
                hints.push_back({"Y", from_hint});
            }
            hints.push_back({"B", "Back"});
            DrawHints(c, hints);
            return;
        }
        const Row& row = rows[cursor];
        std::vector<std::pair<const char*, const char*>> hints;
        if (row.id >= kSetViewRow && row.id - kSetViewRow < static_cast<int>(views.size())) {
            DrawHints(c, {{"A", "Edit"}, {"< >", "Shows"}, {"Y", "Show now"}, {"X", "Delete"}, {"B", "Categories"}});
            return;
        }
        if (row.id >= kSetViewRow && row.arrows) {
            DrawHints(c, {{"A", "Open"}, {"< >", "Colour"}, {"X", "Delete"}, {"B", "Categories"}});
            return;
        }
        if (row.id == kSetShelf) {
            hints = {{"< >", "Change"}, {"A", "Manage"}};
        } else if (row.arrows) {
            hints = {{"< >", "Change"}};
        } else {
            const bool opens = row.id == kSetFolder || row.id == kSetTransfer || row.id == kSetDups || row.id == kSetFiles ||
                               row.id == kSetViews || row.id == kSetDump || row.id == kSetOverlayKeys || row.id == kSetLookEdit;
            hints = {{"A", opens ? "Open" : "Select"}};
        }
        if (from_hint) {
            hints.push_back({"Y", from_hint});
        }
        hints.push_back({"B", "Categories"});
        DrawHints(c, hints);
    }
}

void App::DrawPicker(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 760, x = (W - w) / 2, y = 60, h = 540;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 44, "Games folder", 24, kColText);
    const std::string here = picker_path.empty() ? "/" : picker_path;
    font.Draw(c, x + 28, y + 74, font.TruncateFront(here, 18, w - 56), 18, kColAccent);
    const std::string found = Count(static_cast<std::size_t>(picker_nups), "game", "games");
    font.Draw(c, x + w - 28 - font.Measure(found, 16), y + 44, found, 16, picker_nups ? kColText : kColTextDim);
    c.FillRect(x + 28, y + 90, w - 56, 1, kColLine);

    const int count = static_cast<int>(picker_folders.size());
    const int first = std::clamp(picker_cursor - kPickerRows / 2, 0, std::max(0, count - kPickerRows));
    const int row_h = 44;
    for (int k = 0; k < kPickerRows && first + k < count; ++k) {
        const int index = first + k;
        const int ry = y + 104 + k * (row_h + 6);
        if (index == picker_cursor) {
            DrawFocusRing(c, x + 28, ry, w - 56, row_h, 9, time, kColSurfaceHi);
        } else {
            c.FillRoundRect(x + 28, ry, w - 56, row_h, 9, kColSurface);
        }
        font.Draw(c, x + 50, CenterBaseline(ry, row_h, 18), font.Truncate(picker_folders[index], 18, w - 120), 18, kColText);
    }
    if (count == 0) {
        font.Draw(c, x + 34, y + 140, "No subfolders.", 18, kColTextDim);
    } else if (count > kPickerRows) {
        const std::string more = std::to_string(picker_cursor + 1) + " of " + std::to_string(count);
        font.Draw(c, x + w - 28 - font.Measure(more, 15), y + h - 18, more, 15, kColTextDim);
    }
    if (count > 0) {
        DrawHints(c, {{"A", "Open"}, {"X", "Use this folder"}, {"B", picker_path.empty() ? "Cancel" : "Up"}});
    } else {
        DrawHints(c, {{"X", "Use this folder"}, {"B", picker_path.empty() ? "Cancel" : "Up"}});
    }
}

void App::DrawTransfer(Canvas& c) {
    const Transfer::State state = Transfer::Look();
    const int W = c.Width();
    const int w = 1140, x = (W - w) / 2, y = 30, h = 600;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 28, y + 46, "Receive files from a computer", 26, kColText);
    const std::string version = std::string{kName} + " " + kVersion;
    font.Draw(c, x + w - 28 - font.Measure(version, 16), y + 44, version, 16, kColTextDim);
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);

    // Where to send: the one thing the person at the computer has to read off this screen.
    if (address.empty()) {
        font.Draw(c, x + 28, y + 118, "Not connected to a network", 30, kColError);
        font.Draw(c, x + 28, y + 150, "Connect to Wi-Fi in System Settings to display the console's IP address.", 17, kColTextDim);
    } else {
        font.Draw(c, x + 28, y + 92, "Send to", 16, kColTextDim);
        font.Draw(c, x + 28, y + 140, address, 44, kColAccent);
        const int after = x + 28 + font.Measure(address, 44) + 18;
        font.Draw(c, after, y + 140, "port " + std::to_string(Transfer::kPort), 20, kColTextDim);
    }

    // What is happening.
    std::string doing = !state.running ? "Stopped" : !state.listening ? "Opening port..." : address.empty() ? "Waiting for network..." : "Waiting for connection...";
    if (state.busy) {
        doing = state.current;
    } else if (state.connected && !address.empty()) {
        doing = "Connected";
    }
    font.Draw(c, x + 28, y + 196, font.TruncateFront(doing, 20, w - 56), 20, kColText);
    const int bar_x = x + 28, bar_y = y + 212, bar_w = w - 56, bar_h = 16;
    c.FillRoundRect(bar_x, bar_y, bar_w, bar_h, bar_h / 2, kColSurface);
    if (state.busy && state.total > 0) {
        const double part = std::min(1.0, static_cast<double>(state.done) / static_cast<double>(state.total));
        const int filled = std::max(bar_h, static_cast<int>(bar_w * part));
        c.FillRoundRect(bar_x, bar_y, filled, bar_h, bar_h / 2, kColAccent);
        const std::string amount = HumanSize(state.done) + " / " + HumanSize(state.total) + "   " + std::to_string(static_cast<int>(part * 100)) + "%";
        font.Draw(c, bar_x, bar_y + 42, amount, 17, kColText);
        const std::string pace = Megabytes(transfer_speed) + "/s";
        font.Draw(c, bar_x + bar_w - font.Measure(pace, 17), bar_y + 42, pace, 17, kColText);
    }

    const std::uint32_t session_files = state.files >= transfer_files_before ? state.files - transfer_files_before : state.files;
    const std::uint64_t session_bytes = state.bytes >= transfer_bytes_before ? state.bytes - transfer_bytes_before : state.bytes;
    const std::string session = "Received: " + Count(session_files, "file", "files") + " (" + HumanSize(session_bytes) + ")";
    font.Draw(c, x + 28, y + 292, session, 16, kColTextDim);
    std::string right_note;
    if (transfer_kbps > 0) {
        right_note = "Limit: " + CapText(transfer_kbps);
    } else if (state.busy && state.queue_size > 0 && state.queue_now * 2 >= state.queue_size) {
        right_note = "SD write buffer: " + std::to_string(state.queue_now) + "/" + std::to_string(state.queue_size);
    }
    if (!right_note.empty()) {
        font.Draw(c, x + w - 28 - font.Measure(right_note, 16), y + 292, right_note, 16, kColTextDim);
    }
    c.FillRect(x + 28, y + 306, w - 56, 1, kColLine);

    int ly = y + 334;
    for (const std::string& line : state.lines) {
        font.Draw(c, x + 28, ly, font.Truncate(line, 15, w - 56), 15, kColText);
        ly += 25;
    }
    DrawHints(c, {{"B", "Back"}});
}

void App::DrawLogViewer(Canvas& c) {
    const Game* game = Selected();
    if (!game) {
        return;
    }
    Dim(c);
    const int W = c.Width();
    const int w = 1140, x = (W - w) / 2, y = 30, h = 600;
    c.FillRoundRect(x, y, w, h, 16, kColBg);

    int tx = x + 28;
    if (log_is_crash) {
        DrawIcon(c, Icon::Warning, x + 42.0f, y + 36.0f, 24.0f, kColWarnText);
        tx += 34;
    }
    const char* title = log_is_crash ? "Crash report" : "Last log";
    font.Draw(c, tx, y + 46, title, 26, kColText);

    const std::string meta = game->title + " \xC2\xB7 " + (log_is_crash ? "crash.txt" : "log.txt") +
                             (log_preview.ok ? " \xC2\xB7 " + HumanSize(log_preview.file_size) : "");
    const int meta_room = w - (tx - x) - font.Measure(title, 26) - 56;
    if (meta_room > 120) {
        const std::string shown_meta = font.Truncate(meta, 15, meta_room);
        font.Draw(c, x + w - 28 - font.Measure(shown_meta, 15), y + 44, shown_meta, 15, kColTextDim);
    }
    c.FillRect(x + 28, y + 64, w - 56, 1, kColLine);

    const int pane_x = x + 24, pane_y = y + 76, pane_w = w - 48, pane_h = h - 118;
    c.FillRoundRect(pane_x, pane_y, pane_w, pane_h, 10, kColSurface);

    const int total = static_cast<int>(log_wrapped.size());
    if (!log_preview.ok) {
        font.Draw(c, pane_x + 20, pane_y + 42, log_preview.error, 17, kColError);
    } else if (log_preview.empty || total == 0) {
        font.Draw(c, pane_x + 20, pane_y + 42, "This file is empty.", 17, kColTextDim);
    } else {
        const int line_w = pane_w - 48;
        int ly = pane_y + 28;
        for (int k = 0; k < kLogVisible && log_scroll + k < total; ++k) {
            const std::string& line = log_wrapped[log_scroll + k];
            if (!line.empty()) {
                u32 col = kColText;
                if (line.rfind("--- ", 0) == 0) {
                    col = kColAccent;
                } else if (log_is_crash && (line.rfind("ended:", 0) == 0 || line.rfind("console's record:", 0) == 0)) {
                    col = kColWarnText;
                }
                font.Draw(c, pane_x + 16, ly, font.Truncate(line, 15, line_w), 15, col);
            }
            ly += 21;
        }
        if (total > kLogVisible) {
            const int track_h = pane_h - 24;
            const int thumb_h = std::max(24, track_h * kLogVisible / total);
            const int max_scroll = std::max(1, total - kLogVisible);
            const int thumb_y = pane_y + 12 + (track_h - thumb_h) * log_scroll / max_scroll;
            c.FillRoundRect(pane_x + pane_w - 12, pane_y + 12, 4, track_h, 2, kColBg);
            c.FillRoundRect(pane_x + pane_w - 12, thumb_y, 4, thumb_h, 2, kColTextDim);
        }
    }

    const std::string footer_left = log_card_path + (log_preview.truncated ? "   (header + last 120 lines)" : "");
    std::string footer_right;
    if (log_preview.ok && total > 0) {
        const int first_line = log_scroll + 1;
        const int last_line = std::min(total, log_scroll + kLogVisible);
        footer_right = "Lines " + std::to_string(first_line) + "-" + std::to_string(last_line) + " of " + std::to_string(total);
    }
    const int right_w = footer_right.empty() ? 0 : font.Measure(footer_right, 15) + 24;
    font.Draw(c, x + 28, y + h - 16, font.TruncateFront(footer_left, 15, w - 56 - right_w), 15, kColTextDim);
    if (!footer_right.empty()) {
        font.Draw(c, x + w - 28 - font.Measure(footer_right, 15), y + h - 16, footer_right, 15, kColTextDim);
    }

    std::vector<std::pair<const char*, const char*>> hints = {{"Up Down", "Scroll"}, {"L R", "Page"}};
    if (log_can_switch) {
        hints.push_back({"X", log_is_crash ? "Last log" : "Crash report"});
    }
    hints.push_back({"B", "Back"});
    DrawHints(c, hints);
}

void App::DrawAsk(Canvas& c) {
    Dim(c);
    const int W = c.Width(), H = c.Height();
    const int w = 680;
    const std::vector<std::string> lines = WrapLines(font, ask_text, 18, w - 64);
    const int h = 84 + static_cast<int>(lines.size()) * 25 + 76;
    const int x = (W - w) / 2, y = (H - h) / 2;
    c.FillRoundRect(x - 2, y - 2, w + 4, h + 4, 18, ask_warning ? kColWarnText : kColLine);
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    int tx = x + 32;
    if (ask_warning) {
        DrawIcon(c, Icon::Warning, x + 46.0f, y + 44.0f, 28.0f, kColWarnText);
        tx += 38;
    }
    font.Draw(c, tx, y + 54, font.Truncate(ask_title, 24, x + w - 32 - tx), 24, ask_warning ? kColWarnText : kColText);
    int ty = y + 94;
    for (const std::string& line : lines) {
        font.Draw(c, x + 32, ty, line, 18, kColText);
        ty += 25;
    }
    int total = PillWidth(font, "B", ask_no);
    if (!ask_yes.empty()) {
        total += PillWidth(font, "A", ask_yes) + 12;
    }
    if (!ask_x.empty()) {
        total += PillWidth(font, ask_x_is_y ? "Y" : "X", ask_x) + 12;
    }
    int px = x + (w - total) / 2;
    ask_hits.clear();
    const int py = y + h - 56;
    if (!ask_yes.empty()) {
        const int pw = DrawPill(c, font, px, py, "A", ask_yes, true);
        ask_hits.push_back({px, py - 6, px + pw, py + 46, 'a'});
        px += pw + 12;
    }
    if (!ask_x.empty()) {
        const int pw = DrawPill(c, font, px, py, ask_x_is_y ? "Y" : "X", ask_x, ask_yes.empty());
        ask_hits.push_back({px, py - 6, px + pw, py + 46, ask_x_is_y ? 'y' : 'x'});
        px += pw + 12;
    }
    const int bw = DrawPill(c, font, px, py, "B", ask_no, false);
    ask_hits.push_back({px, py - 6, px + bw, py + 46, 'b'});
}

void App::DrawUnpack(Canvas& c) {
    Dim(c);
    const int W = c.Width();
    const int w = 860, x = (W - w) / 2, y = 150, h = 330;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    DrawGameHead(c, x, y, w, unpacking, !dumping ? unpack_prepare ? "Preparing the 32-bit game" : unpack_prepare64 ? "Preparing for LayeredFS" : "Unpacking for LayeredFS" : dump_xci ? "Backing up game card" : "Backing up game card for LayeredFS");
    const Extract::Progress p = Extract::Look();
    const double part = p.total ? std::min(1.0, static_cast<double>(p.done) / static_cast<double>(p.total)) : 0.0;
    int ty = y + 96 + 46;
    font.Draw(c, x + 34, ty, font.Truncate(p.stage, 20, w - 68), 20, kColText);
    ty += 26;
    const int bx = x + 34, bw = w - 68;
    c.FillRoundRect(bx, ty, bw, 14, 7, kColRail);
    if (part > 0.0) {
        c.FillRoundRect(bx, ty, std::max(14, static_cast<int>(bw * part)), 14, 7, kColAccent);
    }
    ty += 44;
    const float seconds = time - unpack_since;
    std::string said = HumanSize(p.done) + " of " + HumanSize(p.total);
    if (seconds > 2.0f && p.done) {
        const double rate = static_cast<double>(p.done) / seconds;
        said += "   " + Megabytes(rate) + "/s";
        if (part > 0.02 && part < 1.0) {
            const int left = static_cast<int>(static_cast<double>(p.total - std::min(p.total, p.done)) / rate);
            said += "   about " + (left >= 60 ? std::to_string(left / 60) + " min" : std::to_string(left) + " s") + " left";
        }
    }
    font.Draw(c, x + 34, ty, said, 17, kColTextDim);
    ty += 30;
    font.Draw(c, x + 34, ty, font.TruncateFront(unpack_into + (dumping && dump_xci ? "" : "/"), 15, w - 68), 15, kColTextDim);
    DrawHints(c, {{"B", "Cancel"}});
}

void App::DrawBusy(Canvas& c) {
    Dim(c);
    const int size = 22;
    const std::string text = font.Truncate(busy, size, c.Width() - 200);
    const int w = font.Measure(text, size) + 80, h = 90;
    const int x = (c.Width() - w) / 2, y = (c.Height() - h) / 2;
    c.FillRoundRect(x, y, w, h, 16, kColBg);
    font.Draw(c, x + 40, CenterBaseline(y, h, size), text, size, kColText);
}

void App::DrawNotice(Canvas& c) {
    if (notice_left <= 0.0f || notice.empty()) {
        return;
    }
    const int size = 18;
    const std::string text = font.Truncate(notice, size, c.Width() - 160);
    const int w = font.Measure(text, size) + 44, h = 44;
    // Under the top line on the shelf; over the bar of buttons when a panel is up (which has the top).
    const int x = (c.Width() - w) / 2, y = mode == Mode::Shelf ? 66 : c.Height() - 22 - 30 - 22;
    c.FillRoundRect(x, y, w, h, h / 2, notice_error ? kColWarnBg : kColSurfaceHi);
    font.Draw(c, x + 22, CenterBaseline(y, h, size), text, size, notice_error ? kColWarnText : kColText);
}

bool App::SelectRow(std::string_view label) {
    const auto pick = [&](const std::vector<Row>& rows, int& cursor) {
        for (std::size_t k = 0; k < rows.size(); ++k) {
            if (rows[k].label == label) {
                cursor = static_cast<int>(k);
                return true;
            }
        }
        for (std::size_t k = 0; k < rows.size(); ++k) {
            if (rows[k].label.rfind(label, 0) == 0) {
                cursor = static_cast<int>(k);
                return true;
            }
        }
        return false;
    };
    switch (mode) {
    case Mode::Sheet: {
        // (in any category: that one shown)
        const int was_cat = sheet_cat;
        for (const Row& row : SheetRows()) {
            if (row.label == label || row.label.rfind(label, 0) == 0) {
                sheet_cat = row.cat;
                sheet_on_cats = false;
                if (pick(SheetPage(), sheet_cursor)) {
                    return true;
                }
            }
        }
        sheet_cat = was_cat;
        return false;
    }
    case Mode::Advanced:
        return pick(AdvancedRows(), advanced_cursor);
    case Mode::Nro:
        return pick(NroRows(), nro_cursor);
    case Mode::Saves:
        return pick(SaveRows(), saves_cursor);
    case Mode::Settings: {
        const int was_cat = settings_cat;
        for (const Row& row : SettingsRows()) {
            if (row.label == label || row.label.rfind(label, 0) == 0) {
                settings_cat = row.cat;
                settings_on_cats = false;
                if (pick(SettingsPage(), settings_cursor)) {
                    return true;
                }
            }
        }
        settings_cat = was_cat;
        return false;
    }
    case Mode::Styles: {
        for (std::size_t k = 0; k < styles.size(); ++k) {
            if (styles[k].name == label || styles[k].id == label) {
                styles_cursor = static_cast<int>(k);
                return true;
            }
        }
        return false;
    }
    case Mode::Views: {
        std::vector<Row> rows;
        for (const ViewDef& v : views) {
            rows.push_back({v.name});
        }
        rows.push_back({"New view"});
        if (!views.empty()) {
            for (const ViewDef::Folder& fo : views[view].folders) {
                rows.push_back({"Folder: " + fo.name});
            }
            rows.push_back({"New folder in " + views[view].name});
        }
        return pick(rows, views_cursor);
    }
    case Mode::ViewEdit: {
        std::vector<Row> rows = ViewEditRows();
        return pick(rows, view_edit_cursor);
    }
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------------------------
// Media: a style's movies (style.json's "media") in place of its games, and the player

namespace {
constexpr const char* kMovieResume = "/nx2-flow/cache/movies/resume.txt"; // (where each movie was left: its file's name=seconds)

std::string MovieClock(double seconds) {
    const long t = static_cast<long>(std::max(0.0, seconds));
    char buf[32];
    if (t >= 3600) {
        std::snprintf(buf, sizeof buf, "%ld:%02ld:%02ld", t / 3600, t / 60 % 60, t % 60);
    } else {
        std::snprintf(buf, sizeof buf, "%ld:%02ld", t / 60, t % 60);
    }
    return buf;
}

std::string ResumeKey(const std::string& path) {
    std::string key = path.substr(path.rfind('/') + 1);
    for (char& ch : key) {
        if (ch == '=' || ch == '\n' || ch == '\r') {
            ch = '_';
        }
    }
    return key;
}
} // namespace

bool App::MediaStyle() const {
    return !styles.empty() && styles[style].media.enabled;
}

void App::FillMovies() {
    if (!MediaStyle()) {
        return;
    }
    const StyleMedia& m = styles[style].media;
    const std::vector<std::string> paths = Media::List(m.folder, m.extensions);
    for (const std::string& p : paths) {
        Game g;
        g.form = Game::Form::Movie;
        g.path = p;
        g.file = p.substr(p.rfind('/') + 1);
        g.title = Media::Name(p);
        struct stat st {};
        if (stat(OnCard(p).c_str(), &st) == 0) {
            g.size = static_cast<std::uint64_t>(st.st_size);
        }
        if (const auto pic = movie_pics.find(p); pic != movie_pics.end()) {
            g.icon_tried = false; // (its icon made again from the picture already read: MovieArt)
        }
        games.push_back(std::move(g));
    }
    Media::Want(paths); // (their pictures, the ones not made yet, on a thread of their own)
}

void App::ShowMedia(bool on) {
    if (on && !MediaStyle()) {
        Notice("This style has no Media section");
        return;
    }
    if (on == media_on) {
        return;
    }
    const std::string was = Selected() ? Selected()->path : std::string{};
    (on ? media_keep : movie_keep) = was;
    media_on = on;
    open_group.clear();
    carry = -1;
    BuildView(on ? movie_keep : media_keep);
    if (on) {
        Notice(games.empty() ? "No movies in " + styles[style].media.folder + " (mp4 or mkv)"
                             : Count(games.size(), "movie", "movies"));
    }
}

void App::MovieArt(Game& game, int& budget) {
    if (game.icon_tried || game.form != Game::Form::Movie) {
        return;
    }
    auto pic = movie_pics.find(game.path);
    if (pic == movie_pics.end()) {
        // (not read yet: looked for now and then, while its thread makes it)
        float& looked = movie_looked[game.path];
        if (budget <= 0 || (looked != 0.0f && time - looked < 1.0f)) {
            return;
        }
        --budget;
        looked = time + 0.001f;
        Image img;
        if (!Media::Picture(game.path, img) || img.Empty()) {
            return;
        }
        pic = movie_pics.emplace(game.path, std::move(img)).first;
    }
    // its icon: the middle of its picture, square, at most 256 a side
    const Image& img = pic->second;
    const int side = std::min(img.w, img.h), size = std::min(side, 256);
    const int x0 = (img.w - side) / 2, y0 = (img.h - side) / 2;
    game.icon.resize(static_cast<std::size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        const int sy = y0 + y * side / size;
        for (int x = 0; x < size; ++x) {
            game.icon[static_cast<std::size_t>(y) * size + x] = img.px[static_cast<std::size_t>(sy) * img.w + x0 + x * side / size];
        }
    }
    game.icon_size = size;
    game.icon_tried = true;
}

Request App::OpenPlayer(Game& game) {
    double from = 0.0;
    const Settings resume = ReadSettings(kMovieResume);
    if (const auto it = resume.find(ResumeKey(game.path)); it != resume.end()) {
        from = std::atof(it->second.c_str());
    }
    Sound::Music(std::string{}, 0.0f, false); // (the style's music: quiet while a movie plays)
    std::string why;
    if (!Media::Open(game.path, from, why)) {
        Notice("Can't play " + game.title + ": " + why, true);
        ApplySound();
        return {};
    }
    mode = Mode::Player;
    notice_left = 0.0f; // (a note of the shelf's: not over the movie)
    movie_title = game.title;
    movie_path = game.path;
    movie_frame = {};
    movie_bar = 4.0f;
    movie_info = false;
    movie_touch = false;
    movie_jump_left = 0.0f;
    movie_note = from > 1.0 ? "Resumed at " + MovieClock(from) + " (Y: from the start)" : std::string{};
    movie_note_left = movie_note.empty() ? 0.0f : 5.0f;
    return {};
}

void App::ClosePlayer(bool ended) {
    const Media::State s = Media::Look();
    // (where it was left, to go on from there next time; not when it ended, nor near its start or its end)
    Settings resume = ReadSettings(kMovieResume);
    const std::string key = ResumeKey(movie_path);
    const bool keep = !ended && s.position > 30.0 && (s.duration <= 0.0 || s.position < s.duration - 60.0);
    if (keep || resume.count(key)) {
        if (keep) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.1f", s.position);
            resume[key] = buf;
        } else {
            resume.erase(key);
        }
        MakeFolders("/nx2-flow/cache/movies");
        WriteSettings(kMovieResume, resume);
    }
    Media::Close();
    movie_frame = {};
    mode = Mode::Shelf;
    ApplySound();
}

void App::UpdatePlayer(const Input& in) {
    const Media::State s = Media::Look();
    movie_bar = std::max(0.0f, movie_bar - last_dt);
    movie_note_left = std::max(0.0f, movie_note_left - last_dt);
    movie_jump_left = std::max(0.0f, movie_jump_left - last_dt);
    if (!s.open || s.ended || in.b || in.right_click) {
        if (!s.error.empty()) {
            Notice("Playback stopped: " + s.error, true);
        }
        ClosePlayer(s.ended);
        return;
    }
    const auto jump = [&](double by) {
        Media::Seek(s.position + by);
        movie_jump = by;
        movie_jump_left = 1.2f;
        movie_bar = 4.0f;
    };
    if (in.a || in.plus) {
        Media::Pause(!s.paused);
    }
    if (in.left || in.right) {
        jump(in.right ? 10.0 : -10.0);
    }
    if (in.up || in.down) {
        jump(in.up ? 60.0 : -60.0);
    }
    if (in.l || in.r || in.zl || in.zr) {
        jump(in.r || in.zr ? 300.0 : -300.0);
    }
    if (in.y) {
        Media::Seek(0.0);
        movie_note_left = 0.0f;
        movie_bar = 4.0f;
    }
    if (in.x || in.minus) {
        movie_info = !movie_info;
    }
    if (in.a || in.plus || in.x || in.minus || in.wheel) {
        movie_bar = 4.0f;
    }
    if (in.wheel) {
        jump(in.wheel > 0 ? 10.0 : -10.0);
    }
    // a tap (or a click): on the controls, what they do; elsewhere, the controls shown or hidden
    bool tapped = false;
    int tx = 0, ty = 0;
    if (in.touch) {
        movie_touch = true;
        movie_tx = in.tx, movie_ty = in.ty;
    } else if (movie_touch) {
        movie_touch = false;
        tapped = true;
        tx = movie_tx, ty = movie_ty;
    }
    if (in.click) {
        tapped = true;
        tx = pointer_x, ty = pointer_y;
    }
    if (!tapped) {
        return;
    }
    if (movie_bar <= 0.0f && !s.paused) {
        movie_bar = 4.0f;
        return;
    }
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (tx < it->x0 || tx > it->x1 || ty < it->y0 || ty > it->y1) {
            continue;
        }
        movie_bar = 4.0f;
        if (it->action == "movie_seek" && s.duration > 0.0) {
            Media::Seek(s.duration * std::clamp((tx - it->x0) / std::max(1.0f, it->x1 - it->x0), 0.0f, 1.0f));
        } else if (it->action == "movie_play") {
            Media::Pause(!s.paused);
        } else if (it->action == "movie_back") {
            jump(-10.0);
        } else if (it->action == "movie_ahead") {
            jump(10.0);
        } else if (it->action == "movie_close") {
            ClosePlayer(false);
        }
        return;
    }
    movie_bar = 0.0f; // (beside the controls: they go)
}

void App::DrawPlayer(Canvas& c) {
    const int W = c.Width(), H = c.Height();
    const Media::State s = Media::Look();
    Media::Frame(movie_frame);
    FillGradientV(c, 0, 0, W, H, 0xFF000000u, 0xFF000000u);
    if (!movie_frame.Empty()) {
        DrawFitted(c, movie_frame, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(H), 1.0f, false);
    } else {
        const char* wait = "Loading...";
        font.Draw(c, (W - font.Measure(wait, 24)) / 2, H / 2 + 8, wait, 24, 0xFFB0B0B0u);
    }
    const u32 white = 0xFFFFFFFFu, dim = 0xFFC8CCD2u;
    if (movie_jump_left > 0.0f) {
        // (the jump just made, large, on its side)
        const std::string said = std::string{movie_jump > 0 ? "+" : "-"} + MovieClock(std::abs(movie_jump));
        const int x = movie_jump > 0 ? W * 3 / 4 : W / 4;
        const u8 a = static_cast<u8>(std::min(1.0f, movie_jump_left / 0.3f) * 255);
        c.FillRoundRect(x - 80, H / 2 - 40, 160, 64, 32, WithAlpha(0x000000u, static_cast<u8>(a * 0x90 / 255)));
        font.Draw(c, x - font.Measure(said, 30) / 2, H / 2 + 3, said, 30, WithAlpha(white, a));
    }
    if (s.paused && movie_bar <= 0.0f) {
        movie_bar = 0.01f; // (paused: the controls stay)
    }
    const bool shown = movie_bar > 0.0f || s.paused;
    if (!shown) {
        return;
    }
    const float fade = s.paused ? 1.0f : std::min(1.0f, movie_bar / 0.4f);
    const auto A = [&](u32 col) { return WithAlpha(col, static_cast<u8>(((col >> 24) & 0xFF) * fade)); };
    // the top: its name, and what it is
    ShadeV(c, 0, 0, W, 120, A(0xB8000000u), 0x00000000u);
    font.Draw(c, 48, 56, font.Truncate(movie_title, 28, W - 220), 28, A(white));
    if (movie_info && !s.about.empty()) {
        font.Draw(c, 48, 86, s.about + (s.sound ? std::string{} : std::string{"  (no sound)"}), 16, A(dim));
    } else if (movie_note_left > 0.0f) {
        font.Draw(c, 48, 86, movie_note, 16, A(dim));
    }
    {
        const float bx = W - 60.0f, by = 46.0f;
        FillDisc(c, bx, by, 24, A(0x40FFFFFFu));
        DrawIcon(c, Icon::Back, bx, by, 24, A(white));
        hits.push_back({bx - 28, by - 28, bx + 28, by + 28, -1, -1, "movie_close"});
    }
    // the bottom: where it is, its length, and the buttons
    ShadeV(c, 0, H - 190, W, 190, 0x00000000u, A(0xD0000000u));
    const int x0 = 64, x1 = W - 64, line_y = H - 122;
    if (s.duration > 0.0) {
        const float t = static_cast<float>(std::clamp(s.position / s.duration, 0.0, 1.0));
        const int done = static_cast<int>((x1 - x0) * t);
        c.FillRoundRect(x0, line_y - 3, x1 - x0, 6, 3, A(0x50FFFFFFu));
        if (done > 0) {
            c.FillRoundRect(x0, line_y - 3, std::max(6, done), 6, 3, A(white));
        }
        FillDisc(c, static_cast<float>(x0 + done), static_cast<float>(line_y), 9, A(white));
        hits.push_back({static_cast<float>(x0), static_cast<float>(line_y - 18), static_cast<float>(x1), static_cast<float>(line_y + 18), -1, -1,
                        "movie_seek"});
        const std::string length = MovieClock(s.duration);
        font.Draw(c, x1 - font.Measure(length, 18), line_y + 32, length, 18, A(dim));
    }
    font.Draw(c, x0, line_y + 32, MovieClock(s.position), 18, A(white));
    const float row_y = static_cast<float>(H - 58);
    const struct {
        float dx;
        const char* action;
        float r;
    } kButtons[] = {{-110.0f, "movie_back", 26.0f}, {0.0f, "movie_play", 34.0f}, {110.0f, "movie_ahead", 26.0f}};
    for (const auto& b : kButtons) {
        const float bx = W / 2.0f + b.dx;
        FillDisc(c, bx, row_y, b.r, A(b.dx == 0.0f ? 0xE6FFFFFFu : 0x40FFFFFFu));
        hits.push_back({bx - b.r - 6, row_y - b.r - 6, bx + b.r + 6, row_y + b.r + 6, -1, -1, b.action});
        if (b.dx == 0.0f) {
            if (s.paused) {
                DrawIcon(c, Icon::Play, bx + 3, row_y, 30, A(0xFF15171Cu));
            } else {
                c.FillRoundRect(static_cast<int>(bx - 11), static_cast<int>(row_y - 13), 8, 26, 2, A(0xFF15171Cu));
                c.FillRoundRect(static_cast<int>(bx + 3), static_cast<int>(row_y - 13), 8, 26, 2, A(0xFF15171Cu));
            }
        } else {
            DrawIcon(c, b.dx < 0 ? Icon::Left : Icon::Right, bx, row_y - 5, 18, A(white));
            font.Draw(c, static_cast<int>(bx) - font.Measure("10", 13) / 2, static_cast<int>(row_y + 17), "10", 13, A(white));
        }
    }
    if (Labels()) {
        const char* keys = "A Pause   Left Right 10 s   Up Down 1 min   L R 5 min   X Info   B Back";
        font.Draw(c, x1 - font.Measure(keys, 14), H - 20, keys, 14, A(0xFF9AA0ACu));
    }
}

} // namespace Flow
