#pragma once

#include <memory>

#include <juce_osc/juce_osc.h>
#include <functional>
#include <map>
#include <vector>
#include "Engine.h"

namespace perf
{

/** OSC: the rig played from TouchOSC, Open Stage Control, a lighting desk or
    anything else that speaks Open Sound Control on the network. It takes the
    same orders the tablet gives -- a song, a part, a sound, play and stop, a
    knob of the sound's panel -- and a controller or a note into an input as if
    the keyboard had sent it, so every MIDI mapping can be worked from OSC too.

    What is playing goes back out to the controller's address, when one is
    given: the song, the part, every input's sound, the tempo, so a layout
    can show it. Only what changed is sent, a few times a second.

    Numbers are as StageRig shows them: songs, set lists, parts and inputs
    from 1, sounds from 000. A button that sends 1 on press and 0 on release
    acts on the press only. Lives on the message thread; the receiver calls
    back there, so the engine is used directly. */
class OscControl : private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>,
                   private juce::Timer
{
public:
    static constexpr int defaultPort = 9000, defaultReplyPort = 9001;

    explicit OscControl (Engine&);
    ~OscControl() override;

    /** Listens on `port`, telling what is playing to `replyHost` on `replyPort`
        (no host: nothing is sent back). Says what went wrong, or nothing. */
    juce::String start (int port, int replyPort, const juce::String& replyHost);
    void stop();
    bool isRunning() const { return running; }
    int getPort() const    { return port; }

    /** Does what one message says, as if it had arrived: for tests, and the
        receiver's own callback. Returns false for an address it does not know. */
    bool handle (const juce::OSCMessage&);

    /** A knob of a sound's panel was turned from OSC: a change to save. */
    std::function<void()> onEdited;

    /** The addresses, one per line with what each does: for the window and the manual. */
    static juce::String addressList();

    /** Every value sent again, changed or not (also /stagerig/refresh). */
    void sendAll()  { last.clear(); sendChanges(); }

    /** For tests: what would be sent now that differs from the last time,
        and remembers it as sent. */
    std::vector<juce::OSCMessage> takeChanges();

private:
    void oscMessageReceived (const juce::OSCMessage&) override;
    void oscBundleReceived (const juce::OSCBundle&) override;
    void timerCallback() override { sendChanges(); }
    void sendChanges();
    void bundle (const juce::OSCBundle&);

    int inputFrom (const juce::OSCArgument&) const;

    Engine& engine;
    /* Sockets of our own, closed in every program StageRig starts: left to
       JUCE, a plugin's host process started later kept the port open, and
       OSC turned off and on again found its own port taken. */
    std::unique_ptr<juce::DatagramSocket> listenSocket, sendSocket;
    juce::OSCReceiver receiver;
    juce::OSCSender sender;
    bool running = false, senderReady = false;
    int port = 0, replyPort = 0;
    juce::String replyHost;
    std::map<juce::String, juce::String> last;   // address -> what was last sent there, as text
};

} // namespace perf
