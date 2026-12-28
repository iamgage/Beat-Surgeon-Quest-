// Behaviour and numbers follow Beat Surgeon for PC by PhoenixBlaze0.

#include "Effects.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <list>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Ranked.hpp"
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
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"

using namespace GlobalNamespace;
using namespace UnityEngine;

namespace Surgeon::Effects {
    bool demo = false;

    namespace {
        constexpr float GhostLead = 0.15f, DisappearLead = 0.3f; // seconds before the hit that arrows vanish
        constexpr float RainbowSpeed = 0.1f;                      // colour circles a second
        constexpr float BombTimeout = 3, BombPause = 0.25f;
        constexpr float FlashPower = 90, FlashHold = 1, FlashFade = 3;
        constexpr float TextSeconds = 5, TextDistance = 10;

        // A note on its way to the player that an effect is changing. The game reuses its notes,
        // so everything done to one has to be undone before its next use.
        struct Note {
            ColorNoteVisuals* visuals;
            float hitTime, seenAt;
            bool left;
            bool ghost = false, disappear = false, overlaysHidden = false;
            std::vector<MeshRenderer*> cubes, overlays;
            Transform* bomb = nullptr; // one of the bombs below
        };
        std::unordered_map<NoteControllerBase*, Note> notes;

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
        std::vector<Light> lights; // the ones that are flashing
        float flashAge = -1;
        bool flashSet = false;

        struct Text { SafePtrUnity<TMPro::TextMeshPro> text; Vector3 from, to; float age = 0; };
        std::list<Text> texts; // on their way

        // Found or made once when a map starts, so nothing has to be searched, made or destroyed while playing
        constexpr size_t BombPool = 4, TextPool = 8, TextMax = 12;
        struct Stage {
            bool ready = false;
            SafePtrUnity<GameObject> root; // holds everything below, and takes it along when it goes
            std::vector<SafePtrUnity<Transform>> bombs;
            std::vector<SafePtrUnity<TMPro::TextMeshPro>> texts;
            std::vector<SafePtrUnity<TubeBloomPrePassLight>> lights;
            SafePtrUnity<BombExplosionEffect> explosion;
            SafePtrUnity<NoteCutParticlesEffect> sparkler;
            SafePtrUnity<TMPro::TMP_FontAsset> font;
        } stage;

        struct Look { uint8_t r, g, b; int sparkles, pieces; };
        constexpr Look Looks[] = {
            {200, 200, 210, 60, 15},  // 1 bit
            {170, 80, 255, 70, 20},   // 100
            {0, 235, 190, 85, 25},    // 1000
            {50, 130, 255, 100, 32},  // 5000
            {255, 60, 60, 120, 40},   // 10000
            {190, 110, 255, 80, 25},  // sub
            {255, 180, 40, 100, 30},  // raid
        };
        std::deque<int> sparkles; // looks for the next notes that are cut
        constexpr float SprayPause = 0.12f; // at most about eight a second, whatever chat asks for
        float sprayedAt = -1;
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
                renderer->set_enabled(on);
        }

        // Cube, and arrow or dot, of a note
        void Collect(Note& note, Component* root) {
            if (!note.cubes.empty() || !note.overlays.empty())
                return;
            for (auto renderer : root->GetComponentsInChildren<MeshRenderer*>(true)) {
                if (!renderer || !renderer->get_enabled())
                    continue; // what the game itself hides must stay hidden
                std::string name = static_cast<std::string>(renderer->get_name());
                auto material = renderer->get_sharedMaterial();
                std::string look = material ? static_cast<std::string>(material->get_name()) : "";
                if (name == "NoteCube" || look.starts_with("NoteHD"))
                    note.cubes.push_back(renderer);
                else if (name.find("Arrow") != std::string::npos || name.find("Circle") != std::string::npos)
                    note.overlays.push_back(renderer);
            }
        }

        // The bomb of a note goes back to the others
        void PutAway(Note& note) {
            if (note.bomb)
                for (auto& bomb : stage.bombs)
                    if (bomb && bomb.ptr() == note.bomb) {
                        bomb->get_gameObject()->SetActive(false);
                        if (stage.root)
                            bomb->SetParent(stage.root->get_transform(), false);
                    }
            note.bomb = nullptr;
        }

        // Puts a note back the way the game made it
        void Restore(Note& note) {
            Show(note.cubes, true);
            Show(note.overlays, true);
            PutAway(note);
        }

        void Forget(NoteControllerBase* controller) {
            auto it = notes.find(controller);
            if (it == notes.end())
                return;
            Restore(it->second);
            notes.erase(it);
            if (bombNote == controller) { // missed, so the next note gets it
                bombNote = nullptr;
                bombWait = BombPause;
            }
        }

        template <class T>
        T* FirstActive() {
            for (auto one : Resources::FindObjectsOfTypeAll<T*>())
                if (one && one->get_isActiveAndEnabled())
                    return one;
            return nullptr;
        }

        void MakeBombs(Transform* root) {
            for (auto prefab : Resources::FindObjectsOfTypeAll<BombNoteController*>()) {
                if (!prefab)
                    continue;
                for (auto filter : prefab->GetComponentsInChildren<MeshFilter*>(true)) {
                    auto renderer = filter ? filter->GetComponent<MeshRenderer*>() : nullptr;
                    if (!renderer || !filter->get_sharedMesh() || !renderer->get_sharedMaterial())
                        continue;
                    for (size_t i = 0; i < BombPool; i++) {
                        auto bomb = GameObject::New_ctor("BeatSurgeonBomb");
                        bomb->SetActive(false);
                        bomb->AddComponent<MeshFilter*>()->set_sharedMesh(filter->get_sharedMesh());
                        bomb->AddComponent<MeshRenderer*>()->set_sharedMaterial(renderer->get_sharedMaterial());
                        auto transform = bomb->get_transform();
                        transform->SetParent(root, false);
                        transform->set_localScale(filter->get_transform()->get_localScale());
                        stage.bombs.emplace_back() = static_cast<Transform*>(transform);
                    }
                    return;
                }
            }
            logger.warn("Found no bomb to copy");
        }

        TMPro::TextMeshPro* MakeText() {
            if (!stage.root)
                return nullptr;
            auto object = GameObject::New_ctor("BeatSurgeonText");
            object->get_transform()->SetParent(stage.root->get_transform(), false);
            TMPro::TextMeshPro* text = object->AddComponent<TMPro::TextMeshPro*>();
            if (stage.font)
                text->set_font(stage.font.ptr());
            text->get_rectTransform()->set_sizeDelta({12, 4});
            text->set_richText(false); // viewers write this
            text->set_enableWordWrapping(true);
            text->set_alignment(TMPro::TextAlignmentOptions::Center);
            text->set_fontSize(4);
            object->SetActive(false);
            stage.texts.emplace_back() = text;
            return text;
        }

        void SetStage() {
            stage.ready = true;
            auto object = GameObject::New_ctor("BeatSurgeonStage");
            stage.root = static_cast<GameObject*>(object);
            MakeBombs(object->get_transform());
            for (auto effect : Resources::FindObjectsOfTypeAll<FlyingScoreEffect*>())
                if (effect && effect->_text && effect->_text->get_font()) {
                    stage.font = static_cast<TMPro::TMP_FontAsset*>(effect->_text->get_font());
                    break;
                }
            if (!stage.font)
                for (auto any : Resources::FindObjectsOfTypeAll<TMPro::TMP_FontAsset*>())
                    if (any && static_cast<std::string>(any->get_name()).find("Teko") != std::string::npos) {
                        stage.font = any;
                        break;
                    }
            for (size_t i = 0; i < TextPool; i++)
                MakeText();
            stage.explosion = FirstActive<BombExplosionEffect>();
            stage.sparkler = FirstActive<NoteCutParticlesEffect>();
            for (auto light : Resources::FindObjectsOfTypeAll<TubeBloomPrePassLight*>())
                if (light && light->get_gameObject()->get_scene().IsValid()) // not the ones that are only templates
                    stage.lights.emplace_back() = light;
            logger.info("Ready with {} bombs, {} texts and {} lights", stage.bombs.size(), stage.texts.size(), stage.lights.size());
        }

        void ClearStage() {
            if (stage.root)
                Object::Destroy(stage.root.ptr());
            std::destroy_at(&stage); // not every game version's pointers can be assigned
            std::construct_at(&stage);
        }

        Transform* TakeBomb(NoteControllerBase* note) {
            for (auto& bomb : stage.bombs) {
                if (!bomb || bomb->get_gameObject()->get_activeSelf())
                    continue;
                bomb->SetParent(note->get_transform(), false);
                bomb->get_gameObject()->set_layer(note->get_gameObject()->get_layer());
                bomb->get_gameObject()->SetActive(true);
                return bomb.ptr();
            }
            return nullptr;
        }

        TMPro::TextMeshPro* TakeText() {
            for (auto& text : stage.texts)
                if (text && !text->get_gameObject()->get_activeSelf())
                    return text.ptr();
            if (stage.texts.size() < TextMax)
                return MakeText();
            // all of them are flying, so the oldest one ends early
            while (!texts.empty()) {
                auto oldest = texts.front().text;
                texts.pop_front();
                if (oldest)
                    return oldest.ptr();
            }
            return nullptr;
        }

        void Say(std::string const& what, Vector3 where) {
            auto text = TakeText();
            if (!text)
                return;
            text->set_text(what);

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
            text->get_transform()->set_localScale({1, 1, 1});
            text->set_color(Color(1, 0.92f, 0.016f, 1));
            text->get_gameObject()->SetActive(true);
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
                float at = t.age / TextSeconds;
                if (at >= 1) {
                    t.text->get_gameObject()->SetActive(false);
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
            float back = std::clamp((flashAge - FlashHold) / FlashFade, 0.0f, 1.0f);
            if (back <= 0 && flashSet)
                return; // full brightness is set once and stays
            flashSet = true;
            for (auto& l : lights) {
                l.light->set_color(Fade(Color(1, 1, 1, 1), l.color, back));
                l.light->set_bloomFogIntensityMultiplier(l.power * (FlashPower + (1 - FlashPower) * back));
                l.light->Refresh();
            }
            if (back >= 1) {
                lights.clear();
                flashAge = -1;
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

        void Spray(Vector3 where) {
            if (sparkles.empty())
                return;
            if (clock >= sprayedAt && clock - sprayedAt < SprayPause)
                return; // the next note gets it
            sprayedAt = clock;
            auto look = Looks[sparkles.front()];
            sparkles.pop_front();
            if (stage.sparkler)
                stage.sparkler->SpawnParticles(where, Vector3(1, 0, 0), Vector3(0, 1, 0), 10, Vector3(0, 0, 0), Color32(0, look.r, look.g, look.b, 255), look.sparkles, look.pieces, 1);
        }

        void NormalSpeed(AudioTimeSyncController* audio) {
            if (!scaled)
                return;
            scaled = false;
            audio->_timeScale = normalScale;
            if (audio->_audioSource)
                audio->_audioSource->set_pitch(normalScale);
        }

        void Reset() {
            notes.clear();
            bombs.clear();
            lights.clear();
            texts.clear();
            ClearStage();
            sparkles.clear();
            banners.clear();
            bannerWait = 0;
            sprayedAt = -1;
            flashSet = false;
            bombNote = nullptr;
            rainbowLeft = colorLeft = disappearLeft = ghostLeft = speedLeft = 0;
            bombAge = bombWait = clock = 0;
            flashAge = -1;
            speedKind = -1;
            speedFactor = 1;
            scaled = false;
            demoRunning = false;
        }

        void RunDemo() {
            if (!demoRunning || clock < demoNext)
                return;
            demoNext = clock + 9;
            switch (demoStep++) {
                case 0: Rainbow(7); break;
                case 1: NoteColor(Color(1, 0.41f, 0.71f, 1), Color(0.25f, 0.88f, 0.82f, 1), 7); break;
                case 2: Ghost(7); break;
                case 3: Disappear(7); break;
                case 4: Bomb("Beat Surgeon"); break;
                case 5: Flashbang(); break;
                case 6: Speed(Command::Faster, 7); break;
                case 7: Speed(Command::SuperFast, 7); break;
                case 8: Speed(Command::Slower, 7); break;
                case 9: Sparkle(1, 12); break;
                case 10: Banner("Beat Surgeon\nSubscribed at Tier 1!"); Sparkle(5, 10); break;
                case 11: Banner("Beat Surgeon\nis raiding!"); Sparkle(6, 15); break;
                default: demoRunning = false; break;
            }
            logger.info("Demo step {}", demoStep);
        }
    }

    bool InMap() { return song && song->get_isActiveAndEnabled() && song->get_state().value__ != SongState::Stopped.value__; }
    bool Multiplayer() { return multiplayer; }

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
        if (lights.empty())
            for (auto& light : stage.lights)
                if (light && light->get_isActiveAndEnabled())
                    lights.push_back({light.ptr(), light->get_color(), light->get_bloomFogIntensityMultiplier()});
        logger.info("Flashing {} lights", lights.size());
        if (lights.empty())
            return false;
        flashAge = 0;
        flashSet = false;
        return true;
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
        if (!stage.ready)
            SetStage();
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

        bool wasGhost = ghostLeft > 0, wasDisappear = disappearLeft > 0;
        for (auto left : {&rainbowLeft, &colorLeft, &disappearLeft, &ghostLeft, &speedLeft})
            *left = std::max(0.0f, *left - passed);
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
            if (rainbowLeft > 0)
                Paint(note.visuals, note.left ? left : right);
            if (note.bomb)
                continue;
            if (note.ghost && ghostOver) {
                note.ghost = false;
                Show(note.cubes, true);
                Show(note.overlays, true);
                note.overlaysHidden = false;
            }
            // arrows that are already gone stay gone, or they would flash up just before the hit
            if (note.disappear && disappearOver)
                note.disappear = false;
            float lead = note.disappear ? DisappearLead : GhostLead;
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
        if (!data || multiplayer)
            return;
        int color = data->get_colorType().value__;
        if (color == ColorType::None.value__)
            return;
        auto big = As<GameNoteController>(controller);
        bool bomb = big && !bombs.empty() && !bombNote && bombWait <= 0 && data->get_gameplayType().value__ == NoteData_GameplayType::Normal.value__;
        if (rainbowLeft <= 0 && colorLeft <= 0 && ghostLeft <= 0 && disappearLeft <= 0 && !bomb)
            return;

        Note note{visuals, data->get_time(), clock, color == ColorType::ColorA.value__};
        if (colorLeft > 0)
            Paint(visuals, note.left ? leftColor : rightColor);
        if (bomb) {
            Collect(note, controller);
            if ((note.bomb = TakeBomb(controller))) {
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
            if (bombNote == entry.first)
                bombNote = nullptr;
            return true;
        });
    }

    void NoteCut(GameNoteController* cut, Vector3 where) {
        Spray(where);
        if (!bombNote || static_cast<NoteControllerBase*>(cut) != bombNote)
            return;
        auto text = bombs.empty() ? std::string() : bombs.front();
        if (!bombs.empty())
            bombs.pop_front();
        if (auto it = notes.find(bombNote); it != notes.end() && it->second.bomb) {
            // the cube stays hidden, it is about to disappear anyway
            PutAway(it->second);
        }
        bombNote = nullptr;
        bombWait = BombPause;
        if (stage.explosion)
            stage.explosion->SpawnExplosion(where);
        if (!text.empty())
            Say(text, where);
    }
}
