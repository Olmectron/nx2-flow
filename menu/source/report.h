// SPDX-License-Identifier: GPL-2.0-or-later

// A game's report, for a bug report: one short text file with what is asked of every report (the game, its version, its
// settings, the menu's and the game loader's versions, how it ended) and the lines of its last logs that tell the most, made
// from the files the game loader and the start through LayeredFS leave in the game's folder. Its options' Troubleshooting >
// Make a report writes it in /nx2-flow/reports/.

#pragma once

#include <ctime>
#include <string>

#include "library.h"

namespace Flow {

inline constexpr const char* kReports = "/nx2-flow/reports";

/// The report's text. `started_by` is how the menu starts the game ("the game loader", "LayeredFS"); `now` when it is made.
std::string GameReportText(const Game& game, const std::string& started_by, std::time_t now);
/// The same, written in kReports as <title id>-<date>.txt: its path on the card, or empty (and `why`) when it couldn't be.
std::string WriteGameReport(const Game& game, const std::string& started_by, std::string& why);

} // namespace Flow
