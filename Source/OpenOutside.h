#pragma once
#include <juce_core/juce_core.h>
#if JUCE_LINUX
 #include <sys/wait.h>
 #include <unistd.h>
#endif

namespace perf
{
/** Opening a web address or a file with the desktop's own program.

    JUCE's URL::launchInDefaultBrowser and File::startAsProcess build a
    command line -- xdg-open "<address>" -- and give it to /bin/sh, with
    the address inside double quotes and nothing escaped: an address holding
    $(...) or backticks runs as a command. Addresses reach StageRig from
    outside (a library entry's "where to get it", the update notice), and a
    file that happens to be executable (anything on a FAT stick) is run
    rather than opened. So: xdg-open is started directly, its one argument
    handed over as it is, no shell in between; and a web address is checked
    first. */
struct OpenOutside
{
    /** Whether `address` is a plain http(s) address with nothing a shell or a browser could misread. */
    static bool isWebAddress (const juce::String& address)
    {
        if (! address.startsWithIgnoreCase ("https://") && ! address.startsWithIgnoreCase ("http://")) return false;
        if (address.length() > 2000) return false;
        for (auto c : address)
            if (c <= 32 || c == 127 || juce::String ("\"'`$\\;|<>(){}").containsChar (c)) return false;
        return true;
    }

    /** The address in the player's browser. False, and nothing opened, when it is not a web address. */
    static bool web (const juce::String& address)
    {
        const auto a = address.trim();
        return isWebAddress (a) && open (a);
    }

    /** The file in whatever the desktop opens its kind with: never run, even when it is executable. */
    static bool file (const juce::File& f)
    {
        return f.exists() && open (f.getFullPathName());
    }

private:
    static bool open (const juce::String& what)
    {
       #if JUCE_LINUX
        if (what.isEmpty() || what.startsWithChar ('-')) return false;       // never an option to xdg-open
        const auto arg = what.toStdString();
        const auto child = ::fork();
        if (child < 0) return false;
        if (child == 0)
        {
            // Twice, so xdg-open is nobody's child to wait for.
            ::setsid();
            if (::fork() == 0)
            {
                ::execlp ("xdg-open", "xdg-open", arg.c_str(), (char*) nullptr);
                ::_exit (127);
            }
            ::_exit (0);
        }
        int status = 0;
        ::waitpid (child, &status, 0);
        return true;
       #else
        return juce::URL (what).launchInDefaultBrowser();
       #endif
    }
};
} // namespace perf
