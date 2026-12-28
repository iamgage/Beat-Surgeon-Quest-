// Based on the chat reader of iamgage's TwitchBSR.

#include "Twitch.hpp"

#include <sys/socket.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "Chat.hpp"
#include "Events.hpp"
#include "Net.hpp"
#include "main.hpp"

namespace Surgeon::Twitch {
    namespace {
        std::atomic<int> turn = 0; // a new connection makes the old one stop
        std::mutex lock;
        std::string status = "Not connected";
        int openSocket = -1;

        void Say(int mine, std::string text) {
            {
                std::lock_guard guard(lock);
                if (mine != turn)
                    return;
                status = std::move(text);
            }
            Later(RefreshMenus);
        }

        // Twitch writes spaces and a few others differently in tags
        std::string Plain(std::string const& raw) {
            std::string text;
            for (size_t i = 0; i < raw.size(); i++) {
                if (raw[i] != '\\' || i + 1 == raw.size()) {
                    text += raw[i];
                    continue;
                }
                char next = raw[++i];
                text += next == 's' ? ' ' : next == ':' ? ';' : next == 'r' || next == 'n' ? ' ' : next;
            }
            return text;
        }

        std::map<std::string, std::string> Tags(std::string const& raw) {
            std::map<std::string, std::string> tags;
            for (size_t at = 0; at < raw.size();) {
                size_t end = std::min(raw.find(';', at), raw.size());
                auto pair = raw.substr(at, end - at);
                if (auto eq = pair.find('='); eq != std::string::npos)
                    tags[pair.substr(0, eq)] = Plain(pair.substr(eq + 1));
                at = end + 1;
            }
            return tags;
        }

        // In a shared chat, messages of the other channels come along
        bool Elsewhere(std::map<std::string, std::string>& tags) { return !tags["source-room-id"].empty() && tags["source-room-id"] != tags["room-id"]; }

        void Read(std::string const& line) {
            if (line[0] == '@' && line.find(" :tmi.twitch.tv USERNOTICE #") == line.find(' ')) {
                auto tags = Tags(line.substr(1, line.find(' ') - 1));
                if (!Elsewhere(tags))
                    Later([tags]() {
                        if (auto event = Events::Read(tags))
                            Events::Add(*event);
                    });
                return;
            }
            size_t command = line.find(" PRIVMSG #");
            size_t start = command == std::string::npos ? command : line.find(" :", command);
            if (start == std::string::npos)
                return;
            std::map<std::string, std::string> tags;
            size_t prefix = 0;
            if (line[0] == '@') {
                size_t space = line.find(' ');
                tags = Tags(line.substr(1, space - 1));
                prefix = space + 1;
            }
            Message m;
            m.id = tags["user-id"];
            m.text = line.substr(start + 2);
            m.user = tags["display-name"];
            if (m.user.empty()) {
                size_t bang = line.find('!', prefix);
                if (line[prefix] == ':' && bang != std::string::npos)
                    m.user = line.substr(prefix + 1, bang - prefix - 1);
            }
            auto badges = "," + tags["badges"];
            m.broadcaster = badges.find(",broadcaster/") != std::string::npos;
            m.mod = tags["mod"] == "1" || badges.find(",moderator/") != std::string::npos || badges.find(",lead_moderator/") != std::string::npos;
            m.vip = badges.find(",vip/") != std::string::npos;
            m.sub = tags["subscriber"] == "1" || badges.find(",founder/") != std::string::npos;
            if (int bits = std::atoi(tags["bits"].c_str()); bits > 0 && !Elsewhere(tags))
                Later([bits]() { Events::Add(Events::Bits(bits)); });
            if (m.text[0] == '!')
                Later([m]() { Chat::Handle(m); });
        }

        // Reads until the connection drops. True when it had joined the channel.
        bool Listen(Net::Line& connection, std::string const& channel, int mine) {
            std::mt19937 random(std::random_device{}());
            if (!connection.Send("CAP REQ :twitch.tv/tags twitch.tv/commands\r\nPASS SCHMOOPIIE\r\nNICK justinfan" + std::to_string(10000 + random() % 80000) + "\r\nJOIN #" + channel + "\r\n"))
                return false;
            bool joined = false, asked = false;
            std::string buffer;
            char part[4096];
            while (mine == turn) {
                int got = connection.Read(part, sizeof part, 60);
                if (got == 0 && !asked) {
                    // a quiet chat is normal, so ask Twitch if it is still there before giving up on it
                    if (!connection.Send("PING :surgeon\r\n"))
                        break;
                    asked = true;
                    continue;
                }
                if (got <= 0)
                    break;
                asked = false;
                buffer.append(part, (size_t) got);
                for (size_t end; (end = buffer.find("\r\n")) != std::string::npos; buffer.erase(0, end + 2)) {
                    auto line = buffer.substr(0, end);
                    if (line.empty())
                        continue;
                    if (line.starts_with("PING"))
                        connection.Send("PONG" + line.substr(4) + "\r\n");
                    else if (!joined && line.find(" ROOMSTATE #") != std::string::npos) { // only sent for channels that exist
                        joined = true;
                        logger.info("Reading the chat of {}", channel);
                        Say(mine, "Reading the chat of " + channel);
                    } else if (line.starts_with(":tmi.twitch.tv RECONNECT"))
                        return joined;
                    else
                        Read(line);
                }
                if (buffer.size() > 65536)
                    break;
            }
            return joined;
        }

        void Run(std::string channel, int mine) {
            int wait = 2;
            while (mine == turn) {
                Net::Line connection;
                if (connection.Open("irc.chat.twitch.tv", 6697)) {
                    int s = connection.Socket();
                    bool current;
                    {
                        std::lock_guard guard(lock);
                        current = mine == turn;
                        if (current)
                            openSocket = s;
                    }
                    if (current && Listen(connection, channel, mine))
                        wait = 2;
                    std::lock_guard guard(lock);
                    if (openSocket == s)
                        openSocket = -1;
                }
                if (mine != turn)
                    return;
                Say(mine, "Trying to reach the chat of " + channel);
                for (int i = 0; i < wait * 10 && mine == turn; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                wait = std::min(wait * 2, 30);
            }
        }

        int Stop(std::string text) {
            std::lock_guard guard(lock);
            int mine = ++turn;
            if (openSocket >= 0)
                shutdown(openSocket, SHUT_RDWR); // wakes the old thread, which closes it
            openSocket = -1;
            status = std::move(text);
            return mine;
        }
    }

    std::string Clean(std::string text) {
        std::erase_if(text, [](unsigned char c) { return std::isspace(c) || c == '@' || c == '#'; });
        while (!text.empty() && text.back() == '/')
            text.pop_back();
        text = text.substr(text.rfind('/') + 1);
        text = text.substr(0, text.find('?'));
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
        bool fits = text.size() >= 2 && text.size() <= 25 && std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
        return fits ? text : "";
    }

    void Connect(std::string const& wanted) {
        auto channel = Clean(wanted); // it goes into the connection, so nothing else than a name may
        if (channel.empty()) {
            Stop("That is not a channel name");
            RefreshMenus();
            return;
        }
        int mine = Stop("Connecting to " + channel);
        std::thread([channel, mine]() { Guard("Reading chat", [&]() { Run(channel, mine); }); }).detach();
        RefreshMenus();
    }

    void Disconnect() {
        Stop("Not connected");
        RefreshMenus();
    }

    std::string Status() {
        std::lock_guard guard(lock);
        return status;
    }
}
