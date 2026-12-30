// SPDX-License-Identifier: GPL-2.0-or-later

// The menu itself: the shelf of games, a game's options and its slots of saved data, the menu's
// settings, and the screen that brings files to the card from a computer. It draws on a plain canvas and is told what was pressed, so the same
// code runs on the console and renders the previews on a PC.

#pragma once

#include <array>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "banner.h"
#include "covers.h"
#include "diagnostics.h"
#include "extract.h"
#include "library.h"
#include "modern_theme.h"
#include "nup_health.h"
#include "parts.h"
#include "platform.h"
#include "plugins.h"
#include "style.h"

namespace Flow {

inline constexpr const char* kVersion = "0.9.2";

/// What was pressed since the last frame (a direction held repeats: the caller sees to it).
struct Input {
    bool a{}, b{}, x{}, y{};
    bool l{}, r{}, zl{}, zr{};
    bool plus{}, minus{};
    bool hold_a{}; // A is held down (not only pressed this frame)
    bool lstick{}, rstick{}; // a stick pressed in: the next style (L and R: the views)
    // (a Joy-Con 2 slid on a table as a mouse: where it points, its clicks and its wheel, this frame)
    bool pointer{};          // in use now
    int px{}, py{};
    bool click{}, right_click{};
    int wheel{};             // up positive
    // (the touch screen: a finger on it, where)
    bool touch{};
    int tx{}, ty{};
    bool up{}, down{}, left{}, right{};
    // (the right stick's position, -1 to 1, up positive; 0 inside its dead zone. Where the menu turns a case with it
    // (TurnsByStick), its directions don't move the cursor)
    float rsx{}, rsy{};
};

/// What the menu asks of its caller after a frame.
struct Request {
    enum class Kind { None, Exit, Launch, Homebrew } kind{Kind::None};  // (Homebrew: nup is the NRO to start)
    std::string nup;  // Launch: the container, as a path of the card (Game::path: of one in parts, the first part or their folder).
    std::string room; // Launch: game.cfg's "room" (MB), which the loader is told as an argument; empty when unset.
    // Launch, a game on a USB drive or a PC: nup is "usb:/<folder>" or "net:/<folder>" (not a path of the card), and these
    // are more arguments for the loader, each in quotes: its folder on the card, the PC, the drive's read form.
    std::string args;
    bool plugin{}; // Homebrew: a plugin's program, which knows nothing of this menu: the stand-in brings it back here after
};

class App {
public:
    /// The settings and the font, before the renderer is chosen (it is one of them); Start does the rest.
    void PreStart();
    void Start();
    /// A screen of what a long piece of work is doing: its title, the last line it said, how many files so far.
    void DrawProgress(SwitchFrontend::Ui::Canvas& c, const std::string& title, const std::string& line, int files, float seconds);
    void DrawProgressModern(const std::string& title, const std::string& line, int files, float seconds);
    /// Settings > Progress screens (on by default).
    bool ProgressScreens() const { return progress_screens; }
    Request Update(const Input& in, float dt);
    Request UpdateInner(const Input& in, float dt);
    void Draw(SwitchFrontend::Ui::Canvas& c);
    /// Renders the active screen via the modern Rust GLES2 UI (`renderer=modern`), falling back to `fallback_canvas` for video/style previews.
    void DrawModern(SwitchFrontend::Ui::Canvas& fallback_canvas);
    /// The settings as they stand, written if they changed (the caller is about to leave).
    void Finish();
    /// Seconds the caller should rest after showing a frame. Not zero while a file is moving:
    /// drawing takes the processor from the threads that move it.
    float FramePause() const;
    /// menu.cfg's "renderer": "modern" (default on Switch 2), "auto", "gpu" or "software".
    std::string RendererSetting() const { return renderer; }
    /// What draws the menu now: the modern Rust GPU UI, classic GPU, or software (`why_not`: why the GPU isn't used).
    void SetRenderer(bool on_gpu, const std::string& why_not, bool on_modern = false);
    void SetFrameRate(float fps) { frame_rate = fps; }
    /// This menu's own path (`sdmc:/...nro`), as the homebrew loader gave it: a plugin's {menu}.
    void SetSelf(const std::string& path) { self_nro = path; }
    /// What the Joy-Con mouse is doing (main_switch.cpp), shown under the frame rate when that is shown.
    void SetPointerNote(const char* note) { pointer_note = note ? note : ""; }
    /// The right stick turns the game brought forward, by hand: its directions are not the cursor's then.
    bool TurnsByStick() const { return mode == Mode::Zoom && !zoom_out; }
    /// For the PC's previews: for each game's place as it was last drawn, a point of it that nothing drawn over it covers, and
    /// its game (-1: an empty place); and the game selected now.
    std::vector<std::array<int, 3>> PointerTargets() const;
    int SelectedGame() const { return selected; }
    /// For the PC's previews: the game drawn under the pointer now, on top (-1: none, or a button).
    int GameUnderPointer() const;
    /// A button's work, as if it were chosen on the shelf (the PC's previews).
    Request Act(const std::string& action) { return DoAction(action); }
    /// The styles' layout.js even where the menu's own drawing of a built-in one would do (software): for the PC's previews.
    void ForceScriptLayouts(bool on) { force_scripts = on; }
    /// A style by its id, at once (the PC's previews).
    void UseStyleNamed(const std::string& id) {
        for (std::size_t k = 0; k < styles.size(); ++k) {
            if (styles[k].id == id) {
                UseStyle(static_cast<int>(k));
            }
        }
    }
    /// The folder opened in a view (the homebrew view's card folder; the PC's previews).
    const std::string& OpenFolder() const { return open_group; }
    /// The rows of the list screen drawn last, for a click: each one's middle and index (the PC's previews).
    std::vector<std::array<int, 3>> RowTargets() const {
        std::vector<std::array<int, 3>> out;
        for (const RowHit& r : row_hits) {
            out.push_back({(r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2, r.index});
        }
        return out;
    }
    /// The cursor of the list screen drawn last (-1: none).
    int RowCursor() const { return row_hits.empty() ? -1 : row_hits.front().cursor; }
    /// The id of the style in use (the PC's previews).
    std::string StyleInUse() const { return styles.empty() ? std::string{} : styles[static_cast<std::size_t>(style)].id; }
    /// Focuses the first row matching `label` (exact or prefix) in the active list screen (the PC's previews).
    bool SelectRow(std::string_view label);
    /// Settings > USB drive and PC: which of them may be read games from. `welcome`: asked as the menu first starts (a
    /// version that hadn't asked yet), with a Continue.
    void OpenSources(bool welcome);

private:
    enum class Mode { Shelf, Sheet, Advanced, Saves, Settings, Picker, Transfer, LogViewer, Health, Unpack, PickGame, Dups, Styles, Views,
                      Place, PickFolder, Files, Cutting, Zoom, OverlayKeys, ComboButtons, Launch, Sources, Player, Backups,
                      ViewEdit, Layouts, StyleLook, Nro };
    /// A question put to the user over whatever is on screen, and what a yes does (and X, when it has a third answer).
    enum class Ask { None, OpenAdvanced, DeleteSlot, MakeSlot, LeaveTransfer, LaunchWarning, Unpack, SmallSave, StopUnpack, Told, CardOut,
                     Enlarge, UseLoaderSaves, DeleteDups, DeleteMarked, DeleteMarkedSure, Bits, BitsSure, Services, Dump, Exit, ProgressOff, LeftGame,
                     DeleteFile, DeleteFileSure, Cut, Join, UsbSpeed, OverlaySure,
                     RestoreBackup, DeleteBackup, RestoreAside, NoCompat, StandInOn, StandInOff, DeleteNro, UngroupFolder,
                     HostSure, OldSaves, UseLayeredSaves, StuckFix, StuckSure };

    struct Row {
        std::string label;
        std::string value;
        std::string help;
        bool arrows{}; // Left and right change it.
        bool check{};  // Marked as the one in use.
        bool primary{}; // The action of its screen: a button in the accent colour, its label in the middle.
        int id{-1};    // Which row it is (a game's options: SheetRow), where some are left out.
        int cat{};     // (a game's options: the category it is listed under, SheetCat)
    };

    void LoadSettings();
    void SaveSettings();
    void Rescan();
    void Notice(std::string text, bool error = false);
    Game* Selected();

    Request UpdateShelf(const Input& in);
    Request UpdateSheet(const Input& in);
    /// The game started from its options (+, or the Start page's button).
    Request SheetStart();
    void UpdateAdvanced(const Input& in);
    void UpdateSaves(const Input& in);
    // The backups of the slot in use: list, make one, restore one, delete one.
    void OpenBackups();
    void UpdateBackups(const Input& in);
    void LookAtBackups();
    void UpdateSettings(const Input& in);
    void UpdatePicker(const Input& in);
    void UpdateOverlayKeys(const Input& in);
    void UpdateComboButtons(const Input& in);
    void UpdateTransfer(const Input& in, float dt);
    void UpdateLogViewer(const Input& in);
    void UpdateHealth(const Input& in);
    Request UpdateAsk(const Input& in);

    Request BuildLaunchRequest(const Game& game) const;
    void BeginHealthCheck();
    void FinishHealthCheck();

    // Starting a game through kaiHEN's LayeredFS, and unpacking one for it.
    /// Whether the game is to start through LayeredFS (its settings, else the menu's; a game folder and an NSP always are).
    bool StartsLayered(const Game& game) const;
    bool DefaultLayered(const Game& game) const;
    bool CompatReady(const Game& game);
    std::vector<Row> NameAndCoverRows(const Game& game); // (a game's options: its name, its cover)
    void GivenNames(std::vector<Game>& list);                 // (the names the user gave games, over their own)
    bool GiveName(const Game& game, const std::string& name); // (empty, or its own: its own name back)
    /// A press of A on the shelf: the game started, or what it needs first asked.
    Request StartGame(Game& game);
    Platform::LayeredStart LayeredFor(const Game& game) const;
    void DoLayeredStart();
    void AskUnpack(const Game& game);
    void BeginUnpack();
    void UpdateUnpack(const Input& in);
    void FinishUnpack(const Extract::Progress& p);
    void BeginDump(bool layered);
    struct AskHit {
        int x0, y0, x1, y1;
        char key; // 'a', 'x' or 'b'
    };
    mutable std::vector<AskHit> ask_hits; // (a question's buttons, where they were drawn)
    bool AnswerAt(int x, int y, Input& as);
    int style_slow{}; // (frames in a row whose layout() ran out of time)
    // (what was just pressed, by touch, the pointer or A on a button: a ring that fades, and an effect)
    float press_x0{}, press_y0{}, press_x1{}, press_y1{}, press_at{-10.0f};
    bool press_sounded{};
    bool touch_carry{};   // (a game picked up by a finger held on it, in an arranged style)
    float touch_edge{};   // (how long the finger carrying it has been at a side of the screen)
    void Pressed(float x0, float y0, float x1, float y1);
    void DrawPressed(SwitchFrontend::Ui::Canvas& c);
    // Sounds: the menu's levels (0 off, 1 low, 2 medium, 3 high), and what the screen was at the start of an Update, to tell
    // which effect its change calls for
    int sound_level{2}, music_level{2};
    std::string music_for;  // (the game whose own music plays, in a style that has each game's)
    float music_wait{};
    std::string sound_why;
    int update_depth{};
    struct SoundState {
        int mode{}, ask{}, style{}, view{}, carry{}, selected{}, slot{}, page{};
        std::string group, focus;
        bool focus_on{};
        long cursors{};
    };
    SoundState SoundNow() const;
    void SoundsFor(const SoundState& before, const Input& in);
    void ApplySound();
    bool dumping{};      // What Mode::Unpack shows is the game card's backup.
    bool dump_xci{};     // ...into an XCI file (else a game folder).
    void DrawUnpack(SwitchFrontend::Ui::Canvas& c);
    void LookAtDonors();
    void UpdatePickGame(const Input& in);
    // A game an earlier start left in a title's place with no record: asked about, put back into its folder or a chosen one.
    void AskLeftGame(const std::string& said);
    void OpenPickFolder();
    void UpdatePickFolder(const Input& in);
    void DrawPickFolder(SwitchFrontend::Ui::Canvas& c);
    void PutLeftBackTo(const std::string& card_path);
    void DrawPickGame(SwitchFrontend::Ui::Canvas& c);
    /// A game's slots of saved data as its start has them: the game loader's (save/, saves/<slot>/), or LayeredFS's
    /// (lfs-save/, lfs-saves/<slot>/, a folder for each user in each).
    std::string SlotDir(const Game& game, const std::string& slot) const;
    std::vector<std::string> SlotNames(const Game& game) const;
    void UseLoaderSaves();
    // The duplicates screen (the settings): the files of games that are unpacked already, to mark and delete.
    void OpenDups();
    void UpdateDups(const Input& in);
    void DrawDups(SwitchFrontend::Ui::Canvas& c);
    void DeleteMarked();
    // The extraction screen (the settings, or a button's "extraction"): the NUP, NSP and game card files on the card, each
    // unpacked, cut in parts or joined, or deleted; and a work of cutting or joining (Mode::Cutting).
    struct FileRow {
        Game game;
        std::string folder; // (the game folder it was unpacked into already; empty when it isn't)
    };
    std::vector<FileRow> files_list;
    int files_cursor{};
    bool files_return{};  // (an unpacking begun there goes back there)
    bool unpack_keep{};   // (menu.cfg's "unpack_keep": a file is kept once it is unpacked)
    bool romfs_parts{};   // (menu.cfg's "romfs_parts=always": a game folder's romfs.bin always in parts, not only on FAT32)
    int card_kind{-1};    // (Parts::CardKind, asked when the screen is first opened)
    Game cutting;         // (the file being cut or joined)
    Mode files_back{Mode::Settings}; // (where B goes from the screen)
    float cut_since{};
    void OpenFiles();
    void UpdateFiles(const Input& in);
    void DrawFiles(SwitchFrontend::Ui::Canvas& c);
    void BeginCut(bool join);
    void ResumeCut();
    /// The card's kind and size, as far as it is known, written to /nx2-flow/cache/card.txt (for the companion, by FTP) and told
    /// by the receiver's PING. `ask`: found out (a file of 4 GB tried) if card.txt doesn't say it of a card of this size.
    void NoteCard(bool ask);
    void UpdateCutting(const Input& in);
    void FinishCutting(const Parts::Progress& p);
    void DrawCutting(SwitchFrontend::Ui::Canvas& c);

    /// A game's options, on a category (SheetCat); `on_start`: the focus on its Start button.
    void OpenSheet(int cat = 0, bool on_start = false);
    /// The rows of the category shown, of all SheetRows().
    std::vector<Row> SheetPage();
    /// The categories that have rows, in their order (SheetCat).
    std::vector<int> SheetCats();
    void StepSheetCat(int dir);
    /// The game's patch folders (its own exefs_patches/, and kaiHEN's for a start through LayeredFS), read again.
    void LookAtPatches();
    /// A patch folder turned on (the others of its group off) or off.
    void SwitchPatch(bool kaihen, int index);
    void OpenLogViewer(bool crash);
    void OpenPicker();
    void OpenOverlayKeys();
    std::vector<Row> OverlayKeysRows() const;
    void PickerLook();
    void OpenTransfer();
    void LeaveTransfer();
    void PutQuestion(Ask what, std::string title, std::string text, std::string yes, std::string no, bool warning = false);

    std::vector<Row> SheetRows();
    std::vector<Row> AdvancedRows();
    std::vector<Row> SaveRows();
    std::vector<Row> SettingsRows(); // (every category's; a row's id: SettingRow, or kSetSourceRow + SourceRow)
    std::vector<Row> SettingsPage(); // (the category shown)
    std::vector<int> SettingsCats();
    void StepSettingsCat(int dir);
    void OpenSettings();
    void ChangeSheet(int row, int dir, bool press);
    void ChangeAdvanced(int row, int dir);
    void ChangeSetting(int row, int dir, bool press);
    bool WriteGameCfg();

    // Slots of saved data.
    void LookAtSlots();
    // The saves a game has from its starts through LayeredFS: a folder for each user in the slot of that name.
    struct LayeredSave {
        std::string id, name; // (the user's folder there, and the name they have on the console)
        std::int64_t when{};  // (its newest file's time)
    };
    /// The newest first. Empty when there are none.
    std::vector<LayeredSave> LayeredSaves(const Game& game, const std::string& slot) const;
    /// One user's put in the game loader's slot of that name (the loader keeps one save for all).
    bool TakeLayeredSave(const Game& game, const std::string& slot, const LayeredSave& from, std::string& error);
    /// Asks what has to be asked before a start with the game loader. True: a question is on screen, and its answer starts the game.
    bool AskBeforeLoader(const Game& game);
    std::string host_answered, saves_answered; // (the game each question was answered for)
    std::vector<LayeredSave> layered_saves;    // (the selected game's, when it starts with the game loader: read with its slots)
    LayeredSave taking;                        // (the one a question is about)
    std::string SlotInUse() const;
    std::string NextSlotName() const;
    void BeginNewSlot(bool copy);
    void MakeSlot(const std::string& name, bool copy);
    void FinishCopy();
    // The console's saved data of the game's title, copied into a new slot.
    void BeginConsoleCopy();
    void StartConsoleCopy(const std::string& name);
    void FinishConsoleCopy();

    void DrawShelfScreen(SwitchFrontend::Ui::Canvas& c);
    void DrawBackdrop(SwitchFrontend::Ui::Canvas& c);
    void DrawGameHead(SwitchFrontend::Ui::Canvas& c, int x, int y, int w, const Game& game, const char* section);
    void DrawSheet(SwitchFrontend::Ui::Canvas& c);
    void DrawAdvanced(SwitchFrontend::Ui::Canvas& c);
    void DrawSaves(SwitchFrontend::Ui::Canvas& c);
    void DrawBackups(SwitchFrontend::Ui::Canvas& c);
    void DrawSettings(SwitchFrontend::Ui::Canvas& c);
    void DrawPicker(SwitchFrontend::Ui::Canvas& c);
    void DrawOverlayKeys(SwitchFrontend::Ui::Canvas& c);
    void DrawComboButtons(SwitchFrontend::Ui::Canvas& c);
    void DrawTransfer(SwitchFrontend::Ui::Canvas& c);
    void DrawLogViewer(SwitchFrontend::Ui::Canvas& c);
    void DrawHealth(SwitchFrontend::Ui::Canvas& c);
    void DrawAsk(SwitchFrontend::Ui::Canvas& c);
    void DrawBusy(SwitchFrontend::Ui::Canvas& c);
    /// `visible`: how many rows fit; more than that scroll, the focused one kept in sight.
    // (hit_cursor, hit_offset: for a click on a row, a list drawn in two parts, as a page and its button: the cursor of the whole,
    // and where this part starts in it; by default the cursor drawn, from 0)
    void DrawRows(SwitchFrontend::Ui::Canvas& c, int x, int y, int w, const std::vector<Row>& rows, int cursor, int visible = 0,
                  int hit_cursor = -2, int hit_offset = 0);
    int HelpHeight(const std::string& text, int w);
    void DrawHelp(SwitchFrontend::Ui::Canvas& c, int x, int y, int w, const std::string& text);
    /// `primary`: which of them is the action to use, drawn in the accent colour (-1: none).
    void DrawHints(SwitchFrontend::Ui::Canvas& c, const std::vector<std::pair<const char*, const char*>>& hints, int primary = -1);
    void DrawNotice(SwitchFrontend::Ui::Canvas& c);
    const SwitchFrontend::Ui::Image* MadeCover(Game& game);

    SwitchFrontend::Ui::Font font;
    Mode mode{Mode::Shelf};
    std::vector<Game> games;
    // A front made here for a game that has no cover (or when covers are hidden): its icon and
    // its name on a case's shape, by the container's path.
    std::unordered_map<std::string, SwitchFrontend::Ui::Image> made;
    // (a moving icon's case: what is under its icon, to draw the icon's next frame over)
    std::unordered_map<std::string, std::vector<SwitchFrontend::Ui::u32>> made_under;
    float time{};
    float anim_time{-1};
    int anim_budget{};
    /// A moving icon brought to the frame the time says (and its case's picture with it), when this frame has room for it.
    void StepIcon(Game& game);

    // The settings (menu.cfg).
    std::string renderer{"auto"};
    std::string self_nro;
    bool gpu_now{};
    bool modern_now{};
    // 0 = Grid (6x2), 1 = Compact (8x3), 2 = Docket, 3 = Cover Flow, 4 = List Detail
    int modern_layout{0};
    static constexpr int kModernLayoutCount = 5;
    static const char* ModernLayoutName(int mode);
    void StepModernLayout(int dir);
    std::vector<ModernTheme> modern_themes;
    int modern_theme{0};
    std::string modern_theme_id{"default"};
    void LoadAllModernThemes();
    const ModernTheme& CurModernTheme() const;
    void UseModernTheme(int idx, bool apply_default_layout = false);
    void StepModernTheme(int dir);
    int modern_studio_tab{1}; // 0 = Layouts, 1 = Themes
    Mode modern_studio_back{Mode::Settings};
    void OpenAppearance(int tab, Mode back);
    int modern_dock_focus{-1};
    int ModernCols() const { return 6; }
    int ModernRows() const { return modern_layout == 1 ? 4 : 3; }
    std::string gpu_why_not;
    bool show_fps{};
    bool show_labels{true}; // (Settings: the pad's buttons named on the menu's)
    bool progress_screens{true}; // (Settings: what a put back or a start is doing, on screen while it works)
    // (Settings > Overlay buttons, menu.cfg overlay_keys: the button combinations that open the game loader's overlay menu, each
    // with how long it is held first, 0 to 10 seconds; docs/layout.md)
    struct OverlayCombo {
        std::uint32_t buttons{};
        int wait{};
    };
    std::vector<OverlayCombo> overlay_combos;
    int keys_cursor{};
    int combo_editing{-1};  // (which one the buttons screen changes: overlay_combos.size() for a new one)
    int combo_cursor{};
    std::uint32_t combo_draft{};
    bool pre_started{};
    std::string KeyFor(const std::string& action);
    bool Labels();
    bool force_scripts{};
    bool endless{true}; // menu.cfg's "endless": the shelf goes round
    int lap{};          // (an endless shelf: how many times it went round, either way; position is then past the games' own places)
    bool ShelfLoops() const;
    float frame_rate{};
    std::string pointer_note;
    std::string games_folder{kDefaultGames};
    // menu.cfg's "source": the games listed are the card's (games_folder) or a USB drive's, never both (as WiiFlow's). The
    // drive's are game folders (exefs/ and romfs.bin), each with a small folder on the card (kUsbGames); usb_why: why the
    // drive couldn't be read, the last time it was looked at.
    bool source_usb{};
    // (or a PC's, on the local network: listed and started as a USB drive's are. pc_host: menu.cfg's "pc_host", the PC's
    // address, empty to have it found; pc_found: the PC whose games are listed, "address:port"; pc_wifi: the console reaches
    // it by Wi-Fi, with pc_bars of signal)
    bool source_pc{};
    std::string pc_host, pc_found;
    bool pc_wifi{};
    unsigned pc_bars{};
    int Source() const { return source_pc ? 2 : source_usb ? 1 : 0; }
    bool AskPcSpeed(const Game& game);
    std::string usb_why;
    float usb_watch{}; // (seconds to the next look for a drive put in or taken out)
    // The drive is read on a thread of its own (app.cpp, ScanUsbDrive), so the menu keeps drawing: usb_found is what it found
    // the last time and usb_speed what it measured; usb_scanning while it runs (the menu's own thread then leaves the drive
    // alone), usb_stale when it is to be read once more as it ends.
    std::vector<UsbFound> usb_found;
    std::vector<Game> usb_files; // (the NUP, NSP and XCI files there)
    Platform::UsbSpeed usb_speed;
    bool usb_scanning{}, usb_stale{};
    std::vector<Game> UsbGames() const;
    void StartUsbScan();
    void StopUsbScan();
    void PollUsbScan();
    // What a slow drive is asked before a start from it (Ask::UsbSpeed), and the start held meanwhile.
    bool usb_speed_passed{}, usb_ask_prestart{};
    std::string usb_ask_path;
    bool AskUsbSpeed(const Game& game);
    void UsbSpeedAccepted();
    /// (0 the SD card, 1 a USB drive, 2 a PC. One the kaiHEN on the card can't read games from is passed over, `step`
    /// on: the SD card is what is left.)
    void SetSource(int which, int step = 1);
    /// Whether games can be run from there with the kaiHEN on the card (the nx2 fork's, for a USB drive or a PC).
    bool SourceLayered(int which) const;
    // Which sources are turned on (menu.cfg's usb and network): the others are passed over by Games from. The SD card is
    // always on. sources_known: menu.cfg says (else the menu asks, as it starts).
    bool use_usb{}, use_net{}, sources_known{}, sources_welcome{};
    int sources_cursor{};
    bool SourceOn(int which) const { return which == 0 || (which == 1 ? use_usb : use_net); }
    /// The next source turned on, either way (R in the settings, the shelf's source button); said when there is none.
    void CycleSource(int dir);
    std::string SourcesText() const;
    std::vector<Row> SourcesRows();
    void ChangeSources(int id, int dir, bool press);
    void UpdateSources(const Input& in);
    void DrawSources(SwitchFrontend::Ui::Canvas& c);
    int style{};                 // (its index in styles)
    std::string style_wanted;    // (menu.cfg's, until the styles are read)
    std::set<std::string> styles_off; // (the ids L and R don't go through)
    std::vector<Style> styles;
    StyleScript script;
    int style_good{-1};          // (the last style whose layout ran: gone back to when one fails)
    std::vector<LayoutItem> layout_items;
    int styles_cursor{};
    // Views (/nx2-flow/views.txt): which of the library's games and programs the shelf shows, and the folders of each.
    struct ViewDef {
        std::string name;
        std::string source{"games"}; // games, switch2, switch1, homebrew, all, picks
        std::vector<std::string> picks; // (picks: the paths it shows)
        struct Folder {
            std::string name;
            std::vector<std::string> members;
            std::string color; // (a name of kFolderColors, or #RRGGBB; empty: the first)
        };
        std::vector<Folder> folders;
        std::string style; // (its own style's id; empty: the menu's)
        bool hidden{};     // (not among the views L-Stick goes through)
        struct From {
            std::string where{"sd"}; // sd, usb or pc
            std::string path;        // (a folder there: "/games")
        };
        std::vector<From> from; // (its own folders of games, at most kMaxViewFrom; none: the menu's own, Settings > Games from)
    };
    std::vector<Game> library; // (every game and homebrew program found)
    std::vector<ViewDef> views;
    int view{};
    std::string open_group;   // (the folder open; empty: the view's top)
    int views_cursor{}, place_cursor{};
    // The views' manager (Settings > Views): a view's own page, and its layout chosen from miniatures of the styles'
    static constexpr int kMaxViewFrom = 10;
    int view_edit{}, view_edit_cursor{}, layouts_cursor{};
    std::unordered_map<std::string, SwitchFrontend::Ui::Image> layout_thumbs; // (a style's id: a miniature of its layout)
    void OpenViewEdit(int k);
    void UpdateViewEdit(const Input& in);
    void DrawViewEdit(Canvas& c);
    std::vector<Row> ViewEditRows() const;
    void OpenLayouts();
    void UpdateLayouts(const Input& in);
    void DrawLayouts(Canvas& c);
    const SwitchFrontend::Ui::Image* LayoutThumb(int k, int& budget);
    // A style's look, the user's (Settings > Look > Colours and fonts): its colours, its font, the size of its text, a shadow
    // under it and its glass, kept in /nx2-flow/style-looks.json apart from the style (a built-in one stays updatable)
    std::map<std::string, StyleLook> looks;
    int look_cursor{}, look_first{};
    void OpenLook();
    void UpdateLook(const Input& in);
    void DrawLook(Canvas& c);
    std::vector<Row> LookRows() const;
    /// The style in use given this look: written, the style read again with it, drawn so at once.
    void SetLook(const StyleLook& look);
    // The open view's own folders (ViewDef::from), read by a thread of their own as it opens: their games so far, shown as
    // they are found; what it is reading; what it couldn't reach, tried again (a drive put in, a PC that answers again)
    std::vector<Game> view_games;
    std::string view_games_for; // (whose they are: ViewFromKey's; empty: none read)
    bool view_scanning{}, view_pending{};
    int view_job_parts{}, view_pending_parts{}; // (1 the SD card's folders, 2 the USB drive's, 4 the PC's)
    int view_failed{};
    float view_retry{};
    std::string view_line;
    std::string ViewFromKey(const ViewDef& v) const;
    bool ViewUses(const char* where) const;
    // A view's folders of games: its own; for a plugin's view with none, its plugin's when some are of a USB drive or a PC
    // (plugin_from, made as the plugins are read: those are read by the view's thread only, the card's with them)
    const std::vector<ViewDef::From>& ViewFrom(const ViewDef& v) const;
    std::unordered_map<std::string, std::vector<ViewDef::From>> plugin_from; // (a plugin's id: its folders, where each is)
    void StartViewScan(int parts);
    void PollViewScan(float dt);
    void StopViewScan();
    void DrawLoadingLine(Canvas& c);
    // The pointer (a Joy-Con 2 as a mouse): what was drawn where on the last frame, to be pointed at.
    struct Hit {
        float x0, y0, x1, y1;
        int place{-1};      // a game's place on the shelf (-1: not a game)
        int slot{-1};       // an arranged style's place
        std::string action; // a button's work (play, flip, options, start_settings, shelf, settings, transfer, exit, views)
    };
    std::vector<Hit> hits;
    // (the rows of a list screen as last drawn (DrawRows), for a click on one: the row, its list's cursor then)
    struct RowHit {
        int x0, y0, x1, y1, index, cursor;
    };
    std::vector<RowHit> row_hits;
    int row_lists_active{}; // (lists drawn with a cursor in them last frame: a click is placed only when there is one)
    bool pointer_on{};
    int pointer_x{}, pointer_y{};
    float pointer_idle{};
    bool pointer_moved{}; // (this frame: a list that scrolls to what is pointed at isn't chased by a pointer at rest)
    void AddButtonHit(float x0, float y0, float x1, float y1, const std::string& hint);
    // The focus on the shelf: a game (the selected one), or one of the buttons drawn, moved to with the pad
    bool focus_buttons{};
    std::string focus_action;
    float focus_cx{}, focus_cy{};
    bool Focused(float cx, float cy) const;
    /// The focus to the nearest button that way (dx, dy) from the selected game; false when there is none.
    bool FocusTowards(int dx, int dy);
    Request UpdateButtonFocus(const Input& in);
    /// What is drawn there, on the last frame: a game selected, a button focused.
    void SelectHit(const Hit& h);
    // The touch screen
    bool touch_was{};
    int touch_x0{}, touch_y0{}, touch_x{}, touch_y{};
    float touch_time{};
    float modern_scroll{};
    bool modern_scroll_free{};
    int touch_prev_x{}, touch_prev_y{};
    int touch_axis{};          // 0 = undecided, 1 = horizontal, 2 = vertical
    bool touch_dragging{};
    bool touch_caught{};
    bool touch_coast_active{};
    bool touch_coast_vertical{};
    float touch_vel{};         // items/sec (horizontal) or rows/sec (vertical)
    float touch_list_accum{};
    void ResetModernScroll(bool snap = true);
    float ModernMaxScroll() const;
    float ModernTargetScroll() const;
    void UpdateModernScrollPhysics(float dt, bool pad_used);
    Request UpdateTouch(const Input& in);
    /// A jump through the games: `n` places, or to the next first letter (`letter` +1 or -1).
    void Jump(int n, int letter = 0);
    // Backing up the game card that is in (dump.h)
    void OpenDump();
    /// A button's work done as if its button were pressed.
    Request DoAction(const std::string& action);
    Request UpdatePointer(const Input& in);
    void DrawCursor(SwitchFrontend::Ui::Canvas& c);
    void LoadViews();
    void SaveViews();
    /// games made again from the library for the view (and folder) shown; `keep`: the path to stay selected.
    void BuildView(const std::string& keep = {});
    void SetView(int index);
    void StepView(int dir);
    std::string ViewKey() const;
    void OpenViews();
    void UpdateViews(const Input& in);
    void ActOnViewRow(int k, const Input& in); // (a row of ViewsRows: A, the arrows, X, Y)
    std::vector<Row> ViewsRows();
    void BackToViews(int k);
    int ViewStyleIndex(const ViewDef& v) const; // (its layout: the one chosen, or its plugin's; -1: the menu's)
    std::string ViewStyleName(const ViewDef& v, bool capital) const;
    /// A plugin's view whose program isn't on the card: what is missing and where it goes, in words; empty when nothing is.
    /// Such a view is passed over by L and R (and isn't opened in), and Settings > Views says so.
    std::string ViewMissing(const ViewDef& v) const;
    void AddPluginStyles();
    void DrawViews(SwitchFrontend::Ui::Canvas& c);
    void OpenPlace();
    void UpdatePlace(const Input& in);
    void DrawPlace(SwitchFrontend::Ui::Canvas& c);
    // The homebrew view's folders are the card's: /switch's (or its one folder of the SD card's), as the homebrew menu shows
    // them, in a style that shows folders. open_group is then the folder open, as a path under it ("Tools/Emulators").
    std::string CardRoot() const;  // (that folder, "/switch"; empty: the view's folders are its own, views.txt's)
    std::string CardHere() const;  // (the folder open, a path of the card)
    void BuildCardView(const std::vector<Game>& pool, const std::string& root);
    std::string GroupOut();        // (out of the folder open, one level: what to select then)
    void CardMoved(const std::string& from, const std::string& to); // (what was there is now here: paths changed)
    bool MoveToCardFolder(const std::string& path, const std::string& dir); // (a program or folder put in a folder)
    bool MakeCardFolder(const std::string& in, std::string& made);        // (its name asked; false: not made)
    // A homebrew program's options (Y): start, star, move to a folder, delete; a folder of the card's: open, rename...
    std::string nro_path; // (the item they are for)
    int nro_cursor{}, nro_page{}; // (page 1: the folders to move it to)
    std::vector<std::string> nro_dirs;
    void OpenNro();
    Request UpdateNro(const Input& in);
    void DrawNro(SwitchFrontend::Ui::Canvas& c);
    std::vector<Row> NroRows();
    Game* NroItem();
    // A style made for one kind of view (style.json's "only"): used by no other. The homebrew view's own is its default.
    bool StyleFits(int k, int v) const;
    int OwnStyleFor(int v) const; // (the style made for that view's kind, or -1)
    void FitStyle(bool entering); // (a view opened: its layout; and never a style that isn't for it)
    bool view_fitted = false; // (FitStyle(true) done once at the start, for the view it opens in)
    std::string menu_style; // (the last style in use that any view may have: back to it from the homebrew view)
    // An arranged style (style.json's "arrange"): the games in places of pages of a grid, some places empty, moved by hand.
    std::vector<int> slots;   // (each place's game, -1 empty)
    std::string slots_for;    // (the style and the games they were made for)
    int slot_sel{};           // (the place selected)
    float page_pos{};         // (the page shown, eased)
    int carry{-1};            // (the place a game is being moved from, -1 none)
    float a_hold{};           // (how long A has been held, while it may still pick a game up)
    bool a_armed{};
    float last_dt{};
    bool Arranged() const;
    void MakeSlots();
    void SaveArrangement();
    /// Up, down, left, right and A on an arranged style. A started game is returned.
    Request UpdateArranged(const Input& in);
    void LoadAllStyles();
    Style& CurStyle() { return styles[style]; }
    void UseStyle(int index);
    void StepStyle(int dir);
    /// The theme and the style's colours and drawing options, applied.
    void ApplyLook();
    /// The menu's own drawing of the style in use (a built-in's "native"); Count when it has none.
    SwitchFrontend::Ui::ShelfStyle NativeStyle() const;
    void OpenStyles();
    void UpdateStyles(const Input& in);
    void DrawStyles(SwitchFrontend::Ui::Canvas& c);
    /// The games on the shelf as the style's layout.js places them. False when it failed (then another style is used).
    void StyleFailed(const std::string& error);
    /// A fact of a game a style's label shows: title, publisher, version, size, kind, id, slot, start, line, note, error.
    std::string GameFact(const Game& game, const std::string& field) const;
    /// A style's text with {time}, {date}, {battery}, {count}, {index}, {style} and the selected game's facts filled in.
    std::string StyleWords(const std::string& text) const;
    bool DrawStyleShelf(SwitchFrontend::Ui::Canvas& c, const SwitchFrontend::Ui::ShelfView& shelf,
                        const std::function<SwitchFrontend::Ui::ShelfItem(int)>& get);
    bool covers_shown{true};
    bool hbmenu_standin{false}; // (the stand-in for the homebrew menu installed: standin.h; read as the library is)
    bool cases{true};
    bool light{};
    int transfer_kbps{};
    int transfer_block_kb{1024};
    int transfer_queue{8};
    int transfer_rcvbuf_kb{256};
    int transfer_split_mb{}; // menu.cfg's "split": files over this many MB are received in parts; 0: only when the card needs it.
    bool settings_changed{};

    // The shelf.
    int selected{};
    float position{};
    bool flipped{};
    float flip{};

    // A game's options, its advanced ones, and its slots of saved data.
    int sheet_cursor{};
    int sheet_cat{};          // (the category shown)
    bool sheet_on_cats{};     // (the focus on the list of categories, not on the rows)
    Mode sheet_back{Mode::Shelf}; // (where B goes from them: the shelf, or the game's case brought forward)
    std::vector<PatchFolder> patch_folders;  // (the game's own exefs_patches/)
    std::vector<PatchFolder> kaihen_patches; // (kaiHEN's /kaihen/exefs_patches/, for a start through LayeredFS)
    std::vector<std::string> build_ids;      // (the game's modules', when its exefs/ is on the card)
    int advanced_cursor{};
    Settings game_cfg;
    std::vector<std::string> mod_sets;
    std::vector<std::string> save_slots; // "default" first.
    int saves_cursor{};
    std::vector<std::string> backup_list; // the game's backups, newest first.
    std::vector<std::string> backup_slots; // each backup's slot, read once when the list is made.
    std::vector<bool> backup_layered;       // (made from a LayeredFS slot; each note read once when the list is made)
    bool backups_aside{};                   // (copies that earlier restores set aside of the slot in use: likewise)
    int backups_cursor{};
    // A copy of saved data that is about to be made: done on the frame after the one that
    // says so, since it can take a while and nothing is drawn meanwhile.
    std::string copy_from, copy_to, copy_name;
    std::string console_to, console_name; // (a copy of the console's saved data under way: the slot's folder and name)
    int console_savers{-1};               // (users with saved data of the selected game's title on the console; -1 not asked)
    bool ask_console{};                   // (Ask::MakeSlot: the slot is a copy of the console's saved data)
    std::vector<Game> installed;          // (the titles installed on the console, read once per run)
    std::vector<Plugins::Plugin> plugins; // (/nx2-flow/plugins: other programs whose games the shelf shows, read at each scan)
    void AddPluginViews();                // (a view of its own for each plugin, once)
    bool installed_read{};
    std::string busy;

    // The question on screen, if any.
    Ask ask{Ask::None};
    std::string ask_title, ask_text, ask_yes, ask_no;
    std::string ask_x; // A third answer, X: empty when there is none.
    bool ask_x_is_y{}; // That answer is on Y instead (a deletion asked from a screen whose own answer was X: not by pressing twice).
    bool ask_warning{};
    std::string ask_name; // The slot it is about.
    bool ask_copy{};
    Request pending_launch;

    // Pre-launch NUP container health check.
    bool health_pending{};
    Nup::HealthReport health_report;

    // The settings page and its folder picker.
    int settings_cursor{};       // (in the category shown)
    int settings_cat{};
    bool settings_on_cats{};     // (the focus on the categories, at the left)
    std::string picker_path;
    std::vector<std::string> picker_folders;
    int picker_nups{}; // The games in the folder shown.
    int picker_cursor{};

    // Files from a computer.
    Mode transfer_back{Mode::Shelf};
    std::string address;
    float address_age{};
    std::uint32_t transfer_files_before{};
    std::uint64_t transfer_bytes_before{};
    std::uint64_t transfer_seen{};
    float transfer_speed{}; // Bytes a second, smoothed.
    float transfer_since{};

    std::string notice;
    bool notice_error{};
    float notice_left{};

    // Active host diagnostics (queried once at startup).
    HostInfo host;

    // kaiHEN's LayeredFS (asked once at startup), and menu.cfg's "start_switch2": games start with the game loader, or through it.
    // (Until 0.9.1 it was "start", LayeredFS by default and written so whether or not it was chosen: no longer read.)
    Platform::LayeredSupport lfs;
    bool start_layered{};      // (Switch 2 games)
    bool start1_layered{};     // (Switch games: menu.cfg's "start_switch")
    std::string game_language; // (menu.cfg's "language", a console language code; empty: the host game's own answer)
    bool compat_running{};     // (the Switch modules being taken out: compat_extract.h)
    // menu.cfg's "whole": a game started through LayeredFS gets romfs.whole (its romfs.bin served as the whole RomFS, by a kaiHEN
    // fork) unless its game.cfg says otherwise. On unless it says "off" (nx2-layered's default too).
    bool whole_romfs{true};
    // What a start through LayeredFS would do (the options' Start page says it), asked again when a setting changes;
    // and whether it was passed (its Start pressed), so that the start goes on without it.
    Platform::LayeredPreview preview;
    bool prestart_passed{};
    void OpenPrestart();
    void RefreshPreview();
    void PrestartStart();
    /// A game folder's start through LayeredFS: its screen first, unless the game's options say not to show it.
    void Launch(Game& game);
    /// The game's saves on the card, the largest user's of any slot (and the game loader's): what its save size is taken from
    /// when nothing else tells it.
    std::uint64_t CardSave(const Game& game) const;
    // The titles the game whose options are open can run in place of (asked when they are opened).
    std::vector<std::pair<std::uint64_t, std::string>> donors;
    bool donors_asked{};
    // A start through LayeredFS about to be made: on the frame after the one that says so.
    bool layered_pending{};
    bool source_pending{}; // (the games to be listed again from the source chosen, once "Reading ..." has been shown)
    void FinishSource();
    bool enlarge_pending{}; // The title's save is to be enlarged first (asked, in red).
    Platform::LayeredStart layered_start;
    // A game being unpacked: a copy of it as it was listed, and the folder made of it.
    Game unpacking;
    std::string unpack_into;
    float unpack_since{};
    // A game card's dump of several games: which one is unpacked (0: not chosen yet), how many it has, and the list to choose from.
    std::uint64_t unpack_want{};
    bool unpack_prepare{}; // (the Switch 1's: a 32-bit game prepared, its code only, its files read from its NSP: Extract::StartPrepare)
    bool unpack_prepare64{}; // (the Switch 2's: a 64-bit game prepared the same way, for LayeredFS, read by the stand-in module)
    int unpack_games{1};
    std::vector<Extract::Title> pick_games;
    std::string left_home;                  // The folder the left game was told to be of ("" not told).
    std::vector<std::string> left_folders;  // Mode::PickFolder: the game folders of the card (the first row is a new one).
    std::vector<bool> left_fits;            // Which of them can take the game: empty, or without the parts it has.
    int left_cursor{};
    int pick_cursor{};
    // A game chosen on a shelf that goes from side to side (a style whose A brings it forward, as WiiFlow's): its case drawn large,
    // and two buttons, Start and Options (zoom_focus 0 and 1). zoom eases to 1, and back to 0 when it is put back (zoom_out).
    bool ZoomStyle() const;
    /// A on a game: brought forward, in a style that does it; else started.
    Request ChooseGame(Game& game);
    void OpenZoom();
    Request UpdateZoom(const Input& in);
    Request ZoomAt(int x, int y);
    void DrawZoom(SwitchFrontend::Ui::Canvas& c);
    float zoom{};
    bool zoom_out{};
    int zoom_focus{};
    float zoom_flip{};
    bool zoom_flipped{};
    float zoom_spin_yaw{}, zoom_spin_pitch{}; // (turned by hand, the right stick: back as it is let go)
    std::vector<std::string> BackgroundFolders() const; // (where the styles look for a game's own background)
    float zoom_x0{}, zoom_y0{}, zoom_x1{}, zoom_y1{}; // (where the case was on the shelf as it was chosen)
    // The launch screen (Mode::Launch), as the style says (style.json's "launch"): the chosen game's own screen (its picture
    // or its icon floating, Back, Start and its options), or the intro played before it starts (launch_intro).
    std::string LaunchScreen(const Game& game);
    void OpenLaunch();
    Request BeginIntro(Game& game);
    Request UpdateLaunch(const Input& in);
    Request LaunchAt(int x, int y);
    void DrawLaunch(SwitchFrontend::Ui::Canvas& c);
    void DrawIntro(SwitchFrontend::Ui::Canvas& c, Game& game, const SwitchFrontend::Ui::Image* picture,
                   const SwitchFrontend::Ui::Image* face);
    bool launch_intro{}, launch_from_banner{};
    float launch_at{};
    int launch_focus{1}; // (0 Back, 1 Start, 2 its options)
    SwitchFrontend::Ui::Image launch_icon; // (the game's icon as a picture, for the GPU)
    std::string launch_icon_for;
    // (a plugin's game's disc banner, moving as the Wii's menu shows it once a channel is chosen: its pictures for the GPU, and
    // a frame drawn by the CPU when there is no GPU)
    std::shared_ptr<Banner::Moving> launch_banner;
    std::vector<SwitchFrontend::Ui::Image> launch_banner_tex;
    SwitchFrontend::Ui::Image launch_banner_soft;
    int launch_banner_soft_frame{-1};
    std::string launch_banner_for;
    std::string jingle_for; // (the game whose banner's sound plays now; empty: none)
    void UpdateJingle();
    /// The banner of the game, when it has one (null else); read once a game.
    Banner::Moving* LaunchBanner(const Game& game);
    /// Its frame now inside x0..x1, y0..y1 (as wide as it fits, in the middle), drawn only inside them.
    void DrawLaunchBanner(Canvas& c, int x0, int y0, int x1, int y1, float alpha);
    std::string zoom_mods;                            // (what is on of its mods, said beside it)
    /// What the shelf shows of a game (its cover, its icon, its facts on its back); `held` keeps its cover until it is drawn.
    SwitchFrontend::Ui::ShelfItem ItemFor(Game& game, int& budget, std::vector<std::shared_ptr<const Covers::Art>>& held);
    // Media (style.json's "media"): the style's movies in place of its games (games holds them then, Form::Movie; its buttons
    // "games" and "media" switch), each shown by a picture of it, and the player (Mode::Player).
    bool MediaStyle() const;
    void ShowMedia(bool on);
    void FillMovies();
    void MovieArt(Game& game, int& budget);
    Request OpenPlayer(Game& game);
    void UpdatePlayer(const Input& in);
    void DrawPlayer(SwitchFrontend::Ui::Canvas& c);
    void ClosePlayer(bool ended);
    bool media_on{};
    std::string media_keep, movie_keep; // (what was selected in each: selected again when it is shown again)
    std::map<std::string, SwitchFrontend::Ui::Image> movie_pics; // (each movie's picture, once made: the background's)
    std::map<std::string, float> movie_looked;                   // (when its picture was last looked for)
    SwitchFrontend::Ui::Image movie_frame;  // (the picture shown: its pixels replaced in place as the movie goes)
    std::string movie_title, movie_path, movie_note;
    float movie_bar{};                      // (seconds the controls stay up)
    float movie_note_left{}, movie_jump_left{};
    double movie_jump{};
    bool movie_info{}, movie_touch{};
    int movie_tx{}, movie_ty{};
    // The duplicates screen: each file, the game folder it repeats, whether it is marked.
    struct Dup {
        Game file;
        std::string folder;
        bool marked{};
    };
    std::vector<Dup> dup_list;
    int dup_cursor{};

    // In-app crash.txt / log.txt tail viewer.
    std::string log_card_path;
    bool log_is_crash{};
    bool log_can_switch{};
    LogPreview log_preview;
    std::vector<std::string> log_wrapped;
    int log_scroll{};

    // Clean read-only row/metadata builders shared with modern_ui.cpp (avoid duplicating business logic).
    const char* SheetCatName(int cat) const;
    const char* SettingsCatName(int cat) const;
    bool SettingsCatHasSep(int cat) const;
    bool IsSheetStartCat(int cat) const;
    bool IsSheetTroubleCat(int cat) const;
    bool IsSettingsViewsCat(int cat) const;
    std::vector<Row> BuildFilesRows() const;
    std::vector<Row> BuildDupsRows() const;
    std::vector<Row> BuildBackupsRows() const;
    std::vector<Row> BuildPickGameRows() const;
    std::vector<Row> BuildPickFolderRows() const;
    std::vector<Row> BuildPlaceRows() const;
    std::vector<Row> BuildComboButtonsRows() const;
    std::vector<std::pair<std::string, int>> BuildHealthLines() const;
    std::string ModernTransferCapText() const;
    std::string ModernHostSummary(bool& warn) const;
    std::string ModernSheetTag(int cat) const;
    std::string ModernSheetBanner(std::string& head, std::string& body, int& tone) const;
    int ModernHeroCache(const Game& game, std::string& out_path) const;
};

} // namespace Flow
