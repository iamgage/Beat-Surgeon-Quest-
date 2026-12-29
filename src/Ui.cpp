#include "Ui.hpp"

#include <algorithm>
#include <array>
#include <list>
#include <memory>

#include "Icons.hpp"
#include "main.hpp"

#include "bsml/shared/BSML-Lite/Creation/Buttons.hpp"
#include "bsml/shared/BSML-Lite/Creation/Image.hpp"
#include "bsml/shared/BSML-Lite/Creation/Layout.hpp"
#include "bsml/shared/BSML-Lite/Creation/Misc.hpp"
#include "bsml/shared/BSML-Lite/Creation/Settings.hpp"
#include "bsml/shared/BSML-Lite/Creation/Text.hpp"
#include "bsml/shared/BSML/Components/ExternalComponents.hpp"
#include "bsml/shared/BSML/Components/ModalView.hpp"
#include "bsml/shared/BSML/Components/Settings/IncrementSetting.hpp"
#include "bsml/shared/BSML/Components/Settings/ToggleSetting.hpp"

#include "HMUI/CurvedTextMeshPro.hpp"
#include "HMUI/ImageView.hpp"
#include "HMUI/TextSegmentedControl.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshProUGUI.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/Application.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Sprite.hpp"
#include "UnityEngine/UI/Button.hpp"
#include "UnityEngine/UI/ContentSizeFitter.hpp"
#include "UnityEngine/UI/LayoutElement.hpp"

using namespace UnityEngine;

namespace Surgeon::Ui {
    namespace {
        struct Live { SafePtrUnity<RectTransform> owner; std::function<void()> show; };
        std::list<Live> lives;
        bool refreshing = false;

        RectTransform* Rect(Node node) { return reinterpret_cast<RectTransform*>(node); }
        Node Wrap(RectTransform* rect) { return reinterpret_cast<Node>(rect); }

        void Fill(RectTransform* rect) {
            rect->set_anchorMin({0, 0});
            rect->set_anchorMax({1, 1});
            rect->set_offsetMin({0, 0});
            rect->set_offsetMax({0, 0});
        }

        // Stops the game from sizing something by itself
        void Free(GameObject* object) {
            if (auto fitter = object->GetComponent<UnityEngine::UI::ContentSizeFitter*>())
                Object::Destroy(fitter);
            if (auto layout = object->GetComponent<UnityEngine::UI::LayoutElement*>())
                layout->set_ignoreLayout(true);
        }

        RectTransform* Box(Node parent, char const* name, float x, float y, float w, float h) {
            auto rect = GameObject::New_ctor(name)->AddComponent<RectTransform*>();
            rect->SetParent(Rect(parent), false);
            rect->set_anchorMin({0, 1});
            rect->set_anchorMax({0, 1});
            rect->set_pivot({0, 1});
            rect->set_anchoredPosition({x, -y});
            rect->set_sizeDelta({w, h});
            return rect;
        }

        // Keeps what "show" shows up to date for as long as the box exists
        void Follow(RectTransform* box, std::function<void()> show) {
            auto& live = lives.emplace_back();
            live.owner = box;
            live.show = std::move(show);
        }

        void Style(TMPro::TMP_Text* text, float size, Side side, bool wrap, unsigned color) {
            text->set_richText(false);
            text->set_alignment(side == Side::Left ? TMPro::TextAlignmentOptions::MidlineLeft : side == Side::Right ? TMPro::TextAlignmentOptions::MidlineRight : TMPro::TextAlignmentOptions::Center);
            text->set_fontSize(size);
            text->set_fontSizeMax(size);
            text->set_fontSizeMin(size * 0.6f);
            text->set_enableAutoSizing(true); // long texts get smaller, and in the end cut off, but never leave their box
            text->set_enableWordWrapping(wrap);
            text->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
            text->set_color(Color(((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f, 1));
            text->set_raycastTarget(false);
        }

        Sprite* Load(Icon icon, bool on) {
            static std::array<std::array<SafePtrUnity<Sprite>, 2>, IconCount> loaded;
            auto& sprite = loaded[icon][on];
            if (!sprite) {
                auto file = Picture(icon, on);
                sprite = BSML::Lite::VectorToSprite(std::vector<uint8_t>(file.begin(), file.end()));
            }
            return sprite ? sprite.ptr() : nullptr;
        }

        HMUI::ImageView* Draw(Transform* parent, float size, Icon icon, bool on) {
            auto image = BSML::Lite::CreateImage(parent, Load(icon, on), {0, 0}, {size, size});
            Free(image->get_gameObject());
            auto rect = image->get_rectTransform();
            rect->set_anchorMin({0.5f, 0.5f});
            rect->set_anchorMax({0.5f, 0.5f});
            rect->set_anchoredPosition({0, 0});
            rect->set_sizeDelta({size, size});
            image->set_preserveAspect(true);
            image->set_raycastTarget(false);
            return image;
        }

        UnityEngine::UI::Button* Press(RectTransform* box, std::string const& text, std::function<void()> press, std::string const& hint) {
            auto button = BSML::Lite::CreateUIButton(box, text, Vector2(0, 0), Vector2(0, 0), [press]() { Guard("A press", press); });
            Free(button->get_gameObject());
            Fill(button->GetComponent<RectTransform*>());
            BSML::Lite::ToggleButtonWordWrapping(button, false);
            if (!hint.empty())
                BSML::Lite::AddHoverHint(button->get_gameObject(), hint);
            return button;
        }
    }

    Node Page(Node parent, float w, float h) {
        auto rect = Box(parent, "BeatSurgeonPage", 0, 0, w, h);
        rect->set_anchorMin({0.5f, 0.5f});
        rect->set_anchorMax({0.5f, 0.5f});
        rect->set_pivot({0.5f, 0.5f});
        rect->set_anchoredPosition({0, 0});
        return Wrap(rect);
    }

    Node Group(Node page) {
        auto rect = Box(page, "BeatSurgeonGroup", 0, 0, 0, 0);
        Fill(rect);
        return Wrap(rect);
    }

    void Text(Node page, float x, float y, float w, float h, float size, Words words, unsigned color, Side side, bool wrap) {
        auto box = Box(page, "Text", x, y, w, h);
        auto text = BSML::Lite::CreateText(box, words(), TMPro::FontStyles::Normal, size);
        Fill(text->get_rectTransform());
        Style(text, size, side, wrap, color);
        Follow(box, [text, words]() { text->set_text(words()); });
    }

    void Button(Node page, float x, float y, float w, float h, std::string const& text, std::function<void()> press, std::string const& hint, Flag visible) {
        auto box = Box(page, "Button", x, y, w, h);
        Press(box, text, press, hint);
        if (visible)
            Follow(box, [box, visible]() { box->get_gameObject()->SetActive(visible()); });
    }

    void Tile(Node page, float x, float y, float size, Icon icon, Flag on, std::function<void()> press, std::string const& hint) {
        auto box = Box(page, "Tile", x, y, size, size);
        auto button = Press(box, "", press, hint);
        auto image = Draw(button->get_transform(), size - 2, icon, on());
        Follow(box, [image, icon, on]() { image->set_sprite(Load(icon, on())); });
    }

    void Image(Node page, float x, float y, float size, Icon icon) { Draw(Box(page, "Icon", x, y, size, size), size, icon, false); }

    void Toggle(Node page, float x, float y, float w, std::string const& label, Flag on, std::function<void(bool)> change, std::string const& hint) {
        auto box = Box(page, "Toggle", x, y, w, 7);
        auto toggle = BSML::Lite::CreateToggle(box, "", on(), [change](bool value) {
            if (!refreshing)
                Guard("Changing a setting", [&]() { change(value); });
        });
        Free(toggle->get_gameObject());
        Fill(toggle->GetComponent<RectTransform*>());
        if (!hint.empty())
            BSML::Lite::AddHoverHint(toggle->get_gameObject(), hint);
        Text(Wrap(box), 0, 0, w - 22, 7, 4, [label]() { return label; });
        Follow(box, [toggle, on]() {
            if (bool now = on(); toggle->get_Value() != now)
                toggle->set_Value(now);
        });
    }

    void Stepper(Node page, float x, float y, float w, std::string const& label, int step, int min, int max, std::function<int()> value, std::function<void(int)> change) {
        auto box = Box(page, "Stepper", x, y, w, 7);
        auto setting = BSML::Lite::CreateIncrementSetting(box, "", 0, (float) step, (float) value(), (float) min, (float) max, [change](float to) {
            if (!refreshing)
                Guard("Changing a number", [&]() { change((int) to); });
        });
        Free(setting->get_gameObject());
        Fill(setting->GetComponent<RectTransform*>());
        Text(Wrap(box), 0, 0, w - 42, 7, 4, [label]() { return label; });
        Follow(box, [setting, value]() {
            if (float now = (float) value(); setting->get_Value() != now)
                setting->set_Value(now);
        });
    }

    void Field(Node page, float x, float y, float w, Words value, std::function<void()> press) {
        auto box = Box(page, "Field", x, y, w, 8);
        Press(box, "", press, "Press to type");
        Text(Wrap(box), 3, 0, w - 6, 8, 4, value);
    }

    void Key(Node page, float x, float y, float w, float h, std::string const& text, std::function<void()> press) {
        auto box = Box(page, "Key", x, y, w, h);
        Press(box, "", press, "");
        // drawn on top, because the game's own button text needs wide margins
        Text(Wrap(box), 0.5f, 0, w - 1, h, 4.5f, [text]() { return text; }, White, Side::Middle);
    }

    void Tabs(Node page, float x, float y, float w, std::vector<std::string> const& names, std::vector<Node> const& groups) {
        // Use the same ordinary Unity buttons as the rest of the menu. The
        // TextSegmentedControl prefab did not receive VR pointer clicks on some
        // Quest/BSML combinations, leaving every page tab apparently disabled.
        constexpr float height = 8.0f;
        constexpr float gap = 0.55f;
        auto box = Box(page, "Tabs", x, y, w, height);
        auto objects = std::make_shared<std::vector<SafePtrUnity<GameObject>>>(groups.size());
        auto buttons = std::make_shared<std::vector<SafePtrUnity<UnityEngine::UI::Button>>>();
        auto labels = std::make_shared<std::vector<std::string>>(names);
        auto selected = std::make_shared<int>(0);
        for (size_t i = 0; i < groups.size(); i++)
            (*objects)[i] = Rect(groups[i])->get_gameObject().ptr();

        auto show = [objects, buttons, labels, selected](int which) {
            if (which < 0 || (size_t) which >= objects->size())
                return;
            *selected = which;
            for (size_t i = 0; i < objects->size(); i++) {
                if ((*objects)[i])
                    (*objects)[i]->SetActive((int) i == which);
            }
            for (size_t i = 0; i < buttons->size(); i++) {
                if ((*buttons)[i]) {
                    auto text = ((int) i == which ? "* " : "") + (*labels)[i];
                    BSML::Lite::SetButtonText((*buttons)[i].ptr(), text);
                }
            }
        };

        if (names.empty() || groups.empty())
            return;
        const size_t count = std::min(names.size(), groups.size());
        const float buttonWidth = (w - gap * (count - 1)) / count;
        for (size_t i = 0; i < count; i++) {
            auto cell = Box(Wrap(box), "TabButton", (float) i * (buttonWidth + gap), 0, buttonWidth, height);
            auto button = Press(cell, names[i], [show, i]() {
                Guard("Changing the tab", [&]() { show((int) i); });
            }, "");
            BSML::Lite::SetButtonTextSize(button, 2.9f);
            BSML::Lite::ToggleButtonWordWrapping(button, false);
            buttons->emplace_back(button);
        }
        show(0);
    }

    Node Popup(Node parent, float w, float h) {
        auto modal = BSML::Lite::CreateModal(Rect(parent), Vector2(w, h), nullptr, true);
        return Wrap(modal->GetComponent<RectTransform*>());
    }

    void Open(Node popup) { Rect(popup)->GetComponent<BSML::ModalView*>()->Show(); }
    void Close(Node popup) { Rect(popup)->GetComponent<BSML::ModalView*>()->Hide(); }
    void OpenLink(std::string const& url) { Application::OpenURL(url); }

    void Refresh() {
        if (refreshing)
            return;
        lives.remove_if([](auto& live) { return !live.owner; });
        refreshing = true;
        for (auto& live : lives)
            Guard("Refreshing the menu", live.show);
        refreshing = false;
    }

    bool Refreshing() { return refreshing; }
}
