// SPDX-License-Identifier: GPL-2.0-or-later

#include "parts.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#else
#include <sys/statvfs.h>
#include <unistd.h>
#endif

namespace Parts {
namespace {

using u64 = std::uint64_t;

std::mutex g_mutex;
Progress g_progress;
std::atomic<u64> g_done{0};
std::thread g_thread;
u64 g_part = kPartSize; // (smaller only in the tests)

void Stage(const std::string& text) {
    std::lock_guard lock{g_mutex};
    g_progress.stage = text;
}

// ---------------------------------------------------------------------------------------------
// Files, the same on the console and on a PC

bool Exists(const std::string& path, u64* size = nullptr) {
#ifdef _WIN32
    struct _stati64 st;
    if (_stati64(path.c_str(), &st) != 0) {
        return false;
    }
#else
    struct stat st;
    if (stat(path.c_str(), &st) != 0) {
        return false;
    }
#endif
    if (size) {
        *size = static_cast<u64>(st.st_size);
    }
    return true;
}

u64 SizeOf(const std::string& path) {
    u64 size = 0;
    return Exists(path, &size) ? size : 0;
}

bool Seek(std::FILE* f, u64 at) {
#ifdef _WIN32
    return _fseeki64(f, static_cast<long long>(at), SEEK_SET) == 0;
#else
    return fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
}

bool SetSize(std::FILE* f, u64 size) {
    std::fflush(f);
#ifdef _WIN32
    return _chsize_s(_fileno(f), static_cast<long long>(size)) == 0;
#else
    return ftruncate(fileno(f), static_cast<off_t>(size)) == 0;
#endif
}

/// Written to the card for good before what follows is done: the file's buffers, then the card's.
bool Sync(std::FILE* f) {
    if (std::fflush(f) != 0) {
        return false;
    }
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}

/// A file's length made `size` (shorter only).
bool Shorten(const std::string& path, u64 size) {
    std::FILE* f = std::fopen(path.c_str(), "r+b");
    if (!f) {
        return false;
    }
    const bool ok = SetSize(f, size) && Sync(f);
    return std::fclose(f) == 0 && ok;
}

/// A file renamed, over one of that name if there is one.
bool Rename(const std::string& from, const std::string& to) {
    if (from == to) {
        return true;
    }
    if (Exists(to)) {
        std::remove(to.c_str());
    }
    return std::rename(from.c_str(), to.c_str()) == 0;
}

u64 FreeOn(const std::string& path) {
#ifdef _WIN32
    (void)path;
    return 1ull << 50;
#else
    struct statvfs st;
    const std::string folder = path.substr(0, path.rfind('/') + 1);
    if (statvfs(folder.c_str(), &st) != 0) {
        return 1ull << 50; // (not told: not in the way)
    }
    return static_cast<u64>(st.f_bavail) * st.f_frsize;
#endif
}

/// `n` bytes of `from`, from `at`, added to the end of `to` (open for writing at its end).
bool CopyBytes(std::FILE* from, u64 at, u64 n, std::FILE* to, std::string& error) {
    static std::vector<unsigned char> buffer(4 << 20);
    if (!Seek(from, at)) {
        error = "the file couldn't be read";
        return false;
    }
    while (n) {
        const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, buffer.size()));
        if (std::fread(buffer.data(), 1, take, from) != take) {
            error = "the file couldn't be read";
            return false;
        }
        if (std::fwrite(buffer.data(), 1, take, to) != take) {
            error = "the card couldn't be written (is it full?)";
            return false;
        }
        n -= take;
        g_done += take;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------
// The journal: lines of key=value ("part" once for each part of a join, its path, a tab and its size)

struct Work {
    bool join{};
    std::string whole;
    u64 size{};                   // (a cut: the whole file's)
    std::vector<Nup::Part> parts; // (a join: the parts, as they were)
};

bool WriteJournal(const std::string& journal, const Work& w) {
    std::FILE* f = std::fopen(journal.c_str(), "wb");
    if (!f) {
        return false;
    }
    std::fprintf(f, "op=%s\nwhole=%s\nsize=%llu\n", w.join ? "join" : "split", w.whole.c_str(), static_cast<unsigned long long>(w.size));
    for (const Nup::Part& p : w.parts) {
        std::fprintf(f, "part=%s\t%llu\n", p.path.c_str(), static_cast<unsigned long long>(p.size));
    }
    const bool ok = Sync(f);
    return std::fclose(f) == 0 && ok;
}

bool ReadJournal(const std::string& journal, Work& w) {
    std::FILE* f = std::fopen(journal.c_str(), "rb");
    if (!f) {
        return false;
    }
    char line[2048];
    bool op = false;
    while (std::fgets(line, sizeof line, f)) {
        std::string text = line;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        const std::size_t eq = text.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = text.substr(0, eq), value = text.substr(eq + 1);
        if (key == "op") {
            w.join = value == "join";
            op = value == "join" || value == "split";
        } else if (key == "whole") {
            w.whole = value;
        } else if (key == "size") {
            w.size = std::strtoull(value.c_str(), nullptr, 10);
        } else if (key == "part") {
            const std::size_t tab = value.rfind('\t');
            if (tab != std::string::npos) {
                w.parts.push_back({value.substr(0, tab), std::strtoull(value.c_str() + tab + 1, nullptr, 10)});
            }
        }
    }
    std::fclose(f);
    return op && !w.whole.empty() && (w.join ? w.parts.size() >= 2 : w.size > g_part);
}

std::string PartName(const std::string& whole, u64 k) {
    char end[8];
    std::snprintf(end, sizeof end, ".%03u", static_cast<unsigned>(k));
    return whole + end;
}

// ---------------------------------------------------------------------------------------------
// The work itself: both can be run again from any point they were cut short at, and end where a whole run ends

bool RunSplit(const Work& w, std::string& error) {
    const u64 n = (w.size + g_part - 1) / g_part;
    const std::string first = PartName(w.whole, 1);
    if (Exists(w.whole) && !Rename(w.whole, first)) {
        error = "the file couldn't be renamed";
        return false;
    }
    if (!Exists(first)) {
        error = "its first part isn't there";
        return false;
    }
    {
        std::lock_guard lock{g_mutex};
        g_progress.total = w.size - g_part;
    }
    for (u64 k = n; k >= 2; --k) {
        const u64 at = (k - 1) * g_part;
        const u64 now = SizeOf(first);
        g_done = w.size - now; // (what is in later parts already)
        if (now <= at) {
            continue; // (this part was made before the work was cut short)
        }
        Stage("Making part " + std::to_string(k) + " of " + std::to_string(n));
        const std::string part = PartName(w.whole, k), work = part + ".tmp";
        std::FILE* from = std::fopen(first.c_str(), "rb");
        std::FILE* to = from ? std::fopen(work.c_str(), "wb") : nullptr;
        bool ok = from && to && CopyBytes(from, at, now - at, to, error) && Sync(to);
        if (from) {
            std::fclose(from);
        }
        if (to && std::fclose(to) != 0) {
            ok = false;
        }
        if (!ok) {
            std::remove(work.c_str());
            if (error.empty()) {
                error = "part " + std::to_string(k) + " couldn't be made (is the card full?)";
            }
            return false;
        }
        if (!Rename(work, part) || !Shorten(first, at)) {
            error = "part " + std::to_string(k) + " couldn't be put in place";
            return false;
        }
    }
    g_done = w.size - g_part;
    return true;
}

bool RunJoin(const Work& w, std::string& error) {
    const std::string& first = w.parts[0].path;
    u64 total = 0;
    for (const Nup::Part& p : w.parts) {
        total += p.size;
    }
    {
        std::lock_guard lock{g_mutex};
        g_progress.total = total - w.parts[0].size;
    }
    if (!Exists(first)) {
        if (Exists(w.whole) && SizeOf(w.whole) == total) {
            return true; // (it was all done but the journal's taking off)
        }
        error = "its first part isn't there";
        return false;
    }
    u64 base = w.parts[0].size;
    for (std::size_t k = 1; k < w.parts.size(); ++k) {
        const Nup::Part& p = w.parts[k];
        g_done = base - w.parts[0].size;
        if (Exists(p.path)) {
            Stage("Adding part " + std::to_string(k + 1) + " of " + std::to_string(w.parts.size()));
            const u64 now = SizeOf(first);
            if (now < base) {
                error = "its first part is shorter than it should be: nothing more was done";
                return false;
            }
            if (now > base && !Shorten(first, base)) { // (an earlier try at this part, cut short)
                error = "the first part couldn't be made right again";
                return false;
            }
            std::FILE* from = std::fopen(p.path.c_str(), "rb");
            std::FILE* to = from ? std::fopen(first.c_str(), "r+b") : nullptr;
            bool ok = from && to && Seek(to, base) && CopyBytes(from, 0, p.size, to, error) && Sync(to);
            if (from) {
                std::fclose(from);
            }
            if (to && std::fclose(to) != 0) {
                ok = false;
            }
            if (!ok) {
                if (error.empty()) {
                    error = "part " + std::to_string(k + 1) + " couldn't be added (is the card full, or of the FAT32 kind?)";
                }
                Shorten(first, base);
                return false;
            }
            if (std::remove(p.path.c_str()) != 0) {
                error = "part " + std::to_string(k + 1) + " couldn't be deleted once added";
                return false;
            }
        }
        base += p.size;
    }
    if (SizeOf(first) != total) {
        error = "the joined file isn't as large as its parts were";
        return false;
    }
    if (!Rename(first, w.whole)) {
        error = "the joined file couldn't be given its name";
        return false;
    }
    g_done = total - w.parts[0].size;
    return true;
}

void Run(Work w, std::string journal) {
    std::string error;
    const bool ok = w.join ? RunJoin(w, error) : RunSplit(w, error);
    if (ok) {
        std::remove(journal.c_str());
    }
    std::lock_guard lock{g_mutex};
    g_progress.running = false;
    g_progress.finished = true;
    g_progress.done = g_done;
    g_progress.error = ok ? std::string{} : error;
    g_progress.result = ok ? (w.join ? w.whole : PartName(w.whole, 1)) : std::string{};
    g_progress.stage = ok ? "Done" : "Stopped";
}

bool Begin(Work w, const std::string& journal, std::string& error) {
    std::lock_guard lock{g_mutex};
    if (g_progress.running) {
        error = "another file is being cut or joined";
        return false;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    g_progress = Progress{};
    g_progress.running = true;
    g_progress.joining = w.join;
    g_progress.stage = w.join ? "Joining the parts" : "Cutting the file in parts";
    g_done = 0;
    g_thread = std::thread{Run, std::move(w), journal};
    return true;
}

} // namespace

bool StartSplit(const std::string& whole, const std::string& journal, std::string& error) {
    Work w;
    w.whole = whole;
    if (!Exists(whole, &w.size)) {
        error = "the file isn't there";
        return false;
    }
    if (w.size <= g_part) {
        error = "it is under 4 GB: a card of any kind takes it whole";
        return false;
    }
    if (FreeOn(whole) < std::min(g_part, w.size - g_part) + (64ull << 20)) {
        error = "the card hasn't room for one part (" + std::to_string(g_part >> 20) + " MB) besides the file";
        return false;
    }
    if (Exists(PartName(whole, 1))) {
        error = "a file named as its first part is there already";
        return false;
    }
    if (!WriteJournal(journal, w)) {
        error = "what is to be done couldn't be written down first (" + journal + ")";
        return false;
    }
    return Begin(std::move(w), journal, error);
}

bool StartJoin(const std::vector<Nup::Part>& parts, const std::string& journal, std::string& error) {
    if (parts.size() < 2) {
        error = "it isn't in parts";
        return false;
    }
    Work w;
    w.join = true;
    w.parts = parts;
    w.whole = Nup::WholeName(parts);
    if (w.whole.empty()) {
        error = "the whole file's name can't be told from its parts' names";
        return false;
    }
    if (w.whole != parts[0].path && Exists(w.whole)) {
        error = "a file of its whole name is there already";
        return false;
    }
    u64 total = 0, largest = 0;
    for (std::size_t k = 0; k < parts.size(); ++k) {
        total += parts[k].size;
        if (k) {
            largest = std::max(largest, parts[k].size);
        }
    }
    if (total >= (4ull << 30) && CardKind(parts[0].path.substr(0, parts[0].path.rfind('/'))) == 1) {
        error = "the card is of the FAT32 kind: it takes no file of 4 GB or more";
        return false;
    }
    if (FreeOn(parts[0].path) < largest + (64ull << 20)) {
        error = "the card hasn't room for its largest part besides the parts (" + std::to_string(largest >> 20) + " MB)";
        return false;
    }
    if (!WriteJournal(journal, w)) {
        error = "what is to be done couldn't be written down first (" + journal + ")";
        return false;
    }
    return Begin(std::move(w), journal, error);
}

bool Resume(const std::string& journal, std::string& error) {
    Work w;
    if (!Exists(journal)) {
        return false;
    }
    if (!ReadJournal(journal, w)) {
        error = "the unfinished work's note can't be read (" + journal + ")";
        return false;
    }
    return Begin(std::move(w), journal, error);
}

std::string Pending(const std::string& journal) {
    Work w;
    return Exists(journal) && ReadJournal(journal, w) ? w.whole : std::string{};
}

Progress Look() {
    std::lock_guard lock{g_mutex};
    Progress p = g_progress;
    p.done = g_done;
    return p;
}

void Clear() {
    std::lock_guard lock{g_mutex};
    if (!g_progress.running) {
        if (g_thread.joinable()) {
            g_thread.join();
        }
        g_progress = Progress{};
    }
}

int CardKind(const std::string& folder) {
    static int known = -1;
    if (known >= 0) {
        return known;
    }
#ifdef _WIN32
    (void)folder;
    known = 2; // (a PC's disk: the previews)
#else
    const std::string probe = folder + "/.nx2-flow-size-probe";
    bool took = false;
    if (std::FILE* f = std::fopen(probe.c_str(), "wb")) {
        took = SetSize(f, 4ull << 30);
        std::fclose(f);
        std::remove(probe.c_str());
    }
    known = took ? 2 : FreeOn(probe) > (4ull << 30) + (256ull << 20) ? 1 : 0;
    if (known == 0) {
        known = -1; // (asked again later: there may be room then)
        return 0;
    }
#endif
    return known;
}

void CardSpace(const std::string& path, std::uint64_t& total, std::uint64_t& free) {
    total = free = 0;
#ifndef _WIN32
    struct statvfs st;
    if (statvfs(path.c_str(), &st) == 0) {
        total = static_cast<u64>(st.f_blocks) * st.f_frsize;
        free = static_cast<u64>(st.f_bavail) * st.f_frsize;
    }
#else
    (void)path;
#endif
}

void PartSizeForTests(std::uint64_t size) {
    g_part = size;
}

const char* CardKindName(int kind) {
    return kind == 2 ? "exFAT" : kind == 1 ? "FAT32" : "not known";
}

} // namespace Parts
