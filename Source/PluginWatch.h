#pragma once

#include "PluginHost.h"
#include <functional>

namespace perf
{

/** Plugins show up by themselves. Every folder plugins are installed in --
    the formats' own folders and the ones added under Plugins..., the bridged
    Windows plugins' among them -- is looked at every few seconds, and a plugin
    file that has never been looked at is scanned without anyone pressing
    Scan: after an apt install, after vstenv bridges something, and once on a
    computer where StageRig has never scanned at all. The first time, every
    plugin already in the list counts as looked at, so an update changes
    nothing on a rig that is set up. An install writes for a while, so the
    scan waits until the folders have been still; and files are known by their
    path, so a plugin rewritten in place (a bridge after an update) starts
    nothing. What was looked at is kept in "Plugins seen.json" beside the
    settings. */
class PluginWatch : private juce::Timer,
                    private juce::ChangeListener
{
public:
    PluginWatch (PluginHost&, const juce::File& settingsFolder, std::function<void (const juce::String&)> status);
    ~PluginWatch() override;

    struct Folder { juce::File dir; juce::String format, extension; };
    /** Every format's scan paths, as this build hosts them. */
    static juce::Array<Folder> watchedFolders (PluginHost&);
    /** The plugin files in a folder: its own, and those a folder down (a bundle is one file). */
    static juce::Array<juce::File> pluginFiles (const Folder&);
    /** The plugin files in a folder the record does not have. */
    static juce::StringArray newFiles (const juce::var& record, const Folder&);
    /** The formats with such files, in the folders' order. */
    static juce::StringArray formatsToScan (const juce::var& record, const juce::Array<Folder>&);
    static juce::File recordFile (const juce::File& settingsFolder);
    /** The record every plugin in the list counts in: for a rig set up before the watch. */
    static juce::var recordFromList (const juce::KnownPluginList&, const juce::Array<Folder>&);

    /** Looking at the plugins now (a scan running, or about to). */
    bool isBusy() const { return scanning; }
    /** Look at the folders at the next tick, without waiting for them to be still:
        something StageRig itself just installed (the free-plugins pack). */
    void lookNow() { lastSignature = signature(); changedAt = -1.0e12; }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void scanNext();
    void noteSeen (const juce::String& format);
    juce::String signature() const;

    PluginHost& host;
    juce::File settingsFolder;
    std::function<void (const juce::String&)> status;
    juce::Array<Folder> folders;
    juce::var record;
    bool firstTime = false;
    juce::String lastSignature;
    double changedAt;
    juce::StringArray pending;              // the formats still to scan
    bool scanning = false;
    juce::StringArray namesBefore;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWatch)
};

} // namespace perf
