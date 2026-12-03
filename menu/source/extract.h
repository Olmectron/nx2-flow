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

/// The games in an NSP or a game card's dump (a collection's card has several): read with the keys, at once.
struct Title {
    std::uint64_t title{};
    std::string name;
    std::uint64_t size{};
};
bool Games(const std::string& path, const std::string& keys, std::vector<Title>& out, std::string& error);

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
