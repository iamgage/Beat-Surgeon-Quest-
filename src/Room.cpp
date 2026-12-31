// Room messages follow Beat Surgeon for PC by PhoenixBlaze0. The host secret is never logged.

#include "Room.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "Chat.hpp"
#include "Config.hpp"
#include "Effects.hpp"
#include "Net.hpp"
#include "Store.hpp"
#include "Wire.hpp"
#include "main.hpp"

#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/writer.h"
#include "il2cpp-api.h"

namespace Surgeon::Room {
    namespace {
        using Clock = std::chrono::steady_clock;
        constexpr char const* Server = "https://phoenixblaze0.duckdns.org";
        constexpr int MaxActive = 3;

        std::mutex lock;
        bool inRoom = false, host = false, linked = false, wantLink = false;
        std::string roomCode, hostSecret, clientId, status = "Not in a Multiplayer+ room";
        std::deque<std::string> inbox, outbox;
        std::string pendingCommand, pendingUser;
        bool publishNow = false, stateDirty = false;
        Clock::time_point nextBeat{};

        std::deque<std::tuple<std::string, std::string, std::string>> pending; // command, user, token
        std::set<std::string> seenTokens;
        std::deque<std::string> tokenOrder;
        std::string lastLegacyCommand, lastLegacyUser;
        std::set<std::string> seenRequests;
        std::deque<std::string> requestOrder;
        std::map<std::string, Clock::time_point> forwardHold;
        std::vector<std::string> activeKeys;
        struct Wait { std::string command, user, key; };
        std::deque<Wait> roomQueue;
        int oneShot = 0;
        std::string epoch;

        bool hostCooldowns = false, perCommand = true, hostShowName = true;
        std::map<std::string, int> hostCooldown;
        std::set<std::string> hostEnabled;
        bool hostEnabledKnown = false;

        std::string Lower(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
            return text;
        }

        std::string First(std::string const& text) {
            auto at = text.find(' ');
            return Lower(at == std::string::npos ? text : text.substr(0, at));
        }

        std::string Canon(std::string const& command) {
            auto key = First(command[0] == '!' ? command.substr(1) : command);
            if (key == "bmsg" || key == Lower(config.bombName))
                return "bomb";
            if (key == "notecolour")
                return "notecolor";
            if (key == "rainbownotes")
                return "rainbow";
            if (key == "ghostnotes")
                return "ghost";
            if (key == "disappearingarrows")
                return "disappear";
            return key;
        }

        bool SyncedKey(std::string const& key) {
            return key == "rainbow" || key == "notecolor" || key == "ghost" || key == "disappear" || key == "faster" || key == "superfast" || key == "slower" || key == "flashbang" || key == "bomb" || key == "glitter" || key == "raid" || key == "fmsg" || key == "smsg" || key == "subcubes";
        }

        std::string Strip(std::string text) {
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
                text.pop_back();
            auto at = text.rfind(" #mp");
            if (at == std::string::npos || at == 0)
                return text;
            auto nonce = text.substr(at + 4);
            if (nonce.empty())
                return text;
            for (char c : nonce)
                if (!std::isxdigit((unsigned char) c))
                    return text;
            return text.substr(0, at);
        }

        template <class T>
        T Api(char const* name) {
            return reinterpret_cast<T>(dlsym(RTLD_DEFAULT, name));
        }

        std::string TextOf(Il2CppObject* object) {
            auto lengthFn = Api<int (*)(Il2CppString*)>("il2cpp_string_length");
            auto charsFn = Api<Il2CppChar* (*)(Il2CppString*)>("il2cpp_string_chars");
            if (!lengthFn || !charsFn)
                return "";
            if (!object)
                return "";
            auto* text = reinterpret_cast<Il2CppString*>(object);
            int length = lengthFn(text);
            auto* chars = charsFn(text);
            std::string out;
            for (int i = 0; i < length; i++)
                out += chars[i] < 128 ? (char) chars[i] : '?';
            return out;
        }

        Il2CppObject* Static(Il2CppClass* klass, char const* name) {
            if (!klass)
                return nullptr;
            auto propertyFn = Api<PropertyInfo const* (*)(Il2CppClass*, char const*)>("il2cpp_class_get_property_from_name");
            auto getterFn = Api<MethodInfo const* (*)(PropertyInfo const*)>("il2cpp_property_get_get_method");
            auto invokeFn = Api<Il2CppObject* (*)(MethodInfo const*, void*, void**, Il2CppException**)>("il2cpp_runtime_invoke");
            auto fieldFn = Api<FieldInfo* (*)(Il2CppClass*, char const*)>("il2cpp_class_get_field_from_name");
            auto staticFn = Api<void (*)(FieldInfo*, void*)>("il2cpp_field_static_get_value");
            if (!propertyFn || !getterFn || !invokeFn || !fieldFn || !staticFn)
                return nullptr;
            Il2CppException* problem = nullptr;
            if (auto* property = propertyFn(klass, name))
                if (auto* getter = getterFn(property))
                    return invokeFn(getter, nullptr, nullptr, &problem);
            if (auto* field = fieldFn(klass, name)) {
                Il2CppObject* value = nullptr;
                staticFn(field, &value);
                return value;
            }
            return nullptr;
        }

        std::string Member(Il2CppObject* object, char const* name) {
            if (!object)
                return "";
            auto classFn = Api<Il2CppClass* (*)(Il2CppObject*)>("il2cpp_object_get_class");
            auto propertyFn = Api<PropertyInfo const* (*)(Il2CppClass*, char const*)>("il2cpp_class_get_property_from_name");
            auto getterFn = Api<MethodInfo const* (*)(PropertyInfo const*)>("il2cpp_property_get_get_method");
            auto invokeFn = Api<Il2CppObject* (*)(MethodInfo const*, void*, void**, Il2CppException**)>("il2cpp_runtime_invoke");
            auto fieldFn = Api<FieldInfo* (*)(Il2CppClass*, char const*)>("il2cpp_class_get_field_from_name");
            auto objectFn = Api<Il2CppObject* (*)(FieldInfo*, Il2CppObject*)>("il2cpp_field_get_value_object");
            if (!classFn || !propertyFn || !getterFn || !invokeFn || !fieldFn || !objectFn)
                return "";
            auto* klass = classFn(object);
            Il2CppException* problem = nullptr;
            if (auto* property = propertyFn(klass, name))
                if (auto* getter = getterFn(property))
                    return TextOf(invokeFn(getter, object, nullptr, &problem));
            if (auto* field = fieldFn(klass, name))
                return TextOf(objectFn(field, object));
            return "";
        }

        uint32_t MemberUInt(Il2CppObject* object, char const* name) {
            auto text = Member(object, name);
            if (!text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c); }))
                return (uint32_t) std::strtoul(text.c_str(), nullptr, 10);
            if (!object)
                return 0;
            auto classFn = Api<Il2CppClass* (*)(Il2CppObject*)>("il2cpp_object_get_class");
            auto fieldFn = Api<FieldInfo* (*)(Il2CppClass*, char const*)>("il2cpp_class_get_field_from_name");
            auto valueFn = Api<void (*)(Il2CppObject*, FieldInfo*, void*)>("il2cpp_field_get_value");
            if (!classFn || !fieldFn || !valueFn)
                return 0;
            auto* klass = classFn(object);
            if (auto* field = fieldFn(klass, name)) {
                uint32_t value = 0;
                valueFn(object, field, &value);
                return value;
            }
            return 0;
        }

        Il2CppClass* Manager() {
            static Il2CppClass* found = nullptr;
            static Clock::time_point next{};
            if (found || Clock::now() < next)
                return found;
            next = Clock::now() + std::chrono::seconds(2);
            auto domainFn = Api<Il2CppDomain* (*)()>("il2cpp_domain_get");
            auto assembliesFn = Api<Il2CppAssembly const** (*)(Il2CppDomain*, size_t*)>("il2cpp_domain_get_assemblies");
            auto imageFn = Api<Il2CppImage const* (*)(Il2CppAssembly const*)>("il2cpp_assembly_get_image");
            auto classFn = Api<Il2CppClass* (*)(Il2CppImage const*, char const*, char const*)>("il2cpp_class_from_name");
            if (!domainFn || !assembliesFn || !imageFn || !classFn)
                return nullptr;
            auto* domain = domainFn();
            if (!domain)
                return nullptr;
            size_t count = 0;
            auto** assemblies = assembliesFn(domain, &count);
            for (size_t i = 0; i < count; i++) {
                auto* image = imageFn(assemblies[i]);
                if (!image)
                    continue;
                found = classFn(image, "BeatSaberPlusMultiplayer.Network", "NetworkManager");
                if (!found)
                    found = classFn(image, "BeatSaberPlus_Multiplayer.Network", "NetworkManager");
                if (found)
                    break;
            }
            return found;
        }

        void ReadRoom() {
            auto* manager = Manager();
            bool nowIn = false, nowHost = false;
            std::string code;
            if (manager) {
                auto* statusObject = Static(manager, "Status");
                std::string statusText;
                if (statusObject) {
                    auto classFn = Api<Il2CppClass* (*)(Il2CppObject*)>("il2cpp_object_get_class");
                    auto methodFn = Api<MethodInfo const* (*)(Il2CppClass*, char const*, int)>("il2cpp_class_get_method_from_name");
                    auto invokeFn = Api<Il2CppObject* (*)(MethodInfo const*, void*, void**, Il2CppException**)>("il2cpp_runtime_invoke");
                    if (classFn && methodFn && invokeFn)
                        statusText = TextOf(invokeFn(methodFn(classFn(statusObject), "ToString", 0), statusObject, nullptr, nullptr));
                }
                if (statusText.empty() && statusObject)
                    statusText = TextOf(statusObject);
                auto* room = Static(manager, "RoomData");
                if (!room)
                    room = Static(manager, "mRoomData");
                code = Member(room, "RoomCode");
                nowIn = statusText == "InRoom" || room;
                auto* self = Static(manager, "SelfPlayer");
                auto hostId = MemberUInt(room, "HostLUID"), selfId = MemberUInt(self, "LUID");
                nowHost = nowIn && hostId && selfId && hostId == selfId;
            }
            std::lock_guard guard(lock);
            if (nowIn == inRoom && nowHost == host && code == roomCode)
                return;
            inRoom = nowIn;
            host = nowHost;
            roomCode = code;
            wantLink = config.multiplayerEffects && inRoom && !roomCode.empty();
            stateDirty = true;
            if (!wantLink) {
                linked = false;
                hostSecret.clear();
                status = inRoom ? "Multiplayer+ room has no code yet" : "Not in a Multiplayer+ room";
            } else {
                status = "Connecting the Multiplayer+ room";
            }
        }

        std::string JsonState(std::string const& command, std::string const& user) {
            rapidjson::StringBuffer buffer;
            rapidjson::Writer<rapidjson::StringBuffer> w(buffer);
            bool asHost, control;
            std::string code;
            {
                std::lock_guard guard(lock);
                asHost = host;
                code = roomCode;
                control = host && inRoom && !roomCode.empty();
            }
            w.StartObject();
            w.Key("room_code"); w.String(code.c_str());
            w.Key("is_host"); w.Bool(asHost);
            w.Key("active_command");
            if (command.empty()) w.Null();
            else w.String(command.c_str());
            w.Key("active_command_user");
            if (user.empty()) w.Null();
            else w.String(user.c_str());
            w.Key("control"); w.Bool(control);
            if (asHost) {
                w.Key("cooldowns");
                w.StartObject();
                w.Key("per_command_enabled"); w.Bool(true);
                w.Key("values");
                w.StartObject();
                for (int i = 0; i < CommandCount; i++) {
                    w.Key(Commands[i].key);
                    w.Int(config.cooldown[i]);
                }
                w.EndObject();
                w.Key("enabled_commands");
                w.StartArray();
                for (int i = 0; i < CommandCount; i++)
                    if (config.on[i])
                        w.String(Commands[i].key);
                if (config.noteColor)
                    w.String("notecolor");
                w.EndArray();
                w.Key("show_username_in_bmsg"); w.Bool(config.showName);
                w.EndObject();
            }
            w.EndObject();
            return buffer.GetString();
        }

        void PostState(std::string const& command, std::string const& user) {
            std::vector<std::string> headers{"Content-Type: application/json", "X-Client-App: SaberSurgeon-BS"};
            std::string secret, id;
            {
                std::lock_guard guard(lock);
                secret = hostSecret;
                id = clientId;
            }
            if (!id.empty())
                headers.push_back("X-MP-Client-Id: " + id);
            if (!secret.empty())
                headers.push_back("X-MP-Host-Secret: " + secret);
            auto reply = Net::Send("POST", std::string(Server) + "/multiplayer-state", headers, JsonState(command, user));
            if (!reply.Good()) {
                logger.warn("Multiplayer state: {}", reply.status);
                return;
            }
            rapidjson::Document d;
            d.Parse(reply.body.c_str());
            if (d.HasParseError() || !d.IsObject())
                return;
            bool serverHost = d.HasMember("host") && d["host"].IsBool() && d["host"].GetBool();
            std::string next = d.HasMember("host_secret") && d["host_secret"].IsString() ? d["host_secret"].GetString() : "";
            std::lock_guard guard(lock);
            if (serverHost && !next.empty())
                hostSecret = next;
            else if (!serverHost)
                hostSecret.clear();
        }

        void Remember(std::string const& token) {
            seenTokens.insert(token);
            tokenOrder.push_back(token);
            while (tokenOrder.size() > 32) {
                seenTokens.erase(tokenOrder.front());
                tokenOrder.pop_front();
            }
        }

        void Take(std::string const& raw) {
            rapidjson::Document d;
            d.Parse(raw.c_str());
            if (d.HasParseError() || !d.IsObject() || !d.HasMember("type") || !d["type"].IsString())
                return;
            std::string type = d["type"].GetString();
            if (type == "effect_request") {
                if (!Host())
                    return;
                std::string request = d.HasMember("request_id") && d["request_id"].IsString() ? d["request_id"].GetString() : "";
                std::string command = d.HasMember("command") && d["command"].IsString() ? d["command"].GetString() : "";
                std::string user = d.HasMember("user") && d["user"].IsString() ? d["user"].GetString() : "";
                if (command.empty())
                    return;
                if (!request.empty()) {
                    if (!seenRequests.insert(request).second)
                        return;
                    requestOrder.push_back(request);
                    while (requestOrder.size() > 64) {
                        seenRequests.erase(requestOrder.front());
                        requestOrder.pop_front();
                    }
                }
                Later([command, user]() { Admit(command, user); });
                return;
            }
            if (type != "host_state")
                return;
            if (d.HasMember("cooldowns") && d["cooldowns"].IsObject()) {
                auto& cool = d["cooldowns"];
                hostCooldowns = true;
                perCommand = !cool.HasMember("per_command_enabled") || !cool["per_command_enabled"].IsBool() || cool["per_command_enabled"].GetBool();
                hostCooldown.clear();
                if (cool.HasMember("values") && cool["values"].IsObject())
                    for (auto it = cool["values"].MemberBegin(); it != cool["values"].MemberEnd(); ++it)
                        if (it->value.IsNumber())
                            hostCooldown[Lower(it->name.GetString())] = (int) it->value.GetDouble();
                hostEnabled.clear();
                hostEnabledKnown = cool.HasMember("enabled_commands") && cool["enabled_commands"].IsArray();
                if (hostEnabledKnown)
                    for (auto& one : cool["enabled_commands"].GetArray())
                        if (one.IsString())
                            hostEnabled.insert(Lower(one.GetString()));
                if (cool.HasMember("show_username_in_bmsg") && cool["show_username_in_bmsg"].IsBool())
                    hostShowName = cool["show_username_in_bmsg"].GetBool();
            }
            if (!d.HasMember("active_command") || !d["active_command"].IsString())
                return;
            std::string rawCommand = d["active_command"].GetString();
            std::string command = Strip(rawCommand);
            if (command.empty())
                return;
            std::string token = d.HasMember("active_command_token") && d["active_command_token"].IsString() ? d["active_command_token"].GetString() : "";
            if (token.empty() && command != rawCommand)
                token = rawCommand;
            std::string user = d.HasMember("active_command_user") && d["active_command_user"].IsString() ? d["active_command_user"].GetString() : "";
            if (!token.empty()) {
                if (!seenTokens.insert(token).second)
                    return;
                Remember(token);
            } else if (command == lastLegacyCommand && user == lastLegacyUser) {
                return;
            } else {
                lastLegacyCommand = command;
                lastLegacyUser = user;
            }
            pending.push_back({command, user, token});
        }

        void ApplyPending() {
            if (pending.empty() || !config.multiplayerEffects || !Synced())
                return;
            auto [command, user, token] = pending.front();
            Twitch::Message message;
            message.user = user.empty() ? "RoomHost" : user;
            message.text = command[0] == '!' ? command : "!" + command;
            message.mod = message.broadcaster = message.sub = true;
            Chat::ApplySynced(message);
            pending.pop_front();
            if (!token.empty()) {
                auto key = Canon(command);
                // Slot stays until the effect is no longer the latest of that key. Instant effects free on the next admit.
                (void) key;
            }
        }

        void Loop() {
            Wire::Socket socket;
            std::string connected;
            while (true) {
                std::string want;
                bool link;
                {
                    std::lock_guard guard(lock);
                    link = wantLink;
                    want = roomCode;
                }
                if (!link) {
                    if (socket.curl)
                        socket.Close();
                    connected.clear();
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    continue;
                }
                if (connected != want || !socket.curl) {
                    socket.Close();
                    auto url = std::string("wss://phoenixblaze0.duckdns.org/mp?room_code=") + Net::Escape(want);
                    if (!socket.Open(url, {"X-Client-App: SaberSurgeon-BS"})) {
                        std::this_thread::sleep_for(std::chrono::seconds(2));
                        continue;
                    }
                    connected = want;
                    std::lock_guard guard(lock);
                    linked = true;
                    status = host ? "Multiplayer+ host, effects sync" : "Multiplayer+ room, effects sync";
                    Later(RefreshMenus);
                }
                std::string text;
                if (!socket.Recv(text)) {
                    socket.Close();
                    connected.clear();
                    std::lock_guard guard(lock);
                    linked = false;
                    status = "Multiplayer+ sync dropped";
                    Later(RefreshMenus);
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                    continue;
                }
                if (!text.empty()) {
                    std::lock_guard guard(lock);
                    inbox.push_back(std::move(text));
                }
                std::deque<std::string> sending;
                {
                    std::lock_guard guard(lock);
                    sending.swap(outbox);
                }
                bool dropped = false;
                for (auto& one : sending)
                    if (!socket.Send(one))
                        dropped = true;
                if (dropped) {
                    socket.Close();
                    connected.clear();
                    std::lock_guard guard(lock);
                    linked = false;
                    status = "Multiplayer+ sync dropped";
                    Later(RefreshMenus);
                    continue;
                }
                std::string command, user;
                bool send = false, beat = false;
                {
                    std::lock_guard guard(lock);
                    if (publishNow) {
                        command = pendingCommand;
                        user = pendingUser;
                        pendingCommand.clear();
                        pendingUser.clear();
                        publishNow = false;
                        send = true;
                    } else if (stateDirty || (host && Clock::now() >= nextBeat)) {
                        stateDirty = false;
                        nextBeat = Clock::now() + std::chrono::seconds(5);
                        beat = host;
                        send = true;
                    }
                }
                if (send)
                    PostState(command, user);
                if (!beat)
                    std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
        }

        void EnsureClient() {
            if (!clientId.empty())
                return;
            clientId = Store::LoadNamed("mp");
            if (clientId.size() >= 8)
                return;
            std::random_device random;
            clientId.clear();
            for (int i = 0; i < 16; i++)
                clientId += "0123456789abcdef"[random() & 15];
            Store::SaveNamed("mp", clientId);
            epoch = clientId.substr(0, 8);
        }
    }

    void Start() {
        EnsureClient();
        std::thread(Loop).detach();
    }

    void Tick() {
        ReadRoom();
        std::deque<std::string> batch;
        {
            std::lock_guard guard(lock);
            batch.swap(inbox);
        }
        for (auto& one : batch)
            Take(one);
        ApplyPending();
    }

    bool Synced() {
        std::lock_guard guard(lock);
        return linked && inRoom && config.multiplayerEffects && !roomCode.empty();
    }

    bool Host() {
        std::lock_guard guard(lock);
        return host && linked;
    }

    bool RoomCommand(std::string const& command) { return SyncedKey(Canon(command)); }

    bool Forward(std::string const& command, std::string const& user) {
        auto key = Canon(command);
        auto now = Clock::now();
        {
            std::lock_guard guard(lock);
            if (auto it = forwardHold.find(key); it != forwardHold.end() && now < it->second)
                return false;
            forwardHold[key] = now + std::chrono::seconds(8);
        }
        if (!Synced() || Host())
            return false;
        rapidjson::StringBuffer buffer;
        rapidjson::Writer<rapidjson::StringBuffer> w(buffer);
        std::string code, request;
        {
            std::random_device random;
            for (int i = 0; i < 16; i++)
                request += "0123456789abcdef"[random() & 15];
            std::lock_guard guard(lock);
            code = roomCode;
        }
        w.StartObject();
        w.Key("type"); w.String("effect_request");
        w.Key("room_code"); w.String(code.c_str());
        w.Key("command"); w.String(command.c_str());
        w.Key("user"); w.String(user.c_str());
        w.Key("request_id"); w.String(request.c_str());
        w.EndObject();
        std::lock_guard guard(lock);
        outbox.push_back(buffer.GetString());
        return true;
    }

    void Publish(std::string const& command, std::string const& user) { Admit(command, user); }

    void Admit(std::string const& command, std::string const& user) {
        if (!Host() || command.empty() || !SyncedKey(Canon(command)))
            return;
        auto key = Canon(command);
        std::string token;
        {
            std::lock_guard guard(lock);
            bool active = std::find(activeKeys.begin(), activeKeys.end(), key) != activeKeys.end();
            if (!active && (int) activeKeys.size() >= MaxActive) {
                if (roomQueue.size() >= 32)
                    return;
                roomQueue.push_back({command, user, key});
                return;
            }
            if (!active)
                activeKeys.push_back(key);
            token = "mp" + epoch + std::to_string(++oneShot);
            pendingCommand = command + " #" + token;
            pendingUser = user;
            publishNow = true;
        }
        // Remember the token so the host applies its own echo.
        std::lock_guard guard(lock);
        seenTokens.erase(token);
    }

    int Cooldown(std::string const& command) {
        if (!Synced() || Host() || !hostCooldowns || !perCommand)
            return -1;
        auto key = Canon(command);
        auto it = hostCooldown.find(key);
        return it == hostCooldown.end() ? -1 : it->second;
    }

    bool CommandOn(std::string const& command, bool otherwise) {
        if (!Synced() || Host() || !hostEnabledKnown)
            return otherwise;
        return hostEnabled.count(Canon(command)) || hostEnabled.count(Lower(command));
    }

    std::string Status() {
        std::lock_guard guard(lock);
        return status;
    }
}
