#ifdef NDEBUG
#undef NDEBUG
#endif
#include "dsr/frontend.h"
#include <SDL.h>
#include <cassert>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

int main() {
    const auto directory = std::filesystem::temp_directory_path() / ("dq9-input-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
#if defined(_WIN32)
    SDL_setenv("APPDATA", directory.string().c_str(), 1);
    SDL_setenv("LOCALAPPDATA", directory.string().c_str(), 1);
#else
    SDL_setenv("XDG_CONFIG_HOME", directory.string().c_str(), 1);
    SDL_setenv("XDG_DATA_HOME", directory.string().c_str(), 1);
#endif
    std::filesystem::create_directories(directory / "dq9-remastered");
    std::ofstream(directory / "dq9-remastered/frontend.conf") <<
        "debug_tool=1\nframe_time_overlay=1\ntouch_sticks=1\n";
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    auto frontend = dsr::create_sdl_frontend();
    dsr::FrontendConfig config;
    config.window_scale = 1;
    assert(frontend->init(config));
    dsr::InputState state;
    state.buttons = 0xfff;
    state.lid_closed = true;
    frontend->poll(state);
    assert(state.buttons == 0); // previously latched all twelve forever
    // A direct CLI launch with debug OFF must not inherit frontend-only debug
    // shortcuts from a prior launcher session (the game owns debug sessions).
    for (const auto scancode : {SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F8, SDL_SCANCODE_PAUSE}) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = scancode;
        assert(SDL_PushEvent(&event) == 1);
        frontend->poll(state);
        assert(state.debug_actions == 0);
    }
    assert(state.lid_closed);
    SDL_Window* window = SDL_GetWindowFromID(1);
    assert(window);
    for (const auto modifiers : {KMOD_NONE, KMOD_ALT}) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = modifiers == KMOD_NONE ? SDL_SCANCODE_F11 : SDL_SCANCODE_RETURN;
        event.key.keysym.mod = modifiers;
        assert(SDL_PushEvent(&event) == 1);
        frontend->poll(state);
        assert((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0);
        assert(SDL_PushEvent(&event) == 1);
        frontend->poll(state);
        assert((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) == 0);
    }
    SDL_SetWindowSize(window, 3072, 1920);
    // No intervening poll: any cached dimensions still describe the old window.
    SDL_Event mouse{};
    mouse.type = SDL_MOUSEBUTTONDOWN;
    mouse.button.button = SDL_BUTTON_LEFT;
    mouse.button.x = 1536;
    mouse.button.y = 1440;
    assert(SDL_PushEvent(&mouse) == 1);
    frontend->poll(state);
    assert(state.pen_down && state.pen_x == 128 && state.pen_y == 96);
    mouse.type = SDL_MOUSEBUTTONUP;
    assert(SDL_PushEvent(&mouse) == 1);
    frontend->poll(state);
    assert(!state.pen_down);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    const int device = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 0,
                                               SDL_CONTROLLER_BUTTON_MAX, 1);
    assert(device >= 0);
    char guid[64]{};
    SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), guid, sizeof(guid));
    const std::string mapping = std::string(guid) +
        ",DQ9 Input Test,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
        "leftshoulder:b9,rightshoulder:b10,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,";
    assert(SDL_GameControllerAddMapping(mapping.c_str()) >= 0);
    SDL_Joystick* joystick = SDL_JoystickOpen(device);
    assert(joystick);
    frontend->poll(state);
    // Defaults swap Nintendo A/B and X/Y relative to SDL's labels.
    const int buttons[]{1, 0, 4, 6, 10, 9, 3, 2};
    const std::uint16_t expected[]{dsr::kBtnA, dsr::kBtnB, dsr::kBtnSelect, dsr::kBtnStart,
                                 dsr::kBtnR, dsr::kBtnL, dsr::kBtnX, dsr::kBtnY};
    for (unsigned i = 0; i < 8; ++i) {
        assert(SDL_JoystickSetVirtualButton(joystick, buttons[i], 1) == 0);
        frontend->poll(state);
        assert(state.buttons == expected[i]);
        assert(SDL_JoystickSetVirtualButton(joystick, buttons[i], 0) == 0);
        frontend->poll(state);
        assert(state.buttons == 0);
    }
    const Uint8 hats[]{SDL_HAT_RIGHT, SDL_HAT_LEFT, SDL_HAT_UP, SDL_HAT_DOWN};
    const std::uint16_t directions[]{dsr::kBtnRight, dsr::kBtnLeft, dsr::kBtnUp, dsr::kBtnDown};
    for (unsigned i = 0; i < 4; ++i) {
        assert(SDL_JoystickSetVirtualHat(joystick, 0, hats[i]) == 0);
        frontend->poll(state);
        if (state.buttons != directions[i]) {
            char* actual_mapping = SDL_GameControllerMappingForDeviceIndex(device);
            std::fprintf(stderr, "hat=%u raw=%u DS=%u expected=%u mapping=%s\n",
                         hats[i], SDL_JoystickGetHat(joystick, 0), state.buttons,
                         directions[i], actual_mapping ? actual_mapping : "none");
            SDL_free(actual_mapping);
        }
        assert(state.buttons == directions[i]);
        assert(SDL_JoystickSetVirtualHat(joystick, 0, SDL_HAT_CENTERED) == 0);
        frontend->poll(state);
        assert(state.buttons == 0);
    }
    SDL_JoystickClose(joystick);
    SDL_JoystickDetachVirtual(device);

    // Twin-stick: left stick moves at its exact angle (and still nudges the D-pad for
    // menus), right stick aims; both release inside the radial dead zone.
    {
        const int pad = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 4, 0, 0);
        assert(pad >= 0);
        char pad_guid[64]{};
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(pad), pad_guid, sizeof(pad_guid));
        const std::string sticks = std::string(pad_guid) +
            ",DQ9 Stick Test,leftx:a0,lefty:a1,rightx:a2,righty:a3,";
        assert(SDL_GameControllerAddMapping(sticks.c_str()) >= 0);
        SDL_Joystick* stick = SDL_JoystickOpen(pad);
        assert(stick);
        frontend->poll(state);
        const auto near = [](float a, float b) { return std::fabs(a - b) < 2e-3f; };
        assert(SDL_JoystickSetVirtualAxis(stick, 0, 28377) == 0);    // 30 degrees up-right
        assert(SDL_JoystickSetVirtualAxis(stick, 1, -16384) == 0);
        assert(SDL_JoystickSetVirtualAxis(stick, 2, -32767) == 0);   // aim left
        frontend->poll(state);
        assert(state.move_active && state.aim_active);
        assert(near(std::atan2(-state.move_y, state.move_x), std::atan2(16384.0f, 28377.0f)));
        assert(near(std::hypot(state.move_x, state.move_y), 1.0f)); // full DS speed by default
        assert(near(state.aim_x, -1.0f) && near(state.aim_y, 0.0f));
        assert((state.buttons & (dsr::kBtnRight | dsr::kBtnUp)) == (dsr::kBtnRight | dsr::kBtnUp));
        for (int axis = 0; axis < 4; ++axis) assert(SDL_JoystickSetVirtualAxis(stick, axis, 3000) == 0);
        frontend->poll(state);
        assert(!state.move_active && !state.aim_active && state.buttons == 0);
        for (int axis = 0; axis < 4; ++axis) assert(SDL_JoystickSetVirtualAxis(stick, axis, 0) == 0);
        SDL_JoystickClose(stick);
        SDL_JoystickDetachVirtual(pad);
        frontend->poll(state);
    }
#endif

    // On-screen sticks (touch_sticks=1): a thumb on the left half moves, one on the
    // right half aims, each relative to where it landed; no stylus press leaks through.
    {
        const auto finger = [&](Uint32 type, SDL_FingerID id, float x, float y) {
            SDL_Event event{};
            event.type = type;
            event.tfinger.touchId = 1;
            event.tfinger.fingerId = id;
            event.tfinger.x = x;
            event.tfinger.y = y;
            assert(SDL_PushEvent(&event) == 1);
        };
        finger(SDL_FINGERDOWN, 1, 0.25f, 0.5f);
        finger(SDL_FINGERDOWN, 2, 0.75f, 0.5f);
        frontend->poll(state);
        assert(!state.move_active && !state.aim_active && !state.pen_down);
        finger(SDL_FINGERMOTION, 1, 0.25f, 0.4f);                      // up, past the ring
        finger(SDL_FINGERMOTION, 2, 0.80f, 0.5f);                      // right, half the ring
        frontend->poll(state);
        assert(state.move_active && std::fabs(state.move_x) < 1e-3f && state.move_y < -0.99f);
        assert((state.buttons & dsr::kBtnUp) != 0);
        // 154 px of a 307 px ring = 0.5, minus the 15% dead zone -> ~0.41, angle exact
        assert(state.aim_active && state.aim_x > 0.35f && state.aim_x < 0.45f && std::fabs(state.aim_y) < 1e-3f);
        assert(!state.pen_down);
        {
            // Drawing the held sticks over a frame must work on any SDL renderer.
            std::vector<std::uint32_t> blank(256 * 192, 0);
            frontend->present(blank.data(), blank.data());
        }
        finger(SDL_FINGERUP, 1, 0.25f, 0.4f);
        finger(SDL_FINGERUP, 2, 0.80f, 0.5f);
        frontend->poll(state);
        assert(!state.move_active && !state.aim_active && state.buttons == 0);
    }
    frontend.reset();
    std::filesystem::remove_all(directory);
}
