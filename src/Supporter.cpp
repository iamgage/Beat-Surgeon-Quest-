#include "Supporter.hpp"

#include <cctype>
#include <vector>

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"

extern "C" {
#include "ed25519/ed25519.h"
}

namespace Surgeon::Supporter {
    namespace {
        // Beat Surgeon's public key, the same one as in the PC mod
        constexpr char const* Key = "UoawyekLLTw2ilbTqqNCeBwomcldgUN-oq_VmDydyD4";

        std::string Decode(std::string const& text) {
            static std::string const letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
            std::string out;
            uint32_t bits = 0;
            int count = 0;
            for (char c : text) {
                auto value = letters.find(c);
                if (value == std::string::npos)
                    return "";
                bits = (bits << 6) | (uint32_t) value;
                if ((count += 6) >= 8)
                    out += (char) (bits >> (count -= 8));
            }
            return out;
        }
    }

    Pass Read(std::string const& token, std::string const& userId) {
        auto first = token.find('.'), second = token.find('.', first == std::string::npos ? first : first + 1);
        if (first == std::string::npos || second == std::string::npos || userId.empty())
            return {};
        auto signedPart = token.substr(0, second), signature = Decode(token.substr(second + 1)), key = Decode(Key);
        if (signature.size() != 64 || key.size() != 32)
            return {};
        auto bytes = [](std::string const& s) { return reinterpret_cast<unsigned char const*>(s.data()); };
        rapidjson::Document header, pass;
        header.Parse(Decode(token.substr(0, first)).c_str());
        if (header.HasParseError() || !header.IsObject() || !header.HasMember("alg") || !header["alg"].IsString() || std::string(header["alg"].GetString()) != "EdDSA")
            return {};
        if (!ed25519_verify(bytes(signature), bytes(signedPart), signedPart.size(), bytes(key)))
            return {};
        pass.Parse(Decode(token.substr(first + 1, second - first - 1)).c_str());
        if (pass.HasParseError() || !pass.IsObject() || !pass.HasMember("sub") || !pass.HasMember("exp") || !pass.HasMember("tier") || !pass["exp"].IsInt64() || !pass["tier"].IsInt())
            return {};
        auto& sub = pass["sub"];
        if ((sub.IsString() ? std::string(sub.GetString()) : sub.IsInt64() ? std::to_string(sub.GetInt64()) : "") != userId)
            return {};
        // a pass for another service, like Patreon, is not a pass for this Twitch account
        if (auto provider = pass.FindMember("provider"); provider != pass.MemberEnd() && !provider->value.IsNull()) {
            std::string name = provider->value.IsString() ? provider->value.GetString() : "?";
            for (auto& c : name)
                c = (char) std::tolower((unsigned char) c);
            if (!name.empty() && name != "twitch")
                return {};
        }
        int tier = pass["tier"].GetInt();
        return tier < 0 || tier > 3 ? Pass{} : Pass{tier, pass["exp"].GetInt64()};
    }
}
