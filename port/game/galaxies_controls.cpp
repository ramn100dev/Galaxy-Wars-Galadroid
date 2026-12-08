#include "galaxies_controls.h"

#include <dsr/cpu.h>
#include <dsr/machine.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

// Guest facts (European ROM YGLP, ARM9 main module), found by watching writes to
// the ship object and reading the code around them:
//
//   func_02014844  once per game tick: reads KEYINPUT, clears the move vector,
//                  then calls func_02013d5c (D-pad or face buttons -> move),
//                  func_02013e94 (face buttons or D-pad -> aim) and
//                  func_0201420c (stylus -> aim or move) depending on the
//                  profile's control options.
//   0x021a8d60     move vector {x, y}, 20.12 fixed point (0x1000 = 1.0), +y down.
//                  The ship (func_02016c5c) thrusts with vector * acceleration
//                  only while |v|^2 > 0x333 (|v| > ~0.447), and turns its hull
//                  toward atan2(v).
//   0x021a8d68     aim vector, same format; any non-zero direction fires.
//   0x021a54c0     screen state ([0x021a4d20 + 0x7a0], also checked by the ship):
//                  0x10 in play, 0x11 pause menu, 0x12 Game Over, 0x03 drone select
//                  and level results, other values in the remaining menus.
//   0x021a9bbc     ([0x021a9b54 + 0x68]) "Wii game linked": set to 1 by
//                  0x020d8734 after a Wii connection; func_020cb870 (galaxy
//                  info: LAMBDA "Locked / To unlock connect to Wii Game") and
//                  the check at 0x020cc130 (entering LAMBDA) only check it. The port sets it,
//                  so LAMBDA is open without the Wii.
//   0x021a9a3c     ([0x021a8c8c + 0xdb0]) mode of the game being played: 0 Retro
//                  Evolved, 1 Galaxies, 4 Simultaneous, 5 Co-op, 6 Versus; 9 in the
//                  menus. 0x0206f440 indexes the level table with it. In Simultaneous
//                  R cycles the target enemy (L stays the bomb); in Versus the guest
//                  has no ship and drags enemies onto the arena on the touch screen.
namespace galaxies {
namespace {

constexpr std::uint32_t kInputTick = 0x02014844u;
constexpr std::uint64_t kInputTickHash = 0x87e91f3b0dfc0248ull;
constexpr std::uint32_t kMoveVector = 0x021a8d60u;
constexpr std::uint32_t kAimVector = 0x021a8d68u;
constexpr std::uint32_t kScreenState = 0x021a54c0u;
constexpr std::uint32_t kStateInPlay = 0x10u;
constexpr std::uint32_t kWiiLinked = 0x021a9b54u + 0x68u;
constexpr std::uint32_t kGameMode = 0x021a8c8cu + 0xdb0u;
constexpr std::uint32_t kModeSimultaneous = 4u;
constexpr std::uint32_t kModeVersus = 6u;
// Smallest move length the ship still thrusts with (see above), plus a margin.
constexpr float kMinThrust = 0.46f;

struct Vector {
    std::atomic<bool> active{false};
    std::atomic<std::int32_t> x{0};
    std::atomic<std::int32_t> y{0};
};

Vector g_move;
Vector g_aim;
dsr::GuestFn g_original_input_tick = nullptr;
dsr::Machine* g_machine = nullptr;

std::int32_t to_fixed(float value) {
    return static_cast<std::int32_t>(std::lround(value * 4096.0f));
}

// Stores the direction of (x, y) with the given length; false when there is none.
bool store(Vector& out, bool active, float x, float y, float length_for_unit) {
    const float length = std::sqrt(x * x + y * y);
    if (!active || !(length > 1e-4f)) {
        out.active.store(false, std::memory_order_relaxed);
        return false;
    }
    out.x.store(to_fixed(x / length * length_for_unit), std::memory_order_relaxed);
    out.y.store(to_fixed(y / length * length_for_unit), std::memory_order_relaxed);
    out.active.store(true, std::memory_order_relaxed);
    return true;
}

void write_vector(dsr::Cpu* cpu, std::uint32_t address, const Vector& v) {
    cpu->m->write32(dsr::CpuId::Arm9, address,
                    static_cast<std::uint32_t>(v.x.load(std::memory_order_relaxed)));
    cpu->m->write32(dsr::CpuId::Arm9, address + 4,
                    static_cast<std::uint32_t>(v.y.load(std::memory_order_relaxed)));
}

void input_tick_hook(dsr::Cpu* cpu) {
    g_original_input_tick(cpu);
    // Same as having linked the Wii game once (the code at 0x020d8734 stores 1 on success).
    if (cpu->m->read32(dsr::CpuId::Arm9, kWiiLinked) == 0) cpu->m->write32(dsr::CpuId::Arm9, kWiiLinked, 1);
    if (g_move.active.load(std::memory_order_relaxed)) write_vector(cpu, kMoveVector, g_move);
    if (g_aim.active.load(std::memory_order_relaxed)) write_vector(cpu, kAimVector, g_aim);
}

} // namespace

InstallResult install_controls(dsr::Machine& machine) {
    if (!machine.replace_function(dsr::CpuId::Arm9, -1, kInputTick, kInputTickHash,
                                  &input_tick_hook, &g_original_input_tick) ||
        !g_original_input_tick) {
        std::fprintf(stderr, "galaxies: input routine not found; analog sticks stay 8-way "
                             "(this build expects the European ROM)\n");
        return InstallResult::NotThisGame;
    }
    g_machine = &machine;
    return InstallResult::Installed;
}

bool in_gameplay() {
    return g_machine && g_machine->read32(dsr::CpuId::Arm9, kScreenState) == kStateInPlay;
}

dsr::PlayContext play_context(bool wireless_guest) {
    dsr::PlayContext context;
    context.gameplay = in_gameplay();
    if (!context.gameplay) return context;
    const std::uint32_t mode = g_machine->read32(dsr::CpuId::Arm9, kGameMode);
    context.target_button = mode == kModeSimultaneous;
    context.touch_screen_play = mode == kModeVersus && wireless_guest;
    return context;
}

void set_analog_input(const dsr::InputState& input) {
    // The stick length (0..1] sets the thrust: 1 is the DS full speed, a light push
    // still clears the ship's own thrust threshold. Frontends that want full speed at
    // any deflection send unit vectors.
    const float move_length = std::sqrt(input.move_x * input.move_x + input.move_y * input.move_y);
    const float thrust = kMinThrust + (1.0f - kMinThrust) * std::fmin(move_length, 1.0f);
    store(g_move, input.move_active, input.move_x, input.move_y, thrust);
    store(g_aim, input.aim_active, input.aim_x, input.aim_y, 1.0f);
}

} // namespace galaxies
