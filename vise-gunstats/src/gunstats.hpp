// Finds the loaded accuracy blocks of the guns in GTA VI 1.0.2.1, checks them, and changes three floats of each gun
// the ini asks for: AccuracySpread, alt3 (scaled with it) and the aim error that sets the resting reticle size.
// A second, independent path changes the shotguns' BatchSpread (the pellet spread) in the weapon data.
// A third, independent path changes the burst of the two guns that have one (rounds per burst, and the pause between
// bursts is removed), also in the weapon data. Each path has its own stop flag.
// Everything goes through a Mem object, so the tests can run the same code on a fake game.
// All offsets were read from the 1.0.2.1 exe; kCode below holds the instructions that use them.
#pragma once

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace gunstats {

// Build fingerprint of game_scarlett_master.exe 1.0.2.1.
inline constexpr std::uint32_t kTimestamp = 0x6AF783D4u;
inline constexpr std::uint32_t kImageSize = 0x0B06D000u;

// The instructions the offsets were read from. If the running game has other bytes here, nothing is touched.
struct Code {
    std::uint32_t rva;
    std::array<std::uint8_t, 30> bytes;
};
inline constexpr std::array kCode = {
    // gun's spread getter: [gun+28h] -> [+28h] -> [+68h] -> float at +24h
    Code{0x00C91A15u, {0x48, 0x8B, 0x46, 0x28, 0x48, 0x8D, 0x7C, 0x24, 0x48, 0xBA, 0x9F, 0xA4, 0x80, 0xC5, 0x48,
                       0x89, 0xF9, 0x48, 0x8B, 0x40, 0x28, 0x48, 0x8B, 0x40, 0x68, 0xC5, 0xFA, 0x10, 0x70, 0x24}},
    // CWeaponInfo setup: data+94h -> +70h, data+90h -> +68h
    Code{0x01901507u, {0x41, 0x8B, 0x96, 0x94, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x4E, 0x70, 0xE8, 0x49, 0x08, 0x00,
                       0x00, 0x41, 0x8B, 0x96, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x4E, 0x68, 0xE8, 0x39, 0x08}},
    // aim error getter: [gun+28h] -> [+28h] -> [+68h] -> float at +4Ch
    Code{0x00B1D380u, {0x48, 0x8D, 0x7C, 0x24, 0x48, 0x48, 0x89, 0xCE, 0xBA, 0x64, 0x86, 0xAE, 0xF8, 0x48, 0x89,
                       0xF9, 0x48, 0x8B, 0x40, 0x28, 0x48, 0x8B, 0x40, 0x68, 0xC5, 0xFA, 0x10, 0x70, 0x4C, 0xE8}},
};

inline constexpr std::uint32_t kSpecManager = 0x0A922FC0u;  // pointer to the weaponspec list
inline constexpr std::uint32_t kHeapBase = 0x0AB83EC0u;     // list entries are 32-bit offsets from this pointer
inline constexpr std::uint32_t kAccuracyVtable = 0x06396510u;
inline constexpr std::uint32_t kAccuracyDefault = 0x08568068u; // shared empty block: used while a gun has none
inline constexpr std::uint32_t kManagerCount = 0x14, kManagerList = 0x18;
inline constexpr std::uint32_t kHash = 0x20;     // in a weaponspec and in an accuracy block
inline constexpr std::uint32_t kSpecInfo = 0x28; // -> CWeaponInfo
inline constexpr std::uint32_t kInfoData = 0x10, kInfoAccuracy = 0x68, kInfoAccuracy2 = 0x70;
inline constexpr std::uint32_t kDataAccuracyHash = 0x90;
inline constexpr std::uint32_t kBatchSpread = 0x130; // float in the data at info+0x10: shotgun pellet spread, else 0
// Damage over distance in the same data: start (twice), 1, -1, end, factor at the end (twice), end again.
// No known names. Read from the dump of 45 guns: 30 m to 80 m at 0.375 for four shotguns, rifles 80 to 250 at 0.18.
inline constexpr std::uint32_t kRange = 0x194;
inline constexpr std::uint32_t kEndFactor = 0x1A8, kEndFactor2 = 0x1AC;
inline constexpr std::uint32_t kBurstCount = 0x40;   // uint32 in the same data: rounds per burst, 0 = no burst mode
inline constexpr std::uint32_t kBurstPause = 0x44;   // float in the same data: seconds between bursts
inline constexpr std::uint32_t kAccuracySize = 0x90;
inline constexpr std::uint32_t kSpread = 0x24;
inline constexpr std::uint32_t kAlt3Off = 0x38; // replaces spread while the gun's owner is in one state
inline constexpr std::uint32_t kAimError = 0x4C; // resting accuracy is 1 - aimError (before other multipliers)
inline constexpr std::uint32_t kMaxSpecs = 4096;

struct Field {
    std::uint32_t offset;
    const char* name;
};
// Logged for every gun. "alt" fields have no known name; -1 means "use spread".
inline constexpr std::array kFields = {
    Field{0x24, "spread"},    Field{0x34, "alt4"},      Field{0x38, "alt3"},     Field{0x3C, "runGun"},
    Field{0x40, "runGunMin"}, Field{0x44, "runGunMax"}, Field{0x50, "recoilMax"}, Field{0x54, "recoilErr"},
    Field{0x58, "recoilRec"}, Field{0x4C, "aimError"},
};
inline constexpr std::size_t kSpr = 0, kAlt4 = 1, kAlt3 = 2, kAim = 9; // indexes into kFields
static_assert(kFields[kSpr].offset == kSpread && kFields[kAlt3].offset == kAlt3Off && kFields[kAim].offset == kAimError);
// The three fields this mod may write, as indexes into kFields.
inline constexpr std::array<std::size_t, 3> kTuned = {kSpr, kAlt3, kAim};

struct Gun {
    std::uint32_t hash; // JOAAT of the weaponspec_* name
    const char* name;   // in-game name, also the ini key
    float spread;       // stock values, read from the live game: the data must match them before anything is written
    float alt3;         // stock value at +0x38, -1 = not set (the game uses spread)
    float alt4;         // stock value at +0x34 (replaces spread in another state): checked, never written
    float aim;          // stock aim error at +0x4C
    float batch;        // stock BatchSpread (pellet spread) in the weapon data at +0x130, 0 = no pellets
    std::uint32_t burst = 0; // stock rounds per burst in the weapon data at +0x40, 0 = no burst mode
    float pause = 0.0f;      // stock pause between bursts at +0x44 (only read for guns with a burst)
};
inline constexpr std::array kGuns = {
    // Pistols
    Gun{0xA0F6D6A7u, "Scorpio Nipper .38", 3.0f, 2.7f, -1.0f, 0.15f, 0.0f},
    Gun{0x362C337Eu, "Girardi ES9", 2.0f, 1.8f, -1.0f, 0.15f, 0.0f},
    Gun{0x5875B5DCu, "Klose K17", 3.0f, 2.7f, -1.0f, 0.05f, 0.0f},
    Gun{0x9FCAD864u, "Schlamm DRX", 2.0f, 1.8f, -1.0f, 0.2f, 0.0f},
    Gun{0x63701876u, "Duke 1922", 2.0f, 1.8f, -1.0f, 0.05f, 0.0f},
    Gun{0x29EB8AE0u, "Fairview Kalinga .50", 3.0f, 2.7f, -1.0f, 0.07f, 0.0f},
    // Revolvers
    Gun{0x40C2BFB8u, "Wortham WCR1", 3.0f, 2.7f, -1.0f, 0.05f, 0.0f},
    Gun{0xB0942FB7u, "Hawk & Little .38", 2.0f, 1.8f, -1.0f, 0.05f, 0.0f},
    Gun{0x63900E61u, "Duke Mustang .357", 2.0f, 1.8f, -1.0f, 0.05f, 0.0f},
    Gun{0x796A1F2Au, "Hawk & Little Morgan", 2.0f, 1.8f, -1.0f, 0.05f, 0.0f},
    Gun{0xA96D4140u, "Scorpio Akulus", 2.0f, 1.8f, -1.0f, 0.05f, 0.0f},
    // SMGs
    Gun{0x241C85A2u, "Wortham W-10", 2.5f, 2.25f, -1.0f, 0.35f, 0.0f},
    Gun{0x3B209582u, "Deever Tech DSG", 2.5f, 2.25f, -1.0f, 0.2f, 0.0f, 3, 0.3f},
    Gun{0x5EA6E528u, "BZI Vatra", 2.5f, 2.25f, -1.0f, 0.5f, 0.0f},
    Gun{0x817F229Bu, "Zhang Wu Type 9", 2.5f, 2.25f, -1.0f, 0.3f, 0.0f},
    Gun{0x42A2194Au, "Schlamm DW-9", 2.0f, 1.8f, -1.0f, 0.35f, 0.0f},
    Gun{0x9B877501u, "Vom Feuer VF5", 2.0f, 1.8f, -1.0f, 0.3f, 0.0f},
    Gun{0x78F78BADu, "AdB PD-90", 2.0f, 1.8f, -1.0f, 0.35f, 0.0f},
    // Rifles
    Gun{0x5694B416u, "Wortham W-22", 2.0f, 1.8f, -1.0f, 0.07f, 0.0f},
    Gun{0xE685E32Fu, "Hawk & Little Mediator", 2.0f, 1.8f, -1.0f, 0.07f, 0.0f},
    Gun{0x298D4E30u, "Duke 556", 2.5f, 2.25f, -1.0f, 0.15f, 0.0f},
    Gun{0xB371B958u, "Vom Feuer VF-G1", 2.5f, 2.25f, -1.0f, 0.15f, 0.0f},
    Gun{0x1CDD313Eu, "Hillinger Heathen", 2.0f, 1.8f, -1.0f, 0.1f, 0.0f, 3, 0.3f},
    Gun{0x77080F3Eu, "Wortham W-14", 2.0f, 1.8f, -1.0f, 0.07f, 0.0f},
    Gun{0x5DD5E66Du, "Kozlov KZ-59", 2.5f, 2.25f, -1.0f, 0.2f, 0.0f},
    Gun{0xD20C3144u, "AdB FRA", 2.5f, 2.25f, -1.0f, 0.2f, 0.0f},
    Gun{0xACBF3E81u, "Hillinger M306", 2.0f, 1.8f, -1.0f, 0.07f, 0.0f},
    // Sniper rifles
    Gun{0x13A8DC79u, "Fortune & Son Laird 350", 2.0f, 1.8f, 0.01f, 0.2f, 0.0f},
    Gun{0x3DB03763u, "Shrewsbury SM-69", 2.5f, 2.2f, 0.01f, 0.2f, 0.0f},
    Gun{0x2F824957u, "Fairview FF-SR", 3.0f, 2.7f, 0.01f, 0.25f, 0.0f},
    Gun{0xF6F083A9u, "Fairview FF-50", 3.0f, 2.7f, 0.01f, 0.3f, 0.0f},
    // Machine guns
    Gun{0xD1882243u, "AdB M350", 2.0f, 1.8f, -1.0f, 0.4f, 0.0f},
    Gun{0xF2FB85F4u, "Goodwin LMG 6", 2.0f, 1.8f, -1.0f, 0.5f, 0.0f},
    // Shotguns
    Gun{0xF238661Cu, "Fortune & Son Moreland 850", 2.0f, -1.0f, -1.0f, 0.05f, 0.08f},
    Gun{0x2E40179Cu, "Girardi AZ1200", 2.0f, -1.0f, -1.0f, 0.05f, 0.05f},
    Gun{0xA4C51AAEu, "Girardi Super400", 2.0f, -1.0f, -1.0f, 0.05f, 0.08f},
    Gun{0x8A47693Cu, "Goodwin Comshot 12", 2.0f, -1.0f, -1.0f, 0.05f, 0.08f},
    Gun{0x62315124u, "Kozlov KVGA-12", 2.0f, -1.0f, -1.0f, 0.05f, 0.05f},
    Gun{0x6EE185ACu, "Mason & Keen Longshot", 2.0f, -1.0f, -1.0f, 0.05f, 0.09f},
    Gun{0x3A7F4DE1u, "Shrewsbury Drifter", 2.0f, -1.0f, -1.0f, 0.05f, 0.09f},
};

// alt3 keeps its stock ratio to spread, so 0.5 gives 0.45 for the KZ-59. -1 means "not set" and must stay -1.
inline constexpr float scaled_alt3(std::size_t gun, float spread)
{
    if (kGuns[gun].alt3 < 0.0f)
        return kGuns[gun].alt3;
    return kGuns[gun].alt3 * (spread / kGuns[gun].spread);
}

inline constexpr float kMinSpread = 0.1f, kMaxSpread = 10.0f;
inline constexpr float kMinAim = 0.01f, kMaxAim = 1.0f;
inline constexpr float kMinBatch = 0.005f, kMaxBatch = 0.2f;
inline constexpr float kMinFalloff = 0.001f, kMaxFalloff = 0.1f;
inline constexpr int kBurstMin = 2, kBurstMax = 30; // 0 would silence the gun after 3 shots, 1 every other shot
// Per gun, per path: kMaxWrites counts rewrites in a row. Our values seen in place on kHeldChecks checks in a row
// reset it, so a save reload (stock again, written again) never adds up; only a game that fights us does.
inline constexpr int kMaxWrites = 10;
inline constexpr int kHeldChecks = 5;

inline bool same(float a, float b) { return std::fabs(a - b) < 0.0005f; }

// ---------------------------------------------------------------- ini

struct Config {
    bool enabled = true;
    bool allow_shared = false;
    // Per gun, index as in kGuns. No value = "stock": leave it alone.
    std::array<std::optional<float>, kGuns.size()> spread{};
    std::array<std::optional<float>, kGuns.size()> aim{};
    std::array<std::optional<float>, kGuns.size()> batch{}; // pellet spread, shotguns only
    std::optional<float> falloff{}; // damage a pellet loses per meter (all shotguns), no value = stock
    std::array<std::optional<int>, kGuns.size()> burst{};   // rounds per burst, guns with a stock burst only
    int bad_lines = 0;
};

inline std::string_view trim(std::string_view s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    return a == std::string_view::npos ? std::string_view{} : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

inline bool to_float(std::string_view s, float& out)
{
    float x = 0.0f;
    const auto r = std::from_chars(s.data(), s.data() + s.size(), x);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || !std::isfinite(x))
        return false;
    out = x;
    return true;
}

// "stock" = leave alone. Otherwise a number above 0, clamped. Anything else is a bad line and the value stays stock.
inline bool parse_value(std::string_view value, float lo, float hi, std::optional<float>& out)
{
    out.reset();
    if (value == "stock")
        return true;
    float x = 0.0f;
    if (!to_float(value, x) || !(x > 0.0f))
        return false;
    out = x < lo ? lo : x > hi ? hi : x;
    return true;
}

// A whole number from kBurstMin to kBurstMax. Anything else (also "stock", 2.5, 0, 1, 31) is a bad line, value unset.
inline bool parse_burst(std::string_view value, std::optional<int>& out)
{
    out.reset();
    int x = 0;
    const auto r = std::from_chars(value.data(), value.data() + value.size(), x);
    if (r.ec != std::errc{} || r.ptr != value.data() + value.size() || x < kBurstMin || x > kBurstMax)
        return false;
    out = x;
    return true;
}

inline Config parse_ini(std::string_view text)
{
    enum class Section { Spread, Aim, Pellet, Burst, Unknown, Falloff };
    Config c;
    Section section = Section::Spread; // a gun line before any section counts as [spread]: old ini files keep working
    if (text.substr(0, 3) == "\xEF\xBB\xBF")
        text.remove_prefix(3);
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
        line = trim(line.substr(0, line.find(';')));
        if (line.empty())
            continue;
        if (line.front() == '[') {
            const auto close = line.find(']');
            const auto name = close == std::string_view::npos ? std::string_view{} : trim(line.substr(1, close - 1));
            section = Section::Unknown;
            if (name == "spread")
                section = Section::Spread;
            else if (name == "aim_error")
                section = Section::Aim;
            else if (name == "pellet_spread")
                section = Section::Pellet;
            else if (name == "pellet_falloff")
                section = Section::Falloff;
            else if (name == "burst")
                section = Section::Burst;
            if (close == std::string_view::npos)
                ++c.bad_lines;
            continue;
        }
        const auto eq = line.find('=');
        const auto key = trim(line.substr(0, eq));
        const auto value = eq == std::string_view::npos ? std::string_view{} : trim(line.substr(eq + 1));
        const bool flag = value == "0" || value == "1";
        if (key == "enabled" && flag) {
            c.enabled = value == "1";
            continue;
        }
        if (key == "enabled") {
            c.enabled = false; // not readable: the safe choice is off
            ++c.bad_lines;
            continue;
        }
        if (key == "allow_shared" && flag) {
            c.allow_shared = value == "1";
            continue;
        }
        if (section == Section::Falloff) {
            if (key != "loss_per_m" || !parse_value(value, kMinFalloff, kMaxFalloff, c.falloff))
                ++c.bad_lines;
            continue;
        }
        std::size_t gun = kGuns.size();
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            if (key == kGuns[i].name)
                gun = i;
        if (gun == kGuns.size() || section == Section::Unknown) {
            ++c.bad_lines;
            continue;
        }
        if (section == Section::Pellet) {
            // A gun without pellets has nothing to change here: the line is not understood.
            if (!(kGuns[gun].batch > 0.0f) || !parse_value(value, kMinBatch, kMaxBatch, c.batch[gun]))
                ++c.bad_lines;
            continue;
        }
        if (section == Section::Burst) {
            // A gun without a stock burst has nothing to change here: the line is not understood.
            if (!(kGuns[gun].burst > 0) || !parse_burst(value, c.burst[gun]))
                ++c.bad_lines;
            continue;
        }
        const bool spread = section == Section::Spread;
        if (!parse_value(value, spread ? kMinSpread : kMinAim, spread ? kMaxSpread : kMaxAim,
                         spread ? c.spread[gun] : c.aim[gun]))
            ++c.bad_lines;
    }
    return c;
}

// The eight floats at kRange.
using Range = std::array<float, 8>;

// Only a block that looks like every gun in the dump is ever changed.
inline bool range_ok(const Range& r)
{
    for (const float x : r)
        if (!std::isfinite(x))
            return false;
    return same(r[0], r[1]) && same(r[2], 1.0f) && same(r[3], -1.0f) && same(r[4], r[7]) && same(r[5], r[6]) &&
           r[0] >= 0.0f && r[4] > r[0] && r[4] >= 10.0f && r[4] <= 500.0f && r[5] > 0.0f && r[5] <= 1.0f;
}

// What is left of a pellet's damage at the end distance. Damage follows speed in these mods, and a pellet's
// speed falls by about the same share every meter.
inline float end_factor(float loss_per_m, float end) { return std::exp(-loss_per_m * end); }

// What one gun's three floats should be: spread, alt3, aimError (the order of kTuned).
using Triple = std::array<float, 3>;

inline Triple stock_of(std::size_t gun) { return {kGuns[gun].spread, kGuns[gun].alt3, kGuns[gun].aim}; }

inline Triple wanted(const Config& c, std::size_t gun)
{
    const float s = c.spread[gun].value_or(kGuns[gun].spread);
    return {s, scaled_alt3(gun, s), c.aim[gun].value_or(kGuns[gun].aim)};
}

// A gun is a target if the ini wants a value that differs from stock.
inline bool is_target(const Config& c, std::size_t gun)
{
    const Triple w = wanted(c, gun), s = stock_of(gun);
    for (std::size_t k = 0; k < w.size(); ++k)
        if (!same(w[k], s[k]))
            return true;
    return false;
}

inline int target_count(const Config& c)
{
    int n = 0;
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        n += is_target(c, i) ? 1 : 0;
    return n;
}

// A gun is a pellet target if the ini wants a pellet spread that differs from stock.
inline bool is_batch_target(const Config& c, std::size_t gun)
{
    return c.batch[gun].has_value() && kGuns[gun].batch > 0.0f && !same(*c.batch[gun], kGuns[gun].batch);
}

inline int batch_target_count(const Config& c)
{
    int n = 0;
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        n += is_batch_target(c, i) ? 1 : 0;
    return n;
}

// A gun is a burst target if the ini names it (a value of 3 is still a target: it removes the pause).
inline bool is_burst_target(const Config& c, std::size_t gun)
{
    return c.burst[gun].has_value() && kGuns[gun].burst > 0;
}

inline int burst_target_count(const Config& c)
{
    int n = 0;
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        n += is_burst_target(c, i) ? 1 : 0;
    return n;
}

// ---------------------------------------------------------------- engine

// Per gun and path: rewrites in a row (the cap) and checks in a row that found our values in place.
struct Streak {
    int rewrites = 0;
    int held = 0;
    void wrote()
    {
        ++rewrites;
        held = 0;
    }
    void lost() { held = 0; }
    void seen_ours()
    {
        if (held < kHeldChecks)
            ++held;
        if (held >= kHeldChecks)
            rewrites = 0;
    }
};

enum class Find { Ok, NotLoaded, Bad };

struct Block {
    Find find = Find::NotLoaded;
    const char* why = "";
    std::uint64_t info = 0;
    std::uint64_t accuracy = 0;
    std::uint64_t accuracy2 = 0;
    std::uint64_t data = 0;   // the weapon data at info+0x10 (0 until read)
    float batch = 0.0f;       // BatchSpread in it, valid if batch_ok
    bool batch_ok = false;
    std::uint32_t burst = 0;  // burst count and pause in it, valid if burst_ok
    float pause = 0.0f;
    bool burst_ok = false;
    std::uint32_t hash = 0;
    std::array<float, kFields.size()> v{};
};

// Mem: bool read(u64 from, void* to, size_t), bool writable(u64 at, size_t), bool write(u64 at, float),
//      bool write(u64 at, u32), void log(bool warn, const char*)
template <typename Mem>
class Engine {
public:
    Engine(Mem& mem, std::uint64_t base, const Config& cfg) : mem_(mem), base_(base), cfg_(cfg) {}

    bool stopped() const { return stopped_; }
    int writes() const
    {
        int n = 0;
        for (const int w : writes_)
            n += w;
        return n;
    }
    int pellet_writes() const
    {
        int n = 0;
        for (const int w : pwrites_)
            n += w;
        return n;
    }
    bool pellets_stopped() const { return pstopped_; }
    int burst_writes() const
    {
        int n = 0;
        for (const int w : bwrites_)
            n += w;
        return n;
    }
    bool bursts_stopped() const { return bstopped_; }
    int falloff_writes() const
    {
        int n = 0;
        for (const int w : fwrites_)
            n += w;
        return n;
    }

    // Call at a slow interval. Finds the guns, checks them, writes the guns the ini asks for if needed.
    void check()
    {
        if (stopped_ || !cfg_.enabled)
            return;
        if (!build_ok_) {
            if (!build_matches())
                return stop("this is not the game build the mod was made for, nothing changed");
            build_ok_ = true;
        }
        std::array<Block, kGuns.size()> b{};
        const Find list = load_list();
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            b[i] = find(kGuns[i].hash, list);
            if (b[i].find == Find::Bad)
                return stop("%s: %s, nothing written", kGuns[i].name, b[i].why);
        }
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (b[i].find == Find::NotLoaded) {
                if (++waits_ == 10)
                    say(true, "%s is still not loaded (%s), waiting", kGuns[i].name, b[i].why);
                return;
            }
        }
        if (!logged_) {
            logged_ = true;
            for (std::size_t i = 0; i < kGuns.size(); ++i)
                log_gun(i, b[i]);
        }
        const bool accuracy = target_count(cfg_) > 0;
        if (!accuracy && batch_target_count(cfg_) == 0 && burst_target_count(cfg_) == 0 && !cfg_.falloff) {
            stopped_ = true;
            return say(false, "no gun is set to change in the ini, nothing written");
        }
        // The pellet and burst paths are independent of each other: they only run after the accuracy path went
        // through without stopping, and a stop in one never blocks the other.
        if (accuracy)
            accuracy_pass(b);
        if (!stopped_) {
            pellet_pass(b);
            burst_pass(b);
            falloff_pass(b);
        }
    }

    // Puts stock back, gun by gun, but only if the same block still holds all three of our values.
    // Then the same for the pellet spread and for the burst, if the same data still holds our value(s).
    void restore()
    {
        bool any = false;
        for (const std::uint64_t w : written_)
            any = any || w != 0;
        for (const std::uint64_t w : pwritten_)
            any = any || w != 0;
        for (const std::uint64_t w : bwritten_)
            any = any || w != 0;
        for (const std::uint64_t w : fwritten_)
            any = any || w != 0;
        if (!any)
            return;
        const Find list = load_list();
        restore_accuracy(list);
        restore_pellets(list);
        restore_bursts(list);
        restore_falloff(list);
    }

private:
    void accuracy_pass(const std::array<Block, kGuns.size()>& b)
    {
        // Ours: same block as last written, and all three values are what we wrote.
        // Anything else must be stock in all three values (a reload), or nothing is written.
        std::array<Triple, kGuns.size()> want{};
        std::array<bool, kGuns.size()> todo{};
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            want[i] = wanted(cfg_, i);
            if (!same(b[i].v[kAlt4], kGuns[i].alt4))
                return stop("%s has %s %.3f, expected %.3f, nothing written", kGuns[i].name, kFields[kAlt4].name,
                            d(b[i].v[kAlt4]), d(kGuns[i].alt4));
            bool ours = written_[i] != 0 && b[i].accuracy == written_[i];
            for (std::size_t k = 0; k < kTuned.size(); ++k)
                ours = ours && same(b[i].v[kTuned[k]], want[i][k]);
            if (!ours) {
                const Triple stock = stock_of(i);
                for (std::size_t k = 0; k < kTuned.size(); ++k) {
                    const float have = b[i].v[kTuned[k]];
                    if (!same(have, stock[k]))
                        return stop("%s has %s %.3f, expected %.3f, nothing written", kGuns[i].name,
                                    kFields[kTuned[k]].name, d(have), d(stock[k]));
                }
            }
            if (ours && is_target(cfg_, i))
                streak_[i].seen_ours();
            else
                streak_[i].lost();
            todo[i] = !ours && is_target(cfg_, i);
        }

        // Every check of every gun comes before the first write: one problem means no gun is written in this pass.
        bool any = false;
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!todo[i])
                continue;
            any = true;
            if (!sharing_ok(i, b[i]))
                return;
            if (streak_[i].rewrites >= kMaxWrites)
                return stop("%s: the game put the stock values back %d times, giving up", kGuns[i].name,
                            streak_[i].rewrites);
            for (const std::size_t f : kTuned)
                if (!mem_.writable(b[i].accuracy + kFields[f].offset, sizeof(float)))
                    return stop("the %s data is not writable, nothing written", kGuns[i].name);
            // allow_shared lets other, unrelated guns share the block; two guns of the table would fight over it.
            for (std::size_t j = 0; j < kGuns.size(); ++j)
                if (j != i && b[j].accuracy == b[i].accuracy)
                    return stop("%s and %s use the same accuracy block, nothing written", kGuns[i].name,
                                kGuns[j].name);
        }
        if (!any)
            return;
        for (std::size_t i = 0; i < kGuns.size() && !stopped_; ++i)
            if (todo[i])
                write_gun(i, b[i], want[i]);
    }

    // The pellet spread of the shotguns the ini names. Its own stop flag: a problem here never touches the accuracy
    // path. Every check of every pellet target comes before the first write.
    void pellet_pass(const std::array<Block, kGuns.size()>& b)
    {
        if (pstopped_ || batch_target_count(cfg_) == 0)
            return;
        std::array<bool, kGuns.size()> todo{};
        std::size_t waiting = kGuns.size();
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!is_batch_target(cfg_, i))
                continue;
            const float want = *cfg_.batch[i];
            if (b[i].info == 0 || b[i].data == 0)
                return pstop("%s has no weapon data, pellet spread not written", kGuns[i].name);
            if (!b[i].batch_ok)
                return pstop("%s pellet spread is not readable, pellet spread not written", kGuns[i].name);
            if (pwritten_[i] != 0 && b[i].data == pwritten_[i] && same(b[i].batch, want)) {
                pstreak_[i].seen_ours();
                continue; // ours
            }
            pstreak_[i].lost();
            if (b[i].batch == 0.0f) { // not loaded yet: wait, never stop
                if (waiting == kGuns.size())
                    waiting = i;
                continue;
            }
            if (!same(b[i].batch, kGuns[i].batch))
                return pstop("%s has pellet spread %.3f, expected %.3f, pellet spread not written", kGuns[i].name,
                             d(b[i].batch), d(kGuns[i].batch));
            todo[i] = true;
        }
        bool any = false;
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!todo[i])
                continue;
            any = true;
            for (std::size_t j = 0; j < kGuns.size(); ++j)
                if (j != i && b[j].data == b[i].data)
                    return pstop("%s and %s use the same weapon data, pellet spread not written", kGuns[i].name,
                                 kGuns[j].name);
            if (!mem_.writable(b[i].data + kBatchSpread, sizeof(float)))
                return pstop("the %s pellet spread is not writable, pellet spread not written", kGuns[i].name);
            if (pstreak_[i].rewrites >= kMaxWrites)
                return pstop("%s: the game put the stock pellet spread back %d times, giving up", kGuns[i].name,
                             pstreak_[i].rewrites);
        }
        if (waiting != kGuns.size()) {
            if (++pwaits_ == 10)
                say(true, "%s pellet spread is still not loaded (reads 0), waiting", kGuns[waiting].name);
            return;
        }
        if (!any)
            return;
        for (std::size_t i = 0; i < kGuns.size() && !pstopped_; ++i)
            if (todo[i])
                write_pellet(i, b[i], *cfg_.batch[i]);
    }

    // The burst of the guns the ini names: count = the ini value, pause = 0. Its own stop flag: a problem here never
    // touches the accuracy or pellet path. Every check of every burst target comes before the first write.
    void burst_pass(const std::array<Block, kGuns.size()>& b)
    {
        if (bstopped_ || burst_target_count(cfg_) == 0)
            return;
        std::array<bool, kGuns.size()> todo{};
        std::size_t waiting = kGuns.size();
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!is_burst_target(cfg_, i))
                continue;
            const auto want = static_cast<std::uint32_t>(*cfg_.burst[i]);
            if (b[i].info == 0 || b[i].data == 0)
                return bstop("%s has no weapon data, burst not written", kGuns[i].name);
            if (!b[i].burst_ok)
                return bstop("%s burst setting is not readable, burst not written", kGuns[i].name);
            if (bwritten_[i] != 0 && b[i].data == bwritten_[i] && b[i].burst == want && b[i].pause == 0.0f) {
                bstreak_[i].seen_ours();
                continue; // ours
            }
            bstreak_[i].lost();
            if (b[i].burst == 0 && b[i].pause == 0.0f) { // not loaded yet: wait, never stop
                if (waiting == kGuns.size())
                    waiting = i;
                continue;
            }
            if (b[i].burst != kGuns[i].burst || !same(b[i].pause, kGuns[i].pause))
                return bstop("%s has burst %u, pause %.3f, expected %u, pause %.3f, burst not written", kGuns[i].name,
                             static_cast<unsigned>(b[i].burst), d(b[i].pause), static_cast<unsigned>(kGuns[i].burst),
                             d(kGuns[i].pause));
            todo[i] = true;
        }
        bool any = false;
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!todo[i])
                continue;
            any = true;
            for (std::size_t j = 0; j < kGuns.size(); ++j)
                if (j != i && b[j].data == b[i].data)
                    return bstop("%s and %s use the same weapon data, burst not written", kGuns[i].name,
                                 kGuns[j].name);
            if (!mem_.writable(b[i].data + kBurstCount, sizeof(std::uint32_t)) ||
                !mem_.writable(b[i].data + kBurstPause, sizeof(float)))
                return bstop("the %s burst setting is not writable, burst not written", kGuns[i].name);
            if (bstreak_[i].rewrites >= kMaxWrites)
                return bstop("%s: the game put the stock burst back %d times, giving up", kGuns[i].name,
                             bstreak_[i].rewrites);
        }
        if (waiting != kGuns.size()) {
            if (++bwaits_ == 10)
                say(true, "%s burst setting is still not loaded (reads 0), waiting", kGuns[waiting].name);
            return;
        }
        if (!any)
            return;
        for (std::size_t i = 0; i < kGuns.size() && !bstopped_; ++i)
            if (todo[i])
                write_burst(i, b[i], static_cast<std::uint32_t>(*cfg_.burst[i]));
    }

    void restore_accuracy(Find list)
    {
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (written_[i] == 0)
                continue;
            const std::uint64_t at = written_[i];
            written_[i] = 0;
            const Block t = find(kGuns[i].hash, list);
            const Triple want = wanted(cfg_, i), stock = stock_of(i);
            bool ours = t.find == Find::Ok && t.accuracy == at;
            for (std::size_t k = 0; k < kTuned.size() && ours; ++k)
                ours = same(t.v[kTuned[k]], want[k]);
            if (!ours) {
                say(false, "%s data was reloaded or changed, nothing to restore", kGuns[i].name);
                continue;
            }
            bool ok = true;
            for (const std::size_t f : kTuned)
                ok = ok && mem_.writable(at + kFields[f].offset, sizeof(float));
            if (ok) {
                bool all = true;
                for (std::size_t k = 0; k < kTuned.size(); ++k)
                    all = mem_.write(at + kFields[kTuned[k]].offset, stock[k]) && all;
                ok = all;
            }
            say(!ok,
                ok ? "%s spread restored to %.3f, alt3 restored to %.3f, aimError restored to %.3f"
                   : "could not restore %s spread %.3f, alt3 %.3f, aimError %.3f",
                kGuns[i].name, d(stock[0]), d(stock[1]), d(stock[2]));
        }
    }

    // Every shotgun: less damage lost over distance. Stock is what the gun holds when first seen (it differs per
    // gun and is logged). A gun that does not look as expected is left alone; it never touches the other paths.
    void falloff_pass(const std::array<Block, kGuns.size()>& b)
    {
        if (!cfg_.falloff)
            return;
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (!(kGuns[i].batch > 0.0f) || fskip_[i] || b[i].data == 0)
                continue;
            const std::uint64_t at = b[i].data;
            Range r{};
            if (!get(at + kRange, r)) {
                fskip_[i] = true;
                say(true, "%s damage range is not readable, left alone", kGuns[i].name);
                continue;
            }
            if (fwritten_[i] == at && same(r[5], fours_[i]) && same(r[6], fours_[i])) {
                fstreak_[i].seen_ours();
                continue;
            }
            fstreak_[i].lost();
            if (r == Range{})
                continue; // not loaded yet
            bool shared = false;
            for (std::size_t j = 0; j < kGuns.size(); ++j)
                shared = shared || (j != i && b[j].data == at);
            if (!range_ok(r) || shared) {
                fskip_[i] = true;
                say(true, "%s damage range is not what was expected%s (%.2f %.2f %.2f %.2f %.2f %.3f %.3f %.2f), left alone",
                    kGuns[i].name, shared ? ", shared" : "", d(r[0]), d(r[1]), d(r[2]), d(r[3]), d(r[4]), d(r[5]),
                    d(r[6]), d(r[7]));
                continue;
            }
            const float want = end_factor(*cfg_.falloff, r[4]);
            if (r[5] >= want) {
                fskip_[i] = true;
                say(false, "%s damage range %.1f to %.1f m, %.3f left at the end: already enough, left alone",
                    kGuns[i].name, d(r[0]), d(r[4]), d(r[5]));
                continue;
            }
            if (fstreak_[i].rewrites >= kMaxWrites || !mem_.writable(at + kEndFactor, sizeof(float)) ||
                !mem_.writable(at + kEndFactor2, sizeof(float))) {
                fskip_[i] = true;
                say(true, "%s damage range is not writable or keeps being put back, giving up", kGuns[i].name);
                continue;
            }
            ++fwrites_[i];
            fstreak_[i].wrote();
            fstock_[i] = r[5];
            fours_[i] = want;
            fwritten_[i] = at;
            Range now{};
            bool held = mem_.write(at + kEndFactor, want);
            held = mem_.write(at + kEndFactor2, want) && held;
            held = get(at + kRange, now) && held && same(now[5], want) && same(now[6], want);
            if (!held) {
                fskip_[i] = true;
                bool back = mem_.write(at + kEndFactor, r[5]);
                back = mem_.write(at + kEndFactor2, r[5]) && back;
                if (back)
                    fwritten_[i] = 0;
                say(true, "%s damage range write did not hold; %s", kGuns[i].name,
                    back ? "stock value put back" : "could NOT put the stock value back");
                continue;
            }
            say(false, "%s damage range %.1f to %.1f m, left at the end %.3f -> %.3f, read back %.3f%s", kGuns[i].name,
                d(r[0]), d(r[4]), d(r[5]), d(want), d(now[5]), fwrites_[i] > 1 ? " (the game had reloaded it)" : "");
        }
    }

    void restore_falloff(Find list)
    {
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (fwritten_[i] == 0)
                continue;
            const std::uint64_t at = fwritten_[i];
            fwritten_[i] = 0;
            const Block t = find(kGuns[i].hash, list);
            Range r{};
            if (t.data != at || !get(at + kRange, r) || !same(r[5], fours_[i]) || !same(r[6], fours_[i])) {
                say(false, "%s damage range was reloaded or changed, nothing to restore", kGuns[i].name);
                continue;
            }
            bool ok = mem_.writable(at + kEndFactor, sizeof(float)) && mem_.writable(at + kEndFactor2, sizeof(float));
            ok = ok && mem_.write(at + kEndFactor, fstock_[i]);
            ok = ok && mem_.write(at + kEndFactor2, fstock_[i]);
            say(!ok, ok ? "%s damage range restored to %.3f" : "could not restore %s damage range %.3f", kGuns[i].name,
                d(fstock_[i]));
        }
    }

    void restore_pellets(Find list)
    {
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (pwritten_[i] == 0)
                continue;
            const std::uint64_t at = pwritten_[i];
            pwritten_[i] = 0;
            const Block t = find(kGuns[i].hash, list);
            if (!(t.data == at && t.batch_ok && cfg_.batch[i] && same(t.batch, *cfg_.batch[i]))) {
                say(false, "%s pellet data was reloaded or changed, nothing to restore", kGuns[i].name);
                continue;
            }
            const bool ok = mem_.writable(at + kBatchSpread, sizeof(float)) &&
                            mem_.write(at + kBatchSpread, kGuns[i].batch);
            say(!ok, ok ? "%s pellet spread restored to %.3f" : "could not restore %s pellet spread %.3f", kGuns[i].name,
                d(kGuns[i].batch));
        }
    }

    void restore_bursts(Find list)
    {
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            if (bwritten_[i] == 0)
                continue;
            const std::uint64_t at = bwritten_[i];
            bwritten_[i] = 0;
            const Block t = find(kGuns[i].hash, list);
            if (!(t.data == at && t.burst_ok && cfg_.burst[i] && t.burst == static_cast<std::uint32_t>(*cfg_.burst[i]) &&
                  t.pause == 0.0f)) {
                say(false, "%s burst data was reloaded or changed, nothing to restore", kGuns[i].name);
                continue;
            }
            const bool ok = mem_.writable(at + kBurstCount, sizeof(std::uint32_t)) &&
                            mem_.writable(at + kBurstPause, sizeof(float)) &&
                            mem_.write(at + kBurstPause, kGuns[i].pause) && mem_.write(at + kBurstCount, kGuns[i].burst);
            say(!ok, ok ? "%s burst restored to %u, pause %.3f" : "could not restore %s burst %u, pause %.3f",
                kGuns[i].name, static_cast<unsigned>(kGuns[i].burst), d(kGuns[i].pause));
        }
    }

    static double d(float x) { return static_cast<double>(x); }

    template <typename... A>
    void say(bool warn, const char* format, A... a)
    {
        std::array<char, 512> text{};
        constexpr std::string_view prefix = "gunstats: ";
        prefix.copy(text.data(), prefix.size());
        if constexpr (sizeof...(A) == 0)
            std::snprintf(text.data() + prefix.size(), text.size() - prefix.size(), "%s", format);
        else
            std::snprintf(text.data() + prefix.size(), text.size() - prefix.size(), format, a...);
        mem_.log(warn, text.data());
    }

    template <typename... A>
    void stop(const char* format, A... a)
    {
        stopped_ = true;
        say(true, format, a...);
    }

    template <typename... A>
    void pstop(const char* format, A... a)
    {
        pstopped_ = true;
        say(true, format, a...);
    }

    template <typename... A>
    void bstop(const char* format, A... a)
    {
        bstopped_ = true;
        say(true, format, a...);
    }

    template <typename T>
    bool get(std::uint64_t at, T& out)
    {
        return mem_.read(at, &out, sizeof(T));
    }

    // Writes the three values of one gun, reads them back, and puts all three stock if anything is off.
    void write_gun(std::size_t gun, const Block& t, const Triple& want)
    {
        const Triple stock = stock_of(gun);
        std::array<std::uint64_t, 3> at{};
        for (std::size_t k = 0; k < at.size(); ++k)
            at[k] = t.accuracy + kFields[kTuned[k]].offset;
        ++writes_[gun];
        streak_[gun].wrote();
        bool held = true;
        for (std::size_t k = 0; k < at.size(); ++k)
            held = mem_.write(at[k], want[k]) && held;
        Triple now{};
        for (std::size_t k = 0; k < at.size(); ++k)
            held = mem_.read(at[k], &now[k], sizeof(float)) && held;
        for (std::size_t k = 0; k < at.size(); ++k)
            held = held && same(now[k], want[k]);
        if (!held) {
            bool back = true;
            for (std::size_t k = 0; k < at.size(); ++k)
                back = mem_.write(at[k], stock[k]) && back;
            written_[gun] = back ? 0 : t.accuracy;
            return stop("%s write did not hold: spread %.3f (wanted %.3f), alt3 %.3f (wanted %.3f), aimError %.3f "
                        "(wanted %.3f); %s",
                        kGuns[gun].name, d(now[0]), d(want[0]), d(now[1]), d(want[1]), d(now[2]), d(want[2]),
                        back ? "stock values put back" : "could NOT put the stock values back");
        }
        written_[gun] = t.accuracy;
        say(false, "%s spread %.3f -> %.3f, read back %.3f; alt3 %.3f -> %.3f, read back %.3f; aimError %.3f -> %.3f, "
                   "read back %.3f%s",
            kGuns[gun].name, d(t.v[kSpr]), d(want[0]), d(now[0]), d(t.v[kAlt3]), d(want[1]), d(now[1]), d(t.v[kAim]),
            d(want[2]), d(now[2]), writes_[gun] > 1 ? " (the game had reloaded it)" : "");
    }

    // Writes one gun's pellet spread, reads it back, and puts stock back if it did not hold.
    void write_pellet(std::size_t gun, const Block& t, float want)
    {
        const std::uint64_t at = t.data + kBatchSpread;
        ++pwrites_[gun];
        pstreak_[gun].wrote();
        float now = 0.0f;
        bool held = mem_.write(at, want);
        held = mem_.read(at, &now, sizeof(float)) && held;
        held = held && same(now, want);
        if (!held) {
            const bool back = mem_.write(at, kGuns[gun].batch);
            pwritten_[gun] = back ? 0 : t.data;
            return pstop("%s pellet write did not hold: pellet spread %.3f (wanted %.3f); %s", kGuns[gun].name, d(now),
                         d(want), back ? "stock value put back" : "could NOT put the stock value back");
        }
        pwritten_[gun] = t.data;
        say(false, "%s pellet spread %.3f -> %.3f, read back %.3f%s", kGuns[gun].name, d(t.batch), d(want), d(now),
            pwrites_[gun] > 1 ? " (the game had reloaded it)" : "");
    }

    // Writes one gun's burst (pause first, then the count), reads both back, and puts both stock if either is off.
    void write_burst(std::size_t gun, const Block& t, std::uint32_t want)
    {
        const std::uint64_t at_count = t.data + kBurstCount, at_pause = t.data + kBurstPause;
        ++bwrites_[gun];
        bstreak_[gun].wrote();
        std::uint32_t count = 0;
        float pause = 0.0f;
        bool held = mem_.write(at_pause, 0.0f);
        held = mem_.write(at_count, want) && held;
        held = mem_.read(at_count, &count, sizeof(count)) && held;
        held = mem_.read(at_pause, &pause, sizeof(pause)) && held;
        held = held && count == want && pause == 0.0f;
        if (!held) {
            bool back = mem_.write(at_pause, kGuns[gun].pause);
            back = mem_.write(at_count, kGuns[gun].burst) && back;
            bwritten_[gun] = back ? 0 : t.data;
            return bstop("%s burst write did not hold: burst %u (wanted %u), pause %.3f (wanted 0.000); %s",
                         kGuns[gun].name, static_cast<unsigned>(count), static_cast<unsigned>(want), d(pause),
                         back ? "stock values put back" : "could NOT put the stock values back");
        }
        bwritten_[gun] = t.data;
        say(false, "%s burst %u -> %u, pause %.3f -> %.3f, read back %u / %.3f%s", kGuns[gun].name,
            static_cast<unsigned>(t.burst), static_cast<unsigned>(want), d(t.pause), 0.0, static_cast<unsigned>(count),
            d(pause), bwrites_[gun] > 1 ? " (the game had reloaded it)" : "");
    }

    bool build_matches()
    {
        std::uint16_t mz = 0;
        std::uint32_t pe = 0, sig = 0, stamp = 0, size = 0;
        if (!get(base_, mz) || mz != 0x5A4D || !get(base_ + 0x3C, pe) || pe > 0x1000 || !get(base_ + pe, sig) ||
            sig != 0x4550 || !get(base_ + pe + 8, stamp) || !get(base_ + pe + 24 + 56, size) || stamp != kTimestamp ||
            size != kImageSize)
            return false;
        for (const Code& c : kCode) {
            std::array<std::uint8_t, 30> have{};
            if (!get(base_ + c.rva, have) || have != c.bytes)
                return false;
        }
        return true;
    }

    // Copies the game's weapon list once per check: entry offsets and their hashes.
    Find load_list()
    {
        std::uint64_t manager = 0, list = 0;
        count_ = 0;
        if (!get(base_ + kSpecManager, manager) || !get(base_ + kHeapBase, heap_))
            return Find::Bad;
        if (manager == 0 || heap_ == 0)
            return Find::NotLoaded;
        std::uint32_t count = 0;
        if (!get(manager + kManagerCount, count) || !get(manager + kManagerList, list) || count > kMaxSpecs)
            return Find::Bad;
        if (count == 0 || list == 0)
            return Find::NotLoaded;
        if (!mem_.read(list, items_.data(), sizeof(std::uint32_t) * count))
            return Find::Bad;
        for (std::uint32_t i = 0; i < count; ++i) {
            hashes_[i] = 0;
            if (items_[i] != 0 && !get(heap_ + items_[i] + kHash, hashes_[i]))
                return Find::Bad;
        }
        count_ = count;
        return Find::Ok;
    }

    Block find(std::uint32_t hash, Find list)
    {
        Block b;
        b.find = list;
        b.why = list == Find::Bad ? "weapon list is not readable" : "weapon list is empty";
        if (list != Find::Ok)
            return b;
        const auto fail = [&b](Find f, const char* why) {
            b.find = f;
            b.why = why;
            return b;
        };
        std::uint64_t spec = 0;
        for (std::uint32_t i = 0; i < count_ && spec == 0; ++i)
            if (items_[i] != 0 && hashes_[i] == hash)
                spec = heap_ + items_[i];
        if (spec == 0)
            return fail(Find::NotLoaded, "not in the weapon list");
        if (!get(spec + kSpecInfo, b.info))
            return fail(Find::Bad, "weapon entry is not readable");
        if (b.info == 0)
            return fail(Find::NotLoaded, "no weapon info yet");
        std::uint64_t data = 0;
        if (!get(b.info + kInfoData, data) || !get(b.info + kInfoAccuracy, b.accuracy) ||
            !get(b.info + kInfoAccuracy2, b.accuracy2))
            return fail(Find::Bad, "weapon info is not readable");
        if (data != 0) { // the pellet and burst paths read this too, and their trouble never fails the accuracy path
            b.data = data;
            b.batch_ok = get(data + kBatchSpread, b.batch);
            b.burst_ok = get(data + kBurstCount, b.burst) && get(data + kBurstPause, b.pause);
        }
        if (data == 0 || b.accuracy == 0 || b.accuracy == base_ + kAccuracyDefault)
            return fail(Find::NotLoaded, "no accuracy data yet");
        std::uint64_t vtable = 0;
        std::uint32_t want = 0;
        if (!get(data + kDataAccuracyHash, want) || !get(b.accuracy, vtable) || !get(b.accuracy + kHash, b.hash))
            return fail(Find::Bad, "accuracy data is not readable");
        if (vtable != base_ + kAccuracyVtable || want != b.hash)
            return fail(Find::Bad, "accuracy data is not what was expected");
        for (std::size_t i = 0; i < kFields.size(); ++i)
            if (!get(b.accuracy + kFields[i].offset, b.v[i]))
                return fail(Find::Bad, "accuracy data is not readable");
        b.find = Find::Ok;
        return b;
    }

    void log_gun(std::size_t gun, const Block& b)
    {
        const char* name = kGuns[gun].name;
        std::array<char, 320> line{};
        int n = 0;
        for (std::size_t i = 0; i < kFields.size() && n >= 0 && static_cast<std::size_t>(n) < line.size(); ++i)
            n += std::snprintf(line.data() + n, line.size() - static_cast<std::size_t>(n), " %s %.3f", kFields[i].name,
                               d(b.v[i]));
        std::array<char, 40> batch{};
        if (kGuns[gun].batch > 0.0f) {
            if (b.batch_ok)
                std::snprintf(batch.data(), batch.size(), " batch %.3f", d(b.batch));
            else
                std::snprintf(batch.data(), batch.size(), " batch unreadable");
        }
        std::array<char, 48> burst{};
        if (kGuns[gun].burst > 0) {
            if (b.burst_ok)
                std::snprintf(burst.data(), burst.size(), " burst %u pause %.3f", static_cast<unsigned>(b.burst),
                              d(b.pause));
            else
                std::snprintf(burst.data(), burst.size(), " burst unreadable");
        }
        say(false, "%s: block %08X%s,%s%s%s", name, b.hash, b.accuracy2 == b.accuracy ? " (also second)" : "",
            line.data(), batch.data(), burst.data());
    }

    // Does another gun point at this gun's block? Entries of the same gun (same CWeaponInfo) are fine.
    bool sharing_ok(std::size_t gun, const Block& t)
    {
        int same_gun = 0, others = 0;
        std::array<std::uint32_t, 4> who{};
        for (std::uint32_t i = 0; i < count_; ++i) {
            const std::uint32_t item = items_[i];
            std::uint64_t info = 0, a = 0, a2 = 0;
            if (item != 0 && (!get(heap_ + item + kSpecInfo, info) ||
                              (info != 0 && (!get(info + kInfoAccuracy, a) || !get(info + kInfoAccuracy2, a2))))) {
                stop("weapon list entry %u is not readable, nothing written", i);
                return false;
            }
            if (info == 0 || (a != t.accuracy && a2 != t.accuracy))
                continue;
            if (info == t.info) {
                ++same_gun;
                continue;
            }
            if (others < static_cast<int>(who.size()))
                who[static_cast<std::size_t>(others)] = hashes_[i];
            ++others;
        }
        if (others != 0)
            say(true, "%s block is used by %d entries of this gun and %d others (%08X %08X %08X %08X)",
                kGuns[gun].name, same_gun, others, who[0], who[1], who[2], who[3]);
        if (others == 0 || cfg_.allow_shared)
            return true;
        stop("other guns share the %s block, nothing written (allow_shared = 1 writes anyway)", kGuns[gun].name);
        return false;
    }

    Mem& mem_;
    std::uint64_t base_;
    Config cfg_;
    bool build_ok_ = false, stopped_ = false, logged_ = false;
    int waits_ = 0, pwaits_ = 0, bwaits_ = 0;
    bool pstopped_ = false, bstopped_ = false;
    std::array<int, kGuns.size()> writes_{}, pwrites_{}, bwrites_{}; // totals, never reset
    std::array<Streak, kGuns.size()> streak_{}, pstreak_{}, bstreak_{}; // what the cap looks at
    std::uint64_t heap_ = 0;
    std::uint32_t count_ = 0;
    std::array<std::uint32_t, kMaxSpecs> items_{}, hashes_{};
    std::array<std::uint64_t, kGuns.size()> written_{}; // per gun: the accuracy block that holds our values
    std::array<std::uint64_t, kGuns.size()> pwritten_{}; // per gun: the weapon data that holds our pellet spread
    std::array<std::uint64_t, kGuns.size()> bwritten_{}; // per gun: the weapon data that holds our burst
    std::array<int, kGuns.size()> fwrites_{};
    std::array<Streak, kGuns.size()> fstreak_{};
    std::array<bool, kGuns.size()> fskip_{};
    std::array<float, kGuns.size()> fstock_{}, fours_{};
    std::array<std::uint64_t, kGuns.size()> fwritten_{}; // per gun: the weapon data that holds our damage range
};

} // namespace gunstats
