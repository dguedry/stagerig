#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <initializer_list>
#include <utility>

/** StageRig in other languages, on JUCE's own LocalisedStrings.

    Every string a player reads goes through tr(): its English is the key, and
    a language's file (Translations/fr.txt, de.txt, in JUCE's format:
    "English" = "Français") gives the translation. A line the file does not
    have stays English, so a language can be finished a part at a time.

    A sentence with something in it is one string with named places, never
    pieces joined: tr ("Sound {from} is now {to}", { { "from", a }, { "to", b } }),
    so a language can put the words in its own order. trn() picks between the
    one and the many ("1 instrument", "3 instruments").

    The test language ("xx") translates nothing: it shows every string that
    goes through tr() longer and with accents, [Ŝöüñð šéţ ~~~], so a string
    still in plain English has not been marked, and one cut short has no room.

    Kept English, on purpose: the log, the copied report and the setup files,
    which are read when helping someone. */
namespace perf::i18n
{
    /** The languages there are, as the Options menu lists them: code, and the name in that language. */
    struct Language { const char* code; const char* name; };
    inline constexpr Language languages[] = { { "en", "English" }, { "fr", "Français" }, { "de", "Deutsch" } };
    inline constexpr const char* testLanguage = "xx";

    namespace detail
    {
        // Read from any thread (a tablet's request) while Options changes the language on the window's own.
        inline std::atomic<const char*>& code()    { static std::atomic<const char*> c { "en" }; return c; }
        inline juce::CriticalSection& mappings()   { static juce::CriticalSection l; return l; }
    }

    /** The language in use: "en", "fr", "de", or "xx" for the test language. */
    inline juce::String current()            { return detail::code().load(); }
    inline bool isTestLanguage()             { return detail::code().load() == testLanguage; }

    /** The language a setting names: itself, or for "" (automatic) the computer's own when there is a file for it, else English. */
    inline juce::String resolve (const juce::String& setting)
    {
        if (setting == testLanguage) return setting;
        for (const auto& l : languages) if (setting == l.code) return setting;
        const auto system = juce::SystemStats::getUserLanguage().substring (0, 2).toLowerCase();
        for (const auto& l : languages) if (system == l.code) return system;
        return "en";
    }

    /** From now on, strings are in `language`, from the text of its file (nothing for English or the test language). */
    inline void use (const juce::String& language, const juce::String& fileText)
    {
        const juce::ScopedLock sl (detail::mappings());
        const char* code = language == testLanguage ? testLanguage : languages[0].code;
        for (const auto& l : languages) if (language == l.code) code = l.code;
        detail::code() = code;
        juce::LocalisedStrings::setCurrentMappings (fileText.isNotEmpty() ? new juce::LocalisedStrings (fileText, false) : nullptr);
    }

    /** The test language's look of a string: longer, every letter accented, {places} left alone so they still fill in. */
    inline juce::String pseudo (const juce::String& s)
    {
        static const juce::String plain   ("aceinorsuyACEINORSUY");
        static const juce::String accents (juce::CharPointer_UTF8 ("\xc3\xa5\xc3\xa7\xc3\xa9\xc3\xae\xc3\xb1\xc3\xb6\xc5\x95\xc5\xa1\xc3\xbc\xc3\xbd"
                                                               "\xc3\x85\xc3\x87\xc3\x89\xc3\x8e\xc3\x91\xc3\x96\xc5\x94\xc5\xa0\xc3\x9c\xc3\x9d"));
        juce::String out;
        int depth = 0, letters = 0;
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '{') ++depth;
            if (depth == 0 && juce::CharacterFunctions::isLetter (c)) ++letters;
            const int k = depth == 0 ? plain.indexOfChar (c) : -1;
            out += k >= 0 ? accents[k] : c;
            if (c == '}' && depth > 0) --depth;
        }
        // A third longer, as French and German often are.
        return "[" + out + " " + juce::String::repeatedString ("~", juce::jmax (1, letters / 3)) + "]";
    }

    /** A string in the language in use. */
    inline juce::String tr (const juce::String& english)
    {
        const auto t = juce::translate (english);
        return isTestLanguage() ? pseudo (t) : t;
    }

    /** A sentence with named places filled in: tr ("Sound {from} is now {to}", { { "from", "005" }, { "to", "030" } }). */
    inline juce::String tr (const juce::String& english, std::initializer_list<std::pair<const char*, juce::String>> places)
    {
        auto t = tr (english);
        for (const auto& [name, value] : places) t = t.replace ("{" + juce::String (name) + "}", value);
        return t;
    }

    /** One or many: trn (n, "{n} instrument", "{n} instruments"), {n} filled in with n. Each form is its own string to translate. */
    inline juce::String trn (int n, const juce::String& one, const juce::String& many,
                             std::initializer_list<std::pair<const char*, juce::String>> places = {})
    {
        auto t = tr (n == 1 ? one : many, places);
        return t.replace ("{n}", juce::String (n));
    }

    /** Names that are kept in files and compared in English, and shown through tr() ("Pianos & Keys"): as they are,
        and marked, so i18n-check asks for their translations. */
    template <typename... Names>
    inline juce::StringArray trNames (const Names&... names) { return { juce::String (names)... }; }

    /** Each of them in the language in use, in the same order. */
    inline juce::StringArray trAll (juce::StringArray names)
    {
        for (auto& n : names) n = tr (n);
        return names;
    }

    /** In capitals, for a heading: JUCE's own leaves the accented letters small ("DéMARRAGE") in the locale StageRig runs in. */
    inline juce::String upper (const juce::String& s)
    {
        juce::String out;
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == 0xdf)                                     out << "SS";                                          // the German sharp s
            else if (c == 0x153)                               out << juce::String::charToString (0x152);            // oe, as in choeur
            else if (c >= 0xe0 && c <= 0xfe && c != 0xf7)      out << juce::String::charToString (c - 0x20);         // Latin-1's small letters
            else                                               out << juce::String::charToString (juce::CharacterFunctions::toUpperCase (c));
        }
        return out;
    }

    /** Every translation in use, for the tablet page: { "English": "translation", ... }, and whether it is the test language. */
    inline juce::var forTablet()
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("language", current());
        if (isTestLanguage()) o->setProperty ("pseudo", true);
        auto* map = new juce::DynamicObject();
        const juce::ScopedLock sl (detail::mappings());
        if (auto* m = juce::LocalisedStrings::getCurrentMappings())
        {
            const auto& pairs = m->getMappings();
            for (int i = 0; i < pairs.size(); ++i)
                map->setProperty (pairs.getAllKeys()[i], pairs.getAllValues()[i]);
        }
        o->setProperty ("strings", juce::var (map));
        return juce::var (o);
    }
}

using perf::i18n::tr;
using perf::i18n::trn;
using perf::i18n::trNames;
using perf::i18n::trAll;
