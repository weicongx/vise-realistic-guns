// vise-caliber: every gun's damage follows its cartridge, so rifles hit harder than pistols.
//
// Uses one game native, PED::_SET_DAMAGE_MODIFIER_FOR_WEAPON(ped, weapon, x): the shooter's own outgoing multiplier
// for that gun. The game multiplies it with the per-damage-type one vise-lethal sets, so the two mods stack.
// Player: all guns, re-applied every couple of seconds (a respawn or character switch makes a new ped).
// Enemies: people near the player who hold a listed gun get the multiplier for that gun (ini enemies=0: off).
//
// Plugin skeleton based on vise-lethal by weedude12 (MIT, see LICENSE).

#include "caliber.hpp"

#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_natives.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

constexpr int kPlayerTicks = 120;
constexpr int kEnemyTicks = 30;
constexpr int kPollTicks = 5; // the handler only works on every 5th tick
constexpr DWORD kMaxIniBytes = 64 * 1024;

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{};
    caliber::Config cfg{};
    bool ini_found = false;
    std::array<bool, caliber::kGunCount> known{}; // the game accepts this weapon hash
    bool checked = false;
    vise::NativeHandle last_ped{};
    int ticks = 0;
    bool enemies_off = false; // the nearby list did not look as expected
    bool enemy_logged = false;
};

State g{};

void log_line(bool warn, const char* text)
{
    g.host.log(warn ? VISE_LOG_WARN : VISE_LOG_INFO, std::string_view(text));
}

// The ini has the plugin's own path and name, with .ini at the end.
bool read_ini(std::string& out)
{
    HMODULE self = nullptr;
    if (!::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&read_ini), &self))
        return false;
    std::array<wchar_t, 1024> buf{};
    const DWORD n = ::GetModuleFileNameW(self, buf.data(), static_cast<DWORD>(buf.size()));
    if (n == 0 || n >= buf.size())
        return false;
    std::wstring path(buf.data(), n);
    const auto dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos)
        return false;
    path.replace(dot, std::wstring::npos, L".ini");

    const HANDLE file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    std::string text(kMaxIniBytes, '\0');
    DWORD got = 0;
    const bool ok = ::ReadFile(file, text.data(), kMaxIniBytes, &got, nullptr) != 0;
    ::CloseHandle(file);
    if (!ok)
        return false;
    text.resize(got);
    out = std::move(text);
    return true;
}

// Plain memory read that survives a bad pointer. No C++ objects here, as __try needs.
bool safe_copy(void* dst, std::uint64_t src, std::size_t size) noexcept
{
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(src)), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool set_gun(const vise::game::NativeInvoker& inv, vise::NativeHandle ped, std::size_t gun)
{
    return inv.invoke_void(vise::natives::PED::_SET_DAMAGE_MODIFIER_FOR_WEAPON, ped, caliber::kGuns[gun].hash,
                           g.cfg.effective(gun));
}

bool changes(std::size_t gun)
{
    return g.known[gun] && std::fabs(g.cfg.effective(gun) - 1.0f) >= 0.005f;
}

void apply_player(const vise::game::NativeInvoker& inv, vise::NativeHandle ped)
{
    const bool first = !g.checked;
    int known = 0;
    if (first) {
        const vise::game::Weapon weapon(inv);
        for (std::size_t i = 0; i < caliber::kGunCount; ++i) {
            g.known[i] = weapon.is_valid(caliber::kGuns[i].hash);
            known += g.known[i] ? 1 : 0;
        }
        if (known == 0)
            return; // weapon data not loaded yet, try again on the next round
        g.checked = true;
    }
    int set = 0;
    bool ok = true;
    for (std::size_t i = 0; i < caliber::kGunCount; ++i) {
        if (!changes(i))
            continue;
        ok &= set_gun(inv, ped, i);
        ++set;
    }
    if (first) {
        constexpr auto rifle = static_cast<std::size_t>(caliber::find_gun(0x298D4E30u));
        constexpr auto pistol = static_cast<std::size_t>(caliber::find_gun(0x63701876u));
        std::array<char, 320> buf{};
        std::snprintf(buf.data(), buf.size(),
                      "caliber: applied to you: %d guns changed, the game knows %d of %d; sent %s x%.2f, %s x%.2f "
                      "(no read-back: the game has no getter)%s",
                      set, known, static_cast<int>(caliber::kGunCount), caliber::kGuns[rifle].name,
                      static_cast<double>(g.cfg.effective(rifle)), caliber::kGuns[pistol].name,
                      static_cast<double>(g.cfg.effective(pistol)), ok ? "" : " - a native call failed");
        log_line(!ok || known != static_cast<int>(caliber::kGunCount), buf.data());
    }
}

void apply_enemies(const vise::game::NativeInvoker& inv, vise::NativeHandle player)
{
    alignas(16) std::array<std::uint64_t, 8> out{};
    if (!inv.invoke_void(vise::natives::PED::GET_PED_NEARBY_PEDS, player, out.data(), static_cast<std::int32_t>(-1)))
        return;
    if (out[0] == 0)
        return;
    // The game reclaims this array at its next wait, so copy it before calling anything else.
    std::array<std::uint32_t, 3> head{}; // count, capacity, element size
    std::array<vise::NativeHandle, caliber::kMaxNearby> peds{};
    const bool ok = safe_copy(head.data(), out[0] + 0x08, sizeof(head)) &&
                    caliber::array_header_ok(head[0], head[1], head[2]) &&
                    safe_copy(peds.data(), out[0] + caliber::kArrayHeader, head[0] * sizeof(vise::NativeHandle));
    std::array<char, 200> buf{};
    if (!ok) {
        g.enemies_off = true;
        std::snprintf(buf.data(), buf.size(),
                      "caliber: nearby list looks wrong (count %u, capacity %u, size %u): others keep stock damage",
                      head[0], head[1], head[2]);
        log_line(true, buf.data());
        return;
    }
    const vise::game::Weapon weapon(inv);
    for (std::size_t i = 0; i < head[0]; ++i) {
        const auto ped = peds[i];
        if (!ped.valid() || ped == player)
            continue;
        const vise::game::Entity entity(inv, ped);
        if (!entity.exists() || entity.is_entity_dead())
            continue;
        const auto held = weapon.current_weapon(ped);
        const int found = held ? caliber::find_gun(*held) : -1;
        if (found < 0)
            continue;
        const auto gun = static_cast<std::size_t>(found);
        if (changes(gun) && set_gun(inv, ped, gun) && !g.enemy_logged) {
            g.enemy_logged = true;
            std::snprintf(buf.data(), buf.size(), "caliber: applied to others: the first one holds %s, x%.2f",
                          caliber::kGuns[gun].name, static_cast<double>(g.cfg.effective(gun)));
            log_line(false, buf.data());
        }
    }
}

void VISE_CALL on_tick(void*, double)
{
    try {
        if (!g.host || !g.cfg.enabled)
            return;
        const int tick = g.ticks;
        g.ticks = (g.ticks + 1) % kPlayerTicks;
        if (tick % kPollTicks != 0)
            return;
        const vise::game::NativeInvoker inv(g.host);
        if (!inv.ready())
            return;
        const auto ped = vise::game::Player::local(inv).ped_handle();
        if (!ped.valid())
            return;
        const bool new_ped = !(ped == g.last_ped);
        if (tick == 0 || new_ped) {
            apply_player(inv, ped);
            g.last_ped = ped;
        }
        if (tick % kEnemyTicks != 0)
            return;
        if (g.checked && g.cfg.enemies && !g.enemies_off)
            apply_enemies(inv, ped);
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
        if (const auto status = vise::fill_info(info, "vise-caliber", "1.3.2", "VISE"); status != VISE_OK)
            return status;
        g = State{};
        g.host = api;
        std::string text;
        g.ini_found = read_ini(text);
        if (g.ini_found)
            g.cfg = caliber::parse_ini(text);
        vise_handle_t handle{};
        if (const auto status = api.register_tick(&on_tick, nullptr, &handle); status != VISE_OK) {
            g = State{};
            return status;
        }
        g.tick = handle;
        std::array<char, 240> buf{};
        std::snprintf(buf.data(), buf.size(),
                      "caliber: loaded, %s, %d guns, strength %.2f, others' guns %s, ini %s, "
                      "%d line(s) not understood",
                      g.cfg.enabled ? "on" : "off", static_cast<int>(caliber::kGunCount),
                      static_cast<double>(g.cfg.strength), g.cfg.enemies ? "on" : "off",
                      g.ini_found ? "read" : "missing (defaults used)", g.cfg.bad_lines);
        log_line(!g.ini_found || g.cfg.bad_lines != 0, buf.data());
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
