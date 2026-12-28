#pragma once

#include <string>
#include <vector>

// Web requests. They wait for the answer, so never call Send from the game's main thread.
namespace Surgeon::Net {
    // Once, before anything else here
    void Start();
    struct Reply {
        int status = 0; // 0 when the server could not be reached
        std::string body;
        bool Good() const { return status >= 200 && status < 300; }
    };
    Reply Send(char const* method, std::string const& url, std::vector<std::string> const& headers, std::string const& body = "", char const* bodyType = "application/json");

    // An encrypted connection that stays open, for reading chat
    class Line {
        void* curl = nullptr;
        int number = -1;

    public:
        Line() = default;
        ~Line();
        Line(Line const&) = delete;
        bool Open(std::string const& host, int port);
        int Socket() const { return number; } // shutting this down from another thread ends Read
        bool Send(std::string const& data);
        // Bytes read, 0 when nothing came for that long, -1 when the connection is gone
        int Read(char* to, int size, int seconds);
    };
    std::string Escape(std::string const& text);
}
