// No Flying Altitude Restrictions: raises the flight ceiling of GTA VI for planes and helicopters, in the flight model and
// on the HUD. docs/findings.md says where each limit sits and how it was found.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

#include <vise.h>

extern "C" IMAGE_DOS_HEADER __ImageBase; // this file, as loaded

#define NAME "no-flying-altitude-restrictions"

namespace {

// Build 1.0.2.1, the only one these offsets and the structures below were checked on.
constexpr uint32_t BUILD_TIMESTAMP = 0x6AF783D4;
constexpr uint64_t BUILD_IMAGE_SIZE = 0xB06D000; // a launcher may add sections behind it
constexpr uint32_t CODE_BEGIN = 0x1000;
constexpr uint32_t CODE_END = 0x5F40966;
constexpr uint32_t PLAYER_VEHICLE = 0xAB760C8; // pointer to the vehicle the player is in, or null
constexpr uint32_t PHYSICS_LEVEL = 0xABBF348;  // pointer to the physics level
constexpr uint32_t WORLD_TOP = 0x98C1398;      // highest Z of a position the game takes to be in its world

// In metres.
constexpr float GAME_CEILING = 700;
constexpr float FADE = 175; // above the ceiling, lift and thrust fade to nothing over this distance
constexpr float LEAST_ALTITUDE = GAME_CEILING + FADE;
constexpr float MOST_ALTITUDE = 5000;
constexpr float AIR_TRAFFIC_TOP = 2600;
constexpr float GAME_WORLD_TOP = 10800;
constexpr float NEW_WORLD_TOP = 100000; // out of reach, as an aircraft coasts a few kilometres past the ceiling at most

const vise_host_api_v1* host;
uint8_t* image;
float ceiling;

vise_str_view_t view(std::string_view text)
{
    return {text.data(), text.size()};
}

void say(vise_log_level_t level, const char* format, ...)
{
    char line[300] = "[" NAME "] ";
    const size_t start = strlen(line);
    va_list values;
    va_start(values, format);
    vsnprintf(line + start, sizeof line - start, format, values);
    va_end(values);
    if (host->log)
        host->log(host->ctx, level, view(line));
}

template <class T>
T& field(uint8_t* base, size_t offset)
{
    return *reinterpret_cast<T*>(base + offset);
}

// ---------------------------------------------------------------------------
// What runs in place of the game's functions
// ---------------------------------------------------------------------------

// For the minimap, the flight HUD and scripts. The game says 700 m for the player and 2450 m for everyone else.
float ceiling_of(void*)
{
    return ceiling;
}

// For the flight models and the altitude alarm: metres above the ceiling, or -1 below it.
float height_above_ceiling(void*, float z)
{
    return z < ceiling ? -1.0f : z - ceiling;
}

// Lift, thrust and drag are scaled by it: 1 up to 800 m in the game, then less and less until nothing is left at 2000 m.
float (*game_air_density)(float);
float air_density(float z)
{
    return game_air_density(z - (ceiling - GAME_CEILING));
}

// Queued for a moving body seen above 5400 m or below -3400 m. It ends the body's physics: an aircraft would hang in the air.
void (*game_park_body)(const uint32_t*);
void park_body(const uint32_t* handle)
{
    uint8_t* slot = field<uint8_t*>(field<uint8_t*>(image, PHYSICS_LEVEL), 0x28) + (*handle & 0xFFFF) * 16;
    uint8_t* body = field<uint8_t*>(slot, 0);
    if (body && field<uint16_t>(slot, 8) == *handle >> 16) {
        // Not 5400: on its way down, the body may have passed it since it was queued.
        const float z = field<float>(body, 0x88);
        if (z > 0 && z < NEW_WORLD_TOP)
            return;
    }
    game_park_body(handle);
}

// Makes the box of the world on the first call, and is called before each use of it. The view freezes when the camera leaves it.
void (*game_make_world_box)();
void make_world_box()
{
    game_make_world_box();
    float& top = field<float>(image, WORLD_TOP);
    if (top < NEW_WORLD_TOP)
        top = NEW_WORLD_TOP;
}

// Deletes the aircraft of the air traffic above 2600 m, and the player may have taken one of them.
// shortcut: spares them all while the player is up there; look at each aircraft if they ever pile up
void (*game_clear_air_traffic)();
void clear_air_traffic()
{
    uint8_t* vehicle = field<uint8_t*>(image, PLAYER_VEHICLE);
    if (vehicle && field<float>(vehicle, 0x78) > AIR_TRAFFIC_TOP - 100)
        return;
    game_clear_air_traffic();
}

// A missile blows up as soon as it is outside the world, which ends at 2700 m for it: up there, at the wing it was fired from.
// Above the game's ceiling, the answer is the one for the same spot at that ceiling.
bool (*game_missile_in_world)(const float*);
bool missile_in_world(const float* position)
{
    alignas(16) float spot[4];
    memcpy(spot, position, sizeof spot);
    if (spot[2] > GAME_CEILING && spot[2] < NEW_WORLD_TOP)
        spot[2] = GAME_CEILING;
    return game_missile_in_world(spot);
}

struct Hook {
    const char* name;
    uint32_t rva;
    const char* pattern; // how the function starts; ?? is part of an address, or of the reads of thread variables that launchers rewrite
    void* detour;
    void** original;
    vise_handle_t handle;
} hooks[] = {
    {"ceiling_of", 0xB84C90,
     "56 57 53 48 83 EC 50 48 8D 7C 24 28 48 8D 5C 24 40 48 89 CE 48 C7 07 00 00 00 00 48 89 DA C5 F8 28 41 70 48 8D 4C 24 30 "
     "C5 F8 29 01 E8 ?? ?? ?? ?? 48 89 D9 48 89 FA E8 ?? ?? ?? ??",
     reinterpret_cast<void*>(ceiling_of), nullptr, {}},
    {"height_above_ceiling", 0x18F670,
     "56 57 53 48 83 EC 60 C5 F8 29 74 24 50 48 8D 7C 24 28 48 8D 5C 24 40 48 89 CE C5 F8 28 F1 48 C7 07 00 00 00 00 48 89 DA "
     "C5 F8 28 41 70 48 8D 4C 24 30 C5 F8 29 01 E8 ?? ?? ?? ??",
     reinterpret_cast<void*>(height_above_ceiling), nullptr, {}},
    {"air_density", 0x523ED70,
     "C5 F0 57 C9 31 C0 C5 F8 2E C1 77 0F 89 C0 48 8D 0D ?? ?? ?? ?? C5 FA 10 04 81 C3 31 C0 C5 F8 2E 05 ?? ?? ?? ?? 48 8D 0D "
     "?? ?? ?? ?? 0F 97 C0 FF C0 C5 FA 10 0C 81",
     reinterpret_cast<void*>(air_density), reinterpret_cast<void**>(&game_air_density), {}},
    {"park_body", 0x274FF80,
     "8B 09 48 8B 15 ?? ?? ?? ?? 0F B7 C1 41 89 C8 48 8B 4A 28 41 C1 E8 10 C1 E0 04 66 44 39 44 01 08 75 1A 48 01 C1 48 8B 09 "
     "48 85 C9 74 0F 48 8D 15 ?? ?? ?? ?? 45 31 C0 E9 ?? ?? ?? ??",
     reinterpret_cast<void*>(park_body), reinterpret_cast<void**>(&game_park_body), {}},
    {"make_world_box", 0x52DBAB0,
     "48 83 EC 28 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 7F 05 48 83 C4 "
     "28 C3 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 3D ?? ?? ?? ?? FF 75 E6 C5 F8 28 05 ?? ?? ?? ?? C5 F8 28 0D ?? ?? ?? ?? 48 8D "
     "0D ?? ?? ?? ?? C5 F8 29 05 ?? ?? ?? ?? C5 F8 29 0D",
     reinterpret_cast<void*>(make_world_box), reinterpret_cast<void**>(&game_make_world_box), {}},
    {"clear_air_traffic", 0x4D50B0,
     "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC 98 00 00 00 C5 78 29 8C 24 80 00 00 00 C5 78 29 44 24 70 C5 F8 29 7C 24 60 "
     "C5 F8 29 74 24 50 8B 2D ?? ?? ?? ?? 4C 8D 35 ?? ?? ?? ?? 85 ED",
     reinterpret_cast<void*>(clear_air_traffic), reinterpret_cast<void**>(&game_clear_air_traffic), {}},
    {"missile_in_world", 0x29822F0,
     "C5 F8 28 01 C4 E2 79 18 0D ?? ?? ?? ?? C4 E2 79 18 15 ?? ?? ?? ?? C5 F8 54 C9 C5 F0 C2 CA 11 C5 F8 50 C1 F6 D0 A8 07 75 5D "
     "C5 F8 28 0D ?? ?? ?? ?? C5 F8 C2 15 ?? ?? ?? ?? 02 C5 F0 C2 C8 02 C5 E8 54 C9",
     reinterpret_cast<void*>(missile_in_world), reinterpret_cast<void**>(&game_missile_in_world), {}},
};

// ---------------------------------------------------------------------------
// Finding, hooking and letting go
// ---------------------------------------------------------------------------

// The function that starts with the pattern, as an offset into the image. 0 if there is none, or more than one.
uint32_t find(const char* pattern)
{
    std::vector<int> bytes;
    for (; *pattern; pattern += pattern[2] ? 3 : 2)
        bytes.push_back(*pattern == '?' ? -1 : static_cast<int>(strtol(pattern, nullptr, 16)));
    uint32_t found = 0;
    for (uint32_t rva = CODE_BEGIN; rva + bytes.size() <= CODE_END; rva += 16) { // where the compiler puts functions
        size_t i = 0;
        while (i < bytes.size() && (bytes[i] < 0 || bytes[i] == image[rva + i]))
            ++i;
        if (i == bytes.size()) {
            if (found)
                return 0;
            found = rva;
        }
    }
    return found;
}

// VISE asks to try again when a thread is in the few bytes it has to change.
template <class F>
vise_status_t patiently(F act)
{
    vise_status_t status = act();
    for (int tries = 0; status == VISE_ERR_UNAVAILABLE && tries < 50; ++tries) {
        Sleep(2);
        status = act();
    }
    return status;
}

void let_go()
{
    for (Hook& hook : hooks) {
        if (vise_handle_valid(hook.handle)
            && patiently([&] { return host->unregister_hook(host->ctx, hook.handle); }) == VISE_ERR_UNAVAILABLE)
            say(VISE_LOG_WARN, "could not take out the hook on %s", hook.name);
        hook.handle = {};
    }
    if (image && field<float>(image, WORLD_TOP) == NEW_WORLD_TOP)
        field<float>(image, WORLD_TOP) = GAME_WORLD_TOP;
}

// All of them or none.
vise_status_t install()
{
    for (const Hook& hook : hooks) {
        if (const uint32_t found = find(hook.pattern); found != hook.rva) {
            say(VISE_LOG_ERROR, "off: %s is at 0x%X instead of 0x%X (0 is nowhere). Another mod may have changed it.",
                hook.name, found, hook.rva);
            return VISE_ERR_NOT_FOUND;
        }
    }
    for (Hook& hook : hooks) {
        const vise_hook_desc_v1 desc{sizeof desc, 0, hook.rva, hook.detour, hook.original, nullptr, 0, 0};
        const vise_status_t status = patiently([&] { return host->register_hook(host->ctx, &desc, &hook.handle); });
        if (status != VISE_OK) {
            say(VISE_LOG_ERROR, "off: no hook on %s (%s)", hook.name, vise_status_name(status));
            let_go();
            return status;
        }
    }
    return VISE_OK;
}

std::wstring settings_file()
{
    std::wstring path(0x8000, L'\0');
    path.resize(GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), path.data(), static_cast<DWORD>(path.size())));
    path.resize(path.rfind(L'\\'));
    if (path.ends_with(L"\\.vise-hot")) // VISE may run a copy from there, so that the file can be replaced
        path.resize(path.rfind(L'\\'));
    return path + L"\\" NAME L".ini";
}

float wanted_altitude(const std::wstring& settings)
{
    wchar_t text[32];
    GetPrivateProfileStringW(L"altitude", L"MaxAltitude", L"", text, ARRAYSIZE(text), settings.c_str());
    wchar_t* end;
    const float metres = wcstof(text, &end);
    return end == text || !std::isfinite(metres) ? MOST_ALTITUDE : std::clamp(metres, LEAST_ALTITUDE, MOST_ALTITUDE);
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* given, vise_plugin_info_v1* info)
{
    // Hooks came with ABI 1.6, and nothing newer is used.
    if (!given || given->abi_major != VISE_ABI_MAJOR || given->size < offsetof(vise_host_api_v1, read_log))
        return VISE_ERR_ABI_MISMATCH;
    if (!info)
        return VISE_ERR_INVALID_ARG;
    host = given;
    *info = {sizeof *info, VISE_ABI_MAJOR, 6, view("No Flying Altitude Restrictions"), view("1.0.6"), view(NAME " contributors")};

    const std::wstring settings = settings_file();
    if (!GetPrivateProfileIntW(L"altitude", L"Enabled", 1, settings.c_str())) {
        say(VISE_LOG_INFO, "off: the settings do not say Enabled=1");
        return VISE_OK;
    }
    vise_target_image_info_v1 game{sizeof game, 0, 0, 0, {}};
    if (host->target_image(host->ctx, &game) != VISE_OK || game.coff_timestamp != BUILD_TIMESTAMP || game.image_size < BUILD_IMAGE_SIZE) {
        say(VISE_LOG_ERROR, "off: this is not build 1.0.2.1 of the game");
        return VISE_ERR_NOT_SUPPORTED;
    }
    image = reinterpret_cast<uint8_t*>(game.base_address);
    const float altitude = wanted_altitude(settings);
    ceiling = altitude - FADE;
    const vise_status_t status = install();
    if (status == VISE_OK)
        say(VISE_LOG_INFO, "on: planes and helicopters climb to %.0f m", altitude);
    return status;
}

// VISE takes the hooks out by itself before it calls this; what is left of them goes here.
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    let_go();
}
