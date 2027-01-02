#pragma once

// Every part of the menu is placed by hand: x and y from the top left corner of its page, then width and height.
// Nothing resizes itself, so nothing can end up on top of something else.
// Knows nothing about the game, so test/menu.cpp can draw the same pages on a computer.

#include <functional>
#include <string>
#include <vector>

namespace Surgeon::Ui {
    struct Spot;
    using Node = Spot*;
    using Flag = std::function<bool()>;
    using Words = std::function<std::string()>;
    enum class Side { Left, Middle, Right };
    inline constexpr unsigned White = 0xFFFFFF, Grey = 0xAAAAAA, Gold = 0xFFCC44, Orange = 0xFFA500, Green = 0x00FF66;
    // The first ones match Command
    enum Icon { IconRainbow, IconDisappear, IconGhost, IconBomb, IconFaster, IconSuperFast, IconSlower, IconFlashbang, IconBit, IconSub, IconFollow, IconRaid, IconNoteColor, IconCount };

    // A page in the middle of its parent
    Node Page(Node parent, float w, float h);
    // An area as large as its page, to show and hide together; optional top-origin vertical offset
    Node Group(Node page, float y = 0);
    void Text(Node page, float x, float y, float w, float h, float size, Words words, unsigned color = White, Side side = Side::Left, bool wrap = false);
    void Button(Node page, float x, float y, float w, float h, std::string const& text, std::function<void()> press, std::string const& hint = "", Flag visible = nullptr);
    // One of the big square buttons. Green while it is on.
    void Tile(Node page, float x, float y, float size, Icon icon, Flag on, std::function<void()> press, std::string const& hint);
    void Image(Node page, float x, float y, float size, Icon icon);
    void Toggle(Node page, float x, float y, float w, std::string const& label, Flag on, std::function<void(bool)> change, std::string const& hint = "");
    void Stepper(Node page, float x, float y, float w, std::string const& label, int step, int min, int max, std::function<int()> value, std::function<void(int)> change);
    // Looks like a text field. Pressing it should open a keyboard.
    void Field(Node page, float x, float y, float w, Words value, std::function<void()> press);
    // A key of a keyboard
    void Key(Node page, float x, float y, float w, float h, std::string const& text, std::function<void()> press);
    void Tabs(Node page, float x, float y, float w, std::vector<std::string> const& names, std::vector<Node> const& groups);
    // A pop-up. Give it to Open and Close, and build on Page(popup, w, h).
    Node Popup(Node parent, float w, float h);
    void Open(Node popup);
    void Close(Node popup);
    void OpenLink(std::string const& url);
    // Shows the current settings everywhere
    void Refresh();
    // True while Refresh runs, so showing a value doesn't count as changing it
    bool Refreshing();
}
