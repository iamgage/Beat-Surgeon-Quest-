#include "Lifecycle.hpp"

#include "Account.hpp"
#include "main.hpp"

#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"

DEFINE_TYPE(BeatSurgeon, Lifecycle);

void BeatSurgeon::Lifecycle::OnApplicationPause(bool paused) {
    Surgeon::Guard("Pausing", [&]() { Surgeon::Account::Away(paused); });
}

void BeatSurgeon::Lifecycle::OnApplicationQuit() {
    Surgeon::Guard("Closing", []() { Surgeon::Account::Quit(); });
}

void Surgeon::WatchGame() {
    Later([]() {
        auto object = UnityEngine::GameObject::New_ctor("BeatSurgeonLifecycle");
        UnityEngine::Object::DontDestroyOnLoad(object);
        object->AddComponent<BeatSurgeon::Lifecycle*>();
    });
}
