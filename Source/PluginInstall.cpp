#include "PluginInstall.h"
#include "I18n.h"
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

namespace
{
void runAsAdmin (const StringArray& cmd, std::function<void (bool, String)> done)
{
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
            if (code == 126 || code == 127) output = tr ("The password prompt was cancelled, so nothing was installed.");
        }
        else output = tr ("Could not start {command}", { { "command", cmd.joinIntoString (" ") } });
        MessageManager::callAsync ([done, ok, output] { done (ok, output); });
    }).detach();
}
} // namespace

void PluginInstall::install (const StringArray& packages, std::function<void (bool, String)> done)
{
    const auto cmd = installCommand (packages);
    if (cmd.isEmpty())
    {
        done (false, tr ("This computer has no package manager StageRig knows how to drive"));
        return;
    }
    runAsAdmin (cmd, std::move (done));
}

StringArray PluginInstall::updateCommand()
{
    // For the tests: a line to run in place of the package manager, as the player (never through pkexec).
    if (const auto test = SystemStats::getEnvironmentVariable ("STAGERIG_UPDATE_TEST_COMMAND", {}); test.isNotEmpty())
        return { "/bin/sh", "-c", test };
    if (! File ("/usr/bin/pkexec").existsAsFile()) return {};
    // Only a StageRig the package put there: one run from a build folder is not the package's to replace.
    if (File::getSpecialLocation (File::currentExecutableFile).getFullPathName() != "/usr/bin/StageRig") return {};
    switch (manager())
    {
        case Manager::apt:
            if (! File ("/etc/apt/sources.list.d/stagerig.list").existsAsFile()) return {};
            // StageRig's own list is read again, and no other: quick, and nothing else on the computer is touched.
            return { "/usr/bin/pkexec", "/bin/sh", "-c",
                     "export DEBIAN_FRONTEND=noninteractive; "
                     "apt-get update -o Dir::Etc::sourcelist=sources.list.d/stagerig.list -o Dir::Etc::sourceparts=- -o APT::Get::List-Cleanup=0 "
                     "&& apt-get install -y --only-upgrade stagerig" };
        case Manager::dnf:
            if (! File ("/etc/yum.repos.d/stagerig.repo").existsAsFile()) return {};
            return { "/usr/bin/pkexec", "dnf", "upgrade", "-y", "--refresh", "stagerig" };
        case Manager::pacman:
        case Manager::none:
            break;
    }
    return {};
}

String PluginInstall::installedStageRigVersion()
{
    StringArray cmd;
    switch (manager())
    {
        case Manager::apt:    cmd = { "dpkg-query", "-W", "-f=${Version}", "stagerig" }; break;
        case Manager::dnf:    cmd = { "rpm", "-q", "--qf", "%{VERSION}", "stagerig" }; break;
        case Manager::pacman:
        case Manager::none:   return {};
    }
    ChildProcess p;
    if (! p.start (cmd, ChildProcess::wantStdOut)) return {};
    const auto said = p.readAllProcessOutput().trim();
    p.waitForProcessToFinish (5000);
    if (p.getExitCode() != 0) return {};
    // "0.1.146-1": the version, without the packaging's own count after it.
    return said.upToFirstOccurrenceOf ("-", false, false).retainCharacters ("0123456789.");
}

void PluginInstall::updateStageRig (std::function<void (bool, String)> done)
{
    const auto cmd = updateCommand();
    if (cmd.isEmpty())
    {
        done (false, tr ("This StageRig did not come from its package repository"));
        return;
    }
    runAsAdmin (cmd, std::move (done));
}

//==============================================================================
// vstenv
//==============================================================================
const char* PluginInstall::vstenvId()   { return "io.github.dguedry.vstenv"; }
const char* PluginInstall::vstenvRepo() { return "https://dguedry.github.io/vstenv/vstenv.flatpakrepo"; }

bool PluginInstall::hasFlatpak()
{
    return File ("/usr/bin/flatpak").existsAsFile();
}

bool PluginInstall::vstenvInstalled()
{
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    return home.getChildFile (".local/share/flatpak/app").getChildFile (vstenvId()).isDirectory()
        || File ("/var/lib/flatpak/app").getChildFile (vstenvId()).isDirectory();
}

bool PluginInstall::openVstenv()
{
    if (! hasFlatpak() || ! vstenvInstalled()) return false;
    ChildProcess p;           // its output is not wanted: the app runs on by itself
    return p.start (StringArray { "/usr/bin/flatpak", "run", vstenvId() }, 0);
}

void PluginInstall::installVstenv (std::function<void (bool, String)> done)
{
    std::vector<StringArray> steps;
    if (! hasFlatpak())
    {
        const auto cmd = installCommand ({ "flatpak" });
        if (cmd.isEmpty()) { done (false, tr ("This computer has no Flatpak, and no package manager StageRig knows how to install it with: see flatpak.org/setup")); return; }
        steps.push_back (cmd);
    }
    steps.push_back ({ "/usr/bin/flatpak", "remote-add", "--if-not-exists", "--user", "flathub", "https://dl.flathub.org/repo/flathub.flatpakrepo" });
    steps.push_back ({ "/usr/bin/flatpak", "remote-add", "--if-not-exists", "--user", "vstenv", vstenvRepo() });
    steps.push_back ({ "/usr/bin/flatpak", "install", "--user", "-y", "--noninteractive", "vstenv", vstenvId() });
    std::thread ([steps, done]
    {
        String output;
        bool ok = true;
        for (const auto& cmd : steps)
        {
            ChildProcess p;
            if (! p.start (cmd, ChildProcess::wantStdOut | ChildProcess::wantStdErr)) { ok = false; output = tr ("Could not start {command}", { { "command", cmd.joinIntoString (" ") } }); break; }
            output = p.readAllProcessOutput();
            p.waitForProcessToFinish (-1);
            const auto code = p.getExitCode();
            if (code == 126 || code == 127) { ok = false; output = tr ("The password prompt was cancelled, so nothing was installed."); break; }
            if (code != 0) { ok = false; break; }
        }
        MessageManager::callAsync ([done, ok, output] { done (ok, output); });
    }).detach();
}

} // namespace perf
