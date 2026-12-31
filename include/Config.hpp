#pragma once

#include <array>
#include <string>
#include <string_view>

namespace Surgeon {
    enum Command { Rainbow, Disappear, Ghost, Bomb, Faster, SuperFast, Slower, Flashbang, CommandCount };

    struct CommandInfo { char const* key; char const* label; char const* hint; bool on; int cooldown; };
    // Same defaults as Beat Surgeon on PC
    inline constexpr std::array<CommandInfo, CommandCount> Commands{{
        {"rainbow", "Rainbow", "!rainbow", true, 60},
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
        bool noteColor = true;      // !notecolor, has its own switch
        bool twoColors = true;      // !notecolor needs two colors you can tell apart
        bool showName = true;       // the viewer's name under a !bmsg text
        bool speedExclusive = true; // one speed effect at a time
        bool everyone = true, vips = false, subs = false;
        bool protectRanked = true, beatLeader = true, scoreSaber = true, accSaber = true;
        bool bitEffects = false, subEffects = false, followEffects = false, raidEffects = false;
        bool replies = true; // write in chat, when signed in
        bool multiplayerEffects = true;
        bool ownRewards = false; // the rewards 1.1.0 shared with the PC mod have been switched off
        bool integrationApi = false; // off until the player turns it on
        int integrationPort = 47832;
        std::string bombFont = "Default";
        std::string explosionStyle = "Sparks";
        std::string raidCutStyle = "Default";
        bool outline = false;
        int effectSeconds = 30;
        int flashPower = 90, flashHold = 1, flashFade = 3;
        int textSeconds = 5;
        int ghostLead = 15, disappearLead = 30; // hundredths of a second before the hit

        Config();
        void Load();
        void Save() const;
    };
    extern Config config;
}
