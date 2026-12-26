// SPDX-License-Identifier: GPL-2.0-or-later

// A game's .pchtxt patches (IPSwitch's text form, the one most code patches are shared in: 60 fps, resolution...) made into the
// .ips files the game loader and kaiHEN read. The menu makes them, beside the .pchtxt, in the game's exefs_patches/ folders
// when the game's options are opened and as it starts, so a .pchtxt copied to the card works as it is: no PC needed.
//
// What the form says, as IPSwitch reads it:
//   @nsobid-<build id>          the module the patch is for: the .ips is named by it
//   @flag offset_shift <n>      added to every offset after it (0x100 in most files: their offsets are of the code, an IPS's of the NSO)
//   @little-endian / @big-endian  a hex value's bytes reversed (little) or as written (big, the default)
//   @enabled / @disabled        the lines after it are patches, or are left out (the author's choice of what is on)
//   @stop                       nothing after it is read
//   <offset> <value>            a patch: offset in hex, value in hex bytes or a "string" (\n, \0, \\, \" in it)
//   // ...                      a comment (and anything else: @flag print_values, @flag debug_info...)

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Flow {

struct PchtxtIps {
    std::string build_id;            // (lower case hex, as the file has it)
    std::vector<std::uint8_t> ips;   // (an IPS file, or an IPS32 one when an offset needs it)
    bool ips32{};
    int patches{};                   // (lines of patch that are on)
};

/// The IPS of a .pchtxt's text. False, with `why`, when it has no @nsobid, a line it can't read, or no patch that is on.
bool PchtxtToIps(const std::string& text, PchtxtIps& out, std::string& why);

/// Every .pchtxt of an exefs_patches folder (in it, and one folder deep) made into <build id>.ips or .ips32 beside it, when
/// that is missing or older than the .pchtxt. One that is off (".off" after its name, as the game's options turn a folder off)
/// stays off: it is written as that. Returns how many were made; `said` gets a line for each made or refused.
int MakePchtxtPatches(const std::string& patches_dir, std::vector<std::string>* said = nullptr);

} // namespace Flow
