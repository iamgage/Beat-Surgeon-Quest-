// Follows the login, rewards and supporter checks of Beat Surgeon for PC by PhoenixBlaze0.

#include "Account.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <iterator>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <unistd.h>
#include <thread>

#include "Chat.hpp"
#include "Config.hpp"
#include "Events.hpp"
#include "Net.hpp"
#include "Supporter.hpp"
#include "Twitch.hpp"
#include "Vault.hpp"
#include "main.hpp"

#include "UnityEngine/Application.hpp"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/document.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/writer.h"

namespace Surgeon::Account {
    namespace {
        using rapidjson::Value;
        using Clock = std::chrono::steady_clock;
        using std::chrono::seconds;

        constexpr char const* Server = "https://phoenixblaze0.duckdns.org";
        constexpr char const* Helix = "https://api.twitch.tv/helix/";
        constexpr char const* ClientId = "dyq6orcrvl9cxd8d1usx6rtczt3tfb"; // Beat Surgeon's public id at Twitch
        // Versions before 1.2 kept the login here without encryption
        constexpr char const* OldFile = "/data/data/com.beatgames.beatsaber/files/beat-surgeon-login.json";

        struct Reward { bool on; int cost, cooldown; };
        using Rewards = std::array<Reward, CommandCount>;
        constexpr char const* PcTitle = "Beat Saber : "; // what the PC mod uses, and this one did before 1.2
        // Like on PC
        constexpr char const* Scopes[] = {"moderator:read:followers", "channel:read:subscriptions", "user:read:chat"};
        struct Text { char const *title, *prompt; };
        constexpr std::array<Text, CommandCount> Texts{{
            {"Beat Saber Quest : Rainbow Notes", "(Only works if playing a map) Turns notes RGB for 30 seconds."},
            {"Beat Saber Quest : Disappearing Arrows", "(Only works if playing a map) Enables Disappearing Arrows for 30 seconds."},
            {"Beat Saber Quest : Ghost Notes", "(Only works if playing a map) Enables Ghost Notes for 30 seconds."},
            {"Beat Saber Quest : Bomb Note", "(Only works if playing a map) Turns a random Note into a Bomb until cut (Does not effect score)"},
            {"Beat Saber Quest : Faster Song", "(Only works if playing a map) Enables Faster Song for 30 seconds. Will disable score submission"},
            {"Beat Saber Quest : SuperFast Song", "(Only works if playing a map) Enables SuperFast Song for 30 seconds. Will disable score submission"},
            {"Beat Saber Quest : Slower Song", "(Only works if playing a map) Enables Slower song for 30 seconds. Will disable score submission"},
            {"Beat Saber Quest : Flashbang", "(Only works if playing a map) Deploy an Environmental Flashbang that fades over 3 seconds."},
        }};

        // Shared between the game and the login's thread
        std::mutex lock;
        std::condition_variable wake;
        std::deque<std::function<void()>> jobs;
        std::string status = "Not signed in";
        bool signedIn = false;
        int64_t supporterUntil = 0;
        std::string shownLogin;
        bool closed = false; // rewards are off, the game may close

        // Only used by the login's thread
        std::string access, refresh, userId, login;
        bool kept = true; // the login could be saved
        int64_t expires = 0;
        Clock::time_point lastRefresh{}, nextPass{}, nextFollows{}, nextPoints{}, syncAt{};
        bool syncWanted = false, followsKnown = false, away = false, moveRewards = false;
        std::string loginState;
        int loginTries = 0;
        Rewards wanted{};
        bool wantFollows = true;
        std::map<int, std::string> rewardIds;        // the ones that are switched on
        std::map<std::string, std::pair<std::string, std::string>> handled; // redemption to how it ended (empty while it runs) and what to say about it
        std::set<std::string> followers;
        std::string newestFollow;
        std::map<std::string, std::pair<bool, Clock::time_point>> viewers;

        int64_t Seconds() { return (int64_t) std::time(nullptr); }

        void Do(std::function<void()> job) {
            {
                std::lock_guard guard(lock);
                jobs.push_back(std::move(job));
            }
            wake.notify_one();
        }

        void Show(std::string text) {
            {
                std::lock_guard guard(lock);
                status = std::move(text);
                signedIn = !access.empty();
                shownLogin = signedIn ? login : "";
            }
            Later(RefreshMenus);
        }

        std::string problem; // with the rewards
        void ShowAccount() {
            bool supporter;
            {
                std::lock_guard guard(lock);
                supporter = supporterUntil > Seconds();
            }
            Show("Signed in as " + login + (supporter ? ", Beat Surgeon supporter" : "") + (problem.empty() ? "" : ". " + problem) + (kept ? "" : ". This headset could not save the login safely, so sign in again next time"));
        }

        std::string Word(Value const& from, char const* key) {
            if (!from.IsObject())
                return "";
            auto it = from.FindMember(key);
            return it != from.MemberEnd() && it->value.IsString() ? it->value.GetString() : "";
        }
        int64_t Number(Value const& from, char const* key, int64_t otherwise = 0) {
            if (!from.IsObject())
                return otherwise;
            auto it = from.FindMember(key);
            return it != from.MemberEnd() && it->value.IsNumber() ? (int64_t) it->value.GetDouble() : otherwise;
        }
        bool Flag(Value const& from, char const* key) {
            if (!from.IsObject())
                return false;
            auto it = from.FindMember(key);
            return it != from.MemberEnd() && it->value.IsBool() && it->value.GetBool();
        }
        // The "data" list of a Twitch answer
        Value const* List(rapidjson::Document& d, std::string const& body) {
            d.Parse(body.c_str());
            if (d.HasParseError() || !d.IsObject() || !d.HasMember("data") || !d["data"].IsArray())
                return nullptr;
            return &d["data"];
        }

        template <class F>
        std::string Json(F&& fill) {
            rapidjson::StringBuffer buffer;
            rapidjson::Writer<rapidjson::StringBuffer> w(buffer);
            w.StartObject();
            fill(w);
            w.EndObject();
            return buffer.GetString();
        }
        template <class W>
        void Put(W& w, char const* key, std::string const& value) {
            w.Key(key);
            w.String(value.c_str());
        }

        void Store() {
            unlink(OldFile);
            if (refresh.empty()) {
                Vault::Clear();
                return;
            }
            auto text = Json([](auto& w) {
                Put(w, "access", access);
                Put(w, "refresh", refresh);
                w.Key("expires");
                w.Int64(expires);
            });
            kept = Vault::Write(text);
            Vault::Wipe(text);
        }

        void Load() {
            auto text = Vault::Read();
            bool old = false;
            if (!text) {
                std::ifstream in(OldFile);
                if (!in)
                    return;
                text.emplace(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
                old = true;
            }
            rapidjson::Document d;
            d.Parse(text->c_str());
            Vault::Wipe(*text);
            if (!d.HasParseError() && d.IsObject()) {
                access = Word(d, "access");
                refresh = Word(d, "refresh");
                expires = Number(d, "expires");
            }
            if (old)
                Store(); // encrypts it and deletes the old file
        }

        void Clear() {
            Vault::Wipe(access);
            Vault::Wipe(refresh);
            userId.clear();
            login.clear();
            expires = 0;
            problem.clear();
            newestFollow.clear();
            rewardIds.clear();
            handled.clear();
            followers.clear();
            viewers.clear();
            followsKnown = false;
            std::lock_guard guard(lock);
            supporterUntil = 0;
        }

        bool TakeTokens(std::string const& body) {
            rapidjson::Document d;
            d.Parse(body.c_str());
            if (d.HasParseError() || Word(d, "access_token").empty())
                return false;
            access = Word(d, "access_token");
            if (auto next = Word(d, "refresh_token"); !next.empty())
                refresh = next;
            expires = Seconds() + Number(d, "expires_in", 3600);
            Store();
            return true;
        }

        // True when there is a login that should work
        bool Fresh(bool force = false) {
            if (refresh.empty())
                return false;
            bool fine = !access.empty() && expires - Seconds() > 300;
            if (fine && !force)
                return true;
            if (lastRefresh != Clock::time_point{} && Clock::now() - lastRefresh < seconds(30))
                return fine && !force;
            lastRefresh = Clock::now();
            auto reply = Net::Send("POST", std::string(Server) + "/refresh", {}, Json([](auto& w) { Put(w, "refresh_token", refresh); }));
            if (reply.Good() && TakeTokens(reply.body))
                return true;
            logger.warn("Renewing the login: {}", reply.status);
            if (reply.status == 400 || reply.status == 401 || reply.status == 403) {
                Clear();
                Store();
                Show("Your Twitch login ran out. Sign in again");
            }
            return false;
        }

        Net::Reply Twitch(char const* method, std::string const& path, std::string const& body = "") {
            if (!Fresh())
                return {};
            auto send = [&]() { return Net::Send(method, Helix + path, {"Authorization: Bearer " + access, std::string("Client-Id: ") + ClientId}, body); };
            auto reply = send();
            if (reply.status == 401 && Fresh(true))
                reply = send();
            if (!reply.Good())
                logger.warn("Twitch {} {}: {}", method, path.substr(0, path.find('?')), reply.status);
            return reply;
        }

        Net::Reply Ask(std::string const& path) {
            return Fresh() ? Net::Send("GET", Server + path, {"Authorization: Bearer " + access}) : Net::Reply{};
        }

        // False when the login misses permissions that this mod needs
        bool Allowed() {
            auto reply = Net::Send("GET", "https://id.twitch.tv/oauth2/validate", {"Authorization: OAuth " + access});
            rapidjson::Document d;
            d.Parse(reply.body.c_str());
            if (!reply.Good() || d.HasParseError() || !d.IsObject() || !d.HasMember("scopes") || !d["scopes"].IsArray())
                return true; // a login that ran out is noticed and renewed by the next request
            for (auto wantedScope : Scopes)
                if (std::none_of(d["scopes"].Begin(), d["scopes"].End(), [&](auto& scope) { return scope.IsString() && std::string(scope.GetString()) == wantedScope; }))
                    return false;
            return true;
        }

        void WhoAmI() {
            if (!Fresh())
                return;
            if (!Allowed()) {
                Clear();
                Store();
                Show("Beat Surgeon needs more permissions than your saved login has. Connect Twitch again");
                return;
            }
            rapidjson::Document d;
            auto reply = Twitch("GET", "users");
            auto list = List(d, reply.body);
            if (!reply.Good() || !list || list->Empty())
                return;
            userId = Word((*list)[0], "id");
            login = Word((*list)[0], "login");
            ShowAccount();
            nextPass = nextFollows = nextPoints = {};
            Later([name = login]() {
                SyncRewards(false);
                if (config.channel == name && config.connect)
                    return; // commands, events and replies all belong to the signed in channel, like on PC
                config.channel = name;
                config.connect = true;
                config.Save();
                Twitch::Connect(name);
            });
        }

        void CheckPass() {
            auto reply = Ask("/entitlements");
            Supporter::Pass pass;
            if (reply.Good()) {
                rapidjson::Document d;
                d.Parse(reply.body.c_str());
                if (!d.HasParseError())
                    pass = Supporter::Read(Word(d, "entitlementToken"), userId);
            }
            bool good = pass.tier >= 1 && pass.until > Seconds();
            logger.info("Supporter check: {} tier {}", reply.status, good ? pass.tier : 0);
            {
                std::lock_guard guard(lock);
                if (reply.Good() || supporterUntil < Seconds())
                    supporterUntil = good ? pass.until : 0;
            }
            int64_t wait = good ? std::clamp<int64_t>(pass.until - Seconds() - 300, 60, 3600) : 600;
            nextPass = Clock::now() + seconds(wait);
            ShowAccount();
        }

        void Follows() {
            nextFollows = Clock::now() + seconds(10);
            if (!wantFollows) {
                followsKnown = false; // whoever follows until it is on again is not news then
                return;
            }
            auto reply = Twitch("GET", "channels/followers?first=20&broadcaster_id=" + userId);
            rapidjson::Document d;
            auto list = List(d, reply.body);
            if (!reply.Good() || !list) {
                nextFollows = Clock::now() + seconds(60);
                return;
            }
            auto last = newestFollow;
            for (auto& one : list->GetArray()) {
                auto when = Word(one, "followed_at"), id = Word(one, "user_id"), name = Word(one, "user_name");
                newestFollow = std::max(newestFollow, when); // these dates sort like text
                // someone who unfollows and follows again only counts once
                if (!followers.insert(id).second || !followsKnown || when < last)
                    continue;
                Later([name]() { Events::Add(Events::Follow(name)); });
            }
            followsKnown = true;
        }

        void Sync() {
            syncWanted = false;
            auto path = "channel_points/custom_rewards?broadcaster_id=" + userId;
            auto reply = Twitch("GET", path + "&only_manageable_rewards=true");
            problem.clear();
            if (reply.status == 403) {
                rewardIds.clear();
                if (std::any_of(wanted.begin(), wanted.end(), [](auto& r) { return r.on; }))
                    problem = "Channel points need a Twitch Affiliate or Partner channel";
                ShowAccount();
                return;
            }
            rapidjson::Document d;
            auto list = List(d, reply.body);
            if (!reply.Good() || !list) {
                syncWanted = true;
                syncAt = Clock::now() + seconds(30);
                return;
            }
            for (int i = 0; i < CommandCount; i++) {
                auto& want = wanted[i];
                Value const* have = nullptr;
                for (auto& one : list->GetArray())
                    if (Word(one, "title") == Texts[i].title)
                        have = &one;
                bool wasOn = have && Flag(*have, "is_enabled");
                if (moveRewards && want.on) // once: this one was made by an older version under the PC mod's name
                    for (auto& one : list->GetArray())
                        if (Word(one, "title") == PcTitle + std::string(Texts[i].title).substr(std::string("Beat Saber Quest : ").size()) && Flag(one, "is_enabled"))
                            Twitch("PATCH", path + "&id=" + Word(one, "id"), "{\"is_enabled\":false}");
                if (!want.on || away) {
                    if (!want.on)
                        rewardIds.erase(i);
                    if (wasOn)
                        Twitch("PATCH", path + "&id=" + Word(*have, "id"), "{\"is_enabled\":false}");
                    continue;
                }
                auto body = Json([&](auto& w) {
                    Put(w, "title", Texts[i].title);
                    Put(w, "prompt", Texts[i].prompt);
                    w.Key("cost"); w.Int(want.cost);
                    w.Key("is_enabled"); w.Bool(true);
                    w.Key("is_global_cooldown_enabled"); w.Bool(want.cooldown > 0);
                    w.Key("global_cooldown_seconds"); w.Int(std::max(1, want.cooldown));
                });
                if (have) {
                    rewardIds[i] = Word(*have, "id");
                    Twitch("PATCH", path + "&id=" + rewardIds[i], body);
                    continue;
                }
                auto made = Twitch("POST", path, body);
                rapidjson::Document answer;
                auto created = List(answer, made.body);
                if (made.Good() && created && !created->Empty())
                    rewardIds[i] = Word((*created)[0], "id");
                else
                    problem = std::string("Twitch would not add the reward for ") + Commands[i].label;
            }
            if (moveRewards) {
                moveRewards = false;
                Later([]() {
                    config.ownRewards = true;
                    config.Save();
                });
            }
            ShowAccount();
        }

        // Chat only hears about a refund that Twitch really made
        void Settle(std::string const& id, std::string const& reward, std::string const& how, std::string const& refund = "") {
            handled[id] = {how, refund};
            auto reply = Twitch("PATCH", "channel_points/custom_rewards/redemptions?broadcaster_id=" + userId + "&reward_id=" + reward + "&id=" + id, "{\"status\":\"" + how + "\"}");
            if (reply.Good() && !refund.empty()) {
                handled[id].second.clear();
                Later([refund]() { Say(refund); });
            }
        }

        void Points() {
            nextPoints = Clock::now() + seconds(3);
            if (handled.size() > 2000)
                std::erase_if(handled, [](auto& one) { return !one.second.first.empty(); });
            for (auto [which, reward] : std::map(rewardIds)) {
                auto reply = Twitch("GET", "channel_points/custom_rewards/redemptions?status=UNFULFILLED&sort=OLDEST&first=50&broadcaster_id=" + userId + "&reward_id=" + reward);
                rapidjson::Document d;
                auto list = List(d, reply.body);
                if (!reply.Good() || !list) {
                    if (reply.status == 404)
                        rewardIds.erase(which); // deleted on Twitch
                    nextPoints = Clock::now() + seconds(10);
                    continue;
                }
                for (auto& one : list->GetArray()) {
                    auto id = Word(one, "id"), name = Word(one, "user_name");
                    if (id.empty())
                        continue;
                    if (auto it = handled.find(id); it != handled.end()) {
                        if (auto done = it->second; !done.first.empty())
                            Settle(id, reward, done.first, done.second); // telling Twitch failed the last time
                        continue;
                    }
                    handled[id] = {};
                    Later([id, name, which = (Command) which, reward = reward]() {
                        std::string why = "something went wrong";
                        Guard("A channel point reward", [&]() { why = Chat::Redeem(which, name); });
                        auto refund = why.empty() ? "" : "Refunded " + name + " for !" + Commands[which].key + " (" + why + ").";
                        Do([id, reward, refund]() { Settle(id, reward, refund.empty() ? "FULFILLED" : "CANCELED", refund); });
                    });
                }
            }
        }

        void WaitForLogin() {
            auto reply = Net::Send("GET", std::string(Server) + "/token?state=" + loginState, {});
            if (reply.Good() && TakeTokens(reply.body)) {
                loginState.clear();
                userId.clear();
                rewardIds.clear();
                followers.clear();
                newestFollow.clear();
                followsKnown = false;
                WhoAmI();
            } else if (reply.status != 0 && reply.status != 404) {
                logger.warn("Signing in: {}", reply.status);
                loginState.clear();
                Show("Signing in failed. Try again");
            } else if (++loginTries >= 150) {
                loginState.clear();
                if (access.empty())
                    Show("Signing in took too long. Try again");
                else
                    ShowAccount();
            }
        }

        void Step() {
            auto now = Clock::now();
            if (!loginState.empty()) {
                WaitForLogin();
                return;
            }
            if (refresh.empty())
                return;
            if (userId.empty()) {
                WhoAmI();
                return;
            }
            if (now >= nextPass)
                CheckPass();
            if (syncWanted && now >= syncAt && !away)
                Sync();
            if (now >= nextFollows)
                Follows();
            if (now >= nextPoints && !rewardIds.empty() && !away)
                Points();
        }

        void Run() {
            Load();
            if (!refresh.empty())
                Show("Signing in");
            while (true) {
                std::deque<std::function<void()>> now;
                {
                    std::unique_lock guard(lock);
                    auto ready = []() { return !jobs.empty(); };
                    if (refresh.empty() && loginState.empty())
                        wake.wait(guard, ready);
                    else
                        wake.wait_for(guard, seconds(!loginState.empty() || !userId.empty() ? 2 : 10), ready);
                    now.swap(jobs);
                }
                for (auto& job : now)
                    Guard("A login task", job);
                Guard("The login", Step);
            }
        }
    }

    void Start() {
        std::thread(Run).detach();
    }

    void SignIn() {
        std::random_device random;
        std::string state;
        for (int i = 0; i < 32; i++)
            state += "0123456789abcdef"[random() & 15];
        Do([state]() {
            loginState = state;
            loginTries = 0;
            Show("Finish signing in in the browser, then come back");
        });
        UnityEngine::Application::OpenURL(std::string(Server) + "/login?state=" + state);
    }

    void SignOut() {
        Do([]() {
            loginState.clear();
            for (auto& [which, id] : rewardIds) // nobody would answer them any more
                Twitch("PATCH", "channel_points/custom_rewards?broadcaster_id=" + userId + "&id=" + id, "{\"is_enabled\":false}");
            if (!access.empty()) {
                auto reply = Net::Send("POST", "https://id.twitch.tv/oauth2/revoke", {}, std::string("client_id=") + ClientId + "&token=" + Net::Escape(access), "application/x-www-form-urlencoded");
                logger.info("Ending the login at Twitch: {}", reply.status);
            }
            Clear();
            Store();
            Show("Not signed in");
        });
    }

    std::string Status() {
        std::lock_guard guard(lock);
        return status;
    }

    bool SignedIn() {
        std::lock_guard guard(lock);
        return signedIn;
    }

    std::string Login() {
        std::lock_guard guard(lock);
        return shownLogin;
    }

    void Away(bool to) {
        Do([to]() {
            away = to;
            if (!away) {
                syncWanted = true; // switches them on again
                syncAt = Clock::now();
                return;
            }
            for (auto& [which, id] : rewardIds)
                Twitch("PATCH", "channel_points/custom_rewards?broadcaster_id=" + userId + "&id=" + id, "{\"is_enabled\":false}");
        });
    }

    void Quit() {
        Away(true);
        Do([]() {
            {
                std::lock_guard guard(lock);
                closed = true;
            }
            wake.notify_all();
        });
        std::unique_lock guard(lock);
        wake.wait_for(guard, seconds(2), []() { return closed; });
    }

    bool Supporter() {
        std::lock_guard guard(lock);
        return supporterUntil > Seconds();
    }

    void AskSupporter(std::string id, std::function<void(bool)> answer) {
        bool number = !id.empty() && id.size() < 20 && std::all_of(id.begin(), id.end(), [](char c) { return c >= '0' && c <= '9'; });
        if (!number || !SignedIn())
            return answer(false);
        Do([id, answer]() {
            auto it = viewers.find(id);
            if (it == viewers.end() || it->second.second < Clock::now()) {
                auto reply = Ask("/entitlements/viewer/" + id);
                rapidjson::Document d;
                d.Parse(reply.body.c_str());
                auto source = d.HasParseError() ? "" : Word(d, "source");
                if (!reply.Good() && reply.status != 404) { // the server could not say, so ask again next time
                    Later([answer]() { answer(false); });
                    return;
                }
                bool good = reply.Good() && !d.HasParseError() && Flag(d, "isSupporter") && Number(d, "tier") >= 1 && (source == "patreon" || source == "both");
                if (viewers.size() > 500)
                    viewers.clear();
                it = viewers.insert_or_assign(id, std::pair(good, Clock::now() + seconds(good ? 600 : 120))).first;
            }
            Later([answer, good = it->second.first]() { answer(good); });
        });
    }

    void SyncRewards(bool changed) {
        Rewards now;
        for (int i = 0; i < CommandCount; i++)
            now[i] = {config.points[i], config.cost[i], config.cooldown[i]};
        Do([now, changed, follows = config.followEffects, move = !config.ownRewards]() {
            wanted = now;
            wantFollows = follows;
            moveRewards = move;
            syncWanted = true;
            syncAt = Clock::now() + seconds(changed ? 2 : 0); // the player may still be pressing
        });
    }

    void Say(std::string message) {
        std::erase_if(message, [](char c) { return c == '\r' || c == '\n'; });
        if (!config.replies || !SignedIn() || config.channel != Login())
            return;
        Do([message]() {
            if (userId.empty())
                return;
            // the !! keeps this mod from reading its own message as a command
            Twitch("POST", "chat/messages", Json([&](auto& w) {
                Put(w, "broadcaster_id", userId);
                Put(w, "sender_id", userId);
                Put(w, "message", "!!" + message);
            }));
        });
    }
}
