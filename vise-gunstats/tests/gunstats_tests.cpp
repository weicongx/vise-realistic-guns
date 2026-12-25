// Offline tests: gun table, ini parsing, the shipped ini, and the engine on a fake game (including the rollback path).
#include "../src/gunstats.hpp"

#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <map>
#include <set>
#include <vector>

using namespace gunstats;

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
constexpr std::size_t kKvga = find_gun("Kozlov KVGA-12"), kMoreland = find_gun("Fortune & Son Moreland 850");
constexpr std::size_t kDsg = find_gun("Deever Tech DSG"), kHeathen = find_gun("Hillinger Heathen");
static_assert(kKvga < kGuns.size() && kMoreland < kGuns.size() && kDsg < kGuns.size() && kHeathen < kGuns.size());
static_assert(kKz59 < kGuns.size() && kFra < kGuns.size() && kDuke556 < kGuns.size() && kM306 < kGuns.size() &&
              kPistol < kGuns.size() && kShotgun < kGuns.size() && kSniper < kGuns.size());
// The groups of the table, for the comparison of pistols and revolvers with rifles and snipers.
constexpr std::size_t kFirstPistol = find_gun("Scorpio Nipper .38"), kLastRevolver = find_gun("Scorpio Akulus");
constexpr std::size_t kFirstRifle = find_gun("Wortham W-22"), kLastRifle = find_gun("Hillinger M306");
constexpr std::size_t kFirstSniper = find_gun("Fortune & Son Laird 350"), kLastSniper = find_gun("Fairview FF-50");
constexpr std::size_t kFirstMachineGun = find_gun("AdB M350"), kFirstShotgun = find_gun("Fortune & Son Moreland 850");
constexpr std::size_t kLastGun = find_gun("Shrewsbury Drifter");

static Config spread_of(const char* v) { return parse_ini(std::string("Kozlov KZ-59 = ") + v); }
static Config aim_of(const char* v) { return parse_ini(std::string("[aim_error]\nKozlov KZ-59 = ") + v); }
static Config pellet_of(const char* v) { return parse_ini(std::string("[pellet_spread]\nKozlov KVGA-12 = ") + v); }
static Config burst_of(const char* v) { return parse_ini(std::string("[burst]\nDeever Tech DSG = ") + v); }
static bool is(const std::optional<float>& o, float x) { return o && same(*o, x); }
static bool ends_with(const std::string& s, const std::string& t)
{
    return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}
template <typename... A> static std::string str(const char* format, A... a)
{
    std::array<char, 1024> t{};
    std::snprintf(t.data(), t.size(), format, a...);
    return t.data();
}

// ---------------------------------------------------------------- fake game

// A sparse byte map that behaves like the game's memory, with switches that make single writes fail.
struct FakeMem {
    std::map<std::uint64_t, std::uint8_t> bytes;
    std::set<std::uint64_t> unwritable;               // writable() says no for a range that starts here
    std::map<std::uint64_t, int> writes_allowed;      // address -> writes that still work, then write() returns false
    std::set<std::uint64_t> garble_once;              // the next write here stores a wrong value but says it worked
    std::set<std::uint64_t> fail_once;                // the next write here returns false and stores nothing
    std::vector<std::string> logs;
    int write_calls = 0;

    bool read(std::uint64_t from, void* to, std::size_t n) const
    {
        for (std::size_t i = 0; i < n; ++i) {
            const auto it = bytes.find(from + i);
            if (it == bytes.end())
                return false;
            static_cast<std::uint8_t*>(to)[i] = it->second;
        }
        return true;
    }
    bool writable(std::uint64_t at, std::size_t n) const
    {
        std::uint8_t tmp[4];
        return n <= sizeof(tmp) && read(at, tmp, n) && unwritable.count(at) == 0;
    }
    bool write(std::uint64_t at, float v) { return store(at, v); }
    bool write(std::uint64_t at, std::uint32_t v) { return store(at, v); }
    template <typename T> bool store(std::uint64_t at, T v)
    {
        ++write_calls;
        const auto left = writes_allowed.find(at);
        if (left != writes_allowed.end()) {
            if (left->second <= 0)
                return false;
            --left->second;
        }
        if (fail_once.erase(at) != 0)
            return false;
        if (garble_once.erase(at) != 0)
            v += static_cast<T>(5);
        std::uint8_t tmp[4];
        std::memcpy(tmp, &v, 4);
        for (std::size_t i = 0; i < 4; ++i)
            bytes[at + i] = tmp[i];
        return true;
    }
    void log(bool, const char* text) { logs.emplace_back(text); }

    template <typename T> void put(std::uint64_t at, T v)
    {
        std::uint8_t tmp[sizeof(T)];
        std::memcpy(tmp, &v, sizeof(T));
        for (std::size_t i = 0; i < sizeof(T); ++i)
            bytes[at + i] = tmp[i];
    }
    template <typename T> T get(std::uint64_t at) const
    {
        T v{};
        read(at, &v, sizeof(T));
        return v;
    }
    bool logged(const char* text) const
    {
        for (const std::string& l : logs)
            if (l.find(text) != std::string::npos)
                return true;
        return false;
    }
    bool logged(const std::string& text) const { return logged(text.c_str()); }
    // A log line that is exactly this text (a cut-off line would not match).
    bool has_line(const std::string& text) const
    {
        for (const std::string& l : logs)
            if (l == text)
                return true;
        return false;
    }
    std::vector<std::uint8_t> snapshot(std::uint64_t from, std::size_t n) const
    {
        std::vector<std::uint8_t> v(n);
        if (!read(from, v.data(), n))
            v.clear(); // a missing byte must not look like an empty snapshot that equals another one
        return v;
    }
};

constexpr std::uint64_t kBase = 0x100000000ull, kHeap = 0x200000000ull;
constexpr std::uint64_t kManager = kHeap + 0x1000, kList = kHeap + 0x2000;
std::uint64_t spec_at(std::size_t i) { return kHeap + 0x3000 + i * 0x100; }
std::uint64_t info_at(std::size_t i) { return 0x300000000ull + i * 0x100; }
std::uint64_t data_at(std::size_t i) { return 0x400000000ull + i * 0x100; }
std::uint64_t block_at(std::size_t i) { return 0x500000000ull + i * 0x100; }

constexpr std::uint32_t kAlt4Off = kFields[kAlt4].offset;

void build_block(FakeMem& m, std::uint64_t b, std::size_t gun)
{
    for (std::uint32_t i = 0; i < kAccuracySize; ++i) // every byte exists, so a snapshot of the block is complete
        m.put(b + i, static_cast<std::uint8_t>(0));
    m.put(b, kBase + kAccuracyVtable);
    m.put(b + kHash, static_cast<std::uint32_t>(0xACC00000u + gun));
    for (const Field& f : kFields)
        m.put(b + f.offset, 1.0f);
    m.put(b + kAlt4Off, kGuns[gun].alt4);
    m.put(b + kSpread, kGuns[gun].spread);
    m.put(b + kAlt3Off, kGuns[gun].alt3);
    m.put(b + kAimError, kGuns[gun].aim);
}

void build_game(FakeMem& m)
{
    m = FakeMem{};
    m.put(kBase, static_cast<std::uint16_t>(0x5A4D));
    m.put(kBase + 0x3C, 0x78u);
    m.put(kBase + 0x78, 0x4550u);
    m.put(kBase + 0x78 + 8, kTimestamp);
    m.put(kBase + 0x78 + 24 + 56, kImageSize);
    for (const Code& c : kCode)
        for (std::size_t i = 0; i < c.bytes.size(); ++i)
            m.put(kBase + c.rva + i, c.bytes[i]);
    m.put(kBase + kSpecManager, kManager);
    m.put(kBase + kHeapBase, kHeap);
    m.put(kManager + kManagerCount, static_cast<std::uint32_t>(kGuns.size()));
    m.put(kManager + kManagerList, kList);
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        m.put(kList + 4 * i, static_cast<std::uint32_t>(spec_at(i) - kHeap));
        m.put(spec_at(i) + kHash, kGuns[i].hash);
        m.put(spec_at(i) + kSpecInfo, info_at(i));
        m.put(info_at(i) + kInfoData, data_at(i));
        m.put(info_at(i) + kInfoAccuracy, block_at(i));
        m.put(info_at(i) + kInfoAccuracy2, block_at(i));
        m.put(data_at(i) + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + i));
        m.put(data_at(i) + kBatchSpread, kGuns[i].batch);
        m.put(data_at(i) + kBurstCount, kGuns[i].burst);
        m.put(data_at(i) + kBurstPause, kGuns[i].pause);
        build_block(m, block_at(i), i);
    }
}

float sp(const FakeMem& m, std::size_t i) { return m.get<float>(block_at(i) + kSpread); }
float a3(const FakeMem& m, std::size_t i) { return m.get<float>(block_at(i) + kAlt3Off); }
float a4(const FakeMem& m, std::size_t i) { return m.get<float>(block_at(i) + kAlt4Off); }
float am(const FakeMem& m, std::size_t i) { return m.get<float>(block_at(i) + kAimError); }
float pb(const FakeMem& m, std::size_t i) { return m.get<float>(data_at(i) + kBatchSpread); }
// Every gun but the named ones has its stock pellet spread (0 for the guns without pellets).
bool pellets_stock(const FakeMem& m, std::initializer_list<std::size_t> except = {})
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && pb(m, i) != kGuns[i].batch)
            return false;
    }
    return true;
}
std::string pellet_line(std::size_t i, float want, float now)
{
    return str("gunstats: %s pellet spread %.3f -> %.3f, read back %.3f", kGuns[i].name, static_cast<double>(kGuns[i].batch),
               static_cast<double>(want), static_cast<double>(now));
}
std::uint32_t bc(const FakeMem& m, std::size_t i) { return m.get<std::uint32_t>(data_at(i) + kBurstCount); }
float bp(const FakeMem& m, std::size_t i) { return m.get<float>(data_at(i) + kBurstPause); }
// Every gun but the named ones has its stock burst count and pause in the weapon data.
bool bursts_stock(const FakeMem& m, std::initializer_list<std::size_t> except = {})
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && (bc(m, i) != kGuns[i].burst || bp(m, i) != kGuns[i].pause))
            return false;
    }
    return true;
}
// A reload: the game puts the stock burst back.
void reload_burst(FakeMem& m, std::size_t i)
{
    m.put(data_at(i) + kBurstCount, kGuns[i].burst);
    m.put(data_at(i) + kBurstPause, kGuns[i].pause);
}
std::string burst_line(std::size_t i, std::uint32_t want, std::uint32_t now, float pause_now)
{
    return str("gunstats: %s burst %u -> %u, pause %.3f -> 0.000, read back %u / %.3f", kGuns[i].name,
               static_cast<unsigned>(kGuns[i].burst), static_cast<unsigned>(want), static_cast<double>(kGuns[i].pause),
               static_cast<unsigned>(now), static_cast<double>(pause_now));
}
// Gun a's weapon info points at the weapon data of gun b (its accuracy block keeps passing the hash check).
void share_data(FakeMem& m, std::size_t a, std::size_t b)
{
    m.put(info_at(a) + kInfoData, data_at(b));
    m.put(block_at(a) + kHash, static_cast<std::uint32_t>(0xACC00000u + b));
}
int count_logs(const FakeMem& m, const char* text)
{
    int n = 0;
    for (const std::string& l : m.logs)
        n += l.find(text) != std::string::npos ? 1 : 0;
    return n;
}
bool is_stock(const FakeMem& m, std::size_t i)
{
    return same(sp(m, i), kGuns[i].spread) && same(a3(m, i), kGuns[i].alt3) && same(am(m, i), kGuns[i].aim);
}
// Compared with a freshly built block, so every byte counts, not only the three floats.
bool untouched(const FakeMem& m, std::size_t i)
{
    FakeMem fresh;
    build_game(fresh);
    const auto have = m.snapshot(block_at(i), kAccuracySize);
    return have.size() == kAccuracySize && have == fresh.snapshot(block_at(i), kAccuracySize);
}
bool all_untouched(const FakeMem& m)
{
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        if (!untouched(m, i))
            return false;
    return true;
}
// Every gun but the named ones is byte-identical to what the game had.
bool others_untouched(const FakeMem& m, std::initializer_list<std::size_t> except)
{
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        bool skip = false;
        for (const std::size_t e : except)
            skip = skip || e == i;
        if (!skip && !untouched(m, i))
            return false;
    }
    return true;
}
// Every byte of the block outside spread, alt3 and aimError is as the game had it (alt4 included).
bool only_tuned_changed(const FakeMem& m, std::size_t i)
{
    FakeMem fresh;
    build_game(fresh);
    const auto have = m.snapshot(block_at(i), kAccuracySize), ref = fresh.snapshot(block_at(i), kAccuracySize);
    if (have.size() != kAccuracySize || ref.size() != kAccuracySize)
        return false;
    for (std::size_t k = 0; k < have.size(); ++k) {
        const std::size_t word = k / 4 * 4;
        if (word != kSpread && word != kAlt3Off && word != kAimError && have[k] != ref[k])
            return false;
    }
    return true;
}
// The exact success line of the engine for one gun.
std::string write_line(const FakeMem& m, std::size_t i, const Triple& want)
{
    const Triple s = stock_of(i);
    const Triple now = {sp(m, i), a3(m, i), am(m, i)};
    return str("gunstats: %s spread %.3f -> %.3f, read back %.3f; alt3 %.3f -> %.3f, read back %.3f; aimError %.3f -> "
               "%.3f, read back %.3f",
               kGuns[i].name, s[0], want[0], now[0], s[1], want[1], now[1], s[2], want[2], now[2]);
}
std::string restore_line(std::size_t i)
{
    const Triple s = stock_of(i);
    return str("gunstats: %s spread restored to %.3f, alt3 restored to %.3f, aimError restored to %.3f", kGuns[i].name,
               s[0], s[1], s[2]);
}

Config two_rifles()
{
    Config c;
    c.spread[kKz59] = 0.5f;
    c.aim[kKz59] = 0.04f;
    c.aim[kFra] = 0.1f; // AdB FRA: aim error only
    return c;
}

// The shipped ini on the fake game: all guns are written, nothing else changes, restore puts everything back.
static void shipped_engine_test(const Config& c)
{
    FakeMem m;
    build_game(m);
    Engine<FakeMem> e(m, kBase, c);
    e.check();
    const int pellets = batch_target_count(c), bursts = burst_target_count(c);
    CHECK(!e.stopped() && !e.pellets_stopped() && !e.bursts_stopped() && e.writes() == static_cast<int>(kGuns.size()) &&
          e.pellet_writes() == pellets && e.burst_writes() == bursts &&
          m.write_calls == 3 * static_cast<int>(kGuns.size()) + pellets + 2 * bursts);
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        const Triple w = wanted(c, i);
        CHECK(sp(m, i) == w[0] && a3(m, i) == w[1] && am(m, i) == w[2]);
        CHECK(only_tuned_changed(m, i));
        CHECK(a4(m, i) == kGuns[i].alt4);
        CHECK(m.has_line(write_line(m, i, w)));
        CHECK(m.logged(std::string("gunstats: ") + kGuns[i].name + ": block "));
        CHECK(kGuns[i].alt3 >= 0.0f || a3(m, i) == -1.0f);
        // the pellet spread: the ini value for a shotgun with a line, stock for everything else
        if (c.batch[i])
            CHECK(pb(m, i) == *c.batch[i] && m.has_line(pellet_line(i, *c.batch[i], pb(m, i))));
        else
            CHECK(pb(m, i) == kGuns[i].batch);
        // the burst: count = the ini value and no pause for a gun with a line, stock for everything else
        if (c.burst[i])
            CHECK(bc(m, i) == static_cast<std::uint32_t>(*c.burst[i]) && bp(m, i) == 0.0f &&
                  m.has_line(burst_line(i, bc(m, i), bc(m, i), 0.0f)));
        else
            CHECK(bc(m, i) == kGuns[i].burst && bp(m, i) == kGuns[i].pause);
    }
    const std::size_t lines = m.logs.size();
    e.check();
    CHECK(m.logs.size() == lines && e.writes() == static_cast<int>(kGuns.size()) && e.pellet_writes() == pellets &&
          e.burst_writes() == bursts);
    e.restore();
    CHECK(all_untouched(m) && pellets_stock(m) && bursts_stock(m));
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        CHECK(!c.burst[i] || m.has_line(str("gunstats: %s burst restored to %u, pause %.3f", kGuns[i].name,
                                            static_cast<unsigned>(kGuns[i].burst), static_cast<double>(kGuns[i].pause))));
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        CHECK(m.has_line(restore_line(i)));
        CHECK(!c.batch[i] || m.has_line(str("gunstats: %s pellet spread restored to %.3f", kGuns[i].name,
                                            static_cast<double>(kGuns[i].batch))));
    }
}

static void engine_tests()
{
    // KZ-59 only: exactly its three floats change.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.spread[kKz59] = 0.5f;
        c.aim[kKz59] = 0.04f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.writes() == 1);
        CHECK(same(sp(m, kKz59), 0.5f) && same(a3(m, kKz59), 0.45f) && same(am(m, kKz59), 0.04f));
        CHECK(others_untouched(m, {kKz59}));
        FakeMem fresh;
        build_game(fresh);
        auto diff = fresh.snapshot(block_at(kKz59), kAccuracySize);
        const auto now = m.snapshot(block_at(kKz59), kAccuracySize);
        int changed = 0;
        for (std::size_t i = 0; i < diff.size(); ++i)
            changed += diff[i] != now[i] ? 1 : 0;
        CHECK(diff.size() == kAccuracySize && now.size() == kAccuracySize);
        CHECK(changed > 0 && changed <= 12); // only bytes inside the three floats
        for (std::size_t i = 0; i < diff.size(); ++i)
            if (i / 4 * 4 != kSpread && i / 4 * 4 != kAlt3Off && i / 4 * 4 != kAimError)
                CHECK(diff[i] == now[i]);
        CHECK(m.logged("gunstats: Kozlov KZ-59 spread 2.500 -> 0.500, read back 0.500; alt3 2.250 -> 0.450, read back "
                       "0.450; aimError 0.200 -> 0.040, read back 0.040"));
        CHECK(m.logged("recoilRec 1.000 aimError 0.200")); // the whole gun line fits
        const std::size_t lines = m.logs.size();
        e.check();
        e.check();
        CHECK(m.logs.size() == lines && e.writes() == 1); // nothing more once it holds
        e.restore();
        CHECK(all_untouched(m) && m.logged("Kozlov KZ-59 spread restored to 2.500, alt3 restored to 2.250, aimError "
                                           "restored to 0.200"));
    }
    // Only the aim error configured: spread and alt3 are written too, with their stock values, and read back.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.aim[kM306] = 0.03f;
        Engine<FakeMem> e(m, kBase, c);
        const int before = m.write_calls;
        e.check();
        CHECK(m.write_calls - before == 3 && same(am(m, kM306), 0.03f) && same(sp(m, kM306), 2.0f) &&
              same(a3(m, kM306), 1.8f));
        CHECK(m.logged("Hillinger M306 spread 2.000 -> 2.000, read back 2.000"));
        CHECK(!m.logged("has alt4")); // alt4 is stock
    }
    // Two rifles configured: both written, the rest untouched; restore puts all three back for each.
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        CHECK(e.writes() == 2 && same(sp(m, kKz59), 0.5f) && same(am(m, kKz59), 0.04f));
        CHECK(same(sp(m, kFra), 2.5f) && same(a3(m, kFra), 2.25f) && same(am(m, kFra), 0.1f));
        CHECK(others_untouched(m, {kKz59, kFra}));
        // The game reloads the FRA only: only the FRA is rewritten.
        m.put(block_at(kFra) + kAimError, kGuns[kFra].aim);
        e.check();
        CHECK(e.writes() == 3 && same(am(m, kFra), 0.1f) && same(sp(m, kKz59), 0.5f) && same(am(m, kKz59), 0.04f));
        CHECK(m.logged("AdB FRA spread 2.500 -> 2.500, read back 2.500; alt3 2.250 -> 2.250, read back 2.250; aimError "
                       "0.200 -> 0.100, read back 0.100 (the game had reloaded it)"));
        CHECK(!m.logged("0.040, read back 0.040 (the game had reloaded it)"));
        e.restore();
        CHECK(all_untouched(m));
    }
    // Restore: one gun's block was replaced, the other is still ours. The other one must still be restored.
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        m.put(block_at(kKz59) + kAlt3Off, 3.0f); // KZ-59 changed by the game
        e.restore();
        CHECK(m.logged("Kozlov KZ-59 data was reloaded or changed, nothing to restore"));
        CHECK(same(a3(m, kKz59), 3.0f) && same(sp(m, kKz59), 0.5f)); // left alone
        CHECK(is_stock(m, kFra) && untouched(m, kFra));
    }
    // Guns the ini does not name are byte-identical, whatever else is configured. A pistol is written like any gun.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.spread[kM306] = 1.0f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.writes() == 3);
        CHECK(others_untouched(m, {kKz59, kFra, kM306}));
        CHECK(same(sp(m, kM306), 1.0f) && same(a3(m, kM306), 0.9f));
        e.restore();
        CHECK(all_untouched(m));
        FakeMem p;
        build_game(p);
        Config cp;
        cp.spread[kPistol] = 1.0f;
        cp.aim[kPistol] = 0.02f;
        Engine<FakeMem> ep(p, kBase, cp);
        ep.check();
        CHECK(!ep.stopped() && same(sp(p, kPistol), 1.0f) && same(a3(p, kPistol), 0.9f) && same(am(p, kPistol), 0.02f));
        CHECK(only_tuned_changed(p, kPistol) && others_untouched(p, {kPistol}));
        ep.restore();
        CHECK(all_untouched(p));
    }
    // Shotgun: spread changes, alt3 is "not set" (-1) and stays exactly -1, also after restore.
    for (const float s : {0.5f, 0.1f, 10.0f}) {
        FakeMem m;
        build_game(m);
        Config c;
        c.spread[kShotgun] = s;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.writes() == 1);
        CHECK(same(sp(m, kShotgun), s) && a3(m, kShotgun) == -1.0f && same(am(m, kShotgun), kGuns[kShotgun].aim));
        CHECK(only_tuned_changed(m, kShotgun) && others_untouched(m, {kShotgun}));
        CHECK(m.logged(str("gunstats: %s spread 2.000 -> %.3f, read back %.3f; alt3 -1.000 -> -1.000, read back -1.000",
                           kGuns[kShotgun].name, static_cast<double>(s), static_cast<double>(s))));
        e.restore();
        CHECK(all_untouched(m) && a3(m, kShotgun) == -1.0f && sp(m, kShotgun) == kGuns[kShotgun].spread);
    }
    // Sniper: alt4 stays exactly 0.01 after the write and after restore.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.spread[kSniper] = 0.3f;
        c.aim[kSniper] = 0.02f;
        Engine<FakeMem> e(m, kBase, c);
        CHECK(a4(m, kSniper) == 0.01f);
        e.check();
        CHECK(!e.stopped() && e.writes() == 1);
        CHECK(same(sp(m, kSniper), 0.3f) && same(a3(m, kSniper), 0.27f) && same(am(m, kSniper), 0.02f));
        CHECK(a4(m, kSniper) == 0.01f && only_tuned_changed(m, kSniper) && others_untouched(m, {kSniper}));
        e.restore();
        CHECK(a4(m, kSniper) == 0.01f && all_untouched(m));
    }
    // A gun with a wrong alt4 (any gun, target or not, a sniper's -1 or another gun's 0.01): nothing written anywhere.
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        for (const float v : {0.5f, kGuns[i].alt4 < 0.0f ? 0.01f : -1.0f}) {
            FakeMem m;
            build_game(m);
            m.put(block_at(i) + kAlt4Off, v);
            Engine<FakeMem> e(m, kBase, two_rifles());
            e.check();
            CHECK(e.stopped() && m.write_calls == 0 && others_untouched(m, {i}));
            CHECK(m.logged(std::string(kGuns[i].name) + " has alt4 ") && m.logged("nothing written"));
            e.restore();
            CHECK(m.write_calls == 0 && a4(m, i) == v);
        }
    }
    // The same with the shipped-style config where every gun is a target.
    {
        FakeMem m;
        build_game(m);
        Config c;
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            c.spread[i] = 0.5f;
            c.aim[i] = 0.04f;
        }
        m.put(block_at(kLastGun) + kAlt4Off, 0.5f);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && others_untouched(m, {kLastGun}));
    }
    // Nothing set: guns are logged, the engine says so and stops without writing.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.spread[kKz59] = kGuns[kKz59].spread; // equal to stock is not a change
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && m.logged(std::string(kGuns[kPistol].name) + ": block") &&
              m.logged("no gun is set to change"));
    }
    // The third fingerprint differs: nothing at all is written.
    for (std::size_t k = 0; k < kCode.size(); ++k) {
        for (const std::size_t at : {std::size_t{0}, kCode[k].bytes.size() - 1}) {
            FakeMem m;
            build_game(m);
            m.put(kBase + kCode[k].rva + at, static_cast<std::uint8_t>(kCode[k].bytes[at] ^ 1));
            Engine<FakeMem> e(m, kBase, two_rifles());
            e.check();
            CHECK(e.stopped() && m.write_calls == 0 && all_untouched(m) && m.logged("not the game build"));
        }
    }
    CHECK(kCode.size() == 3 && kCode[2].rva == 0x00B1D380u);
    // A value that is not stock on any gun: nothing written on any gun.
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        for (const std::uint32_t off : {kSpread, kAlt3Off, kAimError}) {
            FakeMem m;
            build_game(m);
            m.put(block_at(i) + off, 0.33f);
            Engine<FakeMem> e(m, kBase, two_rifles());
            e.check();
            CHECK(e.stopped() && m.write_calls == 0 && m.logged(kGuns[i].name) && m.logged("nothing written"));
        }
    }
    // One of the three places of the second gun is not writable: the first gun is not written either.
    for (const std::uint32_t off : {kSpread, kAlt3Off, kAimError}) {
        FakeMem m;
        build_game(m);
        m.unwritable.insert(block_at(kFra) + off);
        Config c = two_rifles();
        c.spread[kFra] = 0.5f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && all_untouched(m) && m.logged("AdB FRA data is not writable"));
    }
    // Two targets on one block: nothing written, with allow_shared 1 as well.
    for (const bool allow : {false, true}) {
        FakeMem m;
        build_game(m);
        m.put(info_at(kFra) + kInfoAccuracy, block_at(kKz59));
        m.put(info_at(kFra) + kInfoAccuracy2, block_at(kKz59));
        m.put(data_at(kFra) + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kKz59)); // the block's own hash
        Config c = two_rifles();
        c.allow_shared = allow;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && all_untouched(m));
        CHECK(allow ? m.logged("use the same accuracy block") : m.logged("other guns share the"));
    }
    // A target and a gun that is not named in the ini on one block (same stock values): the table guns never share.
    for (const bool allow : {false, true}) {
        FakeMem m;
        build_game(m);
        const std::size_t twin = find_gun("Hawk & Little Mediator"), other = find_gun("Wortham W-22");
        m.put(info_at(other) + kInfoAccuracy, block_at(twin));
        m.put(info_at(other) + kInfoAccuracy2, block_at(twin));
        m.put(data_at(other) + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + twin));
        Config c;
        c.allow_shared = allow;
        c.spread[twin] = 0.5f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && all_untouched(m));
        CHECK(m.logged("block is used by") && m.logged(allow ? "use the same accuracy block" : "other guns share the"));
    }
    // A pistol on a rifle's block, allow_shared 1: its stock values differ, so nothing is written.
    {
        FakeMem m;
        build_game(m);
        m.put(info_at(kPistol) + kInfoAccuracy, block_at(kKz59));
        m.put(info_at(kPistol) + kInfoAccuracy2, block_at(kKz59));
        m.put(data_at(kPistol) + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kKz59));
        Config c = two_rifles();
        c.allow_shared = true;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && all_untouched(m));
    }
    // The game puts stock back again and again: capped per gun.
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, two_rifles());
        for (int i = 0; i < kMaxWrites + 2 && !e.stopped(); ++i) {
            e.check();
            build_block(m, block_at(kKz59), kKz59);
        }
        CHECK(e.stopped() && e.writes() == kMaxWrites + 1 && m.logged("giving up") && is_stock(m, kKz59));
    }
    // The longest gun name: no log line of it is cut off (the buffer is 512 characters).
    {
        std::size_t longest = 0;
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            if (std::strlen(kGuns[i].name) > std::strlen(kGuns[longest].name))
                longest = i;
        CHECK(std::strlen(kGuns[longest].name) >= 20);
        Config c;
        c.spread[longest] = kMaxSpread; // the widest numbers
        c.aim[longest] = kMaxAim;
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        const std::string line = write_line(m, longest, wanted(c, longest));
        CHECK(!e.stopped() && m.has_line(line) && line.size() < 400);
        CHECK(ends_with(line, str("read back %.3f", static_cast<double>(kMaxAim))));
        for (const std::string& l : m.logs)
            CHECK(l.size() < 400); // the longest line the engine writes is far from the limit
        e.restore();
        CHECK(m.has_line(restore_line(longest)) && all_untouched(m));

        FakeMem f; // the failure line carries the name and all six numbers too
        build_game(f);
        f.garble_once.insert(block_at(longest) + kSpread);
        Engine<FakeMem> ef(f, kBase, c);
        ef.check();
        std::string failed;
        for (const std::string& l : f.logs)
            if (l.find("write did not hold") != std::string::npos)
                failed = l;
        CHECK(ef.stopped() && failed.find(kGuns[longest].name) != std::string::npos &&
              ends_with(failed, "stock values put back") && failed.size() < 511);
    }
}

// The rollback path: a write or a read back goes wrong for one address.
static void rollback_tests()
{
    // 1. A write fails (returns false) on the aim error of the KZ-59, after its spread and alt3 were written.
    {
        FakeMem m;
        build_game(m);
        m.fail_once.insert(block_at(kKz59) + kAimError);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        CHECK(e.stopped() && is_stock(m, kKz59) && untouched(m, kKz59));
        CHECK(untouched(m, kFra)); // the FRA comes after the KZ-59, never reached
        CHECK(m.logged("Kozlov KZ-59 write did not hold") && m.logged("stock values put back"));
        const std::size_t lines = m.logs.size();
        e.restore();
        CHECK(m.logs.size() == lines && all_untouched(m)); // nothing was ours, nothing to say
    }
    // 2. A write "works" but stores a wrong alt3: the read back catches it, all three go back to stock.
    {
        FakeMem m;
        build_game(m);
        m.garble_once.insert(block_at(kKz59) + kAlt3Off);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        CHECK(e.stopped() && untouched(m, kKz59) && untouched(m, kFra));
        CHECK(m.logged("alt3 5.450 (wanted 0.450)") && m.logged("stock values put back"));
    }
    // 3. The FRA fails after the KZ-59 was written and verified: the FRA is back to stock, the KZ-59 stays and is
    //    restored later.
    {
        FakeMem m;
        build_game(m);
        m.garble_once.insert(block_at(kFra) + kAimError);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        CHECK(e.stopped() && untouched(m, kFra) && same(sp(m, kKz59), 0.5f) && same(am(m, kKz59), 0.04f));
        CHECK(m.logged("AdB FRA write did not hold"));
        e.restore();
        CHECK(all_untouched(m));
    }
    // 4. The rollback fails too: one of the stock values cannot be written back.
    {
        FakeMem m;
        build_game(m);
        m.writes_allowed[block_at(kKz59) + kSpread] = 1; // the wanted value goes in, the stock value cannot
        m.fail_once.insert(block_at(kKz59) + kAimError);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        CHECK(e.stopped() && m.logged("could NOT put the stock values back"));
        CHECK(same(sp(m, kKz59), 0.5f) && same(a3(m, kKz59), 2.25f) && same(am(m, kKz59), 0.2f)); // what could be put back was
        e.restore(); // the block is not fully ours, so nothing is written
        CHECK(m.logged("nothing to restore") && same(sp(m, kKz59), 0.5f));
    }
    // 5. After a failure the engine stays stopped and writes nothing more.
    {
        FakeMem m;
        build_game(m);
        m.garble_once.insert(block_at(kKz59) + kSpread);
        Engine<FakeMem> e(m, kBase, two_rifles());
        e.check();
        const int calls = m.write_calls;
        e.check();
        CHECK(e.stopped() && m.write_calls == calls && untouched(m, kKz59));
    }
}

// Damage over distance: only shotguns whose data looks as expected, only upwards, stock put back at the end.
static void put_range(FakeMem& m, std::size_t i, const Range& r)
{
    for (std::size_t k = 0; k < r.size(); ++k)
        m.put(data_at(i) + kRange + 4 * k, r[k]);
}
static void falloff_tests()
{
    const Range stock{30.0f, 30.0f, 1.0f, -1.0f, 80.0f, 0.375f, 0.375f, 80.0f};
    const auto end = [](const FakeMem& m, std::size_t i) { return m.get<float>(data_at(i) + kEndFactor); };
    const auto end2 = [](const FakeMem& m, std::size_t i) { return m.get<float>(data_at(i) + kEndFactor2); };
    const Config c = parse_ini("[pellet_falloff]\nloss_per_m = 0.0075\n");
    CHECK(c.falloff && *c.falloff == 0.0075f && c.bad_lines == 0);
    CHECK(*parse_ini("[pellet_falloff]\nloss_per_m = 5\n").falloff == kMaxFalloff);
    CHECK(parse_ini("[pellet_falloff]\nloss_per_m = x\n").bad_lines == 1);
    CHECK(!parse_ini("[pellet_falloff]\nKozlov KVGA-12 = 0.0075\n").falloff);
    CHECK(std::fabs(end_factor(0.0075f, 80.0f) - 0.5488f) < 0.001f);
    {
        FakeMem m;
        build_game(m);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            put_range(m, i, stock);
        put_range(m, kMoreland, {30.0f, 30.0f, 1.0f, -1.0f, 80.0f, 0.9f, 0.9f, 80.0f}); // already better
        put_range(m, kKvga, {8.0f, 8.0f, 1.0f, -1.0f, 40.0f, 0.1f, 0.1f, 40.0f});
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.falloff_writes() == 6 && e.writes() == 0 && m.write_calls == 12);
        CHECK(std::fabs(end(m, kKvga) - 0.7408f) < 0.001f && end(m, kKvga) == end2(m, kKvga));
        CHECK(end(m, kMoreland) == 0.9f && all_untouched(m) && pellets_stock(m));
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(kGuns[i].batch > 0.0f || end(m, i) == 0.375f);
        CHECK(m.logged("Kozlov KVGA-12 damage range 8.0 to 40.0 m, left at the end 0.100 -> 0.741, read back 0.741"));
        CHECK(m.get<float>(data_at(kKvga) + kRange) == 8.0f && m.get<float>(data_at(kKvga) + kRange + 16) == 40.0f);
        const std::size_t lines = m.logs.size();
        e.check();
        CHECK(m.logs.size() == lines && e.falloff_writes() == 6);
        put_range(m, kKvga, {8.0f, 8.0f, 1.0f, -1.0f, 40.0f, 0.1f, 0.1f, 40.0f}); // a reload
        e.check();
        CHECK(e.falloff_writes() == 7 && m.logged("the game had reloaded it"));
        e.restore();
        CHECK(end(m, kKvga) == 0.1f && end2(m, kKvga) == 0.1f);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(i == kKvga || i == kMoreland || end(m, i) == 0.375f);
    }
    // Not loaded yet: silent wait. Strange data: that gun is left alone, the others still change.
    {
        FakeMem m;
        build_game(m);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            put_range(m, i, i == kKvga ? Range{} : stock);
        put_range(m, kMoreland, {30.0f, 12.0f, 1.0f, -1.0f, 80.0f, 0.375f, 0.375f, 80.0f});
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        e.check();
        CHECK(!e.stopped() && e.falloff_writes() == 5 && end(m, kKvga) == 0.0f && end(m, kMoreland) == 0.375f);
        CHECK(count_logs(m, "Moreland 850 damage range is not what was expected") == 1);
        put_range(m, kKvga, stock);
        e.check();
        CHECK(e.falloff_writes() == 6);
    }
}

// The pellet spread path: its own checks, its own stop flag, never in the way of the accuracy path.
static void pellet_tests()
{
    // One shotgun: only its float changes, the log line and the first-pass line have the agreed form.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && e.writes() == 0 && e.pellet_writes() == 1 && m.write_calls == 1);
        CHECK(pb(m, kKvga) == 0.0175f && pellets_stock(m, {kKvga}) && all_untouched(m));
        CHECK(m.has_line("gunstats: Kozlov KVGA-12 pellet spread 0.050 -> 0.018, read back 0.018"));
        CHECK(m.has_line(pellet_line(kKvga, 0.0175f, 0.0175f)));
        CHECK(!m.logged("no gun is set to change")); // a pellet-only ini is a valid ini
        // log_gun: " batch 0.050" for a shotgun, nothing for the others, after the accuracy fields
        for (const std::string& l : m.logs) {
            if (l.find("gunstats: Kozlov KVGA-12: block ") == 0)
                CHECK(ends_with(l, "aimError 0.050 batch 0.050"));
            if (l.find("gunstats: Girardi Super400: block ") == 0)
                CHECK(ends_with(l, "aimError 0.050 batch 0.080"));
            if (l.find("gunstats: Klose K17: block ") == 0)
                CHECK(ends_with(l, "aimError 0.050") && l.find("batch") == std::string::npos);
        }
        CHECK(m.logged("gunstats: Kozlov KZ-59: block ") && m.logged("recoilRec 1.000 aimError 0.200"));
        const std::size_t lines = m.logs.size();
        e.check();
        e.check();
        CHECK(m.logs.size() == lines && e.pellet_writes() == 1 && m.write_calls == 1);
        e.restore();
        CHECK(pellets_stock(m) && all_untouched(m) && m.has_line("gunstats: Kozlov KVGA-12 pellet spread restored to 0.050"));
        const std::size_t after = m.logs.size();
        e.restore();
        CHECK(m.logs.size() == after); // nothing is ours any more
    }
    // Accuracy and pellets together: both written, restore puts both back.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.batch[kMoreland] = 0.028f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 2);
        CHECK(same(sp(m, kKz59), 0.5f) && pb(m, kKvga) == 0.0175f && pb(m, kMoreland) == 0.028f);
        CHECK(pellets_stock(m, {kKvga, kMoreland}) && others_untouched(m, {kKz59, kFra}));
        // the game reloads one gun's data: only that one is written again
        m.put(data_at(kMoreland) + kBatchSpread, kGuns[kMoreland].batch);
        e.check();
        CHECK(e.pellet_writes() == 3 && e.writes() == 2 && pb(m, kMoreland) == 0.028f && pb(m, kKvga) == 0.0175f);
        CHECK(m.logged("Fortune & Son Moreland 850 pellet spread 0.080 -> 0.028, read back 0.028 (the game had reloaded it)"));
        e.restore();
        CHECK(all_untouched(m) && pellets_stock(m));
    }
    // A value equal to stock in the ini is no change: not a target.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = kGuns[kKvga].batch;
        CHECK(batch_target_count(c) == 0 && target_count(c) == 0);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && m.logged("no gun is set to change"));
    }
    // A pellet value that is not stock stops the pellets, never the accuracy path.
    for (const float v : {0.07f, 0.0175f * 3.0f, 0.2f}) {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.batch[kMoreland] = 0.028f;
        m.put(data_at(kKvga) + kBatchSpread, v);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 0);
        CHECK(same(sp(m, kKz59), 0.5f) && same(am(m, kFra), 0.1f)); // accuracy written
        CHECK(pb(m, kKvga) == v && pb(m, kMoreland) == kGuns[kMoreland].batch); // no pellet written in that pass
        CHECK(m.logged(str("gunstats: Kozlov KVGA-12 has pellet spread %.3f, expected 0.050, pellet spread not written",
                           static_cast<double>(v))));
        const std::size_t lines = m.logs.size();
        const int calls = m.write_calls;
        e.check();
        CHECK(m.logs.size() == lines && m.write_calls == calls && e.pellets_stopped()); // stays stopped
        e.restore();
        CHECK(pb(m, kKvga) == v && pb(m, kMoreland) == kGuns[kMoreland].batch && all_untouched(m));
    }
    // A value of a gun that is not a pellet target is never looked at.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        m.put(data_at(kMoreland) + kBatchSpread, 0.33f);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.pellets_stopped() && pb(m, kKvga) == 0.0175f && pb(m, kMoreland) == 0.33f);
    }
    // Exactly 0 while stock is above 0: not loaded yet. Wait without stopping, accuracy is written meanwhile.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.batch[kShotgun] = 0.028f;
        m.put(data_at(kKvga) + kBatchSpread, 0.0f);
        Engine<FakeMem> e(m, kBase, c);
        for (int i = 0; i < 9; ++i)
            e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 0);
        CHECK(count_logs(m, "pellet") == 0 && count_logs(m, "still not loaded") == 0); // silent
        CHECK(pb(m, kKvga) == 0.0f && pb(m, kShotgun) == kGuns[kShotgun].batch); // nothing written in a waiting pass
        e.check(); // the 10th wait
        CHECK(count_logs(m, "gunstats: Kozlov KVGA-12 pellet spread is still not loaded (reads 0), waiting") == 1);
        for (int i = 0; i < 5; ++i)
            e.check();
        CHECK(count_logs(m, "still not loaded") == 1 && !e.pellets_stopped() && e.pellet_writes() == 0); // once only
        m.put(data_at(kKvga) + kBatchSpread, kGuns[kKvga].batch); // the data arrives
        e.check();
        CHECK(!e.pellets_stopped() && e.pellet_writes() == 2 && pb(m, kKvga) == 0.0175f && pb(m, kShotgun) == 0.028f);
        CHECK(!e.stopped() && e.writes() == 2);
        e.restore();
        CHECK(all_untouched(m) && pellets_stock(m));
    }
    // Pellet-only ini and a zero value that stays zero: nothing written, never stopped, accuracy path not involved.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        m.put(data_at(kKvga) + kBatchSpread, 0.0f);
        Engine<FakeMem> e(m, kBase, c);
        for (int i = 0; i < 20; ++i)
            e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && m.write_calls == 0 && all_untouched(m));
    }
    // Two pellet targets on one weapon data: pellets stop, accuracy still written. Also with a gun that is no target.
    const std::size_t kAz = find_gun("Girardi AZ1200"); // the same stock pellet spread as the KVGA-12
    for (const std::size_t other : {kAz, kPistol}) {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        if (other == kAz)
            c.batch[other] = 0.028f;
        share_data(m, other, kKvga);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 0);
        CHECK(m.logged("use the same weapon data, pellet spread not written") && m.logged(kGuns[kKvga].name));
        CHECK(pellets_stock(m) && same(sp(m, kKz59), 0.5f) && others_untouched(m, {kKz59, kFra, other}));
        e.restore();
        CHECK(pellets_stock(m) && others_untouched(m, {other}));
    }
    // Unwritable pellet place: nothing written (also not the other pellet gun), accuracy still written.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.batch[kMoreland] = 0.028f;
        m.unwritable.insert(data_at(kKvga) + kBatchSpread);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 0);
        CHECK(m.logged("the Kozlov KVGA-12 pellet spread is not writable, pellet spread not written"));
        CHECK(pellets_stock(m) && same(sp(m, kKz59), 0.5f));
    }
    // The pellet float cannot be read: pellets stop, accuracy goes on.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        for (std::uint32_t i = 0; i < 4; ++i)
            m.bytes.erase(data_at(kKvga) + kBatchSpread + i);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && e.writes() == 2 && e.pellet_writes() == 0);
        CHECK(m.logged("Kozlov KVGA-12 pellet spread is not readable, pellet spread not written"));
        CHECK(m.logged("gunstats: Kozlov KVGA-12: block ") && m.logged("batch unreadable"));
    }
    // The read back is wrong: the stock value goes back and the pellets stop; the gun written before stays ours.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kShotgun] = 0.028f; // comes before the KVGA-12 in the table
        c.batch[kKvga] = 0.0175f;
        m.garble_once.insert(data_at(kKvga) + kBatchSpread);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && e.writes() == 2 && same(sp(m, kKz59), 0.5f));
        CHECK(pb(m, kKvga) == kGuns[kKvga].batch && pb(m, kShotgun) == 0.028f);
        CHECK(m.logged(str("gunstats: Kozlov KVGA-12 pellet write did not hold: pellet spread %.3f (wanted 0.018); stock "
                           "value put back",
                           static_cast<double>(0.0175f + 5.0f))));
        const std::size_t lines = m.logs.size();
        e.check();
        CHECK(m.logs.size() == lines);
        e.restore();
        CHECK(pellets_stock(m) && all_untouched(m) && !m.logged("KVGA-12 pellet data was reloaded"));
        CHECK(m.logged("Girardi Super400 pellet spread restored to 0.080"));
    }
    // A write that fails: same rollback. A rollback that fails too: it says so, and the value is not ours any more.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        m.fail_once.insert(data_at(kKvga) + kBatchSpread);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.pellets_stopped() && !e.stopped() && pb(m, kKvga) == kGuns[kKvga].batch && m.logged("stock value put back"));
        FakeMem f;
        build_game(f);
        f.garble_once.insert(data_at(kKvga) + kBatchSpread);
        f.writes_allowed[data_at(kKvga) + kBatchSpread] = 1;
        Engine<FakeMem> ef(f, kBase, c);
        ef.check();
        CHECK(ef.pellets_stopped() && f.logged("could NOT put the stock value back") && same(pb(f, kKvga), 5.0175f));
        ef.restore();
        CHECK(f.logged("Kozlov KVGA-12 pellet data was reloaded or changed, nothing to restore") && same(pb(f, kKvga), 5.0175f));
    }
    // The game puts stock back again and again: capped per gun, accuracy untouched.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        Engine<FakeMem> e(m, kBase, c);
        for (int i = 0; i < kMaxWrites + 3 && !e.pellets_stopped(); ++i) {
            e.check();
            m.put(data_at(kKvga) + kBatchSpread, kGuns[kKvga].batch);
        }
        CHECK(e.pellets_stopped() && !e.stopped() && e.pellet_writes() == kMaxWrites && e.writes() == 2);
        CHECK(m.logged("Kozlov KVGA-12: the game put the stock pellet spread back 10 times, giving up"));
        CHECK(pb(m, kKvga) == kGuns[kKvga].batch && same(sp(m, kKz59), 0.5f));
    }
    // Restore: only if the same data still holds our value.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        c.batch[kMoreland] = 0.028f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.pellet_writes() == 2);
        m.put(data_at(kKvga) + kBatchSpread, 0.07f); // changed by the game
        e.restore();
        CHECK(pb(m, kKvga) == 0.07f && m.logged("Kozlov KVGA-12 pellet data was reloaded or changed, nothing to restore"));
        CHECK(pb(m, kMoreland) == kGuns[kMoreland].batch && m.logged("Fortune & Son Moreland 850 pellet spread restored to 0.080"));
        CHECK(!m.logged("could not restore"));
    }
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        // the game moved the weapon data: the old one is not ours to touch, the new one holds our value by chance
        const std::uint64_t moved = 0x600000000ull;
        m.put(moved + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kKvga));
        m.put(moved + kBatchSpread, 0.0175f);
        m.put(info_at(kKvga) + kInfoData, moved);
        m.put(data_at(kKvga) + kBatchSpread, 0.99f);
        e.restore();
        CHECK(m.logged("pellet data was reloaded or changed, nothing to restore") && pb(m, kKvga) == 0.99f);
        CHECK(m.get<float>(moved + kBatchSpread) == 0.0175f);
    }
    {
        // the game loads fresh data at another address with stock inside: it is written, and restored there
        FakeMem m;
        build_game(m);
        Config c;
        c.batch[kKvga] = 0.0175f;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        const std::uint64_t moved = 0x600000000ull;
        m.put(moved + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kKvga));
        m.put(moved + kBatchSpread, kGuns[kKvga].batch);
        m.put(info_at(kKvga) + kInfoData, moved);
        e.check();
        CHECK(e.pellet_writes() == 2 && m.get<float>(moved + kBatchSpread) == 0.0175f && !e.pellets_stopped());
        e.restore();
        CHECK(m.get<float>(moved + kBatchSpread) == kGuns[kKvga].batch && pb(m, kKvga) == 0.0175f);
    }
    // The accuracy path stopping (a wrong alt4 on any gun) means no pellet is written either.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        m.put(block_at(kM306) + kAlt4Off, 0.5f);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && m.write_calls == 0 && pellets_stock(m));
    }
    // The accuracy path's own log lines and counts do not change when a pellet gun is added.
    {
        FakeMem a, b;
        build_game(a);
        build_game(b);
        Config c = two_rifles();
        Config d = c;
        d.batch[kKvga] = 0.0175f;
        Engine<FakeMem> ea(a, kBase, c), eb(b, kBase, d);
        ea.check();
        eb.check();
        std::size_t same_lines = 0;
        for (const std::string& l : a.logs)
            same_lines += b.has_line(l) ? 1 : 0;
        CHECK(same_lines == a.logs.size() && b.logs.size() == a.logs.size() + 1 && ea.writes() == eb.writes());
    }
}

static Config burst_cfg(int n)
{
    Config c;
    c.burst[kDsg] = n;
    return c;
}

// The burst path: its own checks, its own stop flag, never in the way of the accuracy or pellet path.
static void burst_tests()
{
    // One gun: only its two fields change, the log line has the agreed form, restore puts stock back.
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && !e.bursts_stopped() && e.writes() == 0 && e.pellet_writes() == 0 &&
              e.burst_writes() == 1 && m.write_calls == 2);
        CHECK(bc(m, kDsg) == 2 && bp(m, kDsg) == 0.0f && bursts_stock(m, {kDsg}) && pellets_stock(m) && all_untouched(m));
        CHECK(m.has_line("gunstats: Deever Tech DSG burst 3 -> 2, pause 0.300 -> 0.000, read back 2 / 0.000"));
        CHECK(m.has_line(burst_line(kDsg, 2, 2, 0.0f)));
        CHECK(!m.logged("no gun is set to change")); // a burst-only ini is a valid ini
        // log_gun: " burst 3 pause 0.300" for the two guns that have one, nothing for the others
        for (const std::string& l : m.logs) {
            if (l.find("gunstats: Deever Tech DSG: block ") == 0 || l.find("gunstats: Hillinger Heathen: block ") == 0)
                CHECK(ends_with(l, "burst 3 pause 0.300"));
            if (l.find("gunstats: Klose K17: block ") == 0)
                CHECK(l.find("burst") == std::string::npos);
        }
        const std::size_t lines = m.logs.size();
        e.check();
        e.check();
        CHECK(m.logs.size() == lines && e.burst_writes() == 1 && m.write_calls == 2); // nothing more once it holds
        e.restore();
        CHECK(bursts_stock(m) && all_untouched(m) && m.has_line("gunstats: Deever Tech DSG burst restored to 3, pause 0.300"));
        const std::size_t after = m.logs.size();
        e.restore();
        CHECK(m.logs.size() == after); // nothing is ours any more
    }
    // = 3 is still a target: the pause goes, the count stays.
    {
        FakeMem m;
        build_game(m);
        CHECK(burst_target_count(burst_cfg(3)) == 1);
        Engine<FakeMem> e(m, kBase, burst_cfg(3));
        e.check();
        CHECK(!e.bursts_stopped() && e.burst_writes() == 1 && bc(m, kDsg) == 3 && bp(m, kDsg) == 0.0f);
        CHECK(m.has_line("gunstats: Deever Tech DSG burst 3 -> 3, pause 0.300 -> 0.000, read back 3 / 0.000"));
        e.restore();
        CHECK(bursts_stock(m));
    }
    // The other gun with a burst, and both together: a reload rewrites only the gun that was reloaded.
    {
        FakeMem m;
        build_game(m);
        Config c;
        c.burst[kHeathen] = 4;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.burst_writes() == 1 && bc(m, kHeathen) == 4 && bp(m, kHeathen) == 0.0f && bursts_stock(m, {kHeathen}));
        e.restore();
        CHECK(bursts_stock(m));
        FakeMem n;
        build_game(n);
        Config d = burst_cfg(2);
        d.burst[kHeathen] = 30;
        Engine<FakeMem> f(n, kBase, d);
        f.check();
        CHECK(f.burst_writes() == 2 && bc(n, kDsg) == 2 && bc(n, kHeathen) == 30 && bp(n, kDsg) == 0.0f &&
              bp(n, kHeathen) == 0.0f);
        reload_burst(n, kHeathen);
        f.check();
        CHECK(f.burst_writes() == 3 && bc(n, kHeathen) == 30 && bc(n, kDsg) == 2);
        CHECK(n.logged("Hillinger Heathen burst 3 -> 30, pause 0.300 -> 0.000, read back 30 / 0.000 (the game had reloaded it)"));
        CHECK(!n.logged("read back 2 / 0.000 (the game had reloaded it)"));
        f.restore();
        CHECK(bursts_stock(n));
    }
    // Everything together: accuracy, pellets and burst written, restore puts all three paths back.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.burst[kDsg] = 2;
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && !e.bursts_stopped() && e.writes() == 2 && e.pellet_writes() == 1 &&
              e.burst_writes() == 1);
        CHECK(same(sp(m, kKz59), 0.5f) && pb(m, kKvga) == 0.0175f && bc(m, kDsg) == 2);
        // the accuracy path's own lines do not change when a burst gun is added
        FakeMem a;
        build_game(a);
        Engine<FakeMem> ea(a, kBase, two_rifles());
        ea.check();
        std::size_t same_lines = 0;
        for (const std::string& l : a.logs)
            same_lines += m.has_line(l) ? 1 : 0;
        CHECK(same_lines == a.logs.size() && e.writes() == ea.writes());
        e.restore();
        CHECK(all_untouched(m) && pellets_stock(m) && bursts_stock(m));
    }
    // Not loaded yet (count 0 and pause 0): wait quietly, never stop, accuracy is written meanwhile.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.burst[kDsg] = 2;
        m.put(data_at(kDsg) + kBurstCount, 0u);
        m.put(data_at(kDsg) + kBurstPause, 0.0f);
        Engine<FakeMem> e(m, kBase, c);
        for (int i = 0; i < 9; ++i)
            e.check();
        CHECK(!e.stopped() && !e.bursts_stopped() && e.writes() == 2 && e.burst_writes() == 0);
        CHECK(count_logs(m, "gunstats: Deever Tech DSG burst") == 0 && count_logs(m, "burst setting is still not loaded") == 0);
        CHECK(bc(m, kDsg) == 0 && bp(m, kDsg) == 0.0f);
        e.check(); // the 10th wait
        CHECK(count_logs(m, "gunstats: Deever Tech DSG burst setting is still not loaded (reads 0), waiting") == 1);
        for (int i = 0; i < 5; ++i)
            e.check();
        CHECK(count_logs(m, "still not loaded") == 1 && !e.bursts_stopped() && e.burst_writes() == 0); // once only
        reload_burst(m, kDsg); // the data arrives
        e.check();
        CHECK(!e.bursts_stopped() && e.burst_writes() == 1 && bc(m, kDsg) == 2 && bp(m, kDsg) == 0.0f);
        e.restore();
        CHECK(all_untouched(m) && bursts_stock(m));
        // burst-only ini and a zero that stays zero: nothing written, never stopped
        FakeMem z;
        build_game(z);
        z.put(data_at(kDsg) + kBurstCount, 0u);
        z.put(data_at(kDsg) + kBurstPause, 0.0f);
        Engine<FakeMem> ez(z, kBase, burst_cfg(2));
        for (int i = 0; i < 20; ++i)
            ez.check();
        CHECK(!ez.stopped() && !ez.bursts_stopped() && z.write_calls == 0 && all_untouched(z));
    }
    // Anything that is not stock (and not ours) stops the burst path only. Accuracy and pellets are written.
    struct Odd {
        std::uint32_t count;
        float pause;
    };
    for (const Odd o : {Odd{4, 0.3f}, Odd{3, 0.5f}, Odd{0, 0.3f}, Odd{2, 0.0f}, Odd{3, 0.0f}, Odd{1, 0.0f}, Odd{3, -1.0f}}) {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.burst[kDsg] = 2;
        m.put(data_at(kDsg) + kBurstCount, o.count);
        m.put(data_at(kDsg) + kBurstPause, o.pause);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && !e.pellets_stopped() && e.bursts_stopped() && e.writes() == 2 && e.pellet_writes() == 1 &&
              e.burst_writes() == 0);
        CHECK(same(sp(m, kKz59), 0.5f) && pb(m, kKvga) == 0.0175f); // the others are written
        CHECK(bc(m, kDsg) == o.count && bp(m, kDsg) == o.pause);     // no burst written
        CHECK(m.logged(str("gunstats: Deever Tech DSG has burst %u, pause %.3f, expected 3, pause 0.300, burst not written",
                           static_cast<unsigned>(o.count), static_cast<double>(o.pause))));
        const std::size_t lines = m.logs.size();
        const int calls = m.write_calls;
        e.check();
        CHECK(m.logs.size() == lines && m.write_calls == calls && e.bursts_stopped()); // stays stopped
        e.restore();
        CHECK(bc(m, kDsg) == o.count && bp(m, kDsg) == o.pause && all_untouched(m) && pellets_stock(m));
    }
    // A burst value of a gun that is not a target is never looked at.
    {
        FakeMem m;
        build_game(m);
        m.put(data_at(kHeathen) + kBurstCount, 9u);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        CHECK(!e.bursts_stopped() && bc(m, kDsg) == 2 && bc(m, kHeathen) == 9);
    }
    // Two guns on one weapon data: the burst stops, accuracy still written. Also with a gun that is no target.
    for (const std::size_t other : {kHeathen, kPistol}) {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.burst[kDsg] = 2;
        if (other == kHeathen)
            c.burst[other] = 3;
        share_data(m, other, kDsg);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.bursts_stopped() && e.writes() == 2 && e.burst_writes() == 0);
        CHECK(m.logged("use the same weapon data, burst not written") && m.logged(kGuns[kDsg].name));
        CHECK(bc(m, kDsg) == 3 && bp(m, kDsg) == kGuns[kDsg].pause && same(sp(m, kKz59), 0.5f));
        e.restore();
        CHECK(bursts_stock(m, {other}) && others_untouched(m, {other}));
    }
    // An unwritable place (count or pause): nothing written, not even for the other burst gun; the rest goes on.
    for (const std::uint32_t off : {kBurstCount, kBurstPause}) {
        for (const std::size_t bad : {kDsg, kHeathen}) {
            FakeMem m;
            build_game(m);
            Config c = two_rifles();
            c.batch[kKvga] = 0.0175f;
            c.burst[kDsg] = 2;
            c.burst[kHeathen] = 2;
            m.unwritable.insert(data_at(bad) + off);
            Engine<FakeMem> e(m, kBase, c);
            e.check();
            CHECK(!e.stopped() && !e.pellets_stopped() && e.bursts_stopped() && e.writes() == 2 && e.pellet_writes() == 1 &&
                  e.burst_writes() == 0);
            CHECK(m.logged(str("the %s burst setting is not writable, burst not written", kGuns[bad].name)));
            CHECK(bursts_stock(m) && pb(m, kKvga) == 0.0175f);
        }
    }
    // The burst data cannot be read: the burst stops, accuracy goes on.
    for (const std::uint32_t off : {kBurstCount, kBurstPause}) {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.burst[kDsg] = 2;
        for (std::uint32_t i = 0; i < 4; ++i)
            m.bytes.erase(data_at(kDsg) + off + i);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.bursts_stopped() && e.writes() == 2 && e.burst_writes() == 0);
        CHECK(m.logged("Deever Tech DSG burst setting is not readable, burst not written"));
        CHECK(m.logged("gunstats: Deever Tech DSG: block ") && m.logged("burst unreadable"));
    }
    // A write that does not hold (stored wrong, or refused): both values go back to stock, only the burst stops.
    {
        struct Case {
            std::uint32_t off;
            bool garble;
            const char* line;
        };
        for (const Case k : {Case{kBurstCount, true, "burst 7 (wanted 2), pause 0.000 (wanted 0.000); stock values put back"},
                             Case{kBurstPause, true, "burst 2 (wanted 2), pause 5.000 (wanted 0.000); stock values put back"},
                             Case{kBurstCount, false, "burst 3 (wanted 2), pause 0.000 (wanted 0.000); stock values put back"},
                             Case{kBurstPause, false, "burst 2 (wanted 2), pause 0.300 (wanted 0.000); stock values put back"}}) {
            FakeMem m;
            build_game(m);
            Config c = two_rifles();
            c.batch[kKvga] = 0.0175f;
            c.burst[kDsg] = 2;
            (k.garble ? m.garble_once : m.fail_once).insert(data_at(kDsg) + k.off);
            Engine<FakeMem> e(m, kBase, c);
            e.check();
            CHECK(!e.stopped() && !e.pellets_stopped() && e.bursts_stopped() && e.writes() == 2 && e.burst_writes() == 1);
            CHECK(bc(m, kDsg) == 3 && bp(m, kDsg) == 0.3f && bursts_stock(m) && pb(m, kKvga) == 0.0175f);
            CHECK(m.logged(std::string("gunstats: Deever Tech DSG burst write did not hold: ") + k.line));
            const std::size_t lines = m.logs.size();
            const int calls = m.write_calls;
            e.check();
            CHECK(m.logs.size() == lines && m.write_calls == calls); // stays stopped
            e.restore();
            CHECK(bursts_stock(m) && !m.logged("burst restored") && !m.logged("Deever Tech DSG burst data was reloaded"));
            CHECK(same(pb(m, kKvga), kGuns[kKvga].batch) && all_untouched(m));
        }
        // the rollback fails too: it says so, and the data is not ours any more
        FakeMem m;
        build_game(m);
        m.garble_once.insert(data_at(kDsg) + kBurstCount);
        m.writes_allowed[data_at(kDsg) + kBurstCount] = 1;
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        CHECK(e.bursts_stopped() && m.logged("could NOT put the stock values back") && bc(m, kDsg) == 7 && bp(m, kDsg) == 0.3f);
        e.restore();
        CHECK(m.logged("Deever Tech DSG burst data was reloaded or changed, nothing to restore") && bc(m, kDsg) == 7);
    }
    // The game reloads the data: the burst is written again, with the suffix.
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        reload_burst(m, kDsg);
        e.check();
        CHECK(!e.bursts_stopped() && e.burst_writes() == 2 && bc(m, kDsg) == 2 && bp(m, kDsg) == 0.0f);
        CHECK(m.has_line(burst_line(kDsg, 2, 2, 0.0f) + " (the game had reloaded it)"));
        e.restore();
        CHECK(bursts_stock(m));
    }
    // Restore: only if the same data still holds our count and no pause.
    for (const int which : {0, 1}) {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        if (which == 0)
            m.put(data_at(kDsg) + kBurstCount, 7u); // changed by the game
        else
            m.put(data_at(kDsg) + kBurstPause, 0.5f);
        e.restore();
        CHECK(m.logged("Deever Tech DSG burst data was reloaded or changed, nothing to restore"));
        CHECK(which == 0 ? bc(m, kDsg) == 7 && bp(m, kDsg) == 0.0f : bc(m, kDsg) == 2 && bp(m, kDsg) == 0.5f);
        CHECK(!m.logged("burst restored") && !m.logged("could not restore"));
    }
    {
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        // the game moved the weapon data: the old one is not ours to touch, the new one holds our values by chance
        const std::uint64_t moved = 0x600000000ull;
        m.put(moved + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kDsg));
        m.put(moved + kBurstCount, 2u);
        m.put(moved + kBurstPause, 0.0f);
        m.put(info_at(kDsg) + kInfoData, moved);
        m.put(data_at(kDsg) + kBurstCount, 9u);
        e.restore();
        CHECK(m.logged("burst data was reloaded or changed, nothing to restore") && bc(m, kDsg) == 9);
        CHECK(m.get<std::uint32_t>(moved + kBurstCount) == 2 && m.get<float>(moved + kBurstPause) == 0.0f);
    }
    {
        // the game loads fresh data at another address with stock inside: it is written, and restored there
        FakeMem m;
        build_game(m);
        Engine<FakeMem> e(m, kBase, burst_cfg(2));
        e.check();
        const std::uint64_t moved = 0x600000000ull;
        m.put(moved + kDataAccuracyHash, static_cast<std::uint32_t>(0xACC00000u + kDsg));
        m.put(moved + kBurstCount, 3u);
        m.put(moved + kBurstPause, 0.3f);
        m.put(info_at(kDsg) + kInfoData, moved);
        e.check();
        CHECK(e.burst_writes() == 2 && m.get<std::uint32_t>(moved + kBurstCount) == 2 && !e.bursts_stopped());
        e.restore();
        CHECK(m.get<std::uint32_t>(moved + kBurstCount) == 3 && m.get<float>(moved + kBurstPause) == 0.3f &&
              bc(m, kDsg) == 2);
    }
    // The path that stops does not stop the other one, whichever it is.
    {
        FakeMem m; // pellets stop (a wrong pellet value): the burst is still written
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.burst[kDsg] = 2;
        m.put(data_at(kKvga) + kBatchSpread, 0.07f);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(!e.stopped() && e.pellets_stopped() && !e.bursts_stopped() && e.writes() == 2 && e.pellet_writes() == 0 &&
              e.burst_writes() == 1 && bc(m, kDsg) == 2 && bp(m, kDsg) == 0.0f);
        e.restore();
        CHECK(bursts_stock(m) && pb(m, kKvga) == 0.07f);
        FakeMem n; // the burst stops (a wrong burst value): the pellets are still written, and the accuracy
        build_game(n);
        n.put(data_at(kDsg) + kBurstCount, 5u);
        Engine<FakeMem> f(n, kBase, c);
        f.check();
        CHECK(!f.stopped() && !f.pellets_stopped() && f.bursts_stopped() && f.writes() == 2 && f.pellet_writes() == 1 &&
              f.burst_writes() == 0 && pb(n, kKvga) == 0.0175f && same(sp(n, kKz59), 0.5f));
        const std::size_t kAz = find_gun("Girardi AZ1200");
        FakeMem s; // both stop (shared weapon data on each path), each on its own, and the accuracy path goes on
        build_game(s);
        Config both = c;
        both.burst[kHeathen] = 3;
        share_data(s, kAz, kKvga);
        share_data(s, kHeathen, kDsg);
        Engine<FakeMem> g(s, kBase, both);
        g.check();
        CHECK(!g.stopped() && g.pellets_stopped() && g.bursts_stopped() && g.writes() == 2 && g.pellet_writes() == 0 &&
              g.burst_writes() == 0 && same(sp(s, kKz59), 0.5f));
        FakeMem t; // the pellets stop (shared weapon data): the burst is still written
        build_game(t);
        share_data(t, kAz, kKvga);
        Engine<FakeMem> h(t, kBase, c);
        h.check();
        CHECK(!h.stopped() && h.pellets_stopped() && !h.bursts_stopped() && h.pellet_writes() == 0 && h.burst_writes() == 1 &&
              bc(t, kDsg) == 2);
    }
    // The accuracy path stopping (a wrong alt4 on any gun) means no burst is written either, and it is not "stopped".
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.burst[kDsg] = 2;
        m.put(block_at(kM306) + kAlt4Off, 0.5f);
        Engine<FakeMem> e(m, kBase, c);
        e.check();
        CHECK(e.stopped() && !e.bursts_stopped() && m.write_calls == 0 && bursts_stock(m));
    }
    // The game puts stock back again and again: capped per gun, accuracy and pellets untouched.
    {
        FakeMem m;
        build_game(m);
        Config c = two_rifles();
        c.batch[kKvga] = 0.0175f;
        c.burst[kDsg] = 2;
        Engine<FakeMem> e(m, kBase, c);
        for (int i = 0; i < kMaxWrites + 3 && !e.bursts_stopped(); ++i) {
            e.check();
            reload_burst(m, kDsg);
        }
        CHECK(e.bursts_stopped() && !e.stopped() && !e.pellets_stopped() && e.burst_writes() == kMaxWrites &&
              e.writes() == 2 && e.pellet_writes() == 1);
        CHECK(m.logged("Deever Tech DSG: the game put the stock burst back 10 times, giving up"));
        CHECK(bursts_stock(m) && same(sp(m, kKz59), 0.5f) && pb(m, kKvga) == 0.0175f);
    }
}

// The cap only catches a game that fights us: a save reload now and then (stock again, written again) never adds up.
static void cap_tests()
{
    struct Path {
        Config cfg;
        void (*reload)(FakeMem&);       // the game puts stock back
        bool (*stopped)(const Engine<FakeMem>&);
        int (*writes)(const Engine<FakeMem>&);
        int guns;                        // guns of this path that are reloaded together
    };
    Config acc = two_rifles(), pel, bur = burst_cfg(2);
    pel.batch[kKvga] = 0.0175f;
    const std::array<Path, 3> paths = {
        Path{acc,
             [](FakeMem& m) {
                 build_block(m, block_at(kKz59), kKz59);
                 build_block(m, block_at(kFra), kFra);
             },
             [](const Engine<FakeMem>& e) { return e.stopped(); }, [](const Engine<FakeMem>& e) { return e.writes(); }, 2},
        Path{pel, [](FakeMem& m) { m.put(data_at(kKvga) + kBatchSpread, kGuns[kKvga].batch); },
             [](const Engine<FakeMem>& e) { return e.pellets_stopped(); },
             [](const Engine<FakeMem>& e) { return e.pellet_writes(); }, 1},
        Path{bur, [](FakeMem& m) { reload_burst(m, kDsg); },
             [](const Engine<FakeMem>& e) { return e.bursts_stopped(); },
             [](const Engine<FakeMem>& e) { return e.burst_writes(); }, 1},
    };
    for (const Path& p : paths) {
        // 30 save reloads, each followed by kHeldChecks checks that find our values in place: never gives up.
        {
            FakeMem m;
            build_game(m);
            Engine<FakeMem> e(m, kBase, p.cfg);
            for (int reload = 0; reload < 30; ++reload) {
                p.reload(m);
                e.check(); // written again
                for (int held = 0; held < kHeldChecks; ++held)
                    e.check();
            }
            CHECK(!e.stopped() && !e.pellets_stopped() && !e.bursts_stopped());
            CHECK(p.writes(e) == 30 * p.guns && !m.logged("giving up"));
        }
        // The same with 4 checks in between: that does not reset the count, so it gives up at kMaxWrites in a row.
        {
            FakeMem m;
            build_game(m);
            Engine<FakeMem> e(m, kBase, p.cfg);
            for (int reload = 0; reload < 30 && !p.stopped(e); ++reload) {
                p.reload(m);
                e.check();
                for (int held = 0; held < kHeldChecks - 1; ++held)
                    e.check();
            }
            CHECK(p.stopped(e) && p.writes(e) == kMaxWrites * p.guns && m.logged("giving up"));
        }
        // Rewrites in a row from before count: 9 immediate put-backs, then a quiet spell resets, then 9 more are fine.
        {
            FakeMem m;
            build_game(m);
            Engine<FakeMem> e(m, kBase, p.cfg);
            for (int i = 0; i < kMaxWrites - 1; ++i) {
                p.reload(m);
                e.check();
            }
            for (int held = 0; held < kHeldChecks; ++held)
                e.check();
            for (int i = 0; i < kMaxWrites - 1; ++i) {
                p.reload(m);
                e.check();
            }
            CHECK(!p.stopped(e) && p.writes(e) == 2 * (kMaxWrites - 1) * p.guns);
            p.reload(m); // the 10th in a row is still written, the 11th is refused
            e.check();
            CHECK(!p.stopped(e) && p.writes(e) == (2 * (kMaxWrites - 1) + 1) * p.guns);
            p.reload(m);
            e.check();
            CHECK(p.stopped(e) && m.logged("giving up"));
        }
    }
}

static double group_of(const Config& c, std::size_t gun)
{
    const double s = static_cast<double>(*c.spread[gun]), a = static_cast<double>(*c.aim[gun]);
    return 120.0 * s * (1.0 - (1.0 - a) * (1.0 - a));
}

int main(int argc, char** argv)
{
    // the table
    CHECK(kGuns.size() == 40);
    CHECK(joaat("weaponspec_pistol_service_default") == kGuns[find_gun("Duke 1922")].hash); // name from VISE's catalogue
    CHECK(kFirstPistol == 0 && kLastGun == kGuns.size() - 1);
    CHECK(kLastRevolver < kFirstRifle && kLastRifle < kFirstSniper && kLastSniper < kFirstMachineGun &&
          kFirstMachineGun < kFirstShotgun);
    CHECK(kLastRifle - kFirstRifle == 8 && kLastSniper - kFirstSniper == 3 && kLastRevolver - kFirstPistol == 10 &&
          kLastGun - kFirstShotgun == 6);
    for (std::size_t i = 0; i < kGuns.size(); ++i) {
        const Gun& g = kGuns[i];
        CHECK(g.spread >= kMinSpread && g.spread <= kMaxSpread && g.aim >= kMinAim && g.aim <= kMaxAim);
        const bool sniper = i >= kFirstSniper && i <= kLastSniper, shotgun = i >= kFirstShotgun;
        CHECK(g.alt4 == (sniper ? 0.01f : -1.0f));
        CHECK(shotgun ? g.alt3 == -1.0f : g.alt3 > 0.0f && g.alt3 < g.spread);
        CHECK(std::strlen(g.name) > 0 && std::strlen(g.name) < 60);
    }
    // all hashes and all names are unique
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            CHECK(kGuns[i].hash != kGuns[j].hash && std::string_view(kGuns[i].name) != std::string_view(kGuns[j].name));
    CHECK(find_gun("Kozlov KZ-59") != find_gun("AdB FRA") && find_gun("No Such Gun") == kGuns.size());
    // stock values of the named guns
    CHECK(same(kGuns[kKz59].spread, 2.5f) && same(kGuns[kKz59].alt3, 2.25f) && same(kGuns[kKz59].aim, 0.2f));
    CHECK(same(kGuns[kFra].spread, 2.5f) && same(kGuns[kFra].alt3, 2.25f) && same(kGuns[kFra].aim, 0.2f));
    CHECK(same(kGuns[kDuke556].spread, 2.5f) && same(kGuns[kDuke556].alt3, 2.25f) && same(kGuns[kDuke556].aim, 0.15f));
    CHECK(same(kGuns[kM306].spread, 2.0f) && same(kGuns[kM306].alt3, 1.8f) && same(kGuns[kM306].aim, 0.07f));
    CHECK(same(kGuns[kPistol].spread, 3.0f) && same(kGuns[kPistol].alt3, 2.7f) && same(kGuns[kPistol].aim, 0.05f));
    CHECK(same(kGuns[kShotgun].spread, 2.0f) && kGuns[kShotgun].alt3 == -1.0f && same(kGuns[kShotgun].aim, 0.05f));
    CHECK(same(kGuns[kSniper].spread, 3.0f) && same(kGuns[kSniper].alt3, 2.7f) && same(kGuns[kSniper].aim, 0.25f) &&
          kGuns[kSniper].alt4 == 0.01f);
    // pellet spread: stock values of the shotguns, 0 for every other gun
    CHECK(kBatchSpread == 0x130 && kMinBatch == 0.005f && kMaxBatch == 0.2f);
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        CHECK(i >= kFirstShotgun ? kGuns[i].batch >= kMinBatch && kGuns[i].batch <= kMaxBatch : kGuns[i].batch == 0.0f);
    CHECK(kGuns[kMoreland].batch == 0.08f && kGuns[find_gun("Girardi AZ1200")].batch == 0.05f &&
          kGuns[kShotgun].batch == 0.08f && kGuns[find_gun("Goodwin Comshot 12")].batch == 0.08f &&
          kGuns[kKvga].batch == 0.05f && kGuns[find_gun("Mason & Keen Longshot")].batch == 0.09f &&
          kGuns[kLastGun].batch == 0.09f);
    // burst: only the DSG and the Heathen have one (3 rounds, 0.3 s pause), every other gun has no burst mode
    CHECK(kBurstCount == 0x40 && kBurstPause == 0x44 && kBurstMin == 2 && kBurstMax == 30);
    for (std::size_t i = 0; i < kGuns.size(); ++i)
        CHECK(i == kDsg || i == kHeathen ? kGuns[i].burst == 3 && kGuns[i].pause == 0.3f
                                         : kGuns[i].burst == 0 && kGuns[i].pause == 0.0f);
    for (const Field& f : kFields)
        CHECK(f.offset + 4 <= kAccuracySize);
    CHECK(kFields[0].offset == kSpread && kFields[kAlt3].offset == kAlt3Off);
    CHECK(std::string_view(kFields[kAlt3].name) == "alt3" && std::string_view(kFields[kAlt4].name) == "alt4");
    CHECK(kAimError == 0x4C && kFields[kAim].offset == 0x4C && std::string_view(kFields[kAim].name) == "aimError");
    CHECK(kAim == kFields.size() - 1 && kFields[0].offset == 0x24 && kFields[1].offset == 0x34 && kFields[2].offset == 0x38);
    CHECK(kCode[2].rva == 0x00B1D380u && kCode[2].bytes[0] == 0x48 && kCode[2].bytes[28] == 0x4C && kCode[2].bytes[29] == 0xE8);
    CHECK(same(scaled_alt3(kKz59, 0.5f), 0.45f) && same(scaled_alt3(kKz59, 2.5f), 2.25f) && same(scaled_alt3(kKz59, 10.0f), 9.0f));
    CHECK(same(scaled_alt3(kM306, 1.0f), 0.9f));
    // alt3 "not set" stays -1 whatever the spread
    for (const float s : {0.1f, 0.5f, 2.0f, 10.0f})
        CHECK(scaled_alt3(kShotgun, s) == -1.0f);

    // spread values
    CHECK(is(spread_of("0.5").spread[kKz59], 0.5f) && spread_of("0.5").bad_lines == 0 && !spread_of("0.5").aim[kKz59]);
    CHECK(is(spread_of("0.01").spread[kKz59], kMinSpread));
    CHECK(is(spread_of("99").spread[kKz59], kMaxSpread));
    CHECK(is(spread_of("10").spread[kKz59], 10.0f) && is(spread_of("0.1").spread[kKz59], 0.1f));
    for (const char* bad : {"0", "-1", "nan", "inf", "abc", "", "0.5x", "0,5", "Stock", "STOCK", "stock x"}) {
        CHECK(!spread_of(bad).spread[kKz59] && spread_of(bad).bad_lines == 1);
        CHECK(!aim_of(bad).aim[kKz59] && aim_of(bad).bad_lines == 1);
    }
    // aim error values
    CHECK(is(aim_of("0.04").aim[kKz59], 0.04f) && aim_of("0.04").bad_lines == 0 && !aim_of("0.04").spread[kKz59]);
    CHECK(is(aim_of("0.001").aim[kKz59], kMinAim) && is(aim_of("5").aim[kKz59], kMaxAim) && is(aim_of("1").aim[kKz59], 1.0f));
    CHECK(is(aim_of("0.01").aim[kKz59], 0.01f));
    // stock
    CHECK(!spread_of("stock").spread[kKz59] && spread_of("stock").bad_lines == 0);
    CHECK(!aim_of("stock").aim[kKz59] && aim_of("stock").bad_lines == 0);
    CHECK(!parse_ini("Kozlov KZ-59 = 1\nKozlov KZ-59 = stock").spread[kKz59]);
    CHECK(!parse_ini("Kozlov KZ-59 = 1\nKozlov KZ-59 = oops").spread[kKz59] && parse_ini("Kozlov KZ-59 = 1\nKozlov KZ-59 = oops").bad_lines == 1);
    // sections
    {
        const Config c = parse_ini("[spread]\nKozlov KZ-59 = 0.5\nAdB FRA = 0.7\nDuke 556 = stock\n"
                                   "[aim_error]\nKozlov KZ-59 = 0.04\nDuke 556 = 0.1\nHillinger M306 = 0.03\n");
        CHECK(c.bad_lines == 0);
        CHECK(is(c.spread[kKz59], 0.5f) && is(c.spread[kFra], 0.7f) && !c.spread[kDuke556] && !c.spread[kM306]);
        CHECK(is(c.aim[kKz59], 0.04f) && !c.aim[kFra] && is(c.aim[kDuke556], 0.1f) && is(c.aim[kM306], 0.03f));
        CHECK(target_count(c) == 4);
        CHECK(same(wanted(c, kFra)[0], 0.7f) && same(wanted(c, kFra)[1], 0.63f) && same(wanted(c, kFra)[2], 0.2f));
        CHECK(same(wanted(c, kDuke556)[0], 2.5f) && same(wanted(c, kDuke556)[1], 2.25f) && same(wanted(c, kDuke556)[2], 0.1f));
    }
    CHECK(is(parse_ini("[ aim_error ]\nAdB FRA = 0.1").aim[kFra], 0.1f));
    // old ini without sections
    {
        const Config c = parse_ini("enabled = 1\nKozlov KZ-59 = 0.5\n");
        CHECK(is(c.spread[kKz59], 0.5f) && !c.aim[kKz59] && c.bad_lines == 0 && target_count(c) == 1);
    }
    // every gun is a valid key in both sections and before any section, and only that gun is set
    for (std::size_t g = 0; g < kGuns.size(); ++g) {
        const Config c = parse_ini(str("[spread]\n%s = 1.5\n[aim_error]\n%s = 0.5\n", kGuns[g].name, kGuns[g].name));
        CHECK(c.bad_lines == 0 && is(c.spread[g], 1.5f) && is(c.aim[g], 0.5f) && target_count(c) == 1);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(i == g || (!c.spread[i] && !c.aim[i]));
        const Config old = parse_ini(str("%s = 1.5\n", kGuns[g].name));
        CHECK(old.bad_lines == 0 && is(old.spread[g], 1.5f) && !old.aim[g]);
    }
    {
        const Config c = parse_ini("[aim_error]\nGirardi ES9 = stock");
        CHECK(c.bad_lines == 0 && target_count(c) == 0);
        const Config p = parse_ini("[aim_error]\nKlose K17 = 0.01");
        CHECK(p.bad_lines == 0 && is(p.aim[kPistol], 0.01f) && target_count(p) == 1);
    }
    CHECK(parse_ini("Nonsense Gun = 1").bad_lines == 1);
    // unknown section: its gun lines are bad lines, and the next known section works again
    {
        const Config c = parse_ini("[recoil]\nKozlov KZ-59 = 1\nAdB FRA = 2\n[spread]\nDuke 556 = 1\n");
        CHECK(c.bad_lines == 2 && !c.spread[kKz59] && !c.spread[kFra] && is(c.spread[kDuke556], 1.0f));
        CHECK(parse_ini("[spread\nKozlov KZ-59 = 1").bad_lines == 2);
    }
    // enabled and allow_shared work in any section
    CHECK(!parse_ini("[aim_error]\nenabled = 0").enabled && parse_ini("[recoil]\nallow_shared = 1").allow_shared);
    CHECK(parse_ini("[recoil]\nallow_shared = 1").bad_lines == 0);
    CHECK(!parse_ini("enabled = 0").enabled && parse_ini("enabled=1").enabled);
    CHECK(!parse_ini("enabled = yes").enabled && parse_ini("enabled = yes").bad_lines == 1);
    CHECK(parse_ini("allow_shared = 1").allow_shared && !parse_ini("").allow_shared);
    CHECK(is(parse_ini("AdB FRA = 1").spread[kFra], 1.0f) && parse_ini("AdB FRA = 1").bad_lines == 0);
    CHECK(is(parse_ini("\xEF\xBB\xBF; note\r\n[spread]\r\nKozlov KZ-59 = 1 ; tight\r\n").spread[kKz59], 1.0f));
    CHECK(target_count(parse_ini("")) == 0 && target_count(parse_ini("[spread]\nKozlov KZ-59 = 2.5")) == 0);
    CHECK(target_count(parse_ini("[aim_error]\nKozlov KZ-59 = 0.2")) == 0);

    // pellet_spread section
    CHECK(is(pellet_of("0.0175").batch[kKvga], 0.0175f) && pellet_of("0.0175").bad_lines == 0);
    CHECK(!pellet_of("0.0175").spread[kKvga] && !pellet_of("0.0175").aim[kKvga] && target_count(pellet_of("0.0175")) == 0);
    CHECK(batch_target_count(pellet_of("0.0175")) == 1 && batch_target_count(pellet_of("0.05")) == 0);
    CHECK(is(pellet_of("0.001").batch[kKvga], kMinBatch) && is(pellet_of("5").batch[kKvga], kMaxBatch));
    CHECK(is(pellet_of("0.005").batch[kKvga], 0.005f) && is(pellet_of("0.2").batch[kKvga], 0.2f));
    for (const char* bad : {"0", "-1", "nan", "inf", "abc", "", "0.02x", "0,02", "Stock"})
        CHECK(!pellet_of(bad).batch[kKvga] && pellet_of(bad).bad_lines == 1);
    CHECK(!pellet_of("stock").batch[kKvga] && pellet_of("stock").bad_lines == 0);
    CHECK(!parse_ini("[pellet_spread]\nKozlov KVGA-12 = 0.02\nKozlov KVGA-12 = stock").batch[kKvga]);
    CHECK(parse_ini("[ pellet_spread ]\nKozlov KVGA-12 = 0.02").bad_lines == 0);
    // a gun without pellets is not understood, with any value, and nothing is set
    for (std::size_t g = 0; g < kFirstShotgun; ++g) {
        for (const char* v : {"0.02", "stock", "0.001"}) {
            const Config c = parse_ini(str("[pellet_spread]\n%s = %s\n", kGuns[g].name, v));
            CHECK(c.bad_lines == 1 && !c.batch[g] && batch_target_count(c) == 0 && target_count(c) == 0);
        }
    }
    // every shotgun is a valid key in the section, and only there
    for (std::size_t g = kFirstShotgun; g < kGuns.size(); ++g) {
        const Config c = parse_ini(str("[pellet_spread]\n%s = 0.02\n", kGuns[g].name));
        CHECK(c.bad_lines == 0 && is(c.batch[g], 0.02f) && batch_target_count(c) == 1 && target_count(c) == 0);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(i == g || !c.batch[i]);
        const Config other = parse_ini(str("[spread]\n%s = 0.5\n[aim_error]\n%s = 0.1\n", kGuns[g].name, kGuns[g].name));
        CHECK(!other.batch[g] && batch_target_count(other) == 0);
    }
    // the sections do not mix, and a section after [pellet_spread] works again
    {
        const Config c = parse_ini("[pellet_spread]\nKozlov KVGA-12 = 0.02\n[spread]\nKozlov KZ-59 = 0.5\n"
                                   "[aim_error]\nKozlov KZ-59 = 0.04\n[pellet_spread]\nGirardi Super400 = 0.03 ; ok\n");
        CHECK(c.bad_lines == 0 && is(c.batch[kKvga], 0.02f) && is(c.batch[kShotgun], 0.03f) && !c.batch[kKz59]);
        CHECK(is(c.spread[kKz59], 0.5f) && is(c.aim[kKz59], 0.04f) && !c.spread[kKvga] && !c.aim[kKvga]);
        CHECK(target_count(c) == 1 && batch_target_count(c) == 2);
    }
    // enabled and allow_shared work in this section too
    CHECK(!parse_ini("[pellet_spread]\nenabled = 0").enabled && parse_ini("[pellet_spread]\nallow_shared = 1").allow_shared);

    // burst section: whole numbers 2 to 30, only for a gun with a stock burst
    for (const char* ok : {"2", "3", "4", "29", "30", "02", "2 ; two"}) {
        const Config c = burst_of(ok);
        CHECK(c.bad_lines == 0 && c.burst[kDsg].has_value() && burst_target_count(c) == 1 && target_count(c) == 0 &&
              batch_target_count(c) == 0);
        CHECK(!c.spread[kDsg] && !c.aim[kDsg] && !c.batch[kDsg]);
    }
    CHECK(*burst_of("2").burst[kDsg] == 2 && *burst_of("3").burst[kDsg] == 3 && *burst_of("30").burst[kDsg] == 30);
    for (const char* bad : {"0", "1", "31", "100", "-2", "2.5", "3.0", "1e1", "0x3", "+3", "abc", "", "stock", "Stock", "2x", "2,5"}) {
        const Config c = burst_of(bad);
        CHECK(c.bad_lines == 1 && !c.burst[kDsg] && burst_target_count(c) == 0);
    }
    // a later bad line takes the value back, like the other sections
    CHECK(!parse_ini("[burst]\nDeever Tech DSG = 2\nDeever Tech DSG = 31").burst[kDsg]);
    // a gun without a stock burst is not understood, with any value
    for (std::size_t g = 0; g < kGuns.size(); ++g) {
        if (g == kDsg || g == kHeathen)
            continue;
        for (const char* v : {"2", "3", "30", "0"}) {
            const Config c = parse_ini(str("[burst]\n%s = %s\n", kGuns[g].name, v));
            CHECK(c.bad_lines == 1 && !c.burst[g] && burst_target_count(c) == 0 && target_count(c) == 0);
        }
    }
    // both guns that have a burst are valid keys in the section, and only there
    for (const std::size_t g : {kDsg, kHeathen}) {
        const Config c = parse_ini(str("[burst]\n%s = 4\n", kGuns[g].name));
        CHECK(c.bad_lines == 0 && c.burst[g] == 4 && burst_target_count(c) == 1);
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(i == g || !c.burst[i]);
        const Config other = parse_ini(str("[spread]\n%s = 0.5\n[aim_error]\n%s = 0.1\n[pellet_spread]\n%s = 0.02\n",
                                           kGuns[g].name, kGuns[g].name, kGuns[g].name));
        CHECK(!other.burst[g] && burst_target_count(other) == 0 && other.bad_lines == 1); // the pellet line is bad
    }
    // the sections do not mix, and a section after [burst] works again
    {
        const Config c = parse_ini("[burst]\nDeever Tech DSG = 2\n[spread]\nKozlov KZ-59 = 0.5\n"
                                   "[pellet_spread]\nKozlov KVGA-12 = 0.02\n[burst]\nHillinger Heathen = 3 ; ok\n");
        CHECK(c.bad_lines == 0 && c.burst[kDsg] == 2 && c.burst[kHeathen] == 3 && is(c.spread[kKz59], 0.5f) &&
              is(c.batch[kKvga], 0.02f) && !c.spread[kDsg] && !c.batch[kDsg]);
        CHECK(target_count(c) == 1 && batch_target_count(c) == 1 && burst_target_count(c) == 2);
    }
    CHECK(parse_ini("[ burst ]\nDeever Tech DSG = 2").bad_lines == 0 && !parse_ini("[burst]\nenabled = 0").enabled &&
          parse_ini("[burst]\nallow_shared = 1").allow_shared);

    if (argc > 1) {
        std::ifstream in(argv[1], std::ios::binary);
        const std::string text(std::istreambuf_iterator<char>(in), {});
        const Config c = parse_ini(text);
        CHECK(!text.empty() && c.enabled && !c.allow_shared && c.bad_lines == 0);
        CHECK(text.find("[spread]") != std::string::npos && text.find("[aim_error]") != std::string::npos);
        // all guns are targets and every gun has both a spread and an aim value
        CHECK(target_count(c) == static_cast<int>(kGuns.size()));
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            CHECK(c.spread[i].has_value() && c.aim[i].has_value() && is_target(c, i));
            CHECK(text.find(std::string("\n") + kGuns[i].name + " = ") != std::string::npos);
        }
        CHECK(is(c.spread[kKz59], 0.5f) && is(c.aim[kKz59], 0.04f));
        CHECK(is(c.spread[kFra], 0.5f) && is(c.aim[kFra], 0.032f));
        // pellet spread: the seven shotguns, one pattern for all
        CHECK(text.find("[pellet_spread]") != std::string::npos && batch_target_count(c) == 7);
        for (std::size_t i = 0; i < kGuns.size(); ++i) {
            CHECK(c.batch[i].has_value() == (kGuns[i].batch > 0.0f));
            if (c.batch[i]) {
                CHECK(is_batch_target(c, i) && *c.batch[i] >= kMinBatch && *c.batch[i] <= kMaxBatch);
                CHECK(is(*c.batch[i], 0.0175f));
            }
        }
        // every rifle and sniper groups tighter than every pistol and revolver: 120 * spread * (1 - (1 - aim)^2)
        for (std::size_t r = kFirstRifle; r <= kLastSniper; ++r)
            for (std::size_t p = kFirstPistol; p <= kLastRevolver; ++p)
                CHECK(group_of(c, r) < group_of(c, p));
        // burst: only the DSG, 2 rounds; the Heathen is not enabled
        CHECK(text.find("[burst]") != std::string::npos && burst_target_count(c) == 1);
        CHECK(c.burst[kDsg] == 2 && !c.burst[kHeathen] && is_burst_target(c, kDsg) && !is_burst_target(c, kHeathen));
        for (std::size_t i = 0; i < kGuns.size(); ++i)
            CHECK(i == kDsg || !c.burst[i]);
        shipped_engine_test(c);
    }

    engine_tests();
    rollback_tests();
    pellet_tests();
    falloff_tests();
    burst_tests();
    cap_tests();
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
