#pragma once

#include <exception>
#include <functional>

#include "Compat.hpp"
#include "paper2_scotland2/shared/logger.hpp"

inline constexpr auto logger = Paper::ConstLoggerContext("BeatSurgeon");

namespace Surgeon {
    // Nothing thrown by this mod may reach the game.
    template <class F>
    void Guard(char const* what, F&& run) {
        try {
            run();
        } catch (std::exception const& e) {
            logger.error("{}: {}", what, e.what());
        } catch (...) {
            logger.error("{}: unknown error", what);
        }
    }

    // Runs on the game's main thread
    void Later(std::function<void()> run);

    void InstallHooks();
    void RegisterMenus();
    void WatchGame();
    // Shows the current settings and chat status again, if the menu is open
    void RefreshMenus();
}
