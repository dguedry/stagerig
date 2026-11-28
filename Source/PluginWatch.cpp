#include "PluginWatch.h"
#include "ClapPluginFormat.h"

namespace perf
{
using namespace juce;

namespace
{
    constexpr int kLookEveryMs = 5000;
    constexpr double kStillForMs = 10000.0;     // an install writes for a while: wait until the folders have been still
}

PluginWatch::PluginWatch (PluginHost& h, std::function<void (const String&)> s)
    : host (h), status (std::move (s)), folders (watchedFolders (h)), changedAt (Time::getMillisecondCounterHiRes())
{
    lastSignature = signature();
    host.getScanner().addChangeListener (this);
    startTimer (kLookEveryMs);
}

PluginWatch::~PluginWatch()
{
    host.getScanner().removeChangeListener (this);
}

Array<PluginWatch::Folder> PluginWatch::watchedFolders (PluginHost& h)
{
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    Array<Folder> all;
    all.add (Folder { home.getChildFile (".vst3/yabridge"), "VST3", ".vst3" });
    all.add (Folder { home.getChildFile (".clap/yabridge"), ClapPluginFormat::getFormatName(), ".clap" });
    all.add (Folder { home.getChildFile (".vst/yabridge"), "VST", ".so" });
    Array<Folder> out;
    for (const auto& f : all)
        for (auto* format : h.getFormatManager().getFormats())
            if (format->getName() == f.format) out.add (f);
    return out;
}

StringArray PluginWatch::newFiles (const KnownPluginList& list, const Folder& folder)
{
    StringArray out;
    if (! folder.dir.isDirectory()) return out;
    StringArray met = list.getBlacklistedFiles();
    for (const auto& d : list.getTypes())
        met.add (d.pluginFormatName == ClapPluginFormat::getFormatName() ? ClapPluginFormat::pathFromIdentifier (d.fileOrIdentifier) : d.fileOrIdentifier);
    for (const auto& child : folder.dir.findChildFiles (File::findFilesAndDirectories, false))
        if (child.getFileName().endsWithIgnoreCase (folder.extension) && ! met.contains (child.getFullPathName()))
            out.add (child.getFullPathName());
    return out;
}

StringArray PluginWatch::formatsToScan (const KnownPluginList& list, const Array<Folder>& folders)
{
    StringArray out;
    for (const auto& f : folders)
        if (! newFiles (list, f).isEmpty()) out.addIfNotAlreadyThere (f.format);
    return out;
}

// The folders' contents, as names: a change means something was installed or removed.
String PluginWatch::signature() const
{
    String s;
    for (const auto& f : folders)
    {
        s << f.dir.getFullPathName() << '\n';
        for (const auto& child : f.dir.findChildFiles (File::findFilesAndDirectories, false))
            s << child.getFileName() << '|' << child.getLastModificationTime().toMilliseconds() << '\n';
    }
    return s;
}

void PluginWatch::timerCallback()
{
    if (scanning)
    {
        // The status line clears itself after a few seconds: kept up, with how far along, while this takes minutes
        auto& sc = host.getScanner();
        if (sc.isScanning())
            status ("Looking at the new Windows plugins (vstenv): " + sc.getFormatName() + " " + String ((int) (sc.getProgress() * 100.0)) + "%"
                    + (sc.getCurrentFile().isNotEmpty() ? ", " + File (sc.getCurrentFile()).getFileNameWithoutExtension() : String()) + "... They can be added once it is done.");
        return;
    }
    if (folders.isEmpty()) return;
    const auto now = Time::getMillisecondCounterHiRes();
    const auto sig = signature();
    if (sig != lastSignature) { lastSignature = sig; changedAt = now; return; }
    if (now - changedAt < kStillForMs) return;
    if (host.getScanner().isScanning()) return;
    pending = formatsToScan (host.getKnownPlugins(), folders);
    if (pending.isEmpty()) return;
    namesBefore.clear();
    for (const auto& d : host.getKnownPlugins().getTypes()) namesBefore.add (d.name);
    scanning = true;
    status ("New Windows plugins were bridged (vstenv): StageRig is looking at them. They can be added once it is done.");
    scanNext();
}

void PluginWatch::scanNext()
{
    while (! pending.isEmpty())
    {
        const auto name = pending[0];
        pending.remove (0);
        for (const auto& f : folders)
            if (f.format == name)
                for (auto* format : host.getFormatManager().getFormats())
                    if (format->getName() == name && host.getScanner().startScan (*format, FileSearchPath (f.dir.getFullPathName())))
                        return;
    }
    scanning = false;
    StringArray added;
    for (const auto& d : host.getKnownPlugins().getTypes())
        if (! namesBefore.contains (d.name)) added.addIfNotAlreadyThere (d.name);
    if (added.isEmpty())
        status ("The new Windows plugin files did not load. Plugins... lists what was tried; vstenv's Health tab may know why.");
    else
        status ("Ready to add: " + added.joinIntoString (", ") + (added.size() == 1 ? " is" : " are") + " now in + Add instrument... and + Add effect...");
    lastSignature = signature();
    changedAt = Time::getMillisecondCounterHiRes();
}

void PluginWatch::changeListenerCallback (ChangeBroadcaster*)
{
    if (scanning && ! host.getScanner().isScanning()) scanNext();
}

} // namespace perf
