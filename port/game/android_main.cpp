// Android entry point. SDLActivity loads libmain.so and calls SDL_main on its
// native thread. This unpacks the image and thread-layer config bundled in the
// APK's assets into app-private storage (once; again only if their size changes),
// points the frontend's settings/save folders there and runs the desktop entry.
//
// The APK carries game data derived from your own cartridge image: keep it to
// yourself, never share or upload it.

#include <SDL.h>

#include "dsr/rt.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

int dq9_main(int argc, char** argv);

namespace {

// Without a console a fatal guest error would just close the app: say why first.
void show_fatal(const char* reason) {
    char text[512];
    std::snprintf(text, sizeof text,
                  "El juego se ha detenido por un error del port:\n\n%s\n\n"
                  "Anota este texto (y en qué parte del juego estabas) para corregirlo.",
                  reason);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "GW Galaxies", text, nullptr);
}

// `always`: copy even when a file of the same size is there (small files whose content
// can change between versions); otherwise the size decides (the 64 MB image).
bool unpack_asset(const char* asset, const std::filesystem::path& target, bool always) {
    SDL_RWops* in = SDL_RWFromFile(asset, "rb");
    if (!in) {
        SDL_Log("galaxies: asset %s missing: %s", asset, SDL_GetError());
        return false;
    }
    const Sint64 size = SDL_RWsize(in);
    std::error_code error;
    if (!always && size >= 0 && std::filesystem::is_regular_file(target, error) &&
        std::filesystem::file_size(target, error) == static_cast<std::uintmax_t>(size)) {
        SDL_RWclose(in);
        return true;
    }
    const std::filesystem::path partial = target.string() + ".part";
    bool ok = true;
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        std::vector<char> buffer(1 << 20);
        for (;;) {
            const size_t got = SDL_RWread(in, buffer.data(), 1, buffer.size());
            if (got == 0) break;
            out.write(buffer.data(), static_cast<std::streamsize>(got));
        }
        ok = static_cast<bool>(out);
    }
    SDL_RWclose(in);
    if (ok) std::filesystem::rename(partial, target, error);
    if (!ok || error) {
        SDL_Log("galaxies: cannot unpack %s to %s", asset, target.c_str());
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    dsr::set_fatal_report(&show_fatal);
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    const char* internal = SDL_AndroidGetInternalStoragePath();
    if (!internal) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Geometry Wars Galaxies",
                                 "No app storage available.", nullptr);
        return 1;
    }
    const std::filesystem::path base = internal;
    std::error_code error;
    for (const char* sub : {"config", "data", "game", "tmp"}) std::filesystem::create_directories(base / sub, error);
    setenv("HOME", base.c_str(), 1);
    setenv("TMPDIR", (base / "tmp").c_str(), 1); // bionic's default /data/local/tmp is not ours
    setenv("XDG_CONFIG_HOME", (base / "config").c_str(), 1);
    setenv("XDG_DATA_HOME", (base / "data").c_str(), 1);

    // Diagnostics land where a file manager (or `adb pull`) can reach them.
    if (const char* external = SDL_AndroidGetExternalStoragePath()) {
        const std::string log = std::string(external) + "/galaxies-log.txt";
        std::freopen(log.c_str(), "w", stderr);
        std::setvbuf(stderr, nullptr, _IOLBF, 0);
    }

    const std::filesystem::path rom = base / "game" / "galaxies.nds";
    const std::filesystem::path abi = base / "game" / "abi.ini";
    if (!unpack_asset("galaxies.nds", rom, false) || !unpack_asset("abi.ini", abi, true)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Geometry Wars Galaxies",
                                 "The game data inside this APK could not be unpacked.", nullptr);
        return 1;
    }
    std::string rom_arg = rom.string(), abi_arg = abi.string();
    std::string name = "galaxies", rom_flag = "--rom", abi_flag = "--abi-config";
    std::vector<char*> args = {name.data(), rom_flag.data(), rom_arg.data(), abi_flag.data(), abi_arg.data(),
                               nullptr};
    return dq9_main(static_cast<int>(args.size()) - 1, args.data());
}
