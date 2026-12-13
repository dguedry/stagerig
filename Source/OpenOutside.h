#pragma once
#include <juce_core/juce_core.h>
#if JUCE_LINUX
 #include <sys/wait.h>
 #include <unistd.h>
 #include <cerrno>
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
        /* xdg-open says nothing when no program opens the thing: it only leaves with
           an error, at once. So a go-between starts it, watches it for a moment and
           reports through a pipe -- failed, or fine as far as can be told (done without
           error, or still running because it is the program itself). Only fork-safe
           calls are made on the far side. */
        int report[2] = { -1, -1 };
        if (::pipe (report) != 0) return false;
        const auto child = ::fork();
        if (child < 0) { ::close (report[0]); ::close (report[1]); return false; }
        if (child == 0)
        {
            // Twice, so xdg-open is nobody's child to wait for once the go-between leaves.
            ::close (report[0]);
            ::setsid();
            const auto opener = ::fork();
            if (opener == 0)
            {
                ::close (report[1]);
                ::execlp ("xdg-open", "xdg-open", arg.c_str(), (char*) nullptr);
                ::_exit (127);
            }
            char failed = opener < 0 ? 1 : 0;
            for (int i = 0; opener > 0 && i < 35; ++i)                       // 0.7 s at most
            {
                int st = 0;
                if (::waitpid (opener, &st, WNOHANG) == opener)
                {
                    failed = (WIFEXITED (st) && WEXITSTATUS (st) == 0) ? 0 : 1;
                    break;
                }
                ::usleep (20000);
            }
            [[maybe_unused]] const auto n = ::write (report[1], &failed, 1);
            ::_exit (0);
        }
        ::close (report[1]);
        char failed = 1;
        ssize_t got = 0;
        do { got = ::read (report[0], &failed, 1); } while (got < 0 && errno == EINTR);
        ::close (report[0]);
        int status = 0;
        ::waitpid (child, &status, 0);
        return got == 1 && failed == 0;
       #else
        return juce::URL (what).launchInDefaultBrowser();
       #endif
    }
};
} // namespace perf
