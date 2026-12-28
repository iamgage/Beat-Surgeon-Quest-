#include "Chat.hpp"
#include "Effects.hpp"
#include "Events.hpp"
#include "Ranked.hpp"
#include "main.hpp"

#include "GlobalNamespace/BeatmapCharacteristicSO.hpp"
#if GAME != 1408
#include "GlobalNamespace/BeatmapCharacteristicExtensions.hpp"
#endif
#include "GlobalNamespace/BeatmapDifficulty.hpp"
#include "GlobalNamespace/BeatmapKey.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/Saber.hpp"
#include "UnityEngine/Quaternion.hpp"

using namespace GlobalNamespace;

MAKE_HOOK_MATCH(MapLoads, &GameplayCoreInstaller::InstallBindings, void, GameplayCoreInstaller* self) {
    MapLoads(self);
    Surgeon::Guard("Starting a map", []() {
        Surgeon::Effects::MapLoaded();
        Surgeon::Chat::Forget();
    });
    Surgeon::Guard("Checking a map", [&]() {
        std::string hash, mode;
        int difficulty = -1;
        if (auto data = self->_sceneSetupData) {
            auto key = data->beatmapKey;
            constexpr std::string_view prefix = "custom_level_";
            std::string id = key.levelId ? static_cast<std::string>(key.levelId) : "";
            if (id.starts_with(prefix) && id.size() >= prefix.size() + 40)
                hash = id.substr(prefix.size(), 40);
#if GAME == 1408
            if (key.beatmapCharacteristic)
                mode = static_cast<std::string>(key.beatmapCharacteristic->get_serializedName());
#else
            if (key.characteristic.value__ <= BeatmapCharacteristic::Degree90.value__) // others are only added by mods and never ranked
                mode = static_cast<std::string>(BeatmapCharacteristicExtensions::SerializedName(key.characteristic));
#endif
            difficulty = (int) key.difficulty.value__;
        }
        Surgeon::Ranked::Check(hash, mode, difficulty);
    });
}

MAKE_HOOK_MATCH(SongFrame, &AudioTimeSyncController::Update, void, AudioTimeSyncController* self) {
    Surgeon::Guard("Changing the speed", [&]() { Surgeon::Effects::BeforeFrame(self); });
    SongFrame(self);
    Surgeon::Guard("Running the effects", [&]() {
        Surgeon::Effects::AfterFrame(self);
        Surgeon::Events::Tick();
        Surgeon::Chat::Tick();
    });
}

MAKE_HOOK_MATCH(SongGone, &AudioTimeSyncController::OnDestroy, void, AudioTimeSyncController* self) {
    Surgeon::Guard("Ending a map", [&]() { Surgeon::Effects::MapEnded(self); });
    SongGone(self);
}

MAKE_HOOK_MATCH(NoteInit, &ColorNoteVisuals::HandleNoteControllerDidInit, void, ColorNoteVisuals* self, NoteControllerBase* note) {
    Surgeon::Guard("Restoring a note", [&]() { if (note) Surgeon::Effects::NoteReused(note); });
    NoteInit(self, note);
    Surgeon::Guard("Changing a note", [&]() { if (note) Surgeon::Effects::NoteAppeared(self, note); });
}

MAKE_HOOK_MATCH(NoteDestroyed, &ColorNoteVisuals::OnDestroy, void, ColorNoteVisuals* self) {
    Surgeon::Guard("Forgetting a note", [&]() { Surgeon::Effects::NoteGone(self); });
    NoteDestroyed(self);
}

MAKE_HOOK_MATCH(NoteIsCut, &GameNoteController::HandleCut, void, GameNoteController* self, Saber* saber, UnityEngine::Vector3 point, UnityEngine::Quaternion orientation, UnityEngine::Vector3 direction, bool allowBadCut) {
    NoteIsCut(self, saber, point, orientation, direction, allowBadCut);
    Surgeon::Guard("Setting off a bomb", [&]() { Surgeon::Effects::NoteCut(self, point); });
}

void Surgeon::InstallHooks() {
    INSTALL_HOOK(logger, MapLoads);
    INSTALL_HOOK(logger, SongFrame);
    INSTALL_HOOK(logger, SongGone);
    INSTALL_HOOK(logger, NoteInit);
    INSTALL_HOOK(logger, NoteDestroyed);
    INSTALL_HOOK(logger, NoteIsCut);
}
