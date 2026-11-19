#pragma once
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace preview::skyrim {
// Turns Skyrim's input events into ImGui's. A controller only moves the focus: the
// D-pad and the left stick step from control to control and A presses the focused
// one. The right stick scrolls and turns an inspected card; it never aims Skyrim's
// cursor, which is hidden while the pad is in use. The mouse drives the pointer.
class MenuInput {
    bool controller_ = false, pointer_ = false;
    ImVec2 cursor_{-FLT_MAX, -FLT_MAX};
    std::array<bool, ImGuiKey_Gamepad_END - ImGuiKey_Gamepad_BEGIN> held_{};
    // Left, right, up and down, held by the D-pad or by the left stick.
    std::array<bool, 4> dpad_{}, stick_{}, sent_{};
    int stickDirection_ = -1;

    void hover() { ImGui::GetIO().AddMousePosEvent(pointer_ ? cursor_.x : -FLT_MAX, pointer_ ? cursor_.y : -FLT_MAX); }
    void pad() {
        controller_ = true;
        if (pointer_) {
            pointer_ = false;
            hover();
        }
    }
    void mouse() {
        controller_ = false;
        if (!pointer_) {
            pointer_ = true;
            hover();
        }
    }
    void direction() {
        for (int i = 0; i < 4; ++i) {
            const bool down = dpad_[i] || stick_[i];
            if (down == sent_[i]) continue;
            sent_[i] = down;
            ImGui::GetIO().AddKeyEvent(ImGuiKey(ImGuiKey_GamepadDpadLeft + i), down);
        }
    }
    static void axis(ImGuiKey key, float value) {
        const float v = std::clamp((value - .2f) / .8f, 0.f, 1.f);
        ImGui::GetIO().AddKeyAnalogEvent(key, v > 0, v);
    }

public:
    bool controller() const { return controller_; }
    // The direction the left stick holds: left, right, up, down, or -1 for none.
    int stickDirection() const { return stickDirection_; }
    bool pointerMode() const { return pointer_; }
    void cursor(ImVec2 position) {
        cursor_ = position;
        if (pointer_) hover();
    }
    // The host clears ImGui's keys, mouse and event queue at the same boundary.
    void reset(bool controller) {
        controller_ = controller;
        pointer_ = !controller;
        held_.fill(false);
        dpad_.fill(false);
        stick_.fill(false);
        sent_.fill(false);
        stickDirection_ = -1;
    }
    void disconnect() {
        for (int key = ImGuiKey_Gamepad_BEGIN; key < ImGuiKey_Gamepad_END; ++key)
            ImGui::GetIO().AddKeyEvent(ImGuiKey(key), false);
        reset(false);
        hover();
    }
    void keyboard(ImGuiKey key, bool down) {
        // Arrow keys move the focus as the D-pad does, so the pointer stops hovering.
        if (down) {
            controller_ = false;
            if (pointer_) {
                pointer_ = false;
                hover();
            }
        }
        if (key != ImGuiKey_None) ImGui::GetIO().AddKeyEvent(key, down);
    }
    void mouseMotion(float x, float y) {
        if (x == 0 && y == 0) return;
        mouse();
    }
    void mouseButton(int button, bool down) {
        if (down) mouse();
        ImGui::GetIO().AddMouseButtonEvent(button, down);
    }
    void wheel(float value) {
        if (value == 0) return;
        mouse();
        ImGui::GetIO().AddMouseWheelEvent(0, value);
    }
    void gamepad(ImGuiKey key, float value) {
        if (key < ImGuiKey_Gamepad_BEGIN || key >= ImGuiKey_Gamepad_END) return;
        const bool down = value > .1f;
        const bool fresh = down && !held_[key - ImGuiKey_Gamepad_BEGIN];
        held_[key - ImGuiKey_Gamepad_BEGIN] = down;
        if (fresh) pad();
        if (key >= ImGuiKey_GamepadDpadLeft && key <= ImGuiKey_GamepadDpadDown) {
            dpad_[key - ImGuiKey_GamepadDpadLeft] = down;
            direction();
        } else
            ImGui::GetIO().AddKeyAnalogEvent(key, down, value);
    }
    void stick(bool left, float x, float y) {
        x = std::isfinite(x) ? x : 0;
        y = std::isfinite(y) ? y : 0;
        const float reach = std::hypot(x, y);
        if (reach > .2f) pad();
        if (!left) {
            axis(ImGuiKey_GamepadRStickLeft, -x);
            axis(ImGuiKey_GamepadRStickRight, x);
            axis(ImGuiKey_GamepadRStickUp, y);
            axis(ImGuiKey_GamepadRStickDown, -y);
            return;
        }
        // Past half way the stick holds one direction, which ImGui repeats like a held
        // D-pad; it lets go below a third, so it doesn't chatter at the threshold.
        if (reach > .5f)
            stickDirection_ = std::abs(x) > std::abs(y) ? (x < 0 ? 0 : 1) : (y > 0 ? 2 : 3);
        else if (reach < .35f)
            stickDirection_ = -1;
        for (int i = 0; i < 4; ++i) stick_[i] = i == stickDirection_;
        direction();
    }
};
}
