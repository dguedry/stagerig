#pragma once

#include <juce_core/juce_core.h>
#include "ExecutablePath.h"

namespace perf::Autostart
{

/** StageRig started by the desktop when the player logs in: the desktops'
    common way, a file in ~/.config/autostart (the XDG autostart
    specification), read by GNOME, KDE, Cinnamon, MATE, XFCE and the rest.
    With the computer set to log in by itself (its own Users settings), it is
    switched on and StageRig is up: an appliance. Nothing here needs the
    administrator's password, and deleting the file undoes it. */
inline juce::File file()
{
    const auto config = juce::SystemStats::getEnvironmentVariable ("XDG_CONFIG_HOME", {});
    const auto base = config.isNotEmpty() && juce::File::isAbsolutePath (config)
                          ? juce::File (config)
                          : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".config");
    return base.getChildFile ("autostart/io.github.dguedry.StageRig.desktop");
}

/** The file as it should read for this program: started by its full path, so a copy built by hand starts itself and not another. */
inline juce::String contents (const juce::File& program)
{
    return "[Desktop Entry]\nType=Application\nName=StageRig\nComment=Starts StageRig when you log in (Options > StageRig in StageRig turns this off)\n"
           "Exec=\"" + program.getFullPathName().replace ("\\", "\\\\").replace ("\"", "\\\"") + "\"\n"
           "Icon=stagerig\nTerminal=false\nX-GNOME-Autostart-enabled=true\n";
}

inline bool isOn()
{
    const auto f = file();
    return f.existsAsFile() && ! f.loadFileAsString().containsIgnoreCase ("Hidden=true");
}

/** False when the file could not be written or removed. */
inline bool set (bool on)
{
    const auto f = file();
    if (! on) return ! f.exists() || f.deleteFile();
    return f.getParentDirectory().createDirectory().wasOk() && f.replaceWithText (contents (executableFile()), false, false, "\n");      // plain line ends: the desktops refuse the others
}

} // namespace perf::Autostart
