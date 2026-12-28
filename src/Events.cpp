// Counts and texts follow Beat Surgeon for PC by PhoenixBlaze0.

#include "Events.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>

#include "Config.hpp"
#include "Effects.hpp"
#include "Ranked.hpp"
#include "main.hpp"

namespace Surgeon::Events {
    namespace {
        std::deque<Event> waiting;
        std::deque<std::string> gifts; // big gifts already shown, Twitch also sends one notice for each sub in them

        bool Wanted(Kind kind) {
            switch (kind) {
                case Kind::Bits: return config.bitEffects;
                case Kind::Sub: return config.subEffects;
                case Kind::Follow: return config.followEffects;
                default: return config.raidEffects;
            }
        }
        bool Now() { return Effects::Playing() && !Effects::Multiplayer() && !Ranked::Blocks(); }

        int Spread(int value, int min, int max, int least, int most) { return std::clamp(least + (value - min) * (most - least + 1) / (max - min + 1), least, most); }
    }

    int BitNotes(int amount) {
        if (amount <= 0)
            return 0;
        if (amount >= 10000)
            return (amount + 99) / 100;
        if (amount >= 1000)
            return Spread(amount, 1000, 9999, 10, 90);
        if (amount >= 100)
            return Spread(amount, 100, 999, 4, 9);
        return Spread(amount, 1, 99, 1, 4);
    }

    int BitLook(int amount) { return amount >= 10000 ? 4 : amount >= 5000 ? 3 : amount >= 1000 ? 2 : amount >= 100 ? 1 : 0; }

    Event Bits(int amount) { return {Kind::Bits, "", std::clamp(amount, 1, 1000000)}; }
    Event Follow(std::string const& name) { return {Kind::Follow, name + " is now Following!", 0}; }
    Event Raid(std::string const& name, int viewers) { return {Kind::Raid, name + "\nis raiding!", std::clamp(viewers, 1, 100)}; }

    std::optional<Event> Read(std::map<std::string, std::string> const& tags) {
        auto tag = [&](char const* key) {
            auto it = tags.find(key);
            return it == tags.end() ? std::string() : it->second;
        };
        auto number = [&](char const* key) { return std::atoi(tag(key).c_str()); };
        auto id = tag("msg-id"), name = tag("display-name");
        if (name.empty())
            name = tag("login");
        if (name.empty())
            name = "Someone";
        if (id == "raid")
            return Raid(tag("msg-param-displayName").empty() ? name : tag("msg-param-displayName"), number("msg-param-viewerCount"));

        auto plan = tag("msg-param-sub-plan");
        bool prime = plan == "Prime";
        std::string tier = plan == "2000" ? "Tier 2" : plan == "3000" ? "Tier 3" : prime ? "Prime" : "Tier 1", text;
        int notes = prime ? 10 : 5;
        if (id == "sub") {
            text = prime ? "Subscribed With Prime!" : "Subscribed at " + tier + "!";
            notes += 5 * std::clamp(number("msg-param-multimonth-duration") - 1, 0, 100);
        } else if (id == "resub") {
            int months = number("msg-param-cumulative-months");
            text = (prime ? "Resubscribed With Prime" : "Resubscribed at " + tier) + (months > 0 ? " for " + std::to_string(months) + (months == 1 ? " Month!" : " Months!") : "!");
        } else if (id == "submysterygift" || id == "subgift") {
            int count = 1;
            auto group = tag("msg-param-community-gift-id"), origin = tag("msg-param-origin-id");
            if (id == "submysterygift") {
                count = std::max(1, number("msg-param-mass-gift-count"));
                for (auto& one : {group, origin})
                    if (!one.empty())
                        gifts.push_back(one);
                while (gifts.size() > 40)
                    gifts.pop_front();
            } else {
                for (auto& one : {group, origin})
                    if (!one.empty() && std::find(gifts.begin(), gifts.end(), one) != gifts.end())
                        return std::nullopt;
            }
            text = count == 1 ? "Gifted a " + tier + " Sub!" : "Gifted " + std::to_string(count) + " " + tier + " Subs!";
            notes = 5 * std::min(count, 200);
        } else {
            return std::nullopt;
        }
        return Event{Kind::Sub, name + "\n" + text, notes};
    }

    bool Play(Event const& event) {
        if (!Now())
            return false;
        logger.info("Event {} with {}", (int) event.kind, event.count);
        if (!event.text.empty())
            Effects::Banner(event.text);
        switch (event.kind) {
            case Kind::Bits: return Effects::Sparkle(BitLook(event.count), BitNotes(event.count));
            case Kind::Sub: return event.count <= 0 || Effects::Sparkle(5, event.count);
            case Kind::Raid: return Effects::Sparkle(6, event.count);
            default: return true;
        }
    }

    void Add(Event event) {
        if (!Wanted(event.kind))
            return;
        if (Now()) {
            Play(event);
            return;
        }
        waiting.push_back(std::move(event));
        if (waiting.size() > 10)
            waiting.pop_front();
    }

    void Tick() {
        if (waiting.empty() || !Now())
            return;
        for (auto& event : waiting)
            if (Wanted(event.kind)) // may have been switched off since
                Play(event);
        waiting.clear();
    }
}
