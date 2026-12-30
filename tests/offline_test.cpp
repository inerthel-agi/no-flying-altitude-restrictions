// Runs the plugin on the game's own code, read from its file into memory. The game does not start and its files stay as they are.
//   cl /nologo /std:c++20 /O2 /MT /EHsc /utf-8 /arch:AVX /Ivise /Fobuild\ tests\offline_test.cpp /Febuild\offline_test.exe
//   build\offline_test.exe <game_scarlett_master.exe> build\no-flying-altitude-restrictions.asi
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <vise.h>

namespace fs = std::filesystem;

namespace {

int checks, failures;
#define CHECK(what) (++checks, (what) ? (void)0 : (void)(++failures, printf("FAILED at line %d: %s\n", __LINE__, #what)))

uint8_t* game;
uint8_t* room; // right behind the game, for code the test adds
uint32_t image_size, timestamp;
std::vector<uint8_t> code; // as it was before the plugin
constexpr uint32_t CODE = 0x1000, CODE_SIZE = 0x5F3F966;
constexpr uint32_t WORLD_TOP = 0x98C1398;

void map_game(const wchar_t* path)
{
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    std::vector<char> file(in ? static_cast<size_t>(in.tellg()) : 0);
    in.seekg(0).read(file.data(), file.size());
    if (!in || file.size() < 0x1000) {
        printf("cannot read %ls\n", path);
        exit(2);
    }
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(file.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(file.data())->e_lfanew);
    image_size = nt->OptionalHeader.SizeOfImage;
    timestamp = nt->FileHeader.TimeDateStamp;
    game = static_cast<uint8_t*>(VirtualAlloc(nullptr, image_size + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!game)
        exit(2);
    room = game + image_size;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section)
        memcpy(game + section->VirtualAddress, file.data() + section->PointerToRawData, std::min(section->SizeOfRawData, section->Misc.VirtualSize));
}

template <class T>
T& at(uint32_t rva)
{
    return *reinterpret_cast<T*>(game + rva);
}

template <class R, class... A>
R call(uint32_t rva, A... a)
{
    return reinterpret_cast<R (*)(A...)>(game + rva)(a...);
}

void put(uint32_t rva, std::initializer_list<int> bytes)
{
    for (const int byte : bytes)
        game[rva++] = static_cast<uint8_t>(byte);
}

// Makes one of the game's functions do nothing but return this.
void returns(uint32_t rva, const void* value)
{
    put(rva, {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xC3}); // mov rax, value; ret
    memcpy(game + rva + 2, &value, 8);
}

// Makes one of the game's functions do nothing but count its calls.
void counts(uint32_t rva, int* counter)
{
    put(rva, {0x50, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0x00, 0x58, 0xC3}); // push rax; mov rax, counter; inc [rax]; pop rax; ret
    memcpy(game + rva + 3, &counter, 8);
}

// ---------------------------------------------------------------------------
// VISE, as far as the plugin uses it
// ---------------------------------------------------------------------------

struct Placed {
    uint32_t rva;
    uint8_t first[5];
};
std::vector<Placed> placed;
int hooks_left, busy;
uint32_t said_timestamp, said_size;
std::string last_line;

void VISE_CALL write_log(void*, vise_log_level_t, vise_str_view_t line) { last_line.assign(line.data, line.len); }

vise_status_t VISE_CALL target_image(void*, vise_target_image_info_v1* out)
{
    if (out->size != sizeof *out)
        return VISE_ERR_INVALID_ARG;
    *out = {sizeof *out, said_timestamp, reinterpret_cast<uint64_t>(game), said_size, {"1.0.2.1", 7}};
    return VISE_OK;
}

void jump(uint8_t* from, const void* to)
{
    memcpy(from, "\xFF\x25\0\0\0\0", 6); // jmp to the address that follows
    memcpy(from + 6, &to, 8);
}

vise_status_t VISE_CALL register_hook(void*, const vise_hook_desc_v1* hook, vise_handle_t* handle)
{
    if (busy > 0 && busy--)
        return VISE_ERR_UNAVAILABLE;
    if (hook->size != sizeof *hook || hook->flags || hook->reserved || !hook->detour)
        return VISE_ERR_INVALID_ARG;
    if (hooks_left-- <= 0)
        return VISE_ERR_ALREADY_REGISTERED;
    // How many bytes of whole instructions make room for a jump, and where in them an address relative to the code sits.
    static constexpr struct { uint32_t rva; int size, address; } starts[] = {
        {0xB84C90, 7, 0}, {0x18F670, 7, 0}, {0x523ED70, 6, 0}, {0x274FF80, 9, 5}, {0x52DBAB0, 10, 6}, {0x4D50B0, 6, 0}, {0x29822F0, 13, 9}};
    for (const auto& start : starts) {
        if (start.rva != hook->target_rva)
            continue;
        uint8_t* function = game + start.rva;
        uint8_t* original = room + (placed.size() % 512) * 64;
        uint8_t* relay = original + 32;
        memcpy(original, function, start.size);
        if (start.address && function[start.address - 2] != 0x31) // the xor that a launcher may put there reads no address
            *reinterpret_cast<int32_t*>(original + start.address) += static_cast<int32_t>(function - original);
        jump(original + start.size, function + start.size);
        jump(relay, hook->detour);
        if (hook->original)
            *hook->original = original;
        placed.push_back({start.rva, {}});
        memcpy(placed.back().first, function, 5);
        *function = 0xE9;
        *reinterpret_cast<int32_t*>(function + 1) = static_cast<int32_t>(relay - function - 5);
        *handle = {static_cast<uint32_t>(placed.size()), 1};
        return VISE_OK;
    }
    return VISE_ERR_NOT_SUPPORTED;
}

vise_status_t VISE_CALL unregister_hook(void*, vise_handle_t handle)
{
    if (!handle.id || handle.id > placed.size() || !placed[handle.id - 1].rva)
        return VISE_ERR_NOT_FOUND;
    Placed& hook = placed[handle.id - 1];
    memcpy(game + hook.rva, hook.first, 5);
    hook.rva = 0;
    return VISE_OK;
}

size_t hooks_in_place()
{
    return std::count_if(placed.begin(), placed.end(), [](const Placed& hook) { return hook.rva != 0; });
}

vise_host_api_v1 host;

struct Plugin {
    HMODULE file;
    vise_status_t status = VISE_ERR_INTERNAL;
    vise_plugin_info_v1 info{};

    explicit Plugin(const fs::path& path) : file(LoadLibraryW(path.c_str()))
    {
        const auto init = reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(file, "vise_plugin_init"));
        if (init)
            status = init(&host, &info);
    }
    // VISE takes the hooks out first; the plugin has to manage without that too.
    void stop(bool vise_first)
    {
        for (uint32_t id = 1; vise_first && id <= placed.size(); ++id)
            unregister_hook(nullptr, {id, 1});
        reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(file, "vise_plugin_shutdown"))(&host);
    }
    ~Plugin() { FreeLibrary(file); }
};

// ---------------------------------------------------------------------------
// Questions to the game's code
// ---------------------------------------------------------------------------

struct alignas(16) Vec {
    float x, y, z, w;
};
alignas(16) uint8_t vehicle[0x200], ped[0x200], traffic_part[0x200], body[0x100];
int parked, deleted, complaints, missiles_ended, missiles_flying;

float ceiling() { return call<float>(0xB84C90, static_cast<void*>(vehicle)); }             // minimap, HUD, scripts
float height(float z) { return call<float>(0x18F650, static_cast<void*>(vehicle), z); }    // flight models, alarm
float fade(float z) { return call<float>(0x3BF080, height(z)); }                           // of lift and thrust
float density(float z) { return call<float>(0x523ED70, z); }                               // of the air
float push_down(float z)                                                                   // in g, on the way up
{
    Vec out{};
    call<void>(0x2C9190, &out, 100.0f, z, height(z));
    return out.z;
}

// Of a jet that points straight up, by the game's own formula: 9.8 is what its weight takes.
float thrust(float z)
{
    alignas(16) static uint8_t model[0x300], state[0x100], input[0x80];
    const auto set = [](uint8_t* base, size_t offset, auto value) { memcpy(base + offset, &value, sizeof value); };
    set(model, 0, 1.0f);              // strength of the jets
    set(model, 0x54, 100.0f);         // top speed of the air at the intake
    set(model, 0x204, 1);             // how many jets
    set(state, 0x80, 1.0f);           // mass
    set(state, 0x84, 1.0f);           // share of it that counts
    set(state, 0x88, height(z));
    set(state, 0x8C, uint8_t{1});     // running
    set(input, 0, 1.0f);              // throttle
    set(input, 0x2C, 1.0f);
    set(input, 0x3D, uint8_t{1});     // no turbulence
    Vec out{}, up{0, 0, 1, 0}, position{0, 0, z, 0};
    call<void>(0x3BDCC0, model, &out, &up, &position, state, input, 1.0f, 1.0f);
    return out.z;
}

// The game's threads have a block of variables of their own, which its code finds through the processor's gs register.
alignas(16) uint8_t thread_block[0x2000];
void* thread_blocks[4] = {thread_block};
template <class F>
auto on_a_game_thread(F act)
{
    const uint64_t mine = __readgsqword(0x58);
    __writegsqword(0x58, reinterpret_cast<uint64_t>(thread_blocks));
    const auto result = act();
    __writegsqword(0x58, mine);
    return result;
}

// Launchers may load the game as a DLL, whose block of variables is not the first in the list. They put a call to a stub of their
// own in place of each `mov r, gs:[58h]`.
void load_as_a_dll()
{
    constexpr int PLACE = 3;
    std::swap(thread_blocks[0], thread_blocks[PLACE]);
    const uint32_t stubs = image_size + 0x8000;
    for (int r = 0; r < 16; ++r) {
        const int high = r >> 3, low = r & 7;
        put(stubs + r * 32, {0x65, 0x48 | high << 2, 0x8B, low << 3 | 4, 0x25, 0x58, 0, 0, 0, // mov r, gs:[58h]
                             0x48 | high << 2 | high, 0x8D, 0x84 | low << 3, 0x20 | low, PLACE * 8, 0, 0, 0, // lea r, [r + PLACE * 8]
                             0xC3});
    }
    int reads = 0;
    for (uint32_t rva = CODE; rva < CODE + CODE_SIZE - 9; ++rva) {
        uint8_t* read = game + rva;
        const int r = (read[1] & 4) << 1 | read[3] >> 3;
        if (read[0] != 0x65 || (read[1] & ~4) != 0x48 || read[2] != 0x8B || (read[3] & 0xC7) != 4 || memcmp(read + 4, "\x25\x58\0\0\0", 5) || r == 4)
            continue;
        const uint32_t stub = stubs + r * 32 - (rva + 5);
        put(rva, {0xE8, 0, 0, 0, 0, 0x0F, 0x1F, 0x40, 0x00}); // call stub; nop
        memcpy(read + 1, &stub, 4);
        ++reads;
    }
    printf("the game as a launcher loads it as a DLL, %d reads of gs:[58h] rewritten:\n", reads);
}

bool in_world(Vec position) { return on_a_game_thread([&] { return call<uint8_t>(0x123ECE0, &position) != 0; }); }
bool camera_ok(float z)
{
    Vec camera[4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {100, 200, z, 0}};
    return on_a_game_thread([&] { return call<uint8_t>(0x4A248B0, camera) != 0; });
}

// Whether a body at this height is put to rest. Its handle may have outlived it: then nobody may look at the body.
bool parks(float z, bool alive = true)
{
    static struct { void* body; uint16_t generation; } slots[2];
    static void* level[8] = {nullptr, nullptr, nullptr, nullptr, nullptr, slots};
    slots[1] = {alive ? body : reinterpret_cast<void*>(16), 7};
    at<void*>(0xABBF348) = level;
    reinterpret_cast<Vec*>(body + 0x80)->z = z;
    const uint32_t handle = (alive ? 7 : 6) << 16 | 1;
    parked = 0;
    call<void>(0x274FF80, &handle);
    return parked == 1;
}

// An aircraft of the air traffic is at this height, with the player in it or not.
bool deletes(float z, bool with_player)
{
    reinterpret_cast<Vec*>(vehicle + 0x70)->z = z;
    at<void*>(0xAB760C8) = with_player ? vehicle : nullptr;
    deleted = 0;
    call<void>(0x4D50B0);
    return deleted == 1;
}

// Whether a missile here lives through the next frame, in flight or still under the wing.
bool flies(Vec position, bool fired = true)
{
    alignas(16) static uint8_t missile[0x100], part[0x300];
    static void* const no_target[3] = {nullptr, nullptr, game + 0x4810}; // the third answers no
    memcpy(missile + 0x70, &position, sizeof position);
    *reinterpret_cast<void**>(part + 8) = missile;
    *reinterpret_cast<const void**>(part + 0x50) = *reinterpret_cast<const void**>(part + 0xD0) = no_target;
    *reinterpret_cast<uint64_t*>(part + 0x20) = fired;
    missiles_ended = missiles_flying = 0;
    call<void>(0x3B01520, part);
    CHECK((missiles_ended == 0) == (missiles_flying == 1));
    return missiles_flying == 1;
}

void check_untouched_game()
{
    CHECK(ceiling() == 700);
    CHECK(height(650) == -1 && height(800) == 100);
    CHECK(fade(650) > 1 && fade(875) == 0); // which is why nothing climbs past 875 m
    CHECK(push_down(800) < 0);
    CHECK(fabsf(thrust(650) - 9.8f) < 1e-3f && thrust(875) == 0);
    CHECK(density(800) == 1 && fabsf(density(1900) - 1 / 12.0f) < 1e-5f && density(2000) == 0);
    CHECK(camera_ok(5000) && !camera_ok(15000));
    CHECK(in_world({100, 200, 5000, 0}) && !in_world({100, 200, 15000, 0}));
    CHECK(parks(6000) && parks(-4000) && !parks(6000, false));
    CHECK(deletes(8000, true) && deletes(8000, false) && !deletes(1000, true));
    CHECK(flies({100, 200, 2500, 0}) && !flies({100, 200, 3000, 0}) && !flies({100, 200, 3000, 0}, false));
    CHECK(at<float>(WORLD_TOP) == 10800);
    CHECK(!memcmp(game + CODE, code.data(), CODE_SIZE));
    CHECK(hooks_in_place() == 0);
}

void check_raised_game()
{
    CHECK(hooks_in_place() == 7);
    CHECK(ceiling() == 4825);
    for (const float z : {-50.0f, 0.0f, 700.0f, 900.0f, 1900.0f, 2700.0f, 4824.0f}) {
        CHECK(height(z) == -1);
        CHECK(push_down(z) == 0);
        CHECK(density(z) == 1);
        CHECK(fabsf(thrust(z) - 9.8f) < 1e-3f);
    }
    CHECK(thrust(4950) > 0 && thrust(4950) < 9 && thrust(5000) == 0);
    CHECK(density(4925) == 1 && density(6125) == 0);
    CHECK(fade(4824) == 1 + 1 / 175.0f);
    CHECK(fabsf(fade(4912.5f) - 0.5f) < 1e-3f && fade(5000) == 0);
    CHECK(camera_ok(5000) && camera_ok(15000) && camera_ok(26000) && !camera_ok(100001));
    CHECK(in_world({100, 200, 15000, 0}) && !in_world({100, 200, -7000, 0}) && !in_world({140000, 200, 15000, 0}));
    CHECK(!in_world({262144, 262144, 21600, 262144})); // how the game writes "no position"
    CHECK(!parks(5401) && !parks(5399) && !parks(20500));
    CHECK(parks(-4000) && parks(150000) && !parks(6000, false));
    CHECK(!deletes(8000, true) && deletes(8000, false) && !deletes(1000, true) && deletes(2700, false));
    for (const float z : {-1600.0f, 0.0f, 700.0f, 2500.0f, 2701.0f, 3000.0f, 5000.0f, 26000.0f})
        CHECK(flies({100, 200, z, 0}) && flies({100, 200, z, 0}, false));
    for (const float z : {-1800.0f, 100001.0f, INFINITY, NAN})
        CHECK(!flies({100, 200, z, 0}) && !flies({100, 200, z, 0}, false));
    CHECK(!flies({9100, 200, 3000, 0}) && !flies({100, -9100, 3000, 0}));
}

void check_plugin(const fs::path& plugin_file)
{
    code.assign(game + CODE, game + CODE + CODE_SIZE);

    // VISE may run a copy under another name from a folder of its own. The settings are beside the original.
    const fs::path folder = fs::absolute(plugin_file).parent_path() / L"test";
    const fs::path settings = folder / L"no-flying-altitude-restrictions.ini";
    const fs::path original = folder / L"no-flying-altitude-restrictions.asi";
    const fs::path copy = folder / L".vise-hot" / L"no-flying-altitude-restrictions.1.4242.asi";
    fs::create_directories(copy.parent_path());
    for (const fs::path& to : {original, copy})
        fs::copy_file(plugin_file, to, fs::copy_options::overwrite_existing);
    fs::remove(settings);
    const auto write_settings = [&](const char* text) { std::ofstream(settings, std::ios::trunc) << text; };

    check_untouched_game();
    for (const bool vise_first : {true, false}) {
        if (vise_first) // the plugin may start before the box of the world is made
            memset(game + WORLD_TOP - 24, 0, 48);
        Plugin plugin(vise_first ? copy : original);
        CHECK(plugin.status == VISE_OK);
        CHECK(last_line == "[no-flying-altitude-restrictions] on: planes and helicopters climb to 5000 m");
        CHECK(plugin.info.size == sizeof plugin.info && plugin.info.abi_major == 1 && plugin.info.abi_minor == 6);
        CHECK(std::string(plugin.info.name.data, plugin.info.name.len) == "No Flying Altitude Restrictions");
        check_raised_game();
        plugin.stop(vise_first);
        check_untouched_game();
    }

    const struct { const char* text; float ceiling; } wanted[] = {
        {"", 4825}, {"[altitude]\nEnabled=1\nMaxAltitude=5000.0\n", 4825}, {"[altitude]\nMaxAltitude=3000\n", 2825},
        {"[altitude]\nMaxAltitude=1200.5 ; metres\n", 1025.5f}, {"[altitude]\nMaxAltitude=875\n", 700},
        {"[altitude]\nMaxAltitude=0\n", 700}, {"[altitude]\nMaxAltitude=-1e30\n", 700}, {"[altitude]\nMaxAltitude=20000\n", 4825},
        {"[altitude]\nMaxAltitude=nan\n", 4825}, {"[altitude]\nMaxAltitude=inf\n", 4825}, {"[altitude]\nMaxAltitude=high\n", 4825}};
    for (const auto& [text, expected] : wanted) {
        write_settings(text);
        Plugin plugin(copy);
        CHECK(plugin.status == VISE_OK);
        CHECK(ceiling() == expected);
        CHECK(fade(expected + 175) == 0 && fade(expected - 1) > 1);
        plugin.stop(true);
    }
    check_untouched_game();

    write_settings("[altitude]\nEnabled=0\n");
    {
        Plugin plugin(copy);
        CHECK(plugin.status == VISE_OK);
        check_untouched_game();
        plugin.stop(true);
    }
    fs::remove(settings);

    const auto refuses = [&](vise_status_t why) {
        Plugin plugin(copy);
        CHECK(plugin.status == why);
        CHECK(hooks_in_place() == 0 && at<float>(WORLD_TOP) == 10800);
        printf("refused as it should: %s\n", last_line.c_str());
    };
    said_timestamp = 0x12345678; // another build
    refuses(VISE_ERR_NOT_SUPPORTED);
    said_timestamp = timestamp;
    const uint32_t size = std::exchange(said_size, 0xB06C000); // less than this build
    refuses(VISE_ERR_NOT_SUPPORTED);
    said_size = size;

    game[0x274FF80 + 20] ^= 1; // a function that is not what it was
    refuses(VISE_ERR_NOT_FOUND);
    game[0x274FF80 + 20] ^= 1;

    memcpy(game + 0x2000, game + 0x4D50B0, 64); // two that look alike
    refuses(VISE_ERR_NOT_FOUND);
    memcpy(game + 0x2000, code.data() + 0x2000 - CODE, 64);

    hooks_left = 6; // the seventh is taken by another plugin
    refuses(VISE_ERR_ALREADY_REGISTERED);
    hooks_left = INT_MAX;
    check_untouched_game();

    busy = 3; // a thread is in the way for a moment
    {
        Plugin plugin(copy);
        CHECK(plugin.status == VISE_OK && busy == 0);
        check_raised_game();
        plugin.stop(true);
    }

    host.size = offsetof(vise_host_api_v1, register_hook); // a VISE without hooks
    CHECK(Plugin(copy).status == VISE_ERR_ABI_MISMATCH);
    check_untouched_game();
    host.size = offsetof(vise_host_api_v1, read_log);
}

} // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3)
        return printf("offline_test.exe <game_scarlett_master.exe> <no-flying-altitude-restrictions.asi>\n"), 2;
    map_game(argv[1]);

    // What the functions under test ask the rest of the game, which does not run here.
    put(0x1FFB5C0, {0x31, 0xC0, 0xC3});                         // is there a ceiling of its own at this place: no
    returns(0x4EB3750, ped);                                    // who drives
    put(0x4E238F0, {0xB0, 0x01, 0xC3});                         // is that the player: yes
    put(0x55DB8CC, {0xC7, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xC3}); // begin and end of making something on its first use
    put(0x55DB934, {0xC7, 0x01, 0x00, 0x00, 0x00, 0x80, 0xC3});
    returns(0x4DD0BD0, vehicle);
    returns(0x4F855E0, traffic_part);
    counts(0x550F720, &complaints);
    counts(0x14B2D80, &parked);
    counts(0x9EA760, &deleted);
    counts(0x2E5B80, &missiles_ended);      // puts off to the main thread what happens to a missile that ends
    counts(0x3B02740, &missiles_flying);    // the last step for one that goes on
    put(0x4DD12A0, {0x31, 0xC0, 0xC3});     // does it move: no
    for (const uint32_t step : {0x3B02370, 0x2077460, 0x2077540, 0x1BC9830, 0x17F6920, 0xA0C400, 0x1BCB470, 0x6BBFE0, 0x171F840, 0x3B01400})
        put(step, {0xC3});                  // the steps in between, which need a whole missile
    // The boxes a missile has to stay in, as the game sets them when it starts and when it loads the map. The map's size is made up.
    at<Vec>(0xA9D6080) = {-32768, -32768, -1700, -32768};
    at<Vec>(0xA9D6090) = {32768, 32768, 2700, 32768};
    at<Vec>(0x9E71460) = {-9000, -9000, -1700, 0};
    at<Vec>(0x9E71470) = {9000, 9000, 2600, 0};
    vehicle[0x30] = 2; // a vehicle
    vehicle[0xFA] = 1; // a plane
    traffic_part[0x1E0] = 0x1F;
    at<int>(0xA4A9A5C) = 1; // aircraft of the air traffic
    *reinterpret_cast<int*>(thread_block + 4) = INT_MIN;

    host.size = offsetof(vise_host_api_v1, read_log); // the oldest VISE with hooks
    host.abi_major = 1;
    host.abi_minor = 6;
    host.log = write_log;
    host.target_image = target_image;
    host.register_hook = register_hook;
    host.unregister_hook = unregister_hook;
    said_timestamp = timestamp;
    said_size = image_size;
    hooks_left = INT_MAX;

    puts("the game as it is in its file:");
    check_plugin(argv[2]);
    puts("the same, with sections that a launcher added at its end:");
    said_size += 0x6000;
    check_plugin(argv[2]);
    said_size = image_size;
    load_as_a_dll();
    check_plugin(argv[2]);
    puts("the same, with the read of the block's place taken out as well:");
    put(0x52DBAB4, {0x31, 0xC9, 0x0F, 0x1F, 0x40, 0x00}); // xor ecx, ecx; nop
    check_plugin(argv[2]);

    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
