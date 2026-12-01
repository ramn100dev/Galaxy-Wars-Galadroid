// Headless check of the game core without SDL, for targets where the full host
// cannot run (an AArch64 build under qemu-user, CI): boots the image, replays an
// input script (same format as dq9 --input-script, analog columns included) with
// the twin-stick hook installed, and at every dump frame writes the top screen
// as PPM and prints the ship's move/aim vectors from guest RAM.
//
//   galaxies_check ROM ABI_INI SCRIPT FRAMES OUT_DIR DUMP_FRAME[,DUMP_FRAME...]

#include "galaxies_controls.h"

#include "dsr/abi_config.h"
#include "dsr/machine.h"
#include "dsr/rt.h"
#include "dsr/session.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace {

struct Row {
    unsigned mask = 0;
    int x = -1, y = -1, mx = 0, my = 0, ax = 0, ay = 0;
};

double degrees(std::int32_t x, std::int32_t y) {
    return std::atan2(-static_cast<double>(y), static_cast<double>(x)) * 180.0 / 3.14159265358979;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 7) {
        std::fprintf(stderr, "usage: galaxies_check ROM ABI_INI SCRIPT FRAMES OUT_DIR FRAME[,FRAME...]\n");
        return 2;
    }
    const std::filesystem::path out_dir = argv[5];
    std::filesystem::create_directories(out_dir);
    std::map<long, Row> script;
    {
        std::ifstream in(argv[3]);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream fields(line);
            long frame;
            Row row;
            if (!(fields >> frame >> row.mask >> row.x >> row.y)) continue;
            fields >> row.mx >> row.my >> row.ax >> row.ay;
            script[frame] = row;
        }
    }
    std::set<long> dumps;
    {
        std::stringstream list(argv[6]);
        std::string item;
        while (std::getline(list, item, ',')) dumps.insert(std::stol(item));
    }
    const long frames = std::stol(argv[4]);

    dsr::MachineConfig mc;
    mc.rom_path = argv[1];
    mc.save_path = out_dir / "check.sav";
    std::filesystem::remove(mc.save_path);
    mc.firmware.language = 1;
    mc.deterministic_rtc = true;
    mc.rtc_epoch_seconds = 1700000000;
    mc.arm9_table = dsr::gen_table_arm9();
    mc.arm7_table = dsr::gen_table_arm7();
    mc.arm9_regions = dsr::gen_dispatch_regions_arm9();
    mc.arm7_regions = dsr::gen_dispatch_regions_arm7();
    mc.guest_abi = dsr::load_guest_abi_config(argv[2]);
    dsr::Session session(mc);
    dsr::Machine& machine = session.machine();
    const bool hooked = galaxies::install_controls(machine) == galaxies::InstallResult::Installed;
    std::printf("hook=%s\n", hooked ? "installed" : "missing");

    const auto start = std::chrono::steady_clock::now();
    for (long frame = 0; frame < frames; ++frame) {
        dsr::InputState in;
        if (const auto it = script.find(frame); it != script.end()) {
            const Row& r = it->second;
            in.buttons = static_cast<std::uint16_t>(r.mask);
            in.pen_down = r.x >= 0;
            in.pen_x = r.x;
            in.pen_y = r.y;
            in.move_active = r.mx != 0 || r.my != 0;
            in.move_x = r.mx / 1000.0f;
            in.move_y = r.my / 1000.0f;
            in.aim_active = r.ax != 0 || r.ay != 0;
            in.aim_x = r.ax / 1000.0f;
            in.aim_y = r.ay / 1000.0f;
        }
        galaxies::set_analog_input(in);
        session.step(in);
        if (dumps.count(frame)) {
            char name[64];
            std::snprintf(name, sizeof name, "frame_%04ld_top.ppm", frame);
            std::ofstream ppm(out_dir / name, std::ios::binary);
            ppm << "P6\n256 192\n255\n";
            const std::uint32_t* px = session.screen_top();
            for (int i = 0; i < 256 * 192; ++i) {
                const char rgb[3] = {static_cast<char>((px[i] >> 16) & 0xff),
                                     static_cast<char>((px[i] >> 8) & 0xff),
                                     static_cast<char>(px[i] & 0xff)};
                ppm.write(rgb, 3);
            }
            const auto rd = [&](std::uint32_t a) {
                return static_cast<std::int32_t>(machine.read32(dsr::CpuId::Arm9, a));
            };
            const std::int32_t mx = rd(0x021a8d60), my = rd(0x021a8d64);
            const std::int32_t ax = rd(0x021a8d68), ay = rd(0x021a8d6c);
            std::printf("frame %ld play=%d move=(%d,%d) %.1f deg aim=(%d,%d) %.1f deg\n", frame,
                        galaxies::in_gameplay() ? 1 : 0, mx, my, degrees(mx, my), ax, ay, degrees(ax, ay));
            std::fflush(stdout);
        }
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%ld frames in %.1f s (%.1f fps)\n", frames, seconds, frames / seconds);
    return 0;
}
