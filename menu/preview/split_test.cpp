// SPDX-License-Identifier: GPL-2.0-or-later

// Cutting a file in parts and joining them on the card (source/parts.cpp), on a PC, with parts of a few thousand bytes in
// place of 4 GB: whole runs, and runs cut short at each step and finished by Resume. make splittest.

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>

#include "nup.h"
#include "parts.h"

namespace {

int g_failed = 0;

void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_failed += ok ? 0 : 1;
}

std::vector<unsigned char> Pattern(std::size_t n) {
    std::vector<unsigned char> out(n);
    for (std::size_t k = 0; k < n; ++k) {
        out[k] = static_cast<unsigned char>((k * 131 + k / 7) & 0xFF);
    }
    return out;
}

void Put(const std::string& path, const std::vector<unsigned char>& data) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    std::fwrite(data.data(), 1, data.size(), f);
    std::fclose(f);
}

std::vector<unsigned char> Get(const std::string& path) {
    std::vector<unsigned char> out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        unsigned char buf[4096];
        std::size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) {
            out.insert(out.end(), buf, buf + n);
        }
        std::fclose(f);
    }
    return out;
}

bool There(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

Parts::Progress Wait() {
    for (;;) {
        const Parts::Progress p = Parts::Look();
        if (p.finished) {
            Parts::Clear();
            return p;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

std::vector<unsigned char> Joined(const std::vector<std::string>& paths) {
    std::vector<unsigned char> all;
    for (const std::string& p : paths) {
        const std::vector<unsigned char> d = Get(p);
        all.insert(all.end(), d.begin(), d.end());
    }
    return all;
}

} // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "out/preview/split";
    const std::string journal = dir + "/journal.txt";
    Parts::PartSizeForTests(3000);
    const std::vector<unsigned char> data = Pattern(10000);
    const std::string whole = dir + "/Game.nup";
    const std::vector<std::string> named = {whole + ".001", whole + ".002", whole + ".003", whole + ".004"};

    // 1. a whole run of each
    Put(whole, data);
    std::string error;
    Check(Parts::StartSplit(whole, journal, error), "split starts " + error);
    Parts::Progress p = Wait();
    Check(p.error.empty(), "split ends well " + p.error);
    Check(!There(whole) && !There(journal), "the whole file and the journal are gone");
    Check(Get(named[0]).size() == 3000 && Get(named[3]).size() == 1000, "parts of 3000 bytes, the last of 1000");
    Check(Joined(named) == data, "the parts hold the file");
    const std::vector<Nup::Part> found = Nup::PartsOf(named[0]);
    Check(found.size() == 4, "the parts are found as one file's");
    Check(Nup::WholeName(found) == whole, "their whole name is Game.nup");
    Check(Parts::StartJoin(found, journal, error), "join starts " + error);
    p = Wait();
    Check(p.error.empty(), "join ends well " + p.error);
    Check(Get(whole) == data && !There(named[0]) && !There(named[1]) && !There(journal), "joined, the parts gone");

    // 2. a split cut short after its last part was copied but before the first was made shorter
    Check(Parts::StartSplit(whole, journal, error), "split starts again");
    p = Wait();
    std::rename(named[0].c_str(), (dir + "/keep").c_str());
    Put(named[0], data); // (the first as it was before any part was taken out of it, the later ones made already)
    std::remove((dir + "/keep").c_str());
    {
        std::FILE* f = std::fopen(journal.c_str(), "wb");
        std::fprintf(f, "op=split\nwhole=%s\nsize=10000\n", whole.c_str());
        std::fclose(f);
    }
    Check(Parts::Pending(journal) == whole, "the unfinished work is told");
    Check(Parts::Resume(journal, error), "resumed " + error);
    p = Wait();
    Check(p.error.empty() && Joined(named) == data && Get(named[0]).size() == 3000, "finished: the parts hold the file");

    // 3. a join cut short half way through its second part, with that part still there
    {
        std::vector<unsigned char> half(data.begin(), data.begin() + 4500); // (part 1 and half of part 2)
        Put(named[0], half);
        std::FILE* f = std::fopen(journal.c_str(), "wb");
        std::fprintf(f, "op=join\nwhole=%s\nsize=0\n", whole.c_str());
        const unsigned sizes[] = {3000, 3000, 3000, 1000};
        for (int k = 0; k < 4; ++k) {
            std::fprintf(f, "part=%s\t%u\n", named[k].c_str(), sizes[k]);
        }
        std::fclose(f);
    }
    Check(Parts::Resume(journal, error), "join resumed " + error);
    p = Wait();
    Check(p.error.empty() && Get(whole) == data && !There(journal), "finished: joined whole " + p.error);

    // 4. no work: nothing to resume; a file under one part's size isn't cut
    Check(!Parts::Resume(journal, error), "no journal, nothing resumed");
    Put(dir + "/small.nsp", Pattern(2000));
    Check(!Parts::StartSplit(dir + "/small.nsp", journal, error), "a small file isn't cut: " + error);

    // 5. an NSP in parts is found by its first part's name; a later part's name says so
    Check(Parts::StartSplit(whole, journal, error), "split for the NSP test");
    Wait();
    for (int k = 0; k < 4; ++k) {
        std::rename(named[k].c_str(), (dir + "/Other.nsp.00" + std::to_string(k + 1)).c_str());
    }
    std::vector<Nup::Part> nsp;
    Check(Nup::OtherEntry(dir, "Other.nsp.001", nsp) == 4, "Other.nsp.001 is an NSP in 4 parts");
    Check(Nup::OtherEntry(dir, "Other.nsp.002", nsp) == -1, "Other.nsp.002 is a later part");
    Check(Nup::OtherEntry(dir, "small.nsp", nsp) == 0, "small.nsp isn't in parts");
    Check(Nup::WholeName(Nup::PartsOf(dir + "/Other.nsp.001")) == dir + "/Other.nsp", "its whole name is Other.nsp");

    std::printf(g_failed ? "%d failed\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
