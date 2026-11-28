#include "PluginInstall.h"
#include "PluginHost.h"

namespace perf
{
using namespace juce;

namespace
{
    /** Scans the formats one after another, then calls done and goes away. */
    struct ScanThenDone : private ChangeListener
    {
        ScanThenDone (PluginHost& h, StringArray f, String out, std::function<void (bool, String)> d)
            : host (h), formats (std::move (f)), output (std::move (out)), done (std::move (d))
        {
            host.getScanner().addChangeListener (this);
            next();
        }
        ~ScanThenDone() override { host.getScanner().removeChangeListener (this); }

        void next()
        {
            while (! formats.isEmpty())
            {
                const auto name = formats[0];
                formats.remove (0);
                for (auto* f : host.getFormatManager().getFormats())
                    if (f->getName() == name && host.getScanner().startScan (*f, host.getScanPaths (*f))) return;
            }
            auto d = done;
            auto o = output;
            MessageManager::callAsync ([d, o] { d (true, o); });
            delete this;
        }

        void changeListenerCallback (ChangeBroadcaster*) override
        {
            if (! host.getScanner().isScanning()) next();
        }

        PluginHost& host;
        StringArray formats;
        String output;
        std::function<void (bool, String)> done;
    };
}

void PluginInstall::installAndScan (PluginHost& host, const StringArray& packages, const StringArray& formats,
                                    std::function<void (bool, String)> done)
{
    install (packages, [&host, formats, done] (bool ok, String output)
    {
        if (! ok) { done (false, output); return; }
        new ScanThenDone (host, formats, output, done);      // deletes itself when the scans are over
    });
}

} // namespace perf
