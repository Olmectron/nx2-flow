// SPDX-License-Identifier: GPL-2.0-or-later

// The menu in another language: what is drawn is put in it as it is drawn, so the menu's code goes on writing its English.
//
// Every piece of text the menu shows goes through its Font (ui_canvas.h): Draw, Measure, Truncate, and WrapLines before a line is
// cut. Those ask Tr() for the text in the menu's language first, so what is measured, cut and drawn is always the same text. What
// mustn't change (a game's title, a path, a log's lines) is drawn with the Raw ones. What the menu writes to the card (its logs,
// layered-log.txt, the reports) never goes through a Font: it stays in English, as a report needs.
//
// A language is a file of lines "English = its own" (lang/<code>.txt, given with the menu, or sdmc:/nx2-flow/lang/<code>.txt, whose
// lines are taken over the menu's own). A line whose English has {} is a pattern for text made of pieces: "Some on ({#} of {#}) =
// Algunos activados ({} de {})" takes "Some on (3 of 5)". {#} takes a number only ("{} of {}" would take a game's title too: "Lord
// of the Rings"), {} any text. {0} {1} put the pieces in another order. A text the file hasn't whole is taken sentence by sentence
// (a message is often sentences put together as the case is), and what it hasn't is drawn in English.

#pragma once

#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace I18n {

/// What the Font asks: the text in the menu's language, or the same text when there is none. The view stays good for as long as
/// the translator does.
class Translator {
public:
    virtual ~Translator() = default;
    virtual std::string_view Translate(std::string_view english) = 0;
};

/// The translator the Font asks; null (the start, English): the text as it is.
Translator* Current();
void SetCurrent(Translator* translator);

inline std::string_view Tr(std::string_view text) {
    Translator* t = Current();
    return t ? t->Translate(text) : text;
}

/// A language's lines, and the texts asked of it already (each looked up once).
// (looked up with the text as it is drawn, a std::string_view: no copy of it each frame)
struct TextHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
};
template <class Value>
using TextMap = std::unordered_map<std::string, Value, TextHash, std::equal_to<>>;
using TextSet = std::unordered_set<std::string, TextHash, std::equal_to<>>;

class Catalog final : public Translator {
public:
    /// The lines of a language file; later ones take the place of earlier ones of the same English. How many were read.
    int Load(std::string_view file_text);
    bool Empty() const { return exact.empty() && patterns.empty(); }

    std::string_view Translate(std::string_view english) override;
    /// A text that is this language's already (a line of a wrapped one): drawn as it is.
    void Own(std::string_view text);

    /// The texts drawn that it has no line for, one per line ("<the English> = "), for a translator: lang/missing-<code>.txt.
    std::string Missing() const;
    /// The texts an earlier catalog of the same language found missing, kept in this one (the language is loaded again: a
    /// change in the settings, a new App in the preview), so that missing-<code>.txt has all of them.
    void KeepMissing(const Catalog& earlier);

private:
    static constexpr std::size_t kSeenMost = 20000;  // (texts kept, each way: a few thousand in a long session)
    struct Pattern {
        std::vector<std::string> literals;  // the English between its pieces: one more than the pieces
        std::vector<bool> number;           // each piece a number only ({#})
        std::string target;                // its own text, with {} or {n}
    };
    static bool Match(const Pattern& p, std::string_view text, std::vector<std::string_view>& pieces);
    /// Its line, or a pattern's: false when it has neither.
    bool Lookup(std::string_view english, std::string& out, int depth = 0) const;
    /// The text cut in sentences, and the spaces between them as pieces of their own.
    static std::vector<std::string_view> Sentences(std::string_view text);
    static std::string Fill(const std::string& target, const std::vector<std::string_view>& pieces);

    TextMap<std::string> exact;
    std::vector<Pattern> patterns;
    TextMap<std::string> seen;  // (node-based: what it hands back stays where it is)
    std::set<std::string> missing;
    TextSet own;  // (the texts in this language: drawn again (a cut one, a line of a wrapped one), not looked up)
    mutable std::mutex lock;
};

/// A language's name in itself ("Español"), for the setting's row; the code when it isn't known.
std::string LanguageName(const std::string& code);

// ---- The menu's language (menu.cfg's menu_language: "auto", the default, or a code)

/// The console's language, as a code ("es", "en"...): told by the console's own start (main_switch.cpp); "en" until then.
void SetSystemLanguage(const std::string& code);
/// What menu_language says, in the order the setting goes through them: "auto", "en", then those the menu has a file of.
std::vector<std::string> Choices();
/// The setting's value on screen: "Automatic (Español)", "English"...
std::string ChoiceName(const std::string& choice);
/// The code a choice comes to: "auto" is the console's, when the menu has it, else English.
std::string Resolve(const std::string& choice);
/// The menu in that language from now on: its own lines, then `extra` (the card's lang/<code>.txt) over them. English: none.
/// The texts drawn without a line are kept for MissingText.
void Apply(const std::string& code, std::string_view extra);
/// The texts drawn in this language that its lines don't have ("" in English), for lang/missing-<code>.txt.
std::string MissingText();
/// A line of a text already put in the menu's language (WrapLines): drawn as it is, not looked up again.
void Known(std::string_view line);

}  // namespace I18n
