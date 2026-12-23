// vise-lethal: bullets do more damage; health, melee, cars and falls stay normal.
//
// Scales one damage type (bullets) only, through the game's own per-type multipliers:
//   PED::_SET_DAMAGE_MODIFIER_FOR_DAMAGE_TYPE    (player ped, type, x)  your bullets -> others (outgoing)
//   PLAYER::_SET_PLAYER_DEFENSE_TYPE_MODIFIER    (player idx, type, x)  bullets -> you (incoming)
// Never uses PED::_SET_TOTAL_PED_DAMAGE_MODIFIER (scales ALL incoming damage on the ped).
// Re-applied every couple of seconds, so a respawn or a new player ped picks it up again.
//
// plugins\vise-lethal.ini
//   [lethal]
//   your_bullets=2.0    ; damage your bullets do (1.0 = normal, 0.1 .. 1000)
//   enemy_bullets=2.0   ; damage bullets do to you (1.0 = normal, 0.1 .. 1000)
//   types=3             ; damage type(s) treated as bullets: "3", "3,4" or "all" (0..18; melee 2 never)
//   your_types= / enemy_types=   ; optional: a different list for one direction

#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_natives.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

constexpr int kMaxTypes = 19;
constexpr int kReapplyTicks = 120;

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{};
    float out_mult = 2.0f;
    float in_mult = 2.0f;
    std::array<std::int32_t, kMaxTypes> out_types{};
    int out_count = 0;
    std::array<std::int32_t, kMaxTypes> in_types{};
    int in_count = 0;
    int ticks = 0;
    bool logged = false;
    float finish = 0.5f;      // ini one_shot_you: a single hit taking this share of max health or more kills you (0 = off)
    std::int32_t last_health = 0;
    bool probe = false;       // ini probe=1: PageUp/PageDown pick ONE type for both directions, shown on screen
    std::int32_t probe_type = 0;
    bool key_up = false;
    bool key_down = false;
};

State g{};

void log_line(const char* text)
{
    g.host.log(VISE_LOG_INFO, std::string_view(text));
}

float clamp_mult(const wchar_t* text, float fallback)
{
    const float v = std::wcstof(text, nullptr);
    if (!std::isfinite(v) || v <= 0.0f)
        return fallback;
    return v < 0.1f ? 0.1f : (v > 1000.0f ? 1000.0f : v);
}

// "3", "3,4" or "all" (every type 0..18 except 2 = melee, which is never changed).
int parse_types(const wchar_t* text, std::array<std::int32_t, kMaxTypes>& out)
{
    int count = 0;
    if ((text[0] == L'a' || text[0] == L'A') && (text[1] == L'l' || text[1] == L'L')) {
        for (std::int32_t t = 0; t <= 18 && count < kMaxTypes; ++t)
            if (t != 2)
                out[static_cast<std::size_t>(count++)] = t;
        return count;
    }
    const wchar_t* p = text;
    while (*p && count < kMaxTypes) {
        wchar_t* end = nullptr;
        const long t = std::wcstol(p, &end, 10);
        if (end == p) {
            ++p;
            continue;
        }
        if (t >= 0 && t <= 18 && t != 2)
            out[static_cast<std::size_t>(count++)] = static_cast<std::int32_t>(t);
        p = end;
    }
    if (count == 0) {
        out[0] = 3;
        count = 1;
    }
    return count;
}

void read_ini()
{
    g.out_types = {};
    g.out_types[0] = 3;
    g.out_count = 1;
    g.in_types = g.out_types;
    g.in_count = 1;

    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&read_ini), &self))
        return;
    std::array<wchar_t, MAX_PATH> path{};
    const DWORD n = ::GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
    if (n == 0 || n >= path.size())
        return;
    wchar_t* dot = nullptr;
    for (wchar_t* p = path.data(); *p; ++p)
        if (*p == L'.')
            dot = p;
    if (!dot || static_cast<std::size_t>(dot - path.data()) + 5 >= path.size())
        return;
    dot[1] = L'i';
    dot[2] = L'n';
    dot[3] = L'i';
    dot[4] = 0;

    std::array<wchar_t, 64> value{};
    ::GetPrivateProfileStringW(L"lethal", L"your_bullets", L"2.0", value.data(), static_cast<DWORD>(value.size()), path.data());
    g.out_mult = clamp_mult(value.data(), 2.0f);
    ::GetPrivateProfileStringW(L"lethal", L"enemy_bullets", L"2.0", value.data(), static_cast<DWORD>(value.size()), path.data());
    g.in_mult = clamp_mult(value.data(), 2.0f);
    std::array<wchar_t, 64> fallback{};
    ::GetPrivateProfileStringW(L"lethal", L"types", L"3", fallback.data(), static_cast<DWORD>(fallback.size()), path.data());
    ::GetPrivateProfileStringW(L"lethal", L"your_types", fallback.data(), value.data(), static_cast<DWORD>(value.size()), path.data());
    g.out_count = parse_types(value.data(), g.out_types);
    ::GetPrivateProfileStringW(L"lethal", L"enemy_types", fallback.data(), value.data(), static_cast<DWORD>(value.size()), path.data());
    g.in_count = parse_types(value.data(), g.in_types);
    g.probe = ::GetPrivateProfileIntW(L"lethal", L"probe", 0, path.data()) != 0;
    ::GetPrivateProfileStringW(L"lethal", L"one_shot_you", L"0.5", value.data(), static_cast<DWORD>(value.size()), path.data());
    {
        const float f = std::wcstof(value.data(), nullptr);
        g.finish = (!std::isfinite(f) || f <= 0.0f) ? 0.0f : (f > 1.0f ? 1.0f : f);
    }
}

bool game_focused()
{
    DWORD pid = 0;
    ::GetWindowThreadProcessId(::GetForegroundWindow(), &pid);
    return pid == ::GetCurrentProcessId();
}

void notice(const char* text)
{
    using Notice = void(__cdecl*)(const char*, unsigned);
    if (const auto fn = reinterpret_cast<Notice>(::GetProcAddress(::GetModuleHandleW(nullptr), "vodka_notice")))
        fn(text, 4000u);
    log_line(text);
}

void set_probe_type(std::int32_t type)
{
    g.probe_type = type;
    g.out_types[0] = type;
    g.out_count = 1;
    g.in_types[0] = type;
    g.in_count = 1;
}

// Returns the type to put back to 1.0 when the probe moved, or -1.
std::int32_t probe_keys()
{
    const bool up = game_focused() && (::GetAsyncKeyState(VK_PRIOR) & 0x8000) != 0;
    const bool down = game_focused() && (::GetAsyncKeyState(VK_NEXT) & 0x8000) != 0;
    std::int32_t step = 0;
    if (up && !g.key_up)
        step = 1;
    if (down && !g.key_down)
        step = -1;
    g.key_up = up;
    g.key_down = down;
    if (step == 0)
        return -1;
    const std::int32_t old = g.probe_type;
    std::int32_t t = old;
    do {
        t = (t + step + 19) % 19;
    } while (t == 2);
    set_probe_type(t);
    std::array<char, 120> buf{};
    std::snprintf(buf.data(), buf.size(), "lethal probe: damage type %d (x%.0f)", t, static_cast<double>(g.out_mult));
    notice(buf.data());
    return old;
}

// The game keeps the player alive through a single huge bullet hit (leaves a sliver of health). With bullets on
// you scaled up, a drop of `finish` x max health or more in one tick is a bullet (crashes and falls are not
// scaled), so finish it. Runs every tick.
void finisher(const vise::game::NativeInvoker& inv)
{
    if (g.finish <= 0.0f)
        return;
    const auto ped = vise::game::Player::local(inv).ped();
    if (!ped.valid() || !ped.exists() || ped.is_entity_dead()) {
        g.last_health = 0;
        return;
    }
    const std::int32_t max = ped.max_health();
    const std::int32_t now = ped.health();
    const std::int32_t before = g.last_health;
    g.last_health = now;
    if (max <= 0 || before <= 0 || now <= 0 || now >= before)
        return;
    if (static_cast<float>(before - now) >= g.finish * static_cast<float>(max)) {
        (void)ped.set_health(0);
        g.last_health = 0;
        std::array<char, 120> buf{};
        std::snprintf(buf.data(), buf.size(), "lethal: one-shot: health %d -> %d of %d in one hit, finished", before, now, max);
        log_line(buf.data());
    }
}

void VISE_CALL on_tick(void*, double)
{
    try {
        if (!g.host)
            return;
        const vise::game::NativeInvoker inv(g.host);
        if (!inv.ready())
            return;
        if (!g.probe)
            finisher(inv);
        const std::int32_t reset = g.probe ? probe_keys() : -1;
        if (reset < 0 && g.ticks++ % kReapplyTicks != 0)
            return;
        const auto player = vise::game::Player::local(inv);
        const auto ped = player.ped_handle();
        if (!ped.valid())
            return;
        if (reset >= 0) {
            (void)inv.invoke_void(vise::natives::PED::_SET_DAMAGE_MODIFIER_FOR_DAMAGE_TYPE, ped, reset, 1.0f);
            (void)inv.invoke_void(vise::natives::PLAYER::_SET_PLAYER_DEFENSE_TYPE_MODIFIER, player.index(), reset, 1.0f);
            (void)inv.invoke_void(vise::natives::PED::_SET_PED_DAMAGE_TYPE_MODIFIER, ped, reset, 1.0f);
        }

        bool ok = true;
        for (int i = 0; i < g.out_count; ++i)
            ok &= inv.invoke_void(vise::natives::PED::_SET_DAMAGE_MODIFIER_FOR_DAMAGE_TYPE, ped,
                                  g.out_types[static_cast<std::size_t>(i)], g.out_mult);
        // Incoming: both the player-index native and the per-ped one (same CPedDamageModifier +0xE0 table, +0x04).
        for (int i = 0; i < g.in_count; ++i) {
            const std::int32_t type = g.in_types[static_cast<std::size_t>(i)];
            ok &= inv.invoke_void(vise::natives::PLAYER::_SET_PLAYER_DEFENSE_TYPE_MODIFIER, player.index(), type,
                                  g.in_mult);
            ok &= inv.invoke_void(vise::natives::PED::_SET_PED_DAMAGE_TYPE_MODIFIER, ped, type, g.in_mult);
        }

        if (!g.logged) {
            g.logged = true;
            const float back = inv.call<float>(vise::natives::PED::_GET_DAMAGE_MODIFIER_FOR_DAMAGE_TYPE, ped, g.out_types[0]);
            std::array<char, 200> buf{};
            std::snprintf(buf.data(), buf.size(),
                          "lethal: applied: your bullets x%.2f on %d type(s) (type %d reads back %.2f), bullets on you x%.2f on %d type(s)%s",
                          static_cast<double>(g.out_mult), g.out_count, g.out_types[0], static_cast<double>(back),
                          static_cast<double>(g.in_mult), g.in_count, ok ? "" : " - a native call failed");
            log_line(buf.data());
        }
    } catch (...) {
        // Never let an exception cross the C ABI.
    }
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        const vise::Host api(host);
        if (const auto status = api.check(); status != VISE_OK)
            return status;
        if (g.host)
            return VISE_ERR_ALREADY_REGISTERED;
        if (!api.has_capability("script_tick"))
            return VISE_ERR_NOT_SUPPORTED;
        if (const auto status = vise::fill_info(info, "vise-lethal", "1.0.0", "VISE"); status != VISE_OK)
            return status;
        g = State{};
        g.host = api;
        read_ini();
        if (g.probe)
            set_probe_type(0);
        vise_handle_t handle{};
        if (const auto status = api.register_tick(&on_tick, nullptr, &handle); status != VISE_OK) {
            g = State{};
            return status;
        }
        g.tick = handle;
        std::array<char, 160> buf{};
        std::snprintf(buf.data(), buf.size(), "lethal: loaded, your bullets x%.2f (%d types), bullets on you x%.2f (%d types)",
                      static_cast<double>(g.out_mult), g.out_count, static_cast<double>(g.in_mult), g.in_count);
        log_line(buf.data());
        return VISE_OK;
    } catch (...) {
        g = State{};
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g.host || g.host.get() != host)
            return;
        if (vise_handle_valid(g.tick))
            (void)g.host.unregister_tick(g.tick);
        g = State{};
    } catch (...) {
        g = State{};
    }
}
