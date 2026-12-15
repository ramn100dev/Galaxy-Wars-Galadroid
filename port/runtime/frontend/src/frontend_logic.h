#pragma once

#include "dsr/frontend.h"

#include <chrono>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dsr::frontend_detail {
// Environment/known-folder discovery stays at the platform boundary; resolution
// is pure so Windows drive/UNC roots and fallback policy can be tested anywhere.
struct UserPathEnvironment {
    bool windows = false;
    std::filesystem::path config_home, data_home, home;
    std::filesystem::path appdata, local_appdata, user_profile;
    // Non-empty when a `portable.txt` sits next to the executable: settings and saves then live under
    // <portable_root>/config and <portable_root>/data and nothing is written to the user profile.
    std::filesystem::path portable_root;
};
UserPaths user_paths_from_environment(const UserPathEnvironment& environment);
// Copy missing legacy settings/data; use the legacy directory if the primary
// config or save could not be copied and remains readable there.
UserPaths migrate_legacy_user_paths(const UserPaths& paths);

// Positive correction consumes source faster; negative correction fills an undersized queue.
double audio_resample_correction(std::size_t backlog_frames, std::size_t target_frames, int output_rate);
bool audio_queue_needs_emergency_clear(std::size_t backlog_frames, std::size_t limit_frames);
// The SDL device is released only once the queue holds the target; an explicit queue clear (debug pause,
// emergency clear) must stop the device and require priming again before playback resumes.
bool audio_priming_should_start(bool device_started, std::size_t backlog_frames, std::size_t target_frames);
bool audio_device_started_after_clear();
// SDL queued audio has no backend xrun counter; estimate starvation against queue plus device-buffer time.
bool audio_would_underrun(double elapsed_seconds, double available_seconds);
// Queue emptiness alone is not starvation: priming, intentional pauses and audio
// already handed to the device all legitimately leave SDL's software queue empty.
bool audio_queue_starved(bool device_started, bool has_queue_time, std::size_t backlog_frames,
                         double elapsed_seconds, double available_seconds);
// Discard overdue wall-clock slots rather than emitting a burst of catch-up frames.
std::chrono::steady_clock::time_point advance_frame_deadline(
    std::chrono::steady_clock::time_point previous, std::chrono::steady_clock::time_point now,
    std::chrono::steady_clock::duration frame_period);
// Bare letter shortcuts are HUD-local; destructive mixer shortcuts additionally
// require the visible audio page, or an explicit Ctrl+Shift keyboard chord.
std::uint32_t allowed_debug_actions(std::uint32_t actions, bool overlay_visible,
                                   bool audio_page, bool ctrl, bool shift);
// Output gain as Q8 fixed point (256 = unity) for a 0-100 percent volume; 0 when muted.
int volume_gain_q8(int percent, bool muted);
// Scales interleaved samples in place; unity gain leaves them untouched.
void apply_volume_gain(std::int16_t* samples, std::size_t count, int gain_q8);
// First-run language choice: the first preferred locale ("fr_FR", "de-AT", "es", ...) whose language the
// European release ships (en, fr, de, es, it), else "en".
std::string game_language_for_locales(const std::vector<std::string>& preferred);
// A remembered window size can come from a larger display or a hand-edited file: never open a window
// bigger than the usable desktop area (max_* <= 0 means unknown and leaves the size alone).
int fit_window_extent(int wanted, int max_extent);

// One analog stick after its dead zone: a vector of length 0..1 (+x right, +y down).
struct StickVector {
    bool active = false;
    float x = 0.0f;
    float y = 0.0f;
};
// Radial dead zone for SDL axes (-32768..32767): inside `deadzone` the stick is
// released; beyond it the length is rescaled so the dead-zone edge reads 0 and
// full deflection reads 1, while the angle is kept exactly.
StickVector analog_stick(int raw_x, int raw_y, int deadzone);

// Two floating on-screen sticks for touch screens. A finger landing on the left
// half of the window drives the move stick, one on the right half the aim stick;
// each stick is centred where its finger landed and reads the finger's offset
// from there, so it works wherever the thumbs rest. Fingers that land on one of
// the round on-screen buttons press that DS button instead (sliding onto another
// button moves the press). Coordinates are window pixels.
class TouchSticks {
public:
    struct Button {
        enum class Kind { Ds, Bomb, Settings };
        Kind kind = Kind::Ds;
        std::uint16_t mask = 0; // DS buttons held while pressed (none for Settings)
        float x = 0.0f, y = 0.0f, radius = 0.0f;
        std::string_view label;
        int id = 0;             // stable across layouts, so a held press survives a relayout
    };
    // Replaces the layout (it may change between menus and play); presses are kept by id
    // and a press whose button left the layout stops counting.
    void set_buttons(std::vector<Button> buttons) { buttons_ = std::move(buttons); }
    const std::vector<Button>& buttons() const { return buttons_; }
    std::uint16_t buttons_held() const;
    bool button_held(std::size_t index) const;
    bool on_button(float x, float y) const { return button_at(x, y) >= 0; }
    // True once after a finger lands on the Settings button.
    bool take_settings_tap();
    struct Stick {
        bool held = false;
        std::int64_t finger = 0;
        float origin_x = 0.0f, origin_y = 0.0f; // where the finger landed
        float x = 0.0f, y = 0.0f;               // where it is now (clamped to the ring)
    };
    // `radius` is the full-deflection distance in pixels; `deadzone` a fraction of it.
    void configure(float radius, float deadzone);
    void finger_down(std::int64_t finger, float x, float y, float window_width);
    void finger_motion(std::int64_t finger, float x, float y);
    void finger_up(std::int64_t finger);
    void clear();
    StickVector move() const { return vector(move_); }
    StickVector aim() const { return vector(aim_); }
    const Stick& move_stick() const { return move_; }
    const Stick& aim_stick() const { return aim_; }
    float radius() const { return radius_; }

private:
    StickVector vector(const Stick& stick) const;
    Stick* stick_for(std::int64_t finger);
    int button_at(float x, float y) const;
    Stick move_, aim_;
    std::vector<Button> buttons_;
    std::vector<std::pair<std::int64_t, int>> button_fingers_; // finger -> button id
    bool settings_tapped_ = false;
    float radius_ = 96.0f;
    float deadzone_ = 0.15f;
};
// On-screen buttons for a landscape window, in the side bands beside the 4:3 image
// (sized from the window height). Always: Settings and START top-left. In menus: a
// widely spaced A/B/X/Y diamond in the right band. In play: the bomb (L) in the right
// band, the R button above it when the mode picks targets with R, and the diamond only
// when `face_buttons_in_play`. Playing on the touch screen: only Settings and START.
std::vector<TouchSticks::Button> touch_button_layout(int width, int height, const PlayContext& play,
                                                     bool face_buttons_in_play = false);
inline std::vector<TouchSticks::Button> touch_button_layout(int width, int height, bool gameplay,
                                                            bool face_buttons_in_play = false) {
    PlayContext play;
    play.gameplay = gameplay;
    return touch_button_layout(width, height, play, face_buttons_in_play);
}
// Android's back key, fed by SDL key events rather than the key state: the back gesture
// sends its press and release together, and Android can hold key events back while a
// finger moves on the screen and then deliver both at once, so a poll of the state would
// never see the key down. Each press is decided when it starts: it closes the settings
// (and presses nothing), pauses the game with START in play, and is B in menus. Its button
// stays down for at least kMinPolls polls (the game reads the keys at 30 Hz) and for as long
// as the key is held, so the pause menu it opens never sees a B. A press that arrives while
// another is still showing waits for it and a short release, so the game sees a new press.
class BackKey {
public:
    static constexpr int kMinPolls = 6, kGapPolls = 3;
    struct Result {
        std::uint16_t buttons = 0;
        bool close_settings = false;
    };
    void press() {           // key down (not an auto-repeat)
        if (queued_ < 2) ++queued_;
        down_ = true;
    }
    void release() { down_ = false; }   // key up, or the window lost the keyboard
    // Once per poll.
    Result update(bool settings_open, bool gameplay) {
        Result result;
        if (active_) {
            if (++polls_ >= kMinPolls && (!down_ || queued_ > 0)) {
                active_ = false;
                gap_ = kGapPolls;
            }
        } else if (gap_ > 0) {
            --gap_;
        }
        if (!active_ && gap_ == 0 && queued_ > 0) {
            --queued_;
            active_ = true;
            polls_ = 0;
            button_ = settings_open ? 0 : gameplay ? kBtnStart : kBtnB;
            result.close_settings = settings_open;
        }
        if (active_) result.buttons = button_;
        return result;
    }

private:
    int queued_ = 0, polls_ = 0, gap_ = 0;
    bool down_ = false, active_ = false;
    std::uint16_t button_ = 0;
};
// D-pad bits that a stick vector stands for in 8-way menus (threshold per axis).
std::uint16_t dpad_from_vector(const StickVector& stick, float threshold = 0.5f);

// Cartridge save chip choices offered by the launcher; same names as `--backup-type` / [cartridge] backup_type.
// "auto" leaves the choice to the build's abi.ini or the size of an existing save file.
inline constexpr std::array<std::string_view, 9> kBackupTypeNames{
    "auto", "eeprom64k", "eeprom8k", "eeprom512b", "eeprom128k", "flash256k", "flash512k", "flash1m", "flash8m"};
bool is_backup_type_name(std::string_view name);
std::string backup_type_label(std::string_view name);                    // "EEPROM 64 KB", "AUTO", ...
std::string cycle_backup_type(std::string_view current, int delta);      // unknown names count as "auto"
std::string audio_debug_status(int solo, const std::array<bool, 16>& muted);

struct Rect { int x; int y; int w; int h; };
struct ScreenRects { Rect top; Rect bottom; int width; int height; };

enum class DebugControl { None, Note, Pause, Overlay };
struct DebugControlRects { Rect note; Rect pause; Rect overlay; };

// Coordinates are renderer-output pixels; callers scale window coordinates before hit testing.
DebugControlRects debug_control_rects(int width, int height);
DebugControl debug_control_at(int x, int y, int width, int height);

ScreenRects layout_rects(ScreenLayout layout, int width, int height, bool integer_scaling = false);

bool map_touch(ScreenLayout layout, int width, int height, int x, int y, int& pen_x, int& pen_y, bool integer_scaling = false);
struct ConfigData {
    FrontendConfig frontend;
    std::array<int, 12> keycodes{};
    std::array<int, 12> gamepad_buttons{};
    int key_layout = 0;
    int key_swap = 0;
    int key_fullscreen = 0;
    int key_filter = 0;
    int key_integer = 0;
    int key_lid = 0;
    int key_fast_forward = 0;
    int key_screenshot = 0;
    int key_gpu3d_scale = 0;
    int key_volume_down = 0;
    int key_volume_up = 0;
    int key_mute = 0;
    int key_pause = 0;
    std::string language = "en";
    std::string backup_type = "auto";
    std::string rom_path;
    std::string save_path;
    bool debug_tool = false;
    bool capture_memory_dumps = true;
    bool frame_time_overlay = false;
};

ConfigData default_config();
std::string serialize_config(const ConfigData& config);
ConfigData parse_config(std::string_view text, ConfigData base = default_config());
std::uint16_t gamepad_button_mask(int button);
std::uint16_t configured_gamepad_mask(const std::array<int, 12>& mapping, int button);

// Returns the desired number of output frames accumulated for the supplied
// source frame count/rates; fractional source position is retained by caller.
std::size_t resampled_frame_count(double source_frames, double source_rate, int output_rate,
                                  double rate_adjustment = 0.0);
std::vector<std::int16_t> resample_stereo_cubic(const std::int16_t* input, std::size_t frames,
                                                 double source_rate, int output_rate,
                                                 double& source_position, double rate_adjustment = 0.0);
void resample_stereo_cubic_into(const std::int16_t* input, std::size_t frames, double source_rate,
                                int output_rate, double& source_position,
                                std::vector<std::int16_t>& output, double rate_adjustment = 0.0);

} // namespace dsr::frontend_detail
