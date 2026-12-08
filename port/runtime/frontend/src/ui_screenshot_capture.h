#pragma once

#include <dsr/frontend.h>

#include <cstdint>
#include <filesystem>

namespace dsr::ui_detail {

bool capture_launcher_screenshots(const std::filesystem::path& directory);
bool capture_debug_screenshots(const std::filesystem::path& directory);
// Phone layout with the touch overlay over one 256x192 ARGB top-screen frame.
bool capture_touch_controls_screenshot(const std::filesystem::path& path, const std::uint32_t* top,
                                       int width, int height, bool gameplay, bool settings = false);
// Same with both screens and a full play context (R button, playing on the touch screen).
bool capture_touch_controls_screenshot(const std::filesystem::path& path, const std::uint32_t* top,
                                       const std::uint32_t* bottom, int width, int height,
                                       const PlayContext& play);

} // namespace dsr::ui_detail
