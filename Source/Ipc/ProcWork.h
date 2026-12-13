#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include <dirent.h>
#include <sys/types.h>
#include <unistd.h>

/** Whether a process and everything under it is doing something, to tell a
    plugin that is slow from one that is stuck. A Windows plugin in Wine can
    take a minute to start (KORG's TRITON reads some 400 MB of samples, a few
    megabytes a second, every time it is made): silent that long, but reading
    all the while. One that is wedged reads nothing. */
namespace perf::procwork
{
/** `root` and every process descended from it. */
inline std::vector<pid_t> tree (pid_t root)
{
    std::vector<std::pair<pid_t, pid_t>> procs;   // (pid, ppid)
    if (DIR* d = ::opendir ("/proc"))
    {
        while (auto* e = ::readdir (d))
        {
            const pid_t pid = (pid_t) std::atoi (e->d_name);
            if (pid <= 0) continue;
            FILE* f = std::fopen (("/proc/" + std::string (e->d_name) + "/stat").c_str(), "r");
            if (f == nullptr) continue;
            char buf[512] = {};
            const auto n = std::fread (buf, 1, sizeof (buf) - 1, f);
            std::fclose (f);
            if (n == 0) continue;
            const char* close = std::strrchr (buf, ')');      // "pid (comm) state ppid": comm may hold spaces
            if (close == nullptr) continue;
            int ppid = 0; char state = 0;
            if (std::sscanf (close + 1, " %c %d", &state, &ppid) == 2) procs.emplace_back (pid, (pid_t) ppid);
        }
        ::closedir (d);
    }
    std::vector<pid_t> found { root };
    for (size_t i = 0; i < found.size(); ++i)
        for (const auto& [pid, ppid] : procs)
            if (ppid == found[i]) found.push_back (pid);
    return found;
}

struct Work { unsigned long long cpuTicks = 0, bytesRead = 0; };

/** One line of /proc/.../stat: the name in brackets, the processor time used, and how it is scheduled. */
struct StatLine
{
    std::string name;
    unsigned long long ticks = 0;
    int policy = 0;                 // 1 and 2 are the real-time ones (SCHED_FIFO, SCHED_RR)
    bool ok = false;
};

inline StatLine readStat (const std::string& path)
{
    StatLine out;
    FILE* f = std::fopen (path.c_str(), "r");
    if (f == nullptr) return out;
    char buf[1024] = {};
    const auto n = std::fread (buf, 1, sizeof (buf) - 1, f);
    std::fclose (f);
    const char* open = n > 0 ? std::strchr (buf, '(') : nullptr;
    const char* close = n > 0 ? std::strrchr (buf, ')') : nullptr;
    if (open == nullptr || close == nullptr || close < open) return out;
    out.name.assign (open + 1, close);
    // after ')': state(3) ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime(14) stime(15) ... policy(41)
    unsigned long long ut = 0, st = 0;
    int field = 3;
    for (const char* p = close + 1; *p != 0; ++field)
    {
        while (*p == ' ') ++p;
        if (*p == 0) break;
        if (field == 14) ut = std::strtoull (p, nullptr, 10);
        else if (field == 15) st = std::strtoull (p, nullptr, 10);
        else if (field == 41) { out.policy = std::atoi (p); break; }
        while (*p != 0 && *p != ' ') ++p;
    }
    out.ticks = ut + st;
    out.ok = field >= 15;
    return out;
}

/** The processor time used and the bytes read so far by `root` and all under it.

    Less the time of the threads that play: a plugin whose window has hung
    goes on rendering sound on its real-time thread, and that time read as
    "still working on what was asked" -- three minutes of grace for a window
    that would never come. Playing is not working. A real-time thread (and
    the host's own, by name, where real-time was not to be had) is left out;
    loading and drawing happen on ordinary ones. */
inline Work measure (pid_t root)
{
    Work w;
    for (const auto pid : tree (root))
    {
        const auto base = "/proc/" + std::to_string (pid);
        const auto whole = readStat (base + "/stat");
        if (whole.ok)
        {
            unsigned long long playing = 0;
            if (DIR* d = ::opendir ((base + "/task").c_str()))
            {
                while (auto* e = ::readdir (d))
                {
                    if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
                    const auto t = readStat (base + "/task/" + e->d_name + "/stat");
                    if (t.ok && (t.policy == 1 || t.policy == 2 || t.name == "plugin-rt")) playing += t.ticks;
                }
                ::closedir (d);
            }
            // The process's own count keeps the time of threads that have ended; only threads still playing are taken off.
            w.cpuTicks += whole.ticks > playing ? whole.ticks - playing : 0;
        }
        if (FILE* f = std::fopen ((base + "/io").c_str(), "r"))
        {
            char line[128];
            while (std::fgets (line, sizeof (line), f) != nullptr)
                if (std::strncmp (line, "rchar:", 6) == 0) { w.bytesRead += std::strtoull (line + 6, nullptr, 10); break; }
            std::fclose (f);
        }
    }
    return w;
}

/** Busy between two looks `seconds` apart: any reading to speak of, or any
    real use of a processor. Kept low on purpose: a Windows plugin waiting on
    Wine's own services (which are not under it) shows little of either, and
    was taken for stuck at the first, higher, mark. What this lets through is
    a window idling in its message loop, which is why every wait that uses it
    also has an end. */
inline bool busyBetween (const Work& before, const Work& after, double seconds)
{
    const double ticks = (double) ::sysconf (_SC_CLK_TCK);
    // A tick less than before is the two counts (the process's, its playing threads') read a moment apart: no work, not an error.
    const double cpu = ticks > 0 && after.cpuTicks > before.cpuTicks ? (double) (after.cpuTicks - before.cpuTicks) / ticks / seconds : 0.0;
    const double read = (double) (after.bytesRead - before.bytesRead) / seconds;
    return after.bytesRead >= before.bytesRead && after.cpuTicks + 2 >= before.cpuTicks && (read >= 1.0e5 || cpu >= 0.05);
}
}
