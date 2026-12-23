// Loads the built .asi with a fake host and plays a few hundred ticks: who gets which multiplier, and bad game data.
#include "../src/caliber.hpp"

#include <fstream>
#include <iterator>
#include <string>
#include <vise.hpp>
#include <vise_natives.hpp>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace {

namespace N = vise::natives;
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

constexpr std::uint32_t kAk = 0x5DD5E66Du, kPump = 0xF238661Cu, kColt = 0x63701876u;
vise_tick_fn tick_fn = nullptr;
std::map<std::pair<std::uint64_t, std::uint32_t>, float> sent; // (ped, weapon) -> multiplier
std::uint64_t player = 1;
std::uint64_t array_ptr = 0;
int nearby_calls = 0;
int log_lines = 0;
std::uint32_t player_gun = kColt;
int inaccuracy_calls = 0; // _SET_PLAYER_SHOT_INACCURACY_MODIFIER: the mod must never call it

struct Array {
    std::uint64_t head = 0;
    std::uint32_t count = 5, capacity = 32, elem = 16, pad = 0;
    std::uint64_t more[2]{};
    std::uint64_t peds[10] = {1, 1, 20, 20, 21, 21, 22, 22, 23, 23}; // player, AK, dead AK, shotgun, gone
} nearby;
static_assert(offsetof(Array, count) == 0x08 && offsetof(Array, elem) == 0x10 && offsetof(Array, peds) == 0x28);

std::uint32_t weapon_of(std::uint64_t ped) { return ped == 22 ? kPump : ped == 1 || ped == 5 ? player_gun : kAk; }

void VISE_CALL host_log(void*, vise_log_level_t, vise_str_view_t m)
{
    ++log_lines;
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
    c->return_count = 1;
    c->returns[0] = 0;
    if (hash == N::PLAYER::GET_PLAYER_PED || hash == N::PLAYER::PLAYER_PED_ID) {
        c->return_count = 2;
        c->returns[0] = c->returns[1] = player;
    } else if (hash == N::WEAPON::IS_WEAPON_VALID) {
        c->returns[0] = 1;
    } else if (hash == N::ENTITY::DOES_ENTITY_EXIST) {
        c->returns[0] = c->args[0] != 23;
    } else if (hash == N::ENTITY::IS_ENTITY_DEAD) {
        c->returns[0] = c->args[0] == 21;
    } else if (hash == N::WEAPON::GET_CURRENT_PED_WEAPON) {
        *reinterpret_cast<std::uint32_t*>(c->args[2]) = weapon_of(c->args[0]);
        c->returns[0] = 1;
    } else if (hash == N::PED::GET_PED_NEARBY_PEDS) {
        ++nearby_calls;
        *reinterpret_cast<std::uint64_t*>(c->args[2]) = array_ptr;
    } else if (hash == N::PED::_SET_DAMAGE_MODIFIER_FOR_WEAPON) {
        float x = 0.0f;
        std::memcpy(&x, &c->args[3], sizeof(x));
        sent[{c->args[0], static_cast<std::uint32_t>(c->args[2])}] = x;
    } else if (hash == N::PLAYER::_SET_PLAYER_SHOT_INACCURACY_MODIFIER) {
        ++inaccuracy_calls;
    } else {
        check(false, "unexpected native called");
    }
    return VISE_OK;
}

bool got(std::uint64_t ped, std::uint32_t weapon, float x)
{
    const auto it = sent.find({ped, weapon});
    return it != sent.end() && std::fabs(it->second - x) < 0.001f;
}

template <typename Body>
void with_plugin(const char* path, Body body)
{
    sent.clear();
    player = 1;
    nearby = Array{};
    array_ptr = reinterpret_cast<std::uint64_t>(&nearby);
    nearby_calls = 0;
    player_gun = kColt;
    inaccuracy_calls = 0;
    vise_host_api_v1 host{};
    host.size = sizeof(host);
    host.abi_major = VISE_ABI_MAJOR;
    host.abi_minor = VISE_ABI_MINOR;
    host.log = host_log;
    host.register_tick = host_tick;
    host.unregister_tick = host_untick;
    host.query_capability = host_cap;
    host.invoke_native = host_native;
    vise_plugin_info_v1 info{};
    info.size = sizeof(info);
    const HMODULE dll = ::LoadLibraryA(path);
    check(dll != nullptr, "plugin loads");
    if (!dll)
        return;
    const auto init = reinterpret_cast<vise_status_t(VISE_CALL*)(const vise_host_api_v1*, vise_plugin_info_v1*)>(
        ::GetProcAddress(dll, "vise_plugin_init"));
    const auto stop = reinterpret_cast<void(VISE_CALL*)(const vise_host_api_v1*)>(
        ::GetProcAddress(dll, "vise_plugin_shutdown"));
    check(init && stop, "entry points are exported");
    if (init && stop) {
        check(init(&host, &info) == VISE_OK && tick_fn, "init registers a tick");
        if (tick_fn)
            body();
        stop(&host);
        check(tick_fn == nullptr, "shutdown unregisters the tick");
    }
    ::FreeLibrary(dll);
}

void run(int ticks)
{
    for (int i = 0; i < ticks; ++i)
        tick_fn(nullptr, 0.03);
}

// Switches "enemies" in the ini copy beside the built .asi. The shipped ini has it off.
bool set_enemies(const char* asi, bool on)
{
    std::string path(asi);
    path.replace(path.find_last_of('.'), std::string::npos, ".ini");
    std::string text;
    {
        std::ifstream in(path, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), {});
    }
    const auto at = text.find("\nenemies = ");
    if (at == std::string::npos)
        return false;
    text[at + 11] = on ? '1' : '0';
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    return static_cast<bool>(out.flush());
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    std::puts("-- shipped settings");
    with_plugin(argv[1], [] {
        run(300);
        check(nearby_calls == 0 && sent.size() == 41, "enemies off: the nearby list is never requested");
    });
    check(set_enemies(argv[1], true), "enemies switched on for the next runs");
    std::puts("-- normal play");
    with_plugin(argv[1], [] {
        run(1);
        check(got(1, 0x298D4E30u, 1.91f) && got(1, kColt, 0.54f), "player: Duke 556 x1.91, Duke 1922 x0.54");
        check(got(20, kAk, 2.10f), "armed person: KZ-59 x2.10");
        check(sent.count({21, kAk}) == 0 && sent.count({23, kAk}) == 0, "dead or gone people are skipped");
        check(sent.count({22, kPump}) == 0 && sent.count({1, kPump}) == 0, "shotguns are left alone");
        check(sent.size() == 42, "player has 41 guns changed, plus one enemy entry");
        run(120);
        for (const std::uint32_t gun : {0x298D4E30u, kPump, kAk, 0u, 0x3DB03763u}) { // rifle, shotgun, rifle, unarmed, sniper
            player_gun = gun;
            run(5);
        }
        player = 5; // respawn or character switch
        run(30);
        check(got(5, 0x298D4E30u, 1.91f), "a new player ped is picked up within 30 ticks");
        const int before = log_lines;
        run(600);
        check(log_lines == before, "no log spam");
        check(inaccuracy_calls == 0, "the shot inaccuracy native is never called");
    });
    std::puts("-- nearby list with a wrong layout");
    with_plugin(argv[1], [] {
        nearby.elem = 8;
        run(300);
        check(nearby_calls == 1 && sent.size() == 41, "enemy side switches itself off, player side keeps working");
        check(inaccuracy_calls == 0, "the shot inaccuracy native is never called");
    });
    std::puts("-- nearby list pointer is garbage");
    with_plugin(argv[1], [] {
        array_ptr = 0xDEAD0000u;
        run(300);
        check(nearby_calls == 1 && sent.size() == 41, "no crash, enemy side off, player side keeps working");
    });
    check(set_enemies(argv[1], false), "enemies switched back off");
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
