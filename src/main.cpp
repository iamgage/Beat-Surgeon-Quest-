#include "main.hpp"

#include "Account.hpp"
#include "Config.hpp"
#include "Net.hpp"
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
    if (Surgeon::config.connect && !Surgeon::config.channel.empty())
        Surgeon::Twitch::Connect(Surgeon::config.channel);
    Surgeon::Account::Start();
    Surgeon::WatchGame();
    logger.info("Beat Surgeon {} loaded", VERSION);
}
