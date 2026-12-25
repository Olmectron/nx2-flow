// SPDX-License-Identifier: GPL-2.0-or-later

#include "i18n.h"

#include <atomic>
#include <memory>

#include "lang_builtin.h"

namespace I18n {

namespace {
std::atomic<Translator*> current{nullptr};

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

// (\n in a file's line is a new line in the text; \= an equals sign; \\ a backslash)
std::string Unescape(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char c = s[++i];
            out += c == 'n' ? '\n' : c;
        } else {
            out += s[i];
        }
    }
    return out;
}

// Where a line's " = " is that isn't one written \=: npos when there is none.
std::size_t Separator(std::string_view line) {
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        if (line[i] == '\\') {
            ++i;
        } else if (line[i] == '=' && i > 0 && line[i - 1] == ' ' && line[i + 1] == ' ') {
            return i;
        }
    }
    return std::string_view::npos;
}

bool HasLetter(std::string_view s) {
    for (const char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            return true;
        }
    }
    return false;
}
}  // namespace

Translator* Current() {
    return current.load(std::memory_order_acquire);
}

void SetCurrent(Translator* translator) {
    current.store(translator, std::memory_order_release);
}

int Catalog::Load(std::string_view file_text) {
    int read = 0;
    std::lock_guard<std::mutex> hold(lock);
    while (!file_text.empty()) {
        const std::size_t nl = file_text.find('\n');
        std::string_view line = file_text.substr(0, nl);
        file_text = nl == std::string_view::npos ? std::string_view{} : file_text.substr(nl + 1);
        line = Trim(line);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const std::size_t eq = Separator(line);
        if (eq == std::string_view::npos) {
            continue;
        }
        const std::string english = Unescape(Trim(line.substr(0, eq)));
        const std::string own = Unescape(Trim(line.substr(eq + 1)));
        if (english.empty() || own.empty()) {
            continue;  // (a line not translated yet: left in English)
        }
        if (english.find('{') != std::string::npos && english.find('}') != std::string::npos) {
            Pattern p;
            std::size_t at = 0;
            while (true) {
                const std::size_t open = english.find('{', at);
                const std::size_t close = open == std::string::npos ? open : english.find('}', open);
                if (close == std::string::npos) {
                    p.literals.push_back(english.substr(at));
                    break;
                }
                p.literals.push_back(english.substr(at, open - at));
                p.number.push_back(english.compare(open, close - open + 1, "{#}") == 0);
                at = close + 1;
            }
            p.target = own;
            // (the same pattern again: the later line takes its place)
            bool replaced = false;
            for (Pattern& q : patterns) {
                if (q.literals == p.literals) {
                    q.target = p.target, replaced = true;
                }
            }
            if (!replaced) {
                patterns.push_back(std::move(p));
            }
        } else {
            exact[english] = own;
        }
        this->own.insert(own);
        ++read;
    }
    seen.clear();
    return read;
}

// The text is the pattern's English with each {} some text, at least one character; the earliest place of each literal that
// still leaves the rest a match is taken.
bool Catalog::Match(const Pattern& p, std::string_view text, std::vector<std::string_view>& pieces) {
    pieces.clear();
    const std::vector<std::string>& lit = p.literals;
    if (text.substr(0, lit.front().size()) != lit.front()) {
        return false;
    }
    std::size_t at = lit.front().size();
    for (std::size_t k = 1; k < lit.size(); ++k) {
        const bool last = k + 1 == lit.size();
        std::size_t found;
        if (last) {
            if (text.size() < at + 1 + lit[k].size() || text.substr(text.size() - lit[k].size()) != lit[k]) {
                return false;
            }
            found = text.size() - lit[k].size();
        } else {
            found = lit[k].empty() ? std::string_view::npos : text.find(lit[k], at + 1);
            if (found == std::string_view::npos) {
                return false;
            }
        }
        if (found <= at) {
            return false;
        }
        const std::string_view piece = text.substr(at, found - at);
        if (p.number[k - 1] && (piece.find_first_not_of("0123456789.,") != std::string_view::npos || piece.front() < '0' || piece.front() > '9')) {
            return false;  // ({#}: a number only)
        }
        pieces.push_back(piece);
        at = found + lit[k].size();
    }
    return at == text.size();
}

std::string Catalog::Fill(const std::string& target, const std::vector<std::string_view>& pieces) {
    std::string out;
    std::size_t next = 0;
    for (std::size_t i = 0; i < target.size(); ++i) {
        if (target[i] == '{') {
            const std::size_t close = target.find('}', i);
            if (close != std::string::npos) {
                const std::string inside = target.substr(i + 1, close - i - 1);
                std::size_t which = next++;
                if (!inside.empty() && inside.find_first_not_of("0123456789") == std::string::npos) {
                    which = static_cast<std::size_t>(std::stoul(inside));
                }
                if (which < pieces.size()) {
                    out.append(pieces[which]);
                }
                i = close;
                continue;
            }
        }
        out += target[i];
    }
    return out;
}

bool Catalog::Lookup(std::string_view english, std::string& out, int depth) const {
    if (auto it = exact.find(english); it != exact.end()) {
        out = it->second;
        return true;
    }
    std::vector<std::string_view> pieces;
    for (const Pattern& p : patterns) {
        if (Match(p, english, pieces)) {
            // (a piece may itself be text the file has: "Off" in "Overlay: Off", "2 files" in "On (2 files)"; one level down)
            std::vector<std::string> theirs;
            for (const std::string_view piece : pieces) {
                std::string own;
                theirs.push_back(depth == 0 && Lookup(piece, own, 1) ? own : std::string{piece});
            }
            std::vector<std::string_view> views(theirs.begin(), theirs.end());
            out = Fill(p.target, views);
            return true;
        }
    }
    return false;
}

std::vector<std::string_view> Catalog::Sentences(std::string_view text) {
    // (each ends at ". ", "? " or "! " before a capital letter or a bracket, the spaces after it kept with it: "3.5 MB" and
    // "/x.nso) reads" are not ends)
    std::vector<std::string_view> out;
    std::size_t from = 0;
    for (std::size_t k = 0; k + 2 < text.size(); ++k) {
        if ((text[k] == '.' || text[k] == '?' || text[k] == '!') && text[k + 1] == ' ') {
            std::size_t next = k + 1;
            while (next < text.size() && text[next] == ' ') {
                ++next;
            }
            if (next < text.size() && ((text[next] >= 'A' && text[next] <= 'Z') || text[next] == '(')) {
                out.push_back(text.substr(from, k + 1 - from));
                out.push_back(text.substr(k + 1, next - k - 1));  // (the spaces between, as they are)
                from = next;
                k = next - 1;
            }
        }
    }
    out.push_back(text.substr(from));
    return out;
}

std::string_view Catalog::Translate(std::string_view english) {
    std::lock_guard<std::mutex> hold(lock);
    // (each text drawn comes here every frame: the ones seen before are found without copying them)
    if (auto it = seen.find(english); it != seen.end()) {
        return it->second;
    }
    if (own.find(english) != own.end()) {
        return english;  // (this language's already: a line of a wrapped text, a cut one)
    }
    if (seen.size() >= kSeenMost) {
        // (a text that changes all the time (a clock, a count) would fill it: past this, one not found is drawn as it is)
        auto it = exact.find(english);
        return it != exact.end() ? std::string_view{it->second} : english;
    }
    const std::string key{english};
    std::string out;
    // (spaces around a text, as one is put together from pieces (" (2 parts)"): its line is the text without them, as a language
    // file's lines are read)
    const std::size_t first = english.find_first_not_of(' '), last = english.find_last_not_of(' ');
    std::string bare;
    if (first != std::string_view::npos && (first > 0 || last + 1 < english.size()) &&
        Lookup(english.substr(first, last - first + 1), bare)) {
        out = std::string{english.substr(0, first)} + bare + std::string{english.substr(last + 1)};
    } else if (!Lookup(english, out)) {
        // (not there whole: sentence by sentence. A message is often sentences put together as the case is, some there or
        // not ("..., a Switch 2 game most of all."): each has its own line, and only those it hasn't are missing)
        const std::vector<std::string_view> sentences = Sentences(english);
        out.clear();
        bool any = false;
        for (const std::string_view sentence : sentences) {
            std::string theirs;
            if (sentences.size() > 1 && Lookup(sentence, theirs)) {
                out += theirs;
                any = true;
            } else {
                out += sentence;
                if (HasLetter(sentence) && missing.size() < 4000) {
                    missing.emplace(sentence);
                }
            }
        }
        if (!any) {
            out = key;
        }
    }
    if (out != key) {
        own.insert(out);
    }
    return seen.emplace(key, std::move(out)).first->second;
}

void Catalog::Own(std::string_view text) {
    std::lock_guard<std::mutex> hold(lock);
    if (own.find(text) == own.end() && own.size() < kSeenMost) {
        own.emplace(text);
    }
}

void Catalog::KeepMissing(const Catalog& earlier) {
    if (&earlier == this) {
        return;
    }
    std::scoped_lock hold(lock, earlier.lock);
    for (const std::string& m : earlier.missing) {
        if (missing.size() >= 4000) {
            break;
        }
        missing.insert(m);
    }
}

std::string Catalog::Missing() const {
    std::lock_guard<std::mutex> hold(lock);
    std::string out;
    for (const std::string& m : missing) {
        std::string line;
        for (const char c : m) {
            line += c == '\n' ? std::string{"\\n"} : c == '=' ? std::string{"\\="} : std::string(1, c);
        }
        out += line + " = \n";
    }
    return out;
}

std::string LanguageName(const std::string& code) {
    static const struct {
        const char* code;
        const char* name;
    } names[] = {{"en", "English"},  {"es", "Español"},   {"fr", "Français"}, {"de", "Deutsch"},
                 {"it", "Italiano"}, {"pt", "Português"}, {"nl", "Nederlands"}};
    for (const auto& n : names) {
        if (code == n.code) {
            return n.name;
        }
    }
    return code;
}

namespace {
std::string system_code = "en";
std::unique_ptr<Catalog> active;
std::string active_code = "en";

const LangBuiltin* Builtin(const std::string& code) {
    for (const LangBuiltin& b : kLangBuiltin) {
        if (code == b.code) {
            return &b;
        }
    }
    return nullptr;
}

// ("es-419" is "es": the language, not its country)
std::string Short(const std::string& code) {
    const std::size_t dash = code.find('-');
    return dash == std::string::npos ? code : code.substr(0, dash);
}
}  // namespace

void SetSystemLanguage(const std::string& code) {
    system_code = code.empty() ? std::string{"en"} : Short(code);
}

std::vector<std::string> Choices() {
    std::vector<std::string> out{"auto", "en"};
    for (const LangBuiltin& b : kLangBuiltin) {
        out.push_back(b.code);
    }
    return out;
}

std::string Resolve(const std::string& choice) {
    if (choice.empty() || choice == "auto") {
        return Builtin(system_code) ? system_code : std::string{"en"};
    }
    return Short(choice);
}

std::string ChoiceName(const std::string& choice) {
    if (choice.empty() || choice == "auto") {
        return "Automatic (" + LanguageName(Resolve(choice)) + ")";
    }
    return LanguageName(choice);
}

void Apply(const std::string& code, std::string_view extra) {
    SetCurrent(nullptr);
    const bool same = active && active_code == code;
    active_code = code;
    if (code == "en") {
        active.reset();
        return;
    }
    auto next = std::make_unique<Catalog>();
    if (const LangBuiltin* b = Builtin(code)) {
        next->Load(b->text);
    }
    if (!extra.empty()) {
        next->Load(extra);
    }
    if (next->Empty()) {
        active.reset();
        return;
    }
    if (same) {
        next->KeepMissing(*active);
    }
    // (the earlier catalog stays alive while a frame may still hold its text: replaced only here, between frames)
    active = std::move(next);
    SetCurrent(active.get());
}

void Known(std::string_view line) {
    if (Translator* t = Current(); t && t == active.get()) {
        active->Own(line);
    }
}

std::string MissingText() {
    return active ? "# " + LanguageName(active_code) + ": the menu's texts drawn that lang/" + active_code + ".txt has no line for\n" +
                        active->Missing()
                  : std::string{};
}

}  // namespace I18n
