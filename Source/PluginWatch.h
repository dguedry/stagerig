#pragma once

#include "PluginHost.h"
#include <functional>

namespace perf
{

/** Watches the folders Windows plugins are bridged into (~/.vst3/yabridge,
    ~/.clap/yabridge: where vstenv, or yabridge by hand, puts them) and scans
    them by itself when a plugin file appears that the list has not met, so a
    plugin installed through vstenv shows up in StageRig without a visit to
    Plugins... > Scan. Nothing else starts a scan: a bridge rewritten by an
    update, or a plugin's file briefly missing while a vendor's installer
    replaces it, changes nothing the list does not already know. An install
    writes for a while, so the scan waits until the folders have been still.

    Only the formats this build hosts; a folder that is not there is simply
    not watched, so a computer without Windows plugins does nothing. */
class PluginWatch : private juce::Timer,
                    private juce::ChangeListener
{
public:
    PluginWatch (PluginHost&, std::function<void (const juce::String&)> status);
    ~PluginWatch() override;

    struct Folder { juce::File dir; juce::String format, extension; };
    static juce::Array<Folder> watchedFolders (PluginHost&);

    /** The plugin files in a folder the list has not met: neither known nor switched off. */
    static juce::StringArray newFiles (const juce::KnownPluginList&, const Folder&);
    /** The formats with such files, in the folders' order. */
    static juce::StringArray formatsToScan (const juce::KnownPluginList&, const juce::Array<Folder>&);

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void scanNext();
    juce::String signature() const;

    PluginHost& host;
    std::function<void (const juce::String&)> status;
    juce::Array<Folder> folders;
    juce::String lastSignature;
    double changedAt;
    juce::StringArray pending;              // the formats still to scan
    bool scanning = false;
    juce::StringArray namesBefore;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWatch)
};

} // namespace perf
