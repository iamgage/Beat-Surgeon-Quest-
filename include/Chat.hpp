#pragma once

#include <string>

#include "Config.hpp"
#include "Twitch.hpp"

namespace Surgeon::Chat {
    // Main thread only
    void Handle(Twitch::Message const& message);
    // Every frame of a map, starts the next command that waits
    void Tick();
    // The map is over, so nothing waits for it any more
    void Forget();
    // Something bought with channel points. Empty when it started, otherwise why not.
    std::string Redeem(Command which, std::string const& user);
    // Set by moderators with !surgeon disable, until !surgeon enable or a restart
    bool Paused();
    void SetPaused(bool paused);
}
