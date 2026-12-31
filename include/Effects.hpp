#pragma once

#include <string>

#include "Config.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/ColorNoteVisuals.hpp"
#include "GlobalNamespace/GameNoteController.hpp"
#include "GlobalNamespace/NoteControllerBase.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/Vector3.hpp"

// The effects themselves. Main thread only.
namespace Surgeon::Effects {
    bool InMap();
    bool Multiplayer();
    // A duration effect that is already running. Instant effects are never busy.
    bool Busy(Command which);

    // Each returns false when it can't start. Seconds only count while the song plays.
    bool Rainbow(float seconds = 30);
    bool NoteColor(UnityEngine::Color left, UnityEngine::Color right, float seconds = 30);
    bool Disappear(float seconds = 30);
    bool Ghost(float seconds = 30);
    bool Bomb(std::string const& text);
    bool Speed(Command which, float seconds = 30);
    bool Flashbang();
    // Ends an effect that is running, and drops bombs that are still waiting
    void Stop(Command which);
    void StopNoteColor();

    // The next notes sparkle on their way and burst when you cut them. Looks 0 to 4 are bits from few to many, 5 is a sub, 6 a raid.
    bool Sparkle(int look, int notes);
    // Text in front of the player
    void Banner(std::string const& text);
    // In a map that has been running for a moment
    bool Playing();

    // Shows every effect in turn in the next map, to try them without a chat
    extern bool demo;

    // Called by the hooks
    void MapLoaded();
    void MapEnded(GlobalNamespace::AudioTimeSyncController* audio);
    void BeforeFrame(GlobalNamespace::AudioTimeSyncController* audio);
    void AfterFrame(GlobalNamespace::AudioTimeSyncController* audio);
    void NoteReused(GlobalNamespace::NoteControllerBase* note); // before the game sets it up again
    void NoteAppeared(GlobalNamespace::ColorNoteVisuals* visuals, GlobalNamespace::NoteControllerBase* note);
    void NoteGone(GlobalNamespace::ColorNoteVisuals* visuals);
    void NoteCut(GlobalNamespace::GameNoteController* note, UnityEngine::Vector3 where);
}
