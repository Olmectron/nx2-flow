// SPDX-License-Identifier: GPL-2.0-or-later

// A game's container unpacked on the card into a folder that kaiHEN's LayeredFS takes as it is (a "game folder"):
//
//   <folder>/exefs/        the game's program: its modules, the newest that has one, and an empty <name>.stub for each
//                          module name it hasn't (so that the title it runs in place of keeps none of its own)
//   <folder>/romfs.bin     its files, the game's and its updates' laid over them, as one RomFS image
//   <folder>/info.txt      what it is (title_id, kind, title, publisher, version, save, journal): lines of key=value
//   <folder>/icon.jpg      its icon, when the container has one
//   <folder>/control.nacp  its control data, when the container has it
//
// It is made under a hidden name beside where it goes (".<name>.unpacking"), and given its name only once it is whole (the
// caller deletes the container then, if it is to be). On a thread of its own: Look() says how far it is.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "nup.h"

namespace Extract {

struct Progress {
    bool running{};
    bool finished{}; // The last one ended (well or not): `error` is empty when it went well.
    std::uint64_t done{}, total{}; // Bytes written, of all there are to write.
    std::string stage;   // What it is doing, in words.
    std::string error;   // Why it stopped, when it did.
    std::string folder;  // The folder made (card path as the C library takes it), once it is whole.
    bool romfs_parts{};  // Its romfs.bin was written as a folder of parts (romfs.bin/00, 01...).
};

/// How a game folder's romfs.bin is written: false (the default), as one file, unless the card takes no file of its size (a
/// card of the FAT32 kind and an image of 4 GB or more): then as a folder of parts, romfs.bin/00, 01, ... of 4,294,901,760
/// bytes each but the last, which kaiHEN (20261201 and later) reads as the one image. True: always in parts, whatever the
/// card and the size (menu.cfg's "romfs_parts=always").
void SetRomfsAlwaysInParts(bool always);

/// A NUP container's game unpacked into `into` (as the C library takes it; it mustn't be there yet). False, with `error`,
/// when it can't even begin.
bool StartNup(const std::vector<Nup::Part>& parts, const std::string& into, std::string& error);

/// An NSP file's game, or a game card's dump's (XCI), unpacked the same way with the console's keys (`keys`: a prod.keys
/// file), with its update's NSP over it when `update` isn't empty (an update on the same game card is taken by itself). `want`:
/// which game, of a dump that has more than one (0: its largest).
bool StartNsp(const std::string& nsp, const std::string& update, const std::string& keys, const std::string& into, std::uint64_t want,
              std::string& error);

/// For a 32-bit game, on either console: prepared in place of unpacked. Its code is written into `into` (exefs/, with the 32-bit
/// module loader/rom32 as a subsdk the game hasn't, and its main.npdm let use the SD card) with rom32.map, the map of its files in
/// the NSP (and its update's): the module reads them from there as the game runs, so the files have to stay where they are. Only
/// for files on the SD card, each whole (CanPrepare).
/// code64: a 64-bit game (a Switch game's or a Switch 2 game's, for kaiHEN's LayeredFS): its code alone, and romfs.map, the same map
/// with an index of its pages, by which the kaiHEN fork's stand-in module (standin/source/romfs.inc), put in at each start, reads
/// the game's files from its NSP.
bool CanPrepare(const std::string& nsp, const std::string& update);
/// A NUP's 64-bit game prepared the same way (code64): its code, and romfs.map, by which the stand-in module reads the files the
/// NUP keeps whole or in LZ4 blocks from the NUP where they are; its Zstandard files are written again, in LZ4 blocks, to romfs.extra
/// in the game's folder. Only for a NUP on the SD card, in at most 7 parts. NupPrepareSize: what it writes, at the most.
bool CanPrepareNup(const std::vector<Nup::Part>& parts);
bool StartPrepareNup(const std::vector<Nup::Part>& parts, const std::string& into, std::string& error);
bool NupPrepareSize(const std::vector<Nup::Part>& parts, std::uint64_t& size, std::string& error);
bool StartPrepare(const std::string& nsp, const std::string& update, const std::string& keys, const std::string& into, std::uint64_t want,
                  std::string& error, bool code64 = false);

/// The games in an NSP or a game card's dump (a collection's card has several): read with the keys, at once.
struct Title {
    std::uint64_t title{};
    std::string name;
    std::uint64_t size{};
};
bool Games(const std::string& path, const std::string& keys, std::vector<Title>& out, std::string& error); // (path: "usb:/", "net:/" too)

/// What the menu shows of an NSP or a game card's dump (its game `want`, 0: its largest), read with the keys at once: its control data's
/// name, publisher, version and icon (a JPEG, empty when it has none), and whether its program is 64-bit (main.npdm's flags,
/// bit 0) with a 32-bit one's address space (bits 1-3). `bits` is 0 when the program couldn't be read.
struct ContainerFacts {
    std::uint64_t title_id{};
    std::string title, publisher, version;
    std::vector<std::uint8_t> icon;
    int bits{};
    int aspace{-1};
};
bool Peek(const std::string& path, const std::string& keys, ContainerFacts& out, std::string& error, std::uint64_t want = 0);

/// Every title an NSP or a game card's dump holds, whatever it is (a game, an update, add-on content), as its content metas say it:
/// read with the keys at once. A container with no meta that can be read is told by its NCAs' own ids, the versions 0. False, with
/// `error`, when nothing could be told.
struct Held {
    std::uint64_t title{};
    std::uint32_t version{};
    int kind{}; // 0 a game, 1 an update, 2 add-on content
};
bool Contents(const std::string& path, const std::string& keys, std::vector<Held>& out, std::string& error);

Progress Look();
/// Asks the one that runs to stop: what it made is deleted, the container stays.
void Cancel();
/// Once it has finished: its thread is let go, and Look() is empty again.
void Clear();

/// The game card in the slot, read as it is (nothing is ever written to it). `kCard` in place of a file's path, to StartNsp
/// and Games, reads the games on the card itself.
constexpr const char* kCard = "gamecard:";
struct CardFacts {
    std::uint64_t size{};  // The dump's size: the card's data, without the unused room after it.
    std::uint64_t whole{}; // The card's size.
};
/// Whether a card is in the slot and can be read: false, with `error`, when it can't.
bool CardLook(CardFacts& out, std::string& error);
/// The card dumped as it is into one XCI file at `into` (as the C library takes it; it mustn't be there yet). A file of more
/// than 4 GB is made as the card's file system keeps large files (a folder of parts that reads as one file).
bool StartXci(const std::string& into, std::string& error);
/// The card let go of (its storage closed), once its dump or its games' reading is over.
void CardDone();

/// Bytes free on the card the path is on; 0 when that can't be told.
std::uint64_t FreeSpace(const std::string& path);

/// The size of the game folder a container makes (its program and its files), and whether the container can be unpacked at
/// all: false, with `error`, when it can't.
bool NupSize(const std::vector<Nup::Part>& parts, std::uint64_t& size, std::string& error);

} // namespace Extract
