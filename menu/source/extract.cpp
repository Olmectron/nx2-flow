// SPDX-License-Identifier: GPL-2.0-or-later

// A container's game unpacked into a game folder (extract.h). The console's own: it needs zstd (a NUP's files) and the
// console's AES (an NSP's). The layouts are the ones nx2-layered's tools read on a PC: tools/nup.py (a NUP and the RomFS image
// made of loose files) and tools/nsp.py (an NSP opened with the console's keys).

#include "extract.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <switch.h>

#include "lz4b.h"
#include "zstd.h"
#include "kind.h"

namespace Extract {
namespace {

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

u32 Rd32(const u8* p) {
    return static_cast<u32>(p[0]) | static_cast<u32>(p[1]) << 8 | static_cast<u32>(p[2]) << 16 | static_cast<u32>(p[3]) << 24;
}
u64 Rd64(const u8* p) {
    return static_cast<u64>(Rd32(p)) | static_cast<u64>(Rd32(p + 4)) << 32;
}
void Wr32(u8* p, u32 v) {
    for (int k = 0; k < 4; ++k) {
        p[k] = static_cast<u8>(v >> (8 * k));
    }
}
void Wr64(u8* p, u64 v) {
    Wr32(p, static_cast<u32>(v));
    Wr32(p + 4, static_cast<u32>(v >> 32));
}

// ---------------------------------------------------------------------------------------------
// What the thread is doing, for Look()

std::mutex g_mutex;
Progress g_progress;
std::atomic<u64> g_done{0};
std::atomic<bool> g_cancel{false};
std::atomic<bool> g_romfs_always_parts{false};
std::thread g_thread;

/// A part of a romfs.bin written in parts: the most under 4 GB that is a whole number of any card's clusters, as Transfer's.
constexpr std::uint64_t kRomfsPart = 0xFFFF0000ull;
constexpr int kRomfsMostParts = 64; // (kaiHEN's own limit)

void Stage(const std::string& text) {
    std::lock_guard lock{g_mutex};
    g_progress.stage = text;
}

constexpr std::size_t kBlock = 1 << 20;
const char* const kModules[] = {"rtld", "main", "subsdk0", "subsdk1", "subsdk2", "subsdk3", "subsdk4", "subsdk5", "subsdk6",
                                "subsdk7", "subsdk8", "subsdk9", "sdk"};

std::string Parent(const std::string& path) {
    return path.substr(0, path.rfind('/'));
}

void RemoveTree(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) {
        return;
    }
    if (!S_ISDIR(st.st_mode)) {
        std::remove(path.c_str());
        return;
    }
    for (int guard = 0; guard < 1 << 20; ++guard) { // (one entry at a time: a folder isn't changed while it is read)
        DIR* d = opendir(path.c_str());
        if (!d) {
            break;
        }
        std::string next;
        while (const dirent* e = readdir(d)) {
            if (std::strcmp(e->d_name, ".") != 0 && std::strcmp(e->d_name, "..") != 0) {
                next = path + "/" + e->d_name;
                break;
            }
        }
        closedir(d);
        if (next.empty()) {
            break;
        }
        RemoveTree(next);
    }
    rmdir(path.c_str());
}

/// A file being written, a block at a time: one file, or (OpenParts) a folder of parts named 00, 01, ... each `part` bytes but
/// the last, which is what kaiHEN reads as one romfs.bin.
class Out {
public:
    bool Open(const std::string& path) {
        f = std::fopen(path.c_str(), "wb");
        if (f) {
            std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
        }
        return f != nullptr;
    }
    bool OpenParts(const std::string& folder, u64 part) {
        if (mkdir(folder.c_str(), 0777) != 0) {
            return false;
        }
        dir = folder;
        part_size = part;
        index = 0;
        return OpenNext();
    }
    bool Write(const void* data, std::size_t n) {
        if (!f) {
            return false;
        }
        const u8* p = static_cast<const u8*>(data);
        while (n) {
            std::size_t take = n;
            if (part_size) {
                if (in_part == part_size) { // (this part is full: the next, only now that there is more to write)
                    const bool closed = std::fclose(f) == 0;
                    f = nullptr;
                    if (!closed || !OpenNext()) {
                        return false;
                    }
                }
                take = static_cast<std::size_t>(std::min<u64>(n, part_size - in_part));
            }
            if (std::fwrite(p, 1, take, f) != take) {
                return false;
            }
            in_part += take;
            written += take;
            g_done += take;
            p += take;
            n -= take;
        }
        return true;
    }
    bool Zeros(u64 n) {
        static const u8 zero[0x1000] = {};
        while (n) {
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, sizeof zero));
            if (!Write(zero, take)) {
                return false;
            }
            n -= take;
        }
        return true;
    }
    bool Close() {
        const bool ok = f && std::fclose(f) == 0;
        f = nullptr;
        return ok;
    }
    ~Out() {
        if (f) {
            std::fclose(f);
        }
    }
    u64 written{};

private:
    bool OpenNext() {
        if (index >= kRomfsMostParts) {
            return false;
        }
        char name[16];
        std::snprintf(name, sizeof name, "%02d", index++);
        in_part = 0;
        return Open(dir + "/" + name);
    }

    std::FILE* f{};
    std::string dir;
    u64 part_size{}, in_part{};
    int index{};
};

bool WriteSmall(const std::string& path, const void* data, std::size_t n) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = std::fwrite(data, 1, n, f) == n;
    return std::fclose(f) == 0 && ok;
}

// ---------------------------------------------------------------------------------------------
// A RomFS image of loose files (tools/nup.py's RomFS): the header, the files' bytes each at a multiple of 16, then the four
// tables (folders and files by hash, and their entries).

struct RomFile {
    std::string name;
    u64 size;
    u32 source; // What gives its bytes (the caller's number).
};

struct RomDir {
    std::string name;
    int parent{};
    std::vector<int> subs;
    std::vector<RomFile> files;
};

struct RomLayout {
    std::vector<u8> head;           // 0x200 bytes
    std::vector<u8> tail;           // after the files' bytes: the padding, then the tables
    struct Piece {
        u32 source;
        u64 offset, size;           // in the data
    };
    std::vector<Piece> order;
    u64 size{};                     // the whole image
};

u32 NameHash(u32 parent, const std::string& name) {
    u32 h = parent ^ 123456789u;
    for (const char ch : name) {
        h = (h >> 5) | (h << 27);
        h ^= static_cast<u8>(ch);
    }
    return h;
}

u32 Buckets(u32 n) {
    if (n < 3) {
        return 3;
    }
    if (n < 19) {
        return n | 1;
    }
    const auto divisible = [](u32 v) {
        for (u32 p : {2u, 3u, 5u, 7u, 11u, 13u, 17u}) {
            if (v % p == 0) {
                return true;
            }
        }
        return false;
    };
    while (divisible(n)) {
        ++n;
    }
    return n;
}

/// files: path ("a/b/c.bin") -> (size, source). False when a file and a folder have one name.
bool LayOut(const std::map<std::string, std::pair<u64, u32>>& files, RomLayout& out, std::string& error) {
    struct Node {
        std::map<std::string, std::unique_ptr<Node>> dirs;
        std::map<std::string, std::pair<u64, u32>> files;
    };
    Node root;
    for (const auto& [path, entry] : files) {
        Node* d = &root;
        std::size_t at = 0;
        for (;;) {
            const std::size_t slash = path.find('/', at);
            if (slash == std::string::npos) {
                const std::string name = path.substr(at);
                if (d->dirs.count(name)) {
                    error = path + ": file and folder share the same name";
                    return false;
                }
                d->files[name] = entry;
                break;
            }
            const std::string name = path.substr(at, slash - at);
            if (d->files.count(name)) {
                error = path + ": file and folder share the same name";
                return false;
            }
            auto& next = d->dirs[name];
            if (!next) {
                next = std::make_unique<Node>();
            }
            d = next.get();
            at = slash + 1;
        }
    }
    // the folders in the order met, breadth first, each one's in the order of their names
    std::vector<RomDir> dirs(1);
    std::vector<const Node*> nodes{&root};
    for (std::size_t k = 0; k < nodes.size(); ++k) {
        const Node* n = nodes[k];
        for (const auto& [name, child] : n->dirs) {
            RomDir d;
            d.name = name;
            d.parent = static_cast<int>(k);
            dirs.push_back(std::move(d));
            dirs[k].subs.push_back(static_cast<int>(dirs.size()) - 1);
            nodes.push_back(child.get());
        }
        for (const auto& [name, entry] : n->files) {
            dirs[k].files.push_back({name, entry.first, entry.second});
        }
    }
    const auto pad4 = [](u64 n) { return (n + 3) & ~u64{3}; };
    std::vector<u32> dir_at(dirs.size());
    u32 at = 0;
    for (std::size_t k = 0; k < dirs.size(); ++k) {
        dir_at[k] = at;
        at += static_cast<u32>(0x18 + pad4(dirs[k].name.size()));
    }
    const u32 dirs_size = at;
    std::vector<std::vector<u32>> file_at(dirs.size());
    std::vector<std::vector<u64>> file_off(dirs.size());
    at = 0;
    u64 data = 0;
    std::size_t nfiles = 0;
    for (std::size_t k = 0; k < dirs.size(); ++k) {
        for (const RomFile& f : dirs[k].files) {
            data = (data + 15) & ~u64{15};
            file_at[k].push_back(at);
            file_off[k].push_back(data);
            out.order.push_back({f.source, data, f.size});
            at += static_cast<u32>(0x20 + pad4(f.name.size()));
            data += f.size;
            ++nfiles;
        }
    }
    const u32 files_size = at;
    constexpr u32 kNone = 0xFFFFFFFF;
    std::vector<u32> dir_hash(Buckets(static_cast<u32>(dirs.size())), kNone), file_hash(Buckets(static_cast<u32>(nfiles)), kNone);
    std::vector<u8> dir_table(dirs_size), file_table(files_size);
    for (std::size_t k = 0; k < dirs.size(); ++k) {
        const RomDir& d = dirs[k];
        u32 sibling = kNone;
        if (k) {
            const auto& sibs = dirs[static_cast<std::size_t>(d.parent)].subs;
            const auto it = std::find(sibs.begin(), sibs.end(), static_cast<int>(k));
            if (it + 1 != sibs.end()) {
                sibling = dir_at[static_cast<std::size_t>(*(it + 1))];
            }
        }
        const u32 parent_at = dir_at[static_cast<std::size_t>(d.parent)];
        const u32 h = NameHash(parent_at, d.name) % static_cast<u32>(dir_hash.size());
        u8* e = dir_table.data() + dir_at[k];
        Wr32(e, parent_at);
        Wr32(e + 4, sibling);
        Wr32(e + 8, d.subs.empty() ? kNone : dir_at[static_cast<std::size_t>(d.subs[0])]);
        Wr32(e + 12, d.files.empty() ? kNone : file_at[k][0]);
        Wr32(e + 16, dir_hash[h]);
        Wr32(e + 20, static_cast<u32>(d.name.size()));
        std::memcpy(e + 0x18, d.name.data(), d.name.size());
        dir_hash[h] = dir_at[k];
        for (std::size_t j = 0; j < d.files.size(); ++j) {
            const RomFile& f = d.files[j];
            const u32 fh = NameHash(dir_at[k], f.name) % static_cast<u32>(file_hash.size());
            u8* fe = file_table.data() + file_at[k][j];
            Wr32(fe, dir_at[k]);
            Wr32(fe + 4, j + 1 < d.files.size() ? file_at[k][j + 1] : kNone);
            Wr64(fe + 8, file_off[k][j]);
            Wr64(fe + 16, f.size);
            Wr32(fe + 24, file_hash[fh]);
            Wr32(fe + 28, static_cast<u32>(f.name.size()));
            std::memcpy(fe + 0x20, f.name.data(), f.name.size());
            file_hash[fh] = file_at[k][j];
        }
    }
    const u64 tables_at = (0x200 + data + 15) & ~u64{15};
    std::vector<u8> parts[4];
    parts[0].resize(dir_hash.size() * 4);
    for (std::size_t k = 0; k < dir_hash.size(); ++k) {
        Wr32(parts[0].data() + 4 * k, dir_hash[k]);
    }
    parts[1] = std::move(dir_table);
    parts[2].resize(file_hash.size() * 4);
    for (std::size_t k = 0; k < file_hash.size(); ++k) {
        Wr32(parts[2].data() + 4 * k, file_hash[k]);
    }
    parts[3] = std::move(file_table);
    out.head.assign(0x200, 0);
    Wr64(out.head.data(), 0x50);
    u64 where = tables_at;
    for (int k = 0; k < 4; ++k) {
        Wr64(out.head.data() + 8 + 16 * k, where);
        Wr64(out.head.data() + 16 + 16 * k, parts[k].size());
        where += parts[k].size();
    }
    Wr64(out.head.data() + 0x48, 0x200);
    out.tail.assign(tables_at - 0x200 - data, 0);
    for (auto& p : parts) {
        out.tail.insert(out.tail.end(), p.begin(), p.end());
    }
    out.size = where;
    return true;
}

// ---------------------------------------------------------------------------------------------
// A NUP container's files (tools/nup.py's Nup)

struct NupFile {
    u32 name_off, name_len;
    u64 size, at, kept;
    u8 digest[32];
    u8 codec;
};

struct NupPackage {
    u64 title;
    u32 root, exefs, romfs, version;
    int kind;
};

struct NupToc {
    std::vector<NupPackage> packages;
    std::vector<u8> toc;
    u64 ndirs{}, nfiles{};
    std::size_t dirs_at{}, files_at{}, children_at{}, pool_at{}, pool_size{};

    std::string Name(u32 off, u32 len) const {
        if (off + static_cast<u64>(len) > pool_size) {
            return {};
        }
        return std::string{reinterpret_cast<const char*>(toc.data() + pool_at + off), len};
    }
    NupFile File(u64 k) const {
        const u8* p = toc.data() + files_at + 0x50 * k;
        NupFile f;
        f.name_off = Rd32(p);
        f.name_len = Rd32(p + 4);
        f.size = Rd64(p + 8);
        f.at = Rd64(p + 16);
        f.kept = Rd64(p + 24);
        std::memcpy(f.digest, p + 0x20, 32);
        f.codec = p[0x40];
        return f;
    }
    /// Every file under a folder: its path from there, its number.
    bool Walk(u32 dir, const std::string& prefix, std::vector<std::pair<std::string, u64>>& out, int depth = 0) const {
        if (dir >= ndirs || depth > 64) {
            return false;
        }
        const u8* d = toc.data() + dirs_at + 0x18 * dir;
        const u32 first = Rd32(d + 8), count = Rd32(d + 12);
        if (children_at + 4 * (static_cast<u64>(first) + count) > toc.size()) {
            return false;
        }
        for (u32 k = 0; k < count; ++k) {
            const u32 node = Rd32(toc.data() + children_at + 4 * (first + k));
            if (node < ndirs) {
                const u8* sub = toc.data() + dirs_at + 0x18 * node;
                if (!Walk(node, prefix + Name(Rd32(sub), Rd32(sub + 4)) + "/", out, depth + 1)) {
                    return false;
                }
            } else if (node - ndirs < nfiles) {
                const NupFile f = File(node - ndirs);
                out.emplace_back(prefix + Name(f.name_off, f.name_len), node - ndirs);
            } else {
                return false;
            }
        }
        return true;
    }
};

bool ReadToc(Nup::Reader& r, NupToc& t, std::string& error) {
    u8 head[0x80];
    if (!r.ReadAt(0, head, sizeof head) || std::memcmp(head, "NUP\x01", 4) != 0) {
        error = "not a valid NUP archive";
        return false;
    }
    const u64 toc_at = Rd64(head + 8), toc_size = Rd64(head + 16);
    if (toc_size < 0x30 || toc_size > (512u << 20)) {
        error = "unsupported or damaged NUP table of contents";
        return false;
    }
    t.toc.resize(toc_size);
    if (!r.ReadAt(toc_at, t.toc.data(), t.toc.size()) || std::memcmp(t.toc.data(), "TOC\x01", 4) != 0) {
        error = "could not read NUP table of contents";
        return false;
    }
    const u8* p = t.toc.data();
    const u32 n = Rd32(p + 4);
    t.ndirs = Rd64(p + 8);
    t.nfiles = Rd64(p + 16);
    t.pool_at = static_cast<std::size_t>(Rd64(p + 24));
    t.pool_size = static_cast<std::size_t>(Rd64(p + 32));
    t.dirs_at = 0x30 + 0x40 * static_cast<std::size_t>(n);
    t.files_at = t.dirs_at + 0x18 * t.ndirs;
    t.children_at = t.files_at + 0x50 * t.nfiles;
    if (n == 0 || n > 256 || t.children_at > t.toc.size() || t.pool_at + t.pool_size > t.toc.size()) {
        error = "unsupported or damaged NUP table of contents";
        return false;
    }
    for (u32 k = 0; k < n; ++k) {
        const u8* q = p + 0x30 + 0x40 * k;
        t.packages.push_back({Rd64(q), Rd32(q + 8), Rd32(q + 12), Rd32(q + 16), Rd32(q + 20), q[0x18]});
    }
    return true;
}

/// A NUP file's bytes, unpacked, given to `write` (a piece at a time) and checked against its sum.
template <class W>
bool DecodeNupFile(Nup::Reader& r, const NupFile& f, W&& write, std::string& error, const std::string& name) {
    Sha256Context sha;
    sha256ContextCreate(&sha);
    static std::vector<u8> in(kBlock), plain(kBlock);
    u64 got = 0;
    if (f.codec == 0) {
        for (u64 at = 0; at < f.kept; at += kBlock) {
            if (g_cancel) {
                error = "stopped";
                return false;
            }
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(kBlock, f.kept - at));
            if (!r.ReadAt(f.at + at, in.data(), take)) {
                error = "could not read " + name + " from archive";
                return false;
            }
            sha256ContextUpdate(&sha, in.data(), take);
            if (!write(in.data(), take)) {
                error = "could not write " + name + " (check free SD card space)";
                return false;
            }
            got += take;
        }
    } else if (f.codec == 1) {
        ZSTD_DStream* z = ZSTD_createDStream();
        ZSTD_initDStream(z);
        bool ok = true;
        for (u64 at = 0; at < f.kept && ok;) {
            if (g_cancel) {
                error = "stopped";
                ok = false;
                break;
            }
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(kBlock, f.kept - at));
            if (!r.ReadAt(f.at + at, in.data(), take)) {
                error = "could not read " + name + " from archive";
                ok = false;
                break;
            }
            at += take;
            ZSTD_inBuffer zin{in.data(), take, 0};
            while (zin.pos < zin.size) {
                ZSTD_outBuffer zout{plain.data(), plain.size(), 0};
                const std::size_t rc = ZSTD_decompressStream(z, &zout, &zin);
                if (ZSTD_isError(rc)) {
                    error = name + ": Zstandard decompression failed (corrupt archive)";
                    ok = false;
                    break;
                }
                sha256ContextUpdate(&sha, plain.data(), zout.pos);
                if (zout.pos && !write(plain.data(), zout.pos)) {
                    error = "could not write " + name + " (check free SD card space)";
                    ok = false;
                    break;
                }
                got += zout.pos;
            }
        }
        // (what is left in the stream's window: a frame's last bytes)
        for (int guard = 0; ok && guard < 1 << 16; ++guard) {
            ZSTD_inBuffer zin{nullptr, 0, 0};
            ZSTD_outBuffer zout{plain.data(), plain.size(), 0};
            const std::size_t rc = ZSTD_decompressStream(z, &zout, &zin);
            if (ZSTD_isError(rc)) {
                break;
            }
            sha256ContextUpdate(&sha, plain.data(), zout.pos);
            if (zout.pos && !write(plain.data(), zout.pos)) {
                error = "could not write " + name + " (check free SD card space)";
                ok = false;
            }
            got += zout.pos;
            if (zout.pos == 0) {
                break;
            }
        }
        ZSTD_freeDStream(z);
        if (!ok) {
            return false;
        }
    } else if (f.codec == 2) {
        if (f.size > 0) {
            u8 hdr[16];
            if (!r.ReadAt(f.at, hdr, sizeof hdr)) {
                error = "could not read " + name + " from archive";
                return false;
            }
            u32 shift = 0, num_blocks = 0;
            if (nx2_lz4b_parse_header(hdr, f.kept, f.size, &shift, &num_blocks) != 0) {
                error = name + ": damaged LZ4B header";
                return false;
            }
            const u64 bsize = u64{1} << shift;
            const u64 table_end = 16ull + (static_cast<u64>(num_blocks) + 1ull) * 8ull;
            std::vector<u8> raw_offs(257 * 8);
            for (u32 base = 0; base < num_blocks; base += 256u) {
                const u32 batch = std::min<u32>(256u, num_blocks - base);
                if (!r.ReadAt(f.at + 16ull + static_cast<u64>(base) * 8ull, raw_offs.data(), (static_cast<u64>(batch) + 1ull) * 8ull)) {
                    error = "could not read " + name + " from archive";
                    return false;
                }
                for (u32 j = 0; j < batch; ++j) {
                    if (g_cancel) {
                        error = "stopped";
                        return false;
                    }
                    const u64 blk_off = Rd64(raw_offs.data() + static_cast<std::size_t>(j) * 8u);
                    const u64 blk_end = Rd64(raw_offs.data() + static_cast<std::size_t>(j + 1u) * 8u);
                    const u64 raw_len = std::min<u64>(bsize, f.size - got);
                    if (blk_off < table_end || blk_end < blk_off || blk_end > f.kept) {
                        error = name + ": damaged LZ4B block table";
                        return false;
                    }
                    const u64 blk_len = blk_end - blk_off;
                    if (blk_len == 0 || blk_len > raw_len) {
                        error = name + ": invalid LZ4B block size";
                        return false;
                    }
                    if (blk_len == raw_len) {
                        if (!r.ReadAt(f.at + blk_off, plain.data(), static_cast<std::size_t>(raw_len))) {
                            error = "could not read " + name + " from archive";
                            return false;
                        }
                    } else {
                        if (!r.ReadAt(f.at + blk_off, in.data(), static_cast<std::size_t>(blk_len))) {
                            error = "could not read " + name + " from archive";
                            return false;
                        }
                        if (nx2_lz4_decompress_safe(in.data(), static_cast<std::size_t>(blk_len), plain.data(), static_cast<std::size_t>(raw_len)) != 0) {
                            error = name + ": damaged LZ4B block";
                            return false;
                        }
                    }
                    sha256ContextUpdate(&sha, plain.data(), static_cast<std::size_t>(raw_len));
                    if (!write(plain.data(), static_cast<std::size_t>(raw_len))) {
                        error = "could not write " + name + " (check free SD card space)";
                        return false;
                    }
                    got += raw_len;
                }
            }
        }
    } else {
        error = name + ": unsupported compression codec";
        return false;
    }
    if (got != f.size) {
        error = name + ": unpacked size mismatch (" + std::to_string(got) + " vs " + std::to_string(f.size) + " bytes)";
        return false;
    }
    u8 sum[32];
    sha256ContextGetHash(&sha, sum);
    if (std::memcmp(sum, f.digest, 32) != 0) {
        error = name + ": SHA-256 checksum mismatch (corrupt archive)";
        return false;
    }
    return true;
}

bool CopyNupFile(Nup::Reader& r, const NupFile& f, Out& out, std::string& error, const std::string& name) {
    return DecodeNupFile(r, f, [&](const u8* p, std::size_t n) { return out.Write(p, n); }, error, name);
}

// ---------------------------------------------------------------------------------------------
// What a game is: its title id and kind, from its program (tools/game2.py's is_switch2 and tools/layered.py's kind)

/// The first word of an NSO module's code: 1 in a Switch 2 game's main (its image begins with a header's words), an
/// instruction in a Switch game's. -1 when it can't be told.
long long FirstWord(const std::vector<u8>& nso) {
    if (nso.size() < 0x100 || std::memcmp(nso.data(), "NSO0", 4) != 0) {
        return -1;
    }
    const u32 flags = Rd32(nso.data() + 0x0C);
    const u32 off = Rd32(nso.data() + 0x10), packed = Rd32(nso.data() + 0x60);
    if (off + static_cast<u64>(packed) > nso.size() || packed < 4) {
        return -1;
    }
    const u8* p = nso.data() + off;
    if (!(flags & 1)) {
        return Rd32(p);
    }
    if ((flags & 0x80) && std::memcmp(p, "ZBIC", 4) == 0) {
        return 1; // (ZBIC, met only in Switch 2 games' modules)
    }
    // LZ4: the first sequence begins with its literals, the image's first bytes
    const u8 token = p[0];
    u64 lit = token >> 4, at = 1;
    if (lit == 15) {
        u8 b;
        do {
            if (at >= packed) {
                return -1;
            }
            b = p[at++];
            lit += b;
        } while (b == 255);
    }
    if (lit < 4 || at + 4 > packed) {
        return -1;
    }
    return Rd32(p + at);
}

u64 NpdmProgramId(const std::vector<u8>& npdm) {
    if (npdm.size() < 0x80 || std::memcmp(npdm.data(), "META", 4) != 0) {
        return 0;
    }
    const u32 at = Rd32(npdm.data() + 0x70);
    if (at + 0x18ull > npdm.size() || std::memcmp(npdm.data() + at, "ACI0", 4) != 0) {
        return 0;
    }
    return Rd64(npdm.data() + at + 0x10);
}

std::vector<u8> ReadAll(const std::string& path) {
    std::vector<u8> out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        std::fseek(f, 0, SEEK_END);
        const long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (n > 0 && n < (256l << 20)) {
            out.resize(static_cast<std::size_t>(n));
            if (std::fread(out.data(), 1, out.size(), f) != out.size()) {
                out.clear();
            }
        }
        std::fclose(f);
    }
    return out;
}

struct Facts {
    u64 title_id{};
    std::string title, publisher, version;
    std::vector<u8> icon, nacp;
};

/// info.txt, and the game's icon and control data, beside its exefs/ and romfs.bin.
bool WriteInfo(const std::string& folder, const Facts& facts, std::string& error) {
    const std::vector<u8> main = ReadAll(folder + "/exefs/main");
    const std::vector<u8> npdm = ReadAll(folder + "/exefs/main.npdm");
    if (main.empty()) {
        error = "missing exefs/main executable";
        return false;
    }
    // (a 32-bit game, kind 4, runs only in place of a 32-bit title with the same address space: its main.npdm's flags)
    const bool npdm_ok = npdm.size() > 0x0C && std::memcmp(npdm.data(), "META", 4) == 0;
    const bool bits32 = npdm_ok && !(npdm[0x0C] & 1);
    const int aspace = npdm_ok ? (npdm[0x0C] >> 1) & 7 : -1;
    u64 title = facts.title_id ? facts.title_id : NpdmProgramId(npdm);
    // an enhanced edition is a 0100 title running a native 0400 program (its main.npdm's ACI0). The program's own id decides it,
    // not the code's first word: a Switch 1 game compressed with ZBIC (firmware 22.0.0+) reads as a Switch 2 game's by that
    // word alone (#63). When the id couldn't be read, the first word is the fall-back (kind.h).
    const long long first_word = FirstWord(main);
    const int kind = ClassifyKind(bits32, first_word, title, NpdmProgramId(npdm));
    u64 save = 0, journal = 0;
    if (facts.nacp.size() >= 0x3090) {
        save = Rd64(facts.nacp.data() + 0x3080);
        journal = Rd64(facts.nacp.data() + 0x3088);
    }
    std::FILE* f = std::fopen((folder + "/info.txt").c_str(), "wb");
    if (!f) {
        error = "could not write info.txt";
        return false;
    }
    const auto flat = [](std::string s) {
        for (char& c : s) {
            if (c == '\n' || c == '\r') {
                c = ' ';
            }
        }
        return s;
    };
    std::fprintf(f, "# a game unpacked by nx2-flow for kaiHEN's LayeredFS\ntitle_id=%016llx\nkind=%d\ntitle=%s\npublisher=%s\nversion=%s\n"
                    "save=%llu\njournal=%llu\n",
                 static_cast<unsigned long long>(title), kind, flat(facts.title).c_str(), flat(facts.publisher).c_str(),
                 flat(facts.version).c_str(), static_cast<unsigned long long>(save), static_cast<unsigned long long>(journal));
    if (bits32) {
        std::fprintf(f, "aspace=%d\n", aspace);
    }
    const bool ok = std::fclose(f) == 0;
    if (!facts.icon.empty()) {
        WriteSmall(folder + "/icon.jpg", facts.icon.data(), facts.icon.size());
    }
    if (!facts.nacp.empty()) {
        WriteSmall(folder + "/control.nacp", facts.nacp.data(), facts.nacp.size());
    }
    if (!ok) {
        error = "could not write info.txt";
    }
    return ok;
}

/// An empty <name>.stub for each module name the game hasn't: the title it runs in place of keeps none of its own.
bool WriteStubs(const std::string& exefs) {
    for (const char* m : kModules) {
        struct stat st;
        if (stat((exefs + "/" + m).c_str(), &st) != 0 && !WriteSmall(exefs + "/" + m + ".stub", "", 0)) {
            return false;
        }
    }
    return true;
}

/// Whether a file of `size` can be made on the card (a card of the FAT32 kind takes none of 4 GB or more): a file of that size
/// made and deleted at once, only when it is that large.
bool TakesSize(const std::string& folder, u64 size) {
    if (size < (4ull << 30)) {
        return true;
    }
    const std::string probe = folder + "/.size-probe";
    std::FILE* f = std::fopen(probe.c_str(), "wb");
    if (!f) {
        return false;
    }
    const bool ok = ftruncate(fileno(f), static_cast<off_t>(4ull << 30)) == 0;
    std::fclose(f);
    std::remove(probe.c_str());
    return ok;
}

/// Whether a romfs.bin of `size` is written in parts in `folder`: always when menu.cfg says so; else only when the card takes no
/// file that large (one of the FAT32 kind, an image of 4 GB or more).
bool RomfsInParts(const std::string& folder, u64 size) {
    return g_romfs_always_parts || !TakesSize(folder, size);
}

/// romfs.bin written: one file, or a folder of parts (said in the progress).
bool OpenRomfs(Out& out, const std::string& work, u64 size) {
    if (!RomfsInParts(work, size)) {
        return out.Open(work + "/romfs.bin");
    }
    {
        std::lock_guard lock{g_mutex};
        g_progress.romfs_parts = true;
    }
    Stage("Building RomFS in 4 GB parts (romfs.bin/00, 01...)");
    return out.OpenParts(work + "/romfs.bin", kRomfsPart);
}

// ---------------------------------------------------------------------------------------------
// A NUP container's game

struct NupPlan {
    std::map<std::string, u64> modules;                    // exefs: name -> file number (the newest that has a program)
    std::map<std::string, std::pair<u64, u32>> files;       // romfs path -> (size, file number), later layers over earlier
    std::vector<u64> numbers;                              // the RomFS's sources: a file number each
    RomLayout layout;
    u64 total{};                                           // bytes to write
};

bool PlanNup(Nup::Reader& r, NupToc& t, NupPlan& plan, std::string& error) {
    if (!ReadToc(r, t, error)) {
        return false;
    }
    // the game first, then its updates by version (tools/game2.py's Dump)
    std::vector<const NupPackage*> layers;
    for (const NupPackage& p : t.packages) {
        if (p.kind == 0 || p.kind == 1) {
            layers.push_back(&p);
        }
    }
    std::stable_sort(layers.begin(), layers.end(), [](const NupPackage* a, const NupPackage* b) {
        return (a->kind != 0) != (b->kind != 0) ? a->kind == 0 : a->version < b->version;
    });
    if (layers.empty()) {
        error = "archive contains DLC only (no base game or update)";
        return false;
    }
    std::map<std::string, u64> files_of_path;
    for (const NupPackage* p : layers) {
        if (p->exefs != 0xFFFFFFFF) {
            std::vector<std::pair<std::string, u64>> list;
            if (!t.Walk(p->exefs, "", list)) {
                error = "table of contents is damaged";
                return false;
            }
            std::map<std::string, u64> mods;
            for (auto& [name, k] : list) {
                mods[name] = k;
            }
            if (mods.count("main")) {
                plan.modules = std::move(mods);
            }
        }
        if (p->romfs != 0xFFFFFFFF) {
            std::vector<std::pair<std::string, u64>> list;
            if (!t.Walk(p->romfs, "", list)) {
                error = "table of contents is damaged";
                return false;
            }
            for (auto& [path, k] : list) {
                files_of_path[path] = k;
            }
        }
    }
    if (!plan.modules.count("main")) {
        error = "archive has no ExeFS \"main\" executable";
        return false;
    }
    for (const auto& [path, k] : files_of_path) {
        plan.files[path] = {t.File(k).size, static_cast<u32>(plan.numbers.size())};
        plan.numbers.push_back(k);
    }
    if (!plan.files.empty() && !LayOut(plan.files, plan.layout, error)) {
        return false;
    }
    for (const auto& [name, k] : plan.modules) {
        plan.total += t.File(k).size;
    }
    plan.total += plan.layout.size;
    return true;
}

/// The container's add-on content (packages of kind 2), each as `work/aoc/<its 16-digit title id>/romfs.bin`, as the companion's
/// Unpack lays it out and as the game loader and the stand-in module read it (docs/layout.md). Fails when one can't be read or
/// written.
bool ExtractNupAddons(Nup::Reader& r, NupToc& t, const std::string& work, std::string& error) {
    std::vector<const NupPackage*> addons;
    for (const NupPackage& p : t.packages) {
        if (p.kind == 2 && p.romfs != 0xFFFFFFFF) {
            addons.push_back(&p);
        }
    }
    if (addons.empty()) {
        return true;
    }
    if (mkdir((work + "/aoc").c_str(), 0777) != 0 && errno != EEXIST) {
        error = "could not create the add-on content folder (" + std::string{std::strerror(errno)} + ")";
        return false;
    }
    for (const NupPackage* p : addons) {
        std::vector<std::pair<std::string, u64>> list;
        if (!t.Walk(p->romfs, "", list)) {
            error = "add-on content: table of contents is damaged";
            return false;
        }
        std::map<std::string, std::pair<u64, u32>> files;
        std::vector<u64> numbers;  // (a file number for each path, by the order they are met)
        for (auto& [path, k] : list) {
            files[path] = {t.File(k).size, static_cast<u32>(numbers.size())};
            numbers.push_back(k);
        }
        RomLayout layout;
        if (!files.empty() && !LayOut(files, layout, error)) {
            error = "add-on content: " + error;
            return false;
        }
        if (files.empty()) {
            continue;  // (a package with no files: nothing to serve)
        }
        char index[20];
        std::snprintf(index, sizeof index, "%016llx", static_cast<unsigned long long>(p->title));
        const std::string dir = work + "/aoc/" + index;
        if (mkdir(dir.c_str(), 0777) != 0 && errno != EEXIST) {
            error = "could not create the add-on content folder (" + std::string{std::strerror(errno)} + ")";
            return false;
        }
        {
            std::lock_guard lock{g_mutex};
            g_progress.total += layout.size;
        }
        Stage(std::string{"Extracting add-on content "} + index);
        Out out;
        bool ok = OpenRomfs(out, dir, layout.size) && out.Write(layout.head.data(), layout.head.size());
        u64 at = 0;
        for (const RomLayout::Piece& piece : layout.order) {
            if (!ok) {
                break;
            }
            ok = out.Zeros(piece.offset - at);
            const NupFile f = t.File(numbers[piece.source]);
            ok = ok && CopyNupFile(r, f, out, error, "aoc/" + std::string{index} + "/" + t.Name(f.name_off, f.name_len));
            at = piece.offset + piece.size;
        }
        ok = ok && out.Write(layout.tail.data(), layout.tail.size()) && out.Close();
        if (ok && out.written != layout.size) {
            error = "add-on content " + std::string{index} + ": RomFS size mismatch";
            ok = false;
        }
        if (!ok && error.empty()) {
            error = "could not write add-on content " + std::string{index} + " (check free SD card space)";
        }
        if (!ok) {
            return false;
        }
    }
    return true;
}

void RunNup(std::vector<Nup::Part> parts, std::string into) {
    std::string error;
    const std::string work = Parent(into) + "/." + into.substr(into.rfind('/') + 1) + ".unpacking";
    Nup::Reader r{parts};
    NupToc toc;
    NupPlan plan;
    Facts facts;
    Nup::Info info;
    std::string ignored;
    bool ok = PlanNup(r, toc, plan, error);
    if (ok) {
        {
            std::lock_guard lock{g_mutex};
            g_progress.total = plan.total;
        }
        if (Nup::Read(parts, info, ignored)) {
            facts.title_id = info.title_id;
            facts.title = info.title;
            facts.publisher = info.publisher;
            facts.version = info.display_version;
            facts.icon = info.icon;
            facts.nacp = info.nacp;
        }
        RemoveTree(work);
        ok = mkdir(work.c_str(), 0777) == 0 && mkdir((work + "/exefs").c_str(), 0777) == 0;
        if (!ok) {
            error = "could not create output folder on SD card (" + std::string{std::strerror(errno)} + ": " + work + ")";
        }
    }
    for (const auto& [name, k] : plan.modules) {
        if (!ok) {
            break;
        }
        Stage("Extracting ExeFS: " + name);
        Out out;
        ok = out.Open(work + "/exefs/" + name) && CopyNupFile(r, toc.File(k), out, error, "exefs/" + name) && out.Close();
        if (!ok && error.empty()) {
            error = "could not write exefs/" + name + " (check free SD card space)";
        }
    }
    if (ok) {
        ok = WriteStubs(work + "/exefs");
        if (!ok) {
            error = "could not write ExeFS stub files";
        }
    }
    if (ok && !plan.files.empty()) {
        Stage("Building RomFS (" + std::to_string(plan.files.size()) + " files)");
        Out out;
        ok = OpenRomfs(out, work, plan.layout.size) && out.Write(plan.layout.head.data(), plan.layout.head.size());
        u64 at = 0;
        for (const RomLayout::Piece& piece : plan.layout.order) {
            if (!ok) {
                break;
            }
            ok = out.Zeros(piece.offset - at);
            const u64 k = plan.numbers[piece.source];
            const NupFile f = toc.File(k);
            ok = ok && CopyNupFile(r, f, out, error, toc.Name(f.name_off, f.name_len));
            at = piece.offset + piece.size;
        }
        ok = ok && out.Write(plan.layout.tail.data(), plan.layout.tail.size()) && out.Close();
        if (ok && out.written != plan.layout.size) {
            error = "romfs.bin size mismatch (" + std::to_string(out.written) + " vs " + std::to_string(plan.layout.size) + " bytes)";
            ok = false;
        }
        if (!ok && error.empty()) {
            error = "could not write romfs.bin (check free SD card space)";
        }
    }
    if (ok) {
        ok = ExtractNupAddons(r, toc, work, error);
    }
    if (ok) {
        Stage("Writing metadata...");
        ok = WriteInfo(work, facts, error);
    }
    if (ok) {
        RemoveTree(into);
        ok = rename(work.c_str(), into.c_str()) == 0;
        if (!ok) {
            error = "could not rename output folder into place";
        }
    }
    if (!ok) {
        RemoveTree(work);
    }
    std::lock_guard lock{g_mutex};
    g_progress.running = false;
    g_progress.finished = true;
    g_progress.done = g_done;
    g_progress.error = ok ? std::string{} : (g_cancel ? std::string{"canceled"} : error);
    g_progress.folder = ok ? into : std::string{};
    g_progress.stage = ok ? "Done" : "Canceled";
}

// ---------------------------------------------------------------------------------------------
// A NUP container's 64-bit game prepared, not unpacked: its code, and romfs.map, by which the stand-in module (the kaiHEN fork's
// standin/source/romfs.inc) reads the game's files as it runs. Files the NUP keeps whole (codec 0) are read from the NUP where they
// are, and so are its LZ4B ones (codec 2), block after block, unpacked by the module. Its Zstandard files (codec 1) can't be read
// a piece at a time: they are written again, in blocks of 64 KB of LZ4 (or kept plain where that saves nothing), to romfs.extra in
// the game's folder, with the image's header and tables. The map's stream is the NUP's parts one after the other, then romfs.extra.

namespace {

/// `n` bytes packed as one LZ4 block into `out` (at most `room` bytes): its size, or 0 when it doesn't fit there. A plain greedy
/// packer: the last match ends 5 bytes or more before the end, and begins 12 or more before it (what LZ4 blocks keep).
std::size_t Lz4Pack(const u8* src, std::size_t n, u8* out, std::size_t room) {
    static u32 table[1 << 12];
    std::memset(table, 0, sizeof table);
    const u8* ip = src;
    const u8* anchor = src;
    const u8* const end = src + n;
    u8* op = out;
    u8* const op_end = out + room;
    const auto rd32 = [](const u8* p) {
        u32 v;
        std::memcpy(&v, p, 4);
        return v;
    };
    const auto length = [&](std::size_t v) { // (a length's bytes after its token's 15)
        while (v >= 255) {
            *op++ = 255;
            v -= 255;
        }
        *op++ = static_cast<u8>(v);
    };
    if (n >= 13) {
        const u8* const last_start = end - 12;
        const u8* const match_end = end - 5;
        while (ip <= last_start) {
            const u32 seq = rd32(ip);
            const u32 h = (seq * 2654435761u) >> 20;
            const u8* ref = src + table[h];
            table[h] = static_cast<u32>(ip - src);
            if (ref >= ip || ip - ref > 65535 || rd32(ref) != seq) {
                ++ip;
                continue;
            }
            const u8* m = ip + 4;
            const u8* r = ref + 4;
            while (m < match_end && *m == *r) {
                ++m, ++r;
            }
            const std::size_t lit = static_cast<std::size_t>(ip - anchor), mlen = static_cast<std::size_t>(m - ip) - 4;
            if (static_cast<std::size_t>(op_end - op) < 1 + lit / 255 + 1 + lit + 2 + mlen / 255 + 1) {
                return 0;
            }
            u8* token = op++;
            *token = static_cast<u8>((lit >= 15 ? 15 : lit) << 4);
            if (lit >= 15) {
                length(lit - 15);
            }
            std::memcpy(op, anchor, lit);
            op += lit;
            const std::size_t off = static_cast<std::size_t>(ip - ref);
            *op++ = static_cast<u8>(off);
            *op++ = static_cast<u8>(off >> 8);
            *token |= static_cast<u8>(mlen >= 15 ? 15 : mlen);
            if (mlen >= 15) {
                length(mlen - 15);
            }
            ip = anchor = m;
        }
    }
    const std::size_t lit = static_cast<std::size_t>(end - anchor);
    if (static_cast<std::size_t>(op_end - op) < 1 + lit / 255 + 1 + lit) {
        return 0;
    }
    u8* token = op++;
    *token = static_cast<u8>((lit >= 15 ? 15 : lit) << 4);
    if (lit >= 15) {
        length(lit - 15);
    }
    std::memcpy(op, anchor, lit);
    op += lit;
    return static_cast<std::size_t>(op - out);
}

/// The card's path of a file (as fsp-srv takes it), or empty when it isn't on the card or is too long for the map.
std::string CardPath(const std::string& path) {
    if (path.rfind("sdmc:/", 0) != 0 || path.size() - 5 >= 0x300 || Nup::RemoteNamed(path)) {
        return {};
    }
    return path.substr(5);
}

constexpr u32 kMapFilesMost = 8;              // (romfs.inc's ROM_FILES_MOST)
constexpr u64 kExtraPart = 0xF0000000ull;      // (romfs.extra's parts: a FAT32 card's files stay under 4 GB)
constexpr std::size_t kPackChunk = 0x10000;   // (the blocks of the files written again)

/// What a prepared NUP's map is made of, as it is made.
struct NupMap {
    struct Stretch {
        u64 at, size;
        u8 file;
    };
    struct Block {
        u64 virt, phys;
        u32 kept;
        u8 kind; // 0, kept; 1, zeros; 3, LZ4
    };
    std::vector<std::string> files;     // the card's paths: the NUP's parts, then romfs.extra's
    std::vector<Stretch> stretches;
    std::vector<Block> blocks;
    u64 stream{};                       // where the stream ends (romfs.extra's next byte)
    Out extra;
    u64 in_extra{};                     // in the open part of romfs.extra
    std::string work, into;             // the folder while it's written, and where it goes
    int extra_parts{};
    std::vector<u8> packed = std::vector<u8>(kPackChunk + kPackChunk / 255 + 64);
    std::vector<u8> chunk;
    u64 chunk_at{};                     // the image's place of chunk's first byte

    static std::string ExtraName(int k) {
        return k ? "romfs.extra." + std::to_string(k) : std::string{"romfs.extra"};
    }
    /// `n` bytes put at the end of romfs.extra: where they are in the stream.
    bool Extra(const u8* p, std::size_t n, u64& at, std::string& error) {
        if (!extra_parts || in_extra + n > kExtraPart) {
            if (extra_parts && !extra.Close()) {
                error = "could not write romfs.extra (check free SD card space)";
                return false;
            }
            const std::string name = ExtraName(extra_parts);
            const std::string path = CardPath(into + "/" + name);
            if (files.size() >= kMapFilesMost || path.empty()) {
                error = files.size() >= kMapFilesMost ? "too many files for the map (the NUP's parts and romfs.extra's)"
                                                       : "the game folder's path is too long for the map";
                return false;
            }
            if (!extra.Open(work + "/" + name)) {
                error = "could not create " + name + " (" + std::string{std::strerror(errno)} + ")";
                return false;
            }
            files.push_back(path);
            stretches.push_back({stream, 0, static_cast<u8>(files.size() - 1)});
            ++extra_parts;
            in_extra = 0;
        }
        if (n && !extra.Write(p, n)) {
            error = "could not write romfs.extra (check free SD card space)";
            return false;
        }
        at = stream;
        stream += n, in_extra += n, stretches.back().size += n;
        return true;
    }
    /// The image's bytes at `virt`, kept in romfs.extra: plain.
    bool Plain(u64 virt, const u8* p, std::size_t n, std::string& error) {
        u64 at = 0;
        if (!n) {
            return true;
        }
        if (!Extra(p, n, at, error)) {
            return false;
        }
        blocks.push_back({virt, at, static_cast<u32>(std::min<std::size_t>(n, 0xFFFFFFFFu)), 0});
        return true;
    }
    /// A block of a file written again: zeros, LZ4 (checked by unpacking it) or plain.
    bool Pack(u64 virt, const u8* p, std::size_t n, std::string& error) {
        bool zeros = true;
        for (std::size_t k = 0; k < n && zeros; ++k) {
            zeros = p[k] == 0;
        }
        if (zeros) {
            blocks.push_back({virt, 0, 0, 1});
            g_done += n;
            return true;
        }
        const std::size_t size = Lz4Pack(p, n, packed.data(), n - n / 16);
        static std::vector<u8> check(kPackChunk);
        if (size && nx2_lz4_decompress_safe(packed.data(), size, check.data(), n) == 0 && std::memcmp(check.data(), p, n) == 0) {
            u64 at = 0;
            if (!Extra(packed.data(), size, at, error)) {
                return false;
            }
            blocks.push_back({virt, at, static_cast<u32>(size), 3});
            g_done += n - size;
            return true;
        }
        return Plain(virt, p, n, error);
    }
    /// A file's bytes as it is unpacked, in blocks of kPackChunk.
    bool Take(const u8* p, std::size_t n, std::string& error) {
        while (n) {
            const std::size_t take = std::min(n, kPackChunk - chunk.size());
            chunk.insert(chunk.end(), p, p + take);
            p += take, n -= take;
            if (chunk.size() == kPackChunk) {
                if (!Pack(chunk_at, chunk.data(), chunk.size(), error)) {
                    return false;
                }
                chunk_at += chunk.size();
                chunk.clear();
            }
        }
        return true;
    }
    bool Flush(std::string& error) {
        const bool ok = chunk.empty() || Pack(chunk_at, chunk.data(), chunk.size(), error);
        chunk_at += chunk.size();
        chunk.clear();
        return ok;
    }
};

/// What a prepared NUP's game writes again into romfs.extra, at the most: its Zstandard files, as they are.
u64 NupRepackSize(const NupToc& t, const NupPlan& plan) {
    u64 total = 0;
    for (const u64 k : plan.numbers) {
        const NupFile f = t.File(k);
        if (f.codec != 0 && f.codec != 2) {
            total += f.size;
        }
    }
    return total;
}

/// What a prepared NUP's game writes, about: its code, and its Zstandard files (as they are, at the most).
u64 NupPrepareSize(const NupToc& t, const NupPlan& plan) {
    u64 total = plan.layout.head.size() + plan.layout.tail.size() + NupRepackSize(t, plan);
    for (const auto& [name, k] : plan.modules) {
        total += t.File(k).size;
    }
    // (and its DLC, unpacked whole into aoc/ as for an unpacked game: ExtractNupAddons)
    for (const NupPackage& p : t.packages) {
        std::vector<std::pair<std::string, u64>> list;
        if (p.kind == 2 && p.romfs != 0xFFFFFFFF && t.Walk(p.romfs, "", list)) {
            for (const auto& [path, k] : list) {
                total += t.File(k).size;
            }
        }
    }
    return total;
}

/// A NUP file of the game's RomFS put in the map at `virt`: where it is in the NUP, or written again.
bool MapNupFile(Nup::Reader& r, const NupFile& f, u64 virt, NupMap& map, std::string& error, const std::string& name) {
    if (!f.size) {
        return true;
    }
    if (f.codec == 0 && f.kept == f.size) {
        map.blocks.push_back({virt, f.at, 0, 0});
        return true;
    }
    if (f.codec == 2) {
        u8 hdr[16];
        u32 shift = 0, count = 0;
        if (!r.ReadAt(f.at, hdr, sizeof hdr) || nx2_lz4b_parse_header(hdr, f.kept, f.size, &shift, &count) != 0) {
            error = name + ": damaged LZ4B header";
            return false;
        }
        const u64 bsize = u64{1} << shift, table_end = 16ull + (static_cast<u64>(count) + 1ull) * 8ull;
        std::vector<u8> offs((static_cast<std::size_t>(count) + 1) * 8);
        if (!r.ReadAt(f.at + 16, offs.data(), offs.size())) {
            error = "could not read " + name + " from archive";
            return false;
        }
        u64 got = 0;
        for (u32 j = 0; j < count; ++j) {
            const u64 from = Rd64(offs.data() + 8 * j), to = Rd64(offs.data() + 8 * (j + 1));
            const u64 raw = std::min<u64>(bsize, f.size - got);
            if (from < table_end || to < from || to > f.kept || to - from == 0 || to - from > raw) {
                error = name + ": damaged LZ4B block table";
                return false;
            }
            if (to - from == raw) {
                map.blocks.push_back({virt + got, f.at + from, 0, 0});
            } else {
                map.blocks.push_back({virt + got, f.at + from, static_cast<u32>(to - from), 3});
            }
            got += raw;
        }
        return true;
    }
    // (Zstandard: unpacked, checked against its sum, and written again)
    map.chunk_at = virt;
    map.chunk.clear();
    bool ok = DecodeNupFile(r, f, [&](const u8* p, std::size_t n) { return map.Take(p, n, error); }, error, name);
    return ok && map.Flush(error);
}

bool WriteNupMap(const NupMap& map, u64 image, const std::string& to, std::string& error) {
    constexpr std::size_t kPage = 256, kPagesMost = 16384; // (romfs.inc's ROM_PAGE, ROM_PAGES_MOST)
    if (map.stretches.size() > kPage * kPagesMost || map.blocks.size() > kPage * kPagesMost) {
        error = "the RomFS has too many pieces for the module (" + std::to_string(map.blocks.size()) + " blocks)";
        return false;
    }
    std::vector<u8> m(32);
    std::memcpy(m.data(), "NXR32MAP", 8);
    Wr32(m.data() + 8, 3);
    Wr32(m.data() + 12, static_cast<u32>(map.stretches.size()));
    Wr64(m.data() + 16, image);
    Wr32(m.data() + 24, static_cast<u32>(map.files.size()));
    Wr32(m.data() + 28, static_cast<u32>(map.blocks.size()));
    for (const std::string& f : map.files) {
        std::vector<u8> name(0x300);
        std::memcpy(name.data(), f.data(), std::min<std::size_t>(f.size(), 0x2FF));
        m.insert(m.end(), name.begin(), name.end());
    }
    m.insert(m.end(), 64, 0); // (no keys: a NUP's files aren't encrypted)
    for (const NupMap::Stretch& t : map.stretches) {
        u8 e[48]{};
        Wr64(e, t.at), Wr64(e + 8, t.size), Wr64(e + 16, 0), Wr64(e + 24, 0);
        e[40] = t.file, e[41] = 0, e[42] = 1;
        m.insert(m.end(), e, e + 48);
    }
    for (const NupMap::Block& b : map.blocks) {
        u8 e[24]{};
        Wr64(e, b.virt), Wr64(e + 8, b.phys), Wr32(e + 16, b.kept);
        e[20] = b.kind;
        m.insert(m.end(), e, e + 24);
    }
    for (std::size_t i = 0; i < map.stretches.size(); i += kPage) {
        u8 e[8];
        Wr64(e, map.stretches[i].at);
        m.insert(m.end(), e, e + 8);
    }
    for (std::size_t i = 0; i < map.blocks.size(); i += kPage) {
        u8 e[8];
        Wr64(e, map.blocks[i].virt);
        m.insert(m.end(), e, e + 8);
    }
    if (!WriteSmall(to, m.data(), m.size())) {
        error = "could not write the map of the game's files";
        return false;
    }
    return true;
}

void RunNupPrepare(std::vector<Nup::Part> parts, std::string into) {
    std::string error;
    const std::string work = Parent(into) + "/." + into.substr(into.rfind('/') + 1) + ".unpacking";
    Nup::Reader r{parts};
    NupToc toc;
    NupPlan plan;
    Facts facts;
    Nup::Info info;
    std::string ignored;
    NupMap map;
    map.work = work, map.into = into;
    bool ok = PlanNup(r, toc, plan, error);
    if (ok && plan.files.empty()) {
        error = "the game has no RomFS files to prepare";
        ok = false;
    }
    for (const Nup::Part& p : parts) {
        const std::string path = CardPath(p.path);
        if (!ok) {
            break;
        }
        if (path.empty() || map.files.size() + 1 >= kMapFilesMost) {
            error = path.empty() ? "only a NUP on the SD card can be prepared" : "the NUP has too many parts for the map";
            ok = false;
            break;
        }
        map.files.push_back(path);
        map.stretches.push_back({map.stream, p.size, static_cast<u8>(map.files.size() - 1)});
        map.stream += p.size;
    }
    if (ok) {
        const u64 total = NupPrepareSize(toc, plan);
        {
            std::lock_guard lock{g_mutex};
            g_progress.total = total;
        }
        const u64 free = FreeSpace(Parent(into) + "/");
        // (romfs.extra in parts of kExtraPart, each one more file of the map's: told now, not after gigabytes written; an LZ4
        // block kept as it is, when it doesn't shrink, adds a little to the file it came from)
        const u64 repack = NupRepackSize(toc, plan), room = (kMapFilesMost - map.files.size()) * kExtraPart;
        if (free && free < total + (64ull << 20)) {
            error = "preparing requires up to " + std::to_string(total >> 20) + " MB free (" + std::to_string(free >> 20) +
                    " MB available on SD card)";
            ok = false;
        } else if (repack + repack / 64 + (1ull << 20) > room) {
            error = "the NUP's parts and the files written again would be more than the map takes (" +
                    std::to_string(kMapFilesMost) + " files): unpack it instead";
            ok = false;
        }
        if (Nup::Read(parts, info, ignored)) {
            facts.title_id = info.title_id;
            facts.title = info.title;
            facts.publisher = info.publisher;
            facts.version = info.display_version;
            facts.icon = info.icon;
            facts.nacp = info.nacp;
        }
    }
    if (ok) {
        RemoveTree(work);
        ok = mkdir(work.c_str(), 0777) == 0 && mkdir((work + "/exefs").c_str(), 0777) == 0;
        if (!ok) {
            error = "could not create output folder on SD card (" + std::string{std::strerror(errno)} + ": " + work + ")";
        }
    }
    for (const auto& [name, k] : plan.modules) {
        if (!ok) {
            break;
        }
        Stage("Extracting ExeFS: " + name);
        Out out;
        ok = out.Open(work + "/exefs/" + name) && CopyNupFile(r, toc.File(k), out, error, "exefs/" + name) && out.Close();
        if (!ok && error.empty()) {
            error = "could not write exefs/" + name + " (check free SD card space)";
        }
    }
    if (ok) {
        ok = WriteStubs(work + "/exefs");
        if (!ok) {
            error = "could not write ExeFS stub files";
        }
    }
    if (ok) {
        Stage("Mapping the game's files (" + std::to_string(plan.files.size()) + ")");
        const RomLayout& lay = plan.layout;
        ok = map.Plain(0, lay.head.data(), lay.head.size(), error);
        u64 at = 0; // (in the files' bytes, after the header)
        for (const RomLayout::Piece& piece : lay.order) {
            if (!ok || g_cancel) {
                ok = ok && !g_cancel;
                break;
            }
            if (piece.offset > at) {
                map.blocks.push_back({0x200 + at, 0, 0, 1});
            }
            const NupFile f = toc.File(plan.numbers[piece.source]);
            const std::string name = toc.Name(f.name_off, f.name_len);
            if (f.codec == 1) {
                Stage("Repacking " + name);
            }
            ok = MapNupFile(r, f, 0x200 + piece.offset, map, error, name);
            at = piece.offset + piece.size;
        }
        ok = ok && map.Plain(0x200 + at, lay.tail.data(), lay.tail.size(), error);
        ok = ok && (!map.extra_parts || map.extra.Close());
        if (ok) {
            std::sort(map.blocks.begin(), map.blocks.end(), [](const NupMap::Block& a, const NupMap::Block& b) { return a.virt < b.virt; });
            ok = WriteNupMap(map, lay.size, work + "/romfs.map", error);
        }
        if (!ok && error.empty()) {
            error = g_cancel ? "stopped" : "could not write romfs.extra (check free SD card space)";
        }
    }
    if (ok) {
        ok = ExtractNupAddons(r, toc, work, error);
    }
    if (ok) {
        Stage("Writing metadata...");
        ok = WriteInfo(work, facts, error);
    }
    if (ok) {
        RemoveTree(into);
        ok = rename(work.c_str(), into.c_str()) == 0;
        if (!ok) {
            error = "could not rename output folder into place";
        }
    }
    if (!ok) {
        map.extra.Close(); // (stopped while repacking: an open file can't be deleted)
        RemoveTree(work);
    }
    std::lock_guard lock{g_mutex};
    g_progress.running = false;
    g_progress.finished = true;
    g_progress.done = g_done;
    g_progress.error = ok ? std::string{} : (g_cancel ? std::string{"canceled"} : error);
    g_progress.folder = ok ? into : std::string{};
    g_progress.stage = ok ? "Done" : "Canceled";
}

} // namespace

// ---------------------------------------------------------------------------------------------
// An NSP file's game (tools/nsp.py)

using Keys = std::map<std::string, std::vector<u8>>;

bool LoadKeys(const std::string& path, Keys& keys) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        char* eq = std::strchr(line, '=');
        if (!eq) {
            continue;
        }
        std::string k{line, static_cast<std::size_t>(eq - line)}, v{eq + 1};
        const auto trim = [](std::string& s) {
            while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\n' || s.back() == '\t')) {
                s.pop_back();
            }
            std::size_t a = 0;
            while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) {
                ++a;
            }
            s = s.substr(a);
        };
        trim(k);
        trim(v);
        for (char& c : k) {
            c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        std::vector<u8> bytes;
        bool hex = v.size() % 2 == 0 && !v.empty();
        for (std::size_t i = 0; hex && i < v.size(); i += 2) {
            const auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
            const int a = nib(v[i]), b = nib(v[i + 1]);
            if (a < 0 || b < 0) {
                hex = false;
                break;
            }
            bytes.push_back(static_cast<u8>(a << 4 | b));
        }
        if (hex) {
            keys[k] = std::move(bytes);
        }
    }
    std::fclose(f);
    return true;
}

const std::vector<u8>* Key(const Keys& keys, const std::string& name, std::size_t size) {
    const auto it = keys.find(name);
    return it == keys.end() || it->second.size() != size ? nullptr : &it->second;
}

std::string Hex2(int v) {
    char t[4];
    std::snprintf(t, sizeof t, "%02x", v & 0xFF);
    return t;
}

struct Pfs0Entry {
    u64 offset, size; // From the PFS0's start.
};

using ReadFn = std::function<bool(u64 at, void* to, std::size_t n)>;

bool Pfs0(const ReadFn& read, std::map<std::string, Pfs0Entry>& out) {
    u8 head[16];
    if (!read(0, head, 16) || std::memcmp(head, "PFS0", 4) != 0) {
        return false;
    }
    const u32 n = Rd32(head + 4), strsize = Rd32(head + 8);
    if (n > 4096 || strsize > (1u << 20)) {
        return false;
    }
    std::vector<u8> table(n * 24 + strsize + 1, 0);
    if (!read(16, table.data(), table.size() - 1)) {
        return false;
    }
    const u64 data = 16 + n * 24ull + strsize;
    for (u32 k = 0; k < n; ++k) {
        const u8* e = table.data() + k * 24;
        const u32 name = Rd32(e + 16);
        if (name >= strsize) {
            return false;
        }
        out[reinterpret_cast<const char*>(table.data() + n * 24 + name)] = {data + Rd64(e), Rd64(e + 8)};
    }
    return true;
}

/// A file read a stretch at a time (the NSP).
struct File {
    std::FILE* f{};
    std::function<bool(u64, void*, std::size_t)> source; // (a game card, in place of a file)
    ~File() {
        if (f) {
            std::fclose(f);
        }
    }
    bool ReadAt(u64 at, void* to, std::size_t n) {
        if (source) {
            return source(at, to, n);
        }
        return f && fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0 && std::fread(to, 1, n, f) == n;
    }
};

// ---------------------------------------------------------------------------------------------
// The game card in the slot, read only. Its image (an XCI) is its two storage areas one after the other: the "normal" one,
// with the card's header at its start, and the "secure" one, readable once the card has been put in secure mode (by opening
// its secure partition's file system, as the system does to start it). Reads are by whole pages of 0x200 bytes.

constexpr u64 kPage = 0x200;

struct CardState {
    bool open{};
    FsDeviceOperator op{};
    bool op_open{};
    FsFileSystem secure_fs{};
    bool secure_fs_open{};
    FsStorage area[2]{};
    bool area_open[2]{};
    u64 area_size[2]{};
    u64 size{}, whole{};
    std::vector<u8> cache;
    u64 cache_at{~0ull};
};
CardState g_card;
std::mutex g_card_mutex;

Result OpenCardStorage(FsStorage* out, u32 handle, u32 area) {
    const struct {
        u32 handle;
        u32 area;
    } in{handle, area};
    // (IFileSystemProxy's OpenGameCardStorage, which libnx has no call for)
    return serviceDispatchIn(fsGetServiceSession(), 30, in, .out_num_objects = 1, .out_objects = &out->s);
}

void CloseCardLocked() {
    for (int k = 0; k < 2; ++k) {
        if (g_card.area_open[k]) {
            fsStorageClose(&g_card.area[k]);
        }
    }
    if (g_card.secure_fs_open) {
        fsFsClose(&g_card.secure_fs);
    }
    if (g_card.op_open) {
        fsDeviceOperatorClose(&g_card.op);
    }
    g_card = CardState{};
}

std::string ResultText(Result rc) {
    char text[48];
    std::snprintf(text, sizeof text, " (%04u-%04u)", 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
    return text;
}

bool OpenCardLocked(std::string& error) {
    CloseCardLocked();
    Result rc = fsOpenDeviceOperator(&g_card.op);
    if (R_FAILED(rc)) {
        error = "could not query game card slot" + ResultText(rc);
        return false;
    }
    g_card.op_open = true;
    bool in = false;
    rc = fsDeviceOperatorIsGameCardInserted(&g_card.op, &in);
    if (R_FAILED(rc) || !in) {
        error = R_FAILED(rc) ? "could not query game card slot" + ResultText(rc) : "no game card inserted";
        CloseCardLocked();
        return false;
    }
    FsGameCardHandle handle{};
    rc = fsDeviceOperatorGetGameCardHandle(&g_card.op, &handle);
    if (R_SUCCEEDED(rc)) {
        rc = fsOpenGameCardFileSystem(&g_card.secure_fs, &handle, FsGameCardPartition_Secure); // (secure mode)
        g_card.secure_fs_open = R_SUCCEEDED(rc);
    }
    if (R_SUCCEEDED(rc)) {
        rc = fsDeviceOperatorGetGameCardHandle(&g_card.op, &handle); // (the card's handle, once in secure mode)
    }
    for (u32 k = 0; k < 2 && R_SUCCEEDED(rc); ++k) {
        rc = OpenCardStorage(&g_card.area[k], handle.value, k);
        g_card.area_open[k] = R_SUCCEEDED(rc);
        s64 size = 0;
        if (R_SUCCEEDED(rc)) {
            rc = fsStorageGetSize(&g_card.area[k], &size);
        }
        g_card.area_size[k] = static_cast<u64>(size);
    }
    if (R_FAILED(rc)) {
        error = "failed to open game card storage" + ResultText(rc);
        CloseCardLocked();
        return false;
    }
    g_card.whole = g_card.area_size[0] + g_card.area_size[1];
    u8 head[kPage];
    rc = fsStorageRead(&g_card.area[0], 0, head, kPage);
    if (R_FAILED(rc) || std::memcmp(head + 0x100, "HEAD", 4) != 0) {
        error = R_FAILED(rc) ? "could not read game card header" + ResultText(rc) : "unrecognized game card header";
        CloseCardLocked();
        return false;
    }
    // (its data ends at the page its header says: the rest of the card is unused)
    g_card.size = std::min(g_card.whole, (static_cast<u64>(Rd32(head + 0x118)) + 1) * kPage);
    g_card.open = true;
    return true;
}

/// Pages of the card's image, read across its two areas. `at` and `n` whole pages.
bool ReadCardPages(u64 at, u8* to, u64 n) {
    while (n) {
        const int k = at < g_card.area_size[0] ? 0 : 1;
        const u64 in = k ? at - g_card.area_size[0] : at;
        const u64 left = g_card.area_size[k] - in;
        const u64 take = std::min(n, left);
        if (!take || R_FAILED(fsStorageRead(&g_card.area[k], static_cast<s64>(in), to, take))) {
            return false;
        }
        at += take;
        to += take;
        n -= take;
    }
    return true;
}

/// A few bytes of the card's image, through a cache of a block of its pages (the card's mutex held).
bool ReadCard_Head(u64 at, u8* out, u64 n) {
    constexpr u64 kCache = 1 << 20;
    while (n) {
        const u64 block = at / kCache * kCache;
        if (g_card.cache_at != block) {
            const u64 size = std::min(kCache, g_card.whole - block);
            g_card.cache.resize(size);
            if (!ReadCardPages(block, g_card.cache.data(), size)) {
                g_card.cache_at = ~0ull;
                return false;
            }
            g_card.cache_at = block;
        }
        const u64 in = at - block;
        const u64 take = std::min(n, static_cast<u64>(g_card.cache.size()) - in);
        if (!take) {
            return false;
        }
        std::memcpy(out, g_card.cache.data() + in, take);
        at += take;
        out += take;
        n -= take;
    }
    return true;
}

/// Any bytes of the card's image (the readers of a dump ask for a few at a time): through a cache of a block's pages.
bool ReadCard(u64 at, void* to, std::size_t n) {
    std::lock_guard lock{g_card_mutex};
    if (!g_card.open || at + n > g_card.whole) {
        return false;
    }
    constexpr u64 kCache = 1 << 20;
    u8* out = static_cast<u8*>(to);
    if (n >= kCache) { // (a large read: the whole pages straight in, the ends through the cache)
        const u64 first = (at + kPage - 1) / kPage * kPage, last = (at + n) / kPage * kPage;
        if (last > first) {
            if (!ReadCardPages(first, out + (first - at), last - first)) {
                return false;
            }
            g_card.cache_at = ~0ull;
            g_card.cache.clear();
            bool ok = true;
            if (first > at) {
                ok = ReadCard_Head(at, out, first - at);
            }
            if (ok && at + n > last) {
                ok = ReadCard_Head(last, out + (last - at), at + n - last);
            }
            return ok;
        }
    }
    return ReadCard_Head(at, out, n);
}

struct Section {
    int index{}, fs{}, hash{}, crypto{};
    u64 start{}, end{};
    u8 ctr[8]{};          // The counter's upper half, as the counter has it (big endian).
    u64 data_off{}, data_size{};
    bool has_data{};
    bool packed{};        // Compressed (LZ4 in blocks): its table, by offset and size
    u64 packed_off{}, packed_size{};
    bool sparse{};
    bool patch{};         // An update's patch (BKTR)
    u64 rel_off{}, rel_size{}, sub_off{}, sub_size{};
};

class Nca {
public:
    Nca(File& f, u64 base, u64 size) : f{f}, base{base}, size{size} {}

    /// The header read with the keys. False, with `why`, when it can't be.
    bool Open(const Keys& keys, const std::map<std::string, std::vector<u8>>& title_keys) {
        const auto* hk = Key(keys, "header_key", 32);
        if (!hk) {
            why = "missing header_key in prod.keys";
            return false;
        }
        std::vector<u8> enc(0xC00);
        h.resize(0xC00);
        if (!f.ReadAt(base, enc.data(), enc.size())) {
            why = "could not read NCA header";
            return false;
        }
        Aes128XtsContext xts;
        aes128XtsContextCreate(&xts, hk->data(), hk->data() + 16, false);
        for (u64 s = 0; s < 6; ++s) {
            aes128XtsContextResetSector(&xts, s, true);
            aes128XtsDecrypt(&xts, h.data() + s * 0x200, enc.data() + s * 0x200, 0x200);
        }
        if (std::memcmp(h.data() + 0x200, "NCA3", 4) != 0) {
            why = "unrecognized NCA3 header (check prod.keys)";
            return false;
        }
        content_type = h[0x205];
        program_id = Rd64(h.data() + 0x210);
        const int generation = std::max(h[0x206], h[0x220]);
        const int key_index = std::max(generation - 1, 0);
        const u8* rights = h.data() + 0x230;
        bool any = false;
        for (int k = 0; k < 16; ++k) {
            any = any || rights[k];
        }
        if (any) {
            const auto it = title_keys.find(std::string{reinterpret_cast<const char*>(rights), 16});
            const auto* kek = Key(keys, "titlekek_" + Hex2(key_index), 16);
            if (it == title_keys.end()) {
                why = "missing title-key ticket (.tik) in archive";
            } else if (!kek) {
                why = "missing titlekek_" + Hex2(key_index) + " in prod.keys (outdated keys)";
            } else {
                Aes128Context ecb;
                aes128ContextCreate(&ecb, kek->data(), false);
                aes128DecryptBlock(&ecb, key, it->second.data());
                has_key = true;
            }
        } else {
            const auto* kaek = Key(keys, "key_area_key_application_" + Hex2(key_index), 16);
            if (!kaek) {
                why = "missing key_area_key_application_" + Hex2(key_index) + " in prod.keys";
            } else {
                Aes128Context ecb;
                aes128ContextCreate(&ecb, kaek->data(), false);
                aes128DecryptBlock(&ecb, key, h.data() + 0x300 + 0x20);
                has_key = true;
            }
        }
        for (int i = 0; i < 4; ++i) {
            const u32 start = Rd32(h.data() + 0x240 + i * 0x10), end = Rd32(h.data() + 0x244 + i * 0x10);
            if (!end) {
                continue;
            }
            const u8* fh = h.data() + 0x400 + i * 0x200;
            Section s;
            s.index = i;
            s.start = start * 0x200ull;
            s.end = end * 0x200ull;
            s.fs = fh[2];
            s.hash = fh[3];
            s.crypto = fh[4];
            for (int k = 0; k < 8; ++k) {
                s.ctr[k] = fh[0x147 - k];
            }
            if (fh[3] == 2) {
                s.data_off = Rd64(fh + 0x40);
                s.data_size = Rd64(fh + 0x48);
                s.has_data = true;
            } else if (fh[3] == 3 && std::memcmp(fh + 8, "IVFC", 4) == 0) {
                s.data_off = Rd64(fh + 8 + 0x10 + 5 * 0x18);
                s.data_size = Rd64(fh + 8 + 0x10 + 5 * 0x18 + 8);
                s.has_data = true;
            }
            if (std::memcmp(fh + 0x188, "BKTR", 4) == 0 && Rd64(fh + 0x180)) {
                s.packed = true;
                s.packed_off = Rd64(fh + 0x178);
                s.packed_size = Rd64(fh + 0x180);
            }
            for (int k = 0x148; k < 0x178; ++k) {
                s.sparse = s.sparse || fh[k];
            }
            if (std::memcmp(fh + 0x110, "BKTR", 4) == 0 && std::memcmp(fh + 0x130, "BKTR", 4) == 0) {
                s.patch = true;
                s.rel_off = Rd64(fh + 0x100);
                s.rel_size = Rd64(fh + 0x108);
                s.sub_off = Rd64(fh + 0x120);
                s.sub_size = Rd64(fh + 0x128);
            }
            sections.push_back(s);
        }
        return true;
    }

    /// n bytes at pos in the section, decrypted with AES-CTR (upper: the counter's upper half; the section's own if null).
    bool Raw(const Section& s, u64 pos, u8* to, std::size_t n, const u8* upper = nullptr) {
        if (!has_key) {
            return false;
        }
        pos += s.start;
        const u64 from = pos & ~u64{15}, to_end = (pos + n + 15) & ~u64{15};
        buf.resize(static_cast<std::size_t>(to_end - from));
        if (!f.ReadAt(base + from, buf.data(), buf.size())) {
            return false;
        }
        u8 ctr[16];
        std::memcpy(ctr, upper ? upper : s.ctr, 8);
        const u64 block = from >> 4;
        for (int k = 0; k < 8; ++k) {
            ctr[8 + k] = static_cast<u8>(block >> (56 - 8 * k));
        }
        Aes128CtrContext c;
        aes128CtrContextCreate(&c, key, ctr);
        aes128CtrCrypt(&c, buf.data(), buf.data(), buf.size());
        std::memcpy(to, buf.data() + (pos & 15), n);
        return true;
    }

    /// n bytes at off in the section's data, decrypted.
    bool Read(const Section& s, u64 off, u8* to, std::size_t n) {
        const u64 pos = s.data_off + off;
        if (s.patch) {
            return Patched(s, pos, to, n);
        }
        if (s.crypto == 1) {
            return f.ReadAt(base + s.start + pos, to, n);
        }
        if (s.crypto == 3) {
            return Raw(s, pos, to, n);
        }
        why = "unsupported NCA encryption type (" + std::to_string(s.crypto) + ")";
        return false;
    }

    // An update's patch: where each stretch of the patched RomFS is (in the patch, or in the game's own), and the counter each
    // stretch of the patch was encrypted with.
    Nca* under{};
    const Section* under_section{};

    bool Tables(const Section& s) {
        if (tables_read) {
            return true;
        }
        tables_read = true;
        std::vector<u8> t(static_cast<std::size_t>(s.rel_size));
        if (!Raw(s, s.rel_off, t.data(), t.size())) {
            return false;
        }
        const u32 buckets = Rd32(t.data() + 4);
        patched_size = Rd64(t.data() + 8);
        for (u32 b = 0; b < buckets; ++b) {
            const std::size_t at = 0x4000 * (b + 1);
            if (at + 0x10 > t.size()) {
                return false;
            }
            const u32 count = Rd32(t.data() + at + 4);
            for (u32 e = 0; e < count; ++e) {
                const u8* p = t.data() + at + 0x10 + e * 0x14;
                if (p + 0x14 > t.data() + t.size()) {
                    return false;
                }
                where.push_back({Rd64(p), Rd64(p + 8), Rd32(p + 16)});
            }
        }
        std::vector<u8> c(static_cast<std::size_t>(s.sub_size));
        if (!Raw(s, s.sub_off, c.data(), c.size())) {
            return false;
        }
        const u32 cb = Rd32(c.data() + 4);
        for (u32 b = 0; b < cb; ++b) {
            const std::size_t at = 0x4000 * (b + 1);
            if (at + 0x10 > c.size()) {
                return false;
            }
            const u32 count = Rd32(c.data() + at + 4);
            for (u32 e = 0; e < count; ++e) {
                const u8* p = c.data() + at + 0x10 + e * 0x10;
                if (p + 0x10 > c.data() + c.size()) {
                    return false;
                }
                counters.push_back({Rd64(p), Rd32(p + 12)});
            }
        }
        counters.push_back({s.rel_off, static_cast<u32>(s.ctr[4]) << 24 | static_cast<u32>(s.ctr[5]) << 16 |
                                           static_cast<u32>(s.ctr[6]) << 8 | s.ctr[7]});
        return !where.empty();
    }

    bool Patched(const Section& s, u64 pos, u8* to, std::size_t n) {
        if (!Tables(s)) {
            why = "could not read update patch tables";
            return false;
        }
        while (n) {
            auto it = std::upper_bound(where.begin(), where.end(), pos, [](u64 p, const Where& w) { return p < w.virt; });
            if (it == where.begin()) {
                return false;
            }
            --it;
            const u64 end = it + 1 != where.end() ? (it + 1)->virt : patched_size;
            if (end <= pos) {
                return false;
            }
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, end - pos));
            u64 src = it->phys + (pos - it->virt);
            if (!it->in_patch) {
                if (!under || !under_section) {
                    why = "update NCA requires base game NCA";
                    return false;
                }
                if (!under->Raw(*under_section, src, to, take)) {
                    return false;
                }
            } else {
                std::size_t left = take;
                u8* p = to;
                while (left) {
                    auto c = std::upper_bound(counters.begin(), counters.end(), src, [](u64 v, const Counter& k) { return v < k.at; });
                    if (c == counters.begin()) {
                        return false;
                    }
                    --c;
                    const u64 stop = c + 1 != counters.end() ? (c + 1)->at : src + left;
                    const std::size_t part = static_cast<std::size_t>(std::min<u64>(left, stop - src));
                    u8 upper[8];
                    std::memcpy(upper, s.ctr, 4);
                    upper[4] = static_cast<u8>(c->value >> 24);
                    upper[5] = static_cast<u8>(c->value >> 16);
                    upper[6] = static_cast<u8>(c->value >> 8);
                    upper[7] = static_cast<u8>(c->value);
                    if (!Raw(s, src, p, part, upper)) {
                        return false;
                    }
                    src += part;
                    p += part;
                    left -= part;
                }
            }
            pos += take;
            to += take;
            n -= take;
        }
        return true;
    }

    /// Where each stretch of the section's data is in the files (rom32.map: a 32-bit game's files read from its NSP where it is,
    /// by the module the Switch 1's menu puts in with its code, loader/rom32). `own`: the number of this NCA's file and key;
    /// `under_file`: the game's NCA's (an update's patch lays its stretches over the game's).
    struct Stretch {
        u64 at, size, file_at, nca_at;
        u8 upper[8];
        u8 file, key, crypto;
    };
    bool Stretches(const Section& s, u8 own, u8 under_file, std::vector<Stretch>& out) {
        if (!has_key && s.crypto != 1) {
            return false;
        }
        if (!s.patch) {
            if (s.crypto != 1 && s.crypto != 3) {
                why = "unsupported NCA encryption type (" + std::to_string(s.crypto) + ")";
                return false;
            }
            Stretch t{0, s.data_size, base + s.start + s.data_off, s.start + s.data_off, {}, own, own, static_cast<u8>(s.crypto)};
            std::memcpy(t.upper, s.ctr, 8);
            out.push_back(t);
            return true;
        }
        if (!Tables(s) || !under || !under_section) {
            why = "could not read update patch tables";
            return false;
        }
        const u64 lo_all = s.data_off, hi_all = s.data_off + s.data_size;
        for (std::size_t i = 0; i < where.size(); ++i) {
            const Where& w = where[i];
            const u64 end = i + 1 < where.size() ? where[i + 1].virt : patched_size;
            u64 lo = std::max(w.virt, lo_all);
            const u64 hi = std::min(end, hi_all);
            if (lo >= hi) {
                continue;
            }
            u64 src = w.phys + (lo - w.virt), n = hi - lo;
            if (!w.in_patch) {
                // (the base game's own: as its section is, plain or AES-CTR)
                if (under_section->crypto != 1 && under_section->crypto != 3) {
                    why = "unsupported NCA encryption type (" + std::to_string(under_section->crypto) + ")";
                    return false;
                }
                Stretch t{lo - lo_all, n, under->base + under_section->start + src, under_section->start + src, {}, under_file, 0,
                          static_cast<u8>(under_section->crypto)};
                std::memcpy(t.upper, under_section->ctr, 8);
                out.push_back(t);
                continue;
            }
            while (n) {
                auto c = std::upper_bound(counters.begin(), counters.end(), src, [](u64 v, const Counter& k) { return v < k.at; });
                if (c == counters.begin()) {
                    return false;
                }
                --c;
                const u64 stop = c + 1 != counters.end() ? (c + 1)->at : src + n;
                const u64 part = std::min<u64>(n, stop - src);
                Stretch t{lo - lo_all, part, base + s.start + src, s.start + src, {}, own, 1, 3};
                std::memcpy(t.upper, s.ctr, 4);
                t.upper[4] = static_cast<u8>(c->value >> 24);
                t.upper[5] = static_cast<u8>(c->value >> 16);
                t.upper[6] = static_cast<u8>(c->value >> 8);
                t.upper[7] = static_cast<u8>(c->value);
                out.push_back(t);
                lo += part, src += part, n -= part;
            }
        }
        return !out.empty();
    }

    File& f;
    u64 base, size;
    std::vector<u8> h;
    int content_type{-1};
    u64 program_id{};
    u8 key[16]{};
    bool has_key{};
    std::string why;
    std::vector<Section> sections;

private:
    struct Where {
        u64 virt, phys;
        u32 in_patch;
    };
    struct Counter {
        u64 at;
        u32 value;
    };
    std::vector<u8> buf;
    bool tables_read{};
    u64 patched_size{};
    std::vector<Where> where;
    std::vector<Counter> counters;
};

struct Nsp {
    File file;
    std::vector<std::unique_ptr<Nca>> ncas;
    Nca* program{};
    Nca* control{};
    std::string why; // Why no program could be opened.
    // Every game in it (a game card of a collection has several): its title, and the size of its largest program NCA.
    std::map<u64, u64> programs;
};

/// The files of an HFS0 (a game card's partitions), offsets from the dump's start (tools/nsp.py's hfs0).
bool Hfs0(File& f, u64 base, std::map<std::string, Pfs0Entry>& out) {
    u8 head[16];
    if (!f.ReadAt(base, head, 16) || std::memcmp(head, "HFS0", 4) != 0) {
        return false;
    }
    const u32 n = Rd32(head + 4), strsize = Rd32(head + 8);
    if (n > 4096 || strsize > (1u << 20)) {
        return false;
    }
    std::vector<u8> table(n * 0x40ull + strsize + 1, 0);
    if (!f.ReadAt(base + 16, table.data(), table.size() - 1)) {
        return false;
    }
    const u64 data = base + 16 + n * 0x40ull + strsize;
    for (u32 k = 0; k < n; ++k) {
        const u8* e = table.data() + k * 0x40;
        const u32 name = Rd32(e + 16);
        if (name >= strsize) {
            return false;
        }
        out[reinterpret_cast<const char*>(table.data() + n * 0x40 + name)] = {data + Rd64(e), Rd64(e + 8)};
    }
    return true;
}

bool IsPatch(const Nca& n) {
    for (const Section& s : n.sections) {
        if (s.patch) {
            return true;
        }
    }
    return false;
}

/// The NCAs of an NSP, or of a game card's dump (XCI: its "secure" partition's), each with its header read.
bool ReadNcas(const std::string& path, const Keys& keys, Nsp& nsp, std::string& error) {
    if (path == kCard) {
        {
            std::lock_guard lock{g_card_mutex};
            if (!g_card.open && !OpenCardLocked(error)) {
                return false;
            }
        }
        nsp.file.source = ReadCard;
    } else if (std::vector<Nup::Part> parts = Nup::PartsOf(path); parts.size() > 1 || (!parts.empty() && Nup::RemoteNamed(path))) {
        // (in parts, "Game.nsp.001", "Game.nsp.002"...: read as the one file they were)
        auto reader = std::make_shared<Nup::Reader>(std::move(parts));
        nsp.file.source = [reader](u64 at, void* to, std::size_t n) { return reader->ReadAt(at, to, n); };
    } else {
        nsp.file.f = std::fopen((parts.empty() ? path : parts[0].path).c_str(), "rb"); // (a folder with the one part: that part)
    }
    if (!nsp.file.f && !nsp.file.source) {
        error = "could not open file";
        return false;
    }
    std::map<std::string, Pfs0Entry> files;
    u8 magic[4] = {};
    // (some dumps have the card's 4 KB key area first: everything is that much further on)
    const auto head_at = [&](u64 from) { return nsp.file.ReadAt(from + 0x100, magic, 4) && std::memcmp(magic, "HEAD", 4) == 0; };
    const bool plain = head_at(0);
    if (plain || head_at(0x1000)) {
        const u64 from = plain ? 0 : 0x1000;
        u8 at[8];
        std::map<std::string, Pfs0Entry> parts;
        if (!nsp.file.ReadAt(from + 0x130, at, 8) || !Hfs0(nsp.file, from + Rd64(at), parts) || !parts.count("secure") ||
            !Hfs0(nsp.file, parts["secure"].offset, files)) {
            error = "invalid XCI dump (missing \"secure\" partition)";
            return false;
        }
    } else if (!Pfs0([&](u64 at, void* to, std::size_t n) { return nsp.file.ReadAt(at, to, n); }, files)) {
        error = "invalid NSP archive (missing PFS0 header)";
        return false;
    }
    std::map<std::string, std::vector<u8>> title_keys;
    for (const auto& [name, e] : files) {
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tik") == 0 && e.size >= 0x2C0 && e.size < 0x10000) {
            std::vector<u8> t(static_cast<std::size_t>(e.size));
            // (a ticket with an RSA-2048 signature, common: its title key block at 0x180, its rights id at 0x2A0)
            if (nsp.file.ReadAt(e.offset, t.data(), t.size()) && Rd32(t.data()) == 0x10004 && t[0x281] == 0) {
                title_keys[std::string{reinterpret_cast<const char*>(t.data() + 0x2A0), 16}].assign(t.begin() + 0x180, t.begin() + 0x190);
            }
        }
    }
    for (const auto& [name, e] : files) {
        if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".nca") != 0) {
            continue;
        }
        auto nca = std::make_unique<Nca>(nsp.file, e.offset, e.size);
        if (!nca->Open(keys, title_keys)) {
            nsp.why = nca->why;
            continue;
        }
        if (nca->content_type == 0) {
            u64& largest = nsp.programs[nca->program_id & ~0xFFFull];
            largest = std::max(largest, e.size);
        }
        nsp.ncas.push_back(std::move(nca));
    }
    return true;
}

/// An NSP's or a dump's game, its keys had. `want`: which game, when it holds more than one (0: the largest). A game card may carry
/// the game's update too: its program then is the update's, over the game's.
/// of_program: of a title of several programs (a collection's games, ids ...000, ...001 and on), the one to take, for an update to be
/// of the same program as the game's: another one's patch over its files is nonsense. The largest when it has none of that id.
bool OpenNsp(const std::string& path, const Keys& keys, Nsp& nsp, std::string& error, u64 want = 0, u64 of_program = 0) {
    if (!ReadNcas(path, keys, nsp, error)) {
        return false;
    }
    // the game: the one asked for, else the largest
    u64 game = 0, most = 0;
    for (const auto& [t, size] : nsp.programs) {
        if (want ? t == (want & ~0xFFFull) : size > most) {
            game = t;
            most = size;
        }
    }
    Nca* base = nullptr;
    Nca* patch = nullptr;
    const auto larger = [](const Nca* which, const Nca& nca, u64 program) {
        if (!which) {
            return true;
        }
        if (program && which->program_id != nca.program_id && (which->program_id == program || nca.program_id == program)) {
            return nca.program_id == program;
        }
        return nca.size > which->size;
    };
    for (const auto& nca : nsp.ncas) {
        if ((nca->program_id & ~0xFFFull) != game) {
            continue;
        }
        if (nca->content_type == 0) {
            if (!IsPatch(*nca) && larger(base, *nca, of_program)) {
                base = nca.get();
            }
        } else if (nca->content_type == 2 && (!nsp.control || (nca->program_id & 0x800))) {
            nsp.control = nca.get(); // (an update's control data, when the card has it: its name and version are the newer)
        }
    }
    for (const auto& nca : nsp.ncas) {
        if ((nca->program_id & ~0xFFFull) == game && nca->content_type == 0 && IsPatch(*nca) &&
            larger(patch, *nca, base ? base->program_id : of_program)) {
            patch = nca.get();
        }
    }
    if (patch && base) {
        for (const Section& s : base->sections) {
            if (s.fs == 0 && s.has_data && !patch->under_section) {
                patch->under = base;
                patch->under_section = &s;
            }
        }
        nsp.program = patch;
    } else {
        nsp.program = base ? base : patch;
    }
    if (nsp.program && !nsp.program->has_key) {
        nsp.why = nsp.program->why;
    }
    if (!nsp.program) {
        error = "no readable program NCA found" + (nsp.why.empty() ? std::string{} : " (" + nsp.why + ")");
        return false;
    }
    if (!nsp.program->has_key) {
        error = nsp.program->why;
        return false;
    }
    return true;
}

/// LZ4 (a block of it): out must be exactly as large as the block unpacks to.
bool Lz4(const u8* in, std::size_t n, u8* out, std::size_t size) {
    std::size_t i = 0, o = 0;
    while (i < n) {
        const u8 token = in[i++];
        std::size_t lit = token >> 4;
        if (lit == 15) {
            u8 b;
            do {
                if (i >= n) {
                    return false;
                }
                b = in[i++];
                lit += b;
            } while (b == 255);
        }
        if (i + lit > n || o + lit > size) {
            return false;
        }
        std::memcpy(out + o, in + i, lit);
        i += lit;
        o += lit;
        if (i >= n) {
            break; // (the last sequence has literals only)
        }
        if (i + 2 > n) {
            return false;
        }
        const std::size_t offset = in[i] | in[i + 1] << 8;
        i += 2;
        std::size_t len = token & 15;
        if (len == 15) {
            u8 b;
            do {
                if (i >= n) {
                    return false;
                }
                b = in[i++];
                len += b;
            } while (b == 255);
        }
        len += 4;
        if (offset == 0 || offset > o || o + len > size) {
            return false;
        }
        for (std::size_t k = 0; k < len; ++k, ++o) {
            out[o] = out[o - offset];
        }
    }
    return o == size;
}

/// The size of a RomFS section once written out: a compressed one's unpacked size, from its table of blocks.
u64 RomfsSize(Nca& nca, const Section& s) {
    if (!s.packed) {
        return s.data_size;
    }
    u8 head[16];
    return nca.Read(s, s.packed_off, head, sizeof head) ? Rd64(head + 8) : s.data_size;
}

/// The program NCA's RomFS section written out as a game reads it: as it is, or a compressed one unpacked.
bool WriteNspRomfs(Nca& nca, const Section& s, Out& out, std::string& error) {
    if (s.sparse || (nca.under_section && nca.under_section->sparse)) {
        error = "sparse RomFS sections are not supported";
        return false;
    }
    static std::vector<u8> block(16 << 20);
    if (!s.packed) {
        for (u64 at = 0; at < s.data_size; at += block.size()) {
            if (g_cancel) {
                error = "stopped";
                return false;
            }
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(block.size(), s.data_size - at));
            if (!nca.Read(s, at, block.data(), take)) {
                error = "could not read RomFS" + (nca.why.empty() ? std::string{} : ": " + nca.why);
                return false;
            }
            if (!out.Write(block.data(), take)) {
                error = "could not write romfs.bin (check free SD card space)";
                return false;
            }
        }
        return true;
    }
    // compressed: a run of blocks, each kept as it was, as zeros or as LZ4; a table at the end says which, and where each goes
    std::vector<u8> t(static_cast<std::size_t>(s.packed_size));
    if (!nca.Read(s, s.packed_off, t.data(), t.size())) {
        error = "could not read RomFS block table";
        return false;
    }
    struct Entry {
        u64 virt, phys;
        u8 kind;
        u32 kept;
    };
    std::vector<Entry> entries;
    const u64 total = Rd64(t.data() + 8);
    const u32 buckets = Rd32(t.data() + 4);
    for (u32 k = 0; k < buckets; ++k) {
        const std::size_t at = 0x4000 * (k + 1);
        if (at + 0x10 > t.size()) {
            break;
        }
        const u32 count = Rd32(t.data() + at + 4);
        for (u32 e = 0; e < count; ++e) {
            const u8* p = t.data() + at + 0x10 + e * 0x18;
            if (p + 0x18 > t.data() + t.size()) {
                break;
            }
            entries.push_back({Rd64(p), Rd64(p + 8), p[16], Rd32(p + 20)});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.virt < b.virt; });
    std::vector<u8> plain, packed;
    u64 written = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (g_cancel) {
            error = "stopped";
            return false;
        }
        const Entry& e = entries[i];
        const u64 n = (i + 1 < entries.size() ? entries[i + 1].virt : total) - e.virt;
        if (e.virt != written || n > (1ull << 31)) {
            error = "gap in RomFS block table";
            return false;
        }
        plain.resize(static_cast<std::size_t>(n));
        bool ok = true;
        if (e.kind == 1) {
            std::fill(plain.begin(), plain.end(), 0);
        } else if (e.kind == 0) {
            ok = nca.Read(s, e.phys, plain.data(), plain.size());
        } else if (e.kind == 3) {
            packed.resize(e.kept);
            ok = nca.Read(s, e.phys, packed.data(), packed.size()) && Lz4(packed.data(), packed.size(), plain.data(), plain.size());
        } else {
            error = "unsupported RomFS block compression";
            return false;
        }
        if (!ok) {
            error = "could not read RomFS block";
            return false;
        }
        if (!out.Write(plain.data(), plain.size())) {
            error = "could not write romfs.bin (check free SD card space)";
            return false;
        }
        written += n;
    }
    return true;
}

/// A small RomFS image's root files: {name: bytes} (the control NCA's: control.nacp, icon_*.dat).
std::map<std::string, std::vector<u8>> RomfsRoot(const std::vector<u8>& image) {
    std::map<std::string, std::vector<u8>> out;
    if (image.size() < 0x50 || Rd64(image.data()) != 0x50) {
        return out;
    }
    const u64 table = Rd64(image.data() + 7 * 8), table_size = Rd64(image.data() + 8 * 8), data = Rd64(image.data() + 9 * 8);
    if (table + table_size > image.size()) {
        return out;
    }
    for (u64 at = 0; at + 0x20 <= table_size;) {
        const u8* e = image.data() + table + at;
        const u64 off = Rd64(e + 8), n = Rd64(e + 16);
        const u32 name = Rd32(e + 28);
        if (name > 0x300 || at + 0x20 + name > table_size) {
            break;
        }
        if (data + off + n <= image.size()) {
            out[std::string{reinterpret_cast<const char*>(e + 0x20), name}].assign(image.begin() + static_cast<long>(data + off),
                                                                                    image.begin() + static_cast<long>(data + off + n));
        }
        at += 0x20 + ((name + 3) & ~3u);
    }
    return out;
}

Facts ControlFacts(Nca* control, u64 title_id) {
    Facts facts;
    facts.title_id = title_id;
    if (!control || !control->has_key) {
        return facts;
    }
    for (const Section& s : control->sections) {
        if (s.fs != 0 || !s.has_data || s.data_size > (64u << 20)) {
            continue;
        }
        std::vector<u8> image(static_cast<std::size_t>(s.data_size));
        if (!control->Read(s, 0, image.data(), image.size())) {
            continue;
        }
        auto files = RomfsRoot(image);
        facts.nacp = files["control.nacp"];
        Nup::FromNacp(facts.nacp, facts.title, facts.publisher, facts.version);
        const auto en = files.find("icon_AmericanEnglish.dat");
        for (const auto& [name, bytes] : files) {
            if (name.rfind("icon_", 0) == 0 && bytes.size() > 2 && bytes[0] == 0xFF && bytes[1] == 0xD8 && facts.icon.empty()) {
                facts.icon = bytes;
            }
        }
        if (en != files.end() && en->second.size() > 2 && en->second[0] == 0xFF) {
            facts.icon = en->second;
        }
        break;
    }
    return facts;
}

} // namespace
// The 32-bit module that gives a 32-bit game its files from its NSP where it is (loader/rom32, built into the menu: rom32_nso.S)
extern "C" const u8 kRom32Nso[], kRom32NsoEnd[];
namespace {

constexpr std::size_t kRom32Tables = 6u << 20; // (the room the module has for the map's tables: rom32.c's TABLES_SIZE)

/// A file's path as the console's file system service takes it on the card ("/nx2-flow/games/..."): empty for one not on it.
std::string Rom32Path(const std::string& path) {
    if (path.rfind("sdmc:/", 0) != 0 || path.size() - 5 >= 0x300) {
        return {};
    }
    std::vector<Nup::Part> parts = Nup::PartsOf(path);
    if (parts.size() > 1 || Nup::RemoteNamed(path)) {
        return {};
    }
    return path.substr(5);
}

/// The map of a prepared game's files in its NSP (and its update's): the RomFS section's stretches in the files, and its blocks
/// when it is compressed. Version 2, rom32.map, for the 32-bit module (loader/rom32/rom32.c says what it holds, all of it read into
/// its memory); version 3, romfs.map, for the 64-bit stand-in module (the kaiHEN fork's standin/source/romfs.inc): the same, then
/// the first place of each 256 stretches and of each 256 blocks, by which it reads the tables a page at a time.
bool WriteRom32Map(Nca& program, const Section& romfs, const std::vector<std::string>& files, bool update_apart, const std::string& to,
                   std::string& error, u32 version = 2) {
    if (romfs.sparse || (program.under_section && program.under_section->sparse)) {
        error = "sparse RomFS sections are not supported";
        return false;
    }
    std::vector<Nca::Stretch> stretches;
    const u8 own = romfs.patch && update_apart ? 1 : 0;
    if (!program.Stretches(romfs, own, 0, stretches)) {
        error = "could not map the RomFS" + (program.why.empty() ? std::string{} : ": " + program.why);
        return false;
    }
    std::sort(stretches.begin(), stretches.end(), [](const Nca::Stretch& a, const Nca::Stretch& b) { return a.at < b.at; });
    struct Block {
        u64 virt, phys;
        u32 kept;
        u8 kind;
    };
    std::vector<Block> blocks;
    u64 image = romfs.data_size;
    if (romfs.packed) {
        std::vector<u8> t(static_cast<std::size_t>(romfs.packed_size));
        if (!program.Read(romfs, romfs.packed_off, t.data(), t.size())) {
            error = "could not read RomFS block table";
            return false;
        }
        image = Rd64(t.data() + 8);
        const u32 buckets = Rd32(t.data() + 4);
        for (u32 k = 0; k < buckets; ++k) {
            const std::size_t at = 0x4000 * (k + 1);
            if (at + 0x10 > t.size()) {
                break;
            }
            const u32 count = Rd32(t.data() + at + 4);
            for (u32 e = 0; e < count; ++e) {
                const u8* p = t.data() + at + 0x10 + e * 0x18;
                if (p + 0x18 > t.data() + t.size()) {
                    break;
                }
                blocks.push_back({Rd64(p), Rd64(p + 8), Rd32(p + 20), p[16]});
            }
        }
        std::sort(blocks.begin(), blocks.end(), [](const Block& a, const Block& b) { return a.virt < b.virt; });
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            const u64 n = (i + 1 < blocks.size() ? blocks[i + 1].virt : image) - blocks[i].virt;
            if (blocks[i].kind == 3 && (n > 0x40000 || blocks[i].kept > 0x40000)) { // (rom32.c's BLOCK_MAX, romfs.inc's ROM_BLOCK_MOST)
                error = "a compressed RomFS block is larger than the module takes";
                return false;
            }
            if (blocks[i].kind != 0 && blocks[i].kind != 1 && blocks[i].kind != 3) {
                error = "unsupported RomFS block compression";
                return false;
            }
        }
    }
    constexpr std::size_t kPage = 256, kPagesMost = 16384; // (romfs.inc's ROM_PAGE, ROM_PAGES_MOST)
    if (version == 2 ? stretches.size() * 48 + blocks.size() * 24 > kRom32Tables
                     : stretches.size() > kPage * kPagesMost || blocks.size() > kPage * kPagesMost) {
        error = "the RomFS has too many pieces for the module (" + std::to_string(stretches.size()) + " stretches, " +
                std::to_string(blocks.size()) + " blocks)";
        return false;
    }
    std::vector<u8> m(32);
    std::memcpy(m.data(), "NXR32MAP", 8);
    Wr32(m.data() + 8, version);
    Wr32(m.data() + 12, static_cast<u32>(stretches.size()));
    Wr64(m.data() + 16, image);
    Wr32(m.data() + 24, static_cast<u32>(files.size()));
    Wr32(m.data() + 28, static_cast<u32>(blocks.size()));
    for (const std::string& f : files) {
        std::vector<u8> name(0x300);
        std::memcpy(name.data(), f.data(), std::min<std::size_t>(f.size(), 0x2FF));
        m.insert(m.end(), name.begin(), name.end());
    }
    // the keys: 0, the game's NCA's (or the only one's); 1, its update's
    const Nca* game = romfs.patch && program.under ? program.under : &program;
    const u8* keys[4] = {game->key, romfs.patch ? program.key : nullptr, nullptr, nullptr};
    for (const u8* k : keys) {
        u8 zero[16]{};
        m.insert(m.end(), k ? k : zero, (k ? k : zero) + 16);
    }
    for (const Nca::Stretch& t : stretches) {
        u8 e[48]{};
        Wr64(e, t.at), Wr64(e + 8, t.size), Wr64(e + 16, t.file_at), Wr64(e + 24, t.nca_at);
        std::memcpy(e + 32, t.upper, 8);
        e[40] = t.file, e[41] = t.key, e[42] = t.crypto;
        m.insert(m.end(), e, e + 48);
    }
    for (const Block& b : blocks) {
        u8 e[24]{};
        Wr64(e, b.virt), Wr64(e + 8, b.phys), Wr32(e + 16, b.kept);
        e[20] = b.kind;
        m.insert(m.end(), e, e + 24);
    }
    if (version >= 3) {
        for (std::size_t i = 0; i < stretches.size(); i += kPage) {
            u8 e[8];
            Wr64(e, stretches[i].at);
            m.insert(m.end(), e, e + 8);
        }
        for (std::size_t i = 0; i < blocks.size(); i += kPage) {
            u8 e[8];
            Wr64(e, blocks[i].virt);
            m.insert(m.end(), e, e + 8);
        }
    }
    if (!WriteSmall(to, m.data(), m.size())) {
        error = "could not write the map of the game's files";
        return false;
    }
    return true;
}

/// The game's main.npdm let use the SD card (its file system service's permission bit 21, SdCard, in ACI0's and ACID's file
/// system access): the module reads the game's NSP from it. False when it isn't a main.npdm that can be read.
bool NpdmWithSdCard(std::vector<u8>& npdm) {
    constexpr u64 kSdCard = 1ull << 21;
    if (npdm.size() < 0x80 || std::memcmp(npdm.data(), "META", 4) != 0) {
        return false;
    }
    const u32 aci0 = Rd32(npdm.data() + 0x70), acid = Rd32(npdm.data() + 0x78);
    if (aci0 + 0x28 > npdm.size() || acid + 0x228 > npdm.size() || std::memcmp(npdm.data() + aci0, "ACI0", 4) != 0 ||
        std::memcmp(npdm.data() + acid + 0x200, "ACID", 4) != 0) {
        return false;
    }
    const u32 fah = aci0 + Rd32(npdm.data() + aci0 + 0x20), fac = acid + Rd32(npdm.data() + acid + 0x220);
    if (fah + 12 > npdm.size() || fac + 12 > npdm.size()) {
        return false;
    }
    Wr64(npdm.data() + fah + 4, Rd64(npdm.data() + fah + 4) | kSdCard);
    Wr64(npdm.data() + fac + 4, Rd64(npdm.data() + fac + 4) | kSdCard);
    return true;
}

/// prepare: 0, unpacked; 1, a 32-bit game prepared in place of unpacked: its code only, with the module that reads its files from
/// its NSP (and its update's) where they are (loader/rom32), and their map, rom32.map; 2, a 64-bit game prepared: its code only and
/// the map, romfs.map, by which the stand-in module that goes in with it at its start (the kaiHEN fork's standin) reads its files.
void RunNsp(std::string path, std::string update_path, std::string keys_path, std::string into, u64 want, int prepare) {
    const bool rom32 = prepare == 1;
    std::string error;
    const std::string work = Parent(into) + "/." + into.substr(into.rfind('/') + 1) + ".unpacking";
    Keys keys;
    Nsp nsp, update;
    bool ok = LoadKeys(keys_path, keys);
    if (!ok) {
        error = "could not read console keys: " + keys_path;
    }
    ok = ok && OpenNsp(path, keys, nsp, error, want);
    Nca* program = nsp.program;
    if (ok && !update_path.empty()) {
        // the game as its update leaves it: the update's program (an update brings all of it), and the game's RomFS with the
        // update's patch over it
        Stage("Reading update...");
        ok = OpenNsp(update_path, keys, update, error, program->program_id, program->program_id);
        if (!ok) {
            error = "update NSP: " + error;
        } else {
            // (over the game's own files: the game's program, not an update the dump already had)
            Nca* base = program->under ? program->under : program;
            for (const Section& s : base->sections) {
                if (s.fs == 0 && s.has_data && !update.program->under_section) {
                    update.program->under = base;
                    update.program->under_section = &s;
                }
            }
            program = update.program;
            if (update.control) {
                nsp.control = update.control;
            }
        }
    }
    const Section* exefs = nullptr;
    const Section* romfs = nullptr;
    std::map<std::string, Pfs0Entry> modules;
    if (ok) {
        for (const Section& s : program->sections) {
            if (s.fs == 1 && s.has_data && !exefs) {
                std::map<std::string, Pfs0Entry> inner;
                if (Pfs0([&](u64 at, void* to, std::size_t n) { return program->Read(s, at, static_cast<u8*>(to), n); }, inner) &&
                    inner.count("main")) {
                    exefs = &s;
                    modules = std::move(inner);
                }
            } else if (s.fs == 0 && s.has_data && !romfs) {
                romfs = &s;
            }
        }
        if (!exefs) {
            error = "program NCA has no readable ExeFS \"main\" executable";
            ok = false;
        } else if (romfs && romfs->patch && !program->under) {
            error = "update-only NSP (place the base game NSP in the same folder)";
            ok = false;
        } else if (prepare && !romfs) {
            error = "the game has no RomFS to read from its file: unpack it instead";
            ok = false;
        } else if (prepare) {
            // (prepared for the module of its kind: the 32-bit one, or the stand-in, a 64-bit module; main.npdm's flag 0 says which)
            const auto it = modules.find("main.npdm");
            u8 meta[0x10];
            if (it != modules.end() && it->second.size >= sizeof meta && program->Read(*exefs, it->second.offset, meta, sizeof meta) &&
                std::memcmp(meta, "META", 4) == 0 && ((meta[0xC] & 1) != 0) != (prepare == 2)) {
                error = prepare == 2 ? "the game's code is 32-bit: it can't be prepared for LayeredFS this way"
                                     : "the game's code is 64-bit, not 32-bit";
                ok = false;
            }
        }
    }
    if (ok) {
        u64 total = 0;
        for (const auto& [name, e] : modules) {
            total += e.size;
        }
        const u64 romfs_size = romfs && !prepare ? RomfsSize(*program, *romfs) : 0; // (a compressed one: its size unpacked)
        total += romfs_size;
        {
            std::lock_guard lock{g_mutex};
            g_progress.total = total;
        }
        const u64 free = FreeSpace(Parent(into) + "/");
        if (free && free < total + (64ull << 20)) {
            error = "unpacked size requires " + std::to_string(total >> 20) + " MB free (" +
                    std::to_string(free >> 20) + " MB available on SD card)";
            ok = false;
        }
    }
    if (ok) {
        RemoveTree(work);
        ok = mkdir(work.c_str(), 0777) == 0 && mkdir((work + "/exefs").c_str(), 0777) == 0;
        if (!ok) {
            error = "could not create output folder on SD card (" + std::string{std::strerror(errno)} + ": " + work + ")";
        }
    }
    for (const auto& [name, e] : modules) {
        if (!ok) {
            break;
        }
        Stage("Extracting ExeFS: " + name);
        std::vector<u8> bytes(static_cast<std::size_t>(e.size));
        Out out;
        ok = program->Read(*exefs, e.offset, bytes.data(), bytes.size()) && out.Open(work + "/exefs/" + name) &&
             out.Write(bytes.data(), bytes.size()) && out.Close();
        if (!ok) {
            error = "could not read or write exefs/" + name;
        }
    }
    if (ok) {
        ok = WriteStubs(work + "/exefs");
        if (!ok) {
            error = "could not write ExeFS stub files";
        }
    }
    if (ok && romfs && rom32) {
        // the module as the first subsdk the game hasn't (a module of the game's own name would take the game's place)
        Stage("Writing the 32-bit module and the map of the game's files...");
        std::string slot;
        for (int k = 0; k <= 9 && slot.empty(); ++k) {
            const std::string name = "subsdk" + std::to_string(k);
            if (!modules.count(name)) {
                slot = name;
            }
        }
        std::vector<u8> npdm = ReadAll(work + "/exefs/main.npdm");
        if (slot.empty()) {
            error = "the game has every subsdk module: no room for the 32-bit module";
            ok = false;
        } else if (!NpdmWithSdCard(npdm) || !WriteSmall(work + "/exefs/main.npdm", npdm.data(), npdm.size())) {
            error = "could not read or write exefs/main.npdm";
            ok = false;
        } else if (!WriteSmall(work + "/exefs/" + slot, kRom32Nso, static_cast<std::size_t>(kRom32NsoEnd - kRom32Nso)) ||
                   (std::remove((work + "/exefs/" + slot + ".stub").c_str()), false)) {
            error = "could not write exefs/" + slot;
            ok = false;
        } else {
            std::vector<std::string> files{Rom32Path(path)};
            const bool update_apart = !update_path.empty() && romfs->patch;
            if (update_apart) {
                files.push_back(Rom32Path(update_path));
            }
            ok = WriteRom32Map(*program, *romfs, files, update_apart, work + "/rom32.map", error);
        }
    }
    if (ok && romfs && prepare == 2) {
        Stage("Writing the map of the game's files...");
        std::vector<std::string> files{Rom32Path(path)};
        const bool update_apart = !update_path.empty() && romfs->patch;
        if (update_apart) {
            files.push_back(Rom32Path(update_path));
        }
        ok = WriteRom32Map(*program, *romfs, files, update_apart, work + "/romfs.map", error, 3);
    }
    if (ok && romfs && !prepare) {
        Stage("Extracting RomFS...");
        Out out;
        ok = OpenRomfs(out, work, RomfsSize(*program, *romfs)) && WriteNspRomfs(*program, *romfs, out, error) && out.Close();
        if (!ok && error.empty()) {
            error = "could not write romfs.bin (check free SD card space)";
        }
    }
    if (ok) {
        Stage("Writing metadata...");
        ok = WriteInfo(work, ControlFacts(nsp.control, program->program_id), error);
    }
    if (ok) {
        RemoveTree(into);
        ok = rename(work.c_str(), into.c_str()) == 0;
        if (!ok) {
            error = "could not rename output folder into place";
        }
    }
    if (!ok) {
        RemoveTree(work);
    }
    std::lock_guard lock{g_mutex};
    g_progress.running = false;
    g_progress.finished = true;
    g_progress.done = g_done;
    g_progress.error = ok ? std::string{} : (g_cancel ? std::string{"canceled"} : error);
    g_progress.folder = ok ? into : std::string{};
    g_progress.stage = ok ? "Done" : "Canceled";
}

/// The card's image, page after page, into one file (made as a large file the card's file system keeps in parts).
void RunXci(std::string into) {
    std::string error;
    u64 size = 0;
    {
        std::lock_guard lock{g_card_mutex};
        if (!g_card.open) {
            OpenCardLocked(error);
        }
        size = g_card.open ? g_card.size : 0;
    }
    {
        std::lock_guard lock{g_mutex};
        g_progress.total = size;
        g_progress.stage = "Dumping game card...";
    }
    bool ok = size != 0;
    bool made = false;
    if (ok) {
        // (a path without its device's name, for the file system's own call: "sdmc:/a/b" is "/a/b")
        const std::size_t colon = into.find(':');
        const std::string bare = colon == std::string::npos ? into : into.substr(colon + 1);
        FsFileSystem* fs = fsdevGetDeviceFileSystem("sdmc");
        const Result rc = fs ? fsFsCreateFile(fs, bare.c_str(), static_cast<s64>(size), size >= (4ull << 30) - 1 ? FsCreateOption_BigFile : 0)
                             : MAKERESULT(Module_Libnx, LibnxError_NotFound);
        ok = R_SUCCEEDED(rc);
        made = ok;
        if (!ok) {
            error = "could not create output file (check free SD card space)" + ResultText(rc);
        }
    }
    std::FILE* f = ok ? std::fopen(into.c_str(), "r+b") : nullptr;
    if (ok && !f) {
        ok = false;
        error = "could not open output file for writing";
    }
    std::vector<u8> buffer(4 << 20);
    for (u64 at = 0; ok && at < size;) {
        if (g_cancel) {
            ok = false;
            break;
        }
        const u64 n = std::min(static_cast<u64>(buffer.size()), size - at);
        {
            std::lock_guard lock{g_card_mutex};
            ok = g_card.open && ReadCardPages(at, buffer.data(), n);
        }
        if (!ok) {
            error = "read error at " + std::to_string(at >> 20) + " MB (check game card)";
            break;
        }
        if (std::fwrite(buffer.data(), 1, n, f) != n) {
            ok = false;
            error = "could not write output file (check free SD card space)";
            break;
        }
        at += n;
        g_done += n;
    }
    if (f && std::fclose(f) != 0 && ok) {
        ok = false;
        error = "failed to finalize output file";
    }
    if (!ok && made) {
        std::remove(into.c_str());
    }
    std::lock_guard lock{g_mutex};
    g_progress.running = false;
    g_progress.finished = true;
    g_progress.done = g_done;
    g_progress.error = ok ? std::string{} : (g_cancel ? std::string{"canceled"} : error);
    g_progress.folder = ok ? into : std::string{};
    g_progress.stage = ok ? "Done" : "Canceled";
}

bool Begin(std::string& error) {
    std::lock_guard lock{g_mutex};
    if (g_progress.running) {
        error = "another extraction is already in progress";
        return false;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    g_progress = Progress{};
    g_progress.running = true;
    g_progress.stage = "Reading archive...";
    g_done = 0;
    g_cancel = false;
    return true;
}

} // namespace

bool StartNup(const std::vector<Nup::Part>& parts, const std::string& into, std::string& error) {
    if (!Begin(error)) {
        return false;
    }
    g_thread = std::thread{RunNup, parts, into};
    return true;
}

bool StartNsp(const std::string& nsp, const std::string& update, const std::string& keys, const std::string& into, std::uint64_t want,
              std::string& error) {
    if (!Begin(error)) {
        return false;
    }
    g_thread = std::thread{RunNsp, nsp, update, keys, into, want, 0};
    return true;
}

bool CanPrepareNup(const std::vector<Nup::Part>& parts) {
    if (parts.empty() || parts.size() >= kMapFilesMost) {
        return false;
    }
    for (const Nup::Part& p : parts) {
        if (CardPath(p.path).empty()) {
            return false;
        }
    }
    return true;
}

bool StartPrepareNup(const std::vector<Nup::Part>& parts, const std::string& into, std::string& error) {
    if (!CanPrepareNup(parts)) {
        error = "only a NUP on the SD card can be prepared";
        return false;
    }
    if (!Begin(error)) {
        return false;
    }
    g_thread = std::thread{RunNupPrepare, parts, into};
    return true;
}

bool NupPrepareSize(const std::vector<Nup::Part>& parts, std::uint64_t& size, std::string& error) {
    Nup::Reader r{parts};
    NupToc toc;
    NupPlan plan;
    if (!PlanNup(r, toc, plan, error)) {
        return false;
    }
    size = NupPrepareSize(toc, plan);
    return true;
}

bool CanPrepare(const std::string& nsp, const std::string& update) {
    return !Rom32Path(nsp).empty() && (update.empty() || !Rom32Path(update).empty());
}

bool StartPrepare(const std::string& nsp, const std::string& update, const std::string& keys, const std::string& into, std::uint64_t want,
                  std::string& error, bool code64) {
    if (!CanPrepare(nsp, update)) {
        error = "only a whole NSP or XCI file on the SD card can be prepared";
        return false;
    }
    if (!Begin(error)) {
        return false;
    }
    g_thread = std::thread{RunNsp, nsp, update, keys, into, want, code64 ? 2 : 1};
    return true;
}

bool CardLook(CardFacts& out, std::string& error) {
    std::lock_guard lock{g_card_mutex};
    if (!OpenCardLocked(error)) {
        return false;
    }
    out.size = g_card.size;
    out.whole = g_card.whole;
    return true;
}

bool StartXci(const std::string& into, std::string& error) {
    if (!Begin(error)) {
        return false;
    }
    g_thread = std::thread{RunXci, into};
    return true;
}

void CardDone() {
    std::lock_guard lock{g_card_mutex};
    CloseCardLocked();
}

bool Games(const std::string& path, const std::string& keys_path, std::vector<Title>& out, std::string& error) {
    Keys keys;
    if (!LoadKeys(keys_path, keys)) {
        error = "could not read console keys: " + keys_path;
        return false;
    }
    Nsp nsp;
    if (!OpenNsp(path, keys, nsp, error)) {
        return false;
    }
    for (const auto& [title, size] : nsp.programs) {
        Nca* control = nullptr;
        for (const auto& nca : nsp.ncas) {
            if (nca->content_type == 2 && (nca->program_id & ~0xFFFull) == title && (!control || (nca->program_id & 0x800))) {
                control = nca.get();
            }
        }
        const Facts facts = ControlFacts(control, title);
        out.push_back({title, facts.title, size});
    }
    return true;
}

bool Contents(const std::string& path, const std::string& keys_path, std::vector<Held>& out, std::string& error) {
    out.clear();
    Keys keys;
    if (!LoadKeys(keys_path, keys)) {
        error = "could not read console keys: " + keys_path;
        return false;
    }
    Nsp nsp;
    if (!ReadNcas(path, keys, nsp, error)) {
        return false;
    }
    const auto add = [&out](u64 title, u32 version, int kind) {
        for (Held& h : out) {
            if (h.title == title) {
                h.version = std::max(h.version, version);
                return;
            }
        }
        out.push_back({title, version, kind});
    };
    std::string why = nsp.why;
    for (const auto& nca : nsp.ncas) {
        if (nca->content_type != 1) {
            continue;
        }
        if (!nca->has_key) {
            why = nca->why;
            continue;
        }
        for (const Section& s : nca->sections) {
            std::map<std::string, Pfs0Entry> in;
            const auto read = [&](u64 at, void* to, std::size_t n) { return nca->Read(s, at, static_cast<u8*>(to), n); };
            if (!s.has_data || !Pfs0(read, in)) {
                continue;
            }
            for (const auto& [name, e] : in) {
                // (a content meta: its title, version and kind, 0x80 a game, 0x81 an update, 0x82 add-on content)
                u8 m[0x20];
                if (name.size() > 5 && name.compare(name.size() - 5, 5, ".cnmt") == 0 && e.size >= sizeof m && read(e.offset, m, sizeof m) &&
                    m[0xC] >= 0x80 && m[0xC] <= 0x82 && Rd64(m)) {
                    add(Rd64(m), Rd32(m + 8), m[0xC] - 0x80);
                }
            }
        }
    }
    if (out.empty()) {
        // (no meta: a program's NCA has its game's id, an update's too; an add-on's has its own)
        for (const auto& nca : nsp.ncas) {
            const u64 id = nca->program_id;
            if (nca->content_type == 0) {
                const bool patch = IsPatch(*nca);
                add((id & ~0xFFFull) | (patch ? 0x800 : 0), 0, patch ? 1 : 0);
            } else if ((nca->content_type == 4 || nca->content_type == 5) && (id & 0xFFF) && (id & 0xFFF) != 0x800) {
                add(id, 0, 2);
            }
        }
    }
    if (out.empty()) {
        error = why.empty() ? std::string{"no game, update or add-on content in it"} : why;
    }
    return !out.empty();
}

bool Peek(const std::string& path, const std::string& keys_path, ContainerFacts& out, std::string& error, std::uint64_t want) {
    Keys keys;
    if (!LoadKeys(keys_path, keys)) {
        error = "could not read console keys: " + keys_path;
        return false;
    }
    Nsp nsp;
    if (!OpenNsp(path, keys, nsp, error, want) || !nsp.program) {
        if (error.empty()) {
            error = "no program in it";
        }
        return false;
    }
    const u64 title = nsp.program->program_id & ~0xFFFull;
    out.title_id = title;
    const auto facts = ControlFacts(nsp.control, title);
    out.title = facts.title, out.publisher = facts.publisher, out.version = facts.version;
    out.icon.assign(facts.icon.begin(), facts.icon.end());
    // (main.npdm, from the program's ExeFS: its flags byte at 0x0C)
    for (const Section& s : nsp.program->sections) {
        if (s.fs != 1 || !s.has_data) {
            continue;
        }
        Nca* program = nsp.program;
        std::map<std::string, Pfs0Entry> files;
        const auto read = [&](u64 at, void* to, std::size_t n) { return program->Read(s, at, static_cast<u8*>(to), n); };
        if (!Pfs0(read, files) || !files.count("main.npdm")) {
            continue;
        }
        u8 head[0x10];
        if (files["main.npdm"].size >= sizeof head && read(files["main.npdm"].offset, head, sizeof head) && Rd32(head) == 0x4154454D) {
            out.bits = head[0x0C] & 1 ? 64 : 32;
            out.aspace = out.bits == 32 ? (head[0x0C] >> 1) & 7 : -1;
        }
        break;
    }
    return true;
}

Progress Look() {
    std::lock_guard lock{g_mutex};
    Progress p = g_progress;
    p.done = g_done;
    return p;
}

void Cancel() {
    g_cancel = true;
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

void SetRomfsAlwaysInParts(bool always) {
    g_romfs_always_parts = always;
}

std::uint64_t FreeSpace(const std::string& path) {
    struct statvfs st;
    if (statvfs(path.c_str(), &st) != 0) {
        return 0;
    }
    return static_cast<u64>(st.f_bavail) * st.f_frsize;
}

bool NupSize(const std::vector<Nup::Part>& parts, std::uint64_t& size, std::string& error) {
    Nup::Reader r{parts};
    NupToc toc;
    NupPlan plan;
    if (!PlanNup(r, toc, plan, error)) {
        return false;
    }
    size = plan.total;
    return true;
}

} // namespace Extract
