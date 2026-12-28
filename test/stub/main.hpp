#pragma once
#include <cstdio>
#include <functional>
#include <string>
// Stands in for the game's side when checking the network code on its own
struct TestLog {
    template <class... A> void info(char const*, A&&...) {}
    template <class... A> void error(char const* what, A&&...) { puts(what); }
    void warn(char const* what) { puts(what); }
    void warn(char const* what, char const*) { puts(what); }
    void warn(char const*, char const* a, std::string const& b, int c) { printf("%s %s: curl error %d\n", a, b.c_str(), c); }
};
inline TestLog logger;
namespace Surgeon {
    template <class F> void Guard(char const*, F&& run) { run(); }
    void Later(std::function<void()> run);
}
