// Runs the mod's network code for the headset's processor against the real servers, without a login.
#include "Net.hpp"
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include "libcurl/shared/curl.h"

// Names can't be looked up outside Android, so the build does that first: ADDRESSES="name:443:1.2.3.4 ..."
extern "C" CURLcode __real_curl_easy_perform(CURL*);
extern "C" CURLcode __wrap_curl_easy_perform(CURL* curl) {
    curl_slist* list = nullptr;
    std::istringstream all(getenv("ADDRESSES"));
    for (std::string one; all >> one;)
        list = curl_slist_append(list, one.c_str());
    curl_easy_setopt(curl, CURLOPT_RESOLVE, list);
    return __real_curl_easy_perform(curl);
}

// Android wants this much alignment from a static program
alignas(64) thread_local volatile char room[64];

int main() {
    room[0] = 1;
    auto about = curl_version_info(CURLVERSION_NOW);
    printf("%s, %s\n", about->version, about->ssl_version ? about->ssl_version : "no TLS");
    int bad = 0;
    auto check = [&](char const* method, char const* url, int want, char const* body = "") {
        auto reply = Surgeon::Net::Send(method, url, {}, body);
        printf("%s %s %s: %d, expected %d\n", reply.status == want ? "ok " : "BAD", method, url, reply.status, want);
        bad += reply.status != want;
    };
    check("GET", "https://phoenixblaze0.duckdns.org/token?state=0123456789abcdef0123456789abcdef", 404);
    check("GET", "https://api.twitch.tv/helix/users", 401);
    check("PATCH", "https://api.twitch.tv/helix/channel_points/custom_rewards?broadcaster_id=1&id=1", 401, "{\"is_enabled\":false}");
    // the ranked checks, with a map every site knows or answers "unknown" to
    auto json = [&](char const* url) {
        auto reply = Surgeon::Net::Send("GET", url, {});
        bool ok = reply.status == 404 || (reply.Good() && !reply.body.empty() && reply.body[0] == '{');
        printf("%s GET %s: %d %.60s\n", ok ? "ok " : "BAD", url, reply.status, reply.body.c_str());
        bad += !ok;
    };
    json("https://api.beatleader.com/leaderboards/hash/fda568fc27c20d21f8dc6f3709b49b5cc96723be");
    json("https://scoresaber.com/api/leaderboard/by-hash/fda568fc27c20d21f8dc6f3709b49b5cc96723be/info?difficulty=9&gameMode=SoloStandard");
    json("https://api.accsaberreloaded.com/v1/maps/hash/fda568fc27c20d21f8dc6f3709b49b5cc96723be");
    check("GET", "https://wrong.host.badssl.com/", 0); // a server that isn't who it says it is
    check("GET", "https://self-signed.badssl.com/", 0);
    // Twitch chat, encrypted
    auto chat = [&](char const* host, bool want) {
        Surgeon::Net::Line line;
        std::string text;
        if (line.Open(host, 6697) && line.Send("CAP REQ :twitch.tv/tags twitch.tv/commands\r\nPASS SCHMOOPIIE\r\nNICK justinfan51234\r\nJOIN #twitch\r\n")) {
            char part[4096];
            for (int i = 0; i < 20 && text.find("ROOMSTATE #twitch") == std::string::npos; i++)
                if (int got = line.Read(part, sizeof part, 2); got > 0)
                    text.append(part, (size_t) got);
                else if (got < 0)
                    break;
        }
        bool joined = text.find("ROOMSTATE #twitch") != std::string::npos;
        printf("%s chat at %s: %s\n", joined == want ? "ok " : "BAD", host, joined ? "joined" : "refused");
        bad += joined != want;
    };
    chat("irc.chat.twitch.tv", true);
    chat("fake-chat.test", false); // Twitch's server under a name that isn't its own
    return bad;
}
