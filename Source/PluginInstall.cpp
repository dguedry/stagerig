#include "PluginInstall.h"
#include <juce_events/juce_events.h>
#include <thread>

namespace perf
{
using namespace juce;

namespace
{
    /* The match words are looked for, lowercase, in the plugin's name and its
       maker. Debian's names serve Ubuntu and Mint; Fedora's names serve its
       family; Arch's serve Manjaro and EndeavourOS. "" where a distribution
       has no package: then the site. */
    struct Row { const char* words; PluginInstall::Known known; };
    const Row rows[] = {
        { "surge",                    { "Surge XT",         "",                 "",                  "surge-xt",          "https://surge-synthesizer.github.io/" } },
        { "ob-xf|obxf",               { "OB-Xf",            "",                 "",                  "ob-xf-lv2",         "https://github.com/surge-synthesizer/OB-Xf/releases" } },
        { "setbfree|b_whirl|b_synth", { "setBfree",         "setbfree",         "setBfree",          "setbfree",          "https://setbfree.org/" } },
        { "zynaddsubfx|zyn",          { "ZynAddSubFX",      "zynaddsubfx-lv2",  "zynaddsubfx",       "zynaddsubfx",       "https://zynaddsubfx.sourceforge.io/" } },
        { "avl|black pearl|red zeppelin", { "AVL Drumkits", "avldrums.lv2",     "",                  "avldrums.lv2",      "https://x42-plugins.com/x42/x42-avldrums" } },
        { "dragonfly",                { "Dragonfly Reverb", "dragonfly-reverb", "",                  "dragonfly-reverb",  "https://michaelwillis.github.io/dragonfly-reverb/" } },
        { "lsp ",                     { "LSP Plugins",      "lsp-plugins-lv2",  "lsp-plugins-lv2",   "lsp-plugins-lv2",   "https://lsp-plug.in/" } },
        { "x42|robin gareus",         { "x42 plugins",      "x42-plugins",      "",                  "x42-plugins-lv2",   "https://x42-plugins.com/" } },
        { "calf",                     { "Calf",             "calf-plugins",     "lv2-calf-plugins",  "calf",              "https://calf-studio-gear.org/" } },
        { "guitarix|gx_|gx ",         { "Guitarix",         "guitarix-lv2",     "guitarix",          "guitarix",          "https://guitarix.org/" } },
        { "zam",                      { "ZamAudio",         "zam-plugins",      "zam-plugins",       "zam-plugins-lv2",   "https://www.zamaudio.com/" } },
        { "dexed",                    { "Dexed",            "",                 "",                  "dexed",             "https://asb2m10.github.io/dexed/" } },
    };
}

const PluginInstall::Known* PluginInstall::lookup (const String& pluginName, const String& maker)
{
    const auto hay = (pluginName + " | " + maker).toLowerCase();
    for (const auto& r : rows)
        for (const auto& w : StringArray::fromTokens (r.words, "|", ""))
            if (hay.contains (w)) return &r.known;
    return nullptr;
}

PluginInstall::Manager PluginInstall::manager()
{
    static const Manager m = []
    {
        StringArray lines;
        File ("/etc/os-release").readLines (lines);
        String ids;
        for (const auto& l : lines)
            if (l.startsWith ("ID=") || l.startsWith ("ID_LIKE=")) ids << " " << l.fromFirstOccurrenceOf ("=", false, false).unquoted().toLowerCase();
        if (ids.contains ("debian") || ids.contains ("ubuntu")) return Manager::apt;
        if (ids.contains ("fedora") || ids.contains ("rhel") || ids.contains ("centos")) return Manager::dnf;
        if (ids.contains ("arch")) return Manager::pacman;
        return Manager::none;
    }();
    return m;
}

String PluginInstall::managerName (Manager m)
{
    switch (m)
    {
        case Manager::apt:    return "apt";
        case Manager::dnf:    return "dnf";
        case Manager::pacman: return "pacman";
        case Manager::none:   break;
    }
    return {};
}

String PluginInstall::packageFor (const String& pluginName, const String& maker)
{
    auto* k = lookup (pluginName, maker);
    if (k == nullptr) return {};
    switch (manager())
    {
        case Manager::apt:    return k->deb;
        case Manager::dnf:    return k->rpm;
        case Manager::pacman: return k->arch;
        case Manager::none:   break;
    }
    return {};
}

String PluginInstall::siteFor (const String& pluginName, const String& maker)
{
    auto* k = lookup (pluginName, maker);
    return k != nullptr ? k->site : String();
}

StringArray PluginInstall::installCommand (const StringArray& packages)
{
    if (packages.isEmpty() || ! File ("/usr/bin/pkexec").existsAsFile()) return {};
    StringArray cmd { "/usr/bin/pkexec" };
    switch (manager())
    {
        case Manager::apt:    cmd.addArray ({ "apt-get", "install", "-y" }); break;
        case Manager::dnf:    cmd.addArray ({ "dnf", "install", "-y" }); break;
        case Manager::pacman: cmd.addArray ({ "pacman", "-S", "--noconfirm", "--needed" }); break;
        case Manager::none:   return {};
    }
    cmd.addArray (packages);
    return cmd;
}

void PluginInstall::install (const StringArray& packages, std::function<void (bool, String)> done)
{
    const auto cmd = installCommand (packages);
    if (cmd.isEmpty())
    {
        done (false, "This computer has no package manager StageRig knows how to drive");
        return;
    }
    std::thread ([cmd, done]
    {
        ChildProcess p;
        String output;
        bool ok = false;
        if (p.start (cmd, ChildProcess::wantStdOut | ChildProcess::wantStdErr))
        {
            output = p.readAllProcessOutput();
            p.waitForProcessToFinish (-1);
            const auto code = p.getExitCode();
            ok = code == 0;
            if (code == 126 || code == 127) output = "The password prompt was cancelled, so nothing was installed.";
        }
        else output = "Could not start " + cmd.joinIntoString (" ");
        MessageManager::callAsync ([done, ok, output] { done (ok, output); });
    }).detach();
}

} // namespace perf
