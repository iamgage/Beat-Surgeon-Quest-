#include "Config.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "main.hpp"

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/prettywriter.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h"

namespace Surgeon {
    Config config;

    static constexpr char const* Folder = "/sdcard/ModData/com.beatgames.beatsaber/Configs";
    static std::string File() { return std::string(Folder) + "/beat-surgeon.json"; }

    Config::Config() {
        for (int i = 0; i < CommandCount; i++) {
            on[i] = Commands[i].on;
            cooldown[i] = Commands[i].cooldown;
            cost[i] = 500;
        }
    }

    void Config::Load() {
        std::ifstream in(File());
        if (!in)
            return;
        std::stringstream text;
        text << in.rdbuf();
        rapidjson::Document d;
        d.Parse(text.str().c_str());
        if (d.HasParseError() || !d.IsObject())
            return;
        auto flag = [&](std::string const& key, bool& to) {
            auto it = d.FindMember(key.c_str());
            if (it != d.MemberEnd() && it->value.IsBool())
                to = it->value.GetBool();
        };
        auto word = [&](char const* key, std::string& to) {
            auto it = d.FindMember(key);
            if (it != d.MemberEnd() && it->value.IsString())
                to = it->value.GetString();
        };
        word("channel", channel);
        word("bombName", bombName);
        word("bombFont", bombFont);
        word("explosionStyle", explosionStyle);
        word("raidCutStyle", raidCutStyle);
        auto number = [&](char const* key, int& to, int least, int most) {
            auto it = d.FindMember(key);
            if (it != d.MemberEnd() && it->value.IsInt())
                to = std::clamp(it->value.GetInt(), least, most);
        };
        number("effectSeconds", effectSeconds, 5, 120);
        number("flashPower", flashPower, 1, 200);
        number("flashHold", flashHold, 0, 10);
        number("flashFade", flashFade, 1, 10);
        number("textSeconds", textSeconds, 2, 15);
        number("ghostLead", ghostLead, 0, 100);
        number("disappearLead", disappearLead, 0, 100);
        number("integrationPort", integrationPort, 1024, 65535);
        flag("connect", connect);
        flag("showName", showName);
        flag("speedExclusive", speedExclusive);
        flag("everyone", everyone);
        flag("vips", vips);
        flag("subs", subs);
        flag("protectRanked", protectRanked);
        flag("beatLeader", beatLeader);
        flag("scoreSaber", scoreSaber);
        flag("accSaber", accSaber);
        flag("bitEffects", bitEffects);
        flag("subEffects", subEffects);
        flag("followEffects", followEffects);
        flag("raidEffects", raidEffects);
        flag("replies", replies);
        flag("multiplayerEffects", multiplayerEffects);
        flag("integrationApi", integrationApi);
        flag("ownRewards", ownRewards);
        flag("outline", outline);
        for (int i = 0; i < CommandCount; i++) {
            std::string key = Commands[i].key;
            bool enabled = on[i];
            flag(key, enabled);
            on[i] = enabled;
            auto it = d.FindMember((key + "Cooldown").c_str());
            if (it != d.MemberEnd() && it->value.IsInt())
                cooldown[i] = std::clamp(it->value.GetInt(), 0, 600);
            flag(key + "Points", points[i]);
            it = d.FindMember((key + "Cost").c_str());
            if (it != d.MemberEnd() && it->value.IsInt())
                cost[i] = std::clamp(it->value.GetInt(), 1, 1000000);
        }
        // Before 1.2.3 !notecolor followed the rainbow switch, so it stays off for those who had that off
        noteColor = on[Rainbow];
        flag("noteColor", noteColor);
        flag("twoColors", twoColors);
    }

    void Config::Save() const {
        rapidjson::StringBuffer buffer;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> w(buffer);
        w.StartObject();
        w.Key("channel"); w.String(channel.c_str());
        w.Key("bombName"); w.String(bombName.c_str());
        w.Key("bombFont"); w.String(bombFont.c_str());
        w.Key("explosionStyle"); w.String(explosionStyle.c_str());
        w.Key("raidCutStyle"); w.String(raidCutStyle.c_str());
        auto flag = [&](std::string const& key, bool value) { w.Key(key.c_str()); w.Bool(value); };
        flag("connect", connect);
        flag("showName", showName);
        flag("speedExclusive", speedExclusive);
        flag("everyone", everyone);
        flag("vips", vips);
        flag("subs", subs);
        flag("protectRanked", protectRanked);
        flag("beatLeader", beatLeader);
        flag("scoreSaber", scoreSaber);
        flag("accSaber", accSaber);
        flag("bitEffects", bitEffects);
        flag("subEffects", subEffects);
        flag("followEffects", followEffects);
        flag("raidEffects", raidEffects);
        flag("replies", replies);
        flag("multiplayerEffects", multiplayerEffects);
        flag("integrationApi", integrationApi);
        flag("ownRewards", ownRewards);
        flag("outline", outline);
        flag("noteColor", noteColor);
        flag("twoColors", twoColors);
        auto number = [&](char const* key, int value) { w.Key(key); w.Int(value); };
        number("effectSeconds", effectSeconds);
        number("flashPower", flashPower);
        number("flashHold", flashHold);
        number("flashFade", flashFade);
        number("textSeconds", textSeconds);
        number("ghostLead", ghostLead);
        number("disappearLead", disappearLead);
        number("integrationPort", integrationPort);
        for (int i = 0; i < CommandCount; i++) {
            flag(Commands[i].key, on[i]);
            w.Key((std::string(Commands[i].key) + "Cooldown").c_str());
            w.Int(cooldown[i]);
            flag(std::string(Commands[i].key) + "Points", points[i]);
            w.Key((std::string(Commands[i].key) + "Cost").c_str());
            w.Int(cost[i]);
        }
        w.EndObject();
        std::error_code error;
        std::filesystem::create_directories(Folder, error);
        std::ofstream out(File(), std::ios::trunc);
        out << buffer.GetString();
        if (!out)
            logger.warn("Could not save the settings");
    }
}
