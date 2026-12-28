#pragma once

#include "UnityEngine/MonoBehaviour.hpp"
#include "custom-types/shared/macros.hpp"

// Hears when the player leaves the game, to switch the channel point rewards off
DECLARE_CLASS_CODEGEN(BeatSurgeon, Lifecycle, UnityEngine::MonoBehaviour) {
    DECLARE_INSTANCE_METHOD(void, OnApplicationPause, bool paused);
    DECLARE_INSTANCE_METHOD(void, OnApplicationQuit);
};
