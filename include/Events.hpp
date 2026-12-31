#pragma once

#include <map>
#include <optional>
#include <string>

// Bits, subscriptions, follows and raids. The effects are free for every channel, like on PC.
namespace Surgeon::Events {
    enum class Kind { Bits, Sub, Follow, Raid };
    struct Event {
        Kind kind;
        std::string text; // shown in front of the player, may be empty
        int count = 0;    // bits, sparkling notes or raiders
    };

    Event Bits(int amount, std::string const& name = "");
    Event Follow(std::string const& name);
    Event Raid(std::string const& name, int viewers);
    // A Twitch notice about a sub, resub, gift or raid. Empty for anything else.
    std::optional<Event> Read(std::map<std::string, std::string> const& tags);

    // Main thread only. Waits for the next unranked map when it can't be shown now.
    void Add(Event event);
    // Shows it right away, false when that isn't possible
    bool Play(Event const& event);
    void Tick();

    // How many notes sparkle for this many bits, and which of the five looks (0 to 4) they get
    int BitNotes(int amount);
    int BitLook(int amount);
}
