#include "ui_screenshot_capture.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
// 256x192 binary PPM (as written by dq9 --dump-frames) -> ARGB; a gradient otherwise.
std::vector<std::uint32_t> top_frame(const char* ppm_path) {
    std::vector<std::uint32_t> pixels(256 * 192);
    for (int y = 0; y < 192; ++y)
        for (int x = 0; x < 256; ++x)
            pixels[y * 256 + x] = 0xff000000u | (static_cast<std::uint32_t>(x) << 16) | (static_cast<std::uint32_t>(y) << 8) | 0x40u;
    if (!ppm_path) return pixels;
    std::ifstream in(ppm_path, std::ios::binary);
    std::string magic;
    int width = 0, height = 0, max = 0;
    in >> magic >> width >> height >> max;
    in.get();
    if (magic != "P6" || width != 256 || height != 192 || max != 255) return pixels;
    for (auto& pixel : pixels) {
        unsigned char rgb[3]{};
        in.read(reinterpret_cast<char*>(rgb), 3);
        pixel = 0xff000000u | (static_cast<std::uint32_t>(rgb[0]) << 16) | (static_cast<std::uint32_t>(rgb[1]) << 8) | rgb[2];
    }
    return pixels;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 4) {
        std::cerr << "usage: ui_screenshot_capture_test OUTPUT_DIR [TOP_SCREEN.ppm [BOTTOM_SCREEN.ppm]]\n";
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    const auto top = top_frame(argc >= 3 ? argv[2] : nullptr);
    const auto bottom = top_frame(argc == 4 ? argv[3] : nullptr);
    dsr::PlayContext targets, touch_screen;
    targets.gameplay = targets.target_button = true;
    touch_screen.gameplay = touch_screen.touch_screen_play = true;
    std::filesystem::create_directories(directory / "touch");
    if (!dsr::ui_detail::capture_launcher_screenshots(directory) ||
        !dsr::ui_detail::capture_debug_screenshots(directory) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "play-2400x1080.png", top.data(), 2400, 1080, true) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "menu-2400x1080.png", top.data(), 2400, 1080, false) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "settings-2400x1080.png", top.data(), 2400, 1080, true, true) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "play-1920x1080.png", top.data(), 1920, 1080, true) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "play-target-2400x1080.png", top.data(), bottom.data(), 2400, 1080, targets) ||
        !dsr::ui_detail::capture_touch_controls_screenshot(directory / "touch" / "touch-screen-2400x1080.png", top.data(), bottom.data(), 2400, 1080, touch_screen)) {
        std::cerr << "failed to render one or more offscreen UI screenshots\n";
        return 1;
    }
    std::cout << "offscreen launcher, debug and touch-control screenshots written to " << directory << '\n';
    return 0;
}
