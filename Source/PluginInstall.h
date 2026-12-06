#pragma once

#include <juce_core/juce_core.h>
#include <functional>

namespace perf
{
class PluginHost;

/** Installing a free plugin a sound needs, without a terminal.

    The free plugins StageRig's manual recommends are in the distributions'
    own packages, under names that differ from one to the next. This knows
    those names, tells the computer's package manager apart from /etc/os-release,
    and runs the install through pkexec, so the system asks for the password
    the way it does for any software. A plugin no package here has is pointed
    to by its maker's page instead. Paid plugins are neither. */
struct PluginInstall
{
    enum class Manager { none, apt, dnf, pacman };

    /** The computer's package manager, from /etc/os-release. */
    static Manager manager();
    static juce::String managerName (Manager);

    /** A plugin StageRig knows the packages of, matched from a plugin's name and maker. */
    struct Known
    {
        const char* what;                   // "Dragonfly Reverb": the family, for the player
        const char* deb; const char* rpm; const char* arch;   // the package, or "" where that Linux has none
        const char* site;                   // the maker's download page
    };
    static const Known* lookup (const juce::String& pluginName, const juce::String& maker);

    /** The package that installs it on this computer; empty where there is none
        (then site() says where to get it). */
    static juce::String packageFor (const juce::String& pluginName, const juce::String& maker);
    static juce::String siteFor (const juce::String& pluginName, const juce::String& maker);

    /** pkexec and the package manager's install line for `packages`. Empty when
        there is no package manager or no pkexec. */
    static juce::StringArray installCommand (const juce::StringArray& packages);

    /** Runs the install; `done` comes on the message thread with whether it
        worked and what the package manager said. The player sees the system's
        password prompt meanwhile. */
    static void install (const juce::StringArray& packages, std::function<void (bool ok, juce::String output)> done);

    /** install(), then StageRig looks for the new plugins itself, one plugin
        format at a time (`formats`: "LV2", "VST3"...), so a sound that needed
        them plays without a visit to Plugins... > Scan. `done` comes when the
        scans are over, on the message thread. (PluginInstallScan.cpp: it
        needs the host, which the test of the rest does not.) */
    static void installAndScan (PluginHost&, const juce::StringArray& packages, const juce::StringArray& formats,
                                std::function<void (bool ok, juce::String output)> done);

    // --- StageRig itself ---------------------------------------------------------------
    /** pkexec and the line that brings StageRig up to date from its own package
        repository. Empty when this StageRig did not come from the repository
        (run from a build folder, a package installed by hand, Arch, where one
        package is never upgraded alone): the download page is the way then. */
    static juce::StringArray updateCommand();
    /** Runs it; `done` as for install(). StageRig plays on meanwhile, and is the
        new version once started again. */
    static void updateStageRig (std::function<void (bool ok, juce::String output)> done);
    /** The version of the stagerig package installed now, as the package manager
        has it ("0.1.146"); empty when it cannot say. */
    static juce::String installedStageRigVersion();

    // --- Windows plugins: VST Environment (vstenv), a separate free app ---------------
    /** vstenv installs Windows plugins (from their makers' installers and apps)
        and bridges them into ~/.vst3/yabridge and ~/.clap/yabridge, where
        PluginWatch finds them. StageRig knows only its Flatpak id and repository;
        nothing here depends on it. */
    static const char* vstenvId();
    static const char* vstenvRepo();
    static bool hasFlatpak();
    static bool vstenvInstalled();
    /** Opens it (flatpak run, left to itself). False when it could not be started. */
    static bool openVstenv();
    /** Installs it: Flatpak first, through the package manager, where it is
        missing (the system asks for the password), then Flathub (for its
        runtime) and vstenv's repository, user-wide, and the app. Minutes: a
        download. `done` comes on the message thread. */
    static void installVstenv (std::function<void (bool ok, juce::String output)> done);
};

} // namespace perf
