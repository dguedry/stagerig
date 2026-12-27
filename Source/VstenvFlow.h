#pragma once

#include "PluginInstall.h"
#include "I18n.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace perf
{

/** The one way to Windows plugins from StageRig: opens VST Environment, or
    offers to install it first. `status` is told what is happening, on the
    message thread; the window that asked may be gone by then, so it must
    hold itself through a SafePointer. */
inline void openOrInstallVstenv (std::function<void (const juce::String&)> status)
{
    using namespace juce;
    if (PluginInstall::vstenvInstalled())
    {
        status (PluginInstall::openVstenv() ? tr ("VST Environment is opening. The Windows plugins it installs appear in StageRig by themselves, a moment after.")
                                            : tr ("Could not start VST Environment: open it from your app menu."));
        return;
    }
    auto* w = new AlertWindow (tr ("Install VST Environment?"),
                               tr ("Windows plugins need VST Environment (vstenv): a separate free app that installs them, from their makers' own "
                                   "installers and apps, and makes them appear in StageRig.") + "\n\n"
                               + (PluginInstall::hasFlatpak() ? tr ("It is a download of around a gigabyte, into your home folder. Nothing in StageRig changes.")
                                                              : tr ("Flatpak is installed first, for which the system asks your password; then the app, "
                                                                    "a download of around a gigabyte, into your home folder. Nothing in StageRig changes.")), MessageBoxIconType::QuestionIcon);
    w->addButton (tr ("Install"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([w, status] (int r)
    {
        std::unique_ptr<AlertWindow> owned (w);
        if (r != 1) return;
        status (tr ("Installing VST Environment... a few minutes. StageRig keeps working meanwhile."));
        PluginInstall::installVstenv ([status] (bool ok, String output)
        {
            if (! ok) { status (tr ("VST Environment was not installed: {why}", { { "why", output.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 160) } })); return; }
            status (PluginInstall::openVstenv() ? tr ("VST Environment is installed and opening. Set it up there; the plugins it installs appear in StageRig by themselves.")
                                                : tr ("VST Environment is installed: open it from your app menu."));
        });
    }), false);
}

} // namespace perf
