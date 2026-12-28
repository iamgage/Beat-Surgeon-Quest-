#pragma once

#include <array>
#include <string>
#include <string_view>

namespace Surgeon {
    enum Command { Rainbow, Disappear, Ghost, Bomb, Faster, SuperFast, Slower, Flashbang, CommandCount };

    struct CommandInfo { char const* key; char const* label; char const* hint; bool on; int cooldown; };
    // Same defaults as Beat Surgeon on PC
    inline constexpr std::array<CommandInfo, CommandCount> Commands{{
        {"rainbow", "Rainbow and note color", "!rainbow and !notecolor <left> <right>", true, 60},
        {"disappear", "Disappearing arrows", "!disappear", true, 60},
        {"ghost", "Ghost notes", "!ghost", true, 60},
        {"bomb", "Bomb", "!bomb and !bmsg <text>", true, 1},
        {"faster", "Faster song", "!faster, 20% faster. Turns scores off for that play", false, 60},
        {"superfast", "Super fast song", "!superfast, 50% faster. Turns scores off for that play", false, 60},
        {"slower", "Slower song", "!slower, 15% slower. Turns scores off for that play", true, 60},
        {"flashbang", "Flashbang", "!flashbang. A bright white flash of the lights", true, 60},
    }};

    struct Config {
        std::string channel;
        bool connect = true;
        std::array<bool, CommandCount> on;
        std::array<int, CommandCount> cooldown;
        std::array<bool, CommandCount> points{}; // can be redeemed with channel points
        std::array<int, CommandCount> cost;
        std::string bombName = "bomb";
        bool showName = true;       // the viewer's name under a !bmsg text
        bool speedExclusive = true; // one speed effect at a time
        bool everyone = true, vips = false, subs = false;
        bool protectRanked = true, beatLeader = true, scoreSaber = true, accSaber = true;
        bool bitEffects = true, subEffects = true, followEffects = true, raidEffects = true;
        bool ownRewards = false; // the channel point rewards have moved to this mod's own names
        bool replies = true; // write in chat, when signed in

        Config();
        void Load();
        void Save() const;
    };
    extern Config config;
}
