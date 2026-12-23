// Loads the built .asi with a fake host and a fake game image that has the real layout, and plays some ticks.
// argv: the .asi to ship, the shipped ini. The .asi is copied first, so the test never edits the shipped ini.
#include "../src/gunstats.hpp"

#include <vise.hpp>
#include <vise_natives.hpp>

#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

namespace N = vise::natives;
using namespace gunstats;

int failures = 0;
int checks = 0;
void check(bool ok, const char* what)
{
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

// Guns are found by name, so the tests do not depend on the order of the table.
constexpr std::size_t find_gun(std::string_view name)
{
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        if (std::string_view(kGuns[i].name) == name)
            return i;
    return kGuns.size();
}
constexpr std::size_t kKz59 = find_gun("Kozlov KZ-59");
constexpr std::size_t kFra = find_gun("AdB FRA");
constexpr std::size_t kDuke556 = find_gun("Duke 556");
constexpr std::size_t kM306 = find_gun("Hillinger M306");
constexpr std::size_t kPistol = find_gun("Klose K17");
constexpr std::size_t kShotgun = find_gun("Girardi Super400");
constexpr std::size_t kSniper = find_gun("Fairview FF-SR");
static_assert(kKz59 < kGuns.size() && kFra < kGuns.size() && kDuke556 < kGuns.size() && kM306 < kGuns.size() &&
              kPistol < kGuns.size() && kShotgun < kGuns.size() && kSniper < kGuns.size());
constexpr std::size_t kKvga = find_gun("Kozlov KVGA-12"), kAz = find_gun("Girardi AZ1200");
constexpr std::size_t kDsg = find_gun("Deever Tech DSG"), kHeathen = find_gun("Hillinger Heathen");
static_assert(kKvga < kGuns.size() && kAz < kGuns.size() && kDsg < kGuns.size() && kHeathen < kGuns.size());
constexpr std::uint32_t kAlt4Off = kFields[kAlt4].offset;

vise_tick_fn tick_fn = nullptr;
std::string logs;
int log_lines = 0;
bool player_ready = true;
int images_asked = 0;
vise_status_t image_status = VISE_OK;
vise_target_image_info_v1 image_info{};
vise_host_api_v1 host{};

// ---------------------------------------------------------------- fake game

constexpr std::size_t kSlot = 0x1000;       // each object gets its own page, so one can be protected alone
constexpr std::size_t kBlocks = 48;         // a slot for every gun's block, then some spare ones
constexpr std::size_t kHeapSlots = 128;
std::uint8_t* image = nullptr;
std::uint8_t* heap = nullptr;

void commit(std::uint64_t rva) { ::VirtualAlloc(image + rva, 64, MEM_COMMIT, PAGE_READWRITE); }
template <typename T> void put(void* at, std::size_t off, T v) { std::memcpy(static_cast<std::uint8_t*>(at) + off, &v, sizeof(v)); }
std::uint8_t* manager() { return heap + kSlot; }
std::uint8_t* list() { return heap + 2 * kSlot; }
std::uint8_t* spec(std::size_t i) { return heap + (3 + i) * kSlot; }
std::uint8_t* info(std::size_t i) { return spec(i) + 0x400; }
std::uint8_t* data(std::size_t i) { return spec(i) + 0x800; }
std::uint8_t* block(std::size_t i) { return heap + (3 + kBlocks + i) * kSlot; }
std::uint8_t* spare(std::size_t i) { return block(kGuns.size() + i); } // blocks that no gun uses
float f32(const std::uint8_t* b, std::size_t off) { float x = 0; std::memcpy(&x, b + off, 4); return x; }
float spread(std::size_t i) { return f32(block(i), kSpread); }
float alt3(std::size_t i) { return f32(block(i), kAlt3Off); }
float alt4(std::size_t i) { return f32(block(i), kAlt4Off); }
float aim(std::size_t i) { return f32(block(i), kAimError); }
float pellets(std::size_t i) { return f32(data(i), kBatchSpread); }
std::uint32_t burst(std::size_t i) { std::uint32_t x = 0; std::memcpy(&x, data(i) + kBurstCount, 4); return x; }
float pause(std::size_t i) { return f32(data(i), kBurstPause); }
// Every gun but the named ones has its stock burst count and pause in the weapon data.
bool bursts_stock(std::initializer_list<std::size_t> except = {})
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && (burst(i) != kGuns[i].burst || pause(i) != kGuns[i].pause))
            return false;
    }
    return true;
}
// Every gun but the named ones has its stock pellet spread in the weapon data.
bool pellets_stock(std::initializer_list<std::size_t> except = {})
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && pellets(i) != kGuns[i].batch)
            return false;
    }
    return true;
}

// The values read from the live game (2026-12-19): runGunMin -1, recoilErr 0, the rest 1, spread, alt3, alt4 and aim
// error per gun.
void build_block_at(std::uint8_t* b, std::size_t gun)
{
    put(b, 0, reinterpret_cast<std::uint64_t>(image) + kAccuracyVtable);
    put(b, kHash, static_cast<std::uint32_t>(0xACC00000u + gun));
    for (const Field& f : kFields)
        put(b, f.offset, 1.0f);
    put(b, kFields[4].offset, -1.0f); // runGunMin
    put(b, kFields[7].offset, 0.0f);  // recoilErr
    put(b, kAlt4Off, kGuns[gun].alt4);
    put(b, kSpread, kGuns[gun].spread);
    put(b, kAlt3Off, kGuns[gun].alt3);
    put(b, kAimError, kGuns[gun].aim);
}
void build_block(std::size_t slot, std::size_t gun) { build_block_at(block(slot), gun); }
// A KZ-59 block that starts 0x30 bytes before the end of spare(0)'s page: spread is on that page, alt3 on the next one.
std::uint8_t* straddle() { return spare(0) + kSlot - 0x30; }
// Spread and alt3 are on the page of spare(2), the aim error is on the next one (spare(3)).
std::uint8_t* straddle2() { return spare(2) + kSlot - 0x48; }

void build_game()
{
    if (!image) {
        image = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, kImageSize, MEM_RESERVE, PAGE_READWRITE));
        heap = static_cast<std::uint8_t*>(::VirtualAlloc(nullptr, kHeapSlots * kSlot, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    }
    DWORD old = 0;
    ::VirtualAlloc(heap, kHeapSlots * kSlot, MEM_COMMIT, PAGE_READWRITE);
    ::VirtualProtect(heap, kHeapSlots * kSlot, PAGE_READWRITE, &old);
    std::memset(heap, 0, kHeapSlots * kSlot);
    commit(0);
    image_status = VISE_OK;
    image_info = {};
    image_info.size = sizeof(image_info);
    image_info.coff_timestamp = kTimestamp;
    image_info.base_address = reinterpret_cast<std::uint64_t>(image);
    image_info.image_size = kImageSize;
    put(image, 0, static_cast<std::uint16_t>(0x5A4D));
    put(image, 0x3C, 0x78u);
    put(image, 0x78, 0x4550u);
    put(image, 0x78 + 8, kTimestamp);
    put(image, 0x78 + 24 + 56, kImageSize);
    for (const Code& c : kCode) {
        commit(c.rva);
        std::memcpy(image + c.rva, c.bytes.data(), c.bytes.size());
    }
    commit(kSpecManager);
    commit(kHeapBase);
    put(image, kSpecManager, manager());
    put(image, kHeapBase, heap);
    put(manager(), kManagerCount, static_cast<std::uint32_t>(kGuns.size() + 2));
    put(manager(), kManagerList, list());
    // list: an empty entry, the guns, then a second entry of the KZ-59 itself
    for (std::size_t i = 0; i < kGuns.size() + 1; ++i) {
        const std::size_t gun = i < kGuns.size() ? i : kKz59;
        put(list(), 4 * (i + 1), static_cast<std::uint32_t>(spec(i) - heap));
        put(spec(i), kHash, i < kGuns.size() ? kGuns[i].hash : 0x12345678u);
        put(spec(i), kSpecInfo, info(gun));
    }
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        put(info(i), kInfoData, data(i));
        put(info(i), kInfoAccuracy, block(i));
        put(info(i), kInfoAccuracy2, block(i));
        put(data(i), kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + i));
        put(data(i), kBatchSpread, kGuns[i].batch);
        put(data(i), kBurstCount, kGuns[i].burst);
        put(data(i), kBurstPause, kGuns[i].pause);
        build_block(i, i);
    }
}

// ---------------------------------------------------------------- fake host

void VISE_CALL host_log(void*, vise_log_level_t, vise_str_view_t m)
{
    ++log_lines;
    logs.append(m.data, m.len).append("\n");
    std::printf("     log: %.*s\n", static_cast<int>(m.len), m.data);
}
vise_status_t VISE_CALL host_tick(void*, vise_tick_fn fn, void*, vise_handle_t* out)
{
    tick_fn = fn;
    std::memset(out, 1, sizeof(*out));
    return VISE_OK;
}
vise_status_t VISE_CALL host_untick(void*, vise_handle_t)
{
    tick_fn = nullptr;
    return VISE_OK;
}
vise_status_t VISE_CALL host_cap(void*, vise_str_view_t, std::int32_t* present)
{
    *present = 1;
    return VISE_OK;
}
vise_status_t VISE_CALL host_native(void*, std::uint64_t hash, vise_native_ctx_v1* c)
{
    c->return_count = 2;
    c->returns[0] = c->returns[1] = player_ready ? 1 : 0;
    if (hash != N::PLAYER::GET_PLAYER_PED && hash != N::PLAYER::PLAYER_PED_ID)
        check(false, "unexpected native called");
    return VISE_OK;
}

vise_status_t VISE_CALL host_image(void*, vise_target_image_info_v1* out)
{
    ++images_asked;
    if (!out || out->size < sizeof(*out)) {
        check(false, "target_image is called with its size set");
        return VISE_ERR_INVALID_ARG;
    }
    if (image_status == VISE_OK)
        *out = image_info;
    return image_status;
}

void run(int ticks)
{
    for (int i = 0; i < ticks; ++i)
        tick_fn(nullptr, 0.016);
}
bool logged(const char* text) { return logs.find(text) != std::string::npos; }
bool logged(const std::string& text) { return logged(text.c_str()); }
int count(const char* text)
{
    int n = 0;
    for (auto at = logs.find(text); at != std::string::npos; at = logs.find(text, at + 1))
        ++n;
    return n;
}
// Every byte of the gun's block is as the fake game built it.
bool identical(std::size_t i)
{
    std::array<std::uint8_t, kAccuracySize> ref{};
    build_block_at(ref.data(), i);
    return std::memcmp(block(i), ref.data(), kAccuracySize) == 0;
}
// The three floats are about these values (the alt3 scaling is computed in float), and every other byte is as built.
bool matches(std::size_t i, float s, float a3, float am)
{
    if (!same(spread(i), s) || !same(alt3(i), a3) || !same(aim(i), am))
        return false;
    std::array<std::uint8_t, kAccuracySize> ref{};
    build_block_at(ref.data(), i);
    put(ref.data(), kSpread, spread(i));
    put(ref.data(), kAlt3Off, alt3(i));
    put(ref.data(), kAimError, aim(i));
    return std::memcmp(block(i), ref.data(), kAccuracySize) == 0;
}
// Every gun but the KZ-59 (or the ones named) must always be byte-identical to what the game had.
bool others_stock(std::initializer_list<std::size_t> except = {kKz59})
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && !identical(i))
            return false;
    }
    return true;
}
// A second gun uses the same accuracy block as another one (and says so in the data, so it passes the checks).
void alias(std::size_t gun, std::size_t as)
{
    put(info(gun), kInfoAccuracy, block(as));
    put(info(gun), kInfoAccuracy2, block(as));
    put(data(gun), kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + as));
}
// Four rifles: KZ-59 spread, AdB FRA aim error, Duke 556 spread, M306 aim error.
const char* const kFour = "[spread]\nKozlov KZ-59 = 0.5\nDuke 556 = 1.0\n[aim_error]\nAdB FRA = 0.1\nHillinger M306 = 0.03\n";
// One rifle, both values.
const char* const kOne = "[spread]\nKozlov KZ-59 = 0.5\n[aim_error]\nKozlov KZ-59 = 0.04\n";

std::string asi, shipped;

void write_ini(const std::string& text)
{
    std::string path = asi;
    path.replace(path.find_last_of('.'), std::string::npos, ".ini");
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

template <typename Body>
void with_plugin(const char* title, const std::string& ini, Body body, bool has_image = true)
{
    std::printf("-- %s\n", title);
    logs.clear();
    log_lines = 0;
    player_ready = true;
    images_asked = 0;
    write_ini(ini);
    host = {};
    host.size = sizeof(host);
    host.abi_major = VISE_ABI_MAJOR;
    host.abi_minor = VISE_ABI_MINOR;
    host.log = host_log;
    host.register_tick = host_tick;
    host.unregister_tick = host_untick;
    host.query_capability = host_cap;
    host.invoke_native = host_native;
    host.target_image = has_image ? host_image : nullptr;
    vise_plugin_info_v1 pi{};
    pi.size = sizeof(pi);
    const HMODULE dll = ::LoadLibraryA(asi.c_str());
    if (!dll)
        return check(false, "plugin loads");
    const auto init = reinterpret_cast<vise_status_t(VISE_CALL*)(const vise_host_api_v1*, vise_plugin_info_v1*)>(
        ::GetProcAddress(dll, "vise_plugin_init"));
    const auto stop = reinterpret_cast<void(VISE_CALL*)(const vise_host_api_v1*)>(
        ::GetProcAddress(dll, "vise_plugin_shutdown"));
    check(init && stop && ::GetProcAddress(dll, "gunstats_test_base") == nullptr, "entry points, no test hook");
    if (init && stop && init(&host, &pi) == VISE_OK && tick_fn) {
        body();
        stop(&host);
        check(tick_fn == nullptr, "shutdown unregisters the tick");
    } else {
        check(false, "init registers a tick");
    }
    ::FreeLibrary(dll);
}

int access_violations = 0;
LONG CALLBACK count_faults(EXCEPTION_POINTERS* e)
{
    access_violations += e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ? 1 : 0;
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3)
        return 2;
    ::AddVectoredExceptionHandler(1, count_faults);
    {
        std::ifstream in(argv[2], std::ios::binary);
        shipped.assign(std::istreambuf_iterator<char>(in), {});
    }
    build_game();
    std::array<char, MAX_PATH> dir{};
    ::GetTempPathA(static_cast<DWORD>(dir.size()), dir.data());
    asi = std::string(dir.data()) + "vise-gunstats-smoke-" + std::to_string(::GetCurrentProcessId()) + ".asi";
    if (!::CopyFileA(argv[1], asi.c_str(), FALSE))
        return 2;
    check(image != reinterpret_cast<std::uint8_t*>(::GetModuleHandleW(nullptr)), "the fake game is not the main module");

    // The shipped ini: all 40 guns get its values, nothing else in their blocks changes, unload puts everything back.
    {
        const Config ini = parse_ini(shipped);
        check(!shipped.empty() && ini.bad_lines == 0 && target_count(ini) == static_cast<int>(kGuns.size()) &&
                  batch_target_count(ini) == 7 && burst_target_count(ini) == 1 && ini.burst[kDsg] == 2,
              "the shipped ini is understood and names all 40 guns, 7 pellet spreads and 1 burst setting");
        with_plugin("the shipped ini", shipped, [&ini] {
            check(logged("gunstats: loaded, on, 40 gun(s) set to change, 7 pellet spread(s) set to change, 1 burst setting(s) set to change, "
                         "ini read, 0 line(s) not understood\n"),
                  "the startup line counts 40 guns, 7 pellet spreads and 1 burst setting");
            run(3000);
            bool values = true, bytes = true, alt4_kept = true;
            for (std::size_t i = 0; i < kGuns.size(); ++i) {
                const Triple w = wanted(ini, i);
                values = values && ini.spread[i] && ini.aim[i] && same(spread(i), *ini.spread[i]) &&
                         same(aim(i), *ini.aim[i]) && same(alt3(i), w[1]);
                bytes = bytes && matches(i, w[0], w[1], w[2]);
                alt4_kept = alt4_kept && alt4(i) == kGuns[i].alt4;
            }
            check(values, "all 40 guns hold the values of the ini");
            check(bytes, "every other byte of each accuracy block is unchanged");
            check(alt4_kept && alt3(kShotgun) == -1.0f && alt4(kSniper) == 0.01f,
                  "alt4 is never written, alt3 of a shotgun stays -1");
            check(count("spread restored") == 0 && !logged("has alt4"), "no restore line yet, no alt4 complaint");
            bool pellet_values = true, pellet_lines = true;
            for (std::size_t i = 0; i < kGuns.size(); ++i) {
                pellet_values = pellet_values && (ini.batch[i] ? pellets(i) == *ini.batch[i] : pellets(i) == kGuns[i].batch);
                pellet_lines = pellet_lines &&
                               (!ini.batch[i] || logged(std::string("gunstats: ") + kGuns[i].name + " pellet spread "));
            }
            check(pellet_values && pellet_lines && count("pellet spread ") == 7 && !logged("pellet spread is"),
                  "the 7 shotguns hold the pellet values of the ini, nothing else changed, 7 write lines");
            check(logged("gunstats: Kozlov KVGA-12 pellet spread 0.050 -> 0.018, read back 0.018\n") &&
                      logged("aimError 0.050 batch 0.050\n") && logged("gunstats: Klose K17: block ") &&
                      !logged("aimError 0.050 batch 0.000"),
                  "the pellet line and the batch part of the gun line");
            check(bursts_stock({kDsg}) && burst(kDsg) == 2 && pause(kDsg) == 0.0f && count("burst 3 -> 2") == 1 &&
                      logged("gunstats: Deever Tech DSG burst 3 -> 2, pause 0.300 -> 0.000, read back 2 / 0.000\n") &&
                      logged("recoilRec 1.000 aimError 0.200 burst 3 pause 0.300\n"),
                  "the DSG holds 2 rounds and no pause, the Heathen and all others are stock, one write line");
            bool lines = true;
            for (std::size_t i = 0; i < kGuns.size(); ++i)
                lines = lines && logged(std::string("gunstats: ") + kGuns[i].name + ": block ") &&
                        logged(std::string("gunstats: ") + kGuns[i].name + " spread ");
            check(lines, "every gun is logged and has its write line");
            const int before = log_lines;
            run(3000);
            check(log_lines == before, "no log spam, values stay");
        });
        bool back = true;
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            back = back && identical(i);
        check(back && count("spread restored to") == static_cast<int>(kGuns.size()) + 7 &&
                  count("pellet spread restored to") == 7 && pellets_stock(),
              "unload restores all 40 guns byte-identically, and the 7 pellet spreads");
        check(bursts_stock() && logged("gunstats: Deever Tech DSG burst restored to 3, pause 0.300\n"),
              "unload restores the burst");
    }
    build_game();
    with_plugin("host without target_image, then with it", kOne, [] {
        run(1000);
        check(same(spread(kKz59), 2.5f) && log_lines == 1, "waits quietly at first");
        run(300 * 20);
        check(same(spread(kKz59), 2.5f) && log_lines == 2 && logged("not reported the game's address"), "says so once");
        host.target_image = host_image;
        run(600);
        check(same(spread(kKz59), 0.5f) && others_stock(), "works once the host has it");
    }, false);
    build_game();
    image_status = VISE_ERR_UNAVAILABLE;
    with_plugin("target_image fails, gives address 0, then works", kOne, [] {
        check(images_asked == 0, "not asked at load");
        run(3000);
        check(same(spread(kKz59), 2.5f) && images_asked >= 9 && images_asked <= 11, "asks at the slow interval only");
        image_status = VISE_OK;
        image_info.base_address = 0;
        run(600);
        check(same(spread(kKz59), 2.5f) && !logged("not the game build"), "address 0 also means not yet");
        image_info.base_address = reinterpret_cast<std::uint64_t>(image);
        run(600);
        check(same(spread(kKz59), 0.5f), "works once the host has it");
        const int asked = images_asked;
        run(3000);
        check(images_asked == asked, "not asked again afterwards");
    });
    const auto wrong = [](const char* title) {
        with_plugin(title, kOne, [] {
            run(3000);
            check(logged("not the game build") && log_lines == 2 && same(spread(kKz59), 2.5f), "stops, says so once");
        });
    };
    build_game();
    image_info.coff_timestamp ^= 1;
    wrong("host reports another timestamp");
    check(images_asked == 1, "asked once, then off");
    build_game();
    image_info.image_size += 0x1000;
    wrong("host reports another image size");
    build_game();
    put(image, 0x78 + 8, kTimestamp ^ 1u);
    wrong("the header in memory has another timestamp");
    build_game();
    image_info.base_address = reinterpret_cast<std::uint64_t>(::GetModuleHandleW(nullptr));
    wrong("host reports the main module (the 0.1.0 mistake)");
    build_game();
    image_info.base_address = 0xDEAD0000u;
    wrong("host reports an address with nothing there");

    build_game();
    with_plugin("correct data", kOne, [] {
        player_ready = false;
        run(50);
        check(log_lines == 1 && same(spread(kKz59), 2.5f), "nothing happens before there is a player");
        player_ready = true;
        run(10);
        check(same(spread(kKz59), 0.5f) && same(alt3(kKz59), 0.45f) && same(aim(kKz59), 0.04f),
              "KZ-59 spread 2.5 -> 0.5, alt3 2.25 -> 0.45, aim error 0.2 -> 0.04");
        check(matches(kKz59, 0.5f, 0.45f, 0.04f), "nothing else in its block changed");
        check(logged("gunstats: Kozlov KZ-59 spread 2.500 -> 0.500, read back 0.500; alt3 2.250 -> 0.450, read back "
                     "0.450; aimError 0.200 -> 0.040, read back 0.040\n"),
              "the success line has the agreed form");
        check(logged("gunstats: loaded, on, 1 gun(s) set to change, 0 pellet spread(s) set to change, 0 burst setting(s) set to change, ini read, 0 "
                     "line(s) not understood\n"),
              "the startup line");
        check(!logged("has alt4") && !logged("alt values"), "no warning when alt4 is as expected");
        check(others_stock(), "the other 39 guns are byte-identical");
        bool all_logged = true;
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            all_logged = all_logged && logged(std::string("gunstats: ") + kGuns[i].name + ": block ");
        check(all_logged, "all guns are logged");
        check(!logged("block is used by"), "its second entry is not 'another gun'");
        const int before = log_lines;
        run(3000);
        check(log_lines == before && same(spread(kKz59), 0.5f) && same(alt3(kKz59), 0.45f), "no log spam, values stay");
    });
    check(identical(kKz59) && logged("spread restored to 2.500, alt3 restored to 2.250, aimError restored to 0.200"),
          "unload puts all three stock values back");
    check(others_stock(), "unload leaves the other guns alone");

    build_game();
    with_plugin("the game reloads the data into a new block", kOne, [] {
        run(10);
        build_block_at(spare(0), kKz59);
        put(info(kKz59), kInfoAccuracy, spare(0));
        run(600);
        check(same(f32(spare(0), kSpread), 0.5f) && same(f32(spare(0), kAlt3Off), 0.45f) &&
                  same(f32(spare(0), kAimError), 0.04f) && logged("had reloaded it"),
              "the new block is changed too, all three values");
        put(info(kKz59), kInfoAccuracy, block(kKz59));
        put(block(kKz59), kSpread, 2.5f);
        put(block(kKz59), kAlt3Off, 2.25f);
        put(block(kKz59), kAimError, 0.2f);
        put(info(kKz59), kInfoAccuracy, static_cast<std::uint64_t>(0));
    });
    check(identical(kKz59) && logged("nothing to restore"),
          "unload leaves a block it no longer owns alone");

    build_game();
    with_plugin("the game keeps putting stock back", kOne, [] {
        for (int i = 0; i < 30; ++i) {
            run(300);
            put(block(kKz59), kSpread, 2.5f);
            put(block(kKz59), kAlt3Off, 2.25f);
            put(block(kKz59), kAimError, 0.2f);
        }
        run(600);
        check(logged("giving up") && same(spread(kKz59), 2.5f) && same(alt3(kKz59), 2.25f), "gives up after the cap");
    });

    build_game();
    with_plugin("both values go back to stock in the same block", kOne, [] {
        run(10);
        check(matches(kKz59, 0.5f, 0.45f, 0.04f), "written first");
        put(block(kKz59), kSpread, 2.5f);
        put(block(kKz59), kAlt3Off, 2.25f);
        put(block(kKz59), kAimError, 0.2f);
        run(600);
        check(matches(kKz59, 0.5f, 0.45f, 0.04f) &&
                  logged("aimError 0.200 -> 0.040, read back 0.040 (the game had reloaded it)"),
              "all three are written again");
    });
    check(identical(kKz59), "unload restores all three after a rewrite");

    build_game();
    with_plugin("only the spread goes back to stock", kOne, [] {
        run(10);
        put(block(kKz59), kSpread, 2.5f);
        run(1000);
        check(logged("alt3 0.450, expected 2.250, nothing written") && same(spread(kKz59), 2.5f) && same(alt3(kKz59), 0.45f),
              "stops, writes nothing");
        const int before = log_lines;
        run(3000);
        check(log_lines == before && same(spread(kKz59), 2.5f) && same(alt3(kKz59), 0.45f), "stays stopped");
    });
    check(same(spread(kKz59), 2.5f) && same(alt3(kKz59), 0.45f) && same(aim(kKz59), 0.04f),
          "unload does not touch a half-reverted block");
    build_game();
    with_plugin("only alt3 goes back to stock", kOne, [] {
        run(10);
        put(block(kKz59), kAlt3Off, 2.25f);
        run(1000);
        check(logged("has spread 0.500, expected 2.500, nothing written") && same(spread(kKz59), 0.5f) && same(alt3(kKz59), 2.25f),
              "stops, writes nothing");
    });
    check(same(spread(kKz59), 0.5f) && same(alt3(kKz59), 2.25f) && same(aim(kKz59), 0.04f),
          "unload does not touch a half-reverted block");
    build_game();
    with_plugin("only the aim error goes back to stock", kOne, [] {
        run(10);
        put(block(kKz59), kAimError, 0.2f);
        run(1000);
        check(logged("has spread 0.500, expected 2.500, nothing written") && same(spread(kKz59), 0.5f) &&
                  same(alt3(kKz59), 0.45f) && same(aim(kKz59), 0.2f),
              "stops, writes nothing");
    });
    check(same(spread(kKz59), 0.5f) && same(alt3(kKz59), 0.45f) && same(aim(kKz59), 0.2f), "unload does not touch it");

    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        build_game();
        put(block(i), kSpread, 2.25f);
        with_plugin("one gun has another spread", kOne, [i] {
            run(1000);
            check(logged("has spread 2.250") && same(spread(kKz59), i == kKz59 ? 2.25f : 2.5f) && same(alt3(kKz59), 2.25f),
                  "no write");
        });
        check(same(spread(kKz59), i == kKz59 ? 2.25f : 2.5f) && same(alt3(kKz59), 2.25f), "unload writes nothing either");
    }
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        build_game();
        put(block(i), kAlt3Off, 1.0f);
        with_plugin("one gun has another alt3", kOne, [i] {
            run(1000);
            check(logged((std::string("gunstats: ") + kGuns[i].name + " has alt3 1.000, expected").c_str()) &&
                      same(spread(kKz59), 2.5f) &&
                      same(alt3(kKz59), i == kKz59 ? 1.0f : 2.25f),
                  "no write");
        });
        check(same(spread(kKz59), 2.5f) && same(alt3(kKz59), i == kKz59 ? 1.0f : 2.25f), "unload writes nothing either");
    }
    // A wrong alt4 on any gun (a sniper's -1, another gun's 0.01 or 0.5) stops everything: nothing written, alt4 never written.
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        for (const float v : {0.5f, kGuns[i].alt4 < 0.0f ? 0.01f : -1.0f}) {
            build_game();
            put(block(i), kAlt4Off, v);
            with_plugin("one gun has another alt4", kOne, [i, v] {
                run(1000);
                check(logged(std::string("gunstats: ") + kGuns[i].name + " has alt4 ") && logged("nothing written") &&
                          identical(kKz59) == (i != kKz59) && others_stock({i, kKz59}) &&
                          same(spread(i), kGuns[i].spread) && same(alt3(i), kGuns[i].alt3) && same(aim(i), kGuns[i].aim) &&
                          alt4(i) == v,
                      "no write on any gun, alt4 as it was");
            });
            check(alt4(i) == v && others_stock({i, kKz59}) && same(spread(kKz59), kGuns[kKz59].spread) &&
                      same(spread(i), kGuns[i].spread),
                  "unload writes nothing either");
        }
    }

    // The KZ-59 block straddles two pages and the second one (alt3) is read-only: nothing at all may be written.
    build_game();
    build_block_at(straddle(), kKz59);
    put(info(kKz59), kInfoAccuracy, straddle());
    put(info(kKz59), kInfoAccuracy2, straddle());
    DWORD prot = 0;
    check(::VirtualProtect(spare(1), kSlot, PAGE_READONLY, &prot) != 0, "second page set read-only for the test");
    with_plugin("second address not writable", kOne, [] {
        run(1000);
        MEMORY_BASIC_INFORMATION m{};
        ::VirtualQuery(spare(1), &m, sizeof(m));
        check(logged("not writable") && logged("protection 0x2,") && m.Protect == PAGE_READONLY, "refused, protection kept");
        check(f32(straddle(), kSpread) == 2.5f && f32(straddle(), kAlt3Off) == 2.25f &&
                  f32(straddle(), kAimError) == 0.2f,
              "nothing written at all");
    });
    check(f32(straddle(), kSpread) == 2.5f && f32(straddle(), kAlt3Off) == 2.25f && f32(straddle(), kAimError) == 0.2f,
          "unload writes nothing either");
    build_game();
    build_block_at(straddle(), kKz59);
    put(info(kKz59), kInfoAccuracy, straddle());
    put(info(kKz59), kInfoAccuracy2, straddle());
    with_plugin("a block over two pages, both writable", kOne, [] {
        run(1000);
        check(same(f32(straddle(), kSpread), 0.5f) && same(f32(straddle(), kAlt3Off), 0.45f) &&
                  same(f32(straddle(), kAimError), 0.04f),
              "written, both pages");
    });
    check(f32(straddle(), kSpread) == 2.5f && f32(straddle(), kAlt3Off) == 2.25f && f32(straddle(), kAimError) == 0.2f,
          "restored on both pages");

    build_game();
    put(list(), 4 * (kKz59 + 1), 0u);
    with_plugin("KZ-59 missing from the list, then loaded", kOne, [] {
        run(300 * 20);
        check(same(spread(kKz59), 2.5f) && logged("still not loaded") && log_lines == 2, "waits, says so once");
        put(list(), 4 * (kKz59 + 1), static_cast<std::uint32_t>(spec(kKz59) - heap));
        run(600);
        check(same(spread(kKz59), 0.5f), "works once it is there");
    });
    build_game();
    put(image, kSpecManager, static_cast<std::uint64_t>(0));
    with_plugin("no weapon list yet", kOne, [] {
        run(1000);
        check(same(spread(kKz59), 2.5f) && log_lines == 1, "waits quietly");
    });

    DWORD old = 0;
    build_game();
    ::VirtualProtect(block(kKz59), kSlot, PAGE_READONLY, &old);
    with_plugin("read-only page", kOne, [] {
        run(1000);
        MEMORY_BASIC_INFORMATION m{};
        ::VirtualQuery(block(kKz59), &m, sizeof(m));
        check(logged("not writable") && logged("protection 0x2,") && same(spread(kKz59), 2.5f) && m.Protect == PAGE_READONLY, "no write, protection kept");
    });
    for (const DWORD kind : {DWORD{PAGE_EXECUTE_READWRITE}, DWORD{PAGE_READWRITE | PAGE_NOCACHE},
                             DWORD{PAGE_READWRITE | PAGE_WRITECOMBINE}}) {
        build_game();
        check(::VirtualProtect(block(kKz59), kSlot, kind, &old) != 0, "page protection set for the test");
        MEMORY_BASIC_INFORMATION before{}; // Windows may report other cache bits than were asked for
        ::VirtualQuery(block(kKz59), &before, sizeof(before));
        std::printf("     asked for protection 0x%lX, Windows reports 0x%lX\n", kind, before.Protect);
        with_plugin("another writable protection", kOne, [&before] {
            run(1000);
            MEMORY_BASIC_INFORMATION m{};
            ::VirtualQuery(block(kKz59), &m, sizeof(m));
            check(same(spread(kKz59), 0.5f) && m.Protect == before.Protect, "written, protection kept");
        });
        check(same(spread(kKz59), 2.5f), "restored");
    }
    build_game();
    ::VirtualProtect(block(kKz59), kSlot, PAGE_READWRITE | PAGE_GUARD, &old);
    with_plugin("guard page", kOne, [] {
        run(1000);
        check(logged("not readable"), "refused");
    });
    build_game();
    ::VirtualProtect(block(kM306), kSlot, PAGE_NOACCESS, &old);
    with_plugin("unreadable page", kOne, [] {
        run(1000);
        check(logged("accuracy data is not readable") && same(spread(kKz59), 2.5f), "no crash, no write");
    });
    build_game();
    put(info(kKz59), kInfoAccuracy, static_cast<std::uint64_t>(0xDEAD0000u));
    with_plugin("garbage pointer", kOne, [] {
        run(1000);
        check(logged("not readable") && same(spread(kKz59), 2.5f), "no crash, no write");
    });
    build_game();
    put(block(kKz59), 0, static_cast<std::uint64_t>(1));
    with_plugin("block of another type", kOne, [] {
        run(1000);
        check(logged("not what was expected") && same(spread(kKz59), 2.5f), "no write");
    });
    build_game();
    put(manager(), kManagerCount, 0x7FFFFFFFu);
    with_plugin("absurd list size", kOne, [] {
        run(1000);
        check(logged("list is not readable") && same(spread(kKz59), 2.5f), "no write");
    });
    for (std::size_t k = 0; k < kCode.size(); ++k) {
        for (const std::size_t at : {std::size_t{0}, std::size_t{29}}) {
            build_game();
            image[kCode[k].rva + at] ^= 1;
            with_plugin("game code differs", kOne, [] {
                run(1000);
                check(logged("not the game build") && identical(kKz59) && others_stock(), "no write");
            });
        }
    }
    build_game();
    image[kCode[2].rva + 12] ^= 0x80;
    with_plugin("the aim error getter differs", kFour, [] {
        run(1000);
        check(logged("not the game build") && identical(kKz59) && others_stock(), "no write on any gun");
    });

    const auto share = [] { // a gun outside the table uses the KZ-59's block
        build_game();
        const std::size_t extra = kGuns.size() + 1; // the first spec, info and data slot nobody uses
        put(list(), 4 * (kGuns.size() + 2), static_cast<std::uint32_t>(spec(extra) - heap));
        put(manager(), kManagerCount, static_cast<std::uint32_t>(kGuns.size() + 3));
        put(spec(extra), kHash, 0xCAFE0001u);
        put(spec(extra), kSpecInfo, info(extra));
        put(info(extra), kInfoData, data(extra));
        put(info(extra), kInfoAccuracy2, block(kKz59));
    };
    share();
    with_plugin("another gun shares the block", kOne, [] {
        run(1000);
        check(logged("2 entries of this gun and 1 others (CAFE0001") && same(spread(kKz59), 2.5f),
              "no write, the other gun is named");
    });
    share();
    with_plugin("shared block, allowed in the ini", "allow_shared = 1\nKozlov KZ-59 = 0.7\n", [] {
        run(1000);
        check(matches(kKz59, 0.7f, 0.63f, 0.2f), "written, alt3 scaled the same way, aim error left alone");
    });

    // ---------------------------------------------------------------- sections, safety, several guns
    build_game();
    with_plugin("four rifles, both sections", kFour, [] {
        check(logged("gunstats: loaded, on, 4 gun(s) set to change, 0 pellet spread(s) set to change, 0 burst setting(s) set to change, ini read, 0 "
                     "line(s) not understood\n"),
              "the startup line counts the guns");
        run(10);
        check(matches(kKz59, 0.5f, 0.45f, 0.2f) && matches(kFra, 2.5f, 2.25f, 0.1f) &&
                  matches(kDuke556, 1.0f, 0.9f, 0.15f) && matches(kM306, 2.0f, 1.8f, 0.03f),
              "each rifle has exactly its own three floats changed");
        check(others_stock({kKz59, kFra, kDuke556, kM306}), "guns not named in the ini are byte-identical");
        check(logged("Duke 556 spread 2.500 -> 1.000, read back 1.000; alt3 2.250 -> 0.900, read back 0.900; aimError "
                     "0.150 -> 0.150, read back 0.150\n"),
              "the line of a gun whose aim error stays stock");
        check(count("spread restored") == 0 && !logged("has alt4"), "no restore line yet, no alt4 complaint");
        // the game reloads one gun only
        put(block(kDuke556), kSpread, 2.5f);
        put(block(kDuke556), kAlt3Off, 2.25f);
        run(600);
        check(matches(kDuke556, 1.0f, 0.9f, 0.15f) && matches(kKz59, 0.5f, 0.45f, 0.2f) &&
                  matches(kFra, 2.5f, 2.25f, 0.1f) && matches(kM306, 2.0f, 1.8f, 0.03f),
              "the reloaded gun is written again, the others stay");
        check(count("Duke 556 spread") == 2 && count("Kozlov KZ-59 spread") == 1 &&
                  count("Duke 556 spread 2.500 -> 1.000, read back 1.000; alt3 2.250 -> 0.900, read back 0.900; "
                        "aimError 0.150 -> 0.150, read back 0.150 (the game had reloaded it)") == 1,
              "only that gun is logged again");
    });
    check(others_stock({}) && count("spread restored to") == 4 && count("nothing to restore") == 0,
          "unload puts all three values back for each of the four guns");

    build_game();
    with_plugin("old ini without sections", "Kozlov KZ-59 = 0.5\n", [] {
        run(10);
        check(matches(kKz59, 0.5f, 0.45f, 0.2f) && others_stock(), "spread only, aim error stays stock");
    });
    build_game();
    with_plugin("stock in one section", "[spread]\nKozlov KZ-59 = stock\n[aim_error]\nKozlov KZ-59 = 0.04\n", [] {
        run(10);
        check(matches(kKz59, 2.5f, 2.25f, 0.04f) && others_stock() && !logged("has alt4"), "aim error only");
    });
    build_game();
    with_plugin("values are clamped", "[spread]\nKozlov KZ-59 = 99\nAdB FRA = 0.01\n[aim_error]\nKozlov KZ-59 = 0.001\nAdB FRA = 7\n",
                [] {
                    run(10);
                    check(matches(kKz59, 10.0f, 9.0f, 0.01f) && matches(kFra, 0.1f, 0.09f, 1.0f),
                          "spread 0.1..10, aim error 0.01..1");
                });
    build_game();
    with_plugin("a pistol is written like any gun, an unknown gun and an unknown section are bad lines",
                "[aim_error]\nNo Such Gun = 0.01\nKlose K17 = 0.01\nKozlov KZ-59 = 0.1\n"
                "[recoil]\nAdB FRA = 0.5\nDuke 556 = 0.5\n",
                [] {
                    check(logged("2 gun(s) set to change, 0 pellet spread(s) set to change, 0 burst setting(s) set to change, ini read, 3 line(s) not understood"),
                          "counted in the startup line");
                    run(10);
                    check(matches(kKz59, 2.5f, 2.25f, 0.1f) && matches(kPistol, 3.0f, 2.7f, 0.01f) &&
                              others_stock({kKz59, kPistol}),
                          "only the good lines are used, the pistol is written, the rest is byte-identical");
                });
    build_game();
    with_plugin("a shotgun and a sniper", "[spread]\nGirardi Super400 = 0.5\nFairview FF-SR = 0.3\n", [] {
        run(10);
        check(matches(kShotgun, 0.5f, -1.0f, kGuns[kShotgun].aim) && alt3(kShotgun) == -1.0f,
              "shotgun: spread changes, alt3 stays exactly -1");
        check(matches(kSniper, 0.3f, 0.27f, kGuns[kSniper].aim) && alt4(kSniper) == 0.01f,
              "sniper: alt3 scales, alt4 stays exactly 0.01");
        check(others_stock({kShotgun, kSniper}), "all other guns are byte-identical");
    });
    check(others_stock({}) && alt3(kShotgun) == -1.0f && alt4(kSniper) == 0.01f,
          "unload puts both back, alt3 and alt4 exactly as before");
    build_game();
    with_plugin("all values stock", "[spread]\nKozlov KZ-59 = stock\n[aim_error]\nKozlov KZ-59 = stock\n", [] {
        run(1000);
        check(others_stock({}) && logged(std::string(kGuns[kPistol].name) + ": block") && logged("no gun is set to change"),
              "guns logged once, nothing written");
        const int before = log_lines;
        run(3000);
        check(log_lines == before, "and it stops");
    });

    // an aim error that is not stock on any gun stops everything
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        build_game();
        put(block(i), kAimError, 0.33f);
        with_plugin("one gun has another aim error", kFour, [i] {
            run(1000);
            check(logged((std::string("gunstats: ") + kGuns[i].name + " has aimError 0.330, expected").c_str()) &&
                      logged("nothing written"),
                  "no write on any gun");
            check(others_stock({i}) && same(aim(i), 0.33f) && same(spread(i), kGuns[i].spread) && same(alt3(i), kGuns[i].alt3),
                  "every block is as it was");
        });
        check(others_stock({i}) && same(aim(i), 0.33f), "unload writes nothing either");
    }

    // one of the three places of the second rifle is not writable: the first one is not written either
    {
        DWORD was = 0;
        build_game();
        ::VirtualProtect(block(kFra), kSlot, PAGE_READONLY, &was);
        with_plugin("the whole block of the second rifle is read-only", kFour, [] {
            run(1000);
            check(logged("not writable") && identical(kKz59) && others_stock({}), "nothing written on any gun");
        });
        build_game();
        build_block_at(straddle2(), kFra);
        put(info(kFra), kInfoAccuracy, straddle2());
        put(info(kFra), kInfoAccuracy2, straddle2());
        check(::VirtualProtect(spare(3), kSlot, PAGE_READONLY, &was) != 0, "the page with the aim error set read-only");
        with_plugin("only the aim error of the second rifle is not writable", kFour, [] {
            run(1000);
            check(logged("AdB FRA data is not writable") && identical(kKz59) && f32(straddle2(), kSpread) == 2.5f &&
                      f32(straddle2(), kAlt3Off) == 2.25f && f32(straddle2(), kAimError) == 0.2f,
                  "nothing written on any gun");
        });
        build_game();
        build_block_at(straddle(), kFra);
        put(info(kFra), kInfoAccuracy, straddle());
        put(info(kFra), kInfoAccuracy2, straddle());
        check(::VirtualProtect(spare(0), kSlot, PAGE_READONLY, &was) != 0, "the page with the spread set read-only");
        with_plugin("only the spread of the second rifle is not writable", kFour, [] {
            run(1000);
            check(logged("AdB FRA data is not writable") && identical(kKz59) && f32(straddle(), kSpread) == 2.5f &&
                      f32(straddle(), kAlt3Off) == 2.25f && f32(straddle(), kAimError) == 0.2f,
                  "nothing written on any gun");
        });
        build_game();
    }

    // shared blocks
    for (const char* allow : {"", "allow_shared = 1\n"}) {
        const std::string ini = std::string(allow) + kFour;
        build_game();
        alias(kFra, kKz59); // two rifles on one block
        with_plugin("two targets on one block", ini, [] {
            run(1000);
            check(logged("Kozlov KZ-59 block is used by") && (logged("other guns share") || logged("use the same accuracy block")) &&
                      identical(kKz59) && others_stock({}),
                  "nothing written");
        });
        check(identical(kKz59) && others_stock({}), "unload writes nothing either");
        build_game();
        alias(kPistol, kKz59); // a pistol on a rifle's block (its stock values differ, so that stops it already)
        with_plugin("a pistol on a rifle's block", ini, [] {
            run(1000);
            check(identical(kKz59) && others_stock({}), "nothing written on any gun");
        });
        build_game();
        alias(kPistol, kM306); // a pistol on the block of another rifle
        with_plugin("a pistol on the last rifle's block", ini, [] {
            run(1000);
            check(identical(kKz59) && identical(kFra) && identical(kDuke556) && identical(kM306) && others_stock({}),
                  "nothing written on any gun");
        });
    }
    // ---------------------------------------------------------------- pellet spread (its own path)
    const std::string kPellets = "[pellet_spread]\nKozlov KVGA-12 = 0.0175\nGirardi Super400 = 0.028\n";
    const std::string kPelletsAndKz = std::string(kOne) + kPellets;
    build_game();
    with_plugin("pellet spread only", kPellets, [] {
        check(logged("gunstats: loaded, on, 0 gun(s) set to change, 2 pellet spread(s) set to change, 0 burst setting(s) set to change, ini read, 0 "
                     "line(s) not understood\n"),
              "the startup line counts the pellet spreads");
        run(10);
        check(pellets(kKvga) == 0.0175f && pellets(kShotgun) == 0.028f && pellets_stock({kKvga, kShotgun}),
              "the two shotguns are written, no other pellet value changed");
        check(others_stock({}), "no accuracy block was touched");
        check(logged("gunstats: Kozlov KVGA-12 pellet spread 0.050 -> 0.018, read back 0.018\n") &&
                  logged("gunstats: Girardi Super400 pellet spread 0.080 -> 0.028, read back 0.028\n") &&
                  !logged("no gun is set to change"),
              "the pellet lines");
        const int before = log_lines;
        run(3000);
        check(log_lines == before && pellets(kKvga) == 0.0175f, "no log spam, values stay");
        put(data(kKvga), kBatchSpread, 0.05f); // the game reloads one of them
        run(600);
        check(pellets(kKvga) == 0.0175f && logged("Kozlov KVGA-12 pellet spread 0.050 -> 0.018, read back 0.018 (the game had reloaded it)"),
              "written again");
    });
    check(pellets_stock() && others_stock({}) && count("pellet spread restored to") == 2 &&
              logged("gunstats: Girardi Super400 pellet spread restored to 0.080"),
          "unload puts the stock pellet spread back");

    build_game();
    with_plugin("a gun without pellets in the pellet section", "[pellet_spread]\nKlose K17 = 0.02\nKozlov KVGA-12 = 0.0175\n", [] {
        check(logged("0 gun(s) set to change, 1 pellet spread(s) set to change, 0 burst setting(s) set to change, ini read, 1 line(s) not understood\n"),
              "the line of the pistol is not understood");
        run(10);
        check(pellets(kKvga) == 0.0175f && pellets_stock({kKvga}) && others_stock({}), "only the shotgun is written");
    });
    check(pellets_stock(), "restored");

    build_game();
    put(data(kKvga), kBatchSpread, 0.07f);
    with_plugin("a pellet value that is not stock", kPelletsAndKz, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.07f && pellets(kShotgun) == kGuns[kShotgun].batch,
              "accuracy is written, no pellet is");
        check(logged("gunstats: Kozlov KVGA-12 has pellet spread 0.070, expected 0.050, pellet spread not written\n"),
              "the pellets stop with a warning");
        const int before = log_lines;
        run(3000);
        check(log_lines == before && pellets(kShotgun) == kGuns[kShotgun].batch, "stays stopped");
    });
    check(same(spread(kKz59), 2.5f) && pellets(kKvga) == 0.07f && pellets_stock({kKvga}), "unload: accuracy back, pellets left alone");

    build_game();
    put(data(kKvga), kBatchSpread, 0.0f);
    with_plugin("pellet data not loaded yet (reads 0)", kPelletsAndKz, [] {
        run(300 * 5);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.0f && pellets(kShotgun) == kGuns[kShotgun].batch &&
                  !logged("pellet spread ") && !logged("gunstats: Kozlov KVGA-12 pellet"),
              "accuracy written, pellets wait silently");
        run(300 * 10);
        check(count("pellet spread is still not loaded (reads 0), waiting") == 1 && pellets(kShotgun) == kGuns[kShotgun].batch,
              "one warning after 10 waits");
        put(data(kKvga), kBatchSpread, 0.05f);
        run(600);
        check(pellets(kKvga) == 0.0175f && pellets(kShotgun) == 0.028f && count("pellet spread is still not loaded") == 1,
              "written once the data is there");
    });
    check(pellets_stock() && identical(kKz59), "restored");

    build_game();
    put(info(kAz), kInfoData, data(kKvga)); // the AZ1200 uses the KVGA-12's weapon data (same stock pellet spread)
    put(block(kAz), kHash, static_cast<std::uint32_t>(0xACC00000u + kKvga));
    with_plugin("two guns on one weapon data", kPelletsAndKz, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.05f && pellets(kShotgun) == kGuns[kShotgun].batch &&
                  logged("use the same weapon data, pellet spread not written"),
              "accuracy written, pellets stopped");
    });

    build_game();
    ::VirtualProtect(spec(kKvga), kSlot, PAGE_READONLY, &old); // the page of the KVGA-12's weapon data
    with_plugin("pellet data not writable", kPelletsAndKz, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.05f && pellets(kShotgun) == kGuns[kShotgun].batch &&
                  logged("the Kozlov KVGA-12 pellet spread is not writable, pellet spread not written"),
              "accuracy written, no pellet written");
    });

    build_game();
    with_plugin("the pellet data changes before unload", kPellets, [] {
        run(10);
        put(data(kKvga), kBatchSpread, 0.07f);
    });
    check(pellets(kKvga) == 0.07f && pellets(kShotgun) == kGuns[kShotgun].batch &&
              logged("Kozlov KVGA-12 pellet data was reloaded or changed, nothing to restore"),
          "only the pellet spread that is still ours is put back");

    // ---------------------------------------------------------------- burst (its own path)
    const std::string kBurst = "[burst]\nDeever Tech DSG = 2\n";
    const std::string kAllThree = std::string(kOne) + kPellets + kBurst;
    const auto stock_burst = [](std::size_t gun) { // the game puts the stock burst back
        put(data(gun), kBurstCount, kGuns[gun].burst);
        put(data(gun), kBurstPause, kGuns[gun].pause);
    };
    build_game();
    with_plugin("burst only", kBurst, [&stock_burst] {
        check(logged("gunstats: loaded, on, 0 gun(s) set to change, 0 pellet spread(s) set to change, 1 burst setting(s) set "
                     "to change, ini read, 0 line(s) not understood\n"),
              "the startup line counts the burst setting");
        run(10);
        check(burst(kDsg) == 2 && pause(kDsg) == 0.0f && bursts_stock({kDsg}), "2 rounds, no pause, no other gun changed");
        check(others_stock({}) && pellets_stock(), "no accuracy block and no pellet spread was touched");
        check(logged("gunstats: Deever Tech DSG burst 3 -> 2, pause 0.300 -> 0.000, read back 2 / 0.000\n") &&
                  !logged("no gun is set to change") && !logged("(the game had reloaded it)"),
              "the burst line, a burst-only ini is a valid ini");
        const int before = log_lines;
        run(3000);
        check(log_lines == before && burst(kDsg) == 2, "no log spam, values stay");
        stock_burst(kDsg); // a save reload
        run(600);
        check(burst(kDsg) == 2 && pause(kDsg) == 0.0f &&
                  logged("Deever Tech DSG burst 3 -> 2, pause 0.300 -> 0.000, read back 2 / 0.000 (the game had reloaded it)"),
              "written again after a reload");
    });
    check(bursts_stock() && others_stock({}) && logged("gunstats: Deever Tech DSG burst restored to 3, pause 0.300\n") &&
              count("burst restored") == 1,
          "unload puts the stock burst back");

    build_game();
    with_plugin("burst = 3 removes the pause only", "[burst]\nDeever Tech DSG = 3\n", [] {
        check(logged("0 pellet spread(s) set to change, 1 burst setting(s) set to change"), "counted as a target");
        run(10);
        check(burst(kDsg) == 3 && pause(kDsg) == 0.0f && bursts_stock({kDsg}) &&
                  logged("gunstats: Deever Tech DSG burst 3 -> 3, pause 0.300 -> 0.000, read back 3 / 0.000\n"),
              "same count, no pause");
    });
    check(bursts_stock(), "restored");

    build_game();
    with_plugin("the Heathen is the only other gun with a burst", "[burst]\nHillinger Heathen = 4\n", [] {
        run(10);
        check(burst(kHeathen) == 4 && pause(kHeathen) == 0.0f && bursts_stock({kHeathen}), "written");
    });
    check(bursts_stock(), "restored");

    for (const char* bad : {"0", "1", "31", "2.5", "stock", "abc", ""}) {
        build_game();
        with_plugin("a burst value that is not understood", std::string("[burst]\nDeever Tech DSG = ") + bad + "\n", [] {
            check(logged("0 gun(s) set to change, 0 pellet spread(s) set to change, 0 burst setting(s) set to change, ini "
                         "read, 1 line(s) not understood\n"),
                  "one line not understood, no burst setting");
            run(1000);
            check(bursts_stock() && others_stock({}) && logged("no gun is set to change"), "nothing is written");
        });
    }
    build_game();
    with_plugin("a gun without a burst mode in the burst section", "[burst]\nKozlov KZ-59 = 2\nDeever Tech DSG = 2\n", [] {
        check(logged("0 gun(s) set to change, 0 pellet spread(s) set to change, 1 burst setting(s) set to change, ini read, "
                     "1 line(s) not understood\n"),
              "the KZ-59 line is not understood");
        run(10);
        check(burst(kDsg) == 2 && bursts_stock({kDsg}) && others_stock({}), "only the DSG is written");
    });
    check(bursts_stock(), "restored");

    build_game();
    put(data(kDsg), kBurstCount, 0u);
    put(data(kDsg), kBurstPause, 0.0f);
    with_plugin("burst data not loaded yet (count 0, pause 0)", kAllThree, [&stock_burst] {
        run(300 * 5);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.0175f && burst(kDsg) == 0 && pause(kDsg) == 0.0f &&
                  !logged("gunstats: Deever Tech DSG burst "),
              "accuracy and pellets written, the burst waits silently");
        run(300 * 10);
        check(count("burst setting is still not loaded (reads 0), waiting") == 1 && burst(kDsg) == 0 &&
                  !logged("burst not written"),
              "one warning after 10 waits, never stopped");
        stock_burst(kDsg); // the data arrives
        run(600);
        check(burst(kDsg) == 2 && pause(kDsg) == 0.0f && count("burst setting is still not loaded") == 1,
              "written once the data is there");
    });
    check(bursts_stock() && pellets_stock() && identical(kKz59), "restored");

    for (const std::uint32_t odd : {4u, 0u, 2u}) {
        build_game();
        put(data(kDsg), kBurstCount, odd);
        put(data(kDsg), kBurstPause, odd == 0u ? 0.3f : (odd == 2u ? 0.0f : 0.3f));
        with_plugin("a burst value that is not stock", kAllThree, [odd] {
            run(1000);
            check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.0175f && burst(kDsg) == odd,
                  "accuracy and pellets are written, no burst is");
            check(logged(std::string("gunstats: Deever Tech DSG has burst ") + std::to_string(odd) + ", pause ") &&
                      logged("expected 3, pause 0.300, burst not written\n"),
                  "the burst stops with a warning");
            const int before = log_lines;
            run(3000);
            check(log_lines == before && burst(kDsg) == odd, "stays stopped");
        });
        check(identical(kKz59) && pellets_stock() && burst(kDsg) == odd, "unload: the others back, the burst left alone");
    }

    // A pellet value that is not stock: the pellets stop, the burst is written. And the other way round.
    build_game();
    put(data(kKvga), kBatchSpread, 0.07f);
    with_plugin("pellets stop, the burst goes on", kAllThree, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.07f && burst(kDsg) == 2 && pause(kDsg) == 0.0f &&
                  logged("pellet spread not written") && !logged("burst not written"),
              "pellets stopped, accuracy and burst written");
    });
    check(identical(kKz59) && bursts_stock() && pellets(kKvga) == 0.07f, "restored");
    build_game();
    put(data(kDsg), kBurstCount, 5u);
    with_plugin("the burst stops, pellets and accuracy go on", kAllThree, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.0175f && pellets(kShotgun) == 0.028f && burst(kDsg) == 5 &&
                  logged("burst not written") && !logged("pellet spread not written"),
              "burst stopped, accuracy and pellets written");
    });
    check(identical(kKz59) && pellets_stock() && burst(kDsg) == 5, "restored");
    // The accuracy path stops (a wrong alt4): no burst is written either.
    build_game();
    put(block(kM306), kAlt4Off, 0.5f);
    with_plugin("the accuracy path stops", kAllThree, [] {
        run(1000);
        check(logged("has alt4") && identical(kKz59) && bursts_stock() && pellets_stock(), "nothing written on any path");
    });

    // Two guns on one weapon data (the Heathen on the DSG's): the burst stops, accuracy still written.
    build_game();
    put(info(kHeathen), kInfoData, data(kDsg));
    put(block(kHeathen), kHash, static_cast<std::uint32_t>(0xACC00000u + kDsg));
    with_plugin("two guns on one weapon data (burst)", kOne + std::string("[burst]\nDeever Tech DSG = 2\nHillinger Heathen = 3\n"),
                [] {
                    run(1000);
                    check(same(spread(kKz59), 0.5f) && burst(kDsg) == 3 && pause(kDsg) == 0.3f &&
                              logged("use the same weapon data, burst not written"),
                          "accuracy written, burst stopped");
                });
    build_game();
    put(info(kPistol), kInfoData, data(kDsg)); // a gun that is no target shares it too
    put(block(kPistol), kHash, static_cast<std::uint32_t>(0xACC00000u + kDsg));
    with_plugin("a gun that is no target shares the weapon data (burst)", kAllThree, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && burst(kDsg) == 3 && pause(kDsg) == 0.3f && pellets(kKvga) == 0.0175f &&
                  logged("use the same weapon data, burst not written"),
              "accuracy and pellets written, burst stopped");
    });

    // The burst place is not writable (the whole page, or only the page of the pause): nothing written there.
    build_game();
    ::VirtualProtect(spec(kDsg), kSlot, PAGE_READONLY, &old); // the page of the DSG's weapon data
    with_plugin("burst data not writable", kAllThree, [] {
        run(1000);
        check(same(spread(kKz59), 0.5f) && pellets(kKvga) == 0.0175f && burst(kDsg) == 3 && pause(kDsg) == 0.3f &&
                  logged("the Deever Tech DSG burst setting is not writable, burst not written"),
              "accuracy and pellets written, no burst written");
    });
    build_game();
    {
        std::uint8_t* const x = spare(4) + kSlot - 0x44; // count on one page, pause on the next
        put(x, kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kDsg));
        put(x, kBatchSpread, 0.0f);
        put(x, kBurstCount, 3u);
        put(x, kBurstPause, 0.3f);
        put(info(kDsg), kInfoData, x);
        check(::VirtualProtect(spare(5), kSlot, PAGE_READONLY, &old) != 0, "the page with the pause set read-only");
        with_plugin("only the pause is not writable", kAllThree, [x] {
            run(1000);
            std::uint32_t count_now = 0;
            std::memcpy(&count_now, x + kBurstCount, 4);
            check(same(spread(kKz59), 0.5f) && count_now == 3 && f32(x, kBurstPause) == 0.3f &&
                      logged("the Deever Tech DSG burst setting is not writable, burst not written"),
                  "the count is not written either");
        });
    }

    // The data changes before unload: only a burst that is still ours is put back.
    build_game();
    with_plugin("the burst data changes before unload", kBurst, [] {
        run(10);
        put(data(kDsg), kBurstCount, 7u);
    });
    check(burst(kDsg) == 7 && pause(kDsg) == 0.0f && logged("Deever Tech DSG burst data was reloaded or changed, nothing to restore"),
          "left alone");

    // ---------------------------------------------------------------- the cap only catches a game that fights us
    build_game();
    with_plugin("30 save reloads, each followed by 5 held checks", kAllThree, [&stock_burst] {
        for (int i = 0; i < 30; ++i) {
            put(block(kKz59), kSpread, 2.5f);
            put(block(kKz59), kAlt3Off, 2.25f);
            put(block(kKz59), kAimError, 0.2f);
            put(data(kKvga), kBatchSpread, 0.05f);
            stock_burst(kDsg);
            run(300);     // written again
            run(300 * 5); // our values are seen in place
        }
        check(!logged("giving up") && !logged("not written") && matches(kKz59, 0.5f, 0.45f, 0.04f) &&
                  pellets(kKvga) == 0.0175f && burst(kDsg) == 2 && pause(kDsg) == 0.0f,
              "no path gives up, all values are ours");
        check(count("(the game had reloaded it)") == 3 * 29, "every reload was written again, on all three paths");
    });
    check(identical(kKz59) && pellets_stock() && bursts_stock(), "unload restores all three paths");
    build_game();
    with_plugin("the game keeps putting the pellets and the burst back", kPellets + kBurst, [&stock_burst] {
        for (int i = 0; i < 30; ++i) {
            run(300);
            put(data(kKvga), kBatchSpread, 0.05f);
            stock_burst(kDsg);
        }
        run(600);
        check(logged("the game put the stock pellet spread back 10 times, giving up") &&
                  logged("Deever Tech DSG: the game put the stock burst back 10 times, giving up") &&
                  burst(kDsg) == 3 && pellets(kKvga) == 0.05f,
              "both give up after the cap");
    });

    build_game();
    with_plugin("disabled", "enabled = 0\nKozlov KZ-59 = 0.5\n", [] {
        run(1000);
        check(same(spread(kKz59), 2.5f) && log_lines == 1, "nothing is read or written");
    });
    build_game();
    with_plugin("value 0", "enabled = 1\nKozlov KZ-59 = 0\n", [] {
        run(1000);
        check(identical(kKz59) && logged("no gun is set to change") && logged("1 line(s) not understood") &&
                  logged(std::string(kGuns[kPistol].name) + ": block"),
              "that value stays stock, the guns are logged, nothing is written");
    });
    check(access_violations == 0, "no bad pointer ever raised an exception (VODKA would log it as a crash)");
    ::DeleteFileA(asi.c_str());
    asi.replace(asi.find_last_of('.'), std::string::npos, ".ini");
    ::DeleteFileA(asi.c_str());
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
