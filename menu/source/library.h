// SPDX-License-Identifier: GPL-2.0-or-later

// The card as the menu sees it: where things are (docs/layout.md), the two kinds of settings
// file, and the list of games: one for each NUP container in the games folder and in the
// folders inside it, whether the container is one file or was cut in parts (nup.h).

#pragma once

#include <cstdint>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "nup.h"
#include "ui_views.h"

namespace Flow {

// What is where, as paths of the card ("/nx2-flow/..."). The card itself is CardRoot():
// "sdmc:" on the console, a folder on a PC (the previews).
inline constexpr const char* kName = "nx2-flow";
inline constexpr const char* kHome = "/nx2-flow";
inline constexpr const char* kDefaultGames = "/nx2-flow/games";
inline constexpr const char* kCovers = "/nx2-flow/covers";
inline constexpr const char* kPcGames = "/nx2-flow/pc";     // (the card's side of the games on a PC: Game::net_host)
inline constexpr const char* kUsbGames = "/nx2-flow/usb";   // (the card's side of the games on a USB drive: Game::usb_image)
inline constexpr const char* kCache = "/nx2-flow/cache";
inline constexpr const char* kMenuCfg = "/nx2-flow/menu.cfg";
// (the menu and the game loader in one folder named as the menu, so that the homebrew menu shows one entry and not the
// loader: the Switch 1's is nxflow, /switch/nxflow; the Switch 2's nx2-flow. Their data is /nx2-flow on both)
#ifdef NX2FLOW_SWITCH1
inline constexpr const char* kMenuNro = "/switch/nxflow/nxflow.nro";
inline constexpr const char* kGameNro = "/switch/nxflow/nx2-game.nro";
#else
inline constexpr const char* kMenuNro = "/switch/nx2-flow/nx2-flow.nro";
inline constexpr const char* kGameNro = "/switch/nx2-flow/nx2-game.nro";
#endif

const std::string& CardRoot();
void SetCardRoot(std::string root);
/// A path of the card as the C library takes it.
std::string OnCard(const std::string& card_path);

bool Exists(const std::string& card_path);
bool IsFolder(const std::string& card_path);
void MakeFolders(const std::string& card_path); // With every folder on the way.
/// The folders in a folder, by name; `files` too when it is given.
std::vector<std::string> ListFolders(const std::string& card_path,
                                     std::vector<std::string>* files = nullptr);

/// A settings file: lines of key=value. Reading a file that isn't there gives nothing.
using Settings = std::map<std::string, std::string>;
Settings ReadSettings(const std::string& card_path);
/// The keys of a settings file in the order the file has them (each once).
std::vector<std::string> SettingsOrder(const std::string& card_path);
bool WriteSettings(const std::string& card_path, const Settings& values);

/// A picture that moves: a Wii channel's icon, as its banner animates it.
struct AnimatedIcon {
    virtual ~AnimatedIcon() = default;
    /// Its length in frames of 60 a second: a start and a loop after it (0: still).
    virtual int Frames() const = 0;
    /// The picture at a frame (counted from when it was first shown; the loop goes round), square, `side` a side.
    virtual void Draw(int frame, std::vector<SwitchFrontend::Ui::u32>& px, int& side) = 0;
};

/// One title that an NSP or a game card's dump holds, as its own content meta says it (not its file's name).
struct Content {
    enum Kind { Base, Update, Addon };
    std::uint64_t title{};
    std::uint32_t version{};
    int kind{Base};
};

struct Game {
    /// One of the files the container is in.
    struct Part {
        std::string path; // As a path of the card.
        std::uint64_t size{};
    };

    /// What the game is on the card:
    ///   Nup     a NUP container (whole or in parts): the game loader runs it, or it is unpacked into a game folder for LayeredFS;
    ///   Nsp     an NSP file: it is unpacked into a game folder (with the console's keys), and runs through LayeredFS only;
    ///   Folder  a game folder (extract.h): exefs/ (or exefs.nsp) and romfs.bin (or romfs/), as kaiHEN's LayeredFS takes them,
    ///           unpacked here or copied from a computer. It runs through LayeredFS only.
    ///   Homebrew  a homebrew program (an NRO), as the homebrew menu lists them: started instead of the menu
    ///   Group     a folder of a view (views.txt): its games and programs, opened with A
    ///   Movie     a movie of a style's Media section (style.json's "media"): played by the menu itself (media.h)
    // (Installed: a title installed on the console or on a game card, started as itself; its path is "installed:<id>")
    // (Plugin: a game of another program's, a plugin's (plugins.h): its file, started by starting that program with it)
    enum class Form { Nup, Nsp, Folder, Homebrew, Group, Installed, Movie, Plugin };
    Form form{Form::Nup};
    int kind{};                   // 1 a compatibility-mode game, 2 a native game, 3 an enhanced edition, 4 a 32-bit
                                  // compatibility-mode game; 0 not known yet.
    int aspace{-1};               // A 32-bit game's address space (its main.npdm's flags, bits 1-3); -1 not known.
    std::uint64_t save_size{};    // A user's save, and its journal, as the game asks (its control data); 0 when not known.
    std::uint64_t journal_size{};
    std::string update;           // Nsp: its update's NSP beside it (a path of the card), when there is one.
    int addons{};                 // Nsp: how many add-on contents it has, in its own file and in others (the game loader reads them).
    std::vector<std::string> addon_files; // Nsp: the other files that have them (paths of the card).
    std::vector<Content> contents;        // Nsp: what its file holds; empty when it couldn't be read (no keys): its name is gone by then.
    long long update_number{-1};  // Nsp: the version (its meta's number) of the update it has, in its file or in `update`; -1: not known.
    bool card_dump{};             // Nsp: a game card's dump (XCI), not an NSP.
    bool loader_folder{};         // Folder: exefs/main and romfs.bin (one file or its parts) or romfs/: the game loader can run it too.
    std::string addon_folder;     // Folder: its add-on content's, unpacked beside it ("Game/dlc/<its title id>/romfs.bin").
    std::string update_folder;    // Folder: its update's, unpacked beside it (exefs/, romfs.bin or romfs/): the game loader lays it over.
    // Folder: the same game's NUP, NSP or game card's dump, also on the card (listed with it, not by itself): to be deleted
    // when the user says so, or (a NUP) run by the game loader where LayeredFS can't be used.
    std::vector<Game> dups;
    bool prepared{};              // Folder: a 32-bit game prepared on Switch 1 (rom32.map): its files are read from its NSP, kept apart from dups.
    bool Nx2Layered() const { return form == Form::Folder && path.rfind("/nx2/", 0) == 0; } // nx2-layered's own folder
    // Folder, on a USB drive (Settings > Games from): its RomFS image there ("usb:/<path>/romfs.bin") and its exefs/ there. `path`
    // is then its small folder on the card (kUsbGames/<name>): its code, name and icon, copied from the drive.
    std::string usb_image, usb_code;
    std::string net_host;  // (a game on a PC: usb_image and usb_code are its files there, this the PC's "address:port")
    bool OnUsb() const { return !usb_image.empty(); }
    // A NUP, NSP or XCI file on a USB drive ("usb:/<path>") or on a PC ("net:/<path>", net_host the PC): only the game loader runs it.
    bool Remote() const { return Nup::RemoteNamed(path); }
    // (one game of a game card's dump that holds several: its path ends in "#<title id>", as the game loader takes it)
    std::uint64_t want{};
    std::string File() const { return want ? path.substr(0, path.rfind('#')) : path; }

    // The container, as a path of the card: what the game loader is given to run it, and what
    // the game is known by here. A whole file; of a container cut in parts, the first part, or
    // the folder when the parts have no name of their own ("00", "01": the folder is the game).
    std::string path;
    std::string file;      // Its name alone.
    std::vector<Part> parts; // In their order; one for a whole file.
    std::string own_folder; // The folder that was listed as this game (it holds its parts and no other game); else empty.
    std::uint64_t size{};  // Of all the parts.
    std::int64_t mtime{};  // Of the part written last.
    std::uint64_t title_id{};
    std::string id;        // The title id, 16 hex digits, lower case: the game's folder's name.
    std::string title;
    std::string own_title; // (its own name, when the user gave it another: /nx2-flow/names.txt)
    std::string publisher;
    std::string version;
    std::string note;      // "1 update, 2 added contents" and the like.
    std::string error;     // Why it can't be started; empty when it can.
    std::string slot;      // The slot of saved data in use (game.cfg's "save"); empty: "default".
    // Homebrew: where its icon is in its NRO (a JPEG); Group: the paths of what is in it.
    std::uint64_t icon_at{}, icon_bytes{};
    std::vector<std::string> members;
    std::uint32_t tint{0xF2B53A}; // (Group: its colour, 0xRRGGBB, for the folder drawn when it has no picture of its own)
    std::uint32_t tile{};          // (Group: the tile under that folder, 0xRRGGBB with 0x1000000 set; none set: the colour, very light)
    bool star{}; // (Homebrew, or a folder of the card's: starred, as the homebrew menu stars them: listed first)
    // Plugin: its plugin's id and program (a path of the card; its icon is icon_at/icon_bytes there), and the code GameTDB
    // files the game under with the site of GameTDB's that has it ("wii"), when its file tells it.
    std::string plugin, launcher;
    std::string cover_code, cover_site;
    bool banner_icon{}; // (Plugin: its icon is its disc's banner's, as a Wii channel's)
    bool IsGame() const { return form == Form::Nup || form == Form::Nsp || form == Form::Folder; }
    // The container's own icon: decoded when first shown.
    std::vector<SwitchFrontend::Ui::u32> icon;
    int icon_size{};
    bool icon_tried{};
    // (an icon that moves: what draws it, and the frame `icon` has)
    std::shared_ptr<AnimatedIcon> anim;
    int anim_frame{-1};

    std::string Folder() const {
        if (form == Form::Plugin) {
            // (a plugin's game: its options and the like, by its code, or its file's name when it has none)
            return std::string{kHome} + "/plugins/" + plugin + "/" + (cover_code.empty() ? file : cover_code);
        }
        return std::string{kHome} + "/" + id;
    }
};

/// Whether a folder is a game folder: its program (exefs/main, or exefs.nsp) and its files (romfs.bin, or romfs/).
bool IsGameFolder(const std::string& card_path);
/// Whether the update `other` is newer than `had` (paths of the card; `had` empty: none yet): by the version in their names
/// ("[v131072]"), else the later by name.
bool NewerUpdate(const std::string& had, const std::string& other);
/// The size of a game folder's romfs.bin (a path of the card): one file, or a folder of parts (romfs.bin/00, 01, ..., as kaiHEN
/// reads them: up to the first that isn't there). 0 when there is none.
std::uint64_t RomfsBytes(const std::string& card_path);

/// A game folder's name for a game: its title made fit for a folder of the card, or `fallback` when nothing of it is left.
std::string FolderNameFor(const std::string& title, const std::string& fallback);

/// Whether the card takes a folder of this name where it is (it is made, and removed again). For a name not there yet.
bool CardTakesName(const std::string& card_path);

/// A game folder read as the shelf shows it (its info.txt, else nx2-layered's direct.txt, else its program): its title id and name.
Game FolderGame(const std::string& card_path);
/// What reads the titles an NSP or a game card's dump holds (Extract::Contents, set by the menu; none: their names alone are gone
/// by). `path`: as the C library takes it, or "usb:/", "net:/". `keys`: a word that changes when the console's keys do: a file
/// that couldn't be read is tried again then, and one that could isn't read twice (kCache/contents.txt).
using ContentReader = bool (*)(const std::string& path, std::vector<Content>& out, std::string& error);
void SetContentReader(ContentReader read, std::string keys);
/// The update and add-on content files (or the unpacked update's folder) that go with a game, for the game loader, which looks by itself only in the game's own folder:
/// written to <game folder>/beside.txt, a path a line; the file is deleted when there are none.
bool WriteBeside(const Game& game);

/// The games of a folder and of the folders in it (a few levels down), by title. What was read
/// of each container is kept in a small file under kCache, by the container's name, size and
/// time: a library opens without reading the containers again.
/// only_there: what that folder holds and nothing else (a view's folder, read on a thread): not nx2-layered's game folders,
/// and the cache of what was read before is used but not written (it is the library's).
std::vector<Game> ScanGames(const std::string& games_folder, bool only_there = false);
/// How many games are in a folder itself, not looking into the folders in it that aren't one.
int CountGames(const std::string& card_path);

/// The homebrew programs on the card as the homebrew menu lists them: the NROs in /switch/ and in its folders, each by
/// the title, author, version and icon its NRO holds (its file's name when it has none). The game loader and this menu
/// are left out. Folders are read three levels down; a program's own folder (one holding <its name>.nro, which the
/// homebrew menu shows as that program) is not looked into further.
std::vector<Game> ScanHomebrew();
/// The same of another folder of the card (a view's own): its NROs and those of the folders in it, `depth` levels down.
std::vector<Game> ScanHomebrewIn(const std::string& folder, int depth = 1);
/// A folder the homebrew menu shows as a program, not as a folder: it holds <the folder's name>.nro.
bool AppFolder(const std::string& card_path);
/// The homebrew menu's star of a program or folder: the file ".<its name>.star" beside it.
std::string StarFile(const std::string& card_path);
/// A file or folder of the card renamed or moved (on the card); false when it couldn't be (one there already, say).
bool MoveOnCard(const std::string& from, const std::string& to);
/// An empty folder deleted; false when anything is in it.
bool RemoveEmptyFolder(const std::string& card_path);
/// An NRO's title, author, version and where its icon is in it (Game::icon_at, icon_bytes). False when it can't be read.
bool NroFacts(const std::string& card_path, Game& out);

/// A game's container deleted from the card: every part of it, and the folder that was the
/// game if nothing else is left in it. Its saved data and settings stay. False when a file
/// couldn't be deleted.
bool RemoveGame(const Game& game);
/// A file deleted, with its later parts when it is the first of a file in parts ("Game.nsp.001": .002, .003...).
bool RemoveWithParts(const std::string& card_path);

/// Decodes a game's icon if it hasn't been yet (from kCache/<id>.jpg). At most `budget` a call.
void LoadIcon(Game& game, int& budget);
/// What reads a plugin's disc's icon from its banner (Banner::DiscIcon, set by the menu; none: the program's icon is shown).
/// `cache`: the game's folder, where what it needs of the disc is kept.
using DiscIconReader = std::shared_ptr<AnimatedIcon> (*)(const std::string& card_path, const std::string& cache, std::string& why);
void SetDiscIconReader(DiscIconReader read);
/// Where a folder's picture is put (by hand, or by the companion): <this>/<its name>.png or .jpg, square (256x256 is plenty).
constexpr const char* kFolderIcons = "/nx2-flow/folders";
/// The colours a folder can be given (its name and 0xRRGGBB), the first the one it has until it is given another.
struct FolderColor {
    const char* name;
    std::uint32_t rgb;
};
inline constexpr FolderColor kFolderColors[] = {{"Yellow", 0xF2B53A}, {"Blue", 0x3D8BF2},   {"Green", 0x3DBE6A}, {"Red", 0xE5534B},
                                                {"Purple", 0x9B6BE8}, {"Pink", 0xEC6FB0},   {"Orange", 0xF28C38}, {"Teal", 0x2FB8B0},
                                                {"Grey", 0x8A939C},   {"Black", 0x3A3F47}};
/// A folder's colour from views.txt's words ("blue", "#3D8BF2"); the first of kFolderColors when it says none.
std::uint32_t FolderColorOf(const std::string& said);
/// A folder's name as a file's name there (characters a file's name can't have, as "_").
std::string FolderIconName(const std::string& folder);

/// The sets of mods a game has: the folders of <game folder>/modsets, by name.
std::vector<std::string> ModSets(const Game& game);

/// The slots of saved data a game has besides "default": the folders of <game folder>/saves.
std::vector<std::string> SaveSlots(const Game& game);
/// Where a slot's data is, as a path of the card. "" and "default" are <game folder>/save.
std::string SlotFolder(const Game& game, const std::string& slot);
/// A folder of IPS patches for a game's modules (<exefs_patches>/<name>/, or the files straight in exefs_patches/: `name`
/// empty), as a game's options switch it. A patch is a file named <build id>.ips or .ips32; one turned off has ".off" after
/// that, since the game loader and kaiHEN take only names that end in .ips or .ips32 (a folder's own name doesn't matter
/// to either: both read every folder in exefs_patches/).
struct PatchFolder {
    std::string name;
    std::string path;      // (a path of the card)
    int on{}, off{};       // (its patch files, on and off)
    int matching{-1};      // (of them, those named for one of the game's modules; -1: the game's modules aren't known)
    std::string group;     // (only one folder of a group is on at a time: its group.txt, else what its name tells ("frame
                           // rate": "fps" in it; "resolution": 720p, 1080p, 1440p, 4k...); empty: none)
};
/// The patch folders of an exefs_patches folder, by name (with `loose`: the files straight in it first, when there are any).
/// `build_ids`: the game's modules' build ids (hex, lower case), to count what is named for them; empty when not known.
std::vector<PatchFolder> PatchFolders(const std::string& patches_dir, const std::vector<std::string>& build_ids, bool loose);
/// Every patch file of a folder turned on or off (renamed: "X.ips" and "X.ips.off"). False, with why, when one couldn't be.
bool SwitchPatches(const PatchFolder& folder, bool on, std::string& why);
/// Whether a patch file's name is for a module of this build id (as the game loader and kaiHEN match them: its hex digits,
/// the id's zeros at its end left out or not).
bool PatchNameFits(const std::string& file, const std::string& build_id);
/// The build ids of a game folder's modules (exefs/main, subsdk0-9, sdk), hex and lower case; empty when it has no exefs/.
std::vector<std::string> GameBuildIds(const Game& game);

/// A name as a slot may have it: letters, digits, spaces, "-", "_" and ".", at most 32 of
/// them, and not "default". Empty when nothing usable is left of what was typed.
std::string CleanSlotName(const std::string& typed);

// ---------------------------------------------------------------- save manager (backups of a slot)
//
// A backup is a folder under <game folder>/save-backups, named by the UTC time it was made, with a sidecar
// <name>.meta that says which slot it came from (so a restore knows where to put it back). Each file is copied through
// CopyFolder's atomic staging, and the sidecar is written last: a backup with no sidecar (a copy cut short) is not
// offered. A restore keeps the slot's own saves in the game's restore area (<game folder>/save-backups/.restore, off
// the slots' folders so they never show up as one), under a free name if one is there already; they are never deleted,
// and RecoverSlot puts them back if a cut-off restore left the slot gone.

/// Where a game's backups are: <game folder>/save-backups.
std::string BackupsFolder(const Game& game);
/// A backup folder's UTC name for a time: "YYYYMMDD-HHMMSS".
std::string BackupStamp(std::time_t when);
/// A game's backups, newest first (their names sort by time).
std::vector<std::string> ListBackups(const Game& game);
/// The slot a backup came from ("default" for the console's own save), "" when it can't be told.
std::string BackupSlot(const Game& game, const std::string& backup);
/// The folder a backup is a copy of, "" when its note doesn't say.
std::string BackupFrom(const Game& game, const std::string& backup);
/// The UTC time a backup was made, "" when it can't be told.
std::string BackupWhen(const Game& game, const std::string& backup);
/// The saved data in `from_folder` (a slot's, as the caller locates it: the game loader's save or LayeredFS's) copied
/// into a new backup, noted with `slot`; `name` gets the backup's folder name. False, with why, when the folder isn't
/// there or a file couldn't be read or written.
bool MakeBackup(const Game& game, const std::string& slot, const std::string& from_folder, std::string& name,
                std::string& error);
/// A backup copied back over `to_folder` (the slot's current data, as the caller locates it). The slot's own saves are
/// kept in the game's restore area so a wrong choice can be undone. False, with why, when the backup isn't there or a
/// file couldn't be read or written.
bool RestoreBackup(const Game& game, const std::string& backup, const std::string& to_folder, std::string& error);
/// A backup folder and its sidecar, deleted.
bool DeleteBackup(const Game& game, const std::string& backup);
/// The copies of `folder`'s saves that earlier restores set aside (RestoreBackup), newest first: their names in the
/// game's restore area, as many as there are, for as long as they are kept.
std::vector<std::string> ListAsides(const Game& game, const std::string& folder);
/// The newest of the copies that earlier restores set aside of `folder`'s saves, put back in `folder`; what was in the
/// slot is set aside in its turn, so nothing is deleted. When a restore was cut off and the slot is gone, this is what
/// puts its own saves back. False, with why, when there is no such copy or a file couldn't be read or written.
bool RestoreAside(const Game& game, const std::string& folder, std::string& error);
/// A restore that was cut off leaves a slot's own saves in the game's restore area; this puts them back when the slot
/// itself is gone, and says whether the slot is there afterwards. Safe to call any time (it does nothing when the slot
/// is there).
bool RecoverSlot(const Game& game, const std::string& folder);

/// A folder and everything in it, copied file-by-file via a `.tmp` staging file that is
/// flushed, closed and renamed into place so an interrupted or failed write never leaves a
/// half-written destination file. False, with why, when something couldn't be read or written.
bool CopyFolder(const std::string& from_card_path, const std::string& to_card_path, std::string& error);
/// A folder and everything in it, deleted.
bool RemoveFolder(const std::string& card_path);

std::string HumanSize(std::uint64_t bytes);

/// A game folder found on the USB drive: its folder there, its small folder on the card (kUsbGames/<name>), whether its
/// exefs/ is on the drive, and its romfs.bin's size.
// (The files there that are games by themselves are kept as Games, already read.)
/// The games of a USB drive's or a PC's files ("usb:/<path>", "net:/<path>", with their sizes), read now through Nup::SetRemote's:
/// each NSP's update and add-on content with its game, as on the card.
std::vector<Game> RemoteFiles(const std::vector<std::pair<std::string, std::uint64_t>>& files);
struct UsbFound {
    std::string dir, home;
    bool code{};
    std::uint64_t size{};
};

} // namespace Flow
