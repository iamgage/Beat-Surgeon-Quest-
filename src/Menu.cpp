// The pages follow the menus of Beat Surgeon for PC by PhoenixBlaze0.

#include "Menu.hpp"

#include <utility>

#include "Account.hpp"
#include "Api.hpp"
#include "Chat.hpp"
#include "Config.hpp"
#include "Effects.hpp"
#include "Links.hpp"
#include "Room.hpp"
#include "Twitch.hpp"

namespace Surgeon::Menu {
    using namespace Ui;

    namespace {
        constexpr float Row = 7.5f;
        std::string typed, notice;
        int chosen = 0; // the reward in the pop-up

        struct Event { bool Config::*on; char const* hint; };
        constexpr Event Events[] = {
            {&Config::bitEffects, "Enable/Disable Bits effects (and the !glitter command for supporters)"},
            {&Config::subEffects, "Enable/Disable Subscriber effects (and the !smsg command for supporters)"},
            {&Config::followEffects, "Enable/Disable Follow effects (and the !fmsg command for supporters). Follows need Connect Twitch"},
            {&Config::raidEffects, "Enable/Disable Raid effects (and the !raid command for supporters)"},
        };
        constexpr char const* Names[CommandCount] = {"Rainbow Notes", "Disappearing Arrows", "Ghost Notes", "Bomb", "Faster Song", "SuperFast Song", "Slower Song", "Flashbang"};

        // The keyboard. The game's own one gets cut off at the edge of the screen and has no underscore.
        struct { std::string title, text; size_t max = 25; std::function<void(std::string)> done; } typing;

        Node Keyboard(Node view) {
            constexpr float W = 107, Wide = 9.5f, High = 8;
            auto popup = Popup(view, W, 66);
            auto page = Page(popup, W, 66);
            Text(page, 4, 2, W - 8, 6, 4.5f, []() { return typing.title; }, Gold, Side::Middle);
            Text(page, 4, 9, W - 8, 8, 6, []() { return typing.text + "|"; }, White, Side::Middle);
            char const* rows[] = {"1234567890", "qwertyuiop", "asdfghjkl_", "zxcvbnm-./"};
            for (int row = 0; row < 4; row++)
                for (int i = 0; i < 10; i++) {
                    std::string key(1, rows[row][i]);
                    Key(page, 1.5f + i * (Wide + 1), 19 + row * (High + 1), Wide, High, key, [key]() {
                        if (typing.text.size() < typing.max)
                            typing.text += key;
                        Refresh();
                    });
                }
            Key(page, 1.5f, 56, 25, High, "Cancel", [popup]() { Close(popup); });
            Key(page, 27.5f, 56, 25, High, "Clear", []() {
                typing.text.clear();
                Refresh();
            });
            Key(page, 53.5f, 56, 25, High, "Delete", []() {
                if (!typing.text.empty())
                    typing.text.pop_back();
                Refresh();
            });
            Key(page, 79.5f, 56, 26, High, "Done", [popup]() {
                Close(popup);
                if (typing.done)
                    typing.done(typing.text);
                Refresh();
            });
            return popup;
        }

        void Type(Node keyboard, std::string title, std::string text, size_t max, std::function<void(std::string)> done) {
            typing.title = std::move(title);
            typing.text = std::move(text);
            typing.max = max;
            typing.done = std::move(done);
            Open(keyboard);
            Refresh();
        }

        void Changed() {
            config.Save();
            Refresh();
        }

        void Switch(Node page, float x, float y, float w, std::string const& label, bool Config::*setting, std::string const& hint = "") {
            Toggle(page, x, y, w, label, [setting]() { return config.*setting; }, [setting](bool on) {
                config.*setting = on;
                Changed();
            }, hint);
        }

        // The icons of all commands, five in the first row and three in the second, like on PC.
        // !notecolor comes last, it has a switch but no cooldown or reward of its own.
        void CommandTiles(Node page, float w, float y, float size) {
            for (int i = 0; i <= CommandCount; i++) {
                int row = i / 5, column = i % 5, count = row ? 4 : 5;
                float x = (w - (count * (size + 1) - 1)) / 2 + column * (size + 1);
                if (i == CommandCount) {
                    Tile(page, x, y + row * (size + 1), size, IconNoteColor, []() { return config.noteColor; }, []() {
                        Chat::SwitchNoteColor(!config.noteColor);
                        Refresh();
                    }, "Enable/Disable Note Color: !notecolor <left> <right>");
                    continue;
                }
                Tile(page, x, y + row * (size + 1), size, (Icon) i, [i]() { return config.on[i]; }, [i]() {
                    Chat::Switch((Command) i, !config.on[i]);
                    Refresh();
                }, std::string("Enable/Disable ") + Names[i] + ": " + Commands[i].hint);
            }
        }

        void EventTiles(Node page, float w, float y, float size) {
            for (int i = 0; i < 4; i++)
                Tile(page, (w - (4 * (size + 1) - 1)) / 2 + i * (size + 1), y, size, (Icon) (IconBit + i), [i]() { return config.*Events[i].on; }, [i]() {
                    config.*Events[i].on = !(config.*Events[i].on);
                    Changed();
                }, Events[i].hint);
        }

        void PointTiles(Node page, float w, float y, float size, Node popup) {
            for (int i = 0; i < CommandCount; i++)
                Tile(page, (w - (4 * (size + 1) - 1)) / 2 + (i % 4) * (size + 1), y + (i / 4) * (size + 1), size, (Icon) i, [i]() { return config.points[i] && config.on[i]; }, [i, popup]() {
                    chosen = i;
                    Open(popup);
                    Refresh();
                }, std::string(Names[i]) + " channel point settings");
        }

        Node PointPopup(Node view) {
            auto popup = Popup(view, 80, 48);
            auto page = Page(popup, 80, 48);
            Text(page, 4, 3, 72, 7, 5, []() { return std::string("Use ") + Names[chosen] + " as Channel Points"; }, White, Side::Middle);
            Toggle(page, 5, 12, 70, "Enable as Channel Point", []() { return config.points[chosen] && config.on[chosen]; }, [](bool on) {
                config.points[chosen] = on;
                if (on)
                    config.on[chosen] = true; // a reward needs its command
                Changed();
                Account::SyncRewards(true);
            });
            Stepper(page, 5, 20, 70, "Cost", 100, 100, 100000, []() { return config.cost[chosen]; }, [](int value) {
                config.cost[chosen] = value;
                config.Save();
                Account::SyncRewards(true);
            });
            Stepper(page, 5, 28, 70, "Cooldown (sec)", 5, 0, 600, []() { return config.cooldown[chosen]; }, [](int value) {
                config.cooldown[chosen] = value;
                Changed();
                Account::SyncRewards(true);
            });
            Button(page, 30, 38, 20, 7, "Close", [popup]() { Close(popup); });
            return popup;
        }

        void Credits(Node page, float w, float y) {
            Text(page, 2, y, 28, 7, 3.6f, []() { return "Made by PhoenixBlaze0"; }, Orange);
            Text(page, 30, y, w - 75, 7, 2.5f, []() { return "Quest port by iamgage and PhoenixBlaze0"; }, Grey);
            Text(page, w - 44, y, 42, 7, 3.5f, []() { return Account::Supporter() ? "Supporter features unlocked" : ""; }, Green, Side::Right);
            Button(page, w - 40, y, 38, 7, "Support this project", []() { OpenLink("https://www.twitch.tv/phoenixblaze0"); }, "Opens PhoenixBlaze0's Twitch channel. Supporters unlock more commands", []() { return !Account::Supporter(); });
        }

        void ConnectChat() {
            auto channel = Twitch::Clean(typed);
            if (auto login = Account::Login(); !login.empty())
                channel = login; // signed-in play stays on that account
            if (channel.empty()) {
                notice = "Type your channel name first, like phoenixblaze0";
                Refresh();
                return;
            }
            notice.clear();
            config.channel = channel;
            config.connect = true;
            config.Save();
            Twitch::Connect(channel);
        }

        void LiveServices(Node page, Node keyboard) {
            Text(page, 6, 12, 18, 9, 5, []() { return "Twitch:"; }, Grey);
            Text(page, 25, 12, 80, 9, 4.5f, Account::Status, White, Side::Left, true);
            Button(page, 19, 23, 35, 8, "Connect Twitch", Account::SignIn, "Opens the browser to link your Twitch account, for channel points, follows and chat replies");
            Button(page, 56, 23, 35, 8, "Log Out Twitch", Account::SignOut, "Disconnect your linked Twitch account from Beat Surgeon");
            Text(page, 6, 32, 98, 5, 3.2f, Links::YouTubeStatus, White, Side::Left, true);
            Button(page, 6, 37, 46, 6, "Connect YouTube", Links::SignInYouTube, "Opens the browser to link YouTube live chat");
            Button(page, 56, 37, 46, 6, "Log Out YouTube", Links::SignOutYouTube, "Disconnect YouTube");
            Text(page, 6, 44, 98, 5, 3.2f, Links::PatreonStatus, White, Side::Left, true);
            Button(page, 6, 49, 46, 6, "Connect Patreon", Links::SignInPatreon, "Opens the browser to link Patreon");
            Button(page, 56, 49, 46, 6, "Log Out Patreon", Links::SignOutPatreon, "Disconnect Patreon");
            Text(page, 6, 56, 18, 6, 4, []() { return "Chat:"; }, Grey);
            Text(page, 25, 56, 80, 6, 3.4f, []() { return notice.empty() ? Twitch::Status() : notice; }, White, Side::Left, true);
            typed = config.channel;
            Text(page, 6, 63, 28, 6, 3.6f, []() { return "Twitch channel"; });
            Field(page, 35, 63, 69, []() { return typed.empty() ? "Press to type" : typed; }, [keyboard]() {
                Type(keyboard, "Your Twitch channel", typed, 25, [](std::string text) {
                    typed = text;
                    ConnectChat();
                });
            });
            Button(page, 19, 71, 35, 7, "Read Chat", ConnectChat, "Reads the chat of this channel. Commands, bits, subs and raids need no login");
            Button(page, 56, 71, 35, 7, "Stop Reading", []() {
                notice.clear();
                config.connect = false;
                config.Save();
                Twitch::Disconnect();
            });
            Text(page, 6, 79, 48, 5, 3, Room::Status, Grey, Side::Middle);
            Text(page, 56, 79, 48, 5, 3, Api::Status, Grey, Side::Middle);
        }

        void ChatSettings(Node page) {
            Toggle(page, 10, 12, 90, "Commands on", []() { return !Chat::Paused(); }, [](bool on) {
                Chat::SetPaused(!on);
                Refresh();
            }, "Moderators can also type !surgeon disable and !surgeon enable");
            Switch(page, 10, 12 + Row, 90, "Reply in chat", &Config::replies, "Says in your chat when a reward is refunded or a moderator changes a command. Needs Connect Twitch");
            Text(page, 10, 30, 90, 7, 4.5f, []() { return "Who can use ! commands?"; }, Gold, Side::Middle);
            Switch(page, 10, 38, 90, "Allow Everyone", &Config::everyone, "Allow all viewers to use !commands. You and your moderators always can");
            Switch(page, 10, 38 + Row, 90, "Allow VIPs", &Config::vips, "Allow VIP users to use !commands");
            Switch(page, 10, 38 + 2 * Row, 90, "Allow Subscribers", &Config::subs, "Allow subscribers to use !commands");
            Text(page, 5, 64, 100, 6, 4, []() { return "Last command"; }, Gold, Side::Middle);
            Text(page, 5, 70, 100, 11, 3.6f, []() { return Chat::Last().empty() ? "None yet" : Chat::Last(); }, Grey, Side::Middle, true);
        }

        void SurgeonSettings(Node page, Node keyboard) {
            float y = 11;
            Toggle(page, 10, y, 90, "Try every effect in the next map", []() { return Effects::demo; }, [](bool on) {
                Effects::demo = on;
                Refresh();
            }, "Plays all effects one after another without a chat. Your score won't count");
            Switch(page, 10, y += Row, 90, "Show username in !bmsg", &Config::showName, "Adds the chatter's name under the text of a !bmsg bomb");
            Switch(page, 10, y += Row, 90, "Auto-Disable everything on Ranked maps", &Config::protectRanked, "All commands and channel points are blocked on ranked maps");
            Switch(page, 18, y += Row, 82, "BeatLeader", &Config::beatLeader, "Detect BeatLeader ranked maps for Auto-Disable");
            Switch(page, 18, y += Row, 82, "ScoreSaber", &Config::scoreSaber, "Detect ScoreSaber ranked maps for Auto-Disable");
            Switch(page, 18, y += Row, 82, "AccSaber", &Config::accSaber, "Detect AccSaber Reloaded ranked maps for Auto-Disable");
            Text(page, 10, y += Row, 45, 8, 4, []() { return "Other name for !bomb"; });
            Field(page, 58, y, 42, []() { return "!" + config.bombName; }, [keyboard]() {
                Type(keyboard, "Other name for !bomb", config.bombName, 20, [](std::string name) {
                    config.bombName = name.empty() ? "bomb" : name;
                    config.Save();
                });
            });
            Switch(page, 10, 68, 90, "Multiplayer+ effects", &Config::multiplayerEffects, "Lets effects run in a Multiplayer+ room after the room sync connects. Other multiplayer stays blocked");
            Switch(page, 10, 76, 90, "Integration API", &Config::integrationApi, "Opens the local Integration API on this headset only. Off until you turn it on");
        }
    }

    void Main(Node view) {
        constexpr float W = 110;
        auto page = Page(view, W, 108);
        auto popup = PointPopup(view), keyboard = Keyboard(view);
        std::vector<Node> groups;
        // The taller page moves its top edge up by 16 units. Offset every tab's
        // contents by the same amount so the original v1.1.0 tab position stays
        // clickable without covering the first row of controls.
        for (int i = 0; i < 5; i++)
            groups.push_back(Group(page, 16));
        CommandTiles(groups[0], W, 12, 15);
        EventTiles(groups[0], W, 44, 15);
        Text(groups[0], 5, 60, 100, 5, 2.8f, []() { return "Green is on. Flashbang is a bright flash, turn it off if you or your viewers are sensitive to flashing lights."; }, Grey, Side::Middle);
        Switch(groups[0], 10, 68, 90, "Block the same color for both hands", &Config::twoColors, "Ignores a !notecolor where both notes would look the same");
        LiveServices(groups[1], keyboard);
        Text(groups[2], 5, 12, 100, 7, 4.5f, []() { return "Channel Point settings"; }, Gold, Side::Middle);
        PointTiles(groups[2], W, 21, 15, popup);
        Text(groups[2], 10, 54, 90, 9, 3.2f, []() { return "Press an icon to turn it into a reward. Needs Connect Twitch and an Affiliate or Partner channel. Viewers get their points back when it can't start."; }, Grey, Side::Middle, true);
        ChatSettings(groups[3]);
        SurgeonSettings(groups[4], keyboard);
        Tabs(page, 0, 16, W, {"Commands", "Live Services", "Points", "Chat", "Settings"}, groups);
        Credits(page, W, 100);
        Refresh();
    }

    void Cooldowns(Node view) {
        // Keep the controller within the game's original clickable panel height.
        // Longer settings live on a second tab rather than extending controls
        // beyond the visible/hit-test area.
        auto page = Page(view, 96, 76);
        std::vector<Node> groups{Group(page), Group(page)};

        // Command cooldowns
        Switch(groups[0], 3, 8, 90, "Only one speed command at a time", &Config::speedExclusive, "If on, !faster, !superfast and !slower cannot overlap");
        for (int i = 0; i < CommandCount; i++) {
            float y = 17.0f + i * 7.0f;
            Image(groups[0], 3, y + 0.5f, 6, (Icon) i);
            Stepper(groups[0], 11, y, 82, Names[i], 5, 0, 600, [i]() { return config.cooldown[i]; }, [i](int value) {
                config.cooldown[i] = value;
                Changed();
                if (config.points[i])
                    Account::SyncRewards(true);
            });
        }

        // Effect timing and visual settings
        Stepper(groups[1], 3, 8, 90, "Effect seconds", 5, 5, 120, []() { return config.effectSeconds; }, [](int value) { config.effectSeconds = value; Changed(); });
        Stepper(groups[1], 3, 15.5f, 90, "Flash brightness", 5, 1, 200, []() { return config.flashPower; }, [](int value) { config.flashPower = value; Changed(); });
        Stepper(groups[1], 3, 23, 90, "Flash hold", 1, 0, 10, []() { return config.flashHold; }, [](int value) { config.flashHold = value; Changed(); });
        Stepper(groups[1], 3, 30.5f, 90, "Flash fade", 1, 1, 10, []() { return config.flashFade; }, [](int value) { config.flashFade = value; Changed(); });
        Stepper(groups[1], 3, 38, 90, "Text seconds", 1, 2, 15, []() { return config.textSeconds; }, [](int value) { config.textSeconds = value; Changed(); });
        Stepper(groups[1], 3, 45.5f, 90, "Ghost lead", 5, 0, 100, []() { return config.ghostLead; }, [](int value) { config.ghostLead = value; Changed(); });
        Stepper(groups[1], 3, 53, 90, "Disappear lead", 5, 0, 100, []() { return config.disappearLead; }, [](int value) { config.disappearLead = value; Changed(); });
        Text(groups[1], 3, 61, 90, 6, 2.7f, []() { return "Bomb font " + config.bombFont + ", explosion " + config.explosionStyle + ", raid cut " + config.raidCutStyle; }, Grey, Side::Middle, true);
        Toggle(groups[1], 3, 68, 90, "Note outline", []() { return config.outline; }, [](bool on) {
            if (!Account::Supporter())
                return;
            config.outline = on;
            Changed();
        }, "Saved for supporters. PC effect-bundle visual styles are not included in this Quest build");

        Tabs(page, 0, 0, 96, {"Command cooldowns", "Effect timing"}, groups);
        Refresh();
    }

    void SetupTab(Node view) {
        constexpr float W = 90;
        auto page = Page(view, W, 50);
        auto popup = PointPopup(view);
        std::vector<Node> groups{Group(page), Group(page)};
        CommandTiles(groups[0], W, 9, 12);
        EventTiles(groups[0], W, 35, 12);
        Text(groups[1], 3, 9, 84, 6, 3.6f, []() { return "Twitch: " + Account::Status(); }, White, Side::Middle);
        PointTiles(groups[1], W, 16, 14, popup);
        Tabs(page, 0, 0, W, {"Surgeon Commands", "Twitch"}, groups);
        Refresh();
    }
}

namespace Surgeon {
    void RefreshMenus() { Ui::Refresh(); }
}
