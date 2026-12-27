#include "PluginWatch.h"
#include "I18n.h"
#include "ClapPluginFormat.h"

namespace perf
{
using namespace juce;

namespace
{
    constexpr int kLookEveryMs = 5000;
    constexpr double kStillForMs = 10000.0;     // an install writes for a while: wait until the folders have been still

    String extensionFor (const String& format)
    {
        if (format == "VST3") return ".vst3";
        if (format == "LV2") return ".lv2";
        if (format == ClapPluginFormat::getFormatName()) return ".clap";
        return ".so";                                  // VST, LADSPA
    }
}

PluginWatch::PluginWatch (PluginHost& h, const File& settings, std::function<void (const String&)> s)
    : host (h), settingsFolder (settings), status (std::move (s)), folders (watchedFolders (h)), changedAt (Time::getMillisecondCounterHiRes())
{
    record = JSON::parse (recordFile (settingsFolder).loadFileAsString());
    if (! record.isObject())
    {
        /* No record yet: a rig set up before the watch existed counts every
           plugin in its list as looked at; a fresh computer has an empty list,
           and everything is looked at once. */
        record = recordFromList (host.getKnownPlugins(), folders);
        firstTime = host.getKnownPlugins().getNumTypes() == 0;
        recordFile (settingsFolder).replaceWithText (JSON::toString (record));
    }
    lastSignature = signature();
    host.getScanner().addChangeListener (this);
    startTimer (kLookEveryMs);
}

PluginWatch::~PluginWatch()
{
    host.getScanner().removeChangeListener (this);
}

File PluginWatch::recordFile (const File& settingsFolder) { return settingsFolder.getChildFile ("Plugins seen.json"); }

Array<PluginWatch::Folder> PluginWatch::watchedFolders (PluginHost& h)
{
    Array<Folder> out;
    for (auto* format : h.getFormatManager().getFormats())
    {
        const auto paths = h.getScanPaths (*format);
        for (int i = 0; i < paths.getNumPaths(); ++i)
            out.add (Folder { paths[i], format->getName(), extensionFor (format->getName()) });
    }
    return out;
}

Array<File> PluginWatch::pluginFiles (const Folder& folder)
{
    Array<File> out;
    if (! folder.dir.isDirectory()) return out;
    for (const auto& child : folder.dir.findChildFiles (File::findFilesAndDirectories, false))
    {
        if (child.getFileName().endsWithIgnoreCase (folder.extension)) { out.add (child); continue; }
        if (child.isDirectory() && ! child.isSymbolicLink())               // a folder of them, as yabridge's and a maker's are
            for (const auto& grandchild : child.findChildFiles (File::findFilesAndDirectories, false))
                if (grandchild.getFileName().endsWithIgnoreCase (folder.extension)) out.add (grandchild);
    }
    return out;
}

StringArray PluginWatch::newFiles (const var& record, const Folder& folder)
{
    StringArray out;
    for (const auto& f : pluginFiles (folder))
        if (! record.hasProperty (f.getFullPathName())) out.add (f.getFullPathName());
    return out;
}

StringArray PluginWatch::formatsToScan (const var& record, const Array<Folder>& folders)
{
    StringArray out;
    for (const auto& f : folders)
        if (! newFiles (record, f).isEmpty()) out.addIfNotAlreadyThere (f.format);
    return out;
}

var PluginWatch::recordFromList (const KnownPluginList& list, const Array<Folder>& folders)
{
    auto* o = new DynamicObject();
    StringArray known = list.getBlacklistedFiles();
    for (const auto& d : list.getTypes())
        known.add (d.pluginFormatName == ClapPluginFormat::getFormatName() ? ClapPluginFormat::pathFromIdentifier (d.fileOrIdentifier) : d.fileOrIdentifier);
    for (const auto& f : folders)
        for (const auto& file : pluginFiles (f))
            if (known.contains (file.getFullPathName()) || (f.format == "LV2" && list.getNumTypes() > 0))   // an LV2 is listed by its URI, not its file: a list with any plugins has had its LV2s scanned
                o->setProperty (file.getFullPathName(), true);
    return var (o);
}

// The folders' contents, as names: a change means something was installed or removed.
String PluginWatch::signature() const
{
    String s;
    for (const auto& f : folders)
    {
        s << f.dir.getFullPathName() << '\n';
        for (const auto& child : pluginFiles (f)) s << child.getFullPathName() << '\n';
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
            status (tr ("Looking at the plugins on this computer: {now}... Each can be added once it is done.",
                        { { "now", sc.getFormatName() + " " + String ((int) (sc.getProgress() * 100.0)) + "%"
                                       + (sc.getCurrentFile().isNotEmpty() ? ", " + File (sc.getCurrentFile()).getFileNameWithoutExtension() : String()) } }));
        return;
    }
    if (folders.isEmpty()) return;
    const auto now = Time::getMillisecondCounterHiRes();
    const auto sig = signature();
    if (sig != lastSignature) { lastSignature = sig; changedAt = now; return; }
    if (now - changedAt < kStillForMs) return;
    if (host.getScanner().isScanning()) return;
    pending = formatsToScan (record, folders);
    if (pending.isEmpty()) return;
    namesBefore.clear();
    for (const auto& d : host.getKnownPlugins().getTypes()) namesBefore.add (d.name);
    scanning = true;
    status (firstTime ? tr ("Looking at the plugins on this computer, once; each can be added as it is found. This takes a few minutes with many plugins.")
                      : tr ("New plugins were installed ({formats}): StageRig is looking at them. They can be added once it is done.", { { "formats", pending.joinIntoString (", ") } }));
    scanNext();
}

void PluginWatch::noteSeen (const String& format)
{
    if (auto* o = record.getDynamicObject())
        for (const auto& f : folders)
            if (f.format == format)
                for (const auto& file : pluginFiles (f)) o->setProperty (file.getFullPathName(), true);
    recordFile (settingsFolder).replaceWithText (JSON::toString (record));
}

void PluginWatch::scanNext()
{
    while (! pending.isEmpty())
    {
        const auto name = pending[0];
        pending.remove (0);
        for (auto* format : host.getFormatManager().getFormats())
            if (format->getName() == name && host.getScanner().startScan (*format, host.getScanPaths (*format)))
                return;
    }
    scanning = false;
    firstTime = false;
    StringArray added;
    for (const auto& d : host.getKnownPlugins().getTypes())
        if (! namesBefore.contains (d.name)) added.addIfNotAlreadyThere (d.name);
    if (added.isEmpty())
        status (tr ("Looked at the new plugin files: none loaded. Plugins... lists what was tried."));
    else if (added.size() > 6)
        status (tr ("Ready to add: {n} plugins, {names} and more, now in + Add instrument... and + Add effect...", { { "n", String (added.size()) }, { "names", added[0] + ", " + added[1] + ", " + added[2] } }));
    else
        status (trn (added.size(), "Ready to add: {names} is now in + Add instrument... and + Add effect...", "Ready to add: {names} are now in + Add instrument... and + Add effect...", { { "names", added.joinIntoString (", ") } }));
    lastSignature = signature();
    changedAt = Time::getMillisecondCounterHiRes();
}

void PluginWatch::changeListenerCallback (ChangeBroadcaster*)
{
    if (! scanning || host.getScanner().isScanning()) return;
    noteSeen (host.getScanner().getFormatName());     // this format's folders, as they are now, are looked at
    scanNext();
}

} // namespace perf
