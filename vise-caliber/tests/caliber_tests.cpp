// Offline tests: hashes, multiplier maths, ordering rule, ini parsing, and the shipped ini against the built-in table.
// "--print-ini" writes the [guns] lines, "--print-table" the stock -> new table.
#include "../src/caliber.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

using namespace caliber;

static int failures = 0;
static int checks = 0;
static void check(bool ok, int line, const char* what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), __LINE__, #x)

static bool close_to(float a, float b) { return std::fabs(a - b) < 0.0005f; }
static float damage(const Config& c, std::size_t i) { return kGuns[i].stock * c.effective(i); }
static std::size_t at(std::string_view name)
{
    for (std::size_t i = 0; i < kGunCount; ++i)
        if (name == kGuns[i].name)
            return i;
    check(false, __LINE__, "unknown gun name");
    return 0;
}

static std::uint32_t joaat(std::string_view s)
{
    std::uint32_t h = 0;
    for (const char c : s) {
        h += static_cast<unsigned char>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

static float target(std::size_t i) { return info(kGuns[i].cal).target; }

// Every rifle, sniper and machine gun above every pistol, revolver and SMG. Apart: the .22 rifle, the 9 mm carbine,
// and 5.56 against .50 AE, which has slightly more muzzle energy.
static int longgun_rule_breaks(const Config& c)
{
    int breaks = 0;
    for (std::size_t r = 0; r < kGunCount; ++r) {
        const bool longgun = kGuns[r].cls >= Class::Rifle && kGuns[r].cal >= Cal::Nato556;
        for (std::size_t p = 0; longgun && p < kGunCount; ++p)
            if (kGuns[p].cls < Class::Rifle && !(kGuns[r].cal == Cal::Nato556 && kGuns[p].cal == Cal::Ae50) &&
                damage(c, r) <= damage(c, p))
                ++breaks;
    }
    return breaks;
}

// Over all guns: a higher target hits harder, the same target hits the same (within 2-decimal rounding).
static int caliber_rule_breaks(const Config& c)
{
    int breaks = 0;
    for (std::size_t a = 0; a < kGunCount; ++a)
        for (std::size_t b = 0; b < kGunCount; ++b) {
            if (target(a) < target(b) && damage(c, a) >= damage(c, b))
                ++breaks;
            if (target(a) == target(b) && std::fabs(damage(c, a) - damage(c, b)) > 0.5f)
                ++breaks;
        }
    return breaks;
}

static void test_table()
{
    const std::pair<const char*, const char*> names[] = {
        {"Scorpio Nipper .38", "weaponspec_pistol_civilian_default"},
        {"Girardi ES9", "weaponspec_pistol_military_default"},
        {"Girardi ES18", "weaponspec_pistol_military_burst"},
        {"Klose K17", "weaponspec_pistol_polymer_default"},
        {"Klose K17 MCD", "weaponspec_pistol_polymer_auto"},
        {"Schlamm DRX", "weaponspec_pistol_tactical_default"},
        {"Duke 1922", "weaponspec_pistol_service_default"},
        {"Fairview Kalinga .50", "weaponspec_pistol_fiftycal_default"},
        {"Wortham WCR1", "weaponspec_revolver_compact_default"},
        {"Hawk & Little .38", "weaponspec_revolver_civilian_default"},
        {"Duke Mustang .357", "weaponspec_revolver_magnum_default"},
        {"Hawk & Little Morgan", "weaponspec_revolver_long_default"},
        {"Scorpio Akulus", "weaponspec_revolver_heavy_default"},
        {"Wortham W-10", "weaponspec_smg_micro_default"},
        {"Deever Tech DSG", "weaponspec_smg_tactical_default"},
        {"BZI Vatra", "weaponspec_smg_heavy_default"},
        {"Zhang Wu Type 9", "weaponspec_smg_machine_default"},
        {"Schlamm DW-9", "weaponspec_smg_combatpdw_default"},
        {"Vom Feuer VF5", "weaponspec_smg_compact_default"},
        {"Vom Feuer VF5C", "weaponspec_smg_compact_short"},
        {"AdB PD-90", "weaponspec_smg_assault_default"},
        {"Wortham W-22", "weaponspec_tacrifle_sporting_default"},
        {"Hawk & Little Mediator", "weaponspec_tacrifle_carbine_default"},
        {"Duke 556", "weaponspec_autorifle_carbine_default"},
        {"Vom Feuer VF-G1", "weaponspec_autorifle_special_default"},
        {"Hillinger Heathen", "weaponspec_autorifle_bullpup_default"},
        {"Wortham W-14", "weaponspec_tacrifle_hunting_default"},
        {"Kozlov KZ-59", "weaponspec_autorifle_assault_default"},
        {"Kozlov Hind", "weaponspec_autorifle_assault_short"},
        {"AdB FRA", "weaponspec_autorifle_battle_default"},
        {"Hillinger M306", "weaponspec_tacrifle_marksman_default"},
        {"Hillinger M306 TMR", "weaponspec_tacrifle_marksman_adv"},
        {"Fortune & Son Laird 350", "weaponspec_sniper_country_default"},
        {"Shrewsbury SM-69", "weaponspec_sniper_hunter_default"},
        {"Shrewsbury SMS-01", "weaponspec_sniper_hunter_adv"},
        {"Fairview FF-SR", "weaponspec_sniper_service_default"},
        {"Fairview FF-50", "weaponspec_sniper_heavy_default"},
        {"AdB M350", "weaponspec_heavy_combatmg_default"},
        {"Goodwin LMG 6", "weaponspec_heavy_gpmg_default"},
        {"Goodwin Comshot 12", "weaponspec_shotgun_assault_default"},
        {"Kozlov KVGA-12", "weaponspec_shotgun_auto_default"},
        {"Girardi Super400", "weaponspec_shotgun_combat_default"},
        {"Girardi AZ1200", "weaponspec_shotgun_semiauto_default"},
        {"Girardi Verro", "weaponspec_shotgun_semiauto_short"},
        {"Mason & Keen Longshot", "weaponspec_shotgun_double_default"},
        {"Mason & Keen Shortstraw", "weaponspec_shotgun_double_short"},
        {"Fortune & Son Moreland 850", "weaponspec_shotgun_pumpaction_default"},
        {"Fortune & Son Gorse 425", "weaponspec_shotgun_pumpaction_short"},
        {"Shrewsbury Drifter", "weaponspec_shotgun_sbs_default"},
        {"Shrewsbury Hobo", "weaponspec_shotgun_sbs_short"},
    };
    CHECK(std::size(names) + 3 == kGunCount); // "Pistol", "Assault Rifle" and "Shotgun" have no known spec name
    for (const auto& [gun, spec] : names)
        check(kGuns[at(gun)].hash == joaat(spec), __LINE__, spec);
    for (std::size_t i = 0; i < kGunCount; ++i) {
        CHECK(kGuns[i].stock > 0.0f);
        CHECK(find_gun(kGuns[i].hash) == static_cast<int>(i)); // no duplicate hash
        CHECK(at(kGuns[i].name) == i);                         // no duplicate name
        CHECK(default_mult(kGuns[i]) >= kMinMult && default_mult(kGuns[i]) <= kMaxMult);
    }
    // Left alone: launcher, stun gun, flare gun, unknown.
    for (const std::uint32_t h : {0x1FEF3CBDu, 0xF591E1D5u, 0xCECD88ABu, 0u, 0x12345678u})
        CHECK(find_gun(h) == -1);
}

static void test_maths()
{
    CHECK(close_to(blend(2.0f, 0.0f), 1.0f) && close_to(blend(2.0f, 1.0f), 2.0f) && close_to(blend(2.0f, 0.5f), 1.5f));
    CHECK(close_to(blend(0.5f, 0.5f), 0.75f));
    CHECK(close_to(default_mult(kGuns[at("Duke 556")]), 1.77f));  // 39 / 22
    CHECK(close_to(default_mult(kGuns[at("Duke 1922")]), 0.54f)); // 21.6 / 40
    Config off;
    off.enabled = false;
    for (std::size_t i = 0; i < kGunCount; ++i)
        CHECK(off.effective(i) == 1.0f);
}

static void test_order()
{
    // Strictly rising with muzzle energy.
    const Cal chain[] = {Cal::Lr22, Cal::Special38, Cal::Mm9, Cal::Acp45, Cal::Magnum357, Cal::Magnum44, Cal::Nato556,
                         Cal::Ae50, Cal::Soviet762, Cal::Nato762, Cal::Bmg50};
    for (std::size_t i = 1; i < std::size(chain); ++i)
        CHECK(info(chain[i - 1]).target < info(chain[i]).target);
    for (std::size_t i = 0; i < kCalibers.size(); ++i) {
        const float formula = std::round(35.0f * std::sqrt(static_cast<float>(kCalibers[i].joules) / 519.0f)) / 10.0f;
        check(close_to(kCalibers[i].target, formula), __LINE__,
              kCalibers[i].name);
    }
    const Config full;
    CHECK(longgun_rule_breaks(full) == 0);
    CHECK(caliber_rule_breaks(full) == 0);
    Config stock;
    stock.strength = 0.0f;
    CHECK(longgun_rule_breaks(stock) > 0); // the stock game breaks the rule, so the check really measures something
    CHECK(caliber_rule_breaks(stock) > 0);
}

// Old inis still have `accuracy` and a [spread] section: they must load quietly and change nothing.
static void test_old_ini()
{
    const Config def;
    const Config c = parse_ini("[caliber]\nenabled=1\naccuracy=1\nAccuracy = abc\nstrength=1.0\nenemies=0\n"
                               "[spread]\npistol=1.0\nRIFLE_556=0.30\nlmg=9\nsmg=-1\nno_such_group=x\nnot a line\n"
                               "[guns]\nDuke 556 = 2.0\n");
    CHECK(c.bad_lines == 0 && c.enabled && !c.enemies && close_to(c.strength, 1.0f));
    for (std::size_t i = 0; i < kGunCount; ++i)
        CHECK(close_to(c.mult[i], i == at("Duke 556") ? 2.0f : def.mult[i]));
    const Config only = parse_ini("[caliber]\naccuracy=1\n[spread]\nrifle_556=0.30\n");
    CHECK(only.bad_lines == 0 && only.enabled && !only.enemies && close_to(only.strength, 1.0f));
    for (std::size_t i = 0; i < kGunCount; ++i)
        CHECK(only.mult[i] == def.mult[i]);
}

static void test_ini()
{
    CHECK(parse_ini("").bad_lines == 0 && parse_ini("").enabled);
    const Config c = parse_ini("\xEF\xBB\xBF; note\r\n[Caliber]\r\nenabled = 1 ; on\r\nSTRENGTH=0.5\r\nenemies=0\r\n\r\n"
                               "[guns]\r\nduke 556 = 2.0 ; 5.56\r\nHawk & Little .38=0.4 # x\r\nGirardi ES9 = 99");
    CHECK(c.bad_lines == 0 && c.enabled && !c.enemies && close_to(c.strength, 0.5f));
    CHECK(close_to(c.mult[at("Duke 556")], 2.0f) && close_to(c.effective(at("Duke 556")), 1.5f));
    CHECK(close_to(c.mult[at("Hawk & Little .38")], 0.4f));
    CHECK(close_to(c.mult[at("Girardi ES9")], kMaxMult)); // clamped
    CHECK(close_to(c.mult[at("Klose K17")], default_mult(kGuns[at("Klose K17")]))); // absent: default
    CHECK(!parse_ini("[caliber]\nenabled=0").enabled);
    CHECK(close_to(parse_ini("[caliber]\nstrength=7").strength, 1.0f));
    CHECK(close_to(parse_ini("[caliber]\nstrength=-1").strength, 0.0f));
    const Config bad = parse_ini("[guns]\nNo Such Gun=2\nDuke 556=abc\nDuke 556=1.5x\nDuke 556=nan\nDuke 556=-1\n"
                                 "Duke 556=0\nDuke 556\nDuke 556=\n[caliber]\ntypo=1\nstrength=inf\n[other]\nx=1");
    CHECK(bad.bad_lines == 11);
    CHECK(close_to(bad.mult[at("Duke 556")], 1.77f) && close_to(bad.strength, 1.0f));
}

static void test_array_header()
{
    CHECK(array_header_ok(0, 32, 16) && array_header_ok(17, 32, 16) && array_header_ok(32, 32, 16));
    CHECK(!array_header_ok(33, 64, 16) && !array_header_ok(5, 4, 16) && !array_header_ok(5, 32, 8));
    CHECK(!array_header_ok(5, 0xFFFFFFFFu, 16));
}

static void test_shipped_ini(const char* path)
{
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const Config c = parse_ini(text);
    const Config def;
    CHECK(c.bad_lines == 0 && c.enabled && !c.enemies && close_to(c.strength, 1.0f));
    for (std::size_t i = 0; i < kGunCount; ++i) {
        CHECK(close_to(c.mult[i], def.mult[i]));
        CHECK(text.find("\n" + std::string(kGuns[i].name) + " = ") != std::string::npos); // every gun has its line
    }
    CHECK(longgun_rule_breaks(c) == 0 && caliber_rule_breaks(c) == 0);
}

int main(int argc, char** argv)
{
    static const char* const classes[] = {"Pistols", "Revolvers", "SMGs", "Rifles", "Sniper rifles", "Machine guns"};
    const bool ini = argc > 1 && std::strcmp(argv[1], "--print-ini") == 0;
    if (ini || (argc > 1 && std::strcmp(argv[1], "--print-table") == 0)) {
        int cls = -1;
        for (const Gun& gun : kGuns) {
            const double mult = static_cast<double>(default_mult(gun));
            const double stock = static_cast<double>(gun.stock);
            if (ini && static_cast<int>(gun.cls) != cls) {
                cls = static_cast<int>(gun.cls);
                std::printf("\n; %s\n", classes[cls]);
            }
            if (ini)
                std::printf("%s = %.2f ; %s, %d J, %.0f -> %.0f\n", gun.name, mult, info(gun.cal).name,
                            info(gun.cal).joules, stock, stock * mult);
            else
                std::printf("| %s | %s | %d | %.0f | %.0f | %.2f |\n", gun.name, info(gun.cal).name,
                            info(gun.cal).joules, stock, stock * mult, mult);
        }
        return 0;
    }
    test_table();
    test_maths();
    test_order();
    test_old_ini();
    test_ini();
    test_array_header();
    if (argc > 1)
        test_shipped_ini(argv[1]);
    std::printf("%d checks, %d failed%s\n", checks, failures, argc > 1 ? "" : " (shipped ini not checked: no path)");
    return failures ? 1 : 0;
}
