// vise-gunstats 0.6.0: changes the spread (and its alt3 twin) and the aim error of the guns the ini names, in their
// loaded weapon data, the pellet spread of the shotguns it names, the burst of the two guns that have one, and the shotguns' damage over distance.
// The aim error sets the resting reticle size.
//
// Reads the game's weapon list, checks all 40 guns against their stock values, then writes three floats per gun that
// is set to change (alt4 is checked on every gun but never written). The pellet spread is a separate path with its own
// checks and stop flag: one float per shotgun in its weapon data. The burst is a third one, the same way: the rounds
// per burst (a uint32) and the pause between bursts (a float, set to 0) of the DSG and the Heathen.
// It never changes page protection, never patches code and calls no game function besides the player lookup.
//
// Plugin skeleton based on vise-lethal by weedude12 (MIT, see LICENSE).

#include "gunstats.hpp"

#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_natives.hpp>

#include <cstring>
#include <optional>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

constexpr int kFirstTicks = 5;    // until the first check with a valid player
constexpr int kRecheckTicks = 300;
constexpr int kImageWaits = 10;   // slow checks without a game address before saying so
constexpr DWORD kMaxIniBytes = 64 * 1024;

// Survives a page that changes between the check and the write. No C++ objects here, as __try needs.
// Not WriteProcessMemory: that one may change page protection by itself.
bool safe_write(std::uint64_t dst, float value) noexcept
{
    __try {
        *reinterpret_cast<volatile float*>(static_cast<std::uintptr_t>(dst)) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool safe_write(std::uint64_t dst, std::uint32_t value) noexcept
{
    __try {
        *reinterpret_cast<volatile std::uint32_t*>(static_cast<std::uintptr_t>(dst)) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct GameMem {
    vise::Host host{nullptr};

    // Windows checks the range, so a bad pointer is a plain "no". A caught access violation would also be safe,
    // but VODKA's crash reporter sees it first and logs it as a crash.
    bool read(std::uint64_t from, void* to, std::size_t size) const
    {
        SIZE_T got = 0;
        return ::ReadProcessMemory(::GetCurrentProcess(), reinterpret_cast<LPCVOID>(static_cast<std::uintptr_t>(from)),
                                   to, size, &got) != 0 &&
               got == size;
    }
    // Any writable protection counts; the cache bits above 0xFF don't matter. VODKA maps the game's heaps as plain
    // PAGE_READWRITE, but can hold blocks its GPU side copied as PAGE_READONLY for a while: those are refused.
    bool writable(std::uint64_t at, std::size_t size) const
    {
        MEMORY_BASIC_INFORMATION m{};
        if (::VirtualQuery(reinterpret_cast<LPCVOID>(static_cast<std::uintptr_t>(at)), &m, sizeof(m)) == 0)
            return false;
        const auto end = reinterpret_cast<std::uintptr_t>(m.BaseAddress) + m.RegionSize;
        const DWORD kind = m.Protect & 0xFF;
        if (m.State == MEM_COMMIT && (m.Protect & PAGE_GUARD) == 0 && at + size <= end &&
            (kind == PAGE_READWRITE || kind == PAGE_EXECUTE_READWRITE || kind == PAGE_WRITECOPY ||
             kind == PAGE_EXECUTE_WRITECOPY))
            return true;
        std::array<char, 120> text{};
        std::snprintf(text.data(), text.size(), "gunstats: page state 0x%lX, protection 0x%lX, type 0x%lX", m.State,
                      m.Protect, m.Type);
        log(true, text.data());
        return false;
    }
    bool write(std::uint64_t at, float value) const { return safe_write(at, value); }
    bool write(std::uint64_t at, std::uint32_t value) const { return safe_write(at, value); }
    void log(bool warn, const char* text) const
    {
        host.log(warn ? VISE_LOG_WARN : VISE_LOG_INFO, std::string_view(text));
    }
};

struct State {
    GameMem mem{};
    vise_handle_t tick{};
    gunstats::Config cfg{};
    std::optional<gunstats::Engine<GameMem>> engine{};
    int wait = kFirstTicks;
    int image_waits = 0;
    bool off = false; // disabled, or the wrong game build
};

State g{};
// The game is a module inside vodka.exe, so its address has to come from the host, which may not know it at load.
// Creates the engine once the address is known.
void start_engine()
{
    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (g.mem.host.target_image(&image) != VISE_OK || image.base_address == 0) {
        if (++g.image_waits == kImageWaits)
            g.mem.log(true, "gunstats: VISE has not reported the game's address yet, waiting");
        return;
    }
    if (image.coff_timestamp != gunstats::kTimestamp || image.image_size != gunstats::kImageSize) {
        g.off = true;
        g.mem.log(true, "gunstats: this is not the game build the mod was made for, nothing changed");
        return;
    }
    g.engine.emplace(g.mem, image.base_address, g.cfg);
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

void VISE_CALL on_tick(void*, double)
{
    try {
        if (g.off || (g.engine && g.engine->stopped()) || --g.wait > 0)
            return;
        g.wait = kFirstTicks;
        const vise::game::NativeInvoker inv(g.mem.host);
        if (!inv.ready() || !vise::game::Player::local(inv).ped_handle().valid())
            return;
        g.wait = kRecheckTicks;
        if (!g.engine)
            start_engine();
        if (g.engine)
            g.engine->check();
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
        if (g.mem.host)
            return VISE_ERR_ALREADY_REGISTERED;
        if (!api.has_capability("script_tick"))
            return VISE_ERR_NOT_SUPPORTED;
        if (const auto status = vise::fill_info(info, "vise-gunstats", "0.6.0", "VISE"); status != VISE_OK)
            return status;
        std::string text;
        const bool ini = read_ini(text);
        g.cfg = gunstats::parse_ini(text);
        g.cfg.enabled = g.cfg.enabled && ini; // a test mod without its ini does nothing
        g.wait = kFirstTicks;
        vise_handle_t handle{};
        if (const auto status = api.register_tick(&on_tick, nullptr, &handle); status != VISE_OK)
            return status;
        g.mem.host = api;
        g.tick = handle;
        g.off = !g.cfg.enabled;
        g.image_waits = 0;
        std::array<char, 256> buf{};
        std::snprintf(buf.data(), buf.size(),
                      "gunstats: loaded, %s, %d gun(s) set to change, %d pellet spread(s) set to change, "
                      "%d burst setting(s) set to change, ini %s, %d line(s) not understood",
                      g.cfg.enabled ? "on" : "off", gunstats::target_count(g.cfg),
                      gunstats::batch_target_count(g.cfg), gunstats::burst_target_count(g.cfg),
                      ini ? "read" : "missing", g.cfg.bad_lines);
        g.mem.log(!ini || g.cfg.bad_lines != 0, buf.data());
        return VISE_OK;
    } catch (...) {
        g.engine.reset();
        g.mem.host = vise::Host{nullptr};
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (!g.mem.host || g.mem.host.get() != host)
            return;
        if (vise_handle_valid(g.tick))
            (void)g.mem.host.unregister_tick(g.tick);
        if (g.engine)
            g.engine->restore();
    } catch (...) {
    }
    g.engine.reset();
    g.mem.host = vise::Host{nullptr};
}
