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
        flag("ownRewards", ownRewards);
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
    }

    void Config::Save() const {
        rapidjson::StringBuffer buffer;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> w(buffer);
        w.StartObject();
        w.Key("channel"); w.String(channel.c_str());
        w.Key("bombName"); w.String(bombName.c_str());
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
        flag("ownRewards", ownRewards);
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
