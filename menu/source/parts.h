// SPDX-License-Identifier: GPL-2.0-or-later

// A game's file cut in parts on the card, or its parts joined again: what a card of the FAT32 kind needs (it takes no file of
// 4 GB or more), done on the console. Parts are named as Transfer names them and as the game loader and the menu read them
// (loader/runtime/nupparts.h): "Game.nup.001", "Game.nup.002", ... of 4,294,901,760 bytes each (0xFFFF0000: the most under
// 4 GB that is a whole number of any card's clusters).
//
// Both are done in place, so that the card needs room for one part besides the file, not for the file twice:
//   cut     the file is renamed to its first part; then, from the last part to the second, that part's bytes are copied out
//           of the first into a file of their own, and the first is made shorter by as much;
//   joined  the parts are added to the end of the first, one by one, each deleted once it is there; then the first is renamed
//           to the whole file's name.
// What is to be done is written first (a small file, `journal`), and taken off when it is done: work cut short (the console
// turned off) is finished from there by Resume, and nothing of the game is lost on the way.
//
// On a thread of its own: Look() says how far it is. It can't be stopped half way (the file would be neither whole nor in
// parts); a work cut short is finished by Resume.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "nup.h"

namespace Parts {

inline constexpr std::uint64_t kPartSize = 0xFFFF0000ull;

struct Progress {
    bool running{};
    bool finished{};
    bool joining{};
    std::uint64_t done{}, total{};
    std::string stage;
    std::string error;  // Why it stopped, when it did (the journal stays: Resume finishes it).
    std::string result; // The whole file, or the first part, once it is done (as the C library takes it).
};

/// A whole file cut into parts beside it. `journal`: where the work is written down (as the C library takes it). False, with
/// `error`, when it can't even begin.
bool StartSplit(const std::string& whole, const std::string& journal, std::string& error);
/// A file's parts joined into one, named as their names tell (Nup::WholeName).
bool StartJoin(const std::vector<Nup::Part>& parts, const std::string& journal, std::string& error);
/// A work the journal tells of, cut short, finished. False when there is none (or it can't be read).
bool Resume(const std::string& journal, std::string& error);
/// What the journal's work is about, for saying so (the whole file's path; empty when there is no journal).
std::string Pending(const std::string& journal);

Progress Look();
/// Once it has finished: its thread is let go, and Look() is empty again.
void Clear();

/// The card's kind, as far as files of 4 GB are concerned: 2 it takes them (exFAT), 1 it doesn't (FAT32), 0 it can't be
/// told (too little room to try). Tried once, with a file of 4 GB made and deleted at once in `folder` (as the C library takes
/// it); then the answer is kept.
int CardKind(const std::string& folder);
/// The card's size and free room, in bytes (`path`: anywhere on it, as the C library takes it); 0 when they can't be told.
void CardSpace(const std::string& path, std::uint64_t& total, std::uint64_t& free);
/// What CardKind found, in words: "exFAT", "FAT32", "not known".
const char* CardKindName(int kind);

/// (the tests: parts of a few bytes, in place of 4 GB)
void PartSizeForTests(std::uint64_t size);

} // namespace Parts
