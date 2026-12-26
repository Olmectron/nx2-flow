// SPDX-License-Identifier: GPL-2.0-or-later

// .pchtxt made into .ips (pchtxt.h). The form is IPSwitch's (github.com/3096/ipswitch, its example/README.md), with the
// @little-endian and @big-endian lines other readers of it take too.

#include "pchtxt.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include <sys/stat.h>

#include "library.h"

namespace Flow {
namespace {

std::string Trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return {};
    }
    const std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string Lower(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return s;
}

int HexDigit(char ch) {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    if (ch >= 'A' && ch <= 'F') {
        return ch - 'A' + 10;
    }
    return -1;
}

// (a number as the flag's value has it: hex with 0x, else decimal; a sign before it)
bool Number(const std::string& said, long long& out) {
    std::string s = Trim(said);
    bool minus = false;
    if (!s.empty() && (s[0] == '-' || s[0] == '+')) {
        minus = s[0] == '-';
        s = s.substr(1);
    }
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    const bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    const long long n = std::strtoll(hex ? s.c_str() + 2 : s.c_str(), &end, hex ? 16 : 10);
    if (!end || *end) {
        return false;
    }
    out = minus ? -n : n;
    return true;
}

// A patch's value: hex bytes, or a "string" with C's escapes.
bool Value(const std::string& said, std::vector<std::uint8_t>& out, bool reverse) {
    out.clear();
    if (said.size() >= 2 && said.front() == '"') {
        const std::size_t close = said.rfind('"');
        if (close == 0) {
            return false;
        }
        for (std::size_t k = 1; k < close; ++k) {
            char ch = said[k];
            if (ch == '\\' && k + 1 < close) {
                const char e = said[++k];
                ch = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == '0' ? '\0' : e;
            }
            out.push_back(static_cast<std::uint8_t>(ch));
        }
        return true;  // (a string is written as it reads, whatever the byte order said)
    }
    std::string hex;
    for (char ch : said) {
        if (ch == '/') {
            break;  // (a comment after the value)
        }
        if (ch != ' ' && ch != '\t') {
            hex += ch;
        }
    }
    if (hex.empty() || hex.size() % 2) {
        return false;
    }
    for (std::size_t k = 0; k < hex.size(); k += 2) {
        const int hi = HexDigit(hex[k]), lo = HexDigit(hex[k + 1]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        out.push_back(static_cast<std::uint8_t>(hi << 4 | lo));
    }
    if (reverse) {
        std::reverse(out.begin(), out.end());
    }
    return true;
}

void Put(std::vector<std::uint8_t>& to, std::uint64_t value, int bytes) {
    for (int k = bytes - 1; k >= 0; --k) {
        to.push_back(static_cast<std::uint8_t>(value >> (8 * k)));
    }
}

std::int64_t MTime(const std::string& card_path) {
    struct stat st {};
    return stat(OnCard(card_path).c_str(), &st) == 0 ? static_cast<std::int64_t>(st.st_mtime) : -1;
}

bool ReadText(const std::string& card_path, std::string& text) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return false;
    }
    char buf[4096];
    std::size_t n;
    text.clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && text.size() < (4u << 20)) {
        text.append(buf, n);
    }
    std::fclose(f);
    return true;
}

bool EndsWith(const std::string& s, const char* end) {
    const std::size_t n = std::strlen(end);
    return s.size() >= n && s.compare(s.size() - n, n, end) == 0;
}

} // namespace

bool PchtxtToIps(const std::string& text, PchtxtIps& out, std::string& why) {
    out = {};
    long long shift = 0;
    bool on = false, reverse = false;
    std::map<std::uint64_t, std::vector<std::uint8_t>> bytes;  // (by offset: a later patch of the same place wins)
    std::size_t from = 0;
    int line_no = 0;
    while (from <= text.size()) {
        std::size_t end = text.find('\n', from);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = Trim(text.substr(from, end - from));
        from = end + 1;
        ++line_no;
        if (line.empty() || line[0] == '/' || line[0] == '#' || line[0] == '[') {
            continue;
        }
        if (line[0] == '@') {
            const std::string low = Lower(line);
            if (low.rfind("@nsobid-", 0) == 0) {
                std::string id;
                for (char ch : low.substr(8)) {
                    if (HexDigit(ch) < 0) {
                        break;
                    }
                    id += ch;
                }
                if (id.empty()) {
                    why = "line " + std::to_string(line_no) + ": @nsobid- has no build id after it";
                    return false;
                }
                out.build_id = id;
            } else if (low.rfind("@flag", 0) == 0) {
                const std::string rest = Trim(line.substr(5));
                if (Lower(rest).rfind("offset_shift", 0) == 0 && !Number(rest.substr(12), shift)) {
                    why = "line " + std::to_string(line_no) + ": offset_shift's value can't be read";
                    return false;
                }
            } else if (low.rfind("@enabled", 0) == 0) {
                on = true;
            } else if (low.rfind("@disabled", 0) == 0) {
                on = false;
            } else if (low.rfind("@little-endian", 0) == 0) {
                reverse = true;
            } else if (low.rfind("@big-endian", 0) == 0) {
                reverse = false;
            } else if (low.rfind("@stop", 0) == 0) {
                break;
            }
            continue;  // (any other @: said to whoever reads the file, nothing to the patch)
        }
        if (!on) {
            continue;
        }
        const std::size_t gap = line.find_first_of(" \t");
        long long offset = 0;
        std::vector<std::uint8_t> value;
        if (gap == std::string::npos || !Number("0x" + line.substr(0, gap), offset) ||
            !Value(Trim(line.substr(gap + 1)), value, reverse) || value.empty()) {
            why = "line " + std::to_string(line_no) + " is not a patch: " + line.substr(0, 60);
            return false;
        }
        offset += shift;
        if (offset < 0 || offset > 0xFFFFFFFFll) {
            why = "line " + std::to_string(line_no) + ": its offset is outside a module";
            return false;
        }
        for (std::size_t k = 0; k < value.size(); ++k) {
            bytes[static_cast<std::uint64_t>(offset) + k] = {value[k]};
        }
        out.patches++;
    }
    if (out.build_id.empty()) {
        why = "it has no @nsobid- line: which module it is for isn't known";
        return false;
    }
    if (bytes.empty()) {
        why = "none of its patches is on (@enabled)";
        return false;
    }
    // (the bytes in runs, each run a record: at most 0xFFFF bytes; IPS32 when an offset doesn't fit in three bytes, or is
    // "EOF" itself, which an IPS reader takes for its end)
    std::vector<std::pair<std::uint64_t, std::vector<std::uint8_t>>> runs;
    for (const auto& [at, b] : bytes) {
        if (!runs.empty() && runs.back().first + runs.back().second.size() == at && runs.back().second.size() < 0xFFFF) {
            runs.back().second.push_back(b[0]);
        } else {
            runs.push_back({at, {b[0]}});
        }
    }
    for (const auto& run : runs) {
        if (run.first > 0xFFFFFF || run.first == 0x454F46) {
            out.ips32 = true;
        }
    }
    const char* head = out.ips32 ? "IPS32" : "PATCH";
    out.ips.assign(head, head + 5);
    for (const auto& [at, run] : runs) {
        Put(out.ips, at, out.ips32 ? 4 : 3);
        Put(out.ips, run.size(), 2);
        out.ips.insert(out.ips.end(), run.begin(), run.end());
    }
    const char* tail = out.ips32 ? "EEOF" : "EOF";
    out.ips.insert(out.ips.end(), tail, tail + std::strlen(tail));
    return true;
}

int MakePchtxtPatches(const std::string& patches_dir, std::vector<std::string>* said) {
    int made = 0;
    const auto look = [&](const std::string& dir) {
        std::vector<std::string> files;
        ListFolders(dir, &files);
        for (const std::string& name : files) {
            const bool off = EndsWith(Lower(name), ".pchtxt.off");
            if (!off && !EndsWith(Lower(name), ".pchtxt")) {
                continue;
            }
            const std::string path = dir + "/" + name;
            std::string text, why;
            PchtxtIps ips;
            if (!ReadText(path, text) || !PchtxtToIps(text, ips, why)) {
                if (said) {
                    said->push_back(path + ": " + (why.empty() ? std::string{"can't be read"} : why));
                }
                continue;
            }
            // (its .ips: on, or off as the folder is when the game's options turned it off; written again only when the
            // .pchtxt is newer. One of the other kind, .ips32 or .ips, of the same build id is taken out of the way)
            const std::string stem = dir + "/" + ips.build_id;
            const std::string kinds[2] = {stem + ".ips", stem + ".ips32"};
            const std::string& want = kinds[ips.ips32];
            const std::string& other = kinds[!ips.ips32];
            const bool now_off = off || (MTime(want) < 0 && MTime(want + ".off") >= 0) || (MTime(other) < 0 && MTime(other + ".off") >= 0);
            const std::string target = want + (now_off ? ".off" : "");
            const std::int64_t had = std::max(MTime(want), MTime(want + ".off"));
            if (had >= 0 && had >= MTime(path)) {
                continue;  // (made already, and the .pchtxt hasn't changed since)
            }
            std::remove(OnCard(now_off ? want : want + ".off").c_str());
            std::FILE* f = std::fopen(OnCard(target).c_str(), "wb");
            bool ok = f && std::fwrite(ips.ips.data(), 1, ips.ips.size(), f) == ips.ips.size();
            if (f && std::fclose(f) != 0) {
                ok = false;
            }
            if (!ok) {
                std::remove(OnCard(target).c_str());  // (half a patch is worse than none)
                if (said) {
                    said->push_back(path + ": could not write " + target);
                }
                continue;
            }
            made++;
            if (said) {
                said->push_back(path + ": made " + target + " (" + std::to_string(ips.patches) + " patches)");
            }
        }
    };
    look(patches_dir);
    for (const std::string& sub : ListFolders(patches_dir)) {
        if (!sub.empty() && sub[0] != '.') {
            look(patches_dir + "/" + sub);
        }
    }
    return made;
}

} // namespace Flow
