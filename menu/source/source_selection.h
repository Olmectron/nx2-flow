// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// 0: SD, 1: USB, 2: PC, 3: all enabled devices.
namespace Flow::SourceSelection {
constexpr bool Enabled(int source, bool usb, bool pc) {
    return source == 0 || (source == 1 && usb) || (source == 2 && pc) || (source == 3 && (usb || pc));
}
constexpr int Normalize(int source, int dir, bool usb, bool pc) {
    for (int i = 0; i < 4; ++i) {
        if (Enabled(source, usb, pc)) return source;
        source = (source + (dir < 0 ? 3 : 1)) % 4;
    }
    return 0;
}
constexpr int Next(int source, int dir, bool usb, bool pc) {
    return Normalize((source + (dir < 0 ? 3 : 1)) % 4, dir, usb, pc);
}
constexpr bool Usb(int source, bool enabled) { return source == 1 || (source == 3 && enabled); }
constexpr bool Pc(int source, bool enabled) { return source == 2 || (source == 3 && enabled); }
}
