#pragma once

#include <string>

#include "Config.hpp"
#include "Twitch.hpp"

namespace Surgeon::Chat {
    // Main thread only
    void Handle(Twitch::Message const& message);
    // A command the Multiplayer+ host already accepted. Skips the local permission check.
    void ApplySynced(Twitch::Message const& message);
    // Integration API and other trusted callers. Empty when it started.
    std::string Invoke(Twitch::Message const& message, bool respectChatPermissions);
    // Runs at most 3 queued commands a second. Main thread only.
    void Tick();
    // Something bought with channel points. Empty when it started, otherwise why not.
    std::string Redeem(Command which, std::string const& user);
    // Set by moderators with !surgeon disable, until !surgeon enable or a restart
    // Turns a command on or off everywhere: chat, channel points, and what is running right now
    void Switch(Command which, bool on);
    // The same for !notecolor, which has no channel point reward
    void SwitchNoteColor(bool on);
    // The last command someone used and why it did or didn't start. Empty before the first one.
    std::string Last();
    bool Paused();
    void SetPaused(bool paused);
}
