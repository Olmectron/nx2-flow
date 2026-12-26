// SPDX-License-Identifier: GPL-2.0-or-later

// The settings known to help a game (recommended.h). The menu's own list is in the card file's form, here below: only what was
// seen to fail without the setting and to work with it, with where it was seen. Add to it the same way.

#include "recommended.h"

#include <algorithm>
#include <cstdio>

#include "library.h"

namespace Flow {
namespace {

// exorder= is the game loader's (the exclusive accesses' order: Olmectron/nx2-flow PR 175). A loader that doesn't know a key
// passes over it, so setting it does no harm there.
constexpr const char* kBuiltin = R"(
[01007ef00011e000]
name=The Legend of Zelda: Breath of the Wild
why=Version 1.6.0 closes at random (2168-0002, a data abort) after seconds or minutes: its job queue takes a lock with ldxr/stxr and no ordering, so on the Switch 2's cores two of its threads run the same job. The setting gives those instructions their order.
source=seedds/nxnative issue 251, and tests on a Switch 2 (Olmectron/nx2-flow issue 168)
set exorder=on

[01000320000cc000]
name=1-2-Switch
why=Crashes in its job ring: a lock taken with a bare ldxr, so the same job is taken twice (6 of 6 runs crashed without it, 3 of 3 didn't with it, on another project's modern ARM cores).
source=jhaizhou-ops/S2Arm, runtime/rewriter/README.md
set exorder=on

[010029b0118e8000]
name=Need for Speed: Hot Pursuit Remastered
why=The picture freezes: its job chain is linked with stxp and no release, so another core sees a link before what it points to. Seen on another project's modern ARM cores; fixed there by the same ordering.
source=jhaizhou-ops/S2Arm, runtime/rewriter/README.md
set exorder=on
)";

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

bool TitleId(const std::string& s) {
    return s.size() == 16 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

} // namespace

std::vector<Recommended> ParseRecommended(const std::string& text, std::string* why) {
    std::vector<Recommended> out;
    std::size_t from = 0;
    int line_no = 0;
    const auto bad = [&](const std::string& said) {
        if (why && why->empty()) {
            *why = "line " + std::to_string(line_no) + ": " + said;
        }
    };
    while (from < text.size()) {
        std::size_t end = text.find('\n', from);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = Trim(text.substr(from, end - from));
        from = end + 1;
        ++line_no;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (line.front() == '[') {
            const std::string id = Lower(Trim(line.substr(1, line.find(']') == std::string::npos ? std::string::npos : line.find(']') - 1)));
            if (!TitleId(id)) {
                bad("\"" + line + "\" is not a title id of 16 hex digits");
                out.push_back({});  // (what follows is taken by no game)
                continue;
            }
            Recommended r;
            r.title_id = id;
            out.push_back(std::move(r));
            continue;
        }
        if (out.empty() || out.back().title_id.empty()) {
            bad("a line before any [title id]");
            continue;
        }
        Recommended& r = out.back();
        if (line.rfind("set ", 0) == 0) {
            const std::string kv = Trim(line.substr(4));
            const std::size_t eq = kv.find('=');
            if (eq == std::string::npos || eq == 0) {
                bad("\"" + line + "\" is not set <key>=<value>");
                continue;
            }
            r.set.emplace_back(Trim(kv.substr(0, eq)), Trim(kv.substr(eq + 1)));
            continue;
        }
        const std::size_t eq = line.find('=');
        const std::string key = eq == std::string::npos ? std::string{} : Lower(Trim(line.substr(0, eq)));
        const std::string value = eq == std::string::npos ? std::string{} : Trim(line.substr(eq + 1));
        if (key == "name") {
            r.name = value;
        } else if (key == "why") {
            r.why = value;
        } else if (key == "source") {
            r.source = value;
        } else if (key == "versions") {
            std::size_t at = 0;
            while (at <= value.size()) {
                std::size_t comma = value.find(',', at);
                if (comma == std::string::npos) {
                    comma = value.size();
                }
                if (const std::string v = Trim(value.substr(at, comma - at)); !v.empty()) {
                    r.versions.push_back(v);
                }
                at = comma + 1;
            }
        } else {
            bad("\"" + line + "\" is none of name=, versions=, why=, source=, set");
        }
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const Recommended& r) { return r.title_id.empty() || r.set.empty(); }), out.end());
    return out;
}

std::vector<Recommended> RecommendedList() {
    std::vector<Recommended> list = ParseRecommended(kBuiltin);
    std::string text;
    if (std::FILE* f = std::fopen(OnCard(kRecommendedFile).c_str(), "rb")) {
        char buf[4096];
        std::size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && text.size() < (1u << 20)) {
            text.append(buf, n);
        }
        std::fclose(f);
    }
    for (Recommended& r : ParseRecommended(text)) {
        r.from_card = true;
        // (the card's takes the menu's place for the same game and versions)
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](const Recommended& had) { return !had.from_card && had.title_id == r.title_id && had.versions == r.versions; }),
                   list.end());
        list.push_back(std::move(r));
    }
    return list;
}

const Recommended* RecommendedFor(const std::vector<Recommended>& list, const std::string& title_id, const std::string& version) {
    const std::string id = Lower(title_id);
    const Recommended* found = nullptr;
    for (const Recommended& r : list) {
        if (r.title_id != id) {
            continue;
        }
        const bool fits = r.versions.empty() || version.empty() || std::find(r.versions.begin(), r.versions.end(), version) != r.versions.end();
        // (one for its version before one for any: the most exact one)
        if (fits && (!found || (found->versions.empty() && !r.versions.empty()) || (r.from_card && found->versions.empty() == r.versions.empty()))) {
            found = &r;
        }
    }
    return found;
}

} // namespace Flow
