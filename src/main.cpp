#include "main.hpp"

#include "Account.hpp"
#include "Api.hpp"
#include "Chat.hpp"
#include "Config.hpp"
#include "Life.hpp"
#include "Links.hpp"
#include "Net.hpp"
#include "Room.hpp"
#include "Twitch.hpp"

#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "custom-types/shared/register.hpp"
#include "scotland2/shared/modloader.h"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

void Surgeon::Later(std::function<void()> run) {
    BSML::MainThreadScheduler::Schedule([run = std::move(run)]() { Guard("A task", run); });
}

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    Surgeon::Guard("Reading the settings", []() { Surgeon::config.Load(); });
}

extern "C" __attribute__((visibility("default"))) void late_load() noexcept {
    Paper::Logger::RegisterFileContextId("BeatSurgeon");
    Surgeon::StartIl2cpp();
    Surgeon::Net::Start();
    BSML::Init();
    custom_types::Register::AutoRegister();
    Surgeon::InstallHooks();
    Surgeon::RegisterMenus();
    Surgeon::Life::Watch();
    if (auto channel = Surgeon::Twitch::Clean(Surgeon::config.channel); Surgeon::config.connect && !channel.empty()) {
        Surgeon::config.channel = channel;
        Surgeon::Twitch::Connect(channel);
    }
    Surgeon::Account::Start();
    Surgeon::Links::Start();
    Surgeon::Room::Start();
    Surgeon::Api::Start();
    // The song hook also drains the queue. Keep the menu pump on a separate frame:
    // Schedule() runs inline when called from Unity's main thread, which would recurse forever.
    static void (*pump)() = +[]() {
        Surgeon::Chat::Tick();
        Surgeon::Room::Tick();
        Surgeon::Api::Apply();
        BSML::MainThreadScheduler::ScheduleNextFrame([]() {
            Surgeon::Guard("A task", []() { pump(); });
        });
    };
    Surgeon::Later([]() { pump(); });
    logger.info("Beat Surgeon {} loaded", VERSION);
}
