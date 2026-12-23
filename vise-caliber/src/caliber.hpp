// vise-caliber core: gun table, multiplier maths and ini parsing. No Windows or game calls, so tests can use it.
#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace caliber {

enum class Class : std::uint8_t { Pistol, Revolver, Smg, Rifle, Sniper, MachineGun, Shotgun };

// Cartridges, weakest first. `target` is the wanted damage per bullet in stat-card points: 3.5 * sqrt(E / 519), where
// E is a typical muzzle energy in joules and 519 J is 9 mm, rounded to 0.1. The square root only fits real energies
// into game damage. 5.56x45 lands just below .50 AE. Energies vary by load.
// Sources: military-history.fandom.com/wiki/Muzzle_energy; for .380, 5.7x28, 9 mm from a 17 inch barrel, 6.5 Creedmoor
// and .338 Lapua the English Wikipedia page of the cartridge.
enum class Cal : std::uint8_t {
    Lr22, Acp380, Buck12, Special38, Mm9, Mm57, Acp45, Mm9Carbine, Magnum357, Magnum44, Ae50,
    Nato556, Soviet762, Creedmoor65, Nato762, Lapua338, Bmg50, Count
};

struct CalInfo {
    const char* name;
    int joules;
    float target;
};

inline constexpr std::array<CalInfo, static_cast<std::size_t>(Cal::Count)> kCalibers = {{
    {".22 LR", 159, 1.9f},
    {".380 ACP", 275, 2.5f},
    {"12 gauge pellet", 300, 2.7f}, // one 00 pellet: a 2400 J load over 8 pellets (estimate)
    {".38 Special", 300, 2.7f},
    {"9 mm", 519, 3.5f},
    {"5.7x28", 515, 3.5f},
    {".45 ACP", 564, 3.6f},
    {"9 mm carbine", 675, 4.0f},
    {".357 Magnum", 750, 4.2f},
    {".44 Magnum", 1400, 5.7f},
    {".50 AE", 2000, 6.9f},
    {"5.56x45", 1796, 6.5f},
    {"7.62x39", 2070, 7.0f},
    {"6.5 Creedmoor", 3095, 8.5f},
    {".308 / 7.62x51", 3799, 9.5f},
    {".338 Lapua", 6871, 12.7f},
    {".50 BMG", 15037, 18.8f},
}};

// The game's own base damage for one stat-card point: puts 9 mm at 21, close to the stock 9 mm pistols (23 to 30).
inline constexpr float kBasePerPoint = 6.0f;

struct Gun {
    std::uint32_t hash; // JOAAT of the weaponspec_* name: what PED::_SET_DAMAGE_MODIFIER_FOR_WEAPON looks up
    const char* name;   // in-game name, also the ini key
    Class cls;
    Cal cal;
    float stock;        // base damage in the game's weapon metadata
};

inline constexpr std::array kGuns = {
    Gun{0xA0F6D6A7u, "Scorpio Nipper .38", Class::Pistol, Cal::Acp380, 20.0f},
    Gun{0x362C337Eu, "Girardi ES9", Class::Pistol, Cal::Mm9, 23.0f},
    Gun{0xB46F4EFEu, "Girardi ES18", Class::Pistol, Cal::Mm9, 23.0f},
    Gun{0x5875B5DCu, "Klose K17", Class::Pistol, Cal::Mm9, 25.0f},
    Gun{0x58A6DAA2u, "Klose K17 MCD", Class::Pistol, Cal::Mm9, 25.0f},
    Gun{0x9FCAD864u, "Schlamm DRX", Class::Pistol, Cal::Mm9, 30.0f},
    Gun{0x63701876u, "Duke 1922", Class::Pistol, Cal::Acp45, 40.0f},
    Gun{0x29EB8AE0u, "Fairview Kalinga .50", Class::Pistol, Cal::Ae50, 60.0f},
    Gun{0x7F0243FEu, "Pistol", Class::Pistol, Cal::Ae50, 60.0f}, // unnamed variant of the Kalinga

    Gun{0x40C2BFB8u, "Wortham WCR1", Class::Revolver, Cal::Special38, 25.0f},
    Gun{0xB0942FB7u, "Hawk & Little .38", Class::Revolver, Cal::Special38, 35.0f},
    Gun{0x63900E61u, "Duke Mustang .357", Class::Revolver, Cal::Magnum357, 45.0f},
    Gun{0x796A1F2Au, "Hawk & Little Morgan", Class::Revolver, Cal::Magnum44, 50.0f},
    Gun{0xA96D4140u, "Scorpio Akulus", Class::Revolver, Cal::Magnum44, 55.0f},

    Gun{0x241C85A2u, "Wortham W-10", Class::Smg, Cal::Mm9, 16.0f},
    Gun{0x3B209582u, "Deever Tech DSG", Class::Smg, Cal::Mm9, 16.0f},
    Gun{0x5EA6E528u, "BZI Vatra", Class::Smg, Cal::Mm9, 18.0f},
    Gun{0x817F229Bu, "Zhang Wu Type 9", Class::Smg, Cal::Mm9, 18.0f},
    Gun{0x42A2194Au, "Schlamm DW-9", Class::Smg, Cal::Mm9, 22.0f},
    Gun{0x9B877501u, "Vom Feuer VF5", Class::Smg, Cal::Mm9, 22.0f},
    Gun{0xEDDA1BF8u, "Vom Feuer VF5C", Class::Smg, Cal::Mm9, 22.0f},
    Gun{0x78F78BADu, "AdB PD-90", Class::Smg, Cal::Mm57, 26.0f},

    Gun{0x5694B416u, "Wortham W-22", Class::Rifle, Cal::Lr22, 14.0f},
    Gun{0xE685E32Fu, "Hawk & Little Mediator", Class::Rifle, Cal::Mm9Carbine, 27.0f},
    Gun{0x298D4E30u, "Duke 556", Class::Rifle, Cal::Nato556, 22.0f},
    Gun{0xB371B958u, "Vom Feuer VF-G1", Class::Rifle, Cal::Nato556, 22.0f},
    Gun{0xA13BCF8Eu, "Assault Rifle", Class::Rifle, Cal::Nato556, 22.0f}, // unnamed variant of the VF-G1
    Gun{0x1CDD313Eu, "Hillinger Heathen", Class::Rifle, Cal::Nato556, 30.0f},
    Gun{0x77080F3Eu, "Wortham W-14", Class::Rifle, Cal::Nato556, 30.0f},
    Gun{0x5DD5E66Du, "Kozlov KZ-59", Class::Rifle, Cal::Soviet762, 20.0f},
    Gun{0x01B42DD9u, "Kozlov Hind", Class::Rifle, Cal::Soviet762, 20.0f},
    Gun{0xD20C3144u, "AdB FRA", Class::Rifle, Cal::Nato762, 26.0f},
    Gun{0xACBF3E81u, "Hillinger M306", Class::Rifle, Cal::Nato762, 35.0f},
    Gun{0xCF339C0Du, "Hillinger M306 TMR", Class::Rifle, Cal::Nato762, 35.0f},

    Gun{0x13A8DC79u, "Fortune & Son Laird 350", Class::Sniper, Cal::Creedmoor65, 70.0f},
    Gun{0x3DB03763u, "Shrewsbury SM-69", Class::Sniper, Cal::Nato762, 70.0f},
    Gun{0xC4E9D4EDu, "Shrewsbury SMS-01", Class::Sniper, Cal::Nato762, 70.0f},
    Gun{0x2F824957u, "Fairview FF-SR", Class::Sniper, Cal::Lapua338, 120.0f},
    Gun{0xF6F083A9u, "Fairview FF-50", Class::Sniper, Cal::Bmg50, 120.0f},

    Gun{0xD1882243u, "AdB M350", Class::MachineGun, Cal::Nato556, 55.0f},
    Gun{0xF2FB85F4u, "Goodwin LMG 6", Class::MachineGun, Cal::Nato762, 65.0f},

    // The damage of a shotgun counts per pellet.
    Gun{0xE33BF980u, "Shotgun", Class::Shotgun, Cal::Buck12, 27.0f}, // unnamed variant of the Comshot 12
    Gun{0x8A47693Cu, "Goodwin Comshot 12", Class::Shotgun, Cal::Buck12, 27.0f},
    Gun{0x62315124u, "Kozlov KVGA-12", Class::Shotgun, Cal::Buck12, 21.0f},
    Gun{0xA4C51AAEu, "Girardi Super400", Class::Shotgun, Cal::Buck12, 21.0f},
    Gun{0x2E40179Cu, "Girardi AZ1200", Class::Shotgun, Cal::Buck12, 21.0f},
    Gun{0x218CBD7Du, "Girardi Verro", Class::Shotgun, Cal::Buck12, 21.0f},
    Gun{0x6EE185ACu, "Mason & Keen Longshot", Class::Shotgun, Cal::Buck12, 30.0f},
    Gun{0xDD26FA33u, "Mason & Keen Shortstraw", Class::Shotgun, Cal::Buck12, 30.0f},
    Gun{0xF238661Cu, "Fortune & Son Moreland 850", Class::Shotgun, Cal::Buck12, 18.0f},
    Gun{0x73C0E6BDu, "Fortune & Son Gorse 425", Class::Shotgun, Cal::Buck12, 18.0f},
    Gun{0x3A7F4DE1u, "Shrewsbury Drifter", Class::Shotgun, Cal::Buck12, 30.0f},
    Gun{0xF6A49C8Cu, "Shrewsbury Hobo", Class::Shotgun, Cal::Buck12, 30.0f},
};

inline constexpr std::size_t kGunCount = kGuns.size();
inline constexpr float kMinMult = 0.1f;
inline constexpr float kMaxMult = 10.0f;

[[nodiscard]] constexpr const CalInfo& info(Cal c) noexcept { return kCalibers[static_cast<std::size_t>(c)]; }

// target / stock, rounded to 2 decimals so it equals the number printed in the ini.
[[nodiscard]] constexpr float default_mult(const Gun& g) noexcept
{
    const float exact = info(g.cal).target * kBasePerPoint / g.stock;
    return static_cast<float>(static_cast<int>(exact * 100.0f + 0.5f)) / 100.0f;
}

// strength 0 = stock, 1 = the full multiplier, straight line in between.
[[nodiscard]] constexpr float blend(float mult, float strength) noexcept { return 1.0f + (mult - 1.0f) * strength; }

struct Config {
    bool enabled = true;
    bool enemies = false;
    float strength = 1.0f;
    std::array<float, kGunCount> mult{}; // per gun, before strength
    int bad_lines = 0;                   // lines that were not understood; they leave the default in place

    constexpr Config() noexcept
    {
        for (std::size_t i = 0; i < kGunCount; ++i)
            mult[i] = default_mult(kGuns[i]);
    }
    [[nodiscard]] float effective(std::size_t i) const noexcept { return enabled ? blend(mult[i], strength) : 1.0f; }
};

[[nodiscard]] constexpr int find_gun(std::uint32_t hash) noexcept
{
    for (std::size_t i = 0; i < kGunCount; ++i)
        if (kGuns[i].hash == hash)
            return static_cast<int>(i);
    return -1;
}

namespace detail {

[[nodiscard]] constexpr std::string_view trim(std::string_view s) noexcept
{
    constexpr std::string_view ws = " \t\r\n";
    const auto a = s.find_first_not_of(ws);
    if (a == std::string_view::npos)
        return {};
    return s.substr(a, s.find_last_not_of(ws) - a + 1);
}

[[nodiscard]] constexpr bool iequals(std::string_view a, std::string_view b) noexcept
{
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return low(x) == low(y); });
}

// The whole text must be one finite number. from_chars ignores the locale, so "1.5" works on every Windows language.
[[nodiscard]] inline bool number(std::string_view s, float& out) noexcept
{
    float v = 0.0f;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || end != s.data() + s.size() || !std::isfinite(v))
        return false;
    out = v;
    return true;
}

} // namespace detail

// [caliber] enabled, strength, enemies    [guns] <in-game name> = <multiplier>    ; or # starts a comment.
// Older inis may still have `accuracy` in [caliber] and a [spread] section: both are ignored without counting as bad.
[[nodiscard]] inline Config parse_ini(std::string_view text) noexcept
{
    Config cfg;
    enum class Section { None, Main, Guns, Ignored } section = Section::None;
    if (text.starts_with("\xEF\xBB\xBF"))
        text.remove_prefix(3);
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
        line = detail::trim(line.substr(0, line.find_first_of(";#")));
        if (line.empty())
            continue;
        if (line.front() == '[') {
            section = detail::iequals(line, "[caliber]") ? Section::Main
                      : detail::iequals(line, "[guns]")  ? Section::Guns
                      : detail::iequals(line, "[spread]") ? Section::Ignored
                                                          : Section::None;
            continue;
        }
        if (section == Section::Ignored)
            continue;
        const auto eq = line.find('=');
        if (section == Section::Main && eq != std::string_view::npos &&
            detail::iequals(detail::trim(line.substr(0, eq)), "accuracy"))
            continue; // removed feature, old inis may still have the key
        float v = 0.0f;
        if (section == Section::None || eq == std::string_view::npos ||
            !detail::number(detail::trim(line.substr(eq + 1)), v)) {
            ++cfg.bad_lines;
            continue;
        }
        const std::string_view key = detail::trim(line.substr(0, eq));
        if (section == Section::Main) {
            if (detail::iequals(key, "enabled"))
                cfg.enabled = v != 0.0f;
            else if (detail::iequals(key, "enemies"))
                cfg.enemies = v != 0.0f;
            else if (detail::iequals(key, "strength"))
                cfg.strength = std::clamp(v, 0.0f, 1.0f);
            else
                ++cfg.bad_lines;
            continue;
        }
        const auto gun = std::find_if(kGuns.begin(), kGuns.end(),
                                      [&](const Gun& g) { return detail::iequals(key, g.name); });
        if (gun == kGuns.end() || v <= 0.0f)
            ++cfg.bad_lines;
        else
            cfg.mult[static_cast<std::size_t>(gun - kGuns.begin())] = std::clamp(v, kMinMult, kMaxMult);
    }
    return cfg;
}

// Script array that PED::GET_PED_NEARBY_PEDS returns: u32 count +0x08, u32 capacity +0x0C, u32 element size +0x10,
// 16-byte handles from +0x28 (VISE docs/re-deep/entity-lifecycle-1.0.2.1.md). Anything else is refused.
inline constexpr std::size_t kMaxNearby = 32;
inline constexpr std::size_t kArrayHeader = 0x28;

[[nodiscard]] constexpr bool array_header_ok(std::uint32_t count, std::uint32_t capacity, std::uint32_t elem) noexcept
{
    return elem == 16u && count <= kMaxNearby && capacity >= count && capacity <= 1024u;
}

} // namespace caliber
