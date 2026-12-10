// Trainer logic against a fake host: which natives each feature calls, with which cells, and that
// nothing is called when the native table does not bind what a feature needs.
#include "../samples/trainer/trainer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

int g_fail = 0, g_checks = 0;
#define CHECK(x) do { ++g_checks; if (!(x)) { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

// ------------------------------------------------------------------ fake host
struct Call {
    std::uint64_t hash;
    std::vector<std::uint64_t> args;
};
std::vector<Call> g_calls;
std::uint64_t g_hash;
std::vector<std::uint64_t> g_args;
alignas(16) std::uint64_t g_ret[4];
std::set<std::uint64_t> g_bound;
std::set<std::uint64_t> g_faults;
bool g_lastOk=false;
bool g_deferResource=false;
shvi_tick_fn g_resourceFn=nullptr;
void* g_resourceUser=nullptr;
std::uint64_t g_resourceOwner=0;
std::map<std::uint64_t, std::vector<std::uint64_t>> g_results;
std::vector<std::string> g_log;
std::vector<shvi_entity_ref> g_vehicles, g_peds;
std::optional<trainer::Vec3> g_safeGround;
std::optional<float> g_groundZ;
std::optional<std::pair<float, float>> g_viWaypoint;  // VI_GET_WAYPOINT (Z-ROX WaypointMgr read)  // GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD hits when probed from above it
std::optional<std::uint32_t> g_onlyWeapon;
// 2.1.3 weapon giving: VI_WEAPON_CATALOG triples {hash, group, flags}, VI_WEAPON_NAME names, what the player holds.
std::vector<std::uint32_t> g_viCatalog;
std::map<std::uint32_t, std::string> g_viNames;
std::uint32_t g_heldWeapon = 0;
std::int32_t g_maxAmmo = 0;
// 2.1.5 money: the wallet, the bank, other items, and how the fake inventory answers.
std::int64_t g_wallet = 0, g_bank = 0, g_walletCap = 20000;
std::map<std::uint32_t, std::int64_t> g_items;
bool g_retryUntilAny = false, g_noBank = false, g_limitMissing = false, g_refuseItems = false;

std::uint64_t H(const char* n) { return shvi::sdk::EngineHash(n); }
void Init(std::uint64_t h) { g_hash = h; g_args.clear(); }
void Push(std::uint64_t v) { g_args.push_back(v); }
std::uint64_t* CallFn() {
    g_calls.push_back({g_hash, g_args});
    std::memset(g_ret, 0, sizeof(g_ret));
    g_lastOk=!g_faults.count(g_hash);
    if(!g_lastOk) return g_ret;
    if (auto it = g_results.find(g_hash); it != g_results.end())
        for (std::size_t i = 0; i < it->second.size() && i < 4; ++i) g_ret[i] = it->second[i];
    if (g_hash == H("HAS_PED_GOT_WEAPON") && g_onlyWeapon && g_args.size() >= 3)
        g_ret[0] = g_args[2] == *g_onlyWeapon;
    if (g_hash == H("GET_SAFE_COORD_FOR_PED") && g_ret[0] && g_args.size() == 5 && g_safeGround) {
        auto* position = reinterpret_cast<trainer::Vec3*>(static_cast<std::uintptr_t>(g_args[3]));
        *position = *g_safeGround;
    }
    if (g_hash == H("VI_GET_WAYPOINT") && g_args.size() == 2 && g_viWaypoint) {
        *reinterpret_cast<float*>(static_cast<std::uintptr_t>(g_args[0])) = g_viWaypoint->first;
        *reinterpret_cast<float*>(static_cast<std::uintptr_t>(g_args[1])) = g_viWaypoint->second;
        g_ret[0] = 1;
    }
    if (g_hash == H("VI_WEAPON_CATALOG") && g_args.size() == 2) {
        auto* out = reinterpret_cast<std::uint32_t*>(static_cast<std::uintptr_t>(g_args[0]));
        const auto n = static_cast<std::int32_t>(g_viCatalog.size() / 3), max = static_cast<std::int32_t>(g_args[1]);
        for (std::int32_t i = 0; out && i < n && i < max; ++i)
            for (int k = 0; k < 3; ++k) out[3 * i + k] = g_viCatalog[static_cast<std::size_t>(3 * i + k)];
        g_ret[0] = static_cast<std::uint64_t>(n);
    }
    if (g_hash == H("VI_WEAPON_NAME") && g_args.size() == 3) {
        auto it = g_viNames.find(static_cast<std::uint32_t>(g_args[0]));
        auto* out = reinterpret_cast<char*>(static_cast<std::uintptr_t>(g_args[1]));
        const std::string name = it == g_viNames.end() ? std::string() : it->second;
        std::snprintf(out, static_cast<std::size_t>(g_args[2]), "%s", name.c_str());
        g_ret[0] = name.size();
    }
    if (g_hash == H("GET_CURRENT_PED_WEAPON") && g_args.size() == 5) {
        *reinterpret_cast<std::uint32_t*>(static_cast<std::uintptr_t>(g_args[2])) = g_heldWeapon;
        g_ret[0] = g_heldWeapon != 0;
    }
    if (g_hash == H("GET_MAX_AMMO") && g_args.size() == 4 && g_maxAmmo > 0) {
        *reinterpret_cast<std::int32_t*>(static_cast<std::uintptr_t>(g_args[2])) = g_maxAmmo;
        g_ret[0] = 1;
    }
    if (g_hash == H("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD") && g_args.size() == 4 && g_groundZ
        && shvi_u2f(g_args[1]) >= *g_groundZ) {
        *reinterpret_cast<float*>(static_cast<std::uintptr_t>(g_args[2])) = *g_groundZ;
        g_ret[0] = 1;
    }
    if (g_hash == H("VI_CASH") && g_args.size() == 1)
        g_ret[0] = static_cast<std::uint64_t>(static_cast<std::int32_t>(g_args[0]) == 1 ? g_bank : g_wallet);
    if (g_hash == H("VI_ITEM_COUNT") && g_args.size() == 1) g_ret[0] = static_cast<std::uint64_t>(g_items[static_cast<std::uint32_t>(g_args[0])]);
    if (g_hash == H("VI_GIVE_ITEM") && g_args.size() == 3) {
        const auto item = static_cast<std::uint32_t>(g_args[0]);
        const auto count = static_cast<std::int32_t>(g_args[1]);
        std::int32_t r = 1;
        if (g_retryUntilAny && !g_args[2]) r = 3;
        else if (g_refuseItems || (item == 0x7C407083u && g_wallet >= g_walletCap)) r = -4;
        else if (item == 0x7C407083u) g_wallet = std::min(g_wallet + count, g_walletCap);  // lands at once here
        else g_items[item] += count;
        g_ret[0] = static_cast<std::uint64_t>(static_cast<std::int64_t>(r));
    }
    if (g_hash == H("VI_SET_BANK") && g_args.size() == 2) {
        std::int64_t r;
        if (g_retryUntilAny && !g_args[1]) r = -3;
        else if (g_noBank) r = -1;
        else r = g_bank = static_cast<std::int64_t>(g_args[0]);
        g_ret[0] = static_cast<std::uint64_t>(r);
    }
    if (g_hash == H("VI_WALLET_LIMIT") && g_args.size() == 1) {
        const auto set = static_cast<std::int32_t>(g_args[0]);
        if (set == 1) g_walletCap = 99999999;
        if (set == 0) g_walletCap = 20000;
        g_ret[0] = static_cast<std::uint64_t>(static_cast<std::int64_t>(g_limitMissing ? -1 : g_walletCap > 20000 ? 1 : 0));
        if (g_limitMissing) g_walletCap = 20000;
    }
    return g_ret;
}
int Exists(std::uint64_t h) { return g_bound.count(h) ? 1 : 0; }
void LogFn(const char* m) { g_log.emplace_back(m); }
int WorldGetAll(std::uint32_t kind, shvi_entity_ref* out, int max) {
    const auto& v = kind == SHVI_ENTITY_VEHICLE ? g_vehicles : g_peds;
    if (!out) return static_cast<int>(v.size());
    for (int i = 0; i < max && i < static_cast<int>(v.size()); ++i) out[i] = v[static_cast<std::size_t>(i)];
    return static_cast<int>(v.size());
}

bool DispatchFakeResource() {
    const auto it=g_results.find(H("VI_CAMERA_CONTEXT_TOKEN"));
    if(!g_resourceFn || it==g_results.end() || it->second.empty() || !it->second[0] || (g_resourceOwner && g_resourceOwner!=it->second[0])) return false;
    const auto fn=std::exchange(g_resourceFn,nullptr);
    fn(g_resourceUser);
    return true;
}
shvi_api MakeApi() {
    shvi_api a{};
    a.size = sizeof(a);
    a.abi_major = SHVI_ABI_MAJOR;
    a.abi_minor = SHVI_ABI_MINOR;
    a.log = LogFn;
    a.native_init = Init;
    a.native_push64 = Push;
    a.native_call = CallFn;
    a.native_last_call_ok = [] { return g_lastOk ? 1 : 0; };
    a.resource_tick_request = [](shvi_tick_fn fn,void* user,std::uint64_t token,int cancel) {
        if(cancel) {g_resourceFn=nullptr;g_resourceUser=nullptr;g_resourceOwner=0;return SHVI_OK;}
        g_resourceFn=fn;g_resourceUser=user;g_resourceOwner=token;
        if(!g_deferResource) DispatchFakeResource();
        return SHVI_OK;
    };
    a.world_get_all = WorldGetAll;
    a.native_exists = Exists;
    a.script_wait = [](std::uint32_t) {};
    return a;
}

const shvi_entity_ref kPed{0x1111, 0x2222}, kVeh{0x3333, 0x4444};
std::uint64_t F(float f) { return shvi_f2u(f); }
std::uint64_t PackXY(float x, float y) { return F(x) | (F(y) << 32); }

const Call* Last(const char* name) {
    for (auto it = g_calls.rbegin(); it != g_calls.rend(); ++it)
        if (it->hash == H(name)) return &*it;
    return nullptr;
}
int Count(const char* name) {
    int n = 0;
    for (auto& c : g_calls) n += c.hash == H(name) ? 1 : 0;
    return n;
}

void Reset(bool bindAll) {
    g_calls.clear();
    g_results.clear();
    g_bound.clear();
    g_faults.clear();
    g_lastOk=false;
    g_deferResource=false;g_resourceFn=nullptr;g_resourceUser=nullptr;g_resourceOwner=0;
    g_log.clear();
    g_vehicles.clear();
    g_peds.clear();
    g_safeGround.reset();
    g_groundZ.reset();
    g_viWaypoint.reset();
    g_onlyWeapon.reset();
    g_viCatalog.clear();
    g_viNames.clear();
    g_heldWeapon = 0;
    g_maxAmmo = 0;
    g_wallet = g_bank = 0;
    g_walletCap = 20000;
    g_items.clear();
    g_retryUntilAny = g_noBank = g_limitMissing = g_refuseItems = false;
    g_results[H("PLAYER_PED_ID")] = {kPed.lo, kPed.hi};
    if (bindAll) {
        for (const auto& m : trainer::kNativeMeta) g_bound.insert(H(m.name));
        for (const auto& m : trainer::kViseExtraMeta) g_bound.insert(H(m.name));
    }
}

struct Fixture {
    shvi_api api = MakeApi();
    trainer::Trainer t;
    std::uint32_t now = 1000;
    explicit Fixture(bool bindAll = true, bool experimental = true) {
        Reset(bindAll);
        shvi::api() = &api;
        t.SetClock([this] { return now; });
        t.settings.allowExperimental = experimental;
        t.Refresh();
        t.Tick();
    }
    void Frame(std::uint32_t ms = 16) { now += ms; t.Tick(); }
};

// ------------------------------------------------------------------ tests
void TestMetaTable() {
    // sorted by name, so the binary search is valid
    for (std::size_t i = 1; i < sizeof(trainer::kNativeMeta) / sizeof(trainer::kNativeMeta[0]); ++i)
        CHECK(std::strcmp(trainer::kNativeMeta[i - 1].name, trainer::kNativeMeta[i].name) < 0);
    CHECK(trainer::ConfidenceOf("SET_ENTITY_HEALTH") == trainer::Conf::Verified);
    CHECK(trainer::ConfidenceOf("SET_VEHICLE_FIXED") == trainer::Conf::Corroborated);
    CHECK(trainer::ConfidenceOf("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == trainer::Conf::Guide);
    CHECK(trainer::ConfidenceOf("NO_SUCH_NATIVE") == trainer::Conf::Unknown);
}

void TestEveryNeedIsANamedNative() {
    Fixture fx;
    std::set<std::string> ids;
    for (auto& f : fx.t.Features()) {
        CHECK(ids.insert(f.id).second);  // ids are unique
        for (const char* n : f.needs) {
            bool known = trainer::ConfidenceOf(n) != trainer::Conf::Unknown;
            if (!known) std::printf("  feature %s needs unknown native %s\n", f.id.c_str(), n);
            CHECK(known);
        }
        CHECK(f.available || f.blocked);
    }
    CHECK(fx.t.Features().size() >= 90);
}

void TestNothingBoundMeansNothingCalled() {
    Fixture fx(false);
    for (auto& f : fx.t.Features()) CHECK(!f.available);
    std::size_t before = g_calls.size();
    for (auto& f : fx.t.Features()) {
        if (f.kind == trainer::Kind::Toggle) f.on = true;
        fx.t.Activate(f);
        CHECK(f.kind != trainer::Kind::Toggle || !f.on);  // a refused toggle falls back to off
    }
    fx.Frame();
    CHECK(g_calls.size() == before);  // not even PLAYER_PED_ID
    CHECK(fx.t.Label(*fx.t.Find("player.god")).rfind("[n/a] ", 0) == 0);
}

void TestMissingNativeDisablesOnlyItsFeatures() {
    Fixture fx;
    g_bound.erase(H("SET_VEHICLE_FIXED"));
    fx.t.Refresh();
    CHECK(!fx.t.Find("veh.repair")->available);
    CHECK(fx.t.Find("veh.repair")->missing == "SET_VEHICLE_FIXED");
    CHECK(!fx.t.Find("veh.autorepair")->available);
    CHECK(fx.t.Find("veh.clean")->available && fx.t.Find("player.god")->available);
}

void TestExperimentalGate() {
    Fixture fx(true, false);
    trainer::Feature* refill = fx.t.Find("weapon.refill");  // a guide-only name
    CHECK(refill->available && refill->experimental && !fx.t.Usable(*refill));
    CHECK(fx.t.Label(*refill).rfind("[locked] ", 0) == 0);
    CHECK(!fx.t.Activate(*refill) && Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 0);
    trainer::Feature* god = fx.t.Find("player.god");  // behaviour-checked
    CHECK(!god->experimental && fx.t.Usable(*god));
    trainer::Feature* proofs = fx.t.Find("player.proofs");  // corroborated name, guessed argument
    CHECK(proofs->experimental);
    fx.t.settings.allowExperimental = true;
    CHECK(fx.t.Activate(*refill) && Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 1);
    CHECK(fx.t.Label(*refill).rfind("[exp] ", 0) == 0);
}

void TestWeaponCollectionLabelsAndHashes() {
    Fixture fx;
    auto* collection = fx.t.Find("weapon.collection");
    CHECK(collection && collection->options.size() == std::size(trainer::kWeaponCollections));
    if (!collection || collection->options.size() != std::size(trainer::kWeaponCollections)) return;
    for (std::size_t i = 0; i < collection->options.size(); ++i) {
        collection->i = static_cast<int>(i);
        CHECK(fx.t.Activate(*collection));
        const Call* call = Last("_GIVE_WEAPON_COLLECTION_TO_PED");
        CHECK(call && call->args == (std::vector<std::uint64_t>{
            kPed.lo, kPed.hi, trainer::kWeaponCollections[i].hash, 0x066532DDu}));
        if (trainer::kWeaponCollections[i].hash == 0x8085641Cu)
            CHECK(collection->options[i] == "Kingfisher - One-Handed");
        if (trainer::kWeaponCollections[i].hash == 0xF739D07Eu)
            CHECK(collection->options[i] == "Unknown collection 0xF739D07E");
    }
}

void TestLoadoutForSelectedWeapon() {
    Fixture fx;
    auto* equip = fx.t.Find("weapon.equip");
    equip->i = 1;
    CHECK(fx.t.Activate("weapon.give"));
    CHECK(Last("HAS_PED_GOT_WEAPON")->args[2] == trainer::kWeapons[1].hash);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == 0);
    fx.Frame();
    const Call* first = Last("_GIVE_WEAPON_COLLECTION_TO_PED");
    CHECK(first && first->args[2] == 0xAFEF2A99u);
    fx.Frame(4999);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == 1);
    fx.Frame(1);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == 2);
    g_results[H("HAS_PED_GOT_WEAPON")] = {1};
    fx.Frame(5000);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == 2);
    CHECK(g_log.back().find("selected weapon found") != std::string::npos);
    CHECK(fx.t.Activate("weapon.give"));
    fx.Frame();
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == 2);  // already held
    CHECK(Count("VI_GIVE_ITEM_TO_PED_ASYNC") == 0);
}

void TestLargestLoadoutAndCancellation() {
    Fixture fx;
    CHECK(fx.t.Find("weapon.giveall") == fx.t.Find("weapon.bestcollection"));
    CHECK(fx.t.Activate("weapon.giveall"));
    fx.Frame();
    g_results[H("HAS_PED_GOT_WEAPON")] = {1};
    fx.Frame(5000);
    g_results[H("HAS_PED_GOT_WEAPON")] = {0};
    for (std::size_t i = 0; i < std::size(trainer::kWeaponCollections); ++i) fx.Frame(5000);
    const Call* best = Last("_GIVE_WEAPON_COLLECTION_TO_PED");
    CHECK(best && best->args[2] == 0xAFEF2A99u);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == static_cast<int>(std::size(trainer::kWeaponCollections)));
    CHECK(fx.t.Activate("weapon.bestcollection"));
    fx.Frame();
    const int applied = Count("_GIVE_WEAPON_COLLECTION_TO_PED");
    CHECK(fx.t.Activate("weapon.cancelcollection"));
    fx.Frame(5000);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == applied);
    CHECK(fx.t.Activate("weapon.bestcollection"));
    fx.Frame();
    g_results[H("PLAYER_PED_ID")] = {0, 0};
    fx.Frame(5000);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == applied + 1);
    CHECK(Count("VI_GIVE_ITEM_TO_PED_ASYNC") == 0);
}

void TestUnchangedLoadoutIsNotReapplied() {
    Fixture fx;
    g_results[H("HAS_PED_GOT_WEAPON")] = {1};
    CHECK(fx.t.Activate("weapon.bestcollection"));
    fx.Frame();
    for (std::size_t i = 0; i < std::size(trainer::kWeaponCollections); ++i) fx.Frame(5000);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == static_cast<int>(std::size(trainer::kWeaponCollections)) - 1);
    CHECK(g_log.back().find("no tested loadout produced a verified grant") != std::string::npos);
}

void TestSameCountDifferentWeapons() {
    Fixture fx;
    g_onlyWeapon = trainer::kWeapons[1].hash;
    CHECK(fx.t.Activate("weapon.bestcollection"));
    fx.Frame();
    g_onlyWeapon = trainer::kWeapons[2].hash;
    for (std::size_t i = 0; i < std::size(trainer::kWeaponCollections); ++i) fx.Frame(5000);
    CHECK(Count("_GIVE_WEAPON_COLLECTION_TO_PED") == static_cast<int>(std::size(trainer::kWeaponCollections)));
    CHECK(g_log.back().find("verified weapon gain") != std::string::npos);
}

void TestEquipWeaponLabelsAndHashes() {
    Fixture fx;
    auto* equip = fx.t.Find("weapon.equip");
    CHECK(equip && equip->options.size() == std::size(trainer::kWeapons));
    if (!equip || equip->options.size() != std::size(trainer::kWeapons)) return;
    for (std::size_t i = 0; i < equip->options.size(); ++i) {
        equip->i = static_cast<int>(i);
        CHECK(fx.t.Activate(*equip));
        const Call* call = Last("SET_CURRENT_PED_WEAPON");
        CHECK(call && call->args[2] == trainer::kWeapons[i].hash);
        if (trainer::kWeapons[i].hash == 0x6AF53031u)
            CHECK(equip->options[i] == "Unknown weapon 0x6AF53031");
    }
    CHECK(equip->options[0] == "Unarmed" && trainer::kWeapons[0].hash == 0x5595784Fu);
    CHECK(equip->options[1] == "Klose K17");
}

void TestRestrictedWeaponControls() {
    Fixture fx(true, false);
    auto* feature = fx.t.Find("weapon.allowinputs");
    CHECK(feature && feature->available && feature->experimental && !feature->on);
    CHECK(!fx.t.Set("weapon.allowinputs", true));
    CHECK(Count("ENABLE_CONTROL_ACTION") == 0);
    fx.t.settings.allowExperimental = true;
    CHECK(fx.t.Set("weapon.allowinputs", true));
    const std::vector<std::uint64_t> expected{
        trainer::HashName32("INPUT_OPEN_WHEEL_MENU"), trainer::HashName32("INPUT_QUICK_EQUIP_ITEM"),
        0xF84FA74Fu, 0x07CE1E61u,
    };
    std::vector<std::uint64_t> actions;
    for (const Call& call : g_calls) {
        if (call.hash != H("ENABLE_CONTROL_ACTION")) continue;
        CHECK(call.args.size() == 3);
        CHECK(call.args.front() == 0 && call.args.back() == 0);
        actions.push_back(call.args[1]);
    }
    CHECK(actions == expected);
    fx.t.Tick(true);
    CHECK(Count("ENABLE_CONTROL_ACTION") == 4);
    fx.Frame();
    CHECK(Count("ENABLE_CONTROL_ACTION") == 8);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    CHECK(Count("ENABLE_CONTROL_ACTION") == 8);
    g_results[H("GET_VEHICLE_PED_IS_USING")].clear();
    fx.Frame();
    CHECK(Count("ENABLE_CONTROL_ACTION") == 12);
    CHECK(fx.t.Set("weapon.allowinputs", false));
    fx.Frame();
    CHECK(Count("ENABLE_CONTROL_ACTION") == 12);
    g_bound.erase(H("ENABLE_CONTROL_ACTION"));
    fx.t.Refresh();
    CHECK(!fx.t.Set("weapon.allowinputs", true));
}

void TestGodModeCellsAndReapply() {
    Fixture fx;
    CHECK(fx.t.Set("player.god", true));
    const Call* c = Last("SET_ENTITY_INVINCIBLE");
    CHECK(c && c->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, 1}));
    int n = Count("SET_ENTITY_INVINCIBLE");
    fx.Frame(100);
    CHECK(Count("SET_ENTITY_INVINCIBLE") == n);  // inside the re-apply interval
    fx.Frame(800);
    CHECK(Count("SET_ENTITY_INVINCIBLE") == n + 1);
    CHECK(fx.t.Set("player.god", false));
    CHECK(Last("SET_ENTITY_INVINCIBLE")->args[2] == 0);
    n = Count("SET_ENTITY_INVINCIBLE");
    fx.Frame(2000);
    CHECK(Count("SET_ENTITY_INVINCIBLE") == n);  // off: not held
}

void TestHeal() {
    Fixture fx;
    g_results[H("GET_ENTITY_MAX_HEALTH")] = {350};
    CHECK(fx.t.Activate("player.heal"));
    const Call* c = Last("SET_ENTITY_HEALTH");
    // entity (2 cells), health, instigator (2 cells), two flags
    CHECK(c && c->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, 350, 0, 0, 0, 0}));
}

void TestNeverWanted() {
    Fixture fx;
    g_results[H("GET_PLAYER_WANTED_LEVEL")] = {3};
    fx.t.Set("player.neverwanted", true);
    CHECK(Last("SET_MAX_WANTED_LEVEL")->args[0] == 0);
    CHECK(Count("CLEAR_PLAYER_WANTED_LEVEL") == 1);
    g_results[H("GET_PLAYER_WANTED_LEVEL")] = {0};
    fx.Frame(1000);
    CHECK(Count("CLEAR_PLAYER_WANTED_LEVEL") == 1);  // nothing to clear
    fx.t.Set("player.neverwanted", false);
    CHECK(Last("SET_MAX_WANTED_LEVEL")->args[0] == 5);
}

void TestVehicleFeaturesNeedAVehicle() {
    Fixture fx;
    fx.t.Activate("veh.repair");
    CHECK(Count("SET_VEHICLE_FIXED") == 0);  // on foot
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    CHECK(fx.t.Context().inVehicle);
    fx.t.Activate("veh.repair");
    CHECK(Last("SET_VEHICLE_FIXED")->args == (std::vector<std::uint64_t>{kVeh.lo, kVeh.hi}));
    CHECK(Last("SET_VEHICLE_ENGINE_HEALTH")->args == (std::vector<std::uint64_t>{kVeh.lo, kVeh.hi, F(1.0f)}));
    fx.t.Find("veh.boostspeed")->f = 60.0f;
    fx.t.Activate("veh.boost");
    CHECK(Last("SET_VEHICLE_FORWARD_SPEED")->args == (std::vector<std::uint64_t>{kVeh.lo, kVeh.hi, F(60.0f), 0}));
    fx.t.Activate("veh.opendoors");
    CHECK(Count("SET_VEHICLE_DOOR_OPEN") == 6);
}

void TestTeleportMovesTheVehicleWhenDriving() {
    Fixture fx;
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(10.0f, 20.0f), F(30.0f)};
    g_results[H("GET_ENTITY_FORWARD_VECTOR")] = {PackXY(0.0f, 1.0f), F(0.0f)};
    fx.t.Find("tp.step")->f = 5.0f;
    fx.t.Activate("tp.forward");
    const Call* c = Last("SET_ENTITY_COORDS");
    // entity, Vector3 (x,y packed + z), four flags, float
    CHECK(c && c->args.size() == 9);
    CHECK(c->args[0] == kPed.lo && c->args[1] == kPed.hi);
    CHECK(c->args[2] == PackXY(10.0f, 25.0f) && c->args[3] == F(30.0f));
    CHECK(c->args[8] == F(-1.0f));
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    fx.t.Activate("tp.up");
    c = Last("SET_ENTITY_COORDS");
    CHECK(c->args[0] == kVeh.lo && c->args[3] == F(35.0f));
    // slots
    fx.t.Find("tp.slot")->i = 3;
    fx.t.Activate("tp.load");
    CHECK(!g_log.empty() && g_log.back() == "trainer: slot is empty");
    fx.t.Activate("tp.save");
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(0.0f, 0.0f), F(0.0f)};
    fx.t.Activate("tp.load");
    c = Last("SET_ENTITY_COORDS");
    CHECK(c->args[2] == PackXY(10.0f, 20.0f) && c->args[3] == F(30.0f));
}

// 2.1.2: the waypoint teleport is Z-ROX's (teleport_to_waypoint / finish_teleport).
void SetWaypointFixture() {
    g_viWaypoint = std::make_pair(500.0f, -800.0f);              // Z-ROX's WaypointMgr read
    g_results[H("VI_GET_TERRAIN_HEIGHT")] = {F(120.0f)};         // Z-ROX's height map
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(1.0f, 2.0f), F(44.0f)};
}

bool LogHas(const std::string& text) {
    for (const auto& l : g_log)
        if (l.find(text) != std::string::npos) return true;
    return false;
}

void TestWaypoint() {
    Fixture fx;
    CHECK(!fx.t.Find("tp.waypoint")->blocked);
    CHECK(fx.t.Activate("tp.waypoint"));  // no marker
    CHECK(!g_log.empty() && g_log.back() == "trainer: no waypoint set" && Count("SET_ENTITY_COORDS") == 0);

    SetWaypointFixture();
    CHECK(fx.t.Activate("tp.waypoint"));
    // At once: 10 m above the terrain under the marker.
    const Call* jump = Last("SET_ENTITY_COORDS");
    CHECK(jump && jump->args[0] == kPed.lo && jump->args[1] == kPed.hi);
    CHECK(jump && jump->args[2] == PackXY(500.0f, -800.0f) && jump->args[3] == F(130.0f));
    CHECK(LogHas("waiting at height 130.0"));
    CHECK(Count("NEW_LOAD_SCENE_START_SPHERE") == 0 && Count("START_PLAYER_TELEPORT") == 0);

    fx.Frame();  // ground not loaded yet: collision asked for at the waiting point, nothing moves
    const Call* req = Last("REQUEST_COLLISION_AT_COORD");
    CHECK(req && req->args[0] == PackXY(500.0f, -800.0f) && req->args[1] == F(130.0f));
    const Call* probe = Last("GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD");
    CHECK(probe && probe->args[0] == PackXY(500.0f, -800.0f) && probe->args[1] == F(180.0f));  // high + 50
    CHECK(Count("SET_ENTITY_COORDS") == 1);

    g_groundZ = 121.5f;
    fx.Frame();
    const Call* land = Last("SET_ENTITY_COORDS");
    CHECK(Count("SET_ENTITY_COORDS") == 2 && land && land->args[3] == F(122.5f));  // ground + 1
    CHECK(LogHas("waypoint teleport on the ground at (500.0, -800.0, 122.5)"));
    fx.Frame();
    fx.Frame(6000);
    CHECK(Count("SET_ENTITY_COORDS") == 2);  // done: nothing more
}

void TestWaypointInVehicle() {
    Fixture fx;
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    SetWaypointFixture();
    CHECK(fx.t.Activate("tp.waypoint"));
    const Call* jump = Last("SET_ENTITY_COORDS");
    CHECK(jump && jump->args[0] == kVeh.lo && jump->args[1] == kVeh.hi && jump->args[3] == F(130.0f));
    CHECK(LogHas("with your vehicle"));
    g_groundZ = 12.0f;
    fx.Frame();
    const Call* land = Last("SET_ENTITY_COORDS");
    CHECK(land && land->args[0] == kVeh.lo && land->args[1] == kVeh.hi);  // the car moves, the player stays in it
    CHECK(land && land->args[2] == PackXY(500.0f, -800.0f) && land->args[3] == F(13.0f));
    CHECK(Count("SET_PED_INTO_VEHICLE") == 0 && Count("TASK_LEAVE_VEHICLE") == 0);
}

void TestWaypointGroundTimeout() {
    Fixture fx;
    SetWaypointFixture();
    g_results[H("VI_GET_TERRAIN_HEIGHT")].clear();  // height map not up: Z-ROX waits at 1000 m
    fx.t.Activate("tp.waypoint");
    CHECK(Last("SET_ENTITY_COORDS") && Last("SET_ENTITY_COORDS")->args[3] == F(1000.0f));
    fx.Frame(2000);
    fx.Frame(2000);
    CHECK(g_log.back().find("staying at height") == std::string::npos);
    fx.Frame(1100);  // past 5 s
    CHECK(g_log.back() == "trainer: the ground didn't load in time; staying at height 1000.0");
    g_groundZ = 10.0f;
    fx.Frame();
    CHECK(Count("SET_ENTITY_COORDS") == 1);  // given up: the target stays where it is
}

void TestWaypointMenuSelection() {
    Fixture fx;
    shvi::ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    menu.RestorePath({4, 2});
    menu.SetOpen(true);
    CHECK(menu.Current().Items()[menu.Cursor()].label == "To map waypoint");
    menu.Handle(shvi::ui::Action::Select);
    CHECK(menu.IsOpen());  // no marker
    SetWaypointFixture();
    menu.Handle(shvi::ui::Action::Select);
    CHECK(!menu.IsOpen());
    CHECK(Count("SET_ENTITY_COORDS") == 1);
}

void TestWaypointLandsWithMenuOpen() {
    Fixture fx;
    SetWaypointFixture();
    fx.t.Activate("tp.waypoint");
    g_groundZ = 100.0f;
    fx.now += 16;
    fx.t.Tick(true);  // menu open: Z-ROX's landing keeps running
    CHECK(Count("SET_ENTITY_COORDS") == 2 && Last("SET_ENTITY_COORDS")->args[3] == F(101.0f));
}

void TestWaypointFallbacks() {
    Fixture fx;
    g_bound.erase(H("VI_GET_WAYPOINT"));
    g_bound.erase(H("VI_GET_TERRAIN_HEIGHT"));
    fx.t.Refresh();
    CHECK(!fx.t.Find("tp.waypoint")->blocked);
    fx.t.Activate("tp.waypoint");
    CHECK(Count("SET_ENTITY_COORDS") == 0 && g_log.back() == "trainer: no waypoint set");
    g_results[H("IS_WAYPOINT_ACTIVE")] = {1};
    g_results[H("_GET_WAYPOINT_COORDS")] = {PackXY(300.0f, 400.0f), F(0.0f)};
    g_results[H("GET_APPROX_HEIGHT_FOR_POINT")] = {F(40.0f)};
    fx.t.Activate("tp.waypoint");
    const Call* jump = Last("SET_ENTITY_COORDS");
    CHECK(jump && jump->args[2] == PackXY(300.0f, 400.0f) && jump->args[3] == F(50.0f));
}

void TestWaypointCancellation() {
    Fixture fx;
    SetWaypointFixture();
    g_results[H("IS_PLAYER_TELEPORT_ACTIVE")] = {1};
    fx.t.Activate("tp.waypoint");
    CHECK(Count("SET_ENTITY_COORDS") == 0 && g_log.back() == "trainer: wait for the active teleport to finish");
    g_results[H("IS_PLAYER_TELEPORT_ACTIVE")] = {0};

    fx.t.Activate("tp.waypoint");
    fx.t.Activate("tp.clearwaypoint");
    CHECK(Count("SET_WAYPOINT_OFF") == 1 && LogHas("trainer: waypoint cleared"));
    g_groundZ = 20.0f;
    fx.Frame();
    CHECK(Count("SET_ENTITY_COORDS") == 1);  // cleared: no landing

    g_groundZ.reset();
    fx.t.Activate("tp.waypoint");
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};  // got into a car while waiting
    fx.Frame();
    CHECK(g_log.back() == "trainer: waypoint teleport dropped after a player or vehicle change");
    g_groundZ = 20.0f;
    fx.Frame();
    CHECK(Count("SET_ENTITY_COORDS") == 2);

    g_results[H("GET_VEHICLE_PED_IS_USING")].clear();
    fx.Frame();
    g_groundZ.reset();
    fx.t.Activate("tp.waypoint");
    g_viWaypoint = std::make_pair(600.0f, -700.0f);
    fx.t.Activate("tp.waypoint");  // a new request replaces the waiting one
    g_groundZ = 5.0f;
    fx.Frame();
    const Call* land = Last("SET_ENTITY_COORDS");
    CHECK(Count("SET_ENTITY_COORDS") == 5 && land && land->args[2] == PackXY(600.0f, -700.0f) && land->args[3] == F(6.0f));
}

void TestTimeAndWeather() {
    Fixture fx;
    g_results[H("GET_CLOCK_MINUTES")] = {42};
    fx.t.Find("time.hour")->i = 7;
    fx.t.Activate("time.hour");
    CHECK(Last("SET_CLOCK_TIME")->args == (std::vector<std::uint64_t>{7, 42, 0, 0}));
    fx.t.Find("time.preset")->i = 4;
    fx.t.Activate("time.preset");
    CHECK(Last("SET_CLOCK_TIME")->args == (std::vector<std::uint64_t>{19, 30, 0, 0}));
    fx.t.Find("weather.type")->i = 0;
    fx.t.Activate("weather.type");
    const Call* c = Last("SET_WEATHER_TYPE");
    CHECK(c && c->args.size() == 7 && c->args[0] == trainer::kWeatherTypes[0].hash);
    // per-frame hold
    fx.t.Find("time.scale")->f = 0.25f;
    fx.t.Set("time.holdscale", true);
    int n = Count("SET_TIME_SCALE");
    fx.Frame(); fx.Frame();
    CHECK(Count("SET_TIME_SCALE") == n + 2);
    CHECK(Last("SET_TIME_SCALE")->args[0] == F(0.25f));
}

void TestWorldUsesNearbyEntitiesOnly() {
    Fixture fx;
    const shvi_entity_ref near1{1, 1}, far1{2, 2};
    g_vehicles = {near1, far1, kVeh};
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    // GET_ENTITY_COORDS is the same for everyone in the fake, so distance is 0: the radius keeps all,
    // and the player's own vehicle must still be skipped.
    fx.t.Activate("world.explodevehicles");
    CHECK(Count("EXPLODE_VEHICLE") == 2);
    for (auto& c : g_calls)
        if (c.hash == H("EXPLODE_VEHICLE")) CHECK(!(c.args[0] == kVeh.lo && c.args[1] == kVeh.hi));
    fx.t.Activate("world.repairvehicles");  // repairing includes the player's own
    CHECK(Count("SET_VEHICLE_FIXED") == 3);
}

void TestMenuBuilds() {
    Fixture fx;
    shvi::ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    menu.SetOpen(true);
    shvi::ui::Style st;
    auto list = menu.Layout(st);
    CHECK(!list.empty());
    bool sawPlayer = false, sawCount = false;
    for (auto& d : list) {
        sawPlayer = sawPlayer || d.text == "Player";
        sawCount = sawCount || (d.text.find('/') != std::string::npos && d.text.find(' ') == std::string::npos);  // the "usable/total" tag
    }
    CHECK(sawPlayer && sawCount);
    // open the first page (its first row is a section heading) and toggle its first item through the menu
    menu.Handle(shvi::ui::Action::Select);
    CHECK(menu.Current().Items()[0].kind == shvi::ui::Item::Section && menu.Cursor() == 1);
    menu.Handle(shvi::ui::Action::Select);
    CHECK(fx.t.Find("player.god")->on && Count("SET_ENTITY_INVINCIBLE") == 1);
}

void TestVehicleSearch() {
    Fixture fx;
    namespace ui = shvi::ui;
    fx.t.SetModelList({"Adder  0x0102030405060708", "Sultan RS  0x1102030405060708",
                       "Sultan Classic  0x1102030405060709", "0x080000000000DEAD"});
    ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    menu.RestorePath({3, 1});
    const auto& spawn = menu.Current().Items();
    const auto search = std::find_if(spawn.begin(), spawn.end(), [](const ui::Item& item) {
        return item.label == "Search vehicles";
    });
    CHECK(search != spawn.end());
    if (search == spawn.end()) return;
    menu.RestorePath({3, static_cast<int>(search - spawn.begin())});
    menu.SetOpen(true);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.IsVehicleSearchOpen(menu) && menu.Current().Items().size() == 4);
    fx.t.HandleMenuKey(menu, 'S');
    CHECK(menu.Current().SearchBar() == "Search: S");
    CHECK(menu.Current().Items().size() == 2);
    fx.t.HandleMenuKey(menu, 'X');
    CHECK(menu.Current().Items()[0].label == "No matching vehicles");
    fx.t.HandleMenuKey(menu, ui::vk::Back);
    fx.t.HandleMenuKey(menu, ui::vk::Down);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(!fx.t.IsVehicleSearchOpen(menu));
    CHECK(fx.t.Find("spawn.model")->i == 2);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    fx.t.HandleMenuKey(menu, ui::vk::Back);
    for (char key : std::string("0X080000000000DEAD")) fx.t.HandleMenuKey(menu, key);
    CHECK(menu.Current().Items().size() == 1 && menu.Current().Items()[0].label.find("Unknown vehicle") == 0);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.Find("spawn.model")->i == 3);
}

void TestSetWantedAndVitals() {
    Fixture fx;
    fx.t.Find("player.setwanted")->i = 3;
    fx.t.Activate("player.setwanted");
    CHECK(Count("CLEAR_PLAYER_WANTED_LEVEL") == 1);  // the raise native never lowers
    CHECK(Last("VI_RAISE_PLAYER_WANTED_LEVEL")->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, 3}));
    fx.t.Find("player.setwanted")->i = 0;
    fx.t.Activate("player.setwanted");
    CHECK(Count("VI_RAISE_PLAYER_WANTED_LEVEL") == 1 && Count("CLEAR_PLAYER_WANTED_LEVEL") == 2);
    CHECK(fx.t.Find("player.setwanted")->experimental);  // the raise native had no effect in the 2026-11-25 runs
    CHECK(!fx.t.Find("player.vitals")->experimental);
    g_results[H("VI_GET_PED_VITAL_MAX")] = {F(200.0f)};
    fx.t.Activate("player.vitals");
    CHECK(Count("VI_SET_PED_VITAL") == 6);  // indices 0..5, as the game's own restore script does
    CHECK(Last("VI_SET_PED_VITAL")->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, F(200.0f), 5}));
    g_results[H("VI_GET_PED_VITAL_MAX")] = {F(-1.0f)};  // a ped without that pool
    fx.t.Activate("player.vitals");
    CHECK(Count("VI_SET_PED_VITAL") == 6);
}

void TestAsyncFeaturesAreBlocked() {
    // Vehicle creation still requires its hosted opt-in. The weapon rows use collections.
    Fixture fx;
    for (const char* id : {"spawn.vehicle", "spawn.vehiclecopy"}) {
        trainer::Feature* f = fx.t.Find(id);
        CHECK(f && f->blocked && !f->available && !fx.t.Usable(*f));
        CHECK(fx.t.Label(*f).rfind("[blocked] ", 0) == 0);
        CHECK(!fx.t.Activate(*f));
    }
    CHECK(Count("VI_GIVE_ITEM_TO_PED_ASYNC") == 0 && Count("VI_CREATE_VEHICLE_ASYNC") == 0);
    CHECK(!g_log.empty() && g_log.back().rfind("blocked: ", 0) == 0);
    // the model list itself still works (the player-model feature uses it)
    fx.t.SetModelList({"# comment", "0x1234ABCD", "adder"});
    CHECK(fx.t.Find("spawn.model")->options.size() == 2);
    CHECK(trainer::ParseHashEntry("adder") == 0xB779A091u);  // joaat("adder"), the public GTA V value
    // "name  0xKEY": the name is only shown, the 64-bit key is used
    CHECK(trainer::ParseHashEntry("sultan  0x17E47FD641C94862") == 0x17E47FD641C94862ull);
    CHECK(trainer::ParseHashEntry("0x65A46D35B8A9CFAD") == 0x65A46D35B8A9CFADull);
}

void TestSpawnThroughScriptWrappers() {
    Fixture fx;
    struct Rec { std::uint32_t prog, off; std::vector<std::uint64_t> args; std::uint32_t retc; };
    static std::vector<Rec> calls;
    calls.clear();
    static bool can = false;
    fx.t.SetScriptCall([] { return can; }, [](std::uint32_t p, std::uint32_t o, const std::uint64_t* a, std::uint32_t n, std::uint64_t* r, std::uint32_t rc) {
        calls.push_back({p, o, std::vector<std::uint64_t>(a, a + n), rc});
        if (r && rc) r[0] = 0x1234;
        return SHVI_OK;
    });
    can = false;
    fx.t.Refresh();
    CHECK(!fx.t.Find("spawn.clone")->available);  // a host without script_function_call
    CHECK(fx.t.Find("spawn.clone")->missing.find("script_function_call") != std::string::npos);
    can = true;
    fx.t.Refresh();
    // unblocked 2026-11-26 (pinned task, 64-bit model key) and confirmed in game: usable without any switch
    CHECK(!fx.t.Find("spawn.clone")->blocked && fx.t.Find("spawn.clone")->checked);
    CHECK(fx.t.Find("spawn.clone")->available && !fx.t.Find("spawn.clone")->experimental && fx.t.Usable(*fx.t.Find("spawn.clone")));
    CHECK(fx.t.Find("spawn.vehicle")->blocked);  // the vehicle creator has no script wrapper yet
    g_results[H("GET_ENTITY_MODEL")] = {0xCAFEu};
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(10.0f, 20.0f), F(30.0f)};
    g_results[H("GET_ENTITY_FORWARD_VECTOR")] = {PackXY(1.0f, 0.0f), F(0.0f)};
    g_results[H("GET_ENTITY_HEADING")] = {F(1.5f)};
    fx.t.Find("spawn.distance")->f = 6.0f;
    static std::vector<std::uint64_t> pinned, unpinned;
    pinned.clear();
    unpinned.clear();
    fx.t.SetPin([](std::uint64_t obj, std::uint64_t* pin) { pinned.push_back(obj); *pin = 7; return SHVI_OK; },
                [](std::uint64_t pin) { unpinned.push_back(pin); return SHVI_OK; });
    CHECK(fx.t.Activate("spawn.clone"));
    CHECK(pinned.size() == 1 && pinned[0] == 0x1234 && unpinned.empty());  // the returned task is pinned at once
    CHECK(calls.size() == 1 && calls[0].prog == 0x48391B87u && calls[0].off == 0x18247u && calls[0].retc == 1);
    CHECK(calls[0].args.size() == 13 && calls[0].args[0] == 0xCAFEu);
    CHECK(calls[0].args[1] == PackXY(16.0f, 20.0f) && calls[0].args[2] == F(30.0f) && calls[0].args[3] == F(1.5f));
    for (std::size_t i = 4; i < 13; ++i) CHECK(calls[0].args[i] == ((i == 6 || i == 10) ? 1u : 0u));  // the flags a shipped script sets
    fx.t.SetModelList({"0x1234ABCD"});
    CHECK(fx.t.Activate("spawn.object"));
    CHECK(calls.size() == 2 && calls[1].off == 0x1BE38u && calls[1].args.size() == 10 && calls[1].args[0] == 0x1234ABCDu);
    CHECK(unpinned.size() == 1 && unpinned[0] == 7 && pinned.size() == 2);  // a new watch releases the previous pin
    CHECK(Count("VI_CREATE_PED_ASYNC") == 0 && Count("VI_CREATE_OBJECT_ASYNC") == 0);  // never the natives directly
}

void VehicleExperimentEnv(const char* value) {
#ifdef _WIN32
    _putenv_s("SHVI_EXPERIMENTAL_VEHICLE", value);
#else
    if (*value) setenv("SHVI_EXPERIMENTAL_VEHICLE", value, 1);
    else unsetenv("SHVI_EXPERIMENTAL_VEHICLE");
#endif
}
void TestExperimentalVehicleUsesScriptAndPinOnly() {
    const char* saved = std::getenv("SHVI_EXPERIMENTAL_VEHICLE");
    const std::string previous = saved ? saved : "";
    VehicleExperimentEnv("");
    { Fixture off; CHECK(off.t.Find("spawn.vehicle")->blocked); CHECK(!off.t.Activate("spawn.vehicle")); }
    VehicleExperimentEnv("1");
    Fixture fx;
    static int calls = 0, pins = 0;
    static std::vector<std::uint64_t> args;
    calls = pins = 0; args.clear();
    fx.t.SetModelList({"Banshee  0x123456789ABCDEF0", "0x123456789ABCDEF0", "0xFEDC123456789ABC"});
    const auto& models = fx.t.Find("spawn.model")->options;
    CHECK(models.size() == 2 && models[0] == "Banshee" && models[1] == "Unknown vehicle 789ABC");
    fx.t.SetScriptCall([] { return true; }, [](std::uint32_t prog, std::uint32_t off,
                                             const std::uint64_t* a, std::uint32_t n,
                                             std::uint64_t* ret, std::uint32_t retc) {
        CHECK(prog == 0x48391B87u && off == 0xFFFFFF01u && retc == 1);
        args.assign(a, a + n); ++calls; *ret = 0x1234; return SHVI_OK;
    });
    fx.t.SetPin([](std::uint64_t task, std::uint64_t* pin) {
        CHECK(task == 0x1234); ++pins; *pin = 7; return SHVI_OK;
    }, [](std::uint64_t) { return SHVI_OK; });
    fx.t.Refresh();
    CHECK(!fx.t.Find("spawn.vehicle")->blocked && !fx.t.Find("spawn.vehicle")->experimental);
    CHECK(!fx.t.Find("spawn.vehiclecopy")->blocked && !fx.t.Find("spawn.vehiclecopy")->experimental);
    CHECK(!fx.t.Find("weapon.give")->blocked && !fx.t.Find("weapon.giveall")->blocked);
    fx.api.script_object_pin = nullptr;
    fx.api.script_object_unpin = nullptr;
    CHECK(fx.t.Activate("spawn.vehicle")); // No pin API: refuse before script call.
    CHECK(calls == 0 && pins == 0);
    fx.api.script_object_pin = [](std::uint64_t, std::uint64_t*) { return SHVI_OK; };
    fx.api.script_object_unpin = [](std::uint64_t) { return SHVI_OK; };
    CHECK(fx.t.Activate("spawn.vehicle"));
    CHECK(calls == 1 && pins == 1 && args.size() == 13);
    CHECK(args.size() == 13 && args[0] == 0x123456789ABCDEF0ull && args[12] == 0);
    CHECK(Count("VI_CREATE_VEHICLE_ASYNC") == 0);
    CHECK(fx.t.Activate("spawn.vehicle")); // An active watch retains its task and pin.
    CHECK(calls == 1 && pins == 1);
    VehicleExperimentEnv("");
    CHECK(fx.t.Activate("spawn.vehicle")); // Removing opt-in also prevents an already registered action.
    CHECK(calls == 1);
    VehicleExperimentEnv(previous.c_str());
}

void TestQuaternionNativeCells() {
    Fixture fx;
    const char* name = "_0xAE4D2A87E110B846";
    g_results[H(name)] = {PackXY(0.25f, -0.5f), PackXY(0.75f, -1.0f)};

    const auto result = shvi::nativedb::_UNNAMED::_0xAE4D2A87E110B846(
        0.5f, {1.0f, 2.0f, 3.0f, -4.0f}, {-5.0f, 6.0f, 7.0f, 8.0f});
    const Call* c = Last(name);
    CHECK(c && c->args == (std::vector<std::uint64_t>{
        F(0.5f), PackXY(1.0f, 2.0f), PackXY(3.0f, -4.0f),
        PackXY(-5.0f, 6.0f), PackXY(7.0f, 8.0f)}));
    CHECK(result.x == 0.25f && result.y == -0.5f && result.z == 0.75f && result.w == -1.0f);
}

void TestJasonVehicleRegistration() {
    Fixture fx(true, false);
    constexpr std::uint64_t service = 0x6000, jason = 0x072B3FF4;
    std::uint32_t active = 0, tracked = 0x5678;
    bool staleCache = false;
    int lookups = 0, registrations = 0, finalizations = 0;
    fx.t.SetScriptCall([] { return true; }, [&](std::uint32_t program, std::uint32_t offset,
            const std::uint64_t* args, std::uint32_t argc, std::uint64_t* result, std::uint32_t retc) {
        if (offset == 0x4C5B7) {
            CHECK(program == 0x0E8E47D1 && argc == 4 && args[0] == service && args[1] == jason);
            CHECK(args[2] && args[3] == 0 && retc == 1 && result);
            *reinterpret_cast<std::uint64_t*>(args[2]) = 0x4000;
            *result = 1;
        } else if (offset == 0x6E0BD) {
            ++lookups;
            CHECK(program == 0x08D17348 && argc == 1 && args[0] == 0x4000);
            CHECK(retc == 2 && result);
            result[0] = active ? 0x80000000u : 0;
            result[1] = active ? (staleCache ? 0xB000u : 0x8000u) : 0;
        } else if (offset == 0x6F19F) {
            CHECK(program == 0x08D17348 && argc == 4 && args[0] == 0x4000 && args[1] == 0x80000000);
            CHECK(args[3] && retc == 1 && result);
            *reinterpret_cast<std::uint64_t*>(args[3]) = args[2] + 0x400;
            *result = 1;
        } else if (offset == 0x2756B9) {
            CHECK(program == 0x08D17348 && argc == 1 && retc == 1 && result);
            *result = args[0] + 0x400;
            g_results[H("VI_GET_JASON_VEHICLE_ITEM_SERIAL")] = {args[0] == 0x8400 ? active : 0};
        } else if (offset == 0x612CD5) {
            CHECK(program == 0x08D17348 && argc == 2 && args[0] == 0x4000 && args[1] && result);
            *reinterpret_cast<std::uint64_t*>(args[1]) = 0x10000;
            *result = active ? 1 : 0;
        } else if (offset == 0x81050) {
            CHECK(program == 0xB6CB0CEB && argc == 1 && args[0] == 0x10000 && retc == 1 && result);
            *result = active ? 2 : 0;
        } else if (offset == 0x810A2) {
            CHECK(program == 0xB6CB0CEB && argc == 2 && args[0] == 0x10000 && args[1] < 2 && retc == 8);
            result[0] = 0x80000000;
            result[1] = args[1] == 0 ? 0xB000 : 0x8000;
        } else if (offset == 0x2373F9) {
            CHECK(program == 0x0E8E47D1 && argc == 2 && args[0] == service && args[1] == jason);
            CHECK(retc == 1 && result);
            *result = tracked;
        } else if (offset == 0x3A1A82) {
            ++finalizations;
            CHECK(program == 0x0E8E47D1 && retc == 0 && !result);
            CHECK((std::vector<std::uint64_t>(args, args + argc) == std::vector<std::uint64_t>{
                       service, kVeh.lo, kVeh.hi, 1, 0x1234, 0x80000000, 0x8000, 0x5678, 1}));
        } else {
            CHECK(program == 0x0E8E47D1);
            ++registrations;
            CHECK(offset == 0x3B079C && retc == 0 && !result);
            CHECK((std::vector<std::uint64_t>(args, args + argc) == std::vector<std::uint64_t>{
                       service, kVeh.lo, kVeh.hi, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0x8DDD3E99}));
        }
        return SHVI_OK;
    });
    fx.t.Refresh();
    auto activate = [&] { CHECK(fx.t.Activate("veh.jasonpersonal")); };
    activate();
    CHECK(fx.t.Status().find("Enter the vehicle") != std::string::npos);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    activate();
    CHECK(fx.t.Status().find("as Jason") != std::string::npos);
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")] = {jason};
    g_results[H("DOES_ENTITY_EXIST")] = {1};
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {1};
    activate();
    fx.Frame();
    CHECK(lookups == 0 && registrations == 0);
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {service};
    fx.Frame();  // Two zero serials must never count as the same registered vehicle.
    CHECK(lookups == 1 && registrations == 1);
    CHECK(Last("DECOR_GET_INT")->args == (std::vector<std::uint64_t>{kVeh.lo, kVeh.hi, 0x45EEBD7D}));
    activate();
    g_results[H("DECOR_GET_INT")] = {0x1234};
    fx.Frame(250);
    CHECK(registrations == 1 && fx.t.Status().find("now this vehicle") == std::string::npos);
    active = 0x1234;
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {};  // Stock registration may eject the player.
    g_results[H("DOES_ENTITY_EXIST")] = {0};
    fx.Frame(250);
    CHECK(finalizations == 0 && fx.t.Status().find("now this vehicle") == std::string::npos);
    tracked = active;  // The stock callback completed after the garage grant.
    fx.Frame(250);
    CHECK(fx.t.Status().find("now this vehicle") != std::string::npos);
    CHECK(Last("VI_GET_JASON_VEHICLE_ITEM_SERIAL")->args[0] == 0x8800);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    g_results[H("DOES_ENTITY_EXIST")] = {1};
    fx.Frame();
    activate();
    CHECK(registrations == 1 && fx.t.Status().find("already") != std::string::npos);
    // A garage item can already be equipped while the story still tracks the prior car.
    tracked = 0x5678;
    staleCache = true;
    activate();
    CHECK(registrations == 1 && finalizations == 1);
    activate();
    fx.Frame(1050);
    CHECK(registrations == 1 && finalizations == 1 && fx.t.Status().find("now this vehicle") == std::string::npos);
    tracked = active;
    fx.Frame(250);
    CHECK(fx.t.Status().find("now this vehicle") != std::string::npos);
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {1};
    activate();
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi + 1};
    fx.Frame();
    CHECK(registrations == 1 && fx.t.Status().find("Stay in the selected vehicle") != std::string::npos);
    activate();
    fx.Frame(10000);
    CHECK(fx.t.Status().find("unavailable") != std::string::npos);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {service};
    active = 0x5678;
    fx.Frame();
    activate();
    fx.Frame(10000);
    CHECK(registrations == 2 && fx.t.Status().find("did not confirm") != std::string::npos);
    activate();
    active = 0x1234;
    tracked = 0x89AB;  // A different story operation replaced the original official car.
    fx.Frame(1250);
    CHECK(registrations == 3 && finalizations == 1 && fx.t.Status().find("changed during") != std::string::npos);
}


// ------------------------------------------------------------------ VIctoryTrainer 2.1.0
// A story vehicle service for one protagonist, as the game answers it in TestJasonVehicleRegistration.
struct StoryGarage {
    std::uint64_t service = 0x6000;
    std::uint32_t who = 0x072B3FF4, active = 0x1234, tracked = 0x1234;
    int grants = 0, finals = 0, calls = 0;
    std::vector<std::uint64_t> whoArgs;
    trainer::Trainer::ScriptCall Fn() {
        return [this](std::uint32_t, std::uint32_t offset, const std::uint64_t* args, std::uint32_t, std::uint64_t* result, std::uint32_t) {
            ++calls;
            if (offset == 0x4C5B7) {
                whoArgs.push_back(args[1]);
                *reinterpret_cast<std::uint64_t*>(args[2]) = 0x4000;
                *result = 1;
            } else if (offset == 0x6E0BD) {
                result[0] = active ? 0x80000000u : 0;
                result[1] = active ? 0x8000u : 0;
            } else if (offset == 0x612CD5) {  // the owned-item walk: empty when nothing is equipped
                *reinterpret_cast<std::uint64_t*>(args[1]) = 0x10000;
                *result = 1;
            } else if (offset == 0x81050) {
                *result = 0;
            } else if (offset == 0x6F19F) {
                *reinterpret_cast<std::uint64_t*>(args[3]) = args[2] + 0x400;
                *result = 1;
            } else if (offset == 0x2756B9) {
                *result = args[0] + 0x400;
                const char* native = who == 0x072B3FF4 ? "VI_GET_JASON_VEHICLE_ITEM_SERIAL" : "VI_GET_STORY_VEHICLE_ITEM_SERIAL";
                g_results[H(native)] = {active};
            } else if (offset == 0x2373F9) {
                whoArgs.push_back(args[1]);
                *result = tracked;
            } else if (offset == 0x3A1A82) {
                ++finals;
            } else if (offset == 0x3B079C) {
                ++grants;
            }
            return SHVI_OK;
        };
    }
};

void TestPersonalVehicleStatusIsReadOnly() {
    Fixture fx(true, false);
    StoryGarage g;
    fx.t.SetScriptCall([] { return true; }, g.Fn());
    fx.t.Refresh();
    CHECK(fx.t.Find("veh.personalstatus")->available && fx.t.Usable(*fx.t.Find("veh.personalstatus")));
    CHECK(fx.t.Activate("veh.personalstatus"));
    CHECK(fx.t.Status().find("Enter a vehicle") != std::string::npos);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")] = {0x072B3FF4};
    g_results[H("DOES_ENTITY_EXIST")] = {1};
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {g.service};
    g_results[H("DECOR_GET_INT")] = {0x1234};
    fx.Frame();
    CHECK(fx.t.Activate("veh.personalstatus"));
    CHECK(fx.t.Status().find("This is Jason's personal vehicle") != std::string::npos);
    g_results[H("DECOR_GET_INT")] = {0x9999};  // another car
    CHECK(fx.t.Activate("veh.personalstatus"));
    CHECK(fx.t.Status().find("another car (serial 4660)") != std::string::npos);
    g.active = 0;
    CHECK(fx.t.Activate("veh.personalstatus"));
    CHECK(fx.t.Status().find("no personal vehicle") != std::string::npos);
    CHECK(g.grants == 0 && g.finals == 0);  // never the garage grant or the tracking callback
    // The real action still registers (the persistence is the game's own garage entry).
    g.active = 0x1234;
    g_results[H("DECOR_GET_INT")] = {0x1234};
    g.tracked = 0x5678;
    g.active = 0x5678;
    CHECK(fx.t.Activate("veh.jasonpersonal"));
    CHECK(g.grants == 1);
}

void TestLuciaPersonalVehicleNeedsOptIn() {
    Fixture fx(true, false);
    StoryGarage g;
    g.who = 0xD058819F;
    fx.t.SetScriptCall([] { return true; }, g.Fn());
    fx.t.Refresh();
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")] = {0xD058819F};
    g_results[H("DOES_ENTITY_EXIST")] = {1};
    g_results[H("VI_GET_STORY_VEHICLE_SERVICE")] = {g.service};
    g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {0};
    fx.Frame();
    CHECK(!fx.t.settings.luciaPersonal);  // off by default
    CHECK(fx.t.Activate("veh.jasonpersonal"));
    CHECK(fx.t.Status().find("turn it on in Settings") != std::string::npos);
    CHECK(g.calls == 0 && Count("VI_GET_STORY_VEHICLE_SERVICE") == 0);
    fx.t.settings.luciaPersonal = true;
    g_bound.erase(H("VI_GET_STORY_VEHICLE_SERVICE"));  // an older shvi_core.dll
    CHECK(fx.t.Activate("veh.jasonpersonal"));
    CHECK(fx.t.Status().find("no story vehicle service for Lucia") != std::string::npos && g.calls == 0);
    g_bound.insert(H("VI_GET_STORY_VEHICLE_SERVICE"));
    g_results[H("DECOR_GET_INT")] = {0x1234};
    g.tracked = 0x1234;
    CHECK(fx.t.Activate("veh.personalstatus"));
    CHECK(fx.t.Status().find("This is Lucia's personal vehicle") != std::string::npos);
    const Call* svc = Last("VI_GET_STORY_VEHICLE_SERVICE");
    CHECK(svc && svc->args.size() == 1 && svc->args[0] == 0xD058819F);
    const Call* item = Last("VI_GET_STORY_VEHICLE_ITEM_SERIAL");
    CHECK(item && item->args.size() == 2 && item->args[1] == 0xD058819F);
    CHECK(!g.whoArgs.empty());
    for (auto w : g.whoArgs) CHECK(w == 0xD058819F);  // every story lookup names Lucia, never Jason
    CHECK(Count("VI_GET_JASON_VEHICLE_SERVICE") == 0);
    g.active = 0x5678;  // equipped elsewhere: the action sends the same grant as for Jason
    CHECK(fx.t.Activate("veh.jasonpersonal"));
    CHECK(g.grants == 1);
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")] = {0x072B3FF4};  // switched to Jason mid-request
    fx.Frame(250);
    CHECK(fx.t.Status().find("Lucia") != std::string::npos);
}

void TestSpawnAsPersonalVehicle() {
    const char* saved = std::getenv("SHVI_EXPERIMENTAL_VEHICLE");
    const std::string previous = saved ? saved : "";
    VehicleExperimentEnv("1");
    {
        Fixture fx;
        static int creations = 0;
        creations = 0;
        StoryGarage g;
        auto story = g.Fn();
        fx.t.SetScriptCall([] { return true; }, [&](std::uint32_t prog, std::uint32_t off, const std::uint64_t* a, std::uint32_t n,
                                                     std::uint64_t* ret, std::uint32_t retc) {
            if (off == 0xFFFFFF01u) { ++creations; *ret = 0x1234; return SHVI_OK; }
            return story(prog, off, a, n, ret, retc);
        });
        fx.t.SetPin([](std::uint64_t, std::uint64_t* pin) { *pin = 7; return SHVI_OK; }, [](std::uint64_t) { return SHVI_OK; });
        fx.api.script_object_pin = [](std::uint64_t, std::uint64_t*) { return SHVI_OK; };
        fx.api.script_object_unpin = [](std::uint64_t) { return SHVI_OK; };
        fx.t.SetModelList({"banshee (Bravado Banshee)  0x123456789ABCDEF0"});
        CHECK(fx.t.Find("spawn.model")->options[0] == "banshee (Bravado Banshee)");
        fx.t.Refresh();
        trainer::Feature* sp = fx.t.Find("spawn.personal");
        CHECK(sp && sp->available && !sp->blocked && fx.t.Usable(*sp));
        g_results[H("GET_ENTITY_COORDS")] = {PackXY(10.0f, 20.0f), F(30.0f)};
        g_results[H("GET_ENTITY_FORWARD_VECTOR")] = {PackXY(1.0f, 0.0f), F(0.0f)};
        g_results[H("VI_GET_PLAYER_CHARACTER_HASH")] = {0x072B3FF4};
        CHECK(fx.t.Activate("spawn.personal"));
        CHECK(creations == 1);
        CHECK(fx.t.Activate("spawn.personal"));  // one request at a time
        CHECK(creations == 1);
        fx.Frame();
        CHECK(Count("SET_PED_INTO_VEHICLE") == 0);  // nothing to enter yet
        g_vehicles.push_back(kVeh);             // the vehicle appears
        g_results[H("GET_ENTITY_MODEL")] = {0x123456789ABCDEF0ull};
        fx.Frame();
        fx.Frame();
        const Call* seat = Last("SET_PED_INTO_VEHICLE");
        CHECK(seat && seat->args.size() >= 3 && seat->args[0] == kPed.lo && seat->args[2] == kVeh.lo);
        CHECK(Count("SET_PED_INTO_VEHICLE") == 1);
        g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
        g_results[H("DOES_ENTITY_EXIST")] = {1};
        g_results[H("VI_GET_JASON_VEHICLE_SERVICE")] = {g.service};
        g_results[H("DECOR_GET_INT")] = {0x1234};
        g.active = g.tracked = 0x5678;  // Jason's current car is another one
        fx.Frame();
        CHECK(g.grants == 1);  // registered through the same grant as "Make current vehicle my personal vehicle"
        CHECK(Count("SET_PED_INTO_VEHICLE") == 1);
    }
    {   // "Put me in spawned vehicles" seats without registering; no vehicle -> it gives up and says so.
        Fixture fx;
        StoryGarage g;
        fx.t.SetScriptCall([] { return true; }, [&](std::uint32_t, std::uint32_t off, const std::uint64_t*, std::uint32_t,
                                                     std::uint64_t* ret, std::uint32_t) {
            if (off == 0xFFFFFF01u) *ret = 0x1234; else ++g.grants;
            return SHVI_OK;
        });
        fx.t.SetPin([](std::uint64_t, std::uint64_t* pin) { *pin = 7; return SHVI_OK; }, [](std::uint64_t) { return SHVI_OK; });
        fx.api.script_object_pin = [](std::uint64_t, std::uint64_t*) { return SHVI_OK; };
        fx.api.script_object_unpin = [](std::uint64_t) { return SHVI_OK; };
        fx.t.SetModelList({"0x123456789ABCDEF0"});
        fx.t.Refresh();
        fx.t.Find("spawn.enter")->on = true;
        CHECK(fx.t.Activate("spawn.vehicle"));
        g_vehicles.push_back(kVeh);
        g_results[H("GET_ENTITY_MODEL")] = {0x123456789ABCDEF0ull};
        fx.Frame();
        fx.Frame();
        CHECK(Count("SET_PED_INTO_VEHICLE") == 1 && g.grants == 0);
        fx.Frame(6000);
        CHECK(fx.t.Status().find("Could not seat you") != std::string::npos);
        g_vehicles.clear();
        CHECK(fx.t.Activate("spawn.vehicle"));
        fx.Frame(96000);
        CHECK(fx.t.Status().find("did not appear") != std::string::npos);
    }
    VehicleExperimentEnv(previous.c_str());
}

// ------------------------------------------------------------------ 2.1.3: weapon search and giving (Z-ROX)
constexpr std::uint32_t kK17 = 0x5875B5DCu, kDuke = 0x298D4E30u, kVf5 = 0x9B877501u, kHiddenW = 0x86C4F67Du;
constexpr std::uint32_t kPistolGroup = 0x18D5FA97u, kRifleGroup = 0x39D5C192u, kSmgGroup = 0xC6E9A5C5u;
std::uint64_t I32(std::int32_t v) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(v)); }

void SetWeaponCatalog() {
    g_viCatalog = {kDuke, kRifleGroup, 0,  kK17, kPistolGroup, 2,  kVf5, kSmgGroup, 0,
                   kHiddenW, 0, 1,  0x5595784Fu, 0, 2};  // the last is the empty-hands item: never listed
    g_viNames = {{kK17, "Klose K17"}, {kDuke, "Duke 556"}, {kHiddenW, "Test Rifle"}};  // VF5: no game text yet
}

// Opens Weapons -> "Search and give weapons" in a fresh menu; returns false if the row is missing.
bool OpenWeaponSearch(Fixture& fx, shvi::ui::Menu& menu) {
    namespace ui = shvi::ui;
    fx.t.BuildMenu(menu);
    menu.RestorePath({1, 1});  // into the Weapons page
    const auto& items = menu.Current().Items();
    const auto row = std::find_if(items.begin(), items.end(), [](const ui::Item& i) { return i.label == "Search and give weapons"; });
    if (row == items.end()) return false;
    menu.RestorePath({1, static_cast<int>(row - items.begin())});
    menu.SetOpen(true);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    return fx.t.IsWeaponSearchOpen(menu);
}
std::vector<std::string> Labels(const shvi::ui::Menu& menu) {
    std::vector<std::string> out;
    for (const auto& i : menu.Current().Items()) out.push_back(i.label);
    return out;
}

void TestWeaponCatalogAndSearch() {
    Fixture fx;
    namespace ui = shvi::ui;
    SetWeaponCatalog();
    ui::Menu menu("VI TRAINER");
    CHECK(OpenWeaponSearch(fx, menu));
    CHECK(fx.t.WeaponCatalogLive() && fx.t.WeaponCatalog().size() == 4);  // hands left out, hidden kept in the catalog
    // wheel order (pistol before rifle before SMG), the game's names, the trainer's own name when the game has none
    CHECK(Labels(menu) == (std::vector<std::string>{"Klose K17", "Duke 556", "Vom Feuer VF5"}));
    CHECK(menu.Current().Items()[0].tag == "owned" && menu.Current().Items()[1].tag == "Rifle");
    CHECK(menu.Current().Items()[1].hint.find("0x298D4E30") != std::string::npos);
    for (char k : std::string("DUKE")) fx.t.HandleMenuKey(menu, k);
    CHECK(menu.Current().SearchBar() == "Search: DUKE" && Labels(menu) == (std::vector<std::string>{"Duke 556"}));
    for (int i = 0; i < 4; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    for (char k : std::string("RIFLE")) fx.t.HandleMenuKey(menu, k);  // by group
    CHECK(Labels(menu) == (std::vector<std::string>{"Duke 556"}));
    for (int i = 0; i < 5; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    for (char k : std::string("0X9B87")) fx.t.HandleMenuKey(menu, k);  // by hash, with 0x
    CHECK(Labels(menu) == (std::vector<std::string>{"Vom Feuer VF5"}));
    for (int i = 0; i < 6; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    for (char k : std::string("75B5")) fx.t.HandleMenuKey(menu, k);  // by hash digits alone
    CHECK(Labels(menu) == (std::vector<std::string>{"Klose K17"}));
    fx.t.HandleMenuKey(menu, 'Q');
    CHECK(Labels(menu) == (std::vector<std::string>{"No matching weapons"}));
    for (int i = 0; i < 5; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    CHECK(menu.Current().SearchBar() == "Search: type a weapon name or hash");
    // Esc leaves the page; hidden weapons show only when asked for
    fx.t.HandleMenuKey(menu, 0x1B);
    CHECK(!fx.t.IsWeaponSearchOpen(menu) && menu.IsOpen());
    fx.t.Find("weapon.showhidden")->on = true;
    ui::Menu menu2("VI TRAINER");
    CHECK(OpenWeaponSearch(fx, menu2));
    CHECK(Labels(menu2).size() == 4 && Labels(menu2)[3] == "Test Rifle" && menu2.Current().Items()[3].tag == "hidden");
    CHECK(Count("VI_GIVE_WEAPON") == 0 && Count("VI_DRAW_WEAPON") == 0);  // browsing gives nothing
}

void TestWeaponGiveFlow() {
    Fixture fx;
    namespace ui = shvi::ui;
    SetWeaponCatalog();
    g_maxAmmo = 300;
    ui::Menu menu("VI TRAINER");
    CHECK(OpenWeaponSearch(fx, menu));
    fx.t.HandleMenuKey(menu, ui::vk::Down);  // arrow keys move through the results
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(!menu.IsOpen() && fx.t.PendingWeaponGrants() == 1);  // the menu closes first (Z-ROX) ...
    CHECK(Count("VI_GIVE_WEAPON") == 0);                        // ... and the inventory work waits for a tick
    g_results[H("VI_GIVE_WEAPON")] = {I32(1)};
    g_results[H("VI_DRAW_WEAPON")] = {I32(0)};
    fx.Frame();
    const Call* give = Last("VI_GIVE_WEAPON");
    CHECK(give && give->args == (std::vector<std::uint64_t>{kDuke, 300, 0}));  // max ammo, story thread first
    fx.Frame();
    CHECK(Count("VI_DRAW_WEAPON") == 1 && fx.t.PendingWeaponGrants() == 1);  // not in the inventory yet
    g_results[H("VI_DRAW_WEAPON")] = {I32(1)};
    fx.Frame();
    CHECK(Count("VI_DRAW_WEAPON") == 2 && Count("VI_GIVE_WEAPON") == 1);
    fx.Frame();
    CHECK(Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 0 && fx.t.PendingWeaponGrants() == 1);  // not in hand yet
    g_heldWeapon = kDuke;
    fx.Frame();
    CHECK(Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 1 && fx.t.PendingWeaponGrants() == 0);
    CHECK(fx.t.Status() == "Duke 556: given with 300 rounds and equipped");
    fx.Frame(50);
    CHECK(Count("VI_GIVE_WEAPON") == 1 && Count("VI_DRAW_WEAPON") == 2);  // nothing more once done
    for (const auto& w : fx.t.WeaponCatalog())
        if (w.hash == kDuke) CHECK(w.owned);
}

void TestWeaponGiveNeverDuplicates() {
    Fixture fx;
    SetWeaponCatalog();
    fx.t.LoadWeaponCatalog();
    CHECK(fx.t.QueueWeaponGive(kK17));
    CHECK(!fx.t.QueueWeaponGive(kK17));  // the same weapon twice in a row: refused
    CHECK(fx.t.Status() == "Klose K17 is already on its way");
    CHECK(fx.t.QueueWeaponGive(kDuke));  // others queue behind it and run one at a time
    g_results[H("VI_GIVE_WEAPON")] = {I32(2)};  // the player already carries it: shvi_core adds nothing
    g_results[H("VI_DRAW_WEAPON")] = {I32(2)};
    g_heldWeapon = kK17;
    fx.Frame();
    CHECK(Count("VI_GIVE_WEAPON") == 1 && Last("VI_GIVE_WEAPON")->args[0] == kK17);
    fx.Frame();
    fx.Frame();
    CHECK(Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 1);
    CHECK(fx.t.Status() == "Klose K17: already yours, equipped and refilled");
    CHECK(fx.t.PendingWeaponGrants() == 1);
    g_results[H("VI_GIVE_WEAPON")] = {I32(-3)};  // no free slot of that kind
    fx.Frame();
    CHECK(Last("VI_GIVE_WEAPON")->args[0] == kDuke && fx.t.PendingWeaponGrants() == 0);
    CHECK(fx.t.Status() == "No free slot for Duke 556: drop a weapon of that kind first");
    CHECK(Count("VI_DRAW_WEAPON") == 1);  // a refused weapon is never drawn
    for (std::size_t i = 0; i < fx.t.kMaxQueuedWeapons; ++i) CHECK(fx.t.QueueWeaponGive(0x1000u + static_cast<std::uint32_t>(i)));
    CHECK(!fx.t.QueueWeaponGive(kVf5) && fx.t.PendingWeaponGrants() == fx.t.kMaxQueuedWeapons);
}

void TestWeaponGiveThreadRetryAndTimeouts() {
    Fixture fx;
    SetWeaponCatalog();
    fx.t.LoadWeaponCatalog();
    g_results[H("VI_GIVE_WEAPON")] = {I32(3)};  // waiting for the main story VM's thread
    CHECK(fx.t.QueueWeaponGive(kVf5));
    fx.Frame();
    CHECK(Last("VI_GIVE_WEAPON")->args == (std::vector<std::uint64_t>{kVf5, 250, 0}));  // no GET_MAX_AMMO answer: 250
    fx.Frame(800);
    CHECK(Last("VI_GIVE_WEAPON")->args[2] == 1 && fx.t.PendingWeaponGrants() == 1);  // then any tick thread
    fx.Frame(3000);
    CHECK(fx.t.PendingWeaponGrants() == 0 && fx.t.Status() == "Could not reach the inventory for Vom Feuer VF5");
    g_results[H("VI_GIVE_WEAPON")] = {I32(1)};
    g_results[H("VI_DRAW_WEAPON")] = {I32(0)};
    CHECK(fx.t.QueueWeaponGive(kVf5));
    fx.Frame();
    fx.Frame(3000);
    CHECK(fx.t.PendingWeaponGrants() == 1);
    fx.Frame(3100);
    CHECK(fx.t.PendingWeaponGrants() == 0 && fx.t.Status() == "Vom Feuer VF5 never appeared in the inventory");
    g_results[H("VI_DRAW_WEAPON")] = {I32(1)};
    CHECK(fx.t.QueueWeaponGive(kVf5));
    fx.Frame();
    fx.Frame();
    fx.Frame(2600);  // never seen in hand: no refill of whatever else is held
    CHECK(Count("_REFILL_AMMO_IN_CURRENT_PED_WEAPON") == 0);
    CHECK(fx.t.Status() == "Vom Feuer VF5 given: choose it from the weapon wheel");
    g_results[H("VI_GIVE_WEAPON")] = {I32(-1)};
    CHECK(fx.t.QueueWeaponGive(0x12345678u));
    fx.Frame();
    CHECK(fx.t.Status() == "Weapon 0x12345678 is not a weapon this game can give");
    g_results[H("VI_GIVE_WEAPON")] = {I32(-2)};
    CHECK(fx.t.QueueWeaponGive(kVf5));
    fx.Frame();
    CHECK(fx.t.Status() == "No inventory yet: try again once you can move");
    g_results[H("VI_GIVE_WEAPON")] = {I32(-5)};
    CHECK(fx.t.QueueWeaponGive(kVf5));
    fx.Frame();
    CHECK(fx.t.Status() == "The inventory refused Vom Feuer VF5" && fx.t.PendingWeaponGrants() == 0);
}

void TestWeaponGiveDroppedOnPlayerChange() {
    Fixture fx;
    SetWeaponCatalog();
    fx.t.LoadWeaponCatalog();
    g_results[H("VI_GIVE_WEAPON")] = {I32(1)};
    g_results[H("VI_DRAW_WEAPON")] = {I32(0)};
    CHECK(fx.t.QueueWeaponGive(kDuke));
    fx.Frame();
    g_results[H("PLAYER_PED_ID")] = {0x9999, 0x8888};  // a character switch
    fx.Frame();
    CHECK(fx.t.PendingWeaponGrants() == 0 && Count("VI_DRAW_WEAPON") == 0);
    CHECK(fx.t.Status() == "Weapon request for Duke 556 dropped: the player changed");
}

void TestWeaponGiveWithoutCore() {
    Fixture fx;
    namespace ui = shvi::ui;
    for (const char* n : {"VI_WEAPON_CATALOG", "VI_WEAPON_NAME", "VI_GIVE_WEAPON", "VI_DRAW_WEAPON", "VI_HAS_WEAPON_ITEM"})
        g_bound.erase(H(n));
    fx.t.Refresh();
    CHECK(!fx.t.Find("weapon.search")->available && !fx.t.Find("weapon.showhidden")->available);
    ui::Menu menu("VI TRAINER");
    CHECK(OpenWeaponSearch(fx, menu));  // still searchable: the trainer's own named list
    CHECK(!fx.t.WeaponCatalogLive() && fx.t.WeaponCatalog().size() == std::size(trainer::kWeapons) - 1);
    CHECK(Labels(menu)[0].find("needs ScriptHook VI 2.1.3") != std::string::npos);
    for (char k : std::string("K17")) fx.t.HandleMenuKey(menu, k);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(menu.IsOpen() && fx.t.PendingWeaponGrants() == 0);  // nothing to give with: the menu stays
    fx.Frame();
    CHECK(Count("VI_GIVE_WEAPON") == 0 && Count("VI_WEAPON_CATALOG") == 0);
}

void TestSearchBlocksGameControls() {
    Fixture fx;
    namespace ui = shvi::ui;
    SetWeaponCatalog();
    ui::Menu menu("VI TRAINER");
    CHECK(OpenWeaponSearch(fx, menu) && fx.t.IsSearchOpen(menu));
    fx.t.BlockGameplayControls();
    bool move = false, sprint = false, pause = false;
    for (const auto& c : g_calls) {
        if (c.hash != H("DISABLE_CONTROL_ACTION") || c.args.size() != 3) continue;
        move = move || c.args[1] == 0x4D8FB4C1u;  // INPUT_MOVE_LR
        sprint = sprint || c.args[1] == trainer::HashName32("INPUT_SPRINT");
        pause = pause || c.args[1] == trainer::HashName32("INPUT_FRONTEND_PAUSE");
    }
    CHECK(move && sprint && pause);
    fx.t.HandleMenuKey(menu, 0x1B);
    CHECK(!fx.t.IsSearchOpen(menu));
}

void TestStatusLine() {
    Fixture fx;
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(1.5f, 2.5f), F(3.5f)};
    g_results[H("GET_ENTITY_SPEED")] = {F(10.0f)};
    fx.Frame();
    CHECK(fx.t.Status().find("X 1.5") != std::string::npos && fx.t.Status().find("36 km/h") != std::string::npos);
}


// ------------------------------------------------------------------ 2.1.4 (Z-ROX plus5 easy wins)
int RootRow(shvi::ui::Menu& menu, const std::string& label) {
    const auto& items = menu.Root().Items();
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items[i].label == label) return static_cast<int>(i);
    return -1;
}
int RowOf(const shvi::ui::Menu& menu, const std::string& label) {
    const auto& items = menu.Current().Items();
    for (std::size_t i = 0; i < items.size(); ++i)
        if (items[i].label == label) return static_cast<int>(i);
    return -1;
}
void TypeText(Fixture& fx, shvi::ui::Menu& menu, const char* s) {
    for (; *s; ++s) fx.t.HandleMenuKey(menu, static_cast<std::uint32_t>(*s));
}
const Call* LastFall() { return Last("_0x3E81CFC1C0233E07"); }

void TestSearchAllRows() {
    Fixture fx;
    namespace ui = shvi::ui;
    ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    CHECK(RootRow(menu, "Search all rows") >= 0 && RootRow(menu, "Settings") >= 0);
    menu.SetOpen(true);
    fx.t.HandleMenuKey(menu, 0x72);  // F3
    CHECK(fx.t.IsSearchAllOpen(menu) && fx.t.IsSearchOpen(menu));
    TypeText(fx, menu, "FLY");
    auto labels = Labels(menu);
    CHECK(!labels.empty() && labels[0] == "Fly (jetpack)");
    // a found row works in place
    menu.ResetCursor();
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.Find("player.fly")->on && Count("SET_PED_GRAVITY") >= 1);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(!fx.t.Find("player.fly")->on && Last("SET_PED_GRAVITY")->args.back() == 1);
    CHECK(fx.t.IsSearchAllOpen(menu));
    // Backspace erases, settings rows are found too
    for (int i = 0; i < 3; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    TypeText(fx, menu, "REMEMBER");
    CHECK(RowOf(menu, "Remember switches and values") >= 0);
    for (int i = 0; i < 8; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    TypeText(fx, menu, "ZQXZQ");
    CHECK(RowOf(menu, "No matching rows") >= 0);
    // Esc leaves the page; / opens it again from inside another page
    fx.t.HandleMenuKey(menu, 0x1B);
    CHECK(!fx.t.IsSearchOpen(menu) && menu.IsOpen());
    menu.RestorePath({0, 1});
    fx.t.HandleMenuKey(menu, 0xBF);
    CHECK(fx.t.IsSearchAllOpen(menu));
    TypeText(fx, menu, "INVINC");
    labels = Labels(menu);
    CHECK(!labels.empty() && labels[0] == "Invincible");
    // the search keys do not type into the query
    fx.t.HandleMenuKey(menu, 0x72);
    CHECK(fx.t.IsSearchAllOpen(menu) && Labels(menu)[0] == "Invincible");
    // with no core natives nothing found is usable, and nothing is called
    Fixture none(false);
    ui::Menu m2("VI TRAINER");
    none.t.BuildMenu(m2);
    m2.SetOpen(true);
    none.t.HandleMenuKey(m2, 0x72);
    TypeText(none, m2, "FLY");
    const std::size_t before = g_calls.size();
    m2.ResetCursor();
    none.t.HandleMenuKey(m2, ui::vk::Return);
    CHECK(!none.t.Find("player.fly")->on && g_calls.size() == before);
}

void TestSavedPlaces() {
    Fixture fx;
    namespace ui = shvi::ui;
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(10.0f, 20.0f), F(30.0f)};
    g_results[H("GET_ENTITY_HEADING")] = {F(90.0f)};
    fx.Frame();
    ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    const int tp = RootRow(menu, "Teleport");
    CHECK(tp >= 0);
    menu.RestorePath({tp, 0});
    const int row = RowOf(menu, "Saved places");
    CHECK(row >= 0);
    menu.RestorePath({tp, row});
    menu.SetOpen(true);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(RowOf(menu, "Save this spot") == 0 && RowOf(menu, "Nothing saved yet") >= 0);
    // Save this spot -> name page -> type -> Enter
    menu.RestorePath({tp, row, 0});
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.IsNameEntryOpen(menu) && fx.t.IsSearchOpen(menu));
    TypeText(fx, menu, "HOME");
    CHECK(RowOf(menu, "Save as \"HOME\"") == 0);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(!fx.t.IsSearchOpen(menu));
    CHECK(fx.t.Places().size() == 1 && fx.t.Places()[0].name == "HOME");
    CHECK(fx.t.Places()[0].pos.x == 10.0f && fx.t.Places()[0].pos.z == 30.0f && fx.t.Places()[0].heading == 90.0f);
    const int home = RowOf(menu, "HOME");
    CHECK(home >= 0 && RowOf(menu, "1 saved place") >= 0);
    // an unnamed place gets a default name
    menu.RestorePath({tp, row, 0});
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.Places().size() == 2 && fx.t.Places()[1].name == "PLACE 2");
    // go there: nearby, so the player is moved and turned
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(12.0f, 20.0f), F(30.0f)};
    const int setBefore = Count("SET_ENTITY_COORDS");
    menu.RestorePath({tp, row, home});
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(Count("SET_ENTITY_COORDS") == setBefore + 1);
    CHECK(Last("SET_ENTITY_COORDS")->args[2] == PackXY(10.0f, 20.0f) && Last("SET_ENTITY_COORDS")->args[3] == F(30.0f));
    CHECK(Last("SET_ENTITY_HEADING") && Last("SET_ENTITY_HEADING")->args.back() == F(90.0f));
    // rename
    menu.RestorePath({tp, row, 1});
    fx.t.HandleMenuKey(menu, ui::vk::Right);
    menu.RestorePath({tp, row, home});
    CHECK(menu.Current().Items()[static_cast<std::size_t>(home)].kind == ui::Item::Submenu);
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.IsNameEntryOpen(menu) && RowOf(menu, "Rename to \"HOME\"") == 0);
    for (int i = 0; i < 4; ++i) fx.t.HandleMenuKey(menu, ui::vk::Back);
    TypeText(fx, menu, "SAFE HOUSE");
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.Places().size() == 2 && fx.t.Places()[0].name == "SAFE HOUSE" && fx.t.Places()[0].pos.x == 10.0f);
    // Esc cancels a rename
    menu.RestorePath({tp, row, home});
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    TypeText(fx, menu, "X");
    fx.t.HandleMenuKey(menu, 0x1B);
    CHECK(!fx.t.IsSearchOpen(menu) && fx.t.Places()[0].name == "SAFE HOUSE");
    // delete
    menu.RestorePath({tp, row, 1});
    fx.t.HandleMenuKey(menu, ui::vk::Right);
    menu.RestorePath({tp, row, home});
    fx.t.HandleMenuKey(menu, ui::vk::Return);
    CHECK(fx.t.Places().size() == 1 && fx.t.Places()[0].name == "PLACE 2");
    CHECK(RowOf(menu, "SAFE HOUSE") < 0 && RowOf(menu, "PLACE 2") >= 0);

    // the text file round trip: names with spaces, bad lines skipped, names cleaned
    const std::string text = fx.t.PlacesText();
    CHECK(text.find("place 10.000 20.000 30.000 90.0000 PLACE 2\n") != std::string::npos);
    Fixture other;
    other.t.LoadPlacesText(text + "junk\nplace 1 2\nplace nan 2 3 4 BAD\nplace 1 2 3 4    MY  SPOT   \r\n");
    CHECK(other.t.Places().size() == 2 && other.t.Places()[1].name == "MY  SPOT" && other.t.Places()[1].pos.z == 3.0f);
    CHECK(trainer::Trainer::CleanName(std::string("  a\tb\x01") + std::string(40, 'c')).size() == 32);
}

void TestStorageFiles() {
    const char* tmp = std::getenv("TEMP");
    if (!tmp) tmp = ".";
    const std::string dir = std::string(tmp) + "\\vt214_test_";
    std::remove((dir + "trainer_settings.txt").c_str());
    std::remove((dir + "trainer_places.txt").c_str());
    {
        Fixture fx;
        fx.t.SetStorageDir(dir);  // nothing there yet
        CHECK(!fx.t.SaveSettingsIfChanged());
        fx.t.Set("player.god", true);
        CHECK(fx.t.SaveSettingsIfChanged() && !fx.t.SaveSettingsIfChanged());
        fx.t.LoadPlacesText("place 1 2 3 4 SPOT\n");
    }
    {
        Fixture fx;
        fx.t.SetStorageDir(dir);
        CHECK(fx.t.Find("player.god")->on);
        CHECK(!fx.t.SaveSettingsIfChanged());
    }
    std::remove((dir + "trainer_settings.txt").c_str());
    std::remove((dir + "trainer_places.txt").c_str());
}

void TestRememberedSettings() {
    std::string text;
    {
        Fixture fx;
        fx.t.Set("player.god", true);
        fx.t.Set("player.fly", true);     // never remembered
        fx.t.Set("tp.noclip", true);      // never remembered
        fx.t.Set("skip.opening", true);   // a one-shot switch that is remembered
        fx.t.Find("player.moverate")->f = 1.5f;
        fx.t.settings.reapplyMs = 700;
        text = fx.t.SettingsText();
    }
    CHECK(text.find("on player.god\n") != std::string::npos);
    CHECK(text.find("on skip.opening\n") != std::string::npos);
    CHECK(text.find("player.fly") == std::string::npos && text.find("tp.noclip") == std::string::npos);
    CHECK(text.find("value player.moverate 1.500\n") != std::string::npos);
    CHECK(text.find("setting reapply 700\n") != std::string::npos && text.find("setting remember 1\n") != std::string::npos);
    {
        Fixture fx;
        fx.t.LoadSettingsText(text + "on player.fly\non no.such.feature\nvalue player.moverate 99\n");
        CHECK(fx.t.Find("player.god")->on && fx.t.Find("skip.opening")->on);
        CHECK(!fx.t.Find("player.fly")->on);
        CHECK(fx.t.Find("player.moverate")->f == 5.0f);  // the later, out-of-range line is clamped
        CHECK(fx.t.settings.reapplyMs == 700);
        CHECK(Count("VI_FAST_OPENING") == 0);
        fx.Frame();  // a remembered one-shot switch is applied once the player is there
        CHECK(Count("VI_FAST_OPENING") == 1 && Last("VI_FAST_OPENING")->args[0] == 1);
        fx.Frame(5000);
        CHECK(Count("VI_FAST_OPENING") == 1 && Count("SET_ENTITY_INVINCIBLE") >= 1);
    }
    {
        Fixture fx;
        fx.t.Set("player.god", true);
        fx.t.settings.remember = false;
        const std::string off = fx.t.SettingsText();
        CHECK(off.find("setting remember 0\n") != std::string::npos && off.find("\non ") == std::string::npos);
        Fixture again;
        again.t.LoadSettingsText(text + "setting remember 0\n");
        CHECK(!again.t.settings.remember && !again.t.Find("player.god")->on);
    }
}

void TestSkipAndHud() {
    Fixture fx;
    g_results[H("VI_SKIP_CUTSCENES")] = {1};
    CHECK(fx.t.Activate("skip.cutscene"));
    CHECK(fx.t.Status() == "Skipped the cutscene");
    g_results[H("VI_SKIP_CUTSCENES")] = {0};
    g_results[H("VI_CUTSCENES_PLAYING")] = {2};
    fx.t.Activate("skip.cutscene");
    CHECK(fx.t.Status().find("cannot be skipped yet") != std::string::npos);
    g_results[H("VI_CUTSCENES_PLAYING")] = {3};
    fx.t.Activate("skip.playing");
    CHECK(fx.t.Status() == "3 cutscenes are playing");
    g_results[H("VI_CUTSCENES_PLAYING")] = {static_cast<std::uint64_t>(static_cast<std::uint32_t>(-1))};
    fx.t.Activate("skip.playing");
    CHECK(fx.t.Status().find("could not be read") != std::string::npos);
    const int skips = Count("VI_SKIP_CUTSCENES");
    fx.t.Set("skip.auto", true);
    fx.Frame(5000);
    fx.Frame(5000);
    CHECK(Count("VI_SKIP_CUTSCENES") >= skips + 2);
    g_results[H("VI_FAST_OPENING")] = {1};
    fx.t.Set("skip.opening", true);
    CHECK(Last("VI_FAST_OPENING")->args[0] == 1 && fx.t.Status().find("on (") != std::string::npos);
    g_results[H("VI_FAST_OPENING")] = {0};
    fx.t.Set("skip.opening", false);
    CHECK(Last("VI_FAST_OPENING")->args[0] == 0);
    fx.t.Set("misc.hidehud", true);
    CHECK(Last("VI_HIDE_HUD") && Last("VI_HIDE_HUD")->args[0] == 1);
    const int hides = Count("VI_HIDE_HUD");
    fx.Frame(5000);
    CHECK(Count("VI_HIDE_HUD") > hides);  // held: the game puts its HUD back now and then
    fx.t.Set("misc.hidehud", false);
    CHECK(Last("VI_HIDE_HUD")->args[0] == 0);

    // without the shvi_core natives (another game version) the rows are n/a and nothing is called
    Fixture missing;
    for (const char* n : {"VI_SKIP_CUTSCENES", "VI_CUTSCENES_PLAYING", "VI_FAST_OPENING", "VI_HIDE_HUD", "VI_RUN_MULTIPLIER"}) g_bound.erase(H(n));
    missing.t.Refresh();
    for (const char* id : {"skip.cutscene", "skip.auto", "skip.playing", "skip.opening", "misc.hidehud", "player.strength"})
        CHECK(!missing.t.Find(id)->available);
    CHECK(missing.t.Find("player.fly")->available);
    const std::size_t before = g_calls.size();
    missing.t.Activate("skip.cutscene");
    missing.t.Set("misc.hidehud", true);
    CHECK(Count("VI_SKIP_CUTSCENES") == 0 && Count("VI_HIDE_HUD") == 0 && g_calls.size() == before);
}

void TestSuperStrength() {
    Fixture fx;
    fx.t.Set("player.strength", true);
    CHECK(Last("VI_RUN_MULTIPLIER") && Last("VI_RUN_MULTIPLIER")->args[0] == F(2.0f));
    CHECK(LastFall() && LastFall()->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, 10, F(0.0f)}));
    // Space on the ground: up 9, ahead by the speed + 4 along the facing
    g_results[H("GET_ENTITY_FORWARD_VECTOR")] = {PackXY(0.0f, 1.0f), F(0.0f)};
    g_results[H("GET_ENTITY_SPEED")] = {F(3.0f)};
    trainer::Trainer::MoveInput in;
    in.jump = true;
    fx.t.SetMoveInput(in);
    fx.Frame();
    const Call* v = Last("SET_ENTITY_VELOCITY");
    CHECK(v && v->args == (std::vector<std::uint64_t>{kPed.lo, kPed.hi, PackXY(0.0f, 7.0f), F(9.0f)}));
    // not again from the air
    g_results[H("IS_ENTITY_IN_AIR")] = {1};
    const int n = Count("SET_ENTITY_VELOCITY");
    fx.Frame();
    CHECK(Count("SET_ENTITY_VELOCITY") == n);
    // kept on a new ped
    const int runs = Count("VI_RUN_MULTIPLIER");
    fx.t.SetMoveInput({});
    fx.Frame(1000);
    CHECK(Count("VI_RUN_MULTIPLIER") == runs + 1);
    fx.t.Set("player.strength", false);
    CHECK(Last("VI_RUN_MULTIPLIER")->args[0] == F(1.0f) && LastFall()->args[3] == F(1.0f));
}

void TestFly() {
    Fixture fx;
    g_results[H("GET_ENTITY_COORDS")] = {PackXY(0.0f, 0.0f), F(10.0f)};
    g_results[H("GET_ENTITY_HEIGHT_ABOVE_GROUND")] = {F(5.0f)};
    fx.t.Set("player.fly", true);
    CHECK(Last("SET_PED_GRAVITY")->args.back() == 0 && Last("SET_ENTITY_HAS_GRAVITY")->args.back() == 0);
    CHECK(Last("SET_PED_CAN_RAGDOLL")->args.back() == 0 && LastFall()->args[3] == F(0.0f));
    CHECK(Last("SET_ENTITY_COORDS")->args[3] == F(10.5f));  // lifted off the ground
    // camera looking north, W held: speeds up by 20 m/s per second to 8 m/s
    g_results[H("GET_GAMEPLAY_CAM_ROT")] = {PackXY(0.0f, 0.0f), F(0.0f)};
    trainer::Trainer::MoveInput in;
    in.ahead = 1;
    fx.t.SetMoveInput(in);
    fx.Frame(100);
    const Call* v = Last("SET_ENTITY_VELOCITY");
    CHECK(v && std::fabs(shvi_u2f(v->args[2] >> 32) - 2.0f) < 0.01f && shvi_u2f(v->args[3]) == 0.0f);
    for (int i = 0; i < 10; ++i) fx.Frame(100);
    CHECK(std::fabs(shvi_u2f(Last("SET_ENTITY_VELOCITY")->args[2] >> 32) - 8.0f) < 0.01f);
    in.fast = true;
    fx.t.SetMoveInput(in);
    for (int i = 0; i < 20; ++i) fx.Frame(100);
    CHECK(std::fabs(shvi_u2f(Last("SET_ENTITY_VELOCITY")->args[2] >> 32) - 25.0f) < 0.01f);
    // down near the ground stops the descent
    in = {};
    in.up = -1;
    fx.t.SetMoveInput(in);
    g_results[H("GET_ENTITY_HEIGHT_ABOVE_GROUND")] = {F(0.3f)};
    for (int i = 0; i < 20; ++i) fx.Frame(100);
    CHECK(shvi_u2f(Last("SET_ENTITY_VELOCITY")->args[3]) == 0.0f);
    g_results[H("GET_ENTITY_HEIGHT_ABOVE_GROUND")] = {F(5.0f)};
    fx.Frame(100);
    CHECK(std::fabs(shvi_u2f(Last("SET_ENTITY_VELOCITY")->args[3]) + 6.0f) < 0.01f);
    // keys let go: it slows and holds its place (no runaway from a long frame)
    fx.t.SetMoveInput({});
    for (int i = 0; i < 5; ++i) fx.Frame(5000);
    const Call* rest = Last("SET_ENTITY_VELOCITY");
    CHECK(std::fabs(shvi_u2f(rest->args[3])) < 2.01f && std::fabs(shvi_u2f(rest->args[2] >> 32)) < 0.01f);
    // off: gravity and ragdoll back, fall damage back unless Super strength is on
    fx.t.Set("player.fly", false);
    CHECK(Last("SET_PED_GRAVITY")->args.back() == 1 && Last("SET_ENTITY_HAS_GRAVITY")->args.back() == 1);
    CHECK(Last("SET_PED_CAN_RAGDOLL")->args.back() == 1 && LastFall()->args[3] == F(1.0f));
    fx.t.Set("player.strength", true);
    fx.t.Set("player.fly", true);
    fx.t.Set("player.fly", false);
    CHECK(LastFall()->args[3] == F(0.0f));
    // in a vehicle Fly waits
    fx.t.Set("player.fly", true);
    g_results[H("GET_VEHICLE_PED_IS_USING")] = {kVeh.lo, kVeh.hi};
    fx.Frame();
    const int n = Count("SET_ENTITY_VELOCITY");
    fx.t.SetMoveInput(in);
    fx.Frame(100);
    CHECK(Count("SET_ENTITY_VELOCITY") == n);
}


// ------------------------------------------------------------------ 2.1.5 money and items (Z-ROX plus5)
using Tr = trainer::Trainer;
constexpr std::uint32_t kCashItem = 0x7C407083u, kArmourItem = 0xA4D3299Cu;

void TestMoneyGiveCash() {
    Fixture fx;
    g_wallet = 5000;
    CHECK(fx.t.Find("money.amount")->i == 1);  // $10,000
    CHECK(fx.t.Activate("money.give"));
    const Call* give = Last("VI_GIVE_ITEM");
    CHECK(give && give->args == (std::vector<std::uint64_t>{kCashItem, 10000, 0}));
    fx.Frame(100);
    CHECK(fx.t.MoneyBusy());
    fx.Frame(700);
    CHECK(!fx.t.MoneyBusy() && fx.t.Status() == "+$10,000: $15,000 on hand");
    fx.t.Activate("money.give");  // only $5,000 fits
    fx.Frame(800);
    CHECK(fx.t.Status().find("+$5,000: the wallet is full at $20,000") == 0);
    fx.t.Activate("money.give");  // refused at the limit
    CHECK(!fx.t.MoneyBusy() && fx.t.Status().find("takes no more cash") != std::string::npos);
    fx.t.Activate("money.fill");
    CHECK(fx.t.Status().find("The wallet is full: $20,000") == 0);
    // No wallet limit: lifted and kept up; Fill then adds $1,000,000
    fx.t.Set("money.nolimit", true);
    CHECK(Last("VI_WALLET_LIMIT")->args[0] == 1 && fx.t.Status().find("No wallet limit: on") == 0);
    const int limits = Count("VI_WALLET_LIMIT");
    fx.Frame(5000);
    CHECK(Count("VI_WALLET_LIMIT") > limits && Last("VI_WALLET_LIMIT")->args[0] == 1);
    fx.t.Activate("money.fill");
    fx.Frame(800);
    CHECK(fx.t.Status() == "+$1,000,000: $1,020,000 on hand");
    fx.t.Find("money.amount")->i = 4;  // $10,000,000
    fx.t.Activate("money.give");
    CHECK(Last("VI_GIVE_ITEM")->args[1] == 10000000);
    fx.Frame(800);
    fx.t.Set("money.nolimit", false);
    CHECK(Last("VI_WALLET_LIMIT")->args[0] == 0 && fx.t.Status() == "No wallet limit: off ($20,000 again)");
    // one request at a time; the story tick first, any tick after 0.75 s
    g_retryUntilAny = true;
    g_wallet = 0;
    fx.t.Find("money.amount")->i = 0;
    fx.t.Activate("money.give");
    CHECK(fx.t.MoneyBusy() && Last("VI_GIVE_ITEM")->args[2] == 0);
    fx.t.Activate("money.fill");
    CHECK(fx.t.Status() == "Still busy with the last money request");
    fx.Frame(400);
    CHECK(fx.t.MoneyBusy() && g_wallet == 0);
    fx.Frame(400);
    CHECK(Last("VI_GIVE_ITEM")->args[2] == 1 && g_wallet == 1000);
    fx.Frame(800);
    CHECK(!fx.t.MoneyBusy() && fx.t.Status() == "+$1,000: $1,000 on hand");
}

void TestMoneyBank() {
    Fixture fx;
    g_bank = 1885770;
    CHECK(fx.t.Activate("money.bankadd"));  // $1,000,000 step by default
    CHECK(Last("VI_SET_BANK")->args[0] == 2885770 && fx.t.Status() == "Bank: $2,885,770");
    fx.t.Find("money.bankstep")->i = 2;
    fx.t.Activate("money.banktake");
    CHECK(g_bank == 0 && fx.t.Status() == "Bank: $0");  // never below $0
    fx.t.Activate("money.bankadd");
    CHECK(g_bank == 100000000);
    g_noBank = true;
    fx.t.Activate("money.bankadd");
    CHECK(fx.t.Status().find("no bank money to change") != std::string::npos && !fx.t.MoneyBusy());
    g_noBank = false;
    g_retryUntilAny = true;
    fx.t.Activate("money.bankadd");
    CHECK(fx.t.MoneyBusy() && g_bank == 100000000);
    fx.Frame(800);
    CHECK(!fx.t.MoneyBusy() && g_bank == 200000000 && Last("VI_SET_BANK")->args[1] == 1);
    CHECK(Tr::BankAfter(999999999999ll, 100000000) == 999999999999ll);
    CHECK(Tr::BankAfter(999999999999ll + 7, 100000) == 999999999999ll + 7);
    CHECK(Tr::BankAfter(999999999999ll + 7, -100000) == 999999999999ll + 7 - 100000);
    CHECK(Tr::BankAfter(50000, -100000) == 0 && Tr::BankAfter(1880000, 1000000) == 2880000);
    CHECK(Tr::Dollars(1234567) == "$1,234,567" && Tr::Dollars(0) == "$0" && Tr::Dollars(999) == "$999" && Tr::Dollars(1000) == "$1,000");
}

void TestMoneyShowArmourKeepFull() {
    Fixture fx;
    g_wallet = 19667;
    g_bank = 1885770;
    fx.t.Activate("money.show");
    CHECK(fx.t.Status() == "Wallet $19,667, bank $1,885,770");
    fx.t.Activate("money.armour");
    CHECK(Last("VI_GIVE_ITEM")->args == (std::vector<std::uint64_t>{kArmourItem, 1, 0}));
    fx.Frame(800);
    CHECK(fx.t.Status() == "Body armour: 1 in the inventory; put one on from there");
    g_refuseItems = true;
    fx.t.Activate("money.armour");
    CHECK(fx.t.Status().find("No room for body armour") == 0);
    g_refuseItems = false;
    // Keep wallet full tops up quietly
    g_wallet = 3000;
    const std::string before = fx.t.Status();
    fx.t.Set("money.keepfull", true);
    CHECK(Last("VI_GIVE_ITEM")->args[1] == 17000);
    fx.Frame(800);
    CHECK(g_wallet == 20000 && fx.t.Status() == before);
    const int gives = Count("VI_GIVE_ITEM");
    fx.Frame(5000);
    CHECK(Count("VI_GIVE_ITEM") == gives);  // full: nothing to do
    g_wallet = 100;
    fx.Frame(5000);
    CHECK(Count("VI_GIVE_ITEM") == gives + 1 && Last("VI_GIVE_ITEM")->args[1] == 19900);
    // remembered: Keep wallet full and the amounts, never No wallet limit
    fx.t.Set("money.nolimit", true);
    fx.t.Find("money.amount")->i = 3;
    const std::string text = fx.t.SettingsText();
    CHECK(text.find("on money.keepfull\n") != std::string::npos && text.find("money.nolimit") == std::string::npos);
    CHECK(text.find("value money.amount 3\n") != std::string::npos);
    // the limit not found in the game's data: the switch goes back off
    fx.t.Set("money.nolimit", false);
    g_limitMissing = true;
    fx.t.Set("money.nolimit", true);
    CHECK(!fx.t.Find("money.nolimit")->on && fx.t.Status().find("wasn't found") != std::string::npos);
}

void TestMoneyWithoutCore() {
    Fixture fx;
    for (const char* n : {"VI_CASH", "VI_GIVE_ITEM", "VI_ITEM_COUNT", "VI_SET_BANK", "VI_WALLET_LIMIT"}) g_bound.erase(H(n));
    fx.t.Refresh();
    for (const char* id : {"money.give", "money.fill", "money.keepfull", "money.nolimit", "money.show", "money.bankadd",
                           "money.banktake", "money.armour"})
        CHECK(!fx.t.Find(id)->available);
    const std::size_t before = g_calls.size();
    fx.t.Activate("money.give");
    fx.t.Activate("money.bankadd");
    fx.t.Set("money.nolimit", true);
    CHECK(g_calls.size() == before && !fx.t.MoneyBusy());
    // the menu has a Money page
    shvi::ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    CHECK(RootRow(menu, "Money") >= 0);
}

}  // namespace

void TestViseCatalogIntegration() {
    namespace ui = shvi::ui;
    Fixture fx;
    ui::Menu menu("VI TRAINER");
    fx.t.BuildMenu(menu);
    menu.SetOpen(true);
    const int search = RootRow(menu, "Search all rows");
    auto enter = [&](const char* query, const char* label) {
        menu.SetOpen(true);
        menu.RestorePath({0});
        fx.t.HandleMenuKey(menu, 0x72);
        TypeText(fx, menu, query);
        const int row = RowOf(menu, label);
        CHECK(row >= 0);
        if (row < 0) return false;
        menu.RestorePath({search, row});
        fx.t.HandleMenuKey(menu, ui::vk::Return);
        CHECK(fx.t.IsSearchOpen(menu));
        return true;
    };
    CHECK(vise_menu::kTeleportPresets.size() == 27);
    CHECK(vise_menu::ped_catalog::kPedCatalog.size() == 2319);
    if (enter("LEONIDA", "Search Leonida locations")) {
        TypeText(fx, menu, "VICE CITY CENTRAL COAST");
        int row = RowOf(menu, "Vice City Central Coast");
        CHECK(row >= 0);
        if (row >= 0) {
            auto path = menu.Path(); path.back() = row; menu.RestorePath(path);
            fx.t.HandleMenuKey(menu, ui::vk::Return);
            CHECK(Count("START_PLAYER_TELEPORT") == 1);
            CHECK(!menu.IsOpen());
        }
    }
    if (!vise_menu::kScenarioCatalog.empty() && enter("SCENARIOS", "Search scenarios and emotes")) {
        TypeText(fx, menu, "PICKUP BOX 1");
        int row = RowOf(menu, "Carry: Pickup Box 1");
        CHECK(row >= 0);
        if (row >= 0) {
            auto path = menu.Path(); path.back() = row; menu.RestorePath(path);
            fx.t.HandleMenuKey(menu, ui::vk::Return);
            CHECK(Count("TASK_START_SCENARIO_IN_PLACE_HASH") == 1);
            auto* call = Last("TASK_START_SCENARIO_IN_PLACE_HASH");
            CHECK(call && call->args.size() == 8 && call->args[2] == 0x779AF551u);
            CHECK(!menu.IsOpen());
        }
    }
    if (enter("NPC MODELS", "Search and spawn NPC models")) {
        CHECK(menu.Current().Items().size() <= 62);
        TypeText(fx, menu, "ZZZNOPE999");
        CHECK(RowOf(menu, "No matching entries") >= 0);
    }
    // Known blocked features remain in the registry for diagnostic compatibility but are not presented.
    CHECK(!fx.t.VisibleInMenu(*fx.t.Find("spawn.vehicle")));
    Fixture none(false);
    CHECK(!none.t.VisibleInMenu(*none.t.Find("skip.cutscene")));
    CHECK(!none.t.VisibleInMenu(*none.t.Find("misc.hidehud")));
    ui::Menu disabled("VI TRAINER"); none.t.BuildMenu(disabled);
    CHECK(RootRow(disabled, "Skip") < 0);
}

void TestViseBridge() {
    using namespace trainer;
    using namespace trainer::vise_bridge;
    // The actual VISE camera math runs on portable inputs.
    Vec3 pos=V(0,0,0), rot=V(0,0,0);
    CameraInput input; input.ahead=1; input.side=1;
    move_camera(pos,rot,input,1.0f,30,90);
    CHECK(std::fabs(Len(pos)-3.0f)<0.001f);  // large frames clamped; diagonal normalized
    CHECK(std::fabs(pos.x-pos.y)<0.001f);
    pos=V(0,0,0); input={}; input.ahead=1;input.fast=true;
    move_camera(pos,rot,input,0.1f,30,90);
    CHECK(std::fabs(pos.y-7.5f)<0.001f);
    input={};input.pitch=1;input.yaw=-1;
    for(int i=0;i<100;i++) move_camera(pos,rot,input,0.1f,30,180);
    CHECK(rot.x<=1.52f && rot.z>=-kPi && rot.z<=kPi);
    Fixture fx;
    g_results[H("GET_GAMEPLAY_CAM_COORD")]={PackXY(10,20),F(30)};
    g_results[H("GET_GAMEPLAY_CAM_ROT")]={PackXY(0,0),F(0)};
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};
    g_results[H("CREATE_CAMERA_WITH_PARAMS")]={12};
    g_results[H("DOES_CAM_EXIST")]={1};
    CHECK(fx.t.Set("vise.freecam",true)); CHECK(fx.t.ViseCameraActive());
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==1 && Count("CREATE_CAMERA")==0);
    CHECK(Last("RENDER_SCRIPT_CAMS") && Last("RENDER_SCRIPT_CAMS")->args.front()==1);
    input={};input.ahead=1;fx.t.SetViseCameraInput(input);fx.Frame(100);
    CHECK(Last("SET_CAM_COORD") && Last("SET_CAM_COORD")->args== (std::vector<std::uint64_t>{12,PackXY(10,23),F(30),0}));
    CHECK(Count("SET_ENTITY_COORDS")==0); // camera only, no player movement
    fx.now+=100; fx.t.Tick(true);
    CHECK(Last("SET_CAM_COORD")->args[1]==PackXY(10,23)); // menu open freezes camera motion
    fx.t.Find("vise.camfov")->f=80;fx.Frame();
    CHECK(Last("SET_CAM_FOV") && Last("SET_CAM_FOV")->args==(std::vector<std::uint64_t>{12,F(80)}));
    CHECK(fx.t.Set("vise.freecam",false));CHECK(!fx.t.ViseCameraActive());
    CHECK(Last("RENDER_SCRIPT_CAMS")->args.front()==0 && Count("DESTROY_CAM")==1 && Count("CLEAR_FOCUS")==1);
    fx.Frame(); CHECK(Count("DESTROY_CAM")==1);
    CHECK(fx.t.Set("vise.freecam",true));fx.t.settings.allowExperimental=false;fx.Frame();
    CHECK(!fx.t.ViseCameraActive() && !fx.t.Find("vise.freecam")->on && Count("DESTROY_CAM")==2);
    fx.t.settings.allowExperimental=true;
    g_bound.erase(H("SET_CAM_ROT"));fx.t.Refresh();
    CHECK(!fx.t.Set("vise.freecam",true));CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==2);
    g_bound.insert(H("SET_CAM_ROT"));fx.t.Refresh();
    CHECK(fx.t.Set("vise.freecam",true));g_results[H("PLAYER_PED_ID")]={0,0};fx.Frame();
    CHECK(!fx.t.ViseCameraActive() && Count("DESTROY_CAM")==3);
    g_results[H("PLAYER_PED_ID")]={kPed.lo,kPed.hi};fx.Frame();
    // Regression: no current script resource -> wait, then time out without any allocation.
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={0};
    int creates=Count("CREATE_CAMERA_WITH_PARAMS");
    CHECK(fx.t.Set("vise.freecam",true)); CHECK(!fx.t.ViseCameraActive());
    fx.Frame(1000); CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==creates);
    fx.Frame(5000); CHECK(!fx.t.Find("vise.freecam")->on && Count("CREATE_CAMERA_WITH_PARAMS")==creates);
    // Request while no context, then allow a context: start once, on that context only.
    CHECK(fx.t.Set("vise.freecam",true));
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};fx.Frame();
    CHECK(fx.t.ViseCameraActive() && Count("CREATE_CAMERA_WITH_PARAMS")==creates+1);
    int coord=Count("SET_CAM_COORD"), destroys=Count("DESTROY_CAM");
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={43}; fx.Frame();
    CHECK(Count("SET_CAM_COORD")==coord);
    fx.t.Set("vise.freecam",false);CHECK(!fx.t.ViseCameraActive() && Count("DESTROY_CAM")==destroys);
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};fx.Frame();
    CHECK(Count("DESTROY_CAM")==destroys+1);
    // Actual observed fault: zero result + failed status; no existence check or fallback.
    g_faults.insert(H("CREATE_CAMERA_WITH_PARAMS"));
    creates=Count("CREATE_CAMERA_WITH_PARAMS");int existsCalls=Count("DOES_CAM_EXIST");
    fx.t.Set("vise.freecam",true);
    CHECK(!fx.t.ViseCameraActive() && !fx.t.Find("vise.freecam")->on);
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==creates+1 && Count("CREATE_CAMERA")==0);
    CHECK(Count("DOES_CAM_EXIST")==existsCalls);
    g_faults.clear();fx.t.Set("vise.freecam",true);fx.Frame();
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==creates+1 && !fx.t.ViseCameraActive());
    // Spawn ownership policy: no selection means no native object edit/delete calls.
    int before=Count("SET_ENTITY_COORDS_NO_OFFSET");fx.t.Activate("vise.objxp");
    CHECK(Count("SET_ENTITY_COORDS_NO_OFFSET")==before);
    fx.t.Activate("vise.objdelete");CHECK(Count("_0x18DF83E9A16B15F6")==0);
    // Test extracted movement and rotation against the packed SDK ABI.
    Ref object{0x51,0x52};
    g_results[H("GET_ENTITY_COORDS")]={PackXY(1,2),F(3)};
    CHECK(nudge(object,1,-1,2));
    CHECK(Last("SET_ENTITY_COORDS_NO_OFFSET")->args==(std::vector<std::uint64_t>{object.lo,object.hi,PackXY(2,1),F(5),0,0,0,F(0)}));
    g_results[H("GET_ENTITY_ROTATION")]={PackXY(0,0),F(0)};
    CHECK(rotate(object,0,0,90));
    CHECK(Last("SET_ENTITY_ROTATION")->args==(std::vector<std::uint64_t>{object.lo,object.hi,PackXY(0,0),F(90*kDegToRad),2,1}));
    // Owned-object registry rejects duplicate, nonobject and mismatched model results.
    std::vector<Object> objects;
    g_results[H("DOES_ENTITY_EXIST")]={1}; g_results[H("IS_ENTITY_AN_OBJECT")]={1};
    g_results[H("GET_ENTITY_MODEL")]={0x123456789ULL};
    CHECK(remember_object(objects,object,0x123456789ULL)); CHECK(objects.size()==1);
    CHECK(!remember_object(objects,object,0x123456789ULL));
    CHECK(!remember_object(objects,Ref{0x91,0x92},0x1234ULL));
    g_results[H("IS_ENTITY_AN_OBJECT")]={0};CHECK(!owned_object_alive(objects.front()));
    g_results[H("IS_ENTITY_AN_OBJECT")]={1};CHECK(owned_object_alive(objects.front()));
    // VISE protagonist live-ped path: refuse an unavailable target and a busy switch; exact ABI when ready.
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")]={0x072B3FF4u};
    g_results[H("_0xD619914E19AA62DD")]={0xD058819Fu};
    g_results[H("VI_GET_SECONDARY_PLAYER_PED")]={0x777,0x888};
    g_results[H("DOES_ENTITY_EXIST")]={1};
    fx.t.Activate("vise.lucia");CHECK(Count("_0x0AB768C90340657C")==0);
    g_results[H("_0x317FC19343F91A7B")]={1};
    g_results[H("_0xDDDB538E4C474272")]={1};fx.t.Activate("vise.lucia");
    CHECK(Count("_0x0AB768C90340657C")==0);
    g_results[H("_0xDDDB538E4C474272")]={0};g_results[H("_0x0AB768C90340657C")]={1};
    CHECK(fx.t.Activate("vise.lucia"));CHECK(Last("_0x0AB768C90340657C") && Last("_0x0AB768C90340657C")->args==(std::vector<std::uint64_t>{0,0x777,0x888,0,0,0}));
    CHECK(Count("CLEAR_PED_TASKS_IMMEDIATELY")==0);
    // Never drown: preserve the original config flag and release when disabled.
    g_results[H("GET_PED_CONFIG_FLAG")]={1};
    CHECK(fx.t.Set("vise.neverdrown",true));
    CHECK(Last("SET_PED_CONFIG_FLAG")->args==(std::vector<std::uint64_t>{kPed.lo,kPed.hi,211,0}));
    CHECK(fx.t.Set("vise.neverdrown",false));
    CHECK(Last("SET_PED_CONFIG_FLAG")->args==(std::vector<std::uint64_t>{kPed.lo,kPed.hi,211,1}));
    // Ammo native-only portion, with exact boolean and cleanup on gate change.
    g_results[H("_0xBE0F39BFDF49C015")]={0};
    CHECK(fx.t.Set("vise.explosiveammo",true));CHECK(Last("_0xFC2FB742A0E6A6F3")->args==(std::vector<std::uint64_t>{0,1}));
    CHECK(fx.t.Set("vise.fireammo",true));CHECK(Last("_0x080FFE81EDA3499E")->args==(std::vector<std::uint64_t>{0,1}));
    fx.Frame();CHECK(Count("_0xFC2FB742A0E6A6F3")==2);
    fx.t.settings.allowExperimental=false;fx.Frame();
    CHECK(Last("_0xFC2FB742A0E6A6F3")->args.back()==0 && Last("_0x080FFE81EDA3499E")->args.back()==0);
    CHECK(!fx.t.Find("vise.fireammo")->on && !fx.t.Find("vise.explosiveammo")->on);
    CHECK(!fx.t.Remembered(*fx.t.Find("vise.freecam")) && !fx.t.Remembered(*fx.t.Find("vise.explosiveammo")));
    CHECK(fx.t.Find("player.strength") && fx.t.Find("player.fly"));
    CHECK(!fx.t.Find("vise.cruise"));
}

void TestFreecamGuardStatus() {
    using namespace trainer::vise_bridge;
    Fixture fx;
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};
    g_results[H("DOES_CAM_EXIST")]={1};
    // A zero result is not inherently a failure when the host confirms success.
    g_results[H("CREATE_CAMERA_WITH_PARAMS")]={0};
    Camera camera;
    CHECK(camera.start(60) && camera.handle==0);
    CHECK(Count("CREATE_CAMERA")==0);
    camera.stop();CHECK(!camera.active && !camera.pendingStop);
    // Invalid coordinate query must never lead to camera allocation.
    Camera queryFault;
    int creates=Count("CREATE_CAMERA_WITH_PARAMS");
    g_faults.insert(H("GET_GAMEPLAY_CAM_COORD"));
    CHECK(!queryFault.start(60) && queryFault.faulted);
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==creates);
    g_faults.clear();
    // A failed movement call cannot chain into rotation or focus operations.
    Camera moveFault;
    CHECK(moveFault.start(60));
    const int rotates=Count("SET_CAM_ROT"), focuses=Count("SET_FOCUS_POS_AND_VEL");
    g_faults.insert(H("SET_CAM_COORD"));
    CHECK(!moveFault.tick({},0.016f,30,90,60) && moveFault.faulted);
    CHECK(Count("SET_CAM_ROT")==rotates && Count("SET_FOCUS_POS_AND_VEL")==focuses);
    g_faults.clear();
    // Old or unsupported API must not allocate, even with a nonzero token.
    Camera oldHost;
    creates=Count("CREATE_CAMERA_WITH_PARAMS");
    fx.api.size=offsetof(shvi_api,native_last_call_ok);
    CHECK(!oldHost.start(60) && !oldHost.faulted);
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==creates);
    fx.api.size=sizeof(shvi_api);
    fx.api.native_last_call_ok=nullptr;
    CHECK(!oldHost.start(60) && Count("CREATE_CAMERA_WITH_PARAMS")==creates);
}

void TestDeferredResourceBridge() {
    using namespace trainer;
    Fixture fx;
    g_deferResource=true;
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};
    g_results[H("GET_GAMEPLAY_CAM_COORD")]={PackXY(10,20),F(30)};
    g_results[H("GET_GAMEPLAY_CAM_ROT")]={PackXY(0,0),F(0)};
    g_results[H("CREATE_CAMERA_WITH_PARAMS")]={12};
    g_results[H("DOES_CAM_EXIST")]={1};
    // Normal plugin tick cannot create a camera: only dispatch may do so.
    CHECK(fx.t.Set("vise.freecam",true));
    CHECK(!fx.t.ViseCameraActive() && Count("CREATE_CAMERA_WITH_PARAMS")==0 && g_resourceFn);
    fx.Frame(100);CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==0);
    CHECK(DispatchFakeResource() && fx.t.ViseCameraActive());
    CHECK(Count("CREATE_CAMERA_WITH_PARAMS")==1 && !DispatchFakeResource());
    fx.Frame(100);CHECK(g_resourceOwner==42);
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={43};
    CHECK(!DispatchFakeResource() && Count("SET_CAM_COORD")==0);
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};
    CHECK(DispatchFakeResource() && Count("SET_CAM_COORD")==1);
    // Stop queues cleanup, does not try another owner's camera.
    CHECK(fx.t.Set("vise.freecam",false));CHECK(Count("DESTROY_CAM")==0 && !fx.t.ViseCameraActive());
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={43};CHECK(!DispatchFakeResource());
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};CHECK(DispatchFakeResource() && Count("DESTROY_CAM")==1);
    // A request cancelled before dispatch never creates a camera.
    CHECK(fx.t.Set("vise.freecam",true));CHECK(fx.t.Set("vise.freecam",false));
    CHECK(!DispatchFakeResource() && Count("CREATE_CAMERA_WITH_PARAMS")==1);
    CHECK(fx.t.Set("vise.freecam",true));fx.Frame(5000);
    CHECK(!DispatchFakeResource() && !fx.t.Find("vise.freecam")->on && Count("CREATE_CAMERA_WITH_PARAMS")==1);
    // Live player changed after enqueue: resource callback must revalidate.
    CHECK(fx.t.Set("vise.freecam",true));g_results[H("PLAYER_PED_ID")]={0,0};
    CHECK(DispatchFakeResource() && Count("CREATE_CAMERA_WITH_PARAMS")==1 && !fx.t.Find("vise.freecam")->on);
    g_results[H("PLAYER_PED_ID")]={kPed.lo,kPed.hi};fx.Frame();
    // Lost owner watchdog disables movement, bounds cleanup retries.
    CHECK(fx.t.Set("vise.freecam",true));CHECK(DispatchFakeResource());
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={43};fx.Frame(5001);
    CHECK(!fx.t.ViseCameraActive() && Count("DESTROY_CAM")==1);
    fx.Frame(5001);CHECK(!g_resourceFn);
    CHECK(!fx.t.Find("vise.freecam")->on);fx.t.Set("vise.freecam",true);
    CHECK(!fx.t.Find("vise.freecam")->on && Count("CREATE_CAMERA_WITH_PARAMS")==2);
}
void TestViseNativeFailureChains() {
    using namespace trainer;
    using namespace trainer::vise_bridge;
    Fixture fx;
    Ref object{0x51,0x52};
    g_faults.insert(H("GET_ENTITY_COORDS"));
    CHECK(!nudge(object,1,2,3) && Count("SET_ENTITY_COORDS_NO_OFFSET")==0);
    g_faults.clear();g_faults.insert(H("GET_ENTITY_ROTATION"));
    CHECK(!rotate(object,1,2,3) && Count("SET_ENTITY_ROTATION")==0);
    g_faults.clear();g_faults.insert(H("_0xBE0F39BFDF49C015"));
    CHECK(fx.t.Set("vise.explosiveammo",true));
    CHECK(!fx.t.Find("vise.explosiveammo")->on && Count("_0xFC2FB742A0E6A6F3")==0);
    g_faults.clear();fx.t.Set("vise.explosiveammo",true);fx.Frame();
    CHECK(Count("_0xFC2FB742A0E6A6F3")==0 && !fx.t.Find("vise.explosiveammo")->on);
    g_results[H("DOES_ENTITY_EXIST")]={1};g_faults.insert(H("GET_PED_CONFIG_FLAG"));
    CHECK(fx.t.Set("vise.neverdrown",true));CHECK(!fx.t.Find("vise.neverdrown")->on && Count("SET_PED_CONFIG_FLAG")==0);
    g_faults.clear();fx.t.Set("vise.neverdrown",true);fx.Frame();CHECK(Count("SET_PED_CONFIG_FLAG")==0);
    // Switch uses only the deferred callback, then locks on a failed precheck.
    g_deferResource=true;g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={44};
    g_results[H("VI_GET_PLAYER_CHARACTER_HASH")]={0x072B3FF4u};
    g_results[H("_0xD619914E19AA62DD")]={0xD058819Fu};
    g_results[H("VI_GET_SECONDARY_PLAYER_PED")]={0x777,0x888};
    g_results[H("_0x317FC19343F91A7B")]={1};
    g_faults.insert(H("GET_ENTITY_COORDS"));
    CHECK(fx.t.Activate("vise.lucia") && g_resourceFn && Count("_0x0AB768C90340657C")==0);
    CHECK(DispatchFakeResource() && Count("_0x0AB768C90340657C")==0);
    g_faults.clear();fx.t.Activate("vise.lucia");CHECK(!g_resourceFn && Count("_0x0AB768C90340657C")==0);
    // Older / generic backend must not advertise resource-only features.
    fx.api.resource_tick_request=nullptr;fx.t.Refresh();
    CHECK(!fx.t.Find("vise.freecam")->available && !fx.t.Find("vise.lucia")->available);
}

void TestEditorAndFavorites() {
    Fixture fx;
    CHECK(fx.t.Find("editor.undo") && fx.t.Find("editor.load") && fx.t.Find("editor.catalog"));
    CHECK(!fx.t.Find("editor.enabled")->on && !fx.t.Find("editor.mouse")->on);
    CHECK(!fx.t.Find("editor.gizmos")->on && !fx.t.EditorControlsActive());
    CHECK(fx.t.Set("editor.enabled",true));
    CHECK(!fx.t.Remembered(*fx.t.Find("editor.enabled")));
    fx.t.Activate("editor.undo");fx.t.Activate("editor.duplicate");
    CHECK(Count("SET_ENTITY_COORDS_NO_OFFSET")==0 && Count("START_SHAPE_TEST_LOS_PROBE")==0);
    CHECK(!fx.t.ToggleFavorite("missing.feature"));CHECK(fx.t.ToggleFavorite("player.heal"));
    CHECK(fx.t.IsFavorite("player.heal"));CHECK(fx.t.ToggleFavorite("player.heal"));CHECK(!fx.t.IsFavorite("player.heal"));
    shvi::ui::Menu menu("VI TRAINER");fx.t.BuildMenu(menu);
    CHECK(RootRow(menu,"Favorites & recent")>=0);
    fx.t.HandleMenuKey(menu,0x73); // F4
    fx.t.HandleMenuKey(menu,0x72);TypeText(fx,menu,"OBJECT");
    CHECK(RowOf(menu,"Search objects / place at reticle")>=0);
}
void TestWardrobeResourceActions() {
    using namespace trainer;
    Fixture fx;g_deferResource=true;
    g_results[H("VI_CAMERA_CONTEXT_TOKEN")]={42};
    g_results[H("GET_ENTITY_MODEL")]={0x123456789abcdefULL};
    g_results[H("_0xF3C87E2F9F2FF6B1")]={7};
    g_results[H("_0xC4A66B60B1AB2291")]={1};
    g_results[H("_0xE8D8030504D180D3")]={1};
    CHECK(fx.t.Activate("wardrobe.save"));CHECK(Count("_0xF3C87E2F9F2FF6B1")==0);
    CHECK(DispatchFakeResource());CHECK(Count("_0xF3C87E2F9F2FF6B1")==1);
    const auto* copy=Last("_0xC4A66B60B1AB2291");CHECK(copy&&copy->args==(std::vector<std::uint64_t>{kPed.lo,kPed.hi,7}));
    CHECK(fx.t.Activate("wardrobe.load"));CHECK(DispatchFakeResource());
    const auto* apply=Last("_0xE8D8030504D180D3");CHECK(apply&&apply->args==(std::vector<std::uint64_t>{7,0,kPed.lo,kPed.hi,0,0,0}));
    CHECK(fx.t.Activate("wardrobe.clear"));CHECK(DispatchFakeResource());CHECK(Count("_0x8D7FC24751107432")==1);
    // A failing collection allocation never chains into copy/apply or repeats next frame.
    const int copies=Count("_0xC4A66B60B1AB2291");g_faults.insert(H("_0xF3C87E2F9F2FF6B1"));
    CHECK(fx.t.Activate("wardrobe.save"));CHECK(DispatchFakeResource());
    CHECK(Count("_0xC4A66B60B1AB2291")==copies);
    g_faults.clear();const int allocations=Count("_0xF3C87E2F9F2FF6B1");
    CHECK(fx.t.Activate("wardrobe.save"));CHECK(!DispatchFakeResource());
    CHECK(Count("_0xF3C87E2F9F2FF6B1")==allocations);
    CHECK(fx.t.Activate("wardrobe.save"));fx.Frame(5000);CHECK(!DispatchFakeResource());
}

int main() {
    TestEditorAndFavorites();
    TestWardrobeResourceActions();
    TestDeferredResourceBridge();
    TestViseNativeFailureChains();
    TestFreecamGuardStatus();
    TestViseBridge();
    TestViseCatalogIntegration();
    TestMetaTable();
    TestEveryNeedIsANamedNative();
    TestNothingBoundMeansNothingCalled();
    TestMissingNativeDisablesOnlyItsFeatures();
    TestExperimentalGate();
    TestWeaponCollectionLabelsAndHashes();
    TestLoadoutForSelectedWeapon();
    TestLargestLoadoutAndCancellation();
    TestUnchangedLoadoutIsNotReapplied();
    TestSameCountDifferentWeapons();
    TestEquipWeaponLabelsAndHashes();
    TestRestrictedWeaponControls();
    TestGodModeCellsAndReapply();
    TestHeal();
    TestNeverWanted();
    TestVehicleFeaturesNeedAVehicle();
    TestTeleportMovesTheVehicleWhenDriving();
    TestWaypoint();
    TestWaypointInVehicle();
    TestWaypointGroundTimeout();
    TestWaypointMenuSelection();
    TestWaypointLandsWithMenuOpen();
    TestWaypointFallbacks();
    TestWaypointCancellation();
    TestTimeAndWeather();
    TestWorldUsesNearbyEntitiesOnly();
    TestMenuBuilds();
    TestQuaternionNativeCells();
    TestVehicleSearch();
    TestWeaponCatalogAndSearch();
    TestWeaponGiveFlow();
    TestWeaponGiveNeverDuplicates();
    TestWeaponGiveThreadRetryAndTimeouts();
    TestWeaponGiveDroppedOnPlayerChange();
    TestWeaponGiveWithoutCore();
    TestSearchBlocksGameControls();
    TestStatusLine();
    TestJasonVehicleRegistration();
    TestPersonalVehicleStatusIsReadOnly();
    TestLuciaPersonalVehicleNeedsOptIn();
    TestSpawnAsPersonalVehicle();
    TestSetWantedAndVitals();
    TestAsyncFeaturesAreBlocked();
    TestSpawnThroughScriptWrappers();
    TestExperimentalVehicleUsesScriptAndPinOnly();
    TestSearchAllRows();
    TestSavedPlaces();
    TestStorageFiles();
    TestRememberedSettings();
    TestSkipAndHud();
    TestSuperStrength();
    TestFly();
    TestMoneyGiveCash();
    TestMoneyBank();
    TestMoneyShowArmourKeepFull();
    TestMoneyWithoutCore();
    std::printf("trainer tests: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
