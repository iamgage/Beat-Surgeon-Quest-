// Behaviour and numbers follow Beat Surgeon for PC by PhoenixBlaze0.

#include "Effects.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <list>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Account.hpp"
#include "Ranked.hpp"
#include "Room.hpp"
#include "main.hpp"

#if GAME == 1408
#include "metacore/shared/game.hpp"
#else
#include "metacore-bs/shared/game.hpp"
#endif

#include "GlobalNamespace/BombExplosionEffect.hpp"
#include "GlobalNamespace/BombNoteController.hpp"
#include "GlobalNamespace/ColorType.hpp"
#include "GlobalNamespace/FlyingScoreEffect.hpp"
#include "GlobalNamespace/MaterialPropertyBlockController.hpp"
#include "GlobalNamespace/MultiplayerController.hpp"
#include "GlobalNamespace/NoteData.hpp"
#include "GlobalNamespace/NoteVisualModifierType.hpp"
#include "GlobalNamespace/NoteCutParticlesEffect.hpp"
#include "GlobalNamespace/TubeBloomPrePassLight.hpp"
#include "TMPro/TMP_FontAsset.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshPro.hpp"
#include "UnityEngine/AudioSource.hpp"
#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Color32.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/MaterialPropertyBlock.hpp"
#include "UnityEngine/Mesh.hpp"
#include "UnityEngine/MeshFilter.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Resources.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"

using namespace GlobalNamespace;
using namespace UnityEngine;

namespace Surgeon::Effects {
    bool demo = false;

    namespace {
        constexpr float RainbowSpeed = 0.1f; // colour circles a second
        constexpr float BombTimeout = 3, BombPause = 0.25f;
        constexpr float TextDistance = 10;
        constexpr int BombPool = 6, TextPool = 10;

        // A note on its way to the player that an effect is changing. The game reuses its notes,
        // so everything done to one has to be undone before its next use.
        struct Note {
            ColorNoteVisuals* visuals;
            float hitTime, seenAt;
            bool left;
            bool ghost = false, disappear = false, overlaysHidden = false;
            std::vector<MeshRenderer*> cubes, overlays;
            GameObject* bomb = nullptr;
            int glitter = -1; // the look it bursts into when cut
            float nextSpark = 0;
            Color base;
            Color own; // what the game gave it
        };
        std::unordered_map<NoteControllerBase*, Note> notes;
        bool foundNote = false; // logged once a map

        float rainbowLeft = 0, colorLeft = 0, disappearLeft = 0, ghostLeft = 0, speedLeft = 0, hue = 0;
        Color leftColor, rightColor;
        bool ghostStarted = false; // the first ghost note stays whole, as a warning

        std::deque<std::string> bombs; // texts of bombs that still have to be cut
        NoteControllerBase* bombNote = nullptr;
        float bombAge = 0, bombWait = 0;

        int speedKind = -1;
        float speedFactor = 1, normalScale = 1;
        bool scaled = false;

        struct Light { TubeBloomPrePassLight* light; Color color; float power; };
        std::vector<Light> lights, cachedLights;
        float flashAge = -1;
        bool flashHeld = false;

        struct Text { SafePtrUnity<TMPro::TextMeshPro> text; Vector3 from, to; float age = 0; };
        std::list<Text> texts;
        std::vector<SafePtrUnity<TMPro::TextMeshPro>> spareTexts;
        SafePtrUnity<TMPro::TMP_FontAsset> font;
        SafePtrUnity<Material> fontLook; // from the game's own flying score, the font's standard one doesn't show on Quest
        int fontLayer = 0;

        SafePtrUnity<Mesh> bombMesh;
        SafePtrUnity<Material> bombLook;
        Vector3 bombScale{1, 1, 1};
        std::vector<GameObject*> spareBombs;
        std::list<SafePtrUnity<GameObject>> ownBombs; // keeps every bomb from being garbage collected

        // False for objects the game has destroyed too, which a plain pointer check misses
        template <class T>
        bool Alive(T* object) { return object && static_cast<bool>(UnityW<T>(object)); }

        void FreeBomb(GameObject*& bomb) {
            if (Alive(bomb)) {
                bomb->SetActive(false);
                bomb->get_transform()->SetParent(nullptr, false);
                spareBombs.push_back(bomb);
            }
            bomb = nullptr;
        }

        GameObject* NewBomb() {
            auto bomb = static_cast<GameObject*>(GameObject::New_ctor("BeatSurgeonBomb"));
            ownBombs.emplace_back() = bomb;
            return bomb;
        }
        SafePtrUnity<BombExplosionEffect> explosion;

        struct Look { uint8_t r, g, b; int sparkles, pieces; };
        // The game's own cut already sprays 150 and 50, with less than that nobody sees a difference
        constexpr Look Looks[] = {
            {255, 255, 255, 120, 40},
            {170, 80, 255, 140, 45},
            {0, 255, 120, 160, 50},
            {50, 130, 255, 180, 60},
            {255, 60, 60, 220, 70},
            {190, 110, 255, 140, 45},
            {255, 180, 40, 160, 50},
        };
        std::deque<int> sparkles; // looks for the next notes that appear
        SafePtrUnity<NoteCutParticlesEffect> sparkler;
        std::deque<std::string> banners;
        float bannerWait = 0;

        using SongState = decltype(std::declval<AudioTimeSyncController&>().get_state());
        SafePtrUnity<AudioTimeSyncController> song;
        bool multiplayer = false;
        float clock = 0; // seconds the song has been playing
        int demoStep = 0;
        float demoNext = 0;
        bool demoRunning = false;

        Color Fade(Color a, Color b, float t) { return Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
        Vector3 Along(Vector3 a, Vector3 b, float t) { return Vector3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }

        Color Hue(float h) {
            auto part = [h](float offset) {
                float v = std::abs(std::fmod(h * 6 + offset, 6.0f) - 3) - 1;
                return 0.15f + 0.85f * std::clamp(v, 0.0f, 1.0f); // 85% saturation
            };
            return Color(part(0), part(4), part(2), 1);
        }

        void Paint(ColorNoteVisuals* visuals, Color color) {
            color.a = visuals->_defaultColorAlpha;
            for (auto controller : visuals->_materialPropertyBlockControllers)
                if (controller)
                    if (auto block = controller->get_materialPropertyBlock()) {
                        block->SetColor(ColorNoteVisuals::getStaticF__colorId(), color);
                        controller->ApplyChanges();
                    }
        }

        void Show(std::vector<MeshRenderer*> const& list, bool on) {
            for (auto renderer : list)
                if (Alive(renderer) && renderer->get_enabled() != on)
                    renderer->set_enabled(on);
        }

        // Cube, and arrow or dot, of a note
        void Collect(Note& note, NoteControllerBase* root) {
            if (!note.cubes.empty() || !note.overlays.empty())
                return;
            // The game switches the cube on or off only after this runs, so whether it is on right now says nothing
            auto normal = As<GameNoteController>(static_cast<NoteControllerBase*>(root));
            bool cubeHidden = normal && normal->_noteVisualModifierType.value__ == NoteVisualModifierType::Ghost.value__;
            for (auto renderer : root->GetComponentsInChildren<MeshRenderer*>(true)) {
                if (!renderer)
                    continue;
                std::string name = static_cast<std::string>(renderer->get_name());
                auto material = renderer->get_sharedMaterial();
                std::string look = material ? static_cast<std::string>(material->get_name()) : "";
                if (name == "NoteCube" || look.starts_with("NoteHD")) {
                    if (!cubeHidden)
                        note.cubes.push_back(renderer);
                } else if (renderer->get_enabled() && (name.find("Arrow") != std::string::npos || name.find("Circle") != std::string::npos))
                    note.overlays.push_back(renderer); // the other one of the two must stay hidden
            }
            if (!foundNote) {
                foundNote = true;
                logger.info("A note has {} cubes and {} arrows or dots", note.cubes.size(), note.overlays.size());
            }
        }

        // Puts a note back the way the game made it
        void Restore(Note& note) {
            Show(note.cubes, true);
            Show(note.overlays, true);
            FreeBomb(note.bomb);
        }

        void Forget(NoteControllerBase* controller) {
            auto it = notes.find(controller);
            if (it == notes.end())
                return;
            Restore(it->second);
            if (it->second.glitter >= 0)
                sparkles.push_front(it->second.glitter); // missed, so another note gets it
            notes.erase(it);
            if (bombNote == controller) { // missed, so the next note gets it
                bombNote = nullptr;
                bombWait = BombPause;
            }
        }

        void RememberBomb() {
            if (bombMesh && bombLook)
                return;
            for (auto prefab : Resources::FindObjectsOfTypeAll<BombNoteController*>()) {
                if (!prefab)
                    continue;
                for (auto filter : prefab->GetComponentsInChildren<MeshFilter*>(true)) {
                    auto renderer = filter ? filter->GetComponent<MeshRenderer*>() : nullptr;
                    if (!renderer || !filter->get_sharedMesh() || !renderer->get_sharedMaterial())
                        continue;
                    bombMesh = filter->get_sharedMesh();
                    bombLook = renderer->get_sharedMaterial();
                    bombScale = filter->get_transform()->get_localScale();
                    return;
                }
            }
        }

        GameObject* MakeBomb(NoteControllerBase* note) {
            RememberBomb();
            if (!bombMesh || !bombLook) {
                logger.warn("Found no bomb to copy");
                return nullptr;
            }
            GameObject* bomb = nullptr;
            while (!spareBombs.empty() && !Alive(bomb)) {
                bomb = spareBombs.back();
                spareBombs.pop_back();
            }
            if (!Alive(bomb))
                bomb = NewBomb();
            auto filter = bomb->GetComponent<MeshFilter*>();
            if (!filter)
                filter = bomb->AddComponent<MeshFilter*>();
            filter->set_sharedMesh(bombMesh.ptr());
            auto renderer = bomb->GetComponent<MeshRenderer*>();
            if (!renderer)
                renderer = bomb->AddComponent<MeshRenderer*>();
            renderer->set_sharedMaterial(bombLook.ptr());
            bomb->SetActive(true);
            bomb->set_layer(note->get_gameObject()->get_layer());
            auto transform = bomb->get_transform();
            transform->SetParent(note->get_transform(), false);
            transform->set_localScale(bombScale);
            return bomb;
        }

        void RememberFont() {
            if (font && fontLook)
                return;
            for (auto effect : Resources::FindObjectsOfTypeAll<FlyingScoreEffect*>())
                if (effect && effect->_text && effect->_text->get_font() && effect->_text->get_fontSharedMaterial()) {
                    font = effect->_text->get_font();
                    fontLook = effect->_text->get_fontSharedMaterial();
                    fontLayer = effect->_text->get_gameObject()->get_layer();
                    return;
                }
            if (font)
                return;
            for (auto any : Resources::FindObjectsOfTypeAll<TMPro::TMP_FontAsset*>())
                if (any && static_cast<std::string>(any->get_name()).find("Teko") != std::string::npos) {
                    font = any;
                    return;
                }
        }

        TMPro::TextMeshPro* TakeText() {
            while (!spareTexts.empty()) {
                auto spare = spareTexts.back();
                spareTexts.pop_back();
                if (spare)
                    return spare.ptr();
            }
            auto object = static_cast<GameObject*>(GameObject::New_ctor("BeatSurgeonText"));
            Object::DontDestroyOnLoad(object); // made while the map loads, the scene it starts in goes away
            TMPro::TextMeshPro* text = object->AddComponent<TMPro::TextMeshPro*>();
            text->get_rectTransform()->set_sizeDelta({12, 4});
            text->set_richText(false); // viewers write this
            text->set_enableWordWrapping(true);
            text->set_alignment(TMPro::TextAlignmentOptions::Center);
            text->set_fontSize(4);
            return text;
        }

        void FreeText(TMPro::TextMeshPro* text) {
            if (!text)
                return;
            text->set_text("");
            text->get_gameObject()->SetActive(false);
            spareTexts.emplace_back() = text;
        }

        void Say(std::string const& what, Vector3 where) {
            RememberFont();
            auto text = TakeText();
            text->get_gameObject()->SetActive(true);
            text->get_gameObject()->set_layer(fontLayer);
            if (font)
                text->set_font(font.ptr());
            if (fontLook)
                text->set_fontSharedMaterial(fontLook.ptr());
            text->set_color(Color(1, 0.92f, 0.016f, 1));
            text->set_text(what);
            logger.info("Showing a text, {}", fontLook ? "with the game's look" : "without the game's look");

            Vector3 forward(0, 0, 1);
            if (auto camera = Camera::get_main())
                forward = camera->get_transform()->get_forward();
            forward.y = 0;
            float length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
            forward = length > 0.1f ? Vector3(forward.x / length, 0, forward.z / length) : Vector3(0, 0, 1);
            Vector3 from(where.x, where.y + 0.5f, where.z);
            Vector3 to(where.x + forward.x * TextDistance, where.y + 2, where.z + forward.z * TextDistance);
            text->get_transform()->set_position(from);
            text->get_transform()->set_rotation(Quaternion::LookRotation(forward, Vector3(0, 1, 0)));
            if (texts.size() >= 12) {
                FreeText(texts.front().text.ptr());
                texts.pop_front();
            }
            auto& moving = texts.emplace_back();
            moving.text = text;
            moving.from = from;
            moving.to = to;
        }

        void MoveTexts(float passed) {
            texts.remove_if([&](Text& t) {
                if (!t.text)
                    return true;
                t.age += passed;
                float at = t.age / std::max(1, config.textSeconds);
                if (at >= 1) {
                    FreeText(t.text.ptr());
                    return true;
                }
                auto transform = t.text->get_transform();
                transform->set_position(Along(t.from, t.to, at));
                float size = std::sin(at * (float) M_PI) * 0.3f + 1;
                transform->set_localScale({size, size, size});
                auto color = Fade(Color(1, 0.92f, 0.016f, 1), Color(1, 0, 0, 1), at);
                color.a = 1 - at;
                t.text->set_color(color);
                return false;
            });
        }

        void Flash(float passed) {
            if (flashAge < 0)
                return;
            flashAge += passed;
            float hold = (float) config.flashHold, fade = (float) std::max(1, config.flashFade), power = (float) config.flashPower;
            float back = std::clamp((flashAge - hold) / fade, 0.0f, 1.0f);
            if (back <= 0 && flashHeld)
                return; // hold: values were set once
            for (auto& l : lights) {
                if (!Alive(l.light))
                    continue;
                l.light->set_color(Fade(Color(1, 1, 1, 1), l.color, back));
                l.light->set_bloomFogIntensityMultiplier(l.power * (power + (1 - power) * back));
                if (back > 0)
                    l.light->Refresh();
            }
            flashHeld = back <= 0;
            if (back >= 1) {
                lights.clear();
                flashAge = -1;
                flashHeld = false;
            }
        }

        void ShowBanner(float passed) {
            bannerWait = std::max(0.0f, bannerWait - passed);
            if (banners.empty() || bannerWait > 0)
                return;
            auto camera = Camera::get_main();
            Vector3 at = camera ? camera->get_transform()->get_position() : Vector3(0, 1.7f, 0);
            Say(banners.front(), Vector3(at.x, at.y + 0.6f, at.z + 5));
            banners.pop_front();
            bannerWait = 2.5f;
        }

        bool FindSparkler() {
            if (!sparkler)
                for (auto effect : Resources::FindObjectsOfTypeAll<NoteCutParticlesEffect*>())
                    if (effect && effect->get_isActiveAndEnabled()) {
                        sparkler = effect;
                        break;
                    }
            return (bool) sparkler;
        }

        void Spray(Vector3 where, Look const& look) {
            if (FindSparkler())
                sparkler->SpawnParticles(where, Vector3(1, 0, 0), Vector3(0, 1, 0), 10, Vector3(0, 0, 0), Color32(0, look.r, look.g, look.b, 255), look.sparkles, look.pieces, 2);
        }

        // Sparks around a glitter note on its way to the player, so you can see it coming
        void Glitter(Note& note, NoteControllerBase* controller) {
            if (rainbowLeft <= 0)
                Paint(note.visuals, Fade(note.base, Color(1, 1, 1, 1), 0.3f + 0.3f * std::sin(clock * 16)));
            if (clock < note.nextSpark || !FindSparkler() || !sparkler->_sparklesPS)
                return;
            note.nextSpark = clock + 0.07f;
            auto look = Looks[note.glitter];
            auto spark = sparkler->_sparklesPSEmitParams;
            spark.set_position(controller->get_transform()->get_position());
            spark.set_startColor(Color32(0, look.r, look.g, look.b, 255));
            sparkler->_sparklesPS->Emit(spark, 5);
        }

        void NormalSpeed(AudioTimeSyncController* audio) {
            if (!scaled)
                return;
            scaled = false;
            audio->_timeScale = normalScale;
            if (audio->_audioSource)
                audio->_audioSource->set_pitch(normalScale);
        }

        void DropPools() {
            for (auto& text : texts)
                if (text.text)
                    Object::Destroy(text.text->get_gameObject());
            for (auto& text : spareTexts)
                if (text)
                    Object::Destroy(text->get_gameObject());
            for (auto& bomb : ownBombs)
                if (bomb)
                    Object::Destroy(bomb.ptr());
            ownBombs.clear();
            texts.clear();
            spareTexts.clear();
            spareBombs.clear();
            font = nullptr;
            fontLook = nullptr;
            bombMesh = nullptr;
            bombLook = nullptr;
            explosion = nullptr;
            cachedLights.clear();
        }

        void Reset() {
            for (auto& [controller, note] : notes)
                Restore(note);
            notes.clear();
            bombs.clear();
            lights.clear();
            DropPools();
            sparkles.clear();
            banners.clear();
            bannerWait = 0;
            sparkler = nullptr;
            bombNote = nullptr;
            rainbowLeft = colorLeft = disappearLeft = ghostLeft = speedLeft = 0;
            bombAge = bombWait = clock = 0;
            flashAge = -1;
            flashHeld = false;
            speedKind = -1;
            speedFactor = 1;
            scaled = false;
            demoRunning = false;
            foundNote = false;
        }

        void RunDemo() {
            if (!demoRunning || clock < demoNext)
                return;
            demoNext = clock + 9;
            switch (demoStep++) {
                case 0: if (config.on[Command::Rainbow]) Rainbow(7); break;
                case 1: if (config.noteColor) NoteColor(Color(1, 0.41f, 0.71f, 1), Color(0.25f, 0.88f, 0.82f, 1), 7); break;
                case 2: if (config.on[Command::Ghost]) Ghost(7); break;
                case 3: if (config.on[Command::Disappear]) Disappear(7); break;
                case 4: if (config.on[Command::Bomb]) Bomb("Beat Surgeon"); break;
                case 5: if (config.on[Command::Flashbang]) Flashbang(); break;
                case 6: if (config.on[Command::Faster]) Speed(Command::Faster, 7); break;
                case 7: if (config.on[Command::SuperFast]) Speed(Command::SuperFast, 7); break;
                case 8: if (config.on[Command::Slower]) Speed(Command::Slower, 7); break;
                case 9: if (config.bitEffects) Sparkle(1, 12); break;
                case 10: if (config.subEffects) { Banner("Beat Surgeon\nSubscribed at Tier 1!"); Sparkle(5, 10); } break;
                case 11: if (config.raidEffects) { Banner("Beat Surgeon\nis raiding!"); Sparkle(6, 15); } break;
                default: demoRunning = false; break;
            }
            logger.info("Demo step {}", demoStep);
        }
    }

    bool InMap() { return song && song->get_isActiveAndEnabled() && song->get_state().value__ != SongState::Stopped.value__; }
    bool Multiplayer() { return multiplayer && !Room::Synced(); }

    bool Busy(Command which) {
        switch (which) {
            case Command::Rainbow: return rainbowLeft > 0 || colorLeft > 0;
            case Command::Disappear: return disappearLeft > 0;
            case Command::Ghost: return ghostLeft > 0;
            case Command::Faster:
            case Command::SuperFast:
            case Command::Slower: return speedLeft > 0;
            case Command::Flashbang: return !lights.empty();
            default: return false;
        }
    }

    bool Rainbow(float seconds) {
        colorLeft = 0;
        rainbowLeft = seconds;
        hue = 0;
        return true;
    }

    bool NoteColor(Color left, Color right, float seconds) {
        rainbowLeft = 0;
        colorLeft = seconds;
        leftColor = left;
        rightColor = right;
        return true;
    }

    bool Disappear(float seconds) {
        disappearLeft = seconds;
        return true;
    }

    bool Ghost(float seconds) {
        ghostLeft = seconds;
        ghostStarted = false;
        return true;
    }

    bool Bomb(std::string const& text) {
        if (bombs.size() >= 50)
            return false;
        bombs.push_back(text);
        return true;
    }

    bool Speed(Command which, float seconds) {
        if (!song || (config.speedExclusive && speedLeft > 0 && speedKind != which))
            return false;
        MetaCore::Game::DisableScoreSubmissionOnce(MOD_ID);
        speedKind = which;
        speedFactor = which == Command::Faster ? 1.2f : which == Command::SuperFast ? 1.5f : 0.85f;
        speedLeft = seconds;
        return true;
    }

    bool Flashbang() {
        if (cachedLights.empty())
            for (auto light : Resources::FindObjectsOfTypeAll<TubeBloomPrePassLight*>())
                if (light && light->get_isActiveAndEnabled())
                    cachedLights.push_back({light, light->get_color(), light->get_bloomFogIntensityMultiplier()});
        lights = cachedLights;
        logger.info("Flashing {} lights", lights.size());
        if (lights.empty())
            return false;
        flashAge = 0;
        flashHeld = false;
        for (auto& l : lights) {
            if (!Alive(l.light))
                continue;
            l.light->set_color(Color(1, 1, 1, 1));
            l.light->set_bloomFogIntensityMultiplier(l.power * (float) config.flashPower);
            l.light->Refresh();
        }
        flashHeld = true;
        return true;
    }

    void StopNoteColor() { colorLeft = std::min(colorLeft, 0.0001f); }

    void Stop(Command which) {
        // The next frame sees these run out and puts the notes back
        auto end = [](float& left) { left = std::min(left, 0.0001f); };
        switch (which) {
            case Command::Rainbow: end(rainbowLeft); break;
            case Command::Disappear: end(disappearLeft); break;
            case Command::Ghost: end(ghostLeft); break;
            case Command::Bomb:
                bombs.clear();
                if (bombNote)
                    Forget(bombNote);
                break;
            case Command::Faster:
            case Command::SuperFast:
            case Command::Slower:
                if (speedKind == which)
                    end(speedLeft);
                break;
            default: break;
        }
    }

    bool Sparkle(int look, int count) {
        if (look < 0 || look > 6 || sparkles.size() >= 1024)
            return false;
        for (; count > 0 && sparkles.size() < 1024; count--)
            sparkles.push_back(look);
        return true;
    }

    void Banner(std::string const& text) {
        if (banners.size() < 20)
            banners.push_back(text);
    }

    bool Playing() { return InMap() && clock > 2; }

    void MapLoaded() {
        Reset();
        RememberBomb();
        RememberFont();
        for (int i = 0; i < BombPool; i++) {
            auto bomb = NewBomb();
            if (bombMesh)
                bomb->AddComponent<MeshFilter*>()->set_sharedMesh(bombMesh.ptr());
            if (bombLook)
                bomb->AddComponent<MeshRenderer*>()->set_sharedMaterial(bombLook.ptr());
            bomb->SetActive(false);
            spareBombs.push_back(bomb);
        }
        std::vector<TMPro::TextMeshPro*> made;
        for (int i = 0; i < TextPool; i++)
            made.push_back(TakeText());
        for (auto text : made)
            FreeText(text);
        for (auto light : Resources::FindObjectsOfTypeAll<TubeBloomPrePassLight*>())
            if (light && light->get_isActiveAndEnabled())
                cachedLights.push_back({light, light->get_color(), light->get_bloomFogIntensityMultiplier()});
        for (auto effect : Resources::FindObjectsOfTypeAll<BombExplosionEffect*>())
            if (effect && effect->get_isActiveAndEnabled()) {
                explosion = effect;
                break;
            }
        auto controller = Object::FindObjectOfType<MultiplayerController*>();
        multiplayer = controller && controller->get_isActiveAndEnabled();
        if (demo && !multiplayer) {
            demo = false;
            demoRunning = true;
            demoStep = 0;
            demoNext = 3;
            RefreshMenus();
        }
    }

    void MapEnded(AudioTimeSyncController* audio) {
        if (song && song.ptr() != audio)
            return;
        Reset();
        song = nullptr;
    }

    void BeforeFrame(AudioTimeSyncController* audio) {
        if (speedLeft <= 0) {
            NormalSpeed(audio);
            return;
        }
        if (!scaled) {
            normalScale = audio->get_timeScale();
            scaled = true;
        }
        float scale = normalScale * speedFactor;
        audio->_timeScale = scale;
        if (audio->_audioSource && audio->_audioSource->get_pitch() != scale)
            audio->_audioSource->set_pitch(scale);
    }

    void AfterFrame(AudioTimeSyncController* audio) {
        if (!song || song.ptr() != audio)
            song = audio;
        if (audio->get_state().value__ != SongState::Playing.value__)
            return;
        float passed = Time::get_deltaTime(), now = audio->get_songTime();
        clock += passed;
        if (demoRunning && demoStep == 0 && clock >= demoNext && Ranked::Blocks()) {
            if (clock < 15)
                return; // still checking if this map is ranked
            logger.info("No demo on a ranked map");
            demoRunning = false;
        }
        RunDemo();

        bool wasColored = rainbowLeft > 0 || colorLeft > 0;
        bool wasGhost = ghostLeft > 0, wasDisappear = disappearLeft > 0;
        for (auto left : {&rainbowLeft, &colorLeft, &disappearLeft, &ghostLeft, &speedLeft})
            *left = std::max(0.0f, *left - passed);
        bool colorOver = wasColored && rainbowLeft <= 0 && colorLeft <= 0;
        bool ghostOver = wasGhost && ghostLeft <= 0, disappearOver = wasDisappear && disappearLeft <= 0;
        bombWait = std::max(0.0f, bombWait - passed);
        hue = std::fmod(hue + passed * RainbowSpeed, 1.0f);
        Color left = Hue(hue), right = Hue(std::fmod(hue + 0.5f, 1.0f));

        std::vector<NoteControllerBase*> gone;
        for (auto& [controller, note] : notes) {
            if (clock - note.seenAt > 0.5f && !controller->get_gameObject()->get_activeInHierarchy()) {
                gone.push_back(controller); // cut or missed, back in the game's pool
                continue;
            }
            if (colorOver) {
                note.base = note.own;
                Paint(note.visuals, note.own);
            }
            if (rainbowLeft > 0)
                Paint(note.visuals, note.left ? left : right);
            if (note.glitter >= 0)
                Glitter(note, controller);
            // The game switches a note's cube back on after setting the note up, so hiding it once is not enough
            if (note.bomb) {
                Show(note.cubes, false);
                Show(note.overlays, false);
                continue;
            }
            if (note.ghost && ghostOver) {
                note.ghost = false;
                Show(note.cubes, true);
                Show(note.overlays, true);
                note.overlaysHidden = false;
            }
            // arrows that are already gone stay gone, or they would flash up just before the hit
            if (note.disappear && disappearOver)
                note.disappear = false;
            if (note.ghost)
                Show(note.cubes, false);
            if (note.overlaysHidden)
                Show(note.overlays, false);
            float lead = (note.disappear ? config.disappearLead : config.ghostLead) / 100.0f;
            if ((note.ghost || note.disappear) && !note.overlaysHidden && note.hitTime - now <= lead) {
                Show(note.overlays, false);
                note.overlaysHidden = true;
            }
        }
        for (auto controller : gone)
            Forget(controller);

        if (bombNote && (bombAge += passed) > BombTimeout)
            Forget(bombNote);
        Flash(passed);
        ShowBanner(passed);
        MoveTexts(passed);
    }

    void NoteReused(NoteControllerBase* controller) { Forget(controller); }

    void NoteAppeared(ColorNoteVisuals* visuals, NoteControllerBase* controller) {
        auto data = controller->get_noteData();
        if (!data || Multiplayer())
            return;
        int color = data->get_colorType().value__;
        if (color == ColorType::None.value__)
            return;
        auto big = As<GameNoteController>(controller);
        bool bomb = big && !bombs.empty() && !bombNote && bombWait <= 0 && data->get_gameplayType().value__ == NoteData_GameplayType::Normal.value__;
        bool glitter = big && !bomb && !sparkles.empty() && data->get_gameplayType().value__ == NoteData_GameplayType::Normal.value__;
        if (rainbowLeft <= 0 && colorLeft <= 0 && ghostLeft <= 0 && disappearLeft <= 0 && !bomb && !glitter)
            return;

        Note note{visuals, data->get_time(), clock, color == ColorType::ColorA.value__};
        note.own = visuals->_noteColor;
        if (colorLeft > 0)
            Paint(visuals, note.left ? leftColor : rightColor);
        if (glitter) {
            note.base = colorLeft > 0 ? (note.left ? leftColor : rightColor) : note.own;
            note.glitter = sparkles.front();
            sparkles.pop_front();
        }
        if (bomb) {
            Collect(note, controller);
            if ((note.bomb = MakeBomb(controller))) {
                Show(note.cubes, false);
                Show(note.overlays, false);
            }
            bombNote = controller; // without a bomb to show it is a surprise, but the text still comes
            bombAge = 0;
        } else {
            if (ghostLeft > 0) {
                note.ghost = ghostStarted;
                ghostStarted = true;
            }
            note.disappear = disappearLeft > 0;
            if (note.ghost || note.disappear)
                Collect(note, controller);
            if (note.ghost)
                Show(note.cubes, false);
        }
        notes.insert_or_assign(controller, std::move(note));
    }

    void NoteGone(ColorNoteVisuals* visuals) {
        // the game is taking its notes apart, so there is nothing to put back
        std::erase_if(notes, [&](auto& entry) {
            if (entry.second.visuals != visuals)
                return false;
            FreeBomb(entry.second.bomb);
            if (bombNote == entry.first)
                bombNote = nullptr;
            return true;
        });
    }

    void NoteCut(GameNoteController* cut, Vector3 where) {
        if (auto it = notes.find(cut); it != notes.end() && it->second.glitter >= 0) {
            auto look = Looks[std::exchange(it->second.glitter, -1)];
            Guard("Glitter", [&]() { Spray(where, look); });
        }
        if (!bombNote || static_cast<NoteControllerBase*>(cut) != bombNote)
            return;
        auto text = bombs.empty() ? std::string() : bombs.front();
        if (!bombs.empty())
            bombs.pop_front();
        if (auto it = notes.find(bombNote); it != notes.end() && it->second.bomb) {
            // the cube stays hidden, it is about to disappear anyway
            FreeBomb(it->second.bomb);
        }
        bombNote = nullptr;
        bombWait = BombPause;
        if (!explosion)
            for (auto effect : Resources::FindObjectsOfTypeAll<BombExplosionEffect*>())
                if (effect && effect->get_isActiveAndEnabled()) {
                    explosion = effect;
                    break;
                }
        if (!text.empty())
            Guard("Showing a bomb's text", [&]() { Say(text, where); });
        if (explosion)
            explosion->SpawnExplosion(where);
    }
}
