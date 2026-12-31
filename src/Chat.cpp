#include "Chat.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <optional>
#include <sstream>
#include <vector>

#include "Account.hpp"
#include "Colors.hpp"
#include "Config.hpp"
#include "Effects.hpp"
#include "Events.hpp"
#include "Ranked.hpp"
#include "Room.hpp"
#include "main.hpp"

namespace Surgeon::Chat {
    namespace {
        using Clock = std::chrono::steady_clock;
        std::array<Clock::time_point, CommandCount> readyAt{};
        Clock::time_point glitterReady{};
        bool paused = false;
        std::deque<Twitch::Message> queued;
        std::deque<Clock::time_point> ran;
        std::string last; // the last command and what came of it, for the menu

        void Note(std::string const& user, std::string const& name, std::string const& why) {
            last = user + " used !" + name + ": " + (why.empty() ? "started" : why);
            logger.info("{}", last);
            if (!Effects::InMap())
                RefreshMenus();
        }

        std::string Lower(std::string text) {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
            return text;
        }

        std::vector<std::string> Words(std::string const& text) {
            std::istringstream in(text);
            std::vector<std::string> words;
            for (std::string word; in >> word;)
                words.push_back(word);
            return words;
        }

        bool IsNoteColor(std::string const& name) { return name == "notecolor" || name == "notecolour"; }

        // Two colors that look the same leave no way to tell the hands apart
        bool Alike(UnityEngine::Color const& a, UnityEngine::Color const& b) {
            return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)}) < 0.1f;
        }

        std::optional<Command> Which(std::string const& name) {
            if (IsNoteColor(name) || name == "rainbownotes")
                return Rainbow;
            if (name == "disappearingarrows")
                return Disappear;
            if (name == "ghostnotes")
                return Ghost;
            if (name == "bmsg" || name == Lower(config.bombName))
                return Bomb;
            for (int i = 0; i < CommandCount; i++)
                if (name == Commands[i].key)
                    return (Command) i;
            return std::nullopt;
        }

        // Cuts after a number of letters, never inside one
        std::string Cut(std::string const& text, size_t max) {
            size_t letters = 0;
            for (size_t i = 0; i < text.size(); i++)
                if ((text[i] & 0xC0) != 0x80 && letters++ == max)
                    return text.substr(0, i);
            return text;
        }

        std::string Trim(std::string text) {
            auto from = text.find_first_not_of(" \t");
            if (from == std::string::npos)
                return "";
            return text.substr(from, text.find_last_not_of(" \t") - from + 1);
        }

        std::string StatusText() {
            std::string enabled;
            auto add = [&](std::string const& one) { enabled += (enabled.empty() ? "" : " | ") + one; };
            if (config.on[Bomb]) {
                add("!bomb | !bmsg <text>");
                if (config.bombName != "bomb")
                    add("bomb alias !" + config.bombName);
            }
            if (config.on[Rainbow]) add("!rainbow");
            if (config.noteColor) add("!notecolor <left> <right>");
            if (config.on[Disappear]) add("!disappear");
            if (config.on[Ghost]) add("!ghost");
            if (config.on[Faster]) add("!faster");
            if (config.on[SuperFast]) add("!superfast");
            if (config.on[Slower]) add("!slower");
            if (config.on[Flashbang]) add("!flashbang");
            if (config.followEffects) add("!fmsg <text>");
            if (config.subEffects) add("!smsg <text>");
            if (config.raidEffects) add("!raid <notes>");
            if (config.bitEffects) add("!glitter <bits>");
            std::string message = std::string("BeatSurgeon ") + VERSION + (paused ? " [GLOBALLY DISABLED]" : "") + " | ";
            message += enabled.empty() ? "No commands are enabled in the menu" : "Enabled commands include " + enabled;
            return message;
        }

        void Moderate(std::vector<std::string> const& words) {
            if (words.size() < 2) {
                Account::Say(StatusText());
                return;
            }
            auto what = Lower(words[1]);
            if (what == "disable" || what == "enable") {
                paused = what == "disable";
                Account::Say(std::string("BeatSurgeon commands are now ") + (paused ? "disabled." : "enabled."));
            } else if (IsNoteColor(what) && words.size() >= 3) {
                auto to = Lower(words[2]);
                if (to == "enable" || to == "on")
                    SwitchNoteColor(true);
                else if (to == "disable" || to == "off")
                    SwitchNoteColor(false);
                else
                    return;
                Account::Say(std::string("BeatSurgeon set the !notecolor command to ") + (config.noteColor ? "enabled." : "disabled."));
            } else if (auto command = Which(what); command && words.size() >= 3) {
                auto to = Lower(words[2]);
                if (to == "enable" || to == "on")
                    Switch(*command, true);
                else if (to == "disable" || to == "off")
                    Switch(*command, false);
                else
                    return;
                Account::Say(std::string("BeatSurgeon set the !") + Commands[*command].key + " command to " + (config.on[*command] ? "enabled." : "disabled."));
            } else {
                return;
            }
            RefreshMenus();
        }

        // What stops every command right now
        std::string Blocked() {
            if (paused)
                return "turned off by a moderator";
            if (!Effects::InMap())
                return "not in a map";
            if (Effects::Multiplayer())
                return "not in multiplayer";
            if (Ranked::Blocks())
                return "ranked map";
            return "";
        }

        // Empty when it started. Channel points ignore the global disable, but not a command that is off.
        std::string Run(Command command, std::string const& user, std::string const& name, std::string const& text, std::vector<std::string> const& words, bool points = false) {
            if (points) {
                if (!Effects::InMap())
                    return "not in a map";
                if (Effects::Multiplayer())
                    return "not in multiplayer";
                if (Ranked::Blocks())
                    return "ranked map";
            } else if (auto why = Blocked(); !why.empty())
                return why;
            // !notecolor shares its cooldown with !rainbow, but not its switch
            bool noteColor = IsNoteColor(name);
            if (noteColor && !config.noteColor)
                return "that command is off";
            // Hosts on older versions only list rainbow, which used to stand for both
            bool allowed = noteColor ? Room::CommandOn("notecolor", true) || Room::CommandOn("rainbow", false) : Room::CommandOn(Commands[command].key, config.on[command]);
            if (!allowed)
                return "that command is off";
            auto now = Clock::now();
            int wait = Room::Cooldown(Commands[command].key);
            if (wait < 0)
                wait = config.cooldown[command];
            if (now < readyAt[command])
                return "on cooldown";
            bool done = false;
            switch (command) {
                case Rainbow:
                    if (noteColor) {
                        auto colors = Colors::Read(words, 1);
                        if (colors.size() < 2)
                            return "needs two colors";
                        if (config.twoColors && Alike(colors[0], colors[1]))
                            return "both colors are the same";
                        done = Effects::NoteColor(colors[0], colors[1], (float) config.effectSeconds);
                    } else {
                        done = Effects::Rainbow((float) config.effectSeconds);
                    }
                    break;
                case Disappear: done = Effects::Disappear((float) config.effectSeconds); break;
                case Ghost: done = Effects::Ghost((float) config.effectSeconds); break;
                case Bomb: {
                    std::string shown = user;
                    if (name == "bmsg")
                        if (auto message = Trim(Cut(Trim(text.substr(words[0].size())), 70)); !message.empty())
                            shown = message + (config.showName ? "\n~" + Cut(user, 32) : "");
                    done = Effects::Bomb(shown);
                    break;
                }
                case Faster:
                case SuperFast:
                case Slower: done = Effects::Speed(command, (float) config.effectSeconds); break;
                case Flashbang: done = Effects::Flashbang(); break;
                default: break;
            }
            if (!done)
                return "could not start it";
            Note(user, name, "");
            readyAt[command] = now + std::chrono::seconds(wait);
            return "";
        }

        // Commands for Beat Surgeon supporters
        bool IsExtra(std::string const& name) { return name == "glitter" || name == "raid" || name == "smsg" || name == "subcubes" || name == "fmsg"; }

        void Extra(Twitch::Message const& m, std::string const& name, std::string const& rest) {
            using Events::Kind;
            auto refuse = [&](std::string const& why) { Note(m.user, name, why); };
            int number = std::atoi(rest.c_str());
            Events::Event event{Kind::Follow, Cut(rest, 100), 0};
            if (name == "glitter" || name == "raid") {
                if (number <= 0)
                    return refuse(name == "glitter" ? "needs a number, like !glitter 100" : "needs a number, like !raid 20");
                if (name == "glitter" && Clock::now() < glitterReady)
                    return refuse("on cooldown");
                event = name == "raid" ? Events::Raid(m.user, number) : Events::Bits(std::min(number, 10000), Cut(m.user, 32));
            } else if (name == "subcubes") {
                event = {Kind::Sub, "", number > 0 ? std::min(number, 1000) : 5};
            } else if (rest.empty()) {
                return refuse("needs a text");
            } else if (name == "smsg") {
                event = {Kind::Sub, m.user + "\n" + Cut(rest, 100), 5};
            }
            bool wanted = event.kind == Kind::Bits ? config.bitEffects : event.kind == Kind::Sub ? config.subEffects : event.kind == Kind::Raid ? config.raidEffects : config.followEffects;
            if (!wanted)
                return refuse("its effect is switched off under Commands");
            if (auto why = Blocked(); !why.empty())
                return refuse(why);
            auto play = [event, user = m.user, name](bool allowed) {
                if (!allowed)
                    Note(user, name, Account::Login().empty() ? "for Beat Surgeon supporters. Press Connect Twitch so it can check" : "only for Beat Surgeon supporters");
                else if (Blocked().empty()) {
                    Note(user, name, "");
                    if (name == "glitter")
                        glitterReady = Clock::now() + std::chrono::seconds(10);
                    Events::Add(event); // waits out the first seconds of a map instead of dropping the command
                }
            };
            if (Account::Supporter())
                play(true);
            else
                Account::AskSupporter(m.id, play);
        }

    }

    std::string Redeem(Command which, std::string const& user) {
        std::string name = Commands[which].key;
        if (!Room::CommandOn(name, config.on[which]))
            return "that command is off";
        if (Room::Synced()) {
            if (!Room::Host()) {
                if (!Room::Forward("!" + name, user))
                    return "could not send it to the host";
                return "";
            }
            Room::Admit(name, user);
            return "";
        }
        auto why = Run(which, user, name, name, {name}, true);
        if (!why.empty())
            logger.info("{} redeemed {}: {}", user, name, why);
        return why;
    }

    // Drops what is still waiting for its turn
    template <class F>
    static void DropQueued(F const& matches) {
        std::erase_if(queued, [&](auto& m) {
            auto words = Words(m.text);
            return !words.empty() && words[0].size() > 1 && matches(Lower(words[0].substr(1)));
        });
    }

    void SwitchNoteColor(bool on) {
        config.noteColor = on;
        if (!on) {
            DropQueued(IsNoteColor);
            Effects::StopNoteColor();
        }
        config.Save();
    }

    void Switch(Command which, bool on) {
        config.on[which] = on;
        if (!on) {
            DropQueued([&](std::string const& name) { return !IsNoteColor(name) && Which(name) == which; });
            Effects::Stop(which);
        }
        config.Save();
        if (config.points[which])
            Account::SyncRewards(true);
    }

    std::string Last() { return last; }
    bool Paused() { return paused; }
    void SetPaused(bool to) { paused = to; }

    void Dispatch(Twitch::Message const& m);

    void Handle(Twitch::Message const& m) {
        auto start = m.text.find_first_not_of(" \t");
        if (start == std::string::npos || m.text[start] != '!')
            return;
        auto name = Lower(Words(m.text.substr(start + 1)).empty() ? "" : Words(m.text.substr(start + 1))[0]);
        bool bomb = name == "bomb" || name == "bmsg" || name == Lower(config.bombName);
        if (!bomb) {
            if (queued.size() >= 90)
                return;
            queued.push_back(m);
            return;
        }
        Dispatch(m);
    }

    void Tick() {
        auto now = Clock::now();
        while (!ran.empty() && now - ran.front() >= std::chrono::seconds(1))
            ran.pop_front();
        while (!queued.empty() && ran.size() < 3) {
            auto next = queued.front();
            queued.pop_front();
            Dispatch(next);
            ran.push_back(now);
        }
    }

    void Dispatch(Twitch::Message const& m) {
        auto start = m.text.find_first_not_of(" \t");
        if (start == std::string::npos || m.text[start] != '!')
            return;
        auto text = m.text.substr(start + 1);
        auto words = Words(text);
        if (words.empty() || text[0] == ' ')
            return;
        auto name = Lower(words[0]);
        bool trusted = m.mod || m.broadcaster;
        if (name == "surgeon") {
            if (words.size() < 2)
                Account::Say(StatusText());
            else if (trusted)
                Moderate(words);
            return;
        }
        auto command = Which(name);
        bool extra = !command && IsExtra(name);
        if (!command && !extra)
            return;
        auto refuse = [&](std::string const& why) { Note(m.user, name, why); };
        if (!trusted && !config.everyone && !(config.vips && m.vip) && !(config.subs && m.sub))
            return refuse("not allowed to use commands");
        if (Room::Synced() && Room::RoomCommand(name)) {
            if (!Room::Host()) {
                if (command && Effects::Busy(*command))
                    return refuse("already running");
                if (!Room::Forward(m.text, m.user))
                    refuse("could not send it to the host");
                return;
            }
            Room::Admit(text, m.user);
            return;
        }
        if (extra)
            return Extra(m, name, Trim(text.substr(words[0].size())));
        if (auto why = Run(*command, m.user, name, text, words); !why.empty())
            refuse(why);
    }

    void ApplySynced(Twitch::Message const& m) {
        auto copy = m;
        copy.mod = copy.broadcaster = true;
        auto start = copy.text.find_first_not_of(" \t");
        if (start == std::string::npos || copy.text[start] != '!')
            return;
        auto text = copy.text.substr(start + 1);
        auto words = Words(text);
        if (words.empty())
            return;
        auto name = Lower(words[0]);
        if (IsExtra(name))
            return Extra(copy, name, Trim(text.substr(words[0].size())));
        auto command = Which(name);
        if (!command)
            return;
        if (auto why = Run(*command, copy.user, name, text, words); !why.empty())
            logger.info("{} synced {}: {}", copy.user, name, why);
    }

    std::string Invoke(Twitch::Message const& m, bool respectChatPermissions) {
        auto copy = m;
        if (!respectChatPermissions)
            copy.mod = copy.broadcaster = true;
        auto start = copy.text.find_first_not_of(" \t");
        if (start == std::string::npos)
            return "that command is missing";
        if (copy.text[start] != '!')
            copy.text.insert(start, "!");
        auto text = copy.text.substr(copy.text.find('!') + 1);
        auto words = Words(text);
        if (words.empty())
            return "that command is missing";
        auto name = Lower(words[0]);
        auto command = Which(name);
        if (!command)
            return IsExtra(name) ? (Extra(copy, name, Trim(text.substr(words[0].size()))), "") : "unknown command";
        return Run(*command, copy.user, name, text, words);
    }
}
