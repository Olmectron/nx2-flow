// SPDX-License-Identifier: GPL-2.0-or-later

// Settings known to help one game: game.cfg's keys, with why and who found it, offered in the game's options
// (Troubleshooting > Recommended settings) and set only when the user says so. The menu has its own list (recommended.cpp,
// only what was seen to work, each with where it was seen); a file on the card, /nx2-flow/recommended.txt, adds to it or
// takes its place for a game, so a list can be shared and tried without a new menu:
//
//   # a comment
//   [01007ef00011e000]               the game's title id (16 hex digits)
//   name=The Legend of Zelda: Breath of the Wild
//   versions=1.6.0                   only for these versions (its display version; comma between them): left out, any
//   why=Its job queue's locks ...    shown before it is set
//   source=nxnative issue 251        who found it
//   set exorder=on                   a setting of game.cfg ("set <key>=<value>", one a line; "set <key>=" takes it away)

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace Flow {

inline constexpr const char* kRecommendedFile = "/nx2-flow/recommended.txt";

struct Recommended {
    std::string title_id;                                  // (lower case)
    std::string name, why, source;
    std::vector<std::string> versions;                     // (empty: any)
    std::vector<std::pair<std::string, std::string>> set;  // (game.cfg's key and value, in their order)
    bool from_card{};
};

/// The menu's own list, then the card's (a game in both: the card's).
std::vector<Recommended> RecommendedList();
/// What is known for a game of this title id and version (`version` empty: not known, every entry for it fits). Null: nothing.
const Recommended* RecommendedFor(const std::vector<Recommended>& list, const std::string& title_id, const std::string& version);
/// Reads a list in the card file's form (for the card's file, and for tests). `why` gets the first line it couldn't read.
std::vector<Recommended> ParseRecommended(const std::string& text, std::string* why = nullptr);

} // namespace Flow
