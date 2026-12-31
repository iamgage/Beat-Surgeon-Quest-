// Writes down where everything in the menu is, for test/menu.py to draw and check.
//   g++ -std=c++20 -Itest/stub -Iinclude test/menu.cpp src/Menu.cpp && ./a.out | python3 test/menu.py
#include <cstdio>
#include <map>
#include "Account.hpp"
#include "Api.hpp"
#include "Chat.hpp"
#include "Config.hpp"
#include "Effects.hpp"
#include "Links.hpp"
#include "Menu.hpp"
#include "Room.hpp"
#include "Twitch.hpp"
using namespace Surgeon;
namespace Surgeon {
    Config config;
    Config::Config() { for (int i = 0; i < CommandCount; i++) on[i] = Commands[i].on, cooldown[i] = Commands[i].cooldown, cost[i] = 500; points[0] = points[3] = true; }
    void Config::Save() const {}
    bool supporter = false;
    namespace Effects { bool demo = false; }
    namespace Chat { std::string Last() { return "phoenixblaze0 used !glitter: for Beat Surgeon supporters. Press Connect Twitch so it can check"; } bool Paused() { return false; } void SetPaused(bool) {} void Switch(Command, bool) {} void SwitchNoteColor(bool) {} }
    namespace Twitch { std::string Clean(std::string t) { return t; } void Connect(std::string const&) {} void Disconnect() {} std::string Status() { return "Reading the chat of phoenixblaze0"; } }
    namespace Account { void SignIn() {} void SignOut() {} bool Supporter() { return supporter; } std::string Login() { return ""; } void SyncRewards(bool) {} std::string Status() { return "Signed in as phoenixblaze0. Channel points need a Twitch Affiliate or Partner channel"; } }
    namespace Links { void SignInYouTube() {} void SignOutYouTube() {} void SignInPatreon() {} void SignOutPatreon() {} std::string YouTubeStatus() { return "YouTube is not connected"; } std::string PatreonStatus() { return "Patreon is not connected"; } }
    namespace Room { std::string Status() { return "Not in a Multiplayer+ room"; } }
    namespace Api { std::string Status() { return "Integration API is off"; } }
}
namespace Surgeon::Ui {
    struct Spot { int id; };
    static int count = 0;
    static std::map<std::string, std::function<void()>> keys;
    static Node Make() { return new Spot{++count}; }
    static std::string Quote(std::string const& s) { std::string o = "\""; for (char c : s) if (c == '"') o += "\\\""; else o += c; return o + "\""; }
    static void Put(char const* kind, Node page, float x, float y, float w, float h, std::string text = "", std::string more = "") { printf("{\"kind\":\"%s\",\"page\":%d,\"x\":%g,\"y\":%g,\"w\":%g,\"h\":%g,\"text\":%s%s}\n", kind, page->id, x, y, w, h, Quote(text).c_str(), more.c_str()); }
    Node Page(Node parent, float w, float h) { auto n = Make(); printf("{\"kind\":\"page\",\"id\":%d,\"parent\":%d,\"w\":%g,\"h\":%g}\n", n->id, parent->id, w, h); return n; }
    Node Group(Node page, float y) { auto n = Make(); printf("{\"kind\":\"group\",\"id\":%d,\"parent\":%d,\"y\":%g}\n", n->id, page->id, y); return n; }
    void Text(Node p, float x, float y, float w, float h, float size, Words words, unsigned color, Side side, bool wrap) { char m[99]; snprintf(m, 99, ",\"size\":%g,\"color\":%u,\"side\":%d,\"wrap\":%d", size, color, (int) side, wrap); Put("text", p, x, y, w, h, words(), m); }
    void Button(Node p, float x, float y, float w, float h, std::string const& t, std::function<void()>, std::string const&, Flag visible) { if (!visible || visible()) Put("button", p, x, y, w, h, t); }
    void Tile(Node p, float x, float y, float s, Icon icon, Flag on, std::function<void()>, std::string const&) { Put("tile", p, x, y, s, s, "", ",\"icon\":" + std::to_string(icon) + ",\"on\":" + std::to_string(on())); }
    void Image(Node p, float x, float y, float s, Icon icon) { Put("image", p, x, y, s, s, "", ",\"icon\":" + std::to_string(icon) + ",\"on\":0"); }
    void Toggle(Node p, float x, float y, float w, std::string const& l, Flag on, std::function<void(bool)>, std::string const&) { Put("toggle", p, x, y, w, 7, l, ",\"on\":" + std::to_string(on())); }
    void Stepper(Node p, float x, float y, float w, std::string const& l, int, int, int, std::function<int()> v, std::function<void(int)>) { Put("stepper", p, x, y, w, 7, l, ",\"value\":" + std::to_string(v())); }
    void Field(Node p, float x, float y, float w, Words v, std::function<void()>) { Put("field", p, x, y, w, 8, v()); }
    void Key(Node p, float x, float y, float w, float h, std::string const& t, std::function<void()> press) { Put("key", p, x, y, w, h, t); keys[t] = press; }
    void Tabs(Node p, float x, float y, float w, std::vector<std::string> const& names, std::vector<Node> const&) { std::string all; for (auto& n : names) all += (all.empty() ? "" : "|") + n; Put("tabs", p, x, y, w, 7, all); }
    Node Popup(Node, float, float) { return Make(); }
    void Open(Node) {} void Close(Node) {} void OpenLink(std::string const&) {} void Refresh() {} bool Refreshing() { return false; }
}
int main() {
    config.channel = "phoenixblaze0";
    auto view = [](char const* name) { auto n = Ui::Make(); printf("{\"kind\":\"view\",\"id\":%d,\"name\":\"%s\"}\n", n->id, name); return n; };
    Menu::Main(view("main")); for (auto k : {"i", "a", "m", "_", "x", "Delete", "7"}) Ui::keys[k]();
    Menu::Main(view("typed")); Menu::Cooldowns(view("cooldowns")); Menu::SetupTab(view("setup"));
    supporter = true; Menu::Main(view("supporter"));
}
