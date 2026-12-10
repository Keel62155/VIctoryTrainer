// ScriptHook VI trainer: the mod-menu logic (no rendering, no D3D hook).
//
//   Trainer        a registry of features in categories (player, weapons, vehicle, teleport, time,
//                  weather, world, misc). Each feature names the natives it needs.
//   Refresh()      asks the host which of those natives are bound in the running build
//                  (ABI 1.5 native_exists) and enables only the features it can serve.
//   Tick()         once per frame from a script fiber: refreshes the player/vehicle context and
//                  re-applies the toggles that have to be held (every frame or every interval).
//   BuildMenu()    fills a shvi::ui::Menu; drawing is whatever ui::Backend the plugin picks.
//
// Natives are called through the generated NativeDB wrappers (shvi/natives_full.hpp). Every name has
// a confidence (shvi/natives_meta.inc). A feature is "experimental" when its weakest native is not at
// least corroborated by the code layout, or when the meaning of an argument is a guess; experimental
// features can be controlled in Settings.
//
// Story mode / offline only: the host's online guard still applies to every call made here.
#pragma once
#include <shvi/natives_full.hpp>
#include <shvi/shvi.hpp>
#include <shvi/ui.hpp>
#include "world_editor.hpp"

#include <algorithm>
#include <chrono>
#include <bitset>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <limits>
#include <optional>
#include <utility>
#include <string>
#include <vector>

// VISE's original catalog headers, preserved byte-for-byte; see vise/LICENSE.
#include "vise/leonida_landmarks.hpp"
#include "vise/optional_catalogs.hpp"
#include "vise/ped_catalog_data.hpp"

namespace trainer {

namespace A = shvi::nativedb::all;
using shvi::nativedb::Vec3;
using Ref = shvi_entity_ref;

// ------------------------------------------------------------------ data
struct HashName {
    std::uint32_t hash;
    const char* name;
    int uses;
};
#include "trainer_data.inc"

// Reads and writes of script objects the trainer does not own (the experimental task features). On MSVC
// they run under SEH; elsewhere there is no portable fault guard yet, so they are refused (return false)
// and those features report "unreadable" instead of risking a crash.
namespace guarded {
#if defined(_MSC_VER)
inline bool Copy(void* dst, std::uintptr_t src, std::size_t n) {
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(src), n);
        return true;
    } __except (1) {
        return false;
    }
}
inline bool Bump16(std::uintptr_t at) {
    __try {
        ++*reinterpret_cast<std::uint16_t*>(at);
        return true;
    } __except (1) {
        return false;
    }
}
#else
inline bool Copy(void*, std::uintptr_t, std::size_t) { return false; }
inline bool Bump16(std::uintptr_t) { return false; }
#endif
}  // namespace guarded

enum class Conf : std::uint8_t { Verified = 0, Corroborated = 1, Inferred = 2, Guide = 3, Conflict = 4, Denied = 5, Unknown = 6 };

struct NativeMeta {
    const char* name;
    int conf;
};
inline constexpr NativeMeta kNativeMeta[] = {
#include <shvi/natives_meta.inc>
};
// VISE native aliases matched to the shipped SHVI table by 64-bit handler ID; experimental only.
inline constexpr NativeMeta kViseExtraMeta[] = {
    {"VI_CAMERA_CONTEXT_TOKEN", 3},
    {"_0xF3C87E2F9F2FF6B1", 3},
    {"_0xC4A66B60B1AB2291", 3},
    {"_0xB50C7619AE6B8700", 3},
    {"_0xE8D8030504D180D3", 3},
    {"_0x445E49C55E96BD9E", 3},
    {"_0x8D7FC24751107432", 3},

    {"_0x080FFE81EDA3499E", 3},
    {"_0x0AB768C90340657C", 3},
    {"_0x18DF83E9A16B15F6", 3},
    {"_0x317FC19343F91A7B", 3},
    {"_0xBE0F39BFDF49C015", 3},
    {"_0xCD0642905E055F22", 3},
    {"_0xD619914E19AA62DD", 3},
    {"_0xDDDB538E4C474272", 3},
    {"_0xFC2FB742A0E6A6F3", 3},
 };

inline Conf ConfidenceOf(const char* name) {
    for (const auto& m : kViseExtraMeta) if (std::strcmp(m.name, name)==0) return Conf::Guide;
    std::size_t lo = 0, hi = sizeof(kNativeMeta) / sizeof(kNativeMeta[0]);
    while (lo < hi) {
        std::size_t mid = (lo + hi) / 2;
        int c = std::strcmp(kNativeMeta[mid].name, name);
        if (c == 0) return static_cast<Conf>(kNativeMeta[mid].conf);
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return Conf::Unknown;
}
inline const char* ConfName(Conf c) {
    switch (c) {
        case Conf::Verified: return "verified";
        case Conf::Corroborated: return "corroborated";
        case Conf::Inferred: return "inferred";
        case Conf::Guide: return "guide";
        case Conf::Conflict: return "conflict";
        case Conf::Denied: return "denied";
        default: return "unknown";
    }
}

// ------------------------------------------------------------------ helpers
inline bool Valid(const Ref& r) { return r.lo != 0 || r.hi != 0; }
inline bool Same(const Ref& a, const Ref& b) { return a.lo == b.lo && a.hi == b.hi; }
// Headings are radians in GTA VI: seen in game (3.8 for a forward vector at 219 degrees) and in the code of both natives.
inline constexpr float kRadToDeg = 57.29578f, kDegToRad = 0.017453292f;
inline Vec3 V(float x, float y, float z) { return Vec3{x, y, z, 0.0f}; }
inline Vec3 Add(const Vec3& a, const Vec3& b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
inline Vec3 Mul(const Vec3& a, float s) { return V(a.x * s, a.y * s, a.z * s); }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
inline float Len(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float Dist2(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// joaat of a lower-cased name: how the game hashes model, weapon and weather names.
inline std::uint32_t HashName32(std::string_view s) {
    std::uint32_t h = 0;
    for (char ch : s) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        h += static_cast<std::uint8_t>(ch); h += h << 10; h ^= h >> 6;
    }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
// "name" or "0xHEX" -> hash (a user list entry)
inline std::uint64_t ParseHashEntry(const std::string& e) {
    if (e.size() > 2 && e[0] == '0' && (e[1] == 'x' || e[1] == 'X')) return std::strtoull(e.c_str() + 2, nullptr, 16);
    // "name  0xKEY": a display name followed by the 64-bit key (names alone do not resolve in GTA VI)
    std::size_t k = e.rfind(" 0x");
    if (k != std::string::npos) return std::strtoull(e.c_str() + k + 3, nullptr, 16);
    return HashName32(e);
}
inline std::uint64_t PackXY(const Vec3& v) { return shvi_f2u(v.x) | (shvi_f2u(v.y) << 32); }

// GTA VI model keys are 64 bits and neither half is the name's joaat (model info +0x68 holds that) (seen in game
// 2026-11-26: the player's model is 0x6B13B6B43F959856; IS_MODEL_A_PED is 1 for it and 0 for 0x3F959856). The
// generated wrappers type models as a 32-bit Hash and drop the high half, so model natives go through these.
using ModelKey = std::uint64_t;
inline ModelKey ModelOf(const Ref& r) {
    return shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash("GET_ENTITY_MODEL"), r.lo, r.hi);
}
inline bool ModelQuery(std::string_view native, ModelKey m) {
    return (shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash(native), m) & 0xFF) != 0;
}
#include "vise/feature_bridge.hpp"
#include "vise/wardrobe_bridge.hpp"

// Creation through the script wrappers (runs 10-15): with every flag zero the wrapper returns a task and
// nothing is created; with the flags a shipped script sets, the engine allocates a pooled object and
// faults in the allocator (0x1406728F0), because the per-thread table it registers objects in (script
// heap +0x17D8) is not valid on the worker thread at tick time. Entering the engine's script scope first
// is the likely fix; that path crashed on its first try and is now only fail-safe, not working.
inline constexpr const char* kSpawnBlocked = "the ped is not created (flags zero) or the engine faults (script flags): runs 10-15";
// What unblocked it (2026-11-26): the native registers its task under a weak GC handle, so the task was reclaimed
// and the request died with it; ABI 1.7 script_object_pin holds a strong one. And the model must be the full
// 64-bit key: with the 32-bit hash the creation fails its model check and completes at once with no entity.
inline constexpr const char* kSpawnChecked = "2026-11-26: ped and object creation through the script wrappers completes with the new entity once the task is pinned (ABI 1.7) and the model is the full 64-bit key";

// VIctoryTrainer release this build belongs to (logged at start-up and with the availability dump).
inline constexpr const char* kVictoryTrainerVersion = "2.2.0-world-editor-preview1";

enum class Category { Player, Weapons, Vehicle, Spawn, Teleport, Time, Weather, World, Misc, Skip, Money, Count };
inline const char* CategoryName(Category c) {
    static const char* n[] = {"PLAYER", "WEAPONS", "VEHICLE", "SPAWN", "TELEPORT", "TIME", "WEATHER", "WORLD", "MISC", "SKIP", "MONEY"};
    return n[static_cast<int>(c)];
}
// The title the main page shows for a category.
inline const char* CategoryTitle(Category c) {
    static const char* n[] = {"Player", "Weapons", "Vehicle", "Spawn", "Teleport", "Time", "Weather", "World", "Misc", "Skip", "Money"};
    return n[static_cast<int>(c)];
}

// What a feature sees each frame.
struct Ctx {
    Ref ped{};             // player ped
    Ref veh{};             // vehicle the player uses, or zero
    bool inVehicle = false;
    bool menuOpen = false;
    std::uint32_t nowMs = 0;
    float dt = 0.0f;
    Ref Target() const { return inVehicle ? veh : ped; }  // what "teleport me" moves
};

enum class Kind { Action, Toggle, Int, Float, Choice };
enum class Hold { None, Interval, Frame };  // how a switched-on toggle is kept applied

struct Feature {
    std::string id, label;
    Category cat = Category::Misc;
    Kind kind = Kind::Action;
    Hold hold = Hold::None;
    std::vector<const char*> needs;  // every native the feature calls
    bool guess = false;              // an argument's meaning is assumed (GTA V analogy), not checked
    const char* blocked = nullptr;   // set when the feature is known not to work: never run, the label says why
    bool scriptCall = false;         // goes through a script function (ABI 1.6 script_function_call)
    const char* checked = nullptr;   // confirmed by read-back in the running game (which run, what it showed):
                                     // lifts "experimental" whatever the names' confidence
    // state
    bool on = false;
    int i = 0, imin = 0, imax = 0, istep = 1;
    float f = 0, fmin = 0, fmax = 0, fstep = 0.1f;
    std::vector<std::string> options;
    // behaviour
    std::function<void(Ctx&, Feature&)> run;   // Action: do it. Toggle: apply current `on`. Value: apply the value.
    std::function<void(Ctx&, Feature&)> tick;  // optional: every frame while on (Hold::Frame)
    // computed by Refresh()
    bool available = false, experimental = false;
    Conf weakest = Conf::Unknown;
    std::string missing;
    std::uint32_t lastApply = 0;
};

struct Settings {
    bool allowExperimental = true;  // run features whose natives are not corroborated
    int reapplyMs = 750;             // Hold::Interval period
    bool showStatus = true;
    bool pinTask = false;            // run-22 experiment, autorun step settings.pintask
    bool runBlocked = false;         // run features marked blocked anyway: for tests and for retrying them in a run, not in the menu
    bool luciaPersonal = false;      // 2.1.0: opt in to the personal-vehicle actions as Lucia (untested in game, off by default)
    bool remember = true;            // 2.1.4: switches and values are saved to shvi\trainer_settings.txt and come back next time
};

class Trainer {
public:
    using Exists = std::function<bool(const char*)>;
    using Clock = std::function<std::uint32_t()>;

    Trainer() {
        exists_ = [](const char* n) { return shvi::native_exists(std::string_view(n)); };
        canScriptCall_ = [] { return shvi::api() && SHVI_API_HAS(shvi::api(), script_function_call); };
        callScript_ = [](std::uint32_t prog, std::uint32_t off, const std::uint64_t* args, std::uint32_t argc, std::uint64_t* ret, std::uint32_t retc) {
            return shvi::script_function_call(prog, off, args, argc, ret, retc);
        };
        pinScript_ = [](std::uint64_t obj, std::uint64_t* pin) { return shvi::script_object_pin(obj, pin); };
        unpinScript_ = [](std::uint64_t pin) { return shvi::script_object_unpin(pin); };
        clock_ = [] {
            using namespace std::chrono;
            return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
        };
        Register();
    }
    // Test seams: replace how natives are probed and how time is read.
    void SetExists(Exists e) { exists_ = std::move(e); }
    void SetClock(Clock c) { clock_ = std::move(c); }
    using ScriptCall = std::function<int(std::uint32_t, std::uint32_t, const std::uint64_t*, std::uint32_t, std::uint64_t*, std::uint32_t)>;
    void SetScriptCall(std::function<bool()> can, ScriptCall call) { canScriptCall_ = std::move(can); callScript_ = std::move(call); }
    using PinFn = std::function<int(std::uint64_t, std::uint64_t*)>;
    using UnpinFn = std::function<int(std::uint64_t)>;
    void SetPin(PinFn pin, UnpinFn unpin) { pinScript_ = std::move(pin); unpinScript_ = std::move(unpin); }

    Settings settings;
    std::vector<Feature>& Features() { return features_; }
    Feature* Find(const std::string& id) {
        for (auto& f : features_)
            if (f.id == id || (id == "weapon.giveall" && f.id == "weapon.bestcollection")) return &f;
        return nullptr;
    }
    const Ctx& Context() const { return ctx_; }
    bool HasNotice() const { return !notice_.empty() && ctx_.nowMs - noticeTime_ < 5000; }
    const std::string& Status() const { return HasNotice() ? notice_ : status_; }
    void Notify(const std::string& message) {
        notice_ = message;
        noticeTime_ = ctx_.nowMs;
        Log("trainer: " + message);
    }

    // Which features can run in this build. Call once the host has bound its native table, and again
    // whenever that may have changed (cheap: one lookup per needed native).
    void Refresh() {
        haveCore_ = exists_("PLAYER_PED_ID");
        for (auto& f : features_) {
            f.missing.clear();
            f.weakest = Conf::Verified;
            for (const char* n : f.needs) {
                if (!exists_(n)) {
                    if (!f.missing.empty()) f.missing += ", ";
                    f.missing += n;
                }
                Conf c = ConfidenceOf(n);
                if (static_cast<int>(c) > static_cast<int>(f.weakest)) f.weakest = c;
            }
            if (f.scriptCall && !canScriptCall_()) {
                if (!f.missing.empty()) f.missing += ", ";
                f.missing += "script_function_call (host ABI 1.6)";
            }
            if(f.id=="vise.freecam" || f.id=="vise.jason" || f.id=="vise.lucia") {
                const auto* api=shvi::api();
                if(!api || !SHVI_API_HAS(api,resource_tick_request) || !api->resource_tick_request) {
                    if(!f.missing.empty()) f.missing+=", ";
                    f.missing+="resource_tick_request (host ABI 1.9)";
                }
            }
            f.available = f.missing.empty() && haveCore_ && f.weakest != Conf::Denied && (!f.blocked || settings.runBlocked);
            f.experimental = !f.checked && (f.guess || f.scriptCall || static_cast<int>(f.weakest) > static_cast<int>(Conf::Inferred));
        }
    }
    bool Usable(const Feature& f) const { return f.available && (!f.experimental || settings.allowExperimental); }

    // The label a menu shows: availability and confidence are visible, never silent.
    std::string Label(const Feature& f) const {
        if (f.blocked && !settings.runBlocked) return "[blocked] " + f.label;
        if (!f.available) return "[n/a] " + f.label;
        if (f.experimental) return (settings.allowExperimental ? "[exp] " : "[locked] ") + f.label;
        return f.label;
    }

    // Per frame, from a script fiber.
    void Tick(bool menuOpen = false) {
        ctx_.menuOpen = menuOpen;
        std::uint32_t now = clock_();
        ctx_.dt = lastTick_ ? (now - lastTick_) / 1000.0f : 0.0f;
        ctx_.nowMs = now;
        lastTick_ = now;
        if (!haveCore_) {
            if(viseCamera_.active || viseCameraPending_) StopViseCamera();
            if(viseSwitchTarget_) {viseSwitchTarget_=0;RequestCamera(true);}
            return;
        }
        ctx_.ped = A::PLAYER_PED_ID();
        ctx_.veh = Ref{};
        ctx_.inVehicle = false;
        if (Valid(ctx_.ped) && exists_("GET_VEHICLE_PED_IS_USING")) {
            ctx_.veh = A::GET_VEHICLE_PED_IS_USING(ctx_.ped, false);
            ctx_.inVehicle = Valid(ctx_.veh);
        }
        StepResourceWork();
        StepViseCamera();
        StepViseAmmo();
        StepViseDrown();
        StepEditor();
        if (Valid(registrationVehicle_)) StepRegistration();
        StepSpawnFollowUp();
        StepWaypoint();
        StepWeaponGrant();
        StepCollectionScan();
        if (!Valid(ctx_.ped)) return;
        // 2.1.4: remembered switches that are applied once (not held) run once the player exists.
        for (const std::string& id : std::exchange(pendingApply_, {}))
            if (Feature* f = Find(id); f && f->kind == Kind::Toggle && f->on && Usable(*f)) Activate(*f);
        StepMoney();  // 2.1.5
        for (auto& f : features_) {
            if (f.kind != Kind::Toggle || !f.on || !Usable(f)) continue;
            if (f.hold == Hold::Frame) {
                if (f.tick) f.tick(ctx_, f);
                else if (f.run) f.run(ctx_, f);
            } else if (f.hold == Hold::Interval && now - f.lastApply >= static_cast<std::uint32_t>(settings.reapplyMs)) {
                f.lastApply = now;
                if (f.run) f.run(ctx_, f);
            }
        }
        if (settings.showStatus) UpdateStatus();
        CheckSpawnWatch();
        StepRetry();
    }

    // Runs an action, or applies a toggle/value that the menu just changed.
    bool Activate(Feature& f) {
        if (!Usable(f)) {
            Log(f.blocked ? "blocked: " + f.label + " (" + f.blocked + ")"
                : f.available ? "locked (experimental natives are off): " + f.label
                              : "not available: " + f.label + " needs " + f.missing);
            if (f.kind == Kind::Toggle) f.on = false;
            return false;
        }
        if (!Valid(ctx_.ped)) return false;
        if((viseCamera_.active || viseCameraPending_) && f.id.rfind("vise.",0)!=0 && (f.cat==Category::Teleport || f.id=="player.fly" || f.id=="player.freeze" || f.id=="player.strength")) StopViseCamera();
        if(viseSwitchTarget_ && f.id.rfind("vise.",0)!=0 && (f.cat==Category::Teleport || f.cat==Category::Spawn || f.id=="player.fly" || f.id=="player.freeze")) {
            viseSwitchTarget_=0; RequestCamera(true); Notify("Pending character switch cancelled by another action");
        }
        if(f.cat==Category::Spawn&&f.id.rfind("editor.",0)!=0&&editorSpawnPose_){editorSpawnPose_.reset();editorLoad_.clear();}
        NoteRecent(f.id);
        f.lastApply = ctx_.nowMs;
        if (f.cat == Category::Teleport && f.kind == Kind::Action) Log("trainer: teleport action " + f.id);
        if (f.run) f.run(ctx_, f);
        return true;
    }
    bool Activate(const std::string& id) {
        Feature* f = Find(id);
        return f && Activate(*f);
    }
    bool Set(const std::string& id, bool on) {
        Feature* f = Find(id);
        if (!f || f->kind != Kind::Toggle) return false;
        f->on = on;
        return Activate(*f);
    }

    // Keep diagnostic/old settings compatibility but do not offer blocked or unavailable Skip/HUD actions.
    bool VisibleInMenu(const Feature& f) const {
        if (f.blocked && !settings.runBlocked) return false;
        if (f.id == "vise.scenarios" && vise_menu::kScenarioCatalog.empty()) return false;
        if (!f.available && (f.cat == Category::Skip || f.id == "misc.hidehud")) return false;
        return true;
    }

    // Menu order: each category's features under section headings (kSections), in that order; features the
    // table does not name follow at the end under "More". The pair's section is set on a group's first feature.
    struct Group { Category cat; const char* title; std::vector<const char*> ids; };
    static const std::vector<Group>& Sections() {
        using C = Category;
        static const std::vector<Group> kSections = {
            {C::Misc,"VISE Freecam",{"vise.freecam","vise.camspeed","vise.camlook","vise.camfov"}},
            {C::Spawn,"World Editor - setup",{"editor.catalog","editor.enabled","editor.gizmos","editor.snap","editor.grid","editor.range","editor.slot"}},
            {C::Spawn,"World Editor - selection and transforms",{"editor.pick","editor.addpick","editor.selectall","editor.clear","editor.xp","editor.xn","editor.yp","editor.yn","editor.zp","editor.zn","editor.pitch","editor.roll","editor.yaw","editor.freeze","editor.visible","editor.collision"}},
            {C::Spawn,"World Editor - creations",{"editor.duplicate","editor.attach","editor.detach","editor.undo","editor.redo","editor.save","editor.load","editor.cancel"}},
            {C::Misc,"Freecam input",{"editor.mouse"}},
            {C::Spawn,"VISE Object Editor",{"vise.proplift","vise.propworld","vise.objectnext","vise.objectstep","vise.objectangle","vise.objxp","vise.objxn","vise.objyp","vise.objyn","vise.objzp","vise.objzn","vise.objpitchp","vise.objpitchn","vise.objrollp","vise.objrolln","vise.objyawp","vise.objyawn","vise.objfreeze","vise.objcollision","vise.objvisible","vise.objground","vise.objdelete"}},
            {C::Player, "Health", {"player.god", "player.heal", "player.autoheal", "player.maxhealth", "player.regen", "player.vitals",
                                   "player.keepvitals", "player.vitalindex", "player.vitalvalue", "player.nodamage", "player.proofs",
                                   "player.onlyplayerdamage", "player.noragdoll", "player.suicide"}},
            {C::Player, "Wanted level", {"player.clearwanted", "player.neverwanted", "player.setwanted", "player.maxwanted",
                                         "player.wantedoff", "player.ignored", "player.policeignore"}},
            {C::Player, "Abilities", {"vise.neverdrown", "player.stamina", "player.breath", "player.ability", "player.abilitycharge", "player.abilityfull",
                                      "player.abilityreset", "player.abilityoff", "player.accuracy"}},
            {C::Player, "Movement", {"player.strength", "player.fly", "player.moverate", "player.fastrun", "player.autowalk", "player.jump",
                                     "player.launch", "player.freeze", "player.nogravity", "player.entitygravity", "player.nocollision"}},
            {C::Player, "Appearance", {"player.invisible", "player.alpha", "player.model", "player.sweat", "player.clean", "player.extinguish"}},
            {C::Player, "Story", {"player.bringsecond", "vise.jason", "vise.lucia", "player.stoptasks"}},
            {C::Player,"Outfit snapshots and companions",{"wardrobe.slot","wardrobe.save","wardrobe.load","wardrobe.clear","wardrobe.copy","companion.follow","companion.dismiss"}},
            {C::Weapons, "Ammo", {"vise.explosiveammo", "vise.fireammo", "weapon.infclip", "weapon.refill", "weapon.autorefill", "weapon.fillclip", "weapon.ammotype",
                                  "weapon.setammo", "weapon.removeammo"}},
            {C::Weapons, "Weapons", {"weapon.search", "weapon.showhidden", "weapon.collection", "weapon.equip", "weapon.give", "weapon.bestcollection",
                                     "weapon.cancelcollection", "weapon.drop", "weapon.hide", "weapon.keepdrop", "weapon.allowinputs"}},
            {C::Vehicle, "Condition", {"veh.repair", "veh.autorepair", "veh.god", "veh.clean", "veh.fixtyres", "veh.bursttyres",
                                       "veh.extinguish", "veh.explode", "veh.delete"}},
            {C::Vehicle, "Driving", {"veh.engine", "veh.boostspeed", "veh.boost", "veh.stop", "veh.power", "veh.maxspeed", "veh.steerbias",
                                     "veh.handbrake", "veh.burnout", "veh.flip", "veh.launch", "veh.nogravity", "veh.seatbelt"}},
            {C::Vehicle, "Lights and doors", {"veh.lights", "veh.fullbeam", "veh.hazards", "veh.interiorlight", "veh.alarm", "veh.locks",
                                              "veh.opendoors", "veh.closedoors", "veh.breakdoors"}},
            {C::Vehicle, "Personal vehicle", {"veh.jasonpersonal", "veh.personalstatus"}},
            {C::Spawn, "Story characters", {"spawn.character", "spawn.charspawn", "spawn.charlist", "spawn.charinfo", "spawn.charbring",
                                            "spawn.chardespawn"}},
            {C::Spawn, "Models", {"spawn.model", "spawn.distance", "spawn.vehicle", "spawn.vehiclecopy", "spawn.personal", "spawn.enter",
                                  "spawn.collectvehicles", "spawn.ped", "spawn.pedcopy",
                                  "spawn.clone", "spawn.object", "spawn.objectcopy"}},
            {C::Spawn, "Clean up", {"spawn.deletepeds", "spawn.deletevehicles"}},
            {C::Teleport, "Quick", {"teleport.tosecond", "tp.waypoint", "tp.clearwaypoint", "tp.step", "tp.forward", "tp.up", "tp.down",
                                    "tp.noclip", "tp.heading"}},
            {C::Teleport, "Saved positions", {"tp.places", "tp.slot", "tp.save", "tp.load"}},
            {C::Teleport, "Coordinates", {"tp.x", "tp.y", "tp.z", "tp.fill", "tp.go", "tp.streamed", "tp.streamedstop"}},
            {C::World, "Population", {"world.traffic", "world.holdtraffic", "world.peds", "world.holdpeds", "world.holdambient",
                                      "world.flee", "world.nocops", "world.notrains", "world.noboats"}},
            {C::World, "Nearby", {"world.radius", "world.cleararea", "world.killpeds", "world.freezepeds", "world.deletepeds",
                                  "world.deletevehicles", "world.explodevehicles", "world.repairvehicles", "world.launchvehicles",
                                  "world.stopfires"}},
            {C::World, "Physics", {"world.explosiontype", "world.explosion", "world.gravity", "world.pause"}},
            {C::Misc, "Screen and sound", {"misc.hidehud", "misc.camshake", "misc.stopshake", "misc.clearfx", "misc.tcstrength", "misc.radionext"}},
            {C::Misc, "Logging", {"misc.logpos", "misc.logmodel", "misc.character", "misc.probe", "misc.counts"}},
            {C::Skip, "Cutscenes", {"skip.cutscene", "skip.auto", "skip.playing"}},
            {C::Skip, "New game", {"skip.opening"}},
            {C::Money, "Cash on hand", {"money.amount", "money.give", "money.fill", "money.keepfull", "money.nolimit", "money.show"}},
            {C::Money, "Bank", {"money.bankstep", "money.bankadd", "money.banktake"}},
            {C::Money, "Items", {"money.armour"}},
        };
        return kSections;
    }
    // The section a feature is listed under on its page.
    static const char* SectionOf(const Feature& f) {
        for (const Group& g : Sections())
            if (g.cat == f.cat)
                for (const char* id : g.ids)
                    if (f.id == id) return g.title;
        return "More";
    }
    std::vector<std::pair<const char*, Feature*>> Ordered(Category cat) {
        std::vector<std::pair<const char*, Feature*>> out;
        std::vector<const Feature*> placed;
        bool anyGroup = false;
        for (const Group& g : Sections()) {
            if (g.cat != cat) continue;
            const char* head = g.title;
            for (const char* id : g.ids) {
                Feature* f = Find(id);
                if (!f || f->cat != cat || !VisibleInMenu(*f)) continue;
                out.emplace_back(head, f);
                placed.push_back(f);
                head = nullptr;
                anyGroup = true;
            }
        }
        const char* head = anyGroup ? "More" : nullptr;
        for (auto& f : features_) {
            if (f.cat != cat || !VisibleInMenu(f) || std::find(placed.begin(), placed.end(), &f) != placed.end()) continue;
            out.emplace_back(head, &f);
            head = nullptr;
        }
        return out;
    }

    // The badge a menu row shows for a feature that is not plain usable, and its colour.
    static constexpr shvi::ui::Color kTagExp{217, 119, 6, 235}, kTagLocked{120, 85, 20, 235}, kTagBlocked{200, 40, 50, 235},
        kTagNa{70, 70, 80, 235}, kTagCount{255, 255, 255, 34};
    std::string Tag(const Feature& f) const {
        if (f.blocked && !settings.runBlocked) return "BLOCKED";
        if (!f.available) return "N/A";
        if (f.experimental) return settings.allowExperimental ? "EXP" : "LOCKED";
        return {};
    }
    shvi::ui::Color TagColor(const Feature& f) const {
        if (f.blocked && !settings.runBlocked) return kTagBlocked;
        if (!f.available) return kTagNa;
        return settings.allowExperimental ? kTagExp : kTagLocked;
    }
    // The footer line for a feature: why it is unavailable, or what to expect.
    std::string Hint(const Feature& f) const {
        if (f.blocked && !settings.runBlocked) return std::string("Blocked: ") + f.blocked;
        if (!f.available) return f.missing.empty() ? "Not available in this build" : "Needs " + f.missing;
        if (f.experimental && !settings.allowExperimental) return "Experimental: allow it in Settings";
        if (f.id == "weapon.give" || f.id == "weapon.bestcollection")
            return "Replaces your weapons while testing loadouts";
        if (f.id == "weapon.cancelcollection") return "Keeps the currently applied loadout";
        if (f.id == "weapon.search") return "Type a weapon name or hash; Enter gives it with ammo and draws it (Z-ROX)";
        if (f.id == "weapon.showhidden") return "Also lists the few weapon items the game hides from players";
        // 2.1.4 (Z-ROX)
        if (f.id == "player.strength") return "Sprint twice as fast, Space jumps several times as high, no fall damage";
        if (f.id == "player.fly") return "On foot: W A S D fly where the camera looks, Space up, Ctrl or C down, Shift faster";
        if (f.id == "tp.places") return "Save where you stand under a name; go there, rename or delete. Kept between sessions";
        if (f.id == "misc.hidehud") return "Takes the game's HUD and minimap off the screen until switched off";
        if (f.id == "skip.cutscene") return "Skips the cutscene playing, as holding the skip button does";
        if (f.id == "skip.auto") return "Skips each cutscene as soon as the game allows skipping it";
        if (f.id == "skip.playing") return "Says how many cutscenes the game is playing";
        if (f.id == "skip.opening") return "The game's own switch: a new game's opening scenes play at 100 times speed";
        if (f.id == "money.amount") return "What Give cash adds (the game's $20,000 limit applies unless No wallet limit is on)";
        if (f.id == "money.give") return "Adds the amount above to cash on hand, and says what really arrived";
        if (f.id == "money.fill") return "Up to the game's $20,000 limit, or $1,000,000 more with No wallet limit on";
        if (f.id == "money.keepfull") return "Tops cash on hand back up to $20,000 whenever it is below";
        if (f.id == "money.nolimit") return "Cash on hand can go past $20,000 (up to $99,999,999). Game data, not your save; off puts $20,000 back";
        if (f.id == "money.show") return "Cash on hand and the bank balance, as the game counts them";
        if (f.id == "money.bankstep") return "What Add to the bank and Take from the bank change the balance by";
        if (f.id == "money.bankadd") return "Changes the bank balance the game itself counts (Jason and Lucia only)";
        if (f.id == "money.banktake") return "Takes the amount above from the bank (never below $0)";
        if (f.id == "money.armour") return "One body armour into the inventory; put it on from there. Needs the bag you get in the story";
        if (f.experimental) return std::string("Experimental: ") + (f.guess ? "an argument is assumed" : "native names are unconfirmed");
        if (f.id == "veh.jasonpersonal" || f.id == "spawn.personal")
            return "Replacing the personal vehicle can remove the previous car from the garage. Wait for confirmation, then save.";
        if (f.id == "veh.personalstatus") return "Read only: compares this vehicle with the game's registered personal vehicle";
        return {};
    }

    // One page per category plus settings. Call after Refresh(); call again to rebuild labels.
    void BuildMenu(shvi::ui::Menu& menu) {
        using shvi::ui::Page;
        static const char* const kHints[] = {"Health, wanted level, abilities, movement, fly",
                                             "Search and give weapons, ammo, collections",
                                             "The vehicle you are in: repair, handling, lights, doors",
                                             "Story characters, models, nearby entities",
                                             "Waypoint, saved places, coordinates, no-clip",
                                             "Clock, presets, game speed",
                                             "Weather type, rain and wind",
                                             "Traffic, pedestrians, nearby actions, gravity",
                                             "Hide HUD, camera, screen effects, radio, logging",
                                             "Skip cutscenes, fast-forward the opening scenes",
                                             "Give cash, bank balance, wallet limit, body armour"};
        static_assert(std::size(kHints) == static_cast<std::size_t>(Category::Count), "one hint per category");
        Page* pages[static_cast<int>(Category::Count)] = {};
        for (int c = 0; c < static_cast<int>(Category::Count); ++c) pages[c] = &menu.AddPage(CategoryName(static_cast<Category>(c)));
        Page& set = menu.AddPage("SETTINGS");
        editorCatalogPage_=&menu.AddPage("OBJECT CATALOG");
        BuildEditorCatalog(menu);
        vehicleSearchPage_ = &menu.AddPage("VEHICLE SEARCH");
        BuildVehicleSearch(menu);
        weaponSearchPage_ = &menu.AddPage("WEAPON SEARCH");
        BuildWeaponSearch(menu);
        scenarioPage_ = &menu.AddPage("SCENARIOS & EMOTES");
        locationPage_ = &menu.AddPage("LEONIDA LOCATIONS");
        pedPage_ = &menu.AddPage("NPC MODEL CATALOG");
        placesPage_ = &menu.AddPage("SAVED PLACES");  // 2.1.4
        namePage_ = &menu.AddPage("NAME THE PLACE");
        searchAllPage_ = &menu.AddPage("SEARCH ALL");
        favoritesPage_=&menu.AddPage("FAVORITES & RECENT");BuildFavorites(menu);
        BuildPlaces(menu);
        BuildNamePage(menu);
        BuildViseCatalog(Typing::Scenario, menu);
        BuildViseCatalog(Typing::Location, menu);
        BuildViseCatalog(Typing::Ped, menu);
        for (int c = 0; c < static_cast<int>(Category::Count); ++c) {
            int total = 0, usable = 0;
            for (auto& f : features_)
                if (static_cast<int>(f.cat) == c && VisibleInMenu(f)) { ++total; usable += Usable(f) ? 1 : 0; }
            if (!total) continue;
            char count[32];
            std::snprintf(count, sizeof(count), "%d/%d", usable, total);
            menu.Root().Submenu(CategoryTitle(static_cast<Category>(c)), *pages[c]).Tag(count, kTagCount).Hint(kHints[c]);
        }
        menu.Root().Submenu("Favorites & recent",*favoritesPage_).Hint("F7 on a feature to add or remove a favorite");
        menu.Root().Submenu("Settings", set).Hint("Experimental features, remembered switches, status line");
        menu.Root().Submenu("Search all rows", *searchAllPage_).Hint("Type to find any row of any page. F3 or / opens it from any page");
        searchRootRow_ = static_cast<int>(menu.Root().Items().size()) - 1;
        for (int c = 0; c < static_cast<int>(Category::Count); ++c)
        for (const auto& entry : Ordered(static_cast<Category>(c))) {
            Page& p = *pages[c];
            if (entry.first) p.Section(entry.first);
            if (entry.second->id == "spawn.model") p.Submenu("Search vehicles", *vehicleSearchPage_).Hint("Type a model name or hex ID");
            AddFeatureRow(p, *entry.second, menu, false);
        }
        for (const SettingRow& r : SettingRows()) AddSettingRow(set, r, false);
        set.Button("Log feature availability", [this] { LogAvailability(); })
            .Hint("Writes every feature's state to shvi.log");
        // 2.1.4: Z-ROX's notice asks every port to credit "KLVS and Z-ROX" in its credits text.
        set.Section("Credits");
        set.Button("Z-ROX features: KLVS and Z-ROX", [this] {
               Notify("Waypoint teleport, weapon giving, money, Skip, Hide HUD, Super strength, Fly, saved places, search: KLVS and Z-ROX");
           })
            .Hint("Ported from Z-ROX by KLVS and the Z-ROX contributors (GPL-3.0-or-later). See NOTICE.md");
        set.Button("VISE catalog and scenario features: letilav0 and contributors", [this] {
            Notify("VISE, Kerosene contributors and shyncf-source: see NOTICE.md");
        }).Hint("MIT VISE code; upstream catalog attribution in NOTICE.md");
        BuildSearchAll(menu);
    }

    // A feature's row. `found`: a row of the search page, tagged with the page it belongs to.
    void AddFeatureRow(shvi::ui::Page& p, Feature& f, shvi::ui::Menu& menu, bool found) {
        Feature* fp = &f;
        if (f.id == "editor.catalog") {
            p.Submenu(f.label,*editorCatalogPage_);
        } else if (f.id == "weapon.search") {
            p.Submenu(f.label, *weaponSearchPage_);  // 2.1.3: the weapon search page
        } else if (f.id == "tp.places") {
            p.Submenu(f.label, *placesPage_);  // 2.1.4: the saved places page
        } else if (f.id == "vise.scenarios") {
            p.Submenu(f.label, *scenarioPage_);
        } else if (f.id == "vise.locations") {
            p.Submenu(f.label, *locationPage_);
        } else if (f.id == "vise.peds") {
            p.Submenu(f.label, *pedPage_);
        } else switch (f.kind) {
            case Kind::Action:
                p.Button(f.label, [this, fp, &menu] {
                    if (Activate(*fp) && fp->id == "tp.waypoint" && waypoint_) {
                        menu.SetOpen(false);
                        Log("trainer: waypoint selected; closed the trainer menu");
                    }
                });
                break;
            case Kind::Toggle: p.Toggle(f.label, &f.on, [this, fp] { Activate(*fp); }); break;
            case Kind::Int: p.Int(f.label, &f.i, f.imin, f.imax, f.istep, [this, fp] { Activate(*fp); }); break;
            case Kind::Float: p.Float(f.label, &f.f, f.fmin, f.fmax, f.fstep, 2, [this, fp] { Activate(*fp); }); break;
            case Kind::Choice: p.Choice(f.label, &f.i, f.options, [this, fp] { Activate(*fp); }); break;
        }
        const std::string tag = Tag(f);
        if (!tag.empty()) p.Tag(tag, TagColor(f));
        else if (found) p.Tag(CategoryTitle(f.cat), kTagCount);
        std::string hint = Hint(f);
        if (found) hint = std::string(CategoryTitle(f.cat)) + " / " + SectionOf(f) + (hint.empty() ? "" : ":  " + hint);
        p.Hint(hint).Dim(!Usable(f));
    }

    // The Settings page's rows (also found by the search page).
    struct SettingRow {
        const char* label;
        const char* hint;
        bool* flag;
        int* value;
        int mn, mx, step;
    };
    std::vector<SettingRow> SettingRows() {
        return {{"Allow experimental features", "Runs features whose natives or arguments are not confirmed yet", &settings.allowExperimental, nullptr, 0, 0, 0},
                {"Remember switches and values", "Kept in shvi\\trainer_settings.txt and switched on again at the next start", &settings.remember, nullptr, 0, 0, 0},
                {"Lucia personal vehicle (untested)", "Lets the personal-vehicle actions run as Lucia. Back up your save first", &settings.luciaPersonal, nullptr, 0, 0, 0},
                {"Re-apply interval (ms)", "How often held toggles are applied again", nullptr, &settings.reapplyMs, 100, 5000, 50},
                {"Status line", "Position, heading and speed at the top left", &settings.showStatus, nullptr, 0, 0, 0}};
    }
    void AddSettingRow(shvi::ui::Page& p, const SettingRow& r, bool found) {
        if (r.flag) p.Toggle(r.label, r.flag);
        else p.Int(r.label, r.value, r.mn, r.mx, r.step);
        if (found) p.Tag("Settings", kTagCount);
        p.Hint(found ? std::string("Settings:  ") + r.hint : std::string(r.hint));
    }

    // Pages that take typed text: the plugin keeps game controls off while one is open.
    enum class Typing { None, Vehicle, Weapon, All, Name, Scenario, Location, Ped, Object };
    Typing TypingPage(const shvi::ui::Menu& menu) const {
        if (!menu.IsOpen()) return Typing::None;
        const shvi::ui::Page* p = &menu.Current();
        if (editorCatalogPage_ && p==editorCatalogPage_) return Typing::Object;
        if (p == vehicleSearchPage_) return Typing::Vehicle;
        if (weaponSearchPage_ && p == weaponSearchPage_) return Typing::Weapon;
        if (searchAllPage_ && p == searchAllPage_) return Typing::All;
        if (namePage_ && p == namePage_) return Typing::Name;
        if (scenarioPage_ && p == scenarioPage_) return Typing::Scenario;
        if (locationPage_ && p == locationPage_) return Typing::Location;
        if (pedPage_ && p == pedPage_) return Typing::Ped;
        return Typing::None;
    }
    bool IsVehicleSearchOpen(const shvi::ui::Menu& menu) const { return TypingPage(menu) == Typing::Vehicle; }
    bool IsWeaponSearchOpen(const shvi::ui::Menu& menu) const { return TypingPage(menu) == Typing::Weapon; }
    bool IsSearchAllOpen(const shvi::ui::Menu& menu) const { return TypingPage(menu) == Typing::All; }
    bool IsNameEntryOpen(const shvi::ui::Menu& menu) const { return TypingPage(menu) == Typing::Name; }
    bool IsSearchOpen(const shvi::ui::Menu& menu) const { return TypingPage(menu) != Typing::None; }

    // 2.1.4: F3 or / opens the search page from any page (Z-ROX searches the whole menu from its first page).
    static constexpr std::uint32_t kKeyF3 = 0x72, kKeySlash = 0xBF, kKeyEsc = 0x1B;
    static bool IsSearchKey(std::uint32_t key) { return key == kKeyF3 || key == kKeySlash; }
    void OpenSearchAll(shvi::ui::Menu& menu) {
        if (!searchAllPage_ || searchRootRow_ < 0) return;
        allQuery_.clear();
        BuildSearchAll(menu);
        menu.RestorePath({searchRootRow_, 0});
        menu.ResetCursor();
    }

    shvi::ui::Action HandleMenuKey(shvi::ui::Menu& menu, std::uint32_t key) {
        namespace ui = shvi::ui;
        const Typing before = TypingPage(menu);
        if(menu.IsOpen()&&key==0x76) {
            const auto& rows=menu.Current().Items();const auto cursor=menu.Cursor();
            if(cursor>=0&&cursor<static_cast<int>(rows.size()))for(const auto& f:features_)if(rows[static_cast<std::size_t>(cursor)].label==f.label){ToggleFavorite(f.id);Notify(IsFavorite(f.id)?"Added to favorites":"Removed from favorites");break;}
            BuildFavorites(menu);menu.RestorePath(menu.Path());return ui::Action::None;
        }
        const ui::Page* pageBefore = menu.IsOpen() ? &menu.Current() : nullptr;
        const int cursorBefore = menu.IsOpen() ? menu.Cursor() : -1;
        if (menu.IsOpen() && IsSearchKey(key) && before == Typing::None) {
            OpenSearchAll(menu);
            return ui::Action::None;
        }
        if (before != Typing::None) {
            std::string& query = QueryOf(before);
            if (key == ui::vk::Back && !query.empty()) {
                query.pop_back();
                RebuildTyping(before, menu);
                return ui::Action::None;
            }
            if (IsVehicleQueryKey(key)) {
                if (query.size() < 32) {
                    query.push_back(static_cast<char>(key));
                    RebuildTyping(before, menu);
                }
                return ui::Action::None;
            }
            if (IsSearchKey(key)) return ui::Action::None;
        }

        static const ui::KeyMap keys;
        const auto action = before != Typing::None && key == kKeyEsc ? ui::Action::Back : keys.Map(key);
        menu.Handle(action);
        const Typing after = TypingPage(menu);
        if(favoritesPage_&&menu.IsOpen()&& &menu.Current()==favoritesPage_)BuildFavorites(menu);
        if (after != before) {  // entering a typing page
            switch (after) {
            case Typing::Object: BuildEditorCatalog(menu); break;
            case Typing::Vehicle: BuildVehicleSearch(menu); break;
            case Typing::Weapon: LoadWeaponCatalog(); BuildWeaponSearch(menu); break;  // read the game's catalog again
            case Typing::All: allQuery_.clear(); BuildSearchAll(menu); break;
            case Typing::Name: StartNaming(pageBefore == placesPage_ ? cursorBefore : -1); BuildNamePage(menu); break;
            case Typing::Scenario: case Typing::Location: case Typing::Ped:
                QueryOf(after).clear(); BuildViseCatalog(after, menu); break;
            case Typing::None: break;
            }
            if (after != Typing::None) menu.ResetCursor();
        }
        if (menu.IsOpen() && placesPage_ && &menu.Current() == placesPage_ && pageBefore != placesPage_) placesDirty_ = true;
        if (placesDirty_) {  // rebuilt here, never from inside one of the page's own rows
            placesDirty_ = false;
            BuildPlaces(menu);
            if (menu.IsOpen()) menu.RestorePath(menu.Path());
        }
        return action;
    }

    static bool IsVehicleQueryKey(std::uint32_t key) {
        return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || key == ' ';
    }

    void LogAvailability() {
        int n = 0, ok = 0, exp = 0;
        for (auto& f : features_) {
            ++n;
            ok += f.available ? 1 : 0;
            exp += (f.available && f.experimental) ? 1 : 0;
            char line[512];
            std::snprintf(line, sizeof(line), "trainer: %-28s %s%s%s%s", f.id.c_str(), f.available ? "ok" : "n/a",
                          f.experimental ? " experimental" : "", f.available ? " weakest=" : " missing=",
                          f.available ? ConfName(f.weakest) : f.missing.c_str());
            Log(line);
        }
        char sum[128];
        std::snprintf(sum, sizeof(sum), "trainer: VIctoryTrainer %s, %d features, %d available, %d of them experimental",
                      kVictoryTrainerVersion, n, ok, exp);
        Log(sum);
    }

    static void Log(const std::string& s) {
        if (shvi::api() && shvi::api()->log) shvi::api()->log(s.c_str());
    }

private:
    // ---------------------------------------------------------------- registration
    Feature& Make(Category cat, Kind kind, const char* id, const char* label, std::vector<const char*> needs) {
        Feature f;
        f.cat = cat;
        f.kind = kind;
        f.id = id;
        f.label = label;
        f.needs = std::move(needs);
        features_.push_back(std::move(f));
        return features_.back();
    }
    Feature& Action(Category c, const char* id, const char* label, std::vector<const char*> needs,
                    std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Action, id, label, std::move(needs));
        f.run = std::move(run);
        return f;
    }
    Feature& Toggle(Category c, const char* id, const char* label, std::vector<const char*> needs, Hold hold,
                    std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Toggle, id, label, std::move(needs));
        f.hold = hold;
        f.run = std::move(run);
        return f;
    }
    Feature& Int(Category c, const char* id, const char* label, std::vector<const char*> needs, int v, int mn, int mx,
                 int step, std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Int, id, label, std::move(needs));
        f.i = v; f.imin = mn; f.imax = mx; f.istep = step;
        f.run = std::move(run);
        return f;
    }
    Feature& Float(Category c, const char* id, const char* label, std::vector<const char*> needs, float v, float mn,
                   float mx, float step, std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Float, id, label, std::move(needs));
        f.f = v; f.fmin = mn; f.fmax = mx; f.fstep = step;
        f.run = std::move(run);
        return f;
    }
    template <std::size_t N>
    Feature& Choice(Category c, const char* id, const char* label, std::vector<const char*> needs, const HashName (&tbl)[N],
                    std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Choice, id, label, std::move(needs));
        for (const auto& h : tbl)
            if (h.hash) f.options.emplace_back(h.name);
        if (f.options.empty()) f.options.emplace_back("(none)");
        f.run = std::move(run);
        return f;
    }
    Feature& ChoiceList(Category c, const char* id, const char* label, std::vector<const char*> needs,
                        std::vector<std::string> options, std::function<void(Ctx&, Feature&)> run) {
        Feature& f = Make(c, Kind::Choice, id, label, std::move(needs));
        f.options = std::move(options);
        f.run = std::move(run);
        return f;
    }
    template <std::size_t N>
    static std::uint32_t HashAt(const HashName (&tbl)[N], int index) {
        int k = 0;
        for (const auto& h : tbl)
            if (h.hash && k++ == index) return h.hash;
        return 0;
    }

    // Entities of one kind around the player, nearest first.
    static std::vector<Ref> Nearby(const Ctx& c, std::uint32_t kind, float radius, bool skipOwn) {
        std::vector<Ref> buf(512);
        int n = shvi::world_get_all(kind, buf.data(), static_cast<int>(buf.size()));
        if (n < 0) n = 0;
        buf.resize(static_cast<std::size_t>(std::min<int>(n, static_cast<int>(buf.size()))));
        Vec3 me = A::GET_ENTITY_COORDS(c.ped, true);
        std::vector<std::pair<float, Ref>> out;
        for (const Ref& r : buf) {
            if (!Valid(r) || (skipOwn && (Same(r, c.ped) || Same(r, c.veh)))) continue;
            float d = Dist2(A::GET_ENTITY_COORDS(r, false), me);
            if (d <= radius * radius) out.emplace_back(d, r);
        }
        std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<Ref> refs;
        for (auto& p : out) refs.push_back(p.second);
        return refs;
    }

    static void MoveTo(const Ctx& c, const Vec3& p) {
        // SET_ENTITY_COORDS(entity, pos, 4 flags, float): layout verified; the script-typical call passes
        // the flags false and -1.0f.
        A::SET_ENTITY_COORDS(c.Target(), p, false, false, false, false, -1.0f);
    }

    static constexpr float kLocalDistance = 100.0f;

    static bool FinitePosition(const Vec3& p) {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
    }

    // 2.1.2: Z-ROX's waypoint teleport (crates/zrox/src/game.rs: teleport_to_waypoint, finish_teleport),
    // ported onto ScriptHook VI. The player (or the vehicle they drive) goes at once to 10 m above the
    // height-map terrain under the marker, so the game streams the destination around them. Every tick
    // after that the trainer asks for collision there and probes down from 50 m above that height; as
    // soon as the probe hits loaded ground the target is put 1 m above it. After 5 s without ground the
    // target stays where it is, as in Z-ROX.
    //   Z-ROX engine::waypoint()       -> VI_GET_WAYPOINT (same WaypointMgr read, in shvi_core)
    //   Z-ROX engine::terrain_height() -> VI_GET_TERRAIN_HEIGHT (same height-map function, in shvi_core)
    //   Z-ROX engine::ground_z()       -> GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD (its handler calls the same probe)
    //   Z-ROX request_collision_at()   -> REQUEST_COLLISION_AT_COORD
    struct WaypointLanding {
        Ref player;
        Ref target;  // what moves: the player's vehicle when driving, else the player
        float x = 0.0f, y = 0.0f;
        float high = 0.0f;  // the height the target waits at
        std::uint32_t since = 0;
    };

    static constexpr std::uint32_t kWaypointWaitMs = 5000;    // Z-ROX TELEPORT_WAIT_MS
    static constexpr float kWaypointAboveTerrain = 10.0f;     // Z-ROX: terrain height + 10
    static constexpr float kWaypointNoTerrain = 1000.0f;      // Z-ROX: when the height map has nothing
    static constexpr float kWaypointProbeAbove = 50.0f;       // Z-ROX: probe from high + 50
    static constexpr float kWaypointLandAbove = 1.0f;         // Z-ROX: ground + 1

    void EndWaypoint(const char* message) {
        if (!waypoint_) return;
        waypoint_.reset();
        Log(message);
    }

    // The map marker's x/y: Z-ROX's WaypointMgr read when shvi_core has it, else the script natives.
    std::optional<std::pair<float, float>> WaypointXY() const {
        if (exists_("VI_GET_WAYPOINT")) {
            float x = std::numeric_limits<float>::quiet_NaN(), y = x;
            if (!shvi::invoke<bool>(shvi::sdk::EngineHash("VI_GET_WAYPOINT"), shvi_p2u(&x), shvi_p2u(&y))
                || !std::isfinite(x) || !std::isfinite(y))
                return std::nullopt;
            return std::make_pair(x, y);
        }
        if (!exists_("IS_WAYPOINT_ACTIVE") || !exists_("_GET_WAYPOINT_COORDS") || !A::IS_WAYPOINT_ACTIVE())
            return std::nullopt;
        const Vec3 m = A::_GET_WAYPOINT_COORDS();
        if (!std::isfinite(m.x) || !std::isfinite(m.y) || (m.x == 0.0f && m.y == 0.0f)) return std::nullopt;
        return std::make_pair(m.x, m.y);
    }

    // Z-ROX: terrain_height(x, y).map_or(1000.0, |h| h + 10.0).
    float WaypointWaitHeight(float x, float y) const {
        float h = 0.0f;
        if (exists_("VI_GET_TERRAIN_HEIGHT"))
            h = shvi::invoke<float>(shvi::sdk::EngineHash("VI_GET_TERRAIN_HEIGHT"), x, y);
        else if (exists_("GET_APPROX_HEIGHT_FOR_POINT"))
            h = A::GET_APPROX_HEIGHT_FOR_POINT(x, y);
        return h != 0.0f && std::isfinite(h) ? h + kWaypointAboveTerrain : kWaypointNoTerrain;
    }

    // Z-ROX ground_z(from): a downward probe against loaded collision.
    static std::optional<float> GroundBelow(float x, float y, float from) {
        float z = std::numeric_limits<float>::quiet_NaN();
        Vec3 normal[2] = {};  // the handler writes a 16-byte vector; room to spare
        if (!A::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(V(x, y, from), shvi_p2u(&z), shvi_p2u(&normal[0]))) return std::nullopt;
        if (!std::isfinite(z)) return std::nullopt;
        return z;
    }

    void QueueWaypoint(const Ctx& c) {
        if (exists_("IS_PLAYER_TELEPORT_ACTIVE") && A::IS_PLAYER_TELEPORT_ACTIVE()) {
            Log("trainer: wait for the active teleport to finish");
            return;
        }
        const auto xy = WaypointXY();
        if (!xy) {
            Log("trainer: no waypoint set");
            return;
        }
        WaypointLanding w;
        w.player = c.ped;
        w.target = c.Target();
        w.x = xy->first;
        w.y = xy->second;
        w.high = WaypointWaitHeight(w.x, w.y);
        w.since = c.nowMs;
        MoveTo(c, V(w.x, w.y, w.high));
        waypoint_ = w;  // a new request replaces a waiting one, as in Z-ROX
        char line[160];
        std::snprintf(line, sizeof(line), "trainer: teleport to the waypoint at (%.1f, %.1f)%s, waiting at height %.1f", w.x,
                      w.y, c.inVehicle ? " with your vehicle" : "", w.high);
        Log(line);
    }

    // Z-ROX finish_teleport, run every tick (the menu being open does not stop it).
    void StepWaypoint() {
        if (!waypoint_) return;
        const WaypointLanding w = *waypoint_;
        if (!Same(w.player, ctx_.ped) || !Same(w.target, ctx_.Target())) {
            EndWaypoint("trainer: waypoint teleport dropped after a player or vehicle change");
            return;
        }
        A::REQUEST_COLLISION_AT_COORD(V(w.x, w.y, w.high));
        char line[160];
        if (const auto z = GroundBelow(w.x, w.y, w.high + kWaypointProbeAbove)) {
            MoveTo(ctx_, V(w.x, w.y, *z + kWaypointLandAbove));
            std::snprintf(line, sizeof(line), "trainer: waypoint teleport on the ground at (%.1f, %.1f, %.1f)", w.x, w.y,
                          *z + kWaypointLandAbove);
            EndWaypoint(line);
        } else if (ctx_.nowMs - w.since > kWaypointWaitMs) {
            std::snprintf(line, sizeof(line), "trainer: the ground didn't load in time; staying at height %.1f", w.high);
            EndWaypoint(line);
        }
    }

    void StreamTeleport(const Ctx& c, const Vec3& p, std::optional<float> heading = std::nullopt) {
        if (!FinitePosition(p) || (heading && !std::isfinite(*heading))) {
            Log("trainer: teleport refused: invalid destination");
            return;
        }
        if (c.inVehicle) {
            Log("trainer: exit your vehicle before teleporting to an unloaded area");
            return;
        }
        if (!exists_("START_PLAYER_TELEPORT") || !exists_("IS_PLAYER_TELEPORT_ACTIVE")
            || !exists_("GET_PLAYER_INDEX") || !exists_("GET_ENTITY_HEADING")) {
            Log("trainer: streamed teleport is unavailable on this build");
            return;
        }
        if (A::IS_PLAYER_TELEPORT_ACTIVE()) {
            Log("trainer: wait for the active teleport to finish");
            return;
        }
        const float angle = heading ? *heading : A::GET_ENTITY_HEADING(c.ped);
        if (!std::isfinite(angle)) {
            Log("trainer: teleport refused: invalid heading");
            return;
        }
        A::START_PLAYER_TELEPORT(A::GET_PLAYER_INDEX(), p, angle, false, false, false, false, false, false);
    }

    void TeleportTo(const Ctx& c, const Vec3& p, std::optional<float> heading = std::nullopt) {
        const Vec3 at = A::GET_ENTITY_COORDS(c.Target(), true);
        if (!FinitePosition(p) || !FinitePosition(at) || (heading && !std::isfinite(*heading))) {
            Log("trainer: teleport refused: invalid coordinates");
            return;
        }
        const auto dx = p.x - at.x, dy = p.y - at.y, dz = p.z - at.z;
        if (dx * dx + dy * dy + dz * dz > kLocalDistance * kLocalDistance) {
            StreamTeleport(c, p, heading);
            return;
        }
        if (exists_("IS_PLAYER_TELEPORT_ACTIVE") && A::IS_PLAYER_TELEPORT_ACTIVE()) {
            Log("trainer: wait for the active teleport to finish");
            return;
        }
        MoveTo(c, p);
        if (heading) A::SET_ENTITY_HEADING(c.Target(), *heading);
    }

    static constexpr int kVitals = 6;  // the engine accepts index 0..5
    static void RestoreVitals(const Ref& ped) {
        for (int i = 0; i < kVitals; ++i) {
            float mx = A::VI_GET_PED_VITAL_MAX(ped, i);
            if (mx > 0.0f) A::VI_SET_PED_VITAL(ped, mx, i);
        }
    }
    Vec3 Ahead(const Ctx& c) {
        return Add(A::GET_ENTITY_COORDS(c.ped, true), Mul(A::GET_ENTITY_FORWARD_VECTOR(c.ped), Find("spawn.distance")->f));
    }
    ModelKey SelectedModel() {
        Feature* m = Find("spawn.model");
        if (models_.empty() || m->i < 0 || m->i >= static_cast<int>(models_.size())) return 0;
        return models_[static_cast<std::size_t>(m->i)];
    }
    // The 12-cell block exactly as the game's own initializer (native.func_00D151) and its caller leave it:
    // model +0x00, -1 +0x1C, position +0x20, heading +0x30, byte +0x3A = 1, byte +0x45 = 1, -1.0f +0x54.
    // True when a creation request is under way (sent, or queued for a retry on a later tick).
    bool SpawnVehicle(const Ctx& c, ModelKey model, bool retrying = false) {
        if (!model) { Log("trainer: no vehicle model selected"); return false; }
        if (watch_.active && !retrying) {
            Log("trainer: wait for the active spawn request to finish");
            return false;
        }
        Vec3 p = Ahead(c);
        std::uint64_t b[12] = {};
        b[0] = model;
        b[3] = 0xFFFFFFFFull << 32;
        b[4] = PackXY(p);
        b[5] = shvi_f2u(p.z);
        b[6] = shvi_f2u(A::GET_ENTITY_HEADING(c.ped));
        b[7] = 1ull << 16;
        b[8] = 1ull << 40;
        b[10] = static_cast<std::uint64_t>(shvi_f2u(-1.0f)) << 32;
        const char* experiment = std::getenv("SHVI_EXPERIMENTAL_VEHICLE");
        if (!experiment || std::strcmp(experiment, "1") || !shvi::api() ||
            !SHVI_API_HAS(shvi::api(), script_object_pin) || !SHVI_API_HAS(shvi::api(), script_object_unpin) ||
            !shvi::api()->script_object_pin || !shvi::api()->script_object_unpin) {
            Log("trainer: vehicle experiment requires opt-in and task pin support");
            retry_.active = false;
            return false;
        }
        std::uint64_t args[13] = {};
        std::copy(std::begin(b), std::end(b), args);
        StartSpawnWatch(SHVI_ENTITY_VEHICLE, model, p);
        std::uint64_t task = 0;
        const int rc = callScript_(0x48391B87u, 0xFFFFFF01u, args, 13, &task, 1);
        LogScriptCall("experimental vehicle creation", model, rc, task);
        watch_.task = rc == SHVI_OK ? task : 0;
        // 2.1.0: a request refused at once (no owning script on the borrowed thread) is retried on later
        // ticks, the same way as peds and objects; only a pin failure still ends the attempt.
        if (FailedAtOnce(watch_.task)) { ScheduleRetry(false, model, true); return retry_.active; }
        retry_.active = false;
        if (!watch_.task) { EndWatch(); return false; }
        PinWatchedTask();
        if (!watch_.pin) {
            Log("trainer: vehicle task could not be pinned; no further attempt will be made");
            EndWatch();
            return false;
        }
        return true;
    }
    // ---------------------------------------------------------------- spawn follow-up (2.1.0)
    // After a vehicle request: find the new vehicle, seat the player in it, then (personal) register it
    // through BeginRegistration, the same path as "Make current vehicle my personal vehicle".
    struct SpawnFollowUp {
        bool active = false, personal = false, seated = false;
        ModelKey model = 0;
        Ref before{}, vehicle{};
        std::uint32_t until = 0, seatedAt = 0;
    };
    SpawnFollowUp follow_;
    void StartFollowUp(ModelKey model, bool personal) {
        follow_ = SpawnFollowUp{true, personal, false, model, lastSpawned_, Ref{}, ctx_.nowMs + 95000, 0};
        if (personal) Notify("Spawning; you will be seated and the vehicle registered when it appears.");
    }
    void MaybeEnter(ModelKey model) {
        Feature* f = Find("spawn.enter");
        if (f && f->on && Usable(*f) && !follow_.active) StartFollowUp(model, false);
    }
    void StepSpawnFollowUp() {
        if (!follow_.active || !Valid(ctx_.ped) || Valid(registrationVehicle_)) return;
        const bool appeared = Valid(lastSpawned_) && !Same(lastSpawned_, follow_.before) && ModelOf(lastSpawned_) == follow_.model;
        if (!Valid(follow_.vehicle) && appeared) follow_.vehicle = lastSpawned_;
        if (ctx_.nowMs >= follow_.until || (!Valid(follow_.vehicle) && !watch_.active && !retry_.active)) {
            follow_.active = false;
            Notify(follow_.personal ? "The vehicle did not appear; the personal vehicle was not changed." : "The vehicle did not appear.");
            return;
        }
        if (!Valid(follow_.vehicle)) return;
        if (!(ctx_.inVehicle && Same(ctx_.veh, follow_.vehicle))) {
            if (!follow_.seated) {
                A::SET_PED_INTO_VEHICLE(ctx_.ped, follow_.vehicle, -1);
                follow_.seated = true;
                follow_.seatedAt = ctx_.nowMs;
            } else if (ctx_.nowMs - follow_.seatedAt > 5000) {
                follow_.active = false;
                Notify(follow_.personal ? "Could not seat you in the new vehicle; the personal vehicle was not changed."
                                        : "Could not seat you in the new vehicle.");
            }
            return;
        }
        follow_.active = false;
        if (follow_.personal) BeginRegistration(ctx_, false);
    }
    // Peds and objects are created through the game's own script wrappers in module "native"
    // (program 0x48391B87), which pass a valid Task<T> type themselves:
    //   func_018247(model, pos (2 cells), heading, 3 flags, 2 cells, int, flag, 2 cells) -> task   (ped)
    //   func_01BE38(model, pos (2 cells), 2 flags, 1 cell, 2 flags, int, cancellation token) -> task (object)
    // The offsets are for build 1794606036. The flags' meaning is not known; they are left false.
    static constexpr std::uint32_t kNativeModule = 0x48391B87u, kCreatePedWrapper = 0x18247u, kCreateObjectWrapper = 0x1BE38u;
    void LogScriptCall(const char* what, ModelKey model, int rc, std::uint64_t task) {
        char m[160];
        std::snprintf(m, sizeof(m), "trainer: %s 0x%llX -> status %d, task 0x%llX", what, static_cast<unsigned long long>(model), rc, static_cast<unsigned long long>(task));
        Log(m);
        if (rc == SHVI_OK && task) DumpTask(task, "at return");
    }
    static void BumpWord(std::uint64_t at) { guarded::Bump16(static_cast<std::uintptr_t>(at)); }
    static bool ReadWordsAt(std::uint64_t at, std::uint64_t* q, int n) {
        return guarded::Copy(q, static_cast<std::uintptr_t>(at), static_cast<std::size_t>(n) * 8);
    }
    void DumpTask(std::uint64_t task, const char* when) {  // the 24-byte object header sits before the reference
        std::uint64_t q[12] = {};
        char d[360];
        if (!ReadWordsAt(task - 0x20, q, 12)) { Log("trainer: task unreadable"); return; }
        std::snprintf(d, sizeof(d), "trainer: task %s -0x20 %llX %llX %llX %llX | +0x00 %llX %llX %llX %llX | +0x20 %llX %llX %llX %llX", when,
                      (unsigned long long)q[0], (unsigned long long)q[1], (unsigned long long)q[2], (unsigned long long)q[3],
                      (unsigned long long)q[4], (unsigned long long)q[5], (unsigned long long)q[6], (unsigned long long)q[7],
                      (unsigned long long)q[8], (unsigned long long)q[9], (unsigned long long)q[10], (unsigned long long)q[11]);
        Log(d);
    }
    using ListedWeapons = std::bitset<std::size(kWeapons)>;
    struct CollectionScan {
        Ref player;
        std::uint32_t wanted = 0;
        int index = -1, best = -1, bestCount = 0;
        std::uint32_t lastApply = 0;
        ListedWeapons before;
    };
    std::optional<CollectionScan> scan_;

    static ListedWeapons ReadListedWeapons(const Ref& ped) {
        ListedWeapons weapons;
        for (std::size_t i = 0; i < std::size(kWeapons); ++i) {
            const auto key = kWeapons[i].hash;
            if (key != kUnarmedWeapon && A::HAS_PED_GOT_WEAPON(ped, key, 0, false)) weapons.set(i);
        }
        return weapons;
    }

    static constexpr std::uint32_t kUnarmedWeapon = 0x5595784Fu;

    void StartCollectionScan(const Ref& ped, std::uint32_t wanted) {
        if (scan_) {
            Log("trainer: loadout search already running");
            return;
        }
        if (wanted == kUnarmedWeapon || (wanted && A::HAS_PED_GOT_WEAPON(ped, wanted, 0, false))) {
            Log("trainer: selected weapon is already available");
            return;
        }
        scan_ = CollectionScan{ped, wanted};
        Log("trainer: searching loadouts; this replaces your current weapons");
    }

    void StopCollectionScan(const char* message) {
        if (!scan_) return;
        scan_.reset();
        Log(message);
    }

    void StepCollectionScan() {
        if (!scan_) return;
        auto& scan = *scan_;
        if (!Same(scan.player, ctx_.ped) || !exists_("_GIVE_WEAPON_COLLECTION_TO_PED")
            || !exists_("HAS_PED_GOT_WEAPON")) {
            StopCollectionScan("trainer: loadout search stopped after player or native state changed");
            return;
        }
        // Earlier runs found the inventory populated after several seconds.
        if (scan.index >= 0 && ctx_.nowMs - scan.lastApply < 5000) return;
        const int total = static_cast<int>(std::size(kWeaponCollections));
        const auto current = ReadListedWeapons(ctx_.ped);
        if (scan.index >= 0) {
            const auto& collection = kWeaponCollections[scan.index];
            if (scan.wanted && A::HAS_PED_GOT_WEAPON(ctx_.ped, scan.wanted, 0, false)) {
                Log(std::string("trainer: selected weapon found in ") + collection.name);
                scan_.reset();
                return;
            }
            const int count = static_cast<int>(current.count());
            const auto gained = current & ~scan.before;
            const auto lost = scan.before & ~current;
            char line[256];
            std::snprintf(line, sizeof(line), "trainer: loadout %s: %d listed weapons (%zu gained, %zu lost)",
                          collection.name, count, gained.count(), lost.count());
            Log(line);
            if (gained.any() && count > scan.bestCount) {
                scan.bestCount = count;
                scan.best = scan.index;
            }
        }
        ++scan.index;
        while (scan.index < total && kWeaponCollections[scan.index].hash == 0x066532DDu) ++scan.index;
        if (scan.index < total) {
            scan.before = current;
            A::_GIVE_WEAPON_COLLECTION_TO_PED(ctx_.ped, kWeaponCollections[scan.index].hash, 0x066532DDu);
            scan.lastApply = ctx_.nowMs;
            return;
        }
        if (scan.wanted) Log("trainer: no tested loadout granted the selected weapon");
        if (scan.best >= 0) {
            const auto& best = kWeaponCollections[scan.best];
            A::_GIVE_WEAPON_COLLECTION_TO_PED(ctx_.ped, best.hash, 0x066532DDu);
            Log(std::string("trainer: requested largest loadout with a verified weapon gain: ") + best.name);
        } else {
            Log("trainer: no tested loadout produced a verified grant of listed weapons");
        }
        scan_.reset();
    }

    struct SpawnWatch {
        bool active = false;
        std::uint32_t kind = 0;
        ModelKey model = 0;
        std::uint32_t until = 0, next = 0;
        Vec3 pos{};
        int before = 0;
        std::uint64_t task = 0;  // the Task the wrapper returned; scripts read its result at +0x28 (native.func_00F428)
        std::uint64_t pin = 0;   // ABI 1.7 pin that keeps the task alive while it is watched
        std::vector<Ref> known;  // every entity of that kind that existed before the request
        int newLogged = 0;
        int dumps = 0, changes = 0;
        std::uint64_t last[12] = {};
    };
    static bool ReadTaskWords(std::uint64_t task, std::uint64_t* q) {
        return guarded::Copy(q, static_cast<std::uintptr_t>(task), 64);
    }
    // The task is a script object we do not own; it may be gone. Read it under SEH.
    static bool ReadTaskResult(std::uint64_t task, Ref* out) {
        return guarded::Copy(out, static_cast<std::uintptr_t>(task) + 0x28, sizeof(Ref));
    }
    SpawnWatch watch_;
    Ref lastSpawned_{};
    Ref lastCharacter_{};
    int CountModelNear(std::uint32_t kind, ModelKey model, const Vec3& pos, float radius) {
        if (!exists_("GET_ENTITY_MODEL") || !exists_("GET_ENTITY_COORDS")) return -1;
        std::vector<Ref> buf(512);
        int n = shvi::world_get_all(kind, buf.data(), static_cast<int>(buf.size()));
        int hits = 0;
        for (int i = 0; i < n && i < static_cast<int>(buf.size()); ++i) {
            const Ref& r = buf[static_cast<std::size_t>(i)];
            if (!Valid(r) || ModelOf(r) != model) continue;
            if (Dist2(A::GET_ENTITY_COORDS(r, false), pos) <= radius * radius) ++hits;
        }
        return hits;
    }
    void StartSpawnWatch(std::uint32_t kind, ModelKey model, const Vec3& pos) {
        if (watch_.active) EndWatch();
        watch_ = SpawnWatch{true, kind, model, ctx_.nowMs + 90000, ctx_.nowMs + 1000, pos, CountModelNear(kind, model, pos, 30.0f)};
        watch_.known.resize(1024);
        int n = shvi::world_get_all(kind, watch_.known.data(), 1024);
        watch_.known.resize(static_cast<std::size_t>(n < 0 ? 0 : (n > 1024 ? 1024 : n)));
    }
    // Any entity of the watched kind that did not exist before the request, wherever it is.
    void LogNewEntities() {
        if (!watch_.active || watch_.newLogged >= 12) return;
        std::vector<Ref> all(1024);
        int n = shvi::world_get_all(watch_.kind, all.data(), static_cast<int>(all.size()));
        for (int i = 0; i < n && i < static_cast<int>(all.size()); ++i) {
            const Ref& r = all[static_cast<std::size_t>(i)];
            if (!Valid(r)) continue;
            bool old = false;
            for (const Ref& k : watch_.known)
                if (k.lo == r.lo && k.hi == r.hi) { old = true; break; }
            if (old) continue;
            watch_.known.push_back(r);
            ModelKey mdl = ModelOf(r);
            if (mdl != watch_.model) continue;  // ambient entities come and go; only our model matters
            Vec3 at = A::GET_ENTITY_COORDS(r, true);
            char b[220];
            std::snprintf(b, sizeof(b), "trainer: NEW entity with the requested model 0x%llX: %llX:%llX at %.1f %.1f %.1f (%.1f m from the request point)", static_cast<unsigned long long>(mdl),
                          (unsigned long long)r.lo, (unsigned long long)r.hi, at.x, at.y, at.z, std::sqrt(Dist2(at, watch_.pos)));
            Log(b);
            lastSpawned_ = r;
            ++watch_.newLogged;
        }
    }
    void CheckSpawnWatch() {
        LogNewEntities();
        if (watch_.active && watch_.task && watch_.changes < 14) {  // every tick: log the task whenever it changes
            std::uint64_t q[12] = {};
            if (ReadWordsAt(watch_.task - 0x20, q, 12) && std::memcmp(q, watch_.last, sizeof(q)) != 0) {
                std::memcpy(watch_.last, q, sizeof(q));
                ++watch_.changes;
                DumpTask(watch_.task, "changed");
                Ref made{q[9], q[10]};  // +0x28
                if (Valid(made)) {
                    char d[200];
                    Vec3 at = A::GET_ENTITY_COORDS(made, false);
                    std::snprintf(d, sizeof(d), "trainer: task result %llX:%llX, model 0x%llX, at %.1f %.1f %.1f", (unsigned long long)made.lo,
                                  (unsigned long long)made.hi, static_cast<unsigned long long>(ModelOf(made)), at.x, at.y, at.z);
                    Log(d);
                    lastSpawned_ = made;
                }
            }
        }
        if (!watch_.active || ctx_.nowMs < watch_.next) return;
        watch_.next = ctx_.nowMs + 1000;
        int now = CountModelNear(watch_.kind, watch_.model, watch_.pos, 30.0f);
        char m[200];
        Ref made{};
        if (watch_.task && ReadTaskResult(watch_.task, &made) && Valid(made)) {
            ModelKey mdl = ModelOf(made);
            Vec3 at = A::GET_ENTITY_COORDS(made, false);
            std::snprintf(m, sizeof(m), "trainer: spawn confirmed by the task: reference %llX:%llX, model 0x%llX, at %.1f %.1f %.1f",
                          static_cast<unsigned long long>(made.lo), static_cast<unsigned long long>(made.hi), static_cast<unsigned long long>(mdl), at.x, at.y, at.z);
            Log(m);
            lastSpawned_ = made;
            if(watch_.kind==SHVI_ENTITY_OBJECT) TrackViseObject(made,watch_.model);
            EndWatch();
            return;
        }
        if (watch_.task && (watch_.dumps < 3 || watch_.dumps % 10 == 0)) {
            DumpTask(watch_.task, "later");
            std::vector<Ref> all(512);
            char d[96];
            std::snprintf(d, sizeof(d), "trainer: %d entities of that kind in the world", shvi::world_get_all(watch_.kind, all.data(), 512));
            Log(d);
        }
        ++watch_.dumps;
        if (now > watch_.before) {
            std::snprintf(m, sizeof(m), "trainer: spawn confirmed: %d entit%s of model 0x%llX near the spawn point (was %d)", now, now == 1 ? "y" : "ies",
                          static_cast<unsigned long long>(watch_.model), watch_.before);
            Log(m);
            EndWatch();
        } else if (ctx_.nowMs >= watch_.until) {
            std::snprintf(m, sizeof(m), "trainer: spawn not seen after 90 s: %d of model 0x%llX near the spawn point (was %d)", now, static_cast<unsigned long long>(watch_.model), watch_.before);
            Log(m);
            EndWatch();
        }
    }
    void SpawnPed(const Ctx& c, ModelKey model) {
        if (!model) { Log("trainer: no model selected"); return; }
        Vec3 p = Ahead(c);
        StartSpawnWatch(SHVI_ENTITY_PED, model, p);
        std::uint64_t a[13] = {};
        a[0] = model;
        a[1] = PackXY(p);
        a[2] = shvi_f2u(p.z);
        a[3] = shvi_f2u(A::GET_ENTITY_HEADING(c.ped));
        a[6] = 1;   // the third flag and the one after the int are 1 where a shipped script calls the native
        a[10] = 1;  // directly (lib_C3607FD5 func_06F906); the two cells and the int between them stay 0
        std::uint64_t task = 0;
        int rc = callScript_(kNativeModule, kCreatePedWrapper, a, 13, &task, 1);
        LogScriptCall("ped creation", model, rc, task);
        watch_.task = rc == SHVI_OK ? task : 0;
        if (FailedAtOnce(watch_.task)) { ScheduleRetry(true, model); return; }
        retry_.active = false;
        PinWatchedTask();
    }
    // A creation that fails one of the engine's gates (0x14115B2F0: no script instance that may own entities on
    // this thread, model, pool) hands back a task that is already complete (status 5) with no entity. The owner
    // depends on the script thread the tick borrowed, so the same request on a later tick can pass.
    static bool FailedAtOnce(std::uint64_t task) {
        std::uint64_t q[4] = {};
        if (!task || !ReadWordsAt(task, q, 4)) return false;
        Ref made{};
        ReadTaskResult(task, &made);
        return ((q[2] >> 16) & 0xFF) == 5 && !Valid(made);
    }
    struct Retry {
        bool active = false, ped = true;
        ModelKey model = 0;
        int attempts = 0;
        std::uint32_t next = 0;
        bool vehicle = false;  // 2.1.0
    };
    Retry retry_;
    void ScheduleRetry(bool ped, ModelKey model, bool vehicle = false) {
        if (!retry_.active || retry_.model != model || retry_.ped != ped || retry_.vehicle != vehicle) {
            retry_ = Retry{true, ped, model, 0, 0};
            retry_.vehicle = vehicle;
        }
        if (++retry_.attempts > 30) {
            Log("trainer: creation still refused after 30 tries (model, position or no owning script on any thread)");
            retry_.active = false;
            EndWatch();
            return;
        }
        retry_.next = ctx_.nowMs + 100;
        watch_.task = 0;
        if (retry_.attempts == 1 || retry_.attempts % 10 == 0) {
            char m[128];
            std::snprintf(m, sizeof(m), "trainer: creation refused at once (try %d); trying again on a later tick", retry_.attempts);
            Log(m);
        }
    }
    void StepRetry() {
        if (!retry_.active || ctx_.nowMs < retry_.next || !Valid(ctx_.ped)) return;
        if (retry_.vehicle) SpawnVehicle(ctx_, retry_.model, true);
        else if (retry_.ped) SpawnPed(ctx_, retry_.model);
        else SpawnObject(ctx_, retry_.model);
    }
    // The async native registers its task under a weak handle, so the runtime reclaims it within frames and the
    // request dies with it (runs 18-22, 58). A strong, script-owned pin (ABI 1.7) keeps it until the watch ends.
    void PinWatchedTask() {
        if (!watch_.task) return;
        std::uint64_t pin = 0;
        int rc = pinScript_(watch_.task, &pin);
        watch_.pin = rc == SHVI_OK ? pin : 0;
        char m[128];
        std::snprintf(m, sizeof(m), "trainer: task 0x%llX pinned: status %d, pin %llu", static_cast<unsigned long long>(watch_.task), rc,
                      static_cast<unsigned long long>(pin));
        Log(m);
    }
    void EndWatch() {
        watch_.active = false;
        if (watch_.pin) {
            int rc = unpinScript_(watch_.pin);
            char m[96];
            std::snprintf(m, sizeof(m), "trainer: task unpinned: status %d", rc);
            Log(m);
            watch_.pin = 0;
        }
    }
    void SpawnObject(const Ctx& c, ModelKey model) {
        if (!model) { Log("trainer: no model selected"); return; }
        Vec3 p = editorSpawnPose_ ? editorSpawnPose_->position : Ahead(c);
        StartSpawnWatch(SHVI_ENTITY_OBJECT, model, p);
        std::uint64_t a[10] = {};
        a[0] = model;
        a[1] = PackXY(p);
        a[2] = shvi_f2u(p.z);
        std::uint64_t task = 0;
        int rc = callScript_(kNativeModule, kCreateObjectWrapper, a, 10, &task, 1);
        LogScriptCall("object creation", model, rc, task);
        watch_.task = rc == SHVI_OK ? task : 0;
        if (FailedAtOnce(watch_.task)) { ScheduleRetry(false, model); return; }
        retry_.active = false;
        PinWatchedTask();
    }

    void FinishRegistration(const std::string& message) {
        registrationVehicle_ = {};
        registrationCheckOnly_ = false;
        Notify(message);
    }

    // ---------------------------------------------------------------- personal vehicle (upstream #11, generalised)
    // Jason goes through upstream's natives exactly as before. Lucia uses the same script
    // functions through VI_GET_STORY_VEHICLE_*, only after the Settings opt-in, and those
    // natives return nothing unless the game's own data names Lucia.
    static constexpr std::uint32_t kPlayerJason = 0x072B3FF4u, kPlayerLucia = 0xD058819Fu;
    // Upstream's needs for veh.jasonpersonal; Lucia's natives are checked at run time (LuciaPathReady).
    inline static const std::vector<const char*> kPersonalNeeds = {
        "GET_VEHICLE_PED_IS_USING", "VI_GET_PLAYER_CHARACTER_HASH", "GET_PLAYER_INDEX", "DECOR_GET_INT", "DOES_ENTITY_EXIST",
        "VI_GET_JASON_VEHICLE_ITEM_SERIAL", "VI_GET_JASON_VEHICLE_SERVICE"};
    static std::string ProtagonistName(std::uint32_t who) { return who == kPlayerLucia ? "Lucia" : "Jason"; }
    std::uint32_t PlayingAs() { return A::VI_GET_PLAYER_CHARACTER_HASH(A::GET_PLAYER_INDEX()); }
    bool LuciaPathReady() const {
        return settings.luciaPersonal && exists_("VI_GET_STORY_VEHICLE_SERVICE") && exists_("VI_GET_STORY_VEHICLE_ITEM_SERIAL");
    }
    // Who a personal-vehicle action is for, or 0 (after telling the player why) when it cannot run.
    std::uint32_t PersonalTarget() {
        if (PlayingAs() != kPlayerLucia) return kPlayerJason;  // any other ped gets upstream's "as Jason" answer
        if (!settings.luciaPersonal) {
            Notify("Lucia's personal vehicle is untested: turn it on in Settings first.");
            return 0;
        }
        if (!LuciaPathReady()) {
            Notify("This shvi_core.dll has no story vehicle service for Lucia.");
            return 0;
        }
        return kPlayerLucia;
    }
    std::uint64_t VehicleService(std::uint32_t who) {
        if (who == kPlayerJason) return shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash("VI_GET_JASON_VEHICLE_SERVICE"));
        return shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash("VI_GET_STORY_VEHICLE_SERVICE"), who);
    }
    std::uint32_t ItemSerial(std::uint64_t detail, std::uint32_t who) {
        if (who == kPlayerJason) return shvi::invoke<std::uint32_t>(shvi::sdk::EngineHash("VI_GET_JASON_VEHICLE_ITEM_SERIAL"), detail);
        return shvi::invoke<std::uint32_t>(shvi::sdk::EngineHash("VI_GET_STORY_VEHICLE_ITEM_SERIAL"), detail, who);
    }
    // Starts registering (or, checkOnly, just reading) the personal vehicle for the vehicle the player is in.
    void BeginRegistration(const Ctx& c, bool checkOnly) {
        if (!c.inVehicle) {
            Notify(checkOnly ? "Enter a vehicle to check it." : "Enter the vehicle you want to register as Jason.");
            return;
        }
        if (Valid(registrationVehicle_)) return;
        const std::uint32_t who = PersonalTarget();
        if (!who) return;
        registrationVehicle_ = c.veh;
        registrationStart_ = c.nowMs;
        registrationSerial_ = 0;
        registrationSent_ = false;
        registrationFinalized_ = false;
        registrationCharacter_ = who;
        registrationCheckOnly_ = checkOnly;
        Notify("Checking " + ProtagonistName(who) + "'s personal vehicle...");
        StepRegistration();
    }

    std::uint32_t GarageItemSerial(std::uint64_t inventory, const std::uint64_t* guid, std::uint32_t who) {
        if (!guid[0] && !guid[1]) return 0;
        std::uint64_t item = 0, valid = 0, detail = 0;
        const std::uint64_t lookup[]{inventory, guid[0], guid[1], reinterpret_cast<std::uint64_t>(&item)};
        if (callScript_(0x08D17348u, 0x6F19F, lookup, 4, &valid, 1) != SHVI_OK ||
            !static_cast<std::uint32_t>(valid) || !item) return 0;
        if (callScript_(0x08D17348u, 0x2756B9, &item, 1, &detail, 1) != SHVI_OK || !detail) return 0;
        return ItemSerial(detail, who);
    }

    bool EquippedVehicleSerial(std::uint64_t manager, std::uint32_t who, std::uint64_t (&guid)[2], std::uint32_t& serial) {
        alignas(16) std::uint64_t inventory = 0, ready = 0;
        const std::uint64_t lookup[]{manager, who, reinterpret_cast<std::uint64_t>(&inventory), 0};
        if (callScript_(0x0E8E47D1u, 0x4C5B7, lookup, 4, &ready, 1) != SHVI_OK ||
            !static_cast<std::uint32_t>(ready) || !inventory) return false;
        if (callScript_(0x08D17348u, 0x6E0BD, &inventory, 1, guid, 2) != SHVI_OK) return false;
        serial = GarageItemSerial(inventory, guid, who);
        if (serial) return true;
        // After loading a save the cached GUID can still reference a demoted car.
        // Walk the same owned-item list the game uses when updating vehicle equipment.
        std::uint64_t list = 0, count = 0;
        const std::uint64_t owned[]{inventory, reinterpret_cast<std::uint64_t>(&list)};
        if (callScript_(0x08D17348u, 0x612CD5, owned, 2, &ready, 1) != SHVI_OK || !list ||
            callScript_(0xB6CB0CEBu, 0x81050, &list, 1, &count, 1) != SHVI_OK) return false;
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(count); ++i) {
            std::uint64_t row[8]{};
            const std::uint64_t index[]{list, i};
            if (callScript_(0xB6CB0CEBu, 0x810A2, index, 2, row, 8) != SHVI_OK) return false;
            serial = GarageItemSerial(inventory, row, who);
            if (serial) {
                guid[0] = row[0];
                guid[1] = row[1];
                return true;
            }
        }
        return !(guid[0] || guid[1]);  // An unreadable cached car is not an empty garage.
    }

    void StepRegistration() {
        const std::uint32_t who = registrationCharacter_;
        const std::string name = ProtagonistName(who);
        if (!registrationSent_ && (!Same(ctx_.veh, registrationVehicle_) || PlayingAs() != who)) {
            FinishRegistration("Stay in the selected vehicle as " + name + ".");
            return;
        }
        if (ctx_.nowMs - registrationStart_ >= 10000) {
            FinishRegistration(registrationSent_ ? "Game did not confirm the personal vehicle swap."
                                                 : "Story vehicle service is unavailable.");
            return;
        }
        if (registrationSent_ && ctx_.nowMs - registrationChecked_ < 200) return;
        const auto manager = VehicleService(who);
        if (manager == 1) return;  // Wait for the main story VM.
        if (!manager) {
            if (!registrationSent_) FinishRegistration("Story vehicle service is unavailable.");
            return;
        }
        registrationChecked_ = ctx_.nowMs;
        // A car without a serial receives one during the game's registration.
        if (!registrationSerial_ && A::DOES_ENTITY_EXIST(registrationVehicle_))
            registrationSerial_ = static_cast<std::uint32_t>(A::DECOR_GET_INT(registrationVehicle_, 0x45EEBD7D));
        std::uint32_t equipped = 0;
        alignas(16) std::uint64_t guid[2]{};
        if (!EquippedVehicleSerial(manager, who, guid, equipped)) {
            if (!registrationSent_) FinishRegistration("Could not read " + name + "'s equipped vehicle.");
            return;
        }
        const std::uint64_t lookup[]{manager, who};
        std::uint64_t result = 0;
        if (callScript_(0x0E8E47D1u, 0x2373F9, lookup, 2, &result, 1) != SHVI_OK) {
            if (!registrationSent_) FinishRegistration("Could not read " + name + "'s personal vehicle.");
            return;
        }
        const auto tracked = static_cast<std::uint32_t>(result);
        if (!registrationSent_) registrationPrevious_ = tracked;
        if (registrationCheckOnly_) {  // read only: never reaches the grant below
            const bool mine = registrationSerial_ && registrationSerial_ != UINT32_MAX && registrationSerial_ == equipped;
            char b[200];
            if (mine && tracked == equipped)
                std::snprintf(b, sizeof(b), "This is %s's personal vehicle (serial %u). The game saves it.", name.c_str(), equipped);
            else if (mine)
                std::snprintf(b, sizeof(b), "This car is in %s's garage, but the story still tracks serial %u.", name.c_str(), tracked);
            else if (equipped)
                std::snprintf(b, sizeof(b), "%s's personal vehicle is another car (serial %u).", name.c_str(), equipped);
            else
                std::snprintf(b, sizeof(b), "%s has no personal vehicle registered.", name.c_str());
            FinishRegistration(b);
            return;
        }
        if (registrationSerial_ && registrationSerial_ != UINT32_MAX && registrationSerial_ == equipped) {
            if (tracked == equipped) {
                FinishRegistration(registrationSent_ ? name + "'s personal vehicle is now this vehicle."
                                                     : "This is already " + name + "'s personal vehicle.");
                return;
            }
            if (registrationFinalized_ || (registrationSent_ && ctx_.nowMs - registrationGrant_ < 1000)) return;
            // The garage grant may finish before its story tracking callback.
            // Resume that callback with the actual equipped GUID, once, while
            // the same vehicle and original personal slot can still be verified.
            if (tracked && tracked != UINT32_MAX && tracked != registrationPrevious_) {
                FinishRegistration(name + "'s personal vehicle changed during registration.");
                return;
            }
            if (PlayingAs() != who ||
                !A::DOES_ENTITY_EXIST(registrationVehicle_) ||
                static_cast<std::uint32_t>(A::DECOR_GET_INT(registrationVehicle_, 0x45EEBD7D)) != equipped) return;
            const auto previous = tracked == UINT32_MAX ? 0u : tracked;
            const std::uint64_t finish[]{manager, registrationVehicle_.lo, registrationVehicle_.hi, 1,
                                         equipped, guid[0], guid[1], previous, previous ? 1u : 0u};
            registrationFinalized_ = registrationSent_ = true;
            if (callScript_(0x0E8E47D1u, 0x3A1A82, finish, 9, nullptr, 0) != SHVI_OK)
                FinishRegistration("Game could not finish tracking the equipped vehicle.");
            return;
        }
        if (registrationSent_) return;
        registrationSent_ = true;
        registrationGrant_ = ctx_.nowMs;
        // Register through the same service as the shop, using the story grant cost.
        const std::uint64_t args[]{manager, registrationVehicle_.lo, registrationVehicle_.hi,
                                  0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0x8DDD3E99};
        if (callScript_(0x0E8E47D1u, 0x3B079C, args, 14, nullptr, 0) != SHVI_OK)
            FinishRegistration("Game refused the personal vehicle swap.");
    }

    void UpdateStatus() {
        if (!exists_("GET_ENTITY_COORDS")) return;
        Vec3 p = A::GET_ENTITY_COORDS(ctx_.Target(), true);
        float h = exists_("GET_ENTITY_HEADING") ? A::GET_ENTITY_HEADING(ctx_.Target()) : 0.0f;
        float s = exists_("GET_ENTITY_SPEED") ? A::GET_ENTITY_SPEED(ctx_.Target()) : 0.0f;
        char b[160];
        std::snprintf(b, sizeof(b), "X %.1f  Y %.1f  Z %.1f  H %.0f  %.0f km/h%s", p.x, p.y, p.z, h * kRadToDeg, s * 3.6f,
                      ctx_.inVehicle ? "  [vehicle]" : "");
        status_ = b;
    }

    vise_bridge::Camera viseCamera_;
    vise_bridge::CameraInput viseInput_{};
    std::vector<vise_bridge::Object> viseObjects_;
    std::size_t viseObjectIndex_=0;
    Ref viseCameraPed_{};
    bool viseCameraPending_=false;
    std::uint32_t viseCameraRequestedMs_=0, viseCameraLastServiceMs_=0;
    bool viseCleanupWarned_=false;
    std::uint32_t viseSwitchTarget_=0, viseSwitchRequestedMs_=0;
    Ref viseSwitchPed_{};
    bool viseSwitchFaulted_=false;
    bool viseAmmoApplied_[2]{}, viseAmmoFaulted_[2]{};
    vise_bridge::DrownProtection viseDrown_;
    void StepViseDrown() {
        auto* f=Find("vise.neverdrown");
        if(Valid(viseDrown_.ped) && f && (!f->on || !Usable(*f) || !Valid(ctx_.ped))) {
            if(f->available && !viseDrown_.faulted && !viseDrown_.restore()) Notify("Never drown cleanup failed; restart before retry");
            f->on=false;
        }
    }
    void ApplyViseAmmo(bool explosive,bool on) {
        auto idx=explosive?0:1;
        if(viseAmmoFaulted_[idx]) {if(auto* f=Find(explosive?"vise.explosiveammo":"vise.fireammo")) f->on=false;return;}
        if(!vise_bridge::ammo_cheat(explosive,on)) {
            viseAmmoFaulted_[idx]=true; viseAmmoApplied_[idx]=false;
            if(auto* f=Find(explosive?"vise.explosiveammo":"vise.fireammo")) f->on=false;
            Notify("VISE ammo native failed; disabled until restart");return;
        }
        viseAmmoApplied_[idx]=on;
    }
    void StepViseAmmo() {
        for(int i=0;i<2;++i) {
            auto* f=Find(i==0?"vise.explosiveammo":"vise.fireammo");
            if(viseAmmoApplied_[i] && f && (!f->on || !Usable(*f) || !Valid(ctx_.ped))) {
                // Only attempt cleanup when the corresponding native calls remain bound.
                if(f->available) ApplyViseAmmo(i==0,false);
                f->on=false;
            }
        }
    }
    bool ViseMovementConflict() { return FeatureOn("tp.noclip") || FeatureOn("player.fly") || FeatureOn("player.freeze") || FeatureOn("player.autowalk") || waypoint_.has_value(); }
    static void ResourceCameraThunk(void* user) { static_cast<Trainer*>(user)->ResourceCameraStep(); }
    struct ResourceWork { std::function<void()> run;Ref ped{};std::uint64_t owner=0;std::uint32_t started=0; } resourceWork_;
    bool QueueResourceWork(std::function<void()> run,std::uint64_t owner=0) {
        if(resourceWork_.run||viseSwitchTarget_||viseCameraPending_||viseCamera_.pendingStop||!Valid(ctx_.ped)||ctx_.inVehicle)return false;
        resourceWork_={std::move(run),ctx_.ped,owner,clock_()};
        if(RequestCamera()!=SHVI_OK){resourceWork_={};return false;}return true;
    }
    void StepResourceWork() {
        if(!resourceWork_.run)return;
        if(clock_()-resourceWork_.started>=5000u||!Valid(ctx_.ped)||!Same(ctx_.ped,resourceWork_.ped)||ctx_.inVehicle||RequestCamera()!=SHVI_OK){resourceWork_={};RequestCamera(true);Notify("Resource action cancelled: context changed or timed out");}
    }
    int RequestCamera(bool cancel=false) {
        const auto* api=shvi::api();
        if(!api || !SHVI_API_HAS(api,resource_tick_request) || !api->resource_tick_request) return SHVI_E_UNSUPPORTED;
        return api->resource_tick_request(&ResourceCameraThunk,this,resourceWork_.run?resourceWork_.owner:(viseSwitchTarget_?0:viseCamera_.owner),cancel?1:0);
    }
    void StopViseCamera() {
        viseCameraPending_=false;
        if(auto* f=Find("vise.freecam")) f->on=false;
        viseCameraPed_={};
        if(viseCamera_.active) { viseCamera_.active=false; viseCamera_.pendingStop=true; viseCameraLastServiceMs_=clock_(); viseCleanupWarned_=false; }
        if(viseCamera_.pendingStop) {
            Notify("Freecam disabled; waiting for original script context to restore camera. Restart if view stays stuck.");
            if(RequestCamera()!=SHVI_OK) Notify("Freecam cleanup callback unavailable; restart if view stays stuck");
        } else {
            RequestCamera(true);
            if(viseCamera_.faulted) Notify(viseCamera_.error);
        }
    }
    // Called only from the pre-interpreter resource callback, not ordinary Tick.
    bool VisePlayerReady(Ref expected) {
        const auto current=A::PLAYER_PED_ID();
        if(!vise_bridge::call_ok() || !Valid(current) || !Same(current,expected)) return false;
        if(!exists_("GET_VEHICLE_PED_IS_USING")) return false;
        const auto vehicle=A::GET_VEHICLE_PED_IS_USING(current,false);
        if(!vise_bridge::call_ok() || Valid(vehicle)) return false;
        const bool switching=A::IS_PLAYER_SWITCH_IN_PROGRESS();
        return vise_bridge::call_ok() && !switching;
    }
    void ResourceCameraStep() {
        if(resourceWork_.run) {
            auto work=std::move(resourceWork_);resourceWork_={};
            if(clock_()-work.started>=5000u||!VisePlayerReady(work.ped)||(work.owner&&vise_bridge::camera_context()!=work.owner)){Notify("Resource action declined: invalid owner/player");return;}
            work.run();return;
        }
        if(viseSwitchTarget_) {
            const auto target=std::exchange(viseSwitchTarget_,0u);
            const auto* feature=Find(target==0x072B3FF4u?"vise.jason":"vise.lucia");
            if(!feature || !Usable(*feature) || clock_()-viseSwitchRequestedMs_>=5000u || !VisePlayerReady(viseSwitchPed_) || ViseMovementConflict() || watch_.active || follow_.active) {Notify("Character switch cancelled: game context changed");return;}
            const auto message=vise_bridge::switch_character(viseSwitchPed_,target);
            if(message.find("native fault/refusal")!=std::string::npos) viseSwitchFaulted_=true;
            Notify(message);
            return;
        }
        if(viseCamera_.pendingStop) {
            viseCamera_.stop();
            if(!viseCamera_.pendingStop) { viseCleanupWarned_=false; Notify(viseCamera_.faulted ? viseCamera_.error : "Freecam cleanup complete"); }
            return;
        }
        auto* f=Find("vise.freecam");
        if(!f || !f->on || !Usable(*f)) return;
        if(!VisePlayerReady(viseCameraPed_) || ViseMovementConflict()) {
            viseCameraPending_=false; f->on=false;
            if(viseCamera_.active) {viseCamera_.active=false;viseCamera_.pendingStop=true;viseCameraLastServiceMs_=clock_();}
            Notify("Freecam cancelled: game context changed");return;
        }
        if(viseCameraPending_) {
            if(clock_()-viseCameraRequestedMs_>=5000u) return;
            if(viseCamera_.start(Find("vise.camfov")->f)) {
                viseCameraPending_=false; viseCameraLastServiceMs_=clock_();
                Notify("Freecam enabled: close menu; WASD, Space/Ctrl, IJKL look");
            } else if(viseCamera_.faulted) {
                viseCameraPending_=false; f->on=false; Notify(viseCamera_.error);
            }
            return;
        }
        if(!viseCamera_.active) return;
        const auto now=clock_();
        const float dt=(now-viseCameraLastServiceMs_)/1000.0f;
        viseCameraLastServiceMs_=now;
        auto input=ctx_.menuOpen ? vise_bridge::CameraInput{} : viseInput_;
        viseInput_.mousePitch=viseInput_.mouseYaw=0;
        if(!viseCamera_.tick(input,dt,Find("vise.camspeed")->f,Find("vise.camlook")->f,Find("vise.camfov")->f)) {
            f->on=false;
            if(viseCamera_.active) {viseCamera_.active=false;viseCamera_.pendingStop=true;}
            Notify(viseCamera_.error);
        }
        if(viseCamera_.active && vise_bridge::camera_context()==viseCamera_.owner) EditorResourceStep();
    }
    void StepViseCamera() {
        if(viseSwitchTarget_) {
            if(clock_()-viseSwitchRequestedMs_>=5000u || !Valid(ctx_.ped) || !Same(ctx_.ped,viseSwitchPed_) || ctx_.inVehicle || ViseMovementConflict() || watch_.active || follow_.active || RequestCamera()!=SHVI_OK) {
                viseSwitchTarget_=0; RequestCamera(true); Notify("Character switch cancelled: resource context unavailable or state changed");
            }
            return;
        }
        if(viseCamera_.pendingStop) {
            if(clock_()-viseCameraLastServiceMs_>=5000u || RequestCamera()!=SHVI_OK) {
                // No endless retries or allocations after the original owner disappears.
                RequestCamera(true);
                if(!viseCleanupWarned_) {viseCleanupWarned_=true;Notify("Freecam original context lost; restart to restore view. Cleanup suspended.");}
            }
            return;
        }
        if(!viseCameraPending_ && !viseCamera_.active) return;
        auto* f=Find("vise.freecam");
        if(!f || !f->on || !Usable(*f) || !Valid(ctx_.ped) || !Same(viseCameraPed_,ctx_.ped) || ctx_.inVehicle || ViseMovementConflict() || A::IS_PLAYER_SWITCH_IN_PROGRESS() || !vise_bridge::call_ok()) {StopViseCamera();return;}
        if(viseCameraPending_ && clock_()-viseCameraRequestedMs_>=5000u) {
            StopViseCamera(); Notify("Freecam unavailable: no eligible interpreter resource context in 5 seconds. No camera creation attempted.");return;
        }
        if(viseCamera_.active && clock_()-viseCameraLastServiceMs_>=5000u) {StopViseCamera();Notify("Freecam owner no longer runs; requesting cleanup");return;}
        if(RequestCamera()!=SHVI_OK) {StopViseCamera();Notify("Freecam resource callback unavailable; verify matched core and trainer");}
    }
    void TrackViseObject(Ref object,ModelKey model) {
        if(!Valid(object) || !exists_("DOES_ENTITY_EXIST") || !exists_("IS_ENTITY_AN_OBJECT") || !exists_("GET_ENTITY_MODEL")) return;
        if(!vise_bridge::remember_object(viseObjects_,object,model)) return;
        viseObjectIndex_=viseObjects_.size()-1;
        EditorTrack(object,model,true);
        Notify("Object editor: task-confirmed object selected");
    }
    void PruneViseObjects() {
        viseObjects_.erase(std::remove_if(viseObjects_.begin(),viseObjects_.end(),[](const auto& e){
            return !vise_bridge::owned_object_alive(e);
        }),viseObjects_.end());
        if(viseObjects_.empty()) viseObjectIndex_=0;
        else viseObjectIndex_=std::min(viseObjectIndex_,viseObjects_.size()-1);
    }
    vise_bridge::Object* ViseObject() {
        PruneViseObjects();
        if(viseObjects_.empty()) { Notify("Spawn an object first and wait for task confirmation"); return nullptr; }
        return &viseObjects_[viseObjectIndex_];
    }
    #include "favorites.inc"
    #include "world_editor_integration.inc"
    #include "wardrobe_integration.inc"

    void RegisterViseFeatures() {
        using C=Category;
        Toggle(C::Misc,"vise.freecam","VISE freecam",{"VI_CAMERA_CONTEXT_TOKEN", "GET_GAMEPLAY_CAM_COORD", "GET_GAMEPLAY_CAM_ROT", "CREATE_CAMERA_WITH_PARAMS", "DOES_CAM_EXIST", "SET_CAM_COORD", "SET_CAM_ROT", "SET_CAM_FOV", "SET_CAM_ACTIVE", "RENDER_SCRIPT_CAMS", "DESTROY_CAM", "CLEAR_FOCUS", "SET_FOCUS_POS_AND_VEL", "IS_PLAYER_SWITCH_IN_PROGRESS", "DISABLE_CONTROL_ACTION"},Hold::None,[this](Ctx& c,Feature& f){
            if(!f.on) {StopViseCamera(); return;}
            if(c.inVehicle || ViseMovementConflict() || A::IS_PLAYER_SWITCH_IN_PROGRESS()) {f.on=false; Notify("Exit vehicle, movement modes and character switch before freecam");return;}
            if(viseCamera_.faulted || viseCamera_.pendingStop || viseSwitchTarget_) {f.on=false;Notify("Freecam locked until restart, cleanup or character switch completes");return;}
            viseCameraPed_=c.ped;
            viseCameraPending_=true; viseCameraRequestedMs_=c.nowMs;
            Notify("Freecam waiting for pre-interpreter resource callback (5 second limit)");
            if(RequestCamera()!=SHVI_OK) {StopViseCamera();Notify("Freecam resource callback unavailable; verify matched core and trainer");}
        }).guess=true;
        Float(C::Misc,"vise.camspeed","Freecam speed",{},30,5,150,5,[](Ctx&,Feature&){});
        Float(C::Misc,"vise.camlook","Freecam look speed",{},90,30,180,15,[](Ctx&,Feature&){});
        Float(C::Misc,"vise.camfov","Freecam FOV",{},60,20,110,5,[](Ctx&,Feature&){});
        auto switchTo=[this](Ctx& c,std::uint32_t who){
            if(viseSwitchFaulted_) {Notify("Character switch locked after native failure; restart before retry");return;}
            if(c.inVehicle || viseCamera_.active || viseCameraPending_ || viseCamera_.pendingStop || viseSwitchTarget_ || resourceWork_.run || ViseMovementConflict() || watch_.active || follow_.active) {Notify("Stop active movement/spawn tasks and exit vehicle first");return;}
            viseSwitchTarget_=who; viseSwitchPed_=c.ped; viseSwitchRequestedMs_=c.nowMs;
            Notify("Character switch waiting for live script resource context");
            if(RequestCamera()!=SHVI_OK) {viseSwitchTarget_=0;Notify("Character switch resource callback unavailable");}
        };
        Action(C::Player,"vise.jason","Switch to Jason (live nearby)",{"VI_CAMERA_CONTEXT_TOKEN", "VI_GET_PLAYER_CHARACTER_HASH", "_0xD619914E19AA62DD", "VI_GET_SECONDARY_PLAYER_PED", "_0xDDDB538E4C474272", "_0xCD0642905E055F22", "VI_GET_PERSISTENT_CHARACTER", "_GET_PERSCHAR_PED_INDEX", "DOES_ENTITY_EXIST", "_0x317FC19343F91A7B", "_0x0AB768C90340657C", "GET_ENTITY_COORDS", "IS_PLAYER_SWITCH_IN_PROGRESS"},[switchTo](Ctx& c,Feature&){switchTo(c,0x072B3FF4u);}).guess=true;
        Action(C::Player,"vise.lucia","Switch to Lucia (live nearby)",{"VI_CAMERA_CONTEXT_TOKEN", "VI_GET_PLAYER_CHARACTER_HASH", "_0xD619914E19AA62DD", "VI_GET_SECONDARY_PLAYER_PED", "_0xDDDB538E4C474272", "_0xCD0642905E055F22", "VI_GET_PERSISTENT_CHARACTER", "_GET_PERSCHAR_PED_INDEX", "DOES_ENTITY_EXIST", "_0x317FC19343F91A7B", "_0x0AB768C90340657C", "GET_ENTITY_COORDS", "IS_PLAYER_SWITCH_IN_PROGRESS"},[switchTo](Ctx& c,Feature&){switchTo(c,0xD058819Fu);}).guess=true;
        Toggle(C::Player,"vise.neverdrown","Never drown (VISE)",{"DOES_ENTITY_EXIST","GET_PED_CONFIG_FLAG","SET_PED_CONFIG_FLAG"},Hold::Frame,[this](Ctx& c,Feature& f){
            if(viseDrown_.faulted) {f.on=false;Notify("Never drown locked until restart");return;}
            if(!(f.on ? viseDrown_.apply(c.ped) : viseDrown_.restore())) {f.on=false;Notify("Never drown native failed; disabled until restart");}
        }).guess=true;
        // Native-only portion of VISE's persistent ammo features; reset-bit hooks are not imported.
        Toggle(C::Weapons,"vise.explosiveammo","Explosive ammo (VISE)",{"_0xBE0F39BFDF49C015", "_0xFC2FB742A0E6A6F3"},Hold::Frame,[this](Ctx&,Feature& f){ApplyViseAmmo(true,f.on);}).guess=true;
        Toggle(C::Weapons,"vise.fireammo","Fire ammo (VISE)",{"_0xBE0F39BFDF49C015", "_0x080FFE81EDA3499E"},Hold::Frame,[this](Ctx&,Feature& f){ApplyViseAmmo(false,f.on);}).guess=true;
        // Original VISE verified prop catalog, using existing SHVI asynchronous creation rather than VISE's loader.
        for(auto prop : {std::pair<ModelKey,const char*>{0x2C99CD370F6D3C78ULL,"Construction lift"}, {0x0C686280B006F6B0ULL,"World prop"}}) {
            const auto id=prop.first==0x2C99CD370F6D3C78ULL?"vise.proplift":"vise.propworld";
            auto& f=Action(C::Spawn,id,prop.second,{"GET_ENTITY_COORDS","GET_ENTITY_FORWARD_VECTOR","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","IS_ENTITY_AN_OBJECT"},[this,prop](Ctx& c,Feature&){
                if(watch_.active || retry_.active || viseObjects_.size()>=world_editor::MaxObjects || viseCamera_.active) {Notify("Wait for spawn, leave freecam, or delete an owned object first");return;} SpawnObject(c,prop.first);
            }); f.scriptCall=true;f.guess=true;
        }
        const std::vector<const char*> own={"DOES_ENTITY_EXIST","IS_ENTITY_AN_OBJECT","GET_ENTITY_MODEL"};
        auto objectAction=[&](const char* id,const char* label,std::vector<const char*> needs,std::function<void(vise_bridge::Object&)> fn){
            needs.insert(needs.end(),own.begin(),own.end());
            Action(C::Spawn,id,label,std::move(needs),[this,fn](Ctx&,Feature&){if(auto* e=ViseObject()) fn(*e);}).guess=true;
        };
        Action(C::Spawn,"vise.objectnext","Select next spawned object",own,[this](Ctx&,Feature&){if(ViseObject()){viseObjectIndex_=(viseObjectIndex_+1)%viseObjects_.size();Notify("Object "+std::to_string(viseObjectIndex_+1)+" / "+std::to_string(viseObjects_.size()));}});
        Float(C::Spawn,"vise.objectstep","Object movement step (m)",{},0.5f,0.1f,10.0f,0.1f,[](Ctx&,Feature&){});
        Float(C::Spawn,"vise.objectangle","Object rotation step (degrees)",{},15,1,90,1,[](Ctx&,Feature&){});
        struct Axis{const char* id;const char* label;float x,y,z;};
        for(auto ax:{Axis{"vise.objxp","Move object X+",1,0,0},Axis{"vise.objxn","Move object X-",-1,0,0},Axis{"vise.objyp","Move object Y+",0,1,0},Axis{"vise.objyn","Move object Y-",0,-1,0},Axis{"vise.objzp","Move object up",0,0,1},Axis{"vise.objzn","Move object down",0,0,-1}}) {
            objectAction(ax.id,ax.label,{"GET_ENTITY_COORDS","SET_ENTITY_COORDS_NO_OFFSET"},[this,ax](auto& e){float d=Find("vise.objectstep")->f;if(!vise_bridge::nudge(e.handle,ax.x*d,ax.y*d,ax.z*d)) Notify("Object movement failed; no follow-up call");});
        }
        for(auto ax:{Axis{"vise.objpitchp","Rotate pitch +",1,0,0},Axis{"vise.objpitchn","Rotate pitch -",-1,0,0},Axis{"vise.objrollp","Rotate roll +",0,1,0},Axis{"vise.objrolln","Rotate roll -",0,-1,0},Axis{"vise.objyawp","Rotate yaw +",0,0,1},Axis{"vise.objyawn","Rotate yaw -",0,0,-1}}) {
            objectAction(ax.id,ax.label,{"GET_ENTITY_ROTATION","SET_ENTITY_ROTATION"},[this,ax](auto& e){float d=Find("vise.objectangle")->f;if(!vise_bridge::rotate(e.handle,ax.x*d,ax.y*d,ax.z*d)) Notify("Object rotation failed; no follow-up call");});
        }
        objectAction("vise.objfreeze","Toggle object freeze",{"FREEZE_ENTITY_POSITION"},[this](auto& e){A::FREEZE_ENTITY_POSITION(e.handle,!e.frozen);if(vise_bridge::call_ok())e.frozen=!e.frozen;else Notify("Object freeze failed");});
        objectAction("vise.objcollision","Toggle object collision",{"GET_ENTITY_COLLISION_DISABLED","SET_ENTITY_COLLISION"},[this](auto& e){const bool disabled=A::GET_ENTITY_COLLISION_DISABLED(e.handle);if(!vise_bridge::call_ok()){Notify("Object collision query failed");return;}A::SET_ENTITY_COLLISION(e.handle,disabled,true,false);if(!vise_bridge::call_ok()) Notify("Object collision update failed");});
        objectAction("vise.objvisible","Toggle object visibility",{"IS_ENTITY_VISIBLE","SET_ENTITY_VISIBLE"},[this](auto& e){const bool visible=A::IS_ENTITY_VISIBLE(e.handle);if(!vise_bridge::call_ok()){Notify("Object visibility query failed");return;}A::SET_ENTITY_VISIBLE(e.handle,!visible);if(!vise_bridge::call_ok()) Notify("Object visibility update failed");});
        objectAction("vise.objground","Place object on ground",{"PLACE_OBJECT_ON_GROUND_PROPERLY"},[this](auto& e){Notify(A::PLACE_OBJECT_ON_GROUND_PROPERLY(e.handle,true,false)?"Object placed on ground":"Ground placement declined");});
        objectAction("vise.objdelete","Delete selected spawned object",{"_0x18DF83E9A16B15F6"},[this](auto& e){for(const auto& item:editor_.items())if(Same(item.handle,e.handle)){if(item.parent||std::any_of(editor_.items().begin(),editor_.items().end(),[&](const auto& child){return child.parent==item.id;})){Notify("Detach linked objects before deletion");return;}}vise_bridge::native::DELETE_ENTITY_DEFERRED(e.handle);Notify(vise_bridge::call_ok()?"Deletion requested; selection retained until entity disappears":"Object deletion failed; no retry attempted");});
    }
    void Register() {
        using C = Category;
        RegisterViseFeatures();
        RegisterWorldEditor();
        RegisterWardrobe();
        // VISE catalog entry points; actions themselves run through existing native/host gates.
        Action(C::Player, "vise.scenarios", "Search scenarios and emotes",
               {"CLEAR_PED_TASKS_IMMEDIATELY", "GET_ENTITY_HEADING", "TASK_START_SCENARIO_IN_PLACE_HASH"},
               [](Ctx&, Feature&) {}).guess = true;
        Action(C::Teleport, "vise.locations", "Search Leonida locations",
               {"START_PLAYER_TELEPORT", "IS_PLAYER_TELEPORT_ACTIVE", "GET_PLAYER_INDEX", "GET_ENTITY_HEADING"},
               [](Ctx&, Feature&) {}).guess = true;
        { auto& f = Action(C::Spawn, "vise.peds", "Search and spawn NPC models",
               {"GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [](Ctx&, Feature&) {}); f.scriptCall = true; }

        const Ref none{};

        // ============================================================ PLAYER
        Toggle(C::Player, "player.god", "Invincible", {"SET_ENTITY_INVINCIBLE"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_INVINCIBLE(c.ped, f.on); });
        // The second story character's ped exists all the time, parked off-world (seen in game, run 23).
        Action(C::Player, "player.bringsecond", "Bring the second character here", {"VI_GET_SECONDARY_PLAYER_PED", "SET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   Ref o = A::VI_GET_SECONDARY_PLAYER_PED();
                   if (!Valid(o) || (o.lo == c.ped.lo && o.hi == c.ped.hi)) { Log("trainer: no second character ped"); return; }
                   A::SET_ENTITY_COORDS(o, Ahead(c), false, false, false, false, -1.0f);
               });
        Action(C::Teleport, "teleport.tosecond", "Teleport to the second character", {"VI_GET_SECONDARY_PLAYER_PED", "GET_ENTITY_COORDS", "SET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   Ref o = A::VI_GET_SECONDARY_PLAYER_PED();
                   if (!Valid(o) || (o.lo == c.ped.lo && o.hi == c.ped.hi)) { Log("trainer: no second character ped"); return; }
                   Vec3 q = A::GET_ENTITY_COORDS(o, false);
                   if (q.z > 2000.0f) { Log("trainer: the second character is parked off-world; bring it here instead"); return; }
                   TeleportTo(c, V(q.x + 1.0f, q.y, q.z));
               });
        Action(C::Player, "player.heal", "Heal", {"SET_ENTITY_HEALTH", "GET_ENTITY_MAX_HEALTH"}, [none](Ctx& c, Feature&) {
            A::SET_ENTITY_HEALTH(c.ped, A::GET_ENTITY_MAX_HEALTH(c.ped, false), none, false, false);
        });
        Toggle(C::Player, "player.autoheal", "Keep health full", {"SET_ENTITY_HEALTH", "GET_ENTITY_MAX_HEALTH", "GET_ENTITY_HEALTH"},
               Hold::Interval, [none](Ctx& c, Feature& f) {
                   if (!f.on) return;
                   int mx = A::GET_ENTITY_MAX_HEALTH(c.ped, false);
                   if (A::GET_ENTITY_HEALTH(c.ped) < mx) A::SET_ENTITY_HEALTH(c.ped, mx, none, false, false);
               });
        Action(C::Player, "player.vitals", "Restore all vitals (health, armour, ...)", {"VI_SET_PED_VITAL", "VI_GET_PED_VITAL_MAX"},
               [](Ctx& c, Feature&) { RestoreVitals(c.ped); });
        Toggle(C::Player, "player.keepvitals", "Keep all vitals full", {"VI_SET_PED_VITAL", "VI_GET_PED_VITAL_MAX", "VI_GET_PED_VITAL"}, Hold::Interval,
               [](Ctx& c, Feature& f) {
                   if (!f.on) return;
                   for (int i = 0; i < kVitals; ++i) {
                       float mx = A::VI_GET_PED_VITAL_MAX(c.ped, i);
                       if (mx > 0.0f && A::VI_GET_PED_VITAL(c.ped, i) < mx) A::VI_SET_PED_VITAL(c.ped, mx, i);
                   }
               });
        Int(C::Player, "player.vitalindex", "Vital index", {}, 0, 0, kVitals - 1, 1, [](Ctx&, Feature&) {});
        Float(C::Player, "player.vitalvalue", "Set that vital (fraction of max)", {"VI_SET_PED_VITAL", "VI_GET_PED_VITAL_MAX"}, 1.0f, 0.0f, 1.0f, 0.1f,
              [this](Ctx& c, Feature& f) {
                  int i = Find("player.vitalindex")->i;
                  float mx = A::VI_GET_PED_VITAL_MAX(c.ped, i);
                  if (mx > 0.0f) A::VI_SET_PED_VITAL(c.ped, mx * f.f, i);
              });
        Int(C::Player, "player.maxhealth", "Max health", {"SET_PED_MAX_HEALTH", "SET_ENTITY_HEALTH"}, 200, 100, 10000, 100,
            [none](Ctx& c, Feature& f) {
                A::SET_PED_MAX_HEALTH(c.ped, f.i);
                A::SET_ENTITY_HEALTH(c.ped, f.i, none, false, false);
            });
        Float(C::Player, "player.regen", "Health recharge multiplier", {"SET_PLAYER_HEALTH_RECHARGE_MULTIPLIER", "GET_PLAYER_INDEX"},
              1.0f, 0.0f, 20.0f, 0.5f,
              [](Ctx&, Feature& f) { A::SET_PLAYER_HEALTH_RECHARGE_MULTIPLIER(A::GET_PLAYER_INDEX(), f.f); });
        Action(C::Player, "player.clearwanted", "Clear wanted level", {"CLEAR_PLAYER_WANTED_LEVEL"},
               [](Ctx& c, Feature&) { A::CLEAR_PLAYER_WANTED_LEVEL(c.ped); });
        Toggle(C::Player, "player.neverwanted", "Never wanted", {"CLEAR_PLAYER_WANTED_LEVEL", "SET_MAX_WANTED_LEVEL", "GET_PLAYER_WANTED_LEVEL"},
               Hold::Interval, [](Ctx& c, Feature& f) {
                   if (f.on) {
                       A::SET_MAX_WANTED_LEVEL(0);
                       if (A::GET_PLAYER_WANTED_LEVEL(c.ped) > 0) A::CLEAR_PLAYER_WANTED_LEVEL(c.ped);
                   } else {
                       A::SET_MAX_WANTED_LEVEL(5);  // the command clamps at 6; 5 is the stock story maximum
                   }
               });
        Int(C::Player, "player.setwanted", "Set wanted level", {"VI_RAISE_PLAYER_WANTED_LEVEL", "CLEAR_PLAYER_WANTED_LEVEL"}, 0, 0, 5, 1,
            [](Ctx& c, Feature& f) {
                // the raise native never lowers, so clear first
                A::CLEAR_PLAYER_WANTED_LEVEL(c.ped);
                if (f.i > 0) A::VI_RAISE_PLAYER_WANTED_LEVEL(c.ped, f.i);
            });
        Int(C::Player, "player.maxwanted", "Max wanted level", {"SET_MAX_WANTED_LEVEL"}, 5, 0, 6, 1,
            [](Ctx&, Feature& f) { A::SET_MAX_WANTED_LEVEL(f.i); });
        Toggle(C::Player, "player.wantedoff", "Disable wanted system", {"_SET_DISABLE_PLAYER_WANTED_LEVEL"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::_SET_DISABLE_PLAYER_WANTED_LEVEL(c.ped, f.on); });
        Toggle(C::Player, "player.ignored", "Everyone ignores player", {"SET_EVERYONE_IGNORE_PLAYER"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_EVERYONE_IGNORE_PLAYER(c.ped, f.on); });
        Toggle(C::Player, "player.policeignore", "Police ignore player", {"SET_POLICE_IGNORE_PLAYER"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_POLICE_IGNORE_PLAYER(c.ped, f.on); });
        Toggle(C::Player, "player.invisible", "Invisible", {"SET_ENTITY_VISIBLE"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_VISIBLE(c.ped, !f.on); });
        Int(C::Player, "player.alpha", "Opacity", {"SET_ENTITY_ALPHA"}, 255, 0, 255, 15,
            [](Ctx& c, Feature& f) { A::SET_ENTITY_ALPHA(c.ped, f.i, false); });
        Toggle(C::Player, "player.noragdoll", "No ragdoll", {"SET_PED_CAN_RAGDOLL"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_PED_CAN_RAGDOLL(c.ped, !f.on); });
        Toggle(C::Player, "player.nodamage", "Cannot be damaged", {"SET_ENTITY_CAN_BE_DAMAGED"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_CAN_BE_DAMAGED(c.ped, !f.on); });
        Toggle(C::Player, "player.proofs", "All damage proofs", {"SET_ENTITY_PROOFS"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_PROOFS(c.ped, f.on ? 0x7FFFFFFF : 0, f.on); })
            .guess = true;  // VI takes a bit set here (GTA V took eight bools); which bit is which is not known
        Toggle(C::Player, "player.stamina", "Infinite stamina", {"_RESTORE_PED_STAMINA", "_GET_PED_MAX_STAMINA"}, Hold::Interval,
               [](Ctx& c, Feature& f) {
                   if (f.on) A::_RESTORE_PED_STAMINA(c.ped, A::_GET_PED_MAX_STAMINA(c.ped));
               });
        Float(C::Player, "player.moverate", "Move rate", {"SET_PED_MOVE_RATE_OVERRIDE"}, 1.0f, 0.2f, 5.0f, 0.1f,
              [](Ctx& c, Feature& f) { A::SET_PED_MOVE_RATE_OVERRIDE(c.ped, f.f); });
        Toggle(C::Player, "player.fastrun", "Hold move rate", {"SET_PED_MOVE_RATE_OVERRIDE"}, Hold::Frame,
               [this](Ctx& c, Feature& f) {
                   Feature* r = Find("player.moverate");
                   if (f.on && r) A::SET_PED_MOVE_RATE_OVERRIDE(c.ped, r->f);
               });
        Toggle(C::Player, "player.freeze", "Freeze position", {"FREEZE_ENTITY_POSITION"}, Hold::None,
               [](Ctx& c, Feature& f) { A::FREEZE_ENTITY_POSITION(c.ped, f.on); });
        Toggle(C::Player, "player.nogravity", "No gravity", {"SET_PED_GRAVITY"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_PED_GRAVITY(c.ped, !f.on); });
        Toggle(C::Player, "player.nocollision", "No collision", {"SET_ENTITY_COLLISION"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_COLLISION(c.ped, !f.on, false, false); })
            .checked = "2026-11-26: GET_ENTITY_COLLISION_DISABLED read 1 on, 0 off";  // VI added a second bool; both are set alike here
        Action(C::Player, "player.clean", "Clean blood and water", {"CLEAR_PED_BLOOD_DAMAGE", "CLEAR_PED_WETNESS"},
               [](Ctx& c, Feature&) {
                   A::CLEAR_PED_BLOOD_DAMAGE(c.ped);
                   A::CLEAR_PED_WETNESS(c.ped);
               });
        // Risky on the player while a script is driving it: in the game's first scene this killed the game in
        // 3 of 7 uses (runs 35, 36 and 45; a fatal write on an engine thread at image+0x2215C35), with either
        // value of the last flag. It is also what frees the ped from the scripted action there. Experimental.
        Action(C::Player, "player.stoptasks", "Stop current action (can crash in scripted scenes)", {"CLEAR_PED_TASKS_IMMEDIATELY"},
               [](Ctx& c, Feature&) { A::CLEAR_PED_TASKS_IMMEDIATELY(c.ped, false, false); }).guess = true;
        Action(C::Player, "player.suicide", "Suicide", {"SET_ENTITY_HEALTH"},
               [none](Ctx& c, Feature&) { A::SET_ENTITY_HEALTH(c.ped, 0, none, false, false); });

        Action(C::Player, "player.launch", "Launch upwards", {"SET_ENTITY_VELOCITY"},
               [](Ctx& c, Feature&) { A::SET_ENTITY_VELOCITY(c.ped, V(0, 0, 18.0f)); });
        Toggle(C::Player, "player.entitygravity", "No gravity (entity)", {"SET_ENTITY_HAS_GRAVITY"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_HAS_GRAVITY(c.ped, !f.on); });
        Int(C::Player, "player.accuracy", "Accuracy", {"SET_PED_ACCURACY"}, 100, 0, 100, 10,
            [](Ctx& c, Feature& f) { A::SET_PED_ACCURACY(c.ped, f.i); });
        Float(C::Player, "player.sweat", "Sweat", {"SET_PED_SWEAT"}, 0.0f, 0.0f, 100.0f, 10.0f,
              [](Ctx& c, Feature& f) { A::SET_PED_SWEAT(c.ped, f.f); });
        Action(C::Player, "player.extinguish", "Put out fire on player", {"STOP_ENTITY_FIRE"},
               [](Ctx& c, Feature&) { A::STOP_ENTITY_FIRE(c.ped, false, true); });
        Toggle(C::Player, "player.onlyplayerdamage", "Only damaged by player", {"SET_ENTITY_ONLY_DAMAGED_BY_PLAYER"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_ENTITY_ONLY_DAMAGED_BY_PLAYER(c.ped, f.on); });

        Action(C::Player, "player.model", "Change player model: model selected in SPAWN",
               {"SET_PLAYER_MODEL", "GET_PLAYER_INDEX", "REQUEST_MODEL", "HAS_MODEL_LOADED", "IS_MODEL_VALID", "SET_MODEL_AS_NO_LONGER_NEEDED"},
               [this](Ctx&, Feature&) {
                   ModelKey model = SelectedModel();
                   using shvi::invoke;
                   using shvi::sdk::EngineHash;
                   if (!model || !ModelQuery("IS_MODEL_VALID", model)) { Log("trainer: model not valid (models are 64-bit keys)"); return; }
                   invoke<void>(EngineHash("REQUEST_MODEL"), model, false);
                   for (int i = 0; i < 200 && !ModelQuery("HAS_MODEL_LOADED", model); ++i) shvi::wait(0);
                   if (ModelQuery("HAS_MODEL_LOADED", model)) invoke<void>(EngineHash("SET_PLAYER_MODEL"), A::GET_PLAYER_INDEX(), model, false);
                   invoke<void>(EngineHash("SET_MODEL_AS_NO_LONGER_NEEDED"), model);
               }).guess = true;  // GTA V's sequence; VI's extra flag arguments are left false

        Toggle(C::Player, "player.breath", "Unlimited breath underwater", {"SET_PED_MAX_TIME_UNDERWATER", "SET_PED_MAX_TIME_IN_WATER"}, Hold::Interval,
               [](Ctx& c, Feature& f) {
                   // seconds; scripts pass values of this order to lift the limit. Off restores a short default.
                   A::SET_PED_MAX_TIME_UNDERWATER(c.ped, f.on ? 100000.0f : 30.0f);
                   A::SET_PED_MAX_TIME_IN_WATER(c.ped, f.on ? 100000.0f : 30.0f);
               }).guess = true;  // the stock limits are not known, so "off" is an assumed 30 s
        Action(C::Player, "player.jump", "Jump", {"TASK_JUMP"}, [](Ctx& c, Feature&) { A::TASK_JUMP(c.ped, true); });
        Action(C::Player, "player.ability", "Activate special ability", {"_SPECIAL_ABILITY_SET_ACTIVATE"},
               [](Ctx& c, Feature&) { A::_SPECIAL_ABILITY_SET_ACTIVATE(c.ped, 0); });
        // The ability meter (types 0 and 1 are the only ones scripts use). Names read from the code, not yet
        // confirmed in game: experimental through their confidence.
        Action(C::Player, "player.abilitycharge", "Charge special ability", {"VI_CHARGE_SPECIAL_ABILITY"}, [](Ctx& c, Feature&) {
            A::VI_CHARGE_SPECIAL_ABILITY(c.ped, 0, 1.0f, false, false);  // the form scripts use
            A::VI_CHARGE_SPECIAL_ABILITY(c.ped, 1, 1.0f, false, false);
        });
        // The amount getter is not a 0..1 fraction (read 10.0 in game), so this charges on every interval.
        Toggle(C::Player, "player.abilityfull", "Keep special ability charged", {"VI_CHARGE_SPECIAL_ABILITY"}, Hold::Interval,
               [](Ctx& c, Feature& f) {
                   if (!f.on) return;
                   for (int t = 0; t < 2; ++t) A::VI_CHARGE_SPECIAL_ABILITY(c.ped, t, 1.0f, false, false);
               });
        Action(C::Player, "player.abilityreset", "Reset special ability", {"VI_RESET_PLAYER_SPECIAL_ABILITY"},
               [](Ctx& c, Feature&) { A::VI_RESET_PLAYER_SPECIAL_ABILITY(c.ped, 0); });
        Toggle(C::Player, "player.abilityoff", "Disable special ability", {"_SPECIAL_ABILITY_SET_DISABLED"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::_SPECIAL_ABILITY_SET_DISABLED(c.ped, 0, f.on); });
        Toggle(C::Player, "player.autowalk", "Auto-walk forward", {"SIMULATE_PLAYER_INPUT_GAIT", "GET_PLAYER_INDEX"}, Hold::Interval,
               [](Ctx&, Feature& f) {
                   // as most scripts call it: speed 1.0, a duration in ms, heading 0, both flags false
                   if (f.on) A::SIMULATE_PLAYER_INPUT_GAIT(A::GET_PLAYER_INDEX(), 1.0f, 1000, 0.0f, false, false);
               });

        // ============================================================ WEAPONS
        Toggle(C::Weapons, "weapon.allowinputs", "Allow restricted weapon controls", {"ENABLE_CONTROL_ACTION"}, Hold::Frame,
               [](Ctx& c, Feature& f) {
                   if (!f.on || c.menuOpen || c.inVehicle) return;
                   static const std::uint32_t actions[] = {
                       HashName32("INPUT_OPEN_WHEEL_MENU"), HashName32("INPUT_QUICK_EQUIP_ITEM"),
                       HashName32("INPUT_AIM"), HashName32("INPUT_ATTACK"),
                   };
                   for (auto action : actions) A::ENABLE_CONTROL_ACTION(0, action, false);
               }).guess = true;
        Toggle(C::Weapons, "weapon.infclip", "Infinite ammo (no reload)", {"SET_PED_INFINITE_AMMO_CLIP"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_PED_INFINITE_AMMO_CLIP(c.ped, f.on); });
        Action(C::Weapons, "weapon.refill", "Refill current weapon", {"_REFILL_AMMO_IN_CURRENT_PED_WEAPON"},
               [](Ctx& c, Feature&) { A::_REFILL_AMMO_IN_CURRENT_PED_WEAPON(c.ped); });
        Toggle(C::Weapons, "weapon.autorefill", "Keep current weapon full", {"_REFILL_AMMO_IN_CURRENT_PED_WEAPON"}, Hold::Interval,
               [](Ctx& c, Feature& f) {
                   if (f.on) A::_REFILL_AMMO_IN_CURRENT_PED_WEAPON(c.ped);
               });
        Action(C::Weapons, "weapon.fillclip", "Fill clip of best weapon",
               {"GET_BEST_PED_WEAPON", "GET_MAX_AMMO_IN_CLIP", "SET_AMMO_IN_CLIP"}, [](Ctx& c, Feature&) {
                   std::uint32_t w = A::GET_BEST_PED_WEAPON(c.ped, false, true);
                   if (w) A::SET_AMMO_IN_CLIP(c.ped, w, A::GET_MAX_AMMO_IN_CLIP(c.ped, w));
               });
        // 2.1.3: Z-ROX's weapon giving. The menu shows this row as the WEAPON SEARCH page; run from a command
        // or autorun step it logs the catalog. "weapon.givehash <hex>" in a command file gives one weapon.
        Action(C::Weapons, "weapon.search", "Search and give weapons",
               {"VI_WEAPON_CATALOG", "VI_WEAPON_NAME", "VI_GIVE_WEAPON", "VI_DRAW_WEAPON"}, [this](Ctx&, Feature&) {
                   LoadWeaponCatalog();
                   LogWeaponCatalog();
               });
        Toggle(C::Weapons, "weapon.showhidden", "Show hidden weapons in search", {"VI_WEAPON_CATALOG"}, Hold::None,
               [](Ctx&, Feature&) {});
        Choice(C::Weapons, "weapon.collection", "Give weapon collection", {"_GIVE_WEAPON_COLLECTION_TO_PED"}, kWeaponCollections,
               [this](Ctx& c, Feature& f) {
                   StopCollectionScan("trainer: loadout search stopped by a manual selection");
                   // scripts call it as (ped, collection, 0x066532DD "LoadOut")
                   std::uint32_t h = HashAt(kWeaponCollections, f.i);
                   if (h) A::_GIVE_WEAPON_COLLECTION_TO_PED(c.ped, h, 0x066532DDu);
               }).checked = "runs 47, 50 and 2026-11-26: the listed weapons change with each collection (1 to 4)";
        Action(C::Weapons, "weapon.bestcollection", "Apply largest loadout (replaces weapons)",
               {"_GIVE_WEAPON_COLLECTION_TO_PED", "HAS_PED_GOT_WEAPON"},
               [this](Ctx& c, Feature&) { StartCollectionScan(c.ped, 0); }).checked = "uses the collection grant tested in runs 47 and 50";
        Choice(C::Weapons, "weapon.equip", "Equip weapon", {"SET_CURRENT_PED_WEAPON"}, kWeapons, [](Ctx& c, Feature& f) {
            std::uint32_t h = HashAt(kWeapons, f.i);
            if (h) A::SET_CURRENT_PED_WEAPON(c.ped, h, true, 0, false, false, 4);
        });
        Action(C::Weapons, "weapon.give", "Find loadout for selected weapon",
               {"_GIVE_WEAPON_COLLECTION_TO_PED", "HAS_PED_GOT_WEAPON"}, [this](Ctx& c, Feature&) {
                   const std::uint32_t weapon = HashAt(kWeapons, Find("weapon.equip")->i);
                   if (weapon) StartCollectionScan(c.ped, weapon);
               }).checked = "uses the collection grant tested in runs 47 and 50";
        Action(C::Weapons, "weapon.cancelcollection", "Stop loadout search", {},
               [this](Ctx&, Feature&) { StopCollectionScan("trainer: loadout search canceled; current loadout retained"); });
        Choice(C::Weapons, "weapon.ammotype", "Ammo type", {}, kAmmoTypes, [](Ctx&, Feature&) {});
        // In game the native only raises the count and stops at the type's maximum: 0 -> 37 -> 60 took, 60 -> 10
        // did not, 250 gave 100. To lower, remove all ammo first.
        Int(C::Weapons, "weapon.setammo", "Raise ammo of that type to", {"SET_PED_AMMO_BY_TYPE"}, 250, 0, 9999, 50,
            [this](Ctx& c, Feature& f) {
                Feature* t = Find("weapon.ammotype");
                std::uint32_t h = t ? HashAt(kAmmoTypes, t->i) : 0;
                if (h) A::SET_PED_AMMO_BY_TYPE(c.ped, h, f.i, 0);
            })
            .checked = "2026-11-26: pistol ammo 0 -> 37 -> 60 by read-back; never lowers, capped at 100";
        Action(C::Weapons, "weapon.drop", "Drop current weapon", {"MAKE_PED_DROP_WEAPON"},
               [](Ctx& c, Feature&) { A::MAKE_PED_DROP_WEAPON(c.ped, true, 0, false, false); });
        Action(C::Weapons, "weapon.removeammo", "Remove all ammo", {"_REMOVE_ALL_PED_AMMO"},
               [](Ctx& c, Feature&) { A::_REMOVE_ALL_PED_AMMO(c.ped); })
            .checked = "2026-11-26: pistol 100 and a second type 12 -> none left by read-back";
        Toggle(C::Weapons, "weapon.hide", "Hide carried weapons", {"_HIDE_PED_WEAPONS"}, Hold::None,
               [](Ctx& c, Feature& f) {
                   if (f.on) A::_HIDE_PED_WEAPONS(c.ped, 2, true);
               });
        Toggle(C::Weapons, "weapon.keepdrop", "Keep weapons when dead", {"SET_PED_DROPS_WEAPONS_WHEN_DEAD"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_PED_DROPS_WEAPONS_WHEN_DEAD(c.ped, 0, !f.on); });

        // ============================================================ VEHICLE
        Action(C::Vehicle, "veh.repair", "Repair",
               {"SET_VEHICLE_FIXED", "SET_VEHICLE_ENGINE_HEALTH", "SET_VEHICLE_BODY_HEALTH", "SET_VEHICLE_PETROL_TANK_HEALTH"},
               [](Ctx& c, Feature&) {
                   if (!c.inVehicle) return;
                   A::SET_VEHICLE_FIXED(c.veh);
                   // VI healths are 0..1, not GTA V's 0..1000: an untouched vehicle read 1 / 1 / 1 in game (run 25).
                   A::SET_VEHICLE_ENGINE_HEALTH(c.veh, 1.0f);
                   A::SET_VEHICLE_BODY_HEALTH(c.veh, 1.0f);
                   A::SET_VEHICLE_PETROL_TANK_HEALTH(c.veh, 1.0f);
               });
        Action(C::Vehicle, "veh.clean", "Wash", {"SET_VEHICLE_DIRT_LEVEL"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::SET_VEHICLE_DIRT_LEVEL(c.veh, 0.0f);
        });
        Toggle(C::Vehicle, "veh.god", "Indestructible",
               {"SET_ENTITY_INVINCIBLE", "SET_VEHICLE_STRONG", "SET_VEHICLE_TYRES_CAN_BURST", "SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED"},
               Hold::Interval, [](Ctx& c, Feature& f) {
                   if (!c.inVehicle) return;
                   A::SET_ENTITY_INVINCIBLE(c.veh, f.on);
                   A::SET_VEHICLE_STRONG(c.veh, f.on);
                   A::SET_VEHICLE_TYRES_CAN_BURST(c.veh, !f.on);
                   A::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(c.veh, !f.on);
               });
        Toggle(C::Vehicle, "veh.autorepair", "Auto repair", {"SET_VEHICLE_FIXED", "GET_VEHICLE_ENGINE_HEALTH", "GET_VEHICLE_BODY_HEALTH"},
               Hold::Interval, [](Ctx& c, Feature& f) {
                   if (!f.on || !c.inVehicle) return;
                   if (A::GET_VEHICLE_ENGINE_HEALTH(c.veh) < 900.0f || A::GET_VEHICLE_BODY_HEALTH(c.veh) < 900.0f) A::SET_VEHICLE_FIXED(c.veh);
               });
        Toggle(C::Vehicle, "veh.engine", "Engine running", {"SET_VEHICLE_ENGINE_ON"}, Hold::None, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_ENGINE_ON(c.veh, f.on, true, false);
        });
        Float(C::Vehicle, "veh.boostspeed", "Boost speed (m/s)", {}, 40.0f, 5.0f, 150.0f, 5.0f, [](Ctx&, Feature&) {});
        Action(C::Vehicle, "veh.boost", "Boost", {"SET_VEHICLE_FORWARD_SPEED"}, [this](Ctx& c, Feature&) {
            Feature* s = Find("veh.boostspeed");
            if (c.inVehicle) A::SET_VEHICLE_FORWARD_SPEED(c.veh, s ? s->f : 40.0f, false);
        });
        Action(C::Vehicle, "veh.stop", "Stop dead", {"SET_VEHICLE_FORWARD_SPEED"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::SET_VEHICLE_FORWARD_SPEED(c.veh, 0.0f, false);
        });
        Action(C::Vehicle, "veh.flip", "Set on wheels", {"SET_VEHICLE_ON_GROUND_PROPERLY"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::SET_VEHICLE_ON_GROUND_PROPERLY(c.veh, true, 0, false);
        });
        ChoiceList(C::Vehicle, "veh.lights", "Lights", {"SET_VEHICLE_LIGHTS"}, {"Normal", "Off", "On", "On (3)"},
                   [](Ctx& c, Feature& f) {
                       if (c.inVehicle) A::SET_VEHICLE_LIGHTS(c.veh, f.i);
                   });
        ChoiceList(C::Vehicle, "veh.locks", "Door locks", {"SET_VEHICLE_DOORS_LOCKED"},
                   {"None", "Unlocked", "Locked", "Locked for player", "Locked (player inside)"}, [](Ctx& c, Feature& f) {
                       if (c.inVehicle) A::SET_VEHICLE_DOORS_LOCKED(c.veh, f.i);
                   });
        Action(C::Vehicle, "veh.opendoors", "Open all doors", {"SET_VEHICLE_DOOR_OPEN"}, [](Ctx& c, Feature&) {
            if (!c.inVehicle) return;
            for (int d = 0; d < 6; ++d) A::SET_VEHICLE_DOOR_OPEN(c.veh, d, false, true);
        });
        Action(C::Vehicle, "veh.closedoors", "Close all doors", {"SET_VEHICLE_DOORS_SHUT"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::SET_VEHICLE_DOORS_SHUT(c.veh, true);
        });
        Toggle(C::Vehicle, "veh.seatbelt", "Never fall off or fly out", {"SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE"}, Hold::Interval,
               [](Ctx& c, Feature& f) { A::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(c.ped, f.on ? 1 : 0); });
        Toggle(C::Vehicle, "veh.nogravity", "No gravity", {"SET_VEHICLE_GRAVITY"}, Hold::Interval, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_GRAVITY(c.veh, !f.on);
        });
        Toggle(C::Vehicle, "veh.invisible", "Invisible vehicle", {"SET_ENTITY_VISIBLE"}, Hold::Interval, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_ENTITY_VISIBLE(c.veh, !f.on);
        });
        Action(C::Vehicle, "veh.bursttyres", "Burst tyres", {"SET_VEHICLE_TYRE_BURST"}, [](Ctx& c, Feature&) {
            if (!c.inVehicle) return;
            for (int t = 0; t < 8; ++t) A::SET_VEHICLE_TYRE_BURST(c.veh, t, true, 1000.0f);
        });
        Action(C::Vehicle, "veh.warpnearest", "Enter nearest vehicle", {"SET_PED_INTO_VEHICLE", "GET_ENTITY_COORDS"},
               [](Ctx& c, Feature&) {
                   auto v = Nearby(c, SHVI_ENTITY_VEHICLE, 80.0f, true);
                   if (!v.empty()) A::SET_PED_INTO_VEHICLE(c.ped, v.front(), -1);
               });
        Action(C::Vehicle, "veh.explode", "Explode", {"EXPLODE_VEHICLE"}, [none](Ctx& c, Feature&) {
            if (c.inVehicle) A::EXPLODE_VEHICLE(c.veh, true, false, none);
        });
        Action(C::Vehicle, "veh.delete", "Delete", {"DELETE_VEHICLE", "SET_ENTITY_AS_MISSION_ENTITY"}, [](Ctx& c, Feature&) {
            if (!c.inVehicle) return;
            Ref v = c.veh;
            A::SET_ENTITY_AS_MISSION_ENTITY(v, true, true);
            A::DELETE_VEHICLE(shvi_p2u(&v));  // takes the address of the script's reference and clears it
        }).guess = true;  // the by-reference argument is assumed to be a pointer to the 16-byte reference

        Toggle(C::Vehicle, "veh.handbrake", "Handbrake", {"SET_VEHICLE_HANDBRAKE"}, Hold::Interval, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_HANDBRAKE(c.veh, f.on);
        });
        Toggle(C::Vehicle, "veh.interiorlight", "Interior light", {"SET_VEHICLE_INTERIORLIGHT"}, Hold::None, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_INTERIORLIGHT(c.veh, f.on);
        });
        Toggle(C::Vehicle, "veh.fullbeam", "Full beam", {"SET_VEHICLE_FULLBEAM"}, Hold::None, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_FULLBEAM(c.veh, f.on);
        });
        Toggle(C::Vehicle, "veh.hazards", "Hazard lights", {"SET_VEHICLE_INDICATOR_LIGHTS"}, Hold::None, [](Ctx& c, Feature& f) {
            if (!c.inVehicle) return;
            A::SET_VEHICLE_INDICATOR_LIGHTS(c.veh, false, f.on);
            A::SET_VEHICLE_INDICATOR_LIGHTS(c.veh, true, f.on);
        });
        Toggle(C::Vehicle, "veh.alarm", "Alarm", {"SET_VEHICLE_ALARM"}, Hold::None, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_ALARM(c.veh, f.on);
        });
        Toggle(C::Vehicle, "veh.burnout", "Burnout", {"SET_VEHICLE_BURNOUT"}, Hold::Interval, [](Ctx& c, Feature& f) {
            if (c.inVehicle) A::SET_VEHICLE_BURNOUT(c.veh, f.on);
        });
        Action(C::Vehicle, "veh.fixtyres", "Fix tyres", {"SET_VEHICLE_TYRE_FIXED"}, [](Ctx& c, Feature&) {
            if (!c.inVehicle) return;
            for (int t = 0; t < 8; ++t) A::SET_VEHICLE_TYRE_FIXED(c.veh, t);
        });
        Action(C::Vehicle, "veh.breakdoors", "Break off doors", {"SET_VEHICLE_DOOR_BROKEN"}, [](Ctx& c, Feature&) {
            if (!c.inVehicle) return;
            for (int d = 0; d < 6; ++d) A::SET_VEHICLE_DOOR_BROKEN(c.veh, d, false);
        });
        Float(C::Vehicle, "veh.power", "Engine power boost", {"SET_VEHICLE_CHEAT_POWER_INCREASE"}, 1.0f, 0.5f, 10.0f, 0.5f,
              [](Ctx& c, Feature& f) {
                  if (c.inVehicle) A::SET_VEHICLE_CHEAT_POWER_INCREASE(c.veh, f.f);
              });
        Float(C::Vehicle, "veh.maxspeed", "Top speed limit (m/s)", {"SET_VEHICLE_MAX_SPEED"}, 80.0f, 5.0f, 300.0f, 5.0f,
              [](Ctx& c, Feature& f) {
                  if (c.inVehicle) A::SET_VEHICLE_MAX_SPEED(c.veh, f.f);
              });
        Float(C::Vehicle, "veh.steerbias", "Steering bias", {"SET_VEHICLE_STEER_BIAS"}, 0.0f, -1.0f, 1.0f, 0.1f,
              [](Ctx& c, Feature& f) {
                  if (c.inVehicle) A::SET_VEHICLE_STEER_BIAS(c.veh, f.f);
              });
        Action(C::Vehicle, "veh.own", "Mark as owned, not stolen", {"SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER", "SET_VEHICLE_IS_STOLEN"},
               [](Ctx& c, Feature&) {
                   if (!c.inVehicle) return;
                   A::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(c.veh, true);
                   A::SET_VEHICLE_IS_STOLEN(c.veh, false);
               });
        // Upstream #11's "Replace Jason's personal vehicle" (same id, same flow), for the protagonist being played.
        auto& registration = Action(C::Vehicle, "veh.jasonpersonal", "Make current vehicle my personal vehicle", kPersonalNeeds,
               [this](Ctx& c, Feature&) { BeginRegistration(c, false); });
        registration.scriptCall = true;
        registration.checked = "Uses the main story vehicle service and confirms Jason's registered serial.";
        auto& status = Action(C::Vehicle, "veh.personalstatus", "Check my personal vehicle", kPersonalNeeds,
               [this](Ctx& c, Feature&) { BeginRegistration(c, true); });
        status.scriptCall = true;
        status.checked = "Read-only: the same lookups as the registration, without the garage grant.";
        Action(C::Vehicle, "veh.launch", "Launch upwards", {"SET_ENTITY_VELOCITY"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::SET_ENTITY_VELOCITY(c.veh, V(0, 0, 25.0f));
        });
        Action(C::Vehicle, "veh.extinguish", "Put out fire on vehicle", {"STOP_ENTITY_FIRE"}, [](Ctx& c, Feature&) {
            if (c.inVehicle) A::STOP_ENTITY_FIRE(c.veh, false, true);
        });

        // ============================================================ SPAWN
        // Creation is asynchronous in GTA VI (docs/NATIVEDB.md, section 7): the natives return a task, and
        // the entity shows up in its pool some frames later. Nothing here reads the task.
        Feature& model = ChoiceList(C::Spawn, "spawn.model", "Model (shvi\\trainer_models.txt)", {}, {"(list is empty)"}, [](Ctx&, Feature&) {});
        (void)model;
        Float(C::Spawn, "spawn.distance", "Distance ahead (m)", {}, 6.0f, 1.0f, 50.0f, 1.0f, [](Ctx&, Feature&) {});
        const char* vehicleExperiment = std::getenv("SHVI_EXPERIMENTAL_VEHICLE");
        const bool experimentalVehicle = vehicleExperiment && !std::strcmp(vehicleExperiment, "1");
        { Feature& vf = Action(C::Spawn, "spawn.vehicle", "Spawn vehicle: listed model", {"VI_CREATE_VEHICLE_ASYNC", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) { const ModelKey m = SelectedModel(); if (SpawnVehicle(c, m)) MaybeEnter(m); });
          vf.blocked = experimentalVehicle ? nullptr : "Enable the vehicle-spawn launcher for this Story Mode session";
          vf.scriptCall = true;
          // Vehicle has its own startup opt-in. Keep other guesses behind Settings.
          vf.guess = true;
          vf.checked = experimentalVehicle ? "Vehicle spawning explicitly enabled for this session" : nullptr; }
        { Feature& vf = Action(C::Spawn, "spawn.vehiclecopy", "Spawn vehicle: same model as mine or nearest",
               {"VI_CREATE_VEHICLE_ASYNC", "GET_ENTITY_MODEL", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) {
                   Ref src = c.veh;
                   if (!c.inVehicle) {
                       auto v = Nearby(c, SHVI_ENTITY_VEHICLE, 100.0f, true);
                       if (!v.empty()) src = v.front();
                   }
                   if (!Valid(src)) { Log("trainer: no vehicle to copy"); return; }
                   const ModelKey m = ModelOf(src);
                   if (SpawnVehicle(c, m)) MaybeEnter(m);
               });
          vf.blocked = experimentalVehicle ? nullptr : "Enable the vehicle-spawn launcher for this Story Mode session";
          vf.scriptCall = true;
          // Vehicle has its own startup opt-in. Keep other guesses behind Settings.
          vf.guess = true;
          vf.checked = experimentalVehicle ? "Vehicle spawning explicitly enabled for this session" : nullptr; }
        { std::vector<const char*> needs = {"VI_CREATE_VEHICLE_ASYNC", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING",
                                            "GET_ENTITY_MODEL", "SET_PED_INTO_VEHICLE"};
          needs.insert(needs.end(), kPersonalNeeds.begin(), kPersonalNeeds.end());
          Feature& vf = Action(C::Spawn, "spawn.personal", "Spawn vehicle as my personal vehicle", needs,
               [this](Ctx& c, Feature&) {
                   if (Valid(registrationVehicle_) || follow_.active) { Notify("Wait for the current personal vehicle request."); return; }
                   if (!PersonalTarget()) return;
                   const ModelKey model = SelectedModel();
                   if (SpawnVehicle(c, model)) StartFollowUp(model, true);
               });
          vf.blocked = experimentalVehicle ? nullptr : "Enable the vehicle-spawn launcher for this Story Mode session";
          vf.scriptCall = true;
          vf.guess = true;
          vf.checked = experimentalVehicle ? "Vehicle spawning explicitly enabled; registration as veh.jasonpersonal" : nullptr; }
        Toggle(C::Spawn, "spawn.enter", "Put me in spawned vehicles", {"SET_PED_INTO_VEHICLE", "GET_ENTITY_MODEL"}, Hold::None,
               [](Ctx&, Feature&) {});
        Action(C::Spawn, "spawn.collectvehicles", "Add nearby vehicle models to the list", {"GET_ENTITY_MODEL", "GET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) { CollectVehicleModels(c); });
        { Feature& sf = Action(C::Spawn, "spawn.ped", "Spawn ped: listed model", {"GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) { SpawnPed(c, SelectedModel()); }); sf.scriptCall = true; sf.checked = kSpawnChecked; }
        { Feature& sf = Action(C::Spawn, "spawn.pedcopy", "Spawn ped: same model as nearest",
               {"GET_ENTITY_MODEL", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) {
                   auto v = Nearby(c, SHVI_ENTITY_PED, 100.0f, true);
                   if (!v.empty()) SpawnPed(c, ModelOf(v.front()));
                   else Log("trainer: no ped to copy");
               }); sf.scriptCall = true; sf.checked = kSpawnChecked; }
        // Story characters ("persistent characters") have synchronous natives: no Task, so none of the async
        // spawn problems. Flow as in shipped scripts: handle by character hash, force the spawn, take the ped.
        // The names are the guide's (RDR2-style) and unverified: experimental through their confidence.
        Choice(C::Spawn, "spawn.character", "Story character", {"_CREATE_PERSISTENT_CHARACTER"}, kCharacters, [](Ctx&, Feature&) {});
        Action(C::Spawn, "spawn.charspawn", "Spawn that story character here",
               {"_CREATE_PERSISTENT_CHARACTER", "_FORCE_SPAWN_PERSCHAR", "_GET_PERSCHAR_PED_INDEX", "_IS_PERSISTENT_CHARACTER_VALID",
                "SET_ENTITY_COORDS", "GET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   std::uint32_t h = HashAt(kCharacters, Find("spawn.character")->i);
                   if (!h) { Log("trainer: no character selected"); return; }
                   char b[220];
                   Ref pc = A::_CREATE_PERSISTENT_CHARACTER(h);
                   bool valid = Valid(pc) && A::_IS_PERSISTENT_CHARACTER_VALID(pc);
                   std::snprintf(b, sizeof(b), "trainer: character 0x%08X -> handle %llX:%llX, valid %d", h, (unsigned long long)pc.lo,
                                 (unsigned long long)pc.hi, valid ? 1 : 0);
                   Log(b);
                   if (!valid) return;
                   Ref before = A::_GET_PERSCHAR_PED_INDEX(pc);
                   A::_FORCE_SPAWN_PERSCHAR(pc);
                   Ref ped = A::_GET_PERSCHAR_PED_INDEX(pc);
                   std::snprintf(b, sizeof(b), "trainer: character ped before the spawn %llX:%llX, after %llX:%llX", (unsigned long long)before.lo,
                                 (unsigned long long)before.hi, (unsigned long long)ped.lo, (unsigned long long)ped.hi);
                   Log(b);
                   lastCharacter_ = pc;
                   if (!Valid(ped)) return;
                   A::SET_ENTITY_COORDS(ped, Ahead(c), false, false, false, false, -1.0f);
                   lastSpawned_ = ped;
               });
        // A handle comes back only for characters whose definition is registered at that point of the game
        // (0x144FCD1C0); the others return zero. This lists which ones are, and whether they have a ped.
        Action(C::Spawn, "spawn.charlist", "Log which story characters are available",
               {"_CREATE_PERSISTENT_CHARACTER", "_GET_PERSCHAR_PED_INDEX", "_IS_PERSISTENT_CHARACTER_VALID"}, [this](Ctx&, Feature&) {
                   int ok = 0, n = 0;
                   for (const HashName& hn : kCharacters) {
                       ++n;
                       Ref pc = A::_CREATE_PERSISTENT_CHARACTER(hn.hash);
                       if (!Valid(pc)) continue;
                       ++ok;
                       Ref ped = A::_GET_PERSCHAR_PED_INDEX(pc);
                       char b[200];
                       std::snprintf(b, sizeof(b), "trainer: character %s (0x%08X): handle %llX:%llX valid %d, ped %s", hn.name, hn.hash,
                                     (unsigned long long)pc.lo, (unsigned long long)pc.hi, A::_IS_PERSISTENT_CHARACTER_VALID(pc) ? 1 : 0,
                                     Valid(ped) ? "exists" : "none");
                       Log(b);
                   }
                   char b[96];
                   std::snprintf(b, sizeof(b), "trainer: %d of %d story characters have a handle here", ok, n);
                   Log(b);
               });
        Action(C::Spawn, "spawn.charinfo", "Log the spawned character", {"_GET_PERSCHAR_PED_INDEX", "GET_ENTITY_COORDS", "GET_ENTITY_MODEL"},
               [this](Ctx& c, Feature&) {
                   char b[220];
                   Ref ped = Valid(lastCharacter_) ? A::_GET_PERSCHAR_PED_INDEX(lastCharacter_) : Ref{};
                   if (!Valid(ped)) { Log("trainer: character ped: none"); return; }
                   Vec3 q = A::GET_ENTITY_COORDS(ped, false), me = A::GET_ENTITY_COORDS(c.ped, false);
                   std::snprintf(b, sizeof(b), "trainer: character ped %llX:%llX model 0x%08X at %.1f %.1f %.1f, %.1f m from the player",
                                 (unsigned long long)ped.lo, (unsigned long long)ped.hi, A::GET_ENTITY_MODEL(ped), q.x, q.y, q.z,
                                 std::sqrt(Dist2(q, me)));
                   Log(b);
               });
        Action(C::Spawn, "spawn.charbring", "Bring the spawned character here", {"_GET_PERSCHAR_PED_INDEX", "SET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   Ref ped = Valid(lastCharacter_) ? A::_GET_PERSCHAR_PED_INDEX(lastCharacter_) : Ref{};
                   if (Valid(ped)) A::SET_ENTITY_COORDS(ped, Ahead(c), false, false, false, false, -1.0f);
               });
        Action(C::Spawn, "spawn.chardespawn", "Despawn the spawned character", {"_FORCE_DESPAWN_PERSCHAR"}, [this](Ctx&, Feature&) {
            if (Valid(lastCharacter_)) A::_FORCE_DESPAWN_PERSCHAR(lastCharacter_);
        });
        { Feature& sf = Action(C::Spawn, "spawn.clone", "Spawn ped: same model as player", {"GET_ENTITY_MODEL", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) { SpawnPed(c, ModelOf(c.ped)); }); sf.scriptCall = true; sf.checked = kSpawnChecked; }
        { Feature& sf = Action(C::Spawn, "spawn.object", "Spawn object: listed model", {"GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR"},
               [this](Ctx& c, Feature&) { SpawnObject(c, SelectedModel()); }); sf.scriptCall = true; sf.checked = kSpawnChecked; }
        { Feature& sf = Action(C::Spawn, "spawn.objectcopy", "Spawn object: same model as nearest", {"GET_ENTITY_MODEL", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR"},
               [this](Ctx& c, Feature&) {
                   auto v = Nearby(c, SHVI_ENTITY_OBJECT, 60.0f, true);
                   if (!v.empty()) SpawnObject(c, ModelOf(v.front()));
                   else Log("trainer: no object to copy");
               }); sf.scriptCall = true; sf.checked = kSpawnChecked; }
        Action(C::Spawn, "spawn.deletepeds", "Delete nearby peds", {"DELETE_PED", "SET_ENTITY_AS_MISSION_ENTITY", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            for (Ref p : Nearby(c, SHVI_ENTITY_PED, Find("world.radius")->f, true)) {
                A::SET_ENTITY_AS_MISSION_ENTITY(p, true, true);
                A::DELETE_PED(shvi_p2u(&p));
            }
        }).guess = true;
        Action(C::Spawn, "spawn.deletevehicles", "Delete nearby vehicles", {"DELETE_VEHICLE", "SET_ENTITY_AS_MISSION_ENTITY", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            for (Ref v : Nearby(c, SHVI_ENTITY_VEHICLE, Find("world.radius")->f, true)) {
                A::SET_ENTITY_AS_MISSION_ENTITY(v, true, true);
                A::DELETE_VEHICLE(shvi_p2u(&v));
            }
        }).guess = true;

        // ============================================================ TELEPORT
        Action(C::Teleport, "tp.waypoint", "To map waypoint",
               // Z-ROX's reader and height map (VI_GET_WAYPOINT, VI_GET_TERRAIN_HEIGHT) are used when
               // shvi_core binds them; IS_WAYPOINT_ACTIVE/_GET_WAYPOINT_COORDS are the fallback.
               {"REQUEST_COLLISION_AT_COORD", "GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", "SET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) { QueueWaypoint(c); }).guess = true;
        Action(C::Teleport, "tp.clearwaypoint", "Remove map waypoint", {"SET_WAYPOINT_OFF"}, [this](Ctx&, Feature&) {
            EndWaypoint("trainer: waypoint cleared");
            A::SET_WAYPOINT_OFF();
        });
        Float(C::Teleport, "tp.step", "Step (m)", {}, 5.0f, 1.0f, 500.0f, 1.0f, [](Ctx&, Feature&) {});
        Action(C::Teleport, "tp.forward", "Step forward", {"GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_COORDS", "SET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   float d = Find("tp.step")->f;
                   MoveTo(c, Add(A::GET_ENTITY_COORDS(c.Target(), true), Mul(A::GET_ENTITY_FORWARD_VECTOR(c.Target()), d)));
               });
        Action(C::Teleport, "tp.up", "Step up", {"GET_ENTITY_COORDS", "SET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            MoveTo(c, Add(A::GET_ENTITY_COORDS(c.Target(), true), V(0, 0, Find("tp.step")->f)));
        });
        Action(C::Teleport, "tp.down", "Step down", {"GET_ENTITY_COORDS", "SET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            MoveTo(c, Add(A::GET_ENTITY_COORDS(c.Target(), true), V(0, 0, -Find("tp.step")->f)));
        });
        Int(C::Teleport, "tp.slot", "Slot", {}, 1, 1, kSlots, 1, [](Ctx&, Feature&) {});
        Action(C::Teleport, "tp.save", "Save position to slot", {"GET_ENTITY_COORDS", "GET_ENTITY_HEADING"}, [this](Ctx& c, Feature&) {
            Slot& s = slots_[Find("tp.slot")->i - 1];
            s.pos = A::GET_ENTITY_COORDS(c.Target(), true);
            s.heading = A::GET_ENTITY_HEADING(c.Target());
            s.used = true;
        });
        Action(C::Teleport, "tp.load", "Go to slot", {"SET_ENTITY_COORDS", "GET_ENTITY_COORDS", "SET_ENTITY_HEADING"}, [this](Ctx& c, Feature&) {
            const Slot& s = slots_[Find("tp.slot")->i - 1];
            if (!s.used) { Log("trainer: slot is empty"); return; }
            TeleportTo(c, s.pos, s.heading);
        });
        Float(C::Teleport, "tp.x", "X", {}, 0.0f, -20000.0f, 20000.0f, 10.0f, [](Ctx&, Feature&) {});
        Float(C::Teleport, "tp.y", "Y", {}, 0.0f, -20000.0f, 20000.0f, 10.0f, [](Ctx&, Feature&) {});
        Float(C::Teleport, "tp.z", "Z", {}, 50.0f, -500.0f, 5000.0f, 5.0f, [](Ctx&, Feature&) {});
        Action(C::Teleport, "tp.go", "Go to X Y Z", {"SET_ENTITY_COORDS", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            TeleportTo(c, V(Find("tp.x")->f, Find("tp.y")->f, Find("tp.z")->f));
        });
        Action(C::Teleport, "tp.fill", "Copy current position to X Y Z", {"GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            Vec3 p = A::GET_ENTITY_COORDS(c.Target(), true);
            Find("tp.x")->f = p.x; Find("tp.y")->f = p.y; Find("tp.z")->f = p.z;
        });
        Action(C::Teleport, "tp.streamed", "Go to X Y Z (engine teleport, loads the area)", {"START_PLAYER_TELEPORT", "IS_PLAYER_TELEPORT_ACTIVE", "GET_PLAYER_INDEX", "GET_ENTITY_HEADING"},
               [this](Ctx& c, Feature&) {
                   StreamTeleport(c, V(Find("tp.x")->f, Find("tp.y")->f, Find("tp.z")->f));
               }).guess = true;  // six flags, their meaning is not known; all false
        Action(C::Teleport, "tp.streamedstop", "Cancel engine teleport", {"STOP_PLAYER_TELEPORT"}, [](Ctx&, Feature&) { A::STOP_PLAYER_TELEPORT(); });
        Float(C::Teleport, "tp.heading", "Heading (degrees)", {"SET_ENTITY_HEADING"}, 0.0f, 0.0f, 359.0f, 15.0f,
              [](Ctx& c, Feature& f) { A::SET_ENTITY_HEADING(c.Target(), f.f * kDegToRad); });  // radians on both sides: the getter is atan2 folded into [0, 2pi) (0x142084FA0), the setter wraps with pi and 2pi (0x143C27550)
        Toggle(C::Teleport, "tp.noclip", "No-clip (walk direction, frozen)", {"FREEZE_ENTITY_POSITION", "SET_ENTITY_COORDS", "GET_ENTITY_COORDS", "GET_GAMEPLAY_CAM_ROT"},
               Hold::Frame, [this](Ctx& c, Feature& f) {
                   Ref t = c.Target();
                   A::FREEZE_ENTITY_POSITION(t, f.on);
                   if (!f.on) return;
                   // glide along the camera direction at `tp.step` metres per second
                   Vec3 rot = A::GET_GAMEPLAY_CAM_ROT(2);
                   float yaw = rot.z * 0.0174532925f, pitch = rot.x * 0.0174532925f;
                   Vec3 dir = V(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
                   MoveTo(c, Add(A::GET_ENTITY_COORDS(t, true), Mul(dir, Find("tp.step")->f * c.dt * noclipInput_)));
               })
            .guess = true;  // camera rotation order 2 and the Euler convention are GTA V's

        // ============================================================ TIME
        Int(C::Time, "time.hour", "Hour", {"SET_CLOCK_TIME", "GET_CLOCK_MINUTES"}, 12, 0, 23, 1,
            [](Ctx&, Feature& f) { A::SET_CLOCK_TIME(f.i, A::GET_CLOCK_MINUTES(), 0, false); });
        Int(C::Time, "time.minute", "Minute", {"SET_CLOCK_TIME", "GET_CLOCK_HOURS"}, 0, 0, 59, 5,
            [](Ctx&, Feature& f) { A::SET_CLOCK_TIME(A::GET_CLOCK_HOURS(), f.i, 0, false); });
        Action(C::Time, "time.plus1", "Forward one hour", {"ADD_TO_CLOCK_TIME"}, [](Ctx&, Feature&) { A::ADD_TO_CLOCK_TIME(1, 0, 0); });
        Action(C::Time, "time.minus1", "Back one hour", {"SET_CLOCK_TIME", "GET_CLOCK_HOURS", "GET_CLOCK_MINUTES"}, [](Ctx&, Feature&) {
            A::SET_CLOCK_TIME((A::GET_CLOCK_HOURS() + 23) % 24, A::GET_CLOCK_MINUTES(), 0, false);
        });
        ChoiceList(C::Time, "time.preset", "Preset", {"SET_CLOCK_TIME"}, {"Dawn 06:00", "Morning 09:00", "Noon 12:00", "Afternoon 16:00", "Dusk 19:30", "Midnight 00:00"},
                   [](Ctx&, Feature& f) {
                       static const int hm[][2] = {{6, 0}, {9, 0}, {12, 0}, {16, 0}, {19, 30}, {0, 0}};
                       A::SET_CLOCK_TIME(hm[f.i][0], hm[f.i][1], 0, false);
                   });
        Toggle(C::Time, "time.pause", "Freeze clock", {"PAUSE_CLOCK"}, Hold::Interval,
               [](Ctx&, Feature& f) { A::PAUSE_CLOCK(f.on, false); });
        Float(C::Time, "time.scale", "Game speed", {"SET_TIME_SCALE"}, 1.0f, 0.05f, 1.0f, 0.05f,
              [](Ctx&, Feature& f) { A::SET_TIME_SCALE(f.f); });
        Toggle(C::Time, "time.holdscale", "Hold game speed", {"SET_TIME_SCALE"}, Hold::Frame, [this](Ctx&, Feature& f) {
            A::SET_TIME_SCALE(f.on ? Find("time.scale")->f : 1.0f);
        });
        Toggle(C::Time, "time.sync", "Follow system clock", {"SET_CLOCK_TIME"}, Hold::Interval, [](Ctx&, Feature& f) {
            if (!f.on) return;
            std::time_t t = std::time(nullptr);
            std::tm lt{};
#if defined(_WIN32)
            localtime_s(&lt, &t);
#else
            localtime_r(&t, &lt);
#endif
            A::SET_CLOCK_TIME(lt.tm_hour, lt.tm_min, lt.tm_sec, false);
        });

        // ============================================================ WEATHER
        Choice(C::Weather, "weather.type", "Weather", {"SET_WEATHER_TYPE"}, kWeatherTypes, [](Ctx&, Feature& f) {
            // (hash, bool, bool, bool, transition seconds, bool, bool). (h, 1, 1, 0, 0, 0, 1) is the form scripts use most
            // (34 of 55 literal call sites); the earlier (1, 0, 1, 0, 0, 0) had no readable effect in game (run 33).
            std::uint32_t h = HashAt(kWeatherTypes, f.i);
            if (h) A::SET_WEATHER_TYPE(h, true, true, false, 0.0f, false, true);
        }).checked = "2026-11-26: each type gives its own weather read-back (SUNNY 0x57F53C65, OVERCAST 0x5EBC0DF0, FOG 0x9033FF87)";
        // The getter reports a different hash than the one set (above): it names the weather the game resolves to.
        Toggle(C::Weather, "weather.hold", "Hold selected weather", {"SET_WEATHER_TYPE"}, Hold::Interval, [this](Ctx&, Feature& f) {
            std::uint32_t h = HashAt(kWeatherTypes, Find("weather.type")->i);
            if (f.on && h) A::SET_WEATHER_TYPE(h, true, true, false, 0.0f, false, true);
        }).checked = "2026-11-26: same call as Weather, re-applied";
        Action(C::Weather, "weather.random", "Random weather", {"SET_RANDOM_WEATHER_TYPE"}, [](Ctx&, Feature&) { A::SET_RANDOM_WEATHER_TYPE(false, false); });
        Action(C::Weather, "weather.clear", "Clear weather override", {"CLEAR_OVERRIDE_WEATHER", "CLEAR_WEATHER_TYPE_PERSIST"}, [](Ctx&, Feature&) {
            A::CLEAR_OVERRIDE_WEATHER();
            A::CLEAR_WEATHER_TYPE_PERSIST();
        });
        Float(C::Weather, "weather.rain", "Rain level", {"SET_RAIN"}, 0.0f, 0.0f, 1.0f, 0.1f, [](Ctx&, Feature& f) { A::SET_RAIN(f.f); }).guess = true;  // no readable effect in game: GET_RAIN_LEVEL stayed 0 for 36 s (runs 33, 52)
        Float(C::Weather, "weather.wind", "Wind speed", {"SET_WIND_SPEED"}, 0.0f, 0.0f, 12.0f, 0.5f, [](Ctx&, Feature& f) { A::SET_WIND_SPEED(f.f); }).guess = true;  // no readable effect in game: GET_WIND_SPEED kept its own slow drift (runs 33, 52)
        Float(C::Weather, "weather.winddir", "Wind direction", {"SET_WIND_DIRECTION"}, 0.0f, 0.0f, 6.28f, 0.2f, [](Ctx&, Feature& f) { A::SET_WIND_DIRECTION(f.f); });

        // ============================================================ WORLD
        Float(C::World, "world.traffic", "Traffic density", {}, 1.0f, 0.0f, 3.0f, 0.1f, [](Ctx&, Feature&) {});
        Toggle(C::World, "world.holdtraffic", "Apply traffic density",
               {"SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", "SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", "SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"},
               Hold::Frame, [this](Ctx&, Feature& f) {
                   if (!f.on) return;
                   float d = Find("world.traffic")->f;
                   A::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(d);
                   A::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(d);
                   A::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(d);
               });
        Float(C::World, "world.peds", "Pedestrian density", {}, 1.0f, 0.0f, 3.0f, 0.1f, [](Ctx&, Feature&) {});
        Toggle(C::World, "world.holdpeds", "Apply pedestrian density",
               {"SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", "SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME"}, Hold::Frame,
               [this](Ctx&, Feature& f) {
                   if (!f.on) return;
                   float d = Find("world.peds")->f;
                   A::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(d);
                   A::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(d);
               });
        Toggle(C::World, "world.flee", "Everyone flees from player", {"SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME"}, Hold::Frame,
               [](Ctx& c, Feature& f) {
                   if (f.on) A::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(c.ped);
               });
        Toggle(C::World, "world.holdambient", "Apply pedestrian density to ambient peds too", {"_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME"}, Hold::Frame,
               [this](Ctx&, Feature& f) {
                   if (f.on) A::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(Find("world.peds")->f);
               });
        Float(C::World, "world.radius", "Radius (m)", {}, 30.0f, 5.0f, 300.0f, 5.0f, [](Ctx&, Feature&) {});
        Action(C::World, "world.cleararea", "Clear area", {"CLEAR_AREA", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            // The last argument is a bit mask of what to clear (0x145A9A300 hands it to the query): 0 clears nothing
            // (runs 33, 52). 0x0B5C0583 is the mask shipped scripts pass most often (44 of 150 literal call sites).
            A::CLEAR_AREA(A::GET_ENTITY_COORDS(c.ped, true), Find("world.radius")->f, 0x0B5C0583);
        });  // confirmed in game with this mask (run 54: 4 vehicles within 80 m -> 0); what each bit clears is not known
        Action(C::World, "world.killpeds", "Kill nearby pedestrians", {"SET_ENTITY_HEALTH", "GET_ENTITY_COORDS"}, [this, none](Ctx& c, Feature&) {
            for (const Ref& p : Nearby(c, SHVI_ENTITY_PED, Find("world.radius")->f, true)) A::SET_ENTITY_HEALTH(p, 0, none, false, false);
        });
        // Deleting takes the address of a 16-byte reference and clears it (0x144AB70F0). The player's own
        // vehicle was not removed in run 55; these work on the entities around the player instead.
        Action(C::World, "world.deletevehicles", "Delete nearby vehicles", {"DELETE_VEHICLE", "SET_ENTITY_AS_MISSION_ENTITY", "GET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   int n = 0;
                   for (Ref v : Nearby(c, SHVI_ENTITY_VEHICLE, Find("world.radius")->f, true)) {
                       A::SET_ENTITY_AS_MISSION_ENTITY(v, true, true);
                       A::DELETE_VEHICLE(shvi_p2u(&v));
                       ++n;
                   }
                   char b[80];
                   std::snprintf(b, sizeof(b), "trainer: asked to delete %d vehicles", n);
                   Log(b);
               }).guess = true;  // no effect in game (run 56: 4 asked, 4 still there); the engine's delete may want a script that owns the entity
        { Feature& df = Action(C::World, "world.deletepeds", "Delete nearby pedestrians", {"DELETE_PED", "SET_ENTITY_AS_MISSION_ENTITY", "GET_ENTITY_COORDS"},
               [this](Ctx& c, Feature&) {
                   int n = 0;
                   for (Ref p : Nearby(c, SHVI_ENTITY_PED, Find("world.radius")->f, true)) {
                       A::SET_ENTITY_AS_MISSION_ENTITY(p, true, true);
                       A::DELETE_PED(shvi_p2u(&p));
                       ++n;
                   }
                   char b[80];
                   std::snprintf(b, sizeof(b), "trainer: asked to delete %d pedestrians", n);
                   Log(b);
               });
          df.blocked = "faulted 56 times on 92 pedestrians and then crashed the game (run 56)"; }
        Action(C::World, "world.freezepeds", "Stop nearby pedestrians", {"CLEAR_PED_TASKS_IMMEDIATELY", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            for (const Ref& p : Nearby(c, SHVI_ENTITY_PED, Find("world.radius")->f, true)) A::CLEAR_PED_TASKS_IMMEDIATELY(p, false, false);
        });
        Action(C::World, "world.explodevehicles", "Explode nearby vehicles", {"EXPLODE_VEHICLE", "GET_ENTITY_COORDS"}, [this, none](Ctx& c, Feature&) {
            for (const Ref& v : Nearby(c, SHVI_ENTITY_VEHICLE, Find("world.radius")->f, true)) A::EXPLODE_VEHICLE(v, true, false, none);
        });
        Action(C::World, "world.repairvehicles", "Repair nearby vehicles", {"SET_VEHICLE_FIXED", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            for (const Ref& v : Nearby(c, SHVI_ENTITY_VEHICLE, Find("world.radius")->f, false)) A::SET_VEHICLE_FIXED(v);
        });
        Action(C::World, "world.launchvehicles", "Launch nearby vehicles", {"SET_ENTITY_VELOCITY", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            for (const Ref& v : Nearby(c, SHVI_ENTITY_VEHICLE, Find("world.radius")->f, true)) A::SET_ENTITY_VELOCITY(v, V(0, 0, 25.0f));
        });
        Int(C::World, "world.explosiontype", "Explosion type", {}, 0, 0, 80, 1, [](Ctx&, Feature&) {});
        Action(C::World, "world.explosion", "Explosion ahead", {"ADD_EXPLOSION", "GET_ENTITY_COORDS", "GET_ENTITY_FORWARD_VECTOR"},
               [this](Ctx& c, Feature&) {
                   Vec3 p = Add(A::GET_ENTITY_COORDS(c.ped, true), Mul(A::GET_ENTITY_FORWARD_VECTOR(c.ped), 12.0f));
                   A::ADD_EXPLOSION(p, Find("world.explosiontype")->i, 1.0f, true, false, 1.0f);
               });
        ChoiceList(C::World, "world.gravity", "Gravity level", {"SET_GRAVITY_LEVEL"}, {"Normal", "Low", "Very low", "None"},
                   [](Ctx&, Feature& f) { A::SET_GRAVITY_LEVEL(f.i); });
        Toggle(C::World, "world.pause", "Pause game", {"SET_GAME_PAUSED"}, Hold::None, [](Ctx&, Feature& f) { A::SET_GAME_PAUSED(f.on); });

        Action(C::World, "world.stopfires", "Put out fires nearby", {"STOP_FIRE_IN_RANGE", "GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            A::STOP_FIRE_IN_RANGE(A::GET_ENTITY_COORDS(c.ped, true), Find("world.radius")->f);
        });
        Toggle(C::World, "world.nocops", "No random police", {"SET_CREATE_RANDOM_COPS"}, Hold::Interval,
               [](Ctx&, Feature& f) { A::SET_CREATE_RANDOM_COPS(!f.on); });
        Toggle(C::World, "world.notrains", "No random trains", {"SET_RANDOM_TRAINS"}, Hold::Interval,
               [](Ctx&, Feature& f) { A::SET_RANDOM_TRAINS(!f.on); });
        Toggle(C::World, "world.noboats", "No random boats", {"SET_RANDOM_BOATS"}, Hold::Interval,
               [](Ctx&, Feature& f) { A::SET_RANDOM_BOATS(!f.on); });

        // ============================================================ MISC
        Float(C::Misc, "misc.camshake", "Camera shake", {"SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE"}, 0.0f, 0.0f, 5.0f, 0.25f,
              [](Ctx&, Feature& f) { A::SET_GAMEPLAY_CAM_SHAKE_AMPLITUDE(f.f); });
        Action(C::Misc, "misc.stopshake", "Stop camera shake", {"STOP_GAMEPLAY_CAM_SHAKING"},
               [](Ctx&, Feature&) { A::STOP_GAMEPLAY_CAM_SHAKING(true); });
        Action(C::Misc, "misc.clearfx", "Clear screen effects", {"ANIMPOSTFX_STOP_ALL", "CLEAR_TIMECYCLE_MODIFIER"}, [](Ctx&, Feature&) {
            A::ANIMPOSTFX_STOP_ALL();
            A::CLEAR_TIMECYCLE_MODIFIER();
        });
        Float(C::Misc, "misc.tcstrength", "Colour filter strength", {"SET_TIMECYCLE_MODIFIER_STRENGTH"}, 1.0f, 0.0f, 2.0f, 0.1f,
              [](Ctx&, Feature& f) { A::SET_TIMECYCLE_MODIFIER_STRENGTH(f.f); });
        Action(C::Misc, "misc.radionext", "Next radio station", {"SKIP_RADIO_FORWARD"}, [](Ctx&, Feature&) { A::SKIP_RADIO_FORWARD(); });
        Action(C::Misc, "misc.logpos", "Log position", {"GET_ENTITY_COORDS", "GET_ENTITY_HEADING"}, [](Ctx& c, Feature&) {
            Vec3 p = A::GET_ENTITY_COORDS(c.Target(), true);
            char b[128];
            std::snprintf(b, sizeof(b), "trainer: position %.3f, %.3f, %.3f heading %.1f deg", p.x, p.y, p.z, A::GET_ENTITY_HEADING(c.Target()) * kRadToDeg);
            Log(b);
        });
        Action(C::Misc, "misc.logmodel", "Log model of player and vehicle", {"GET_ENTITY_MODEL"}, [](Ctx& c, Feature&) {
            char b[128];
            std::snprintf(b, sizeof(b), "trainer: ped model 0x%llX, vehicle model 0x%llX (64-bit keys: use these in trainer_models.txt)",
                          static_cast<unsigned long long>(ModelOf(c.ped)), static_cast<unsigned long long>(c.inVehicle ? ModelOf(c.veh) : 0));
            Log(b);
        });
        Action(C::Misc, "misc.character", "Log current character", {"VI_GET_PLAYER_CHARACTER_HASH", "GET_PLAYER_INDEX"}, [](Ctx&, Feature&) {
            std::uint32_t h = static_cast<std::uint32_t>(A::VI_GET_PLAYER_CHARACTER_HASH(A::GET_PLAYER_INDEX()));
            const char* who = h == HashName32("jason") ? "jason" : h == HashName32("lucia") ? "lucia" : "other";
            char b[96];
            std::snprintf(b, sizeof(b), "trainer: playing as %s (0x%08X)", who, h);
            Log(b);
        });
        // Read-only: logs what the getters return, each only if its native is bound. For checking names in a run.
        Action(C::Misc, "misc.probe", "Log a read-only probe of the player", {"GET_ENTITY_COORDS"}, [this](Ctx& c, Feature&) {
            auto has = [this](const char* n) { return exists_(n); };
            char b[256];
            Vec3 p = A::GET_ENTITY_COORDS(c.ped, true);
            std::snprintf(b, sizeof(b), "trainer: probe pos %.2f %.2f %.2f", p.x, p.y, p.z);
            Log(b);
            if (has("GET_ENTITY_HEALTH") && has("GET_ENTITY_MAX_HEALTH")) {
                std::snprintf(b, sizeof(b), "trainer: probe health %d / %d", A::GET_ENTITY_HEALTH(c.ped), A::GET_ENTITY_MAX_HEALTH(c.ped, false));
                Log(b);
            }
            if (has("VI_GET_SECONDARY_PLAYER_PED")) {
                Ref o = A::VI_GET_SECONDARY_PLAYER_PED();
                if (!Valid(o)) Log("trainer: probe second character: none");
                else {
                    Vec3 q = A::GET_ENTITY_COORDS(o, false);
                    std::snprintf(b, sizeof(b), "trainer: probe second character: %s the player ped, model 0x%08X, at %.1f %.1f %.1f",
                                  (o.lo == c.ped.lo && o.hi == c.ped.hi) ? "IS" : "is NOT", has("GET_ENTITY_MODEL") ? A::GET_ENTITY_MODEL(o) : 0, q.x, q.y, q.z);
                    Log(b);
                }
            }
            if (has("VI_GET_PLAYER_SPECIAL_ABILITY_AMOUNT") && has("IS_SPECIAL_ABILITY_ACTIVE") && has("IS_SPECIAL_ABILITY_ENABLED")) {
                std::snprintf(b, sizeof(b), "trainer: probe ability 0: amount %.3f enabled %d active %d | ability 1: amount %.3f enabled %d active %d",
                              A::VI_GET_PLAYER_SPECIAL_ABILITY_AMOUNT(c.ped, 0), A::IS_SPECIAL_ABILITY_ENABLED(c.ped, 0) ? 1 : 0,
                              A::IS_SPECIAL_ABILITY_ACTIVE(c.ped, 0) ? 1 : 0, A::VI_GET_PLAYER_SPECIAL_ABILITY_AMOUNT(c.ped, 1),
                              A::IS_SPECIAL_ABILITY_ENABLED(c.ped, 1) ? 1 : 0, A::IS_SPECIAL_ABILITY_ACTIVE(c.ped, 1) ? 1 : 0);
                Log(b);
            }
            if (has("VI_GET_PLAYER_CHARACTER_HASH")) {
                std::snprintf(b, sizeof(b), "trainer: probe player character 0x%08X, player model 0x%08X", A::VI_GET_PLAYER_CHARACTER_HASH(0),
                              has("GET_ENTITY_MODEL") ? A::GET_ENTITY_MODEL(c.ped) : 0);
                Log(b);
            }
            if (has("GET_PLAYER_WANTED_LEVEL")) {
                std::snprintf(b, sizeof(b), "trainer: probe wanted level %d", A::GET_PLAYER_WANTED_LEVEL(c.ped));
                Log(b);
            }
            if (has("GET_CLOCK_HOURS") && has("GET_CLOCK_MINUTES")) {
                std::snprintf(b, sizeof(b), "trainer: probe clock %02d:%02d", A::GET_CLOCK_HOURS(), A::GET_CLOCK_MINUTES());
                Log(b);
            }
            if (has("GET_ENTITY_HEADING") && has("GET_ENTITY_SPEED")) {
                float hd = A::GET_ENTITY_HEADING(c.ped);
                std::snprintf(b, sizeof(b), "trainer: probe heading %.3f rad (%.1f deg) speed %.2f", hd, hd * kRadToDeg, A::GET_ENTITY_SPEED(c.ped));
                Log(b);
            }
            if (has("GET_ENTITY_FORWARD_VECTOR")) {
                Vec3 f = A::GET_ENTITY_FORWARD_VECTOR(c.ped);
                std::snprintf(b, sizeof(b), "trainer: probe forward %.3f %.3f %.3f (length %.3f)", f.x, f.y, f.z, std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z));
                Log(b);
            }
            if (has("GET_ENTITY_MODEL")) {
                std::snprintf(b, sizeof(b), "trainer: probe ped model 0x%08X", A::GET_ENTITY_MODEL(c.ped));
                Log(b);
            }
            if (has("GET_PLAYER_INDEX")) {
                int idx = A::GET_PLAYER_INDEX();
                std::snprintf(b, sizeof(b), "trainer: probe player index %d", idx);
                Log(b);
                if (has("VI_GET_PLAYER_CHARACTER_HASH")) {
                    std::uint32_t h = static_cast<std::uint32_t>(A::VI_GET_PLAYER_CHARACTER_HASH(idx));
                    std::snprintf(b, sizeof(b), "trainer: probe character 0x%08X (%s)", h, h == HashName32("jason") ? "jason" : h == HashName32("lucia") ? "lucia" : "other");
                    Log(b);
                }
                if (has("GET_PLAYER_PED")) {
                    Ref pp = A::GET_PLAYER_PED(idx);
                    std::snprintf(b, sizeof(b), "trainer: probe GET_PLAYER_PED(index) %s PLAYER_PED_ID()", Same(pp, c.ped) ? "==" : "!=");
                    Log(b);
                }
            }
            if (has("VI_GET_PED_VITAL") && has("VI_GET_PED_VITAL_MAX"))
                for (int i = 0; i < kVitals; ++i) {
                    std::snprintf(b, sizeof(b), "trainer: probe vital %d = %.1f / %.1f", i, A::VI_GET_PED_VITAL(c.ped, i), A::VI_GET_PED_VITAL_MAX(c.ped, i));
                    Log(b);
                }
            if (has("IS_PED_IN_ANY_VEHICLE") && has("IS_PED_ON_FOOT") && has("IS_ENTITY_DEAD")) {
                std::snprintf(b, sizeof(b), "trainer: probe in vehicle %d, on foot %d, dead %d", A::IS_PED_IN_ANY_VEHICLE(c.ped, false, false, true) ? 1 : 0,
                              A::IS_PED_ON_FOOT(c.ped) ? 1 : 0, A::IS_ENTITY_DEAD(c.ped) ? 1 : 0);
                Log(b);
            }
            if (c.inVehicle && has("GET_ENTITY_SPEED")) {
                Vec3 vp = A::GET_ENTITY_COORDS(c.veh, false);
                std::snprintf(b, sizeof(b), "trainer: probe vehicle model 0x%08X at %.1f %.1f %.1f speed %.2f, engine %.0f body %.0f tank %.0f",
                              has("GET_ENTITY_MODEL") ? A::GET_ENTITY_MODEL(c.veh) : 0, vp.x, vp.y, vp.z, A::GET_ENTITY_SPEED(c.veh),
                              has("GET_VEHICLE_ENGINE_HEALTH") ? A::GET_VEHICLE_ENGINE_HEALTH(c.veh) : -1.0f,
                              has("GET_VEHICLE_BODY_HEALTH") ? A::GET_VEHICLE_BODY_HEALTH(c.veh) : -1.0f,
                              has("GET_VEHICLE_PETROL_TANK_HEALTH") ? A::GET_VEHICLE_PETROL_TANK_HEALTH(c.veh) : -1.0f);
                Log(b);
                if (has("GET_VEHICLE_DOOR_LOCK_STATUS") && has("IS_ENTITY_VISIBLE") && has("IS_ENTITY_DEAD")) {
                    std::snprintf(b, sizeof(b), "trainer: probe vehicle state lock %d visible %d dead %d", A::GET_VEHICLE_DOOR_LOCK_STATUS(c.veh),
                                  A::IS_ENTITY_VISIBLE(c.veh) ? 1 : 0, A::IS_ENTITY_DEAD(c.veh) ? 1 : 0);
                    Log(b);
                }
            } else {
                auto near = Nearby(c, SHVI_ENTITY_VEHICLE, 80.0f, true);
                auto nearPeds = Nearby(c, SHVI_ENTITY_PED, 80.0f, true);
                std::snprintf(b, sizeof(b), "trainer: probe not in a vehicle; %zu vehicles and %zu peds within 80 m", near.size(), nearPeds.size());
                Log(b);
            }
            if (has("IS_ENTITY_VISIBLE") && has("GET_ENTITY_ALPHA") && has("GET_ENTITY_COLLISION_DISABLED") && has("GET_ENTITY_CAN_BE_DAMAGED") &&
                has("GET_PED_ACCURACY")) {
                std::snprintf(b, sizeof(b), "trainer: probe state visible %d alpha %d collision-off %d can-be-damaged %d accuracy %d on-fire %d",
                              A::IS_ENTITY_VISIBLE(c.ped) ? 1 : 0, A::GET_ENTITY_ALPHA(c.ped), A::GET_ENTITY_COLLISION_DISABLED(c.ped) ? 1 : 0,
                              A::GET_ENTITY_CAN_BE_DAMAGED(c.ped) ? 1 : 0, A::GET_PED_ACCURACY(c.ped),
                              has("IS_ENTITY_ON_FIRE") && A::IS_ENTITY_ON_FIRE(c.ped) ? 1 : 0);
                Log(b);
            }
            if (has("GET_RAIN_LEVEL") && has("GET_WIND_SPEED") && has("GET_CLOCK_MINUTES") && has("GET_NEXT_WEATHER_TYPE_HASH_NAME") &&
                has("GET_PREV_WEATHER_TYPE_HASH_NAME")) {
                std::snprintf(b, sizeof(b), "trainer: probe world rain %.2f wind %.2f minutes %d weather prev 0x%08X next 0x%08X snow %.2f",
                              A::GET_RAIN_LEVEL(), A::GET_WIND_SPEED(), A::GET_CLOCK_MINUTES(), A::GET_PREV_WEATHER_TYPE_HASH_NAME(),
                              A::GET_NEXT_WEATHER_TYPE_HASH_NAME(), has("GET_SNOW_LEVEL") ? A::GET_SNOW_LEVEL() : -1.0f);
                Log(b);
            }
            if (has("GET_BEST_PED_WEAPON") && has("HAS_PED_GOT_WEAPON") && has("IS_PED_ARMED")) {
                int have = 0;
                std::uint32_t first = 0;
                for (const HashName& w : kWeapons)
                    if (A::HAS_PED_GOT_WEAPON(c.ped, w.hash, 0, false)) {
                        if (!have) first = w.hash;
                        ++have;
                    }
                std::snprintf(b, sizeof(b), "trainer: probe weapons best 0x%08X, has %d of %zu listed (first 0x%08X), armed %d",
                              A::GET_BEST_PED_WEAPON(c.ped, false, true), have, std::size(kWeapons), first, A::IS_PED_ARMED(c.ped, 7) ? 1 : 0);
                Log(b);
            }
            if (has("GET_GAMEPLAY_CAM_COORD") && has("GET_GAMEPLAY_CAM_FOV")) {
                Vec3 cam = A::GET_GAMEPLAY_CAM_COORD();
                std::snprintf(b, sizeof(b), "trainer: probe camera %.2f %.2f %.2f fov %.1f", cam.x, cam.y, cam.z, A::GET_GAMEPLAY_CAM_FOV());
                Log(b);
            }
            if (has("GET_FRAME_COUNT") && has("GET_GAME_TIMER") && has("GET_FRAME_TIME")) {
                std::snprintf(b, sizeof(b), "trainer: probe frame %d, game timer %d ms, frame time %.4f s", A::GET_FRAME_COUNT(), A::GET_GAME_TIMER(), A::GET_FRAME_TIME());
                Log(b);
            }
            if (has("IS_WAYPOINT_ACTIVE") && has("GET_MAX_WANTED_LEVEL") && has("IS_SCREEN_FADED_IN")) {
                std::snprintf(b, sizeof(b), "trainer: probe waypoint %d, max wanted %d, screen faded in %d", A::IS_WAYPOINT_ACTIVE() ? 1 : 0, A::GET_MAX_WANTED_LEVEL(),
                              A::IS_SCREEN_FADED_IN() ? 1 : 0);
                Log(b);
            }
            if (has("_GET_PED_STAMINA") && has("_GET_PED_MAX_STAMINA")) {
                std::snprintf(b, sizeof(b), "trainer: probe stamina %.1f / %.1f", A::_GET_PED_STAMINA(c.ped), A::_GET_PED_MAX_STAMINA(c.ped));
                Log(b);
            }
            // Read-backs for the experimental features (what each one should change).
            if (has("GET_WANTED_SCORE")) {
                std::snprintf(b, sizeof(b), "trainer: probe wanted score %d", A::GET_WANTED_SCORE(c.ped));
                Log(b);
            }
            if (has("_GET_CURRENT_PED_WEAPON_AMMO_TYPE") && has("GET_PED_AMMO_BY_TYPE")) {
                std::uint32_t at = A::_GET_CURRENT_PED_WEAPON_AMMO_TYPE(c.ped, Ref{});
                std::snprintf(b, sizeof(b), "trainer: probe current ammo type 0x%08X: %d rounds", at, at ? A::GET_PED_AMMO_BY_TYPE(c.ped, at) : -1);
                Log(b);
                int shown = 0;
                for (const HashName& a : kAmmoTypes) {
                    if (!a.hash || shown >= 6) continue;
                    int n = A::GET_PED_AMMO_BY_TYPE(c.ped, a.hash);
                    if (n <= 0) continue;
                    ++shown;
                    std::snprintf(b, sizeof(b), "trainer: probe ammo %s (0x%08X) %d", a.name, a.hash, n);
                    Log(b);
                }
            }
            if (has("IS_PLAYER_TELEPORT_ACTIVE") && has("IS_ENTITY_IN_WATER") && has("GET_ENTITY_HEIGHT_ABOVE_GROUND")) {
                std::snprintf(b, sizeof(b), "trainer: probe teleport active %d, in water %d, height above ground %.2f", A::IS_PLAYER_TELEPORT_ACTIVE() ? 1 : 0,
                              A::IS_ENTITY_IN_WATER(c.ped) ? 1 : 0, A::GET_ENTITY_HEIGHT_ABOVE_GROUND(c.ped, true));
                Log(b);
            }
            if (c.inVehicle && has("IS_VEHICLE_TYRE_BURST") && has("IS_VEHICLE_ALARM_ACTIVATED")) {
                int burst = 0;
                for (int w = 0; w < 8; ++w) burst += A::IS_VEHICLE_TYRE_BURST(c.veh, w, false) ? 1 : 0;
                std::snprintf(b, sizeof(b), "trainer: probe vehicle tyres burst %d, alarm %d, tyres can burst %d", burst, A::IS_VEHICLE_ALARM_ACTIVATED(c.veh) ? 1 : 0,
                              has("GET_VEHICLE_TYRES_CAN_BURST") && A::GET_VEHICLE_TYRES_CAN_BURST(c.veh) ? 1 : 0);
                Log(b);
            }
        });
        Action(C::Misc, "misc.counts", "Log entity counts", {}, [](Ctx&, Feature&) {
            char b[128];
            std::snprintf(b, sizeof(b), "trainer: %d peds, %d vehicles, %d objects", shvi::world_get_all(SHVI_ENTITY_PED, nullptr, 0),
                          shvi::world_get_all(SHVI_ENTITY_VEHICLE, nullptr, 0), shvi::world_get_all(SHVI_ENTITY_OBJECT, nullptr, 0));
            Log(b);
        });

        // ============================================================ 2.1.4: from Z-ROX plus5
        // Z-ROX by KLVS and the Z-ROX contributors (GPL-3.0-or-later). The game-side parts are shvi_core natives
        // bound from Z-ROX's signature-checked sites (src/games/gta6/gta6_profile.cpp, namespaces zrox::scenes,
        // zrox::hud, zrox::run); the rest runs on named natives here.
        // Super strength: mods/examples/trainer/src/more.rs set_strength and jump (STRONG_RUN, JUMP_UP, JUMP_AHEAD).
        Toggle(C::Player, "player.strength", "Super strength",
               {"VI_RUN_MULTIPLIER", kDamageTypeMultiplier, "SET_ENTITY_VELOCITY", "GET_ENTITY_FORWARD_VECTOR", "GET_ENTITY_SPEED", "IS_ENTITY_IN_AIR"},
               Hold::Frame, [this](Ctx& c, Feature& f) { ApplyStrength(c, f.on); })
            .tick = [this](Ctx& c, Feature&) { StepStrength(c); };
        // Fly (jetpack): mods/examples/trainer/src/lab_player.rs fly_velocity / eased_velocity / hover_pull (FLY_SPEED,
        // FLY_FAST, FLY_CLIMB, FLY_ACCEL, FLY_DECEL, HOVER_PULL, HOVER_MAX). Here gravity is off while flying and a
        // descent stops just above the ground; Z-ROX also stops short of walls and roofs, which this does not.
        Toggle(C::Player, "player.fly", "Fly (jetpack)",
               {"SET_ENTITY_VELOCITY", "GET_GAMEPLAY_CAM_ROT", "GET_ENTITY_COORDS", "SET_ENTITY_COORDS", "SET_PED_GRAVITY",
                "SET_ENTITY_HAS_GRAVITY", "SET_PED_CAN_RAGDOLL", "GET_ENTITY_HEIGHT_ABOVE_GROUND", kDamageTypeMultiplier},
               Hold::Frame, [this](Ctx& c, Feature& f) { ApplyFly(c, f.on); })
            .tick = [this](Ctx& c, Feature&) { StepFly(c); };
        // Saved places: Z-ROX's Teleport > Saved places (save under a name, go there with your vehicle, rename, delete).
        Action(C::Teleport, "tp.places", "Saved places", {"GET_ENTITY_COORDS", "GET_ENTITY_HEADING", "SET_ENTITY_COORDS", "SET_ENTITY_HEADING"},
               [this](Ctx&, Feature&) { Log("trainer: " + std::to_string(places_.size()) + " saved place(s)"); });
        // Hide HUD: more.rs hide_hud (the game puts its HUD back now and then, so the switch is held).
        Toggle(C::Misc, "misc.hidehud", "Hide HUD", {"VI_HIDE_HUD"}, Hold::Interval, [](Ctx&, Feature& f) {
            shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_HIDE_HUD"), f.on);
        });
        // Skip: Z-ROX's Skip page (skip.rs, crates/zrox/src/cutscene.rs).
        Action(C::Skip, "skip.cutscene", "Skip cutscene", {"VI_SKIP_CUTSCENES", "VI_CUTSCENES_PLAYING"}, [this](Ctx&, Feature&) {
            const int n = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_SKIP_CUTSCENES"));
            if (n > 0) {
                Notify(n == 1 ? std::string("Skipped the cutscene") : "Skipped " + std::to_string(n) + " cutscenes");
                return;
            }
            const int playing = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_CUTSCENES_PLAYING"));
            Notify(playing > 0 ? "This cutscene cannot be skipped yet: the game allows it after a moment" : "No cutscene is playing");
        });
        Toggle(C::Skip, "skip.auto", "Auto-skip cutscenes", {"VI_SKIP_CUTSCENES"}, Hold::Interval, [this](Ctx&, Feature& f) {
            if (f.on && shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_SKIP_CUTSCENES")) > 0) Notify("Auto-skip: skipped a cutscene");
        });
        Action(C::Skip, "skip.playing", "Cutscenes playing now", {"VI_CUTSCENES_PLAYING"}, [this](Ctx&, Feature&) {
            const int n = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_CUTSCENES_PLAYING"));
            Notify(n < 0 ? std::string("The game's scene list could not be read") : n == 0 ? std::string("No cutscene is playing")
                   : n == 1 ? std::string("1 cutscene is playing") : std::to_string(n) + " cutscenes are playing");
        });
        Toggle(C::Skip, "skip.opening", "Fast-forward the opening scenes", {"VI_FAST_OPENING"}, Hold::None, [this](Ctx&, Feature& f) {
            const int now = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_FAST_OPENING"), f.on ? 1 : 0);
            Notify(now < 0 ? "Fast-forward opening: the game's switch could not be written"
                   : now ? "Fast-forward opening: on (the opening scenes play at 100 times speed)" : "Fast-forward opening: off");
        });

        // ============================================================ 2.1.5: money and items, from Z-ROX plus5
        // By KLVS and Z-ROX (GPL-3.0-or-later): mods/examples/trainer/src/extras.rs give_cash / fill_wallet,
        // lab_money.rs (No wallet limit, Show wallet and bank), bank.rs (Bank balance), crates/zrox/src/items.rs.
        // The game-side calls are shvi_core natives (src/games/gta6/gta6_profile.cpp, namespace zrox::money).
        ChoiceList(C::Money, "money.amount", "Give cash amount", {}, {"$1,000", "$10,000", "$100,000", "$1,000,000", "$10,000,000"},
                   [](Ctx&, Feature&) {})
            .i = 1;
        Action(C::Money, "money.give", "Give cash", {"VI_GIVE_ITEM", "VI_CASH"}, [this](Ctx&, Feature&) {
            const Feature* a = Find("money.amount");
            StartGive(kCashItem, kCashAmounts[a && a->i >= 0 && a->i < 5 ? a->i : 1], false);
        });
        Action(C::Money, "money.fill", "Fill the wallet", {"VI_GIVE_ITEM", "VI_CASH"}, [this](Ctx&, Feature&) {
            const std::int64_t wallet = CashNow(0);
            if (wallet < 0) {
                Notify("Cash on hand could not be read");
                return;
            }
            const std::int64_t add = FeatureOn("money.nolimit") ? kFillNoLimit : kWalletLimit - wallet;
            if (add <= 0) Notify("The wallet is full: " + Dollars(wallet) + " on hand is the game's limit (No wallet limit lifts it)");
            else StartGive(kCashItem, add, false);
        });
        Toggle(C::Money, "money.keepfull", "Keep wallet full", {"VI_GIVE_ITEM", "VI_CASH"}, Hold::Interval, [this](Ctx&, Feature& f) {
            if (!f.on || moneyOp_) return;
            const std::int64_t wallet = CashNow(0);
            if (wallet >= 0 && wallet < kWalletLimit) StartGive(kCashItem, kWalletLimit - wallet, true);
        });
        Toggle(C::Money, "money.nolimit", "No wallet limit", {"VI_WALLET_LIMIT"}, Hold::Interval, [this](Ctx&, Feature& f) {
            // Z-ROX keeps it up every few seconds in case the game loads its data again.
            const int now = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_WALLET_LIMIT"), f.on ? 1 : 0);
            if (f.on && now != 1) {
                f.on = false;
                Notify("The wallet limit wasn't found in the game's data: nothing changed");
            } else if (f.on && !walletLifted_) {
                Notify("No wallet limit: on (cash on hand up to $99,999,999)");
            } else if (!f.on && walletLifted_) {
                Notify("No wallet limit: off ($20,000 again)");
            }
            walletLifted_ = now == 1;
        });
        Action(C::Money, "money.show", "Show wallet and bank", {"VI_CASH"}, [this](Ctx&, Feature&) {
            const std::int64_t wallet = CashNow(0), bank = CashNow(1);
            if (wallet < 0 || bank < 0) {
                Notify("Cash could not be read: the player has no inventory right now");
                return;
            }
            Log("trainer: money: wallet " + std::to_string(wallet) + ", bank " + std::to_string(bank));
            Notify("Wallet " + Dollars(wallet) + ", bank " + Dollars(bank));
        });
        ChoiceList(C::Money, "money.bankstep", "Bank amount", {}, {"$100,000", "$1,000,000", "$100,000,000"}, [](Ctx&, Feature&) {})
            .i = 1;
        Action(C::Money, "money.bankadd", "Add to the bank", {"VI_SET_BANK", "VI_CASH"}, [this](Ctx&, Feature&) { StartBank(+1); });
        Action(C::Money, "money.banktake", "Take from the bank", {"VI_SET_BANK", "VI_CASH"}, [this](Ctx&, Feature&) { StartBank(-1); });
        Action(C::Money, "money.armour", "Give body armour", {"VI_GIVE_ITEM", "VI_ITEM_COUNT"},
               [this](Ctx&, Feature&) { StartGive(kBodyArmour, 1, false); });
    }

    static std::string SearchKey(std::string_view value) {
        std::string folded;
        for (char ch : value) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) folded += ch;
        }
        return folded;
    }

    void BuildVehicleSearch(shvi::ui::Menu& menu) {
        auto& page = *vehicleSearchPage_;
        page.ClearItems();
        page.SetSearchBar(vehicleQuery_.empty() ? "Search: type a vehicle name or ID" : "Search: " + vehicleQuery_);
        const auto query = SearchKey(vehicleQuery_);
        Feature* model = Find("spawn.model");
        for (std::size_t i = 0; i < models_.size(); ++i) {
            char key[19];
            std::snprintf(key, sizeof(key), "0x%016llX", static_cast<unsigned long long>(models_[i]));
            const auto& label = model->options[i];
            if (SearchKey(label).find(query) == std::string::npos && SearchKey(key).find(query) == std::string::npos) continue;
            page.Button(label, [model, i, &menu] {
                model->i = static_cast<int>(i);
                menu.Handle(shvi::ui::Action::Back);
            }).Hint("Enter  select      Backspace  erase      Esc  back");
        }
        if (page.Items().empty()) page.Section(models_.empty() ? "No vehicles in the catalog" : "No matching vehicles");
    }

public:
    // ---------------------------------------------------------------- 2.1.3: weapon search and giving
    // Z-ROX's weapon giving (Z-ROX 0.2.7, GPL-3.0-or-later; crates/zrox/src/game.rs Player::give_weapon and
    // the arming step, crates/zrox/src/catalog.rs weapons()/search_weapons), run through shvi_core's VI natives
    // (src/games/gta6/gta6_profile.cpp, namespace zrox::weapons):
    //   Z-ROX Game::weapons()       -> VI_WEAPON_CATALOG + VI_WEAPON_NAME (the item registry, the game's names)
    //   Z-ROX Player::give_weapon() -> VI_GIVE_WEAPON (into the inventory the way a pickup puts it there)
    //   Z-ROX arming step           -> VI_DRAW_WEAPON (draws the item once the inventory holds it)
    // Unlike Z-ROX, a weapon the player already carries is not given again (that would add a second copy
    // to the inventory): it is drawn and refilled instead. One request runs at a time, after the menu closes.
    static constexpr int kGiveQueued = 1, kGiveOwned = 2, kGiveRetry = 3;
    static constexpr int kGiveNotInInventory = 0, kGiveUnknownWeapon = -1, kGiveNoInventory = -2, kGiveNoRoom = -3,
                         kGiveRefused = -4, kGiveFault = -5;
    static constexpr int kMaxCatalog = 1024;
    static constexpr std::uint32_t kHandsItem = 0x5595784Fu, kUnarmedWeapon2 = 0xA2719263u;  // empty hands
    static constexpr std::int32_t kDefaultAmmo = 250;          // Z-ROX MENU_AMMO
    static constexpr std::size_t kMaxQueuedWeapons = 8;
    static constexpr std::uint32_t kGiveAnyThreadMs = 750;     // then the inventory call runs on the tick thread
    static constexpr std::uint32_t kGiveTimeoutMs = 3000;      // VI_GIVE_WEAPON kept asking for its thread
    static constexpr std::uint32_t kArmTimeoutMs = 6000;       // Z-ROX ARM_TIMEOUT_MS
    static constexpr std::uint32_t kInHandTimeoutMs = 2500;    // waiting to see it in hand before the refill

    struct WeaponEntry {
        std::uint32_t hash = 0, group = 0;
        bool hidden = false, owned = false;
        std::string name, groupName;
        int order = 0;
    };
    const std::vector<WeaponEntry>& WeaponCatalog() const { return weapons_; }
    bool WeaponCatalogLive() const { return weaponCatalogLive_; }
    std::size_t PendingWeaponGrants() const { return grants_.size(); }
    bool CanGiveWeapons() const { return exists_("VI_GIVE_WEAPON") && exists_("VI_DRAW_WEAPON"); }

    // Weapon groups in the weapon wheel's order (Z-ROX layout WEAPON_GROUPS); unknown groups go last.
    static int GroupOrder(std::uint32_t group, const char** name) {
        static constexpr struct { std::uint32_t hash; const char* name; } kGroups[] = {
            {0x451B04BCu, "Machine gun"}, {0x18D5FA97u, "Pistol"}, {0xDC8FB3E9u, ""},      {0xBE5B8969u, "Revolver"},
            {0x39D5C192u, "Rifle"},       {0x33431399u, "Shotgun"}, {0xC6E9A5C5u, "SMG"},  {0xB7BBD827u, "Sniper"},
            {0xD49321D4u, "Melee"},       {0xDCE4BB7Du, ""},        {0x5C4C5883u, "Thrown"}, {0xA27A4F9Fu, "Heavy"},
            {0x29268262u, "Stun gun"},
        };
        for (int i = 0; i < static_cast<int>(std::size(kGroups)); ++i)
            if (kGroups[i].hash == group) {
                *name = kGroups[i].name;
                return i;
            }
        *name = "";
        return static_cast<int>(std::size(kGroups));
    }

    // Reads the game's weapon catalog (VI_WEAPON_CATALOG); without it, the trainer's own named list, so the
    // page can still be searched. Sorted as the weapon wheel groups them, then by name (Z-ROX Game::weapons).
    void LoadWeaponCatalog() {
        weapons_.clear();
        weaponCatalogLive_ = false;
        if (exists_("VI_WEAPON_CATALOG")) {
            std::vector<std::uint32_t> buf(3 * kMaxCatalog);
            int n = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_WEAPON_CATALOG"), shvi_p2u(buf.data()), kMaxCatalog);
            if (n > kMaxCatalog) n = kMaxCatalog;
            for (int i = 0; i < n; ++i) {
                WeaponEntry e;
                e.hash = buf[3 * i];
                e.group = buf[3 * i + 1];
                e.hidden = (buf[3 * i + 2] & 1u) != 0;
                e.owned = (buf[3 * i + 2] & 2u) != 0;
                if (!e.hash || e.hash == kHandsItem || e.hash == kUnarmedWeapon2) continue;
                if (std::any_of(weapons_.begin(), weapons_.end(), [&](const WeaponEntry& w) { return w.hash == e.hash; })) continue;
                weapons_.push_back(std::move(e));
            }
            weaponCatalogLive_ = !weapons_.empty();
        }
        if (weapons_.empty())
            for (const HashName& w : kWeapons) {
                if (w.hash == kHandsItem) continue;
                WeaponEntry e;
                e.hash = w.hash;
                weapons_.push_back(std::move(e));
            }
        for (WeaponEntry& e : weapons_) {
            const char* group = "";
            e.order = GroupOrder(e.group, &group);
            e.groupName = group;
            e.name = WeaponName(e.hash);
        }
        std::stable_sort(weapons_.begin(), weapons_.end(), [](const WeaponEntry& a, const WeaponEntry& b) {
            if (a.order != b.order) return a.order < b.order;
            const auto ka = SearchKey(a.name), kb = SearchKey(b.name);
            return ka != kb ? ka < kb : a.hash < b.hash;
        });
    }

    void LogWeaponCatalog() {
        int hidden = 0, owned = 0;
        for (const auto& w : weapons_) {
            hidden += w.hidden ? 1 : 0;
            owned += w.owned ? 1 : 0;
        }
        char b[192];
        std::snprintf(b, sizeof(b), "trainer: weapon catalog: %zu weapons (%s), %d hidden by the game, %d carried; giving %s",
                      weapons_.size(), weaponCatalogLive_ ? "from the game" : "the trainer's own list", hidden, owned,
                      CanGiveWeapons() ? "available" : "unavailable (needs VI_GIVE_WEAPON)");
        Log(b);
    }

    // Queues a weapon to give (from the search page or a command). False, with a notice, when it can't be.
    bool QueueWeaponGive(std::uint32_t hash) {
        if (!CanGiveWeapons()) {
            Notify("Giving weapons needs ScriptHook VI 2.1.3 on game build 1.0.2.1");
            return false;
        }
        if (!hash || hash == kHandsItem || hash == kUnarmedWeapon2) return false;
        const std::string name = WeaponName(hash);
        if (std::any_of(grants_.begin(), grants_.end(), [&](const WeaponGrant& g) { return g.hash == hash; })) {
            Notify(name + " is already on its way");
            return false;
        }
        if (grants_.size() >= kMaxQueuedWeapons) {
            Notify("Wait for the weapons already requested");
            return false;
        }
        WeaponGrant g;
        g.hash = hash;
        g.name = name;
        grants_.push_back(std::move(g));
        char b[160];
        std::snprintf(b, sizeof(b), "trainer: weapon requested: %s (0x%08X)", name.c_str(), hash);
        Log(b);
        return true;
    }

    // A command file's "weapon.givehash <hex>" or "weapon.givehash <name>": the first search result.
    bool GiveWeaponByQuery(const std::string& text) {
        if (weapons_.empty()) LoadWeaponCatalog();
        const auto found = SearchWeapons(text);
        if (!found.empty()) return QueueWeaponGive(found.front()->hash);
        char* end = nullptr;
        const unsigned long v = std::strtoul(text.c_str(), &end, 16);
        if (end && *end == 0 && v) return QueueWeaponGive(static_cast<std::uint32_t>(v));
        Notify("No weapon matches \"" + text + "\"");
        return false;
    }

    // Game controls typed search text must not reach (movement, camera, actions, vehicle, phone, pause).
    // Held for every frame a search page is open, and by the plugin until the closing key is released.
    void BlockGameplayControls() {
        if (!exists_("DISABLE_CONTROL_ACTION")) return;
        static const std::vector<std::uint32_t> kBlocked = [] {
            static const char* const kNames[] = {
                "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_MOVE_UP_ONLY", "INPUT_MOVE_DOWN_ONLY", "INPUT_MOVE_LEFT_ONLY",
                "INPUT_MOVE_RIGHT_ONLY", "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_LOOK_LEFT_ONLY", "INPUT_LOOK_RIGHT_ONLY",
                "INPUT_LOOK_BEHIND", "INPUT_SPRINT", "INPUT_JUMP", "INPUT_DUCK", "INPUT_ENTER", "INPUT_ATTACK", "INPUT_AIM",
                "INPUT_MELEE_ATTACK", "INPUT_MELEE_GRAPPLE", "INPUT_RELOAD", "INPUT_COVER", "INPUT_PICKUP", "INPUT_CONTEXT_A",
                "INPUT_CONTEXT_B", "INPUT_CONTEXT_RT", "INPUT_INTERACT_LOCKON", "INPUT_DETONATE", "INPUT_PHONE",
                "INPUT_OPEN_WHEEL_MENU", "INPUT_QUICK_EQUIP_ITEM", "INPUT_SELECT_WEAPON_UNARMED", "INPUT_CHARACTER_WHEEL",
                "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_CAR_ACCELERATE", "INPUT_VEH_CAR_BRAKE",
                "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_LEFT_ONLY", "INPUT_VEH_MOVE_RIGHT_ONLY", "INPUT_VEH_HANDBRAKE",
                "INPUT_VEH_EXIT", "INPUT_VEH_HORN", "INPUT_VEH_PASSENGER_AIM", "INPUT_VEH_FLY_THROTTLE_UP",
                "INPUT_VEH_FLY_THROTTLE_DOWN", "INPUT_VEH_FLY_PITCH_UD", "INPUT_FRONTEND_PAUSE", "INPUT_FRONTEND_PAUSE_ALTERNATE",
                "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_CANCEL",
            };
            std::vector<std::uint32_t> v;
            for (const char* n : kNames) v.push_back(HashName32(n));
            return v;
        }();
        for (std::uint32_t h : kBlocked) A::DISABLE_CONTROL_ACTION(0, h, false);
    }

private:
    struct WeaponGrant {
        enum class Phase { Give, Draw, InHand };
        std::uint32_t hash = 0;
        std::string name;
        Ref player{};
        Phase phase = Phase::Give;
        std::uint32_t since = 0, phaseSince = 0;
        std::int32_t ammo = kDefaultAmmo;
        bool owned = false, started = false;
    };

    // The game's name for a weapon (VI_WEAPON_NAME), else the trainer's own list, else its hash.
    std::string WeaponName(std::uint32_t hash) {
        if (auto it = std::find_if(weaponNames_.begin(), weaponNames_.end(), [&](const auto& p) { return p.first == hash; });
            it != weaponNames_.end())
            return it->second;
        if (exists_("VI_WEAPON_NAME")) {
            char buf[96] = {};
            const int n = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_WEAPON_NAME"), hash, shvi_p2u(buf),
                                                     static_cast<std::int32_t>(sizeof(buf)));
            std::string name(buf, n > 0 && n < static_cast<int>(sizeof(buf)) ? static_cast<std::size_t>(n) : 0);
            while (!name.empty() && name.back() == ' ') name.pop_back();
            if (!SearchKey(name).empty()) {
                weaponNames_.emplace_back(hash, name);  // only real names are kept: text may not be loaded yet
                return name;
            }
        }
        for (const HashName& w : kWeapons)
            if (w.hash == hash) return w.name;
        char b[24];
        std::snprintf(b, sizeof(b), "Weapon 0x%08X", hash);
        return b;
    }

    // Z-ROX search_weapons, case- and punctuation-blind: exact name, then name prefix, then name contains, then
    // group contains, then the hash (4+ hex digits, with or without 0x). Hidden weapons only when asked for.
    std::vector<const WeaponEntry*> SearchWeapons(const std::string& text) const {
        const std::string q = SearchKey(text);
        const Feature* hiddenToggle = const_cast<Trainer*>(this)->Find("weapon.showhidden");
        const bool showHidden = hiddenToggle && hiddenToggle->on;
        std::vector<std::pair<int, const WeaponEntry*>> ranked;
        for (const WeaponEntry& w : weapons_) {
            if (w.hidden && !showHidden) continue;
            int rank = -1;
            if (q.empty()) rank = 0;
            else {
                const std::string name = SearchKey(w.name);
                char hex[16];
                std::snprintf(hex, sizeof(hex), "%08x", w.hash);
                std::string hq = q;
                if (hq.size() > 2 && hq[0] == '0' && hq[1] == 'x') hq.erase(0, 2);
                if (name == q) rank = 0;
                else if (name.rfind(q, 0) == 0) rank = 1;
                else if (name.find(q) != std::string::npos) rank = 2;
                else if (SearchKey(w.groupName).find(q) != std::string::npos) rank = 3;
                else if (hq.size() >= 4 && std::string(hex).find(hq) != std::string::npos) rank = 4;
            }
            if (rank >= 0) ranked.emplace_back(rank, &w);
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<const WeaponEntry*> out;
        for (const auto& r : ranked) out.push_back(r.second);
        return out;
    }

    void BuildWeaponSearch(shvi::ui::Menu& menu) {
        if (!weaponSearchPage_) return;
        auto& page = *weaponSearchPage_;
        page.ClearItems();
        page.SetSearchBar(weaponQuery_.empty() ? "Search: type a weapon name or hash" : "Search: " + weaponQuery_);
        const bool canGive = CanGiveWeapons();
        if (!canGive) page.Section("Giving needs ScriptHook VI 2.1.3 (game 1.0.2.1)");
        int shown = 0;
        for (const WeaponEntry* w : SearchWeapons(weaponQuery_)) {
            const std::uint32_t hash = w->hash;
            page.Button(w->name, [this, hash, &menu] {
                if (QueueWeaponGive(hash)) menu.SetOpen(false);  // Z-ROX: the menu closes before the inventory work
            });
            if (w->owned) page.Tag("owned", kTagCount);
            else if (w->hidden) page.Tag("hidden", kTagLocked);
            else if (!w->groupName.empty()) page.Tag(w->groupName, kTagCount);
            char hint[96];
            std::snprintf(hint, sizeof(hint), "0x%08X      Enter  give      Backspace  erase      Esc  back", hash);
            page.Hint(hint).Dim(!canGive);
            ++shown;
        }
        if (!shown) page.Section(weapons_.empty() ? "No weapons listed yet: open this page in game" : "No matching weapons");
    }

    void EndWeaponGrant(const std::string& notice) {
        if (grants_.empty()) return;
        Notify(notice);
        grants_.erase(grants_.begin());
    }

    std::int32_t AmmoFor(std::uint32_t hash) const {
        if (!exists_("GET_MAX_AMMO")) return kDefaultAmmo;
        std::int32_t most = 0;
        if (!A::GET_MAX_AMMO(ctx_.ped, shvi_p2u(&most), hash) || most <= 0) return kDefaultAmmo;
        return most > 9999 ? 9999 : most;
    }

    bool CanRefill() const {
        const char* n = "_REFILL_AMMO_IN_CURRENT_PED_WEAPON";
        return exists_(n) && (settings.allowExperimental || static_cast<int>(ConfidenceOf(n)) <= static_cast<int>(Conf::Inferred));
    }

    // Every tick, the menu open or not: the front request goes give -> draw -> refill once in hand.
    void StepWeaponGrant() {
        if (grants_.empty() || !Valid(ctx_.ped)) return;
        WeaponGrant& g = grants_.front();
        const std::uint32_t now = ctx_.nowMs;
        if (!g.started) {
            g.started = true;
            g.player = ctx_.ped;
            g.since = g.phaseSince = now;
            g.ammo = AmmoFor(g.hash);
        }
        if (!Same(g.player, ctx_.ped)) {
            EndWeaponGrant("Weapon request for " + g.name + " dropped: the player changed");
            return;
        }
        const bool anyThread = now - g.phaseSince >= kGiveAnyThreadMs;
        char b[200];
        switch (g.phase) {
            case WeaponGrant::Phase::Give: {
                const int r = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_GIVE_WEAPON"), g.hash, g.ammo, anyThread);
                if (r == kGiveRetry) {
                    if (now - g.phaseSince > kGiveTimeoutMs) EndWeaponGrant("Could not reach the inventory for " + g.name);
                    return;
                }
                if (r == kGiveQueued || r == kGiveOwned) {
                    g.owned = r == kGiveOwned;
                    g.phase = WeaponGrant::Phase::Draw;
                    g.phaseSince = now;
                    std::snprintf(b, sizeof(b), "trainer: %s (0x%08X) %s", g.name.c_str(), g.hash,
                                  g.owned ? "is already carried: drawing it instead of adding a second copy" : "added to the inventory");
                    Log(b);
                    return;
                }
                if (r == kGiveNoRoom) EndWeaponGrant("No free slot for " + g.name + ": drop a weapon of that kind first");
                else if (r == kGiveUnknownWeapon) EndWeaponGrant(g.name + " is not a weapon this game can give");
                else if (r == kGiveNoInventory) EndWeaponGrant("No inventory yet: try again once you can move");
                else EndWeaponGrant("The inventory refused " + g.name);
                return;
            }
            case WeaponGrant::Phase::Draw: {
                const int r = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_DRAW_WEAPON"), g.hash, anyThread);
                if (r == kGiveRetry) return;
                if (r == kGiveNotInInventory) {  // Z-ROX: the item lands on a later frame
                    if (now - g.phaseSince > kArmTimeoutMs) EndWeaponGrant(g.name + " never appeared in the inventory");
                    return;
                }
                if (r < 0) {
                    EndWeaponGrant("Could not draw " + g.name);
                    return;
                }
                for (WeaponEntry& w : weapons_)
                    if (w.hash == g.hash) w.owned = true;
                g.phase = WeaponGrant::Phase::InHand;
                g.phaseSince = now;
                return;
            }
            case WeaponGrant::Phase::InHand: {
                std::uint32_t held = 0;
                const bool canRead = exists_("GET_CURRENT_PED_WEAPON");
                if (canRead) A::GET_CURRENT_PED_WEAPON(ctx_.ped, shvi_p2u(&held), 0, false);
                if (canRead && held != g.hash && now - g.phaseSince <= kInHandTimeoutMs) return;
                const bool inHand = canRead && held == g.hash;
                // The game's own refill tops up the weapon in hand with its own ammo type, clip included.
                const bool refill = inHand && CanRefill();
                if (refill) A::_REFILL_AMMO_IN_CURRENT_PED_WEAPON(ctx_.ped);
                if (!inHand && canRead)
                    EndWeaponGrant(g.name + (g.owned ? " is already yours" : " given") + ": choose it from the weapon wheel");
                else if (g.owned)
                    EndWeaponGrant(g.name + ": already yours, equipped" + (refill ? " and refilled" : ""));
                else {
                    std::snprintf(b, sizeof(b), "%s: given with %d rounds and equipped", g.name.c_str(), static_cast<int>(g.ammo));
                    EndWeaponGrant(b);
                }
                return;
            }
        }
    }

    std::vector<WeaponEntry> weapons_;
    std::vector<std::pair<std::uint32_t, std::string>> weaponNames_;
    std::vector<WeaponGrant> grants_;
    shvi::ui::Page* weaponSearchPage_ = nullptr;
    std::string weaponQuery_;
    bool weaponCatalogLive_ = false;

    static std::string ModelLabel(const std::string& entry) {
        const auto nameEnd = entry.rfind(" 0x");
        if (nameEnd != std::string::npos) {
            return entry.substr(0, entry.find_last_not_of(" \t", nameEnd) + 1);
        }
        if (entry.size() == 18 && entry[0] == '0' && (entry[1] == 'x' || entry[1] == 'X')) {
            return "Unknown vehicle " + entry.substr(12);
        }
        return entry;
    }

    // Adds the 64-bit model key of every vehicle within 150 m that is not listed yet, to the menu list
    // and to shvi\trainer_models.txt when SetModelFile was called. Names cannot be used: they only give
    // the low half of the key.
    void CollectVehicleModels(const Ctx& c) {
        Feature* m = Find("spawn.model");
        if (models_.empty()) m->options.clear();
        int added = 0;
        for (Ref v : Nearby(c, SHVI_ENTITY_VEHICLE, 150.0f, false)) {
            ModelKey key = ModelOf(v);
            if (!key || std::find(models_.begin(), models_.end(), key) != models_.end()) continue;
            char e[24];
            std::snprintf(e, sizeof(e), "0x%016llX", static_cast<unsigned long long>(key));
            models_.push_back(key);
            m->options.emplace_back(ModelLabel(e));
            if (!modelFile_.empty())
                if (std::FILE* f = std::fopen(modelFile_.c_str(), "a")) { std::fprintf(f, "%s\n", e); std::fclose(f); }
            ++added;
        }
        if (m->options.empty()) m->options.emplace_back("(list is empty)");
        if (m->i < 0 || m->i >= static_cast<int>(m->options.size())) m->i = 0;
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: %d new vehicle model(s) listed, %zu in total", added, models_.size());
        Log(b);
    }
    std::string modelFile_;

public:
    void SetModelFile(std::string path) { modelFile_ = std::move(path); }
    // The catalog can provide "name  0xKEY", and user lists can also contain raw keys.
    void SetModelList(const std::vector<std::string>& entries) {
        models_.clear();
        Feature* m = Find("spawn.model");
        m->options.clear();
        for (const auto& e : entries) {
            if (e.empty() || e[0] == '#' || e[0] == ';') continue;
            const ModelKey key = ParseHashEntry(e);
            if (!key || std::find(models_.begin(), models_.end(), key) != models_.end()) continue;
            models_.push_back(key);
            m->options.push_back(ModelLabel(e));
        }
        if (m->options.empty()) m->options.emplace_back("(list is empty)");
        m->i = 0;
    }

    // No-clip speed factor: -1 back, 0 stand, +1 forward. Set from the plugin's input handling.
    void SetNoclipInput(float v) { noclipInput_ = v; }

    // ---------------------------------------------------------------- 2.1.4: Fly and Super strength input
    // What the keys ask of Fly and Super strength this frame (all zero while a typing page is open).
    struct MoveInput {
        float ahead = 0, side = 0, up = 0;  // W/S, D/A, Space / Ctrl or C
        bool fast = false;                  // Shift
        bool jump = false;                  // Space was pressed since the last frame
    };
    void SetMoveInput(const MoveInput& in) { move_ = in; }
    void SetViseCameraInput(const vise_bridge::CameraInput& in) { viseInput_=in; }
    bool ViseCameraActive() const { return viseCamera_.active; }
    bool ViseCameraOwnsInput() const {return viseCamera_.active||(viseCamera_.pendingStop&&clock_()-viseCameraLastServiceMs_<5000u)||viseCameraPending_;}

    // ---------------------------------------------------------------- 2.1.4: remembered settings and saved places
    // Z-ROX keeps its switches and saved places between sessions (settings.toml); here they are two text files in
    // the shvi folder: trainer_settings.txt and trainer_places.txt. Nothing is read or written without a folder.
    struct Place {
        std::string name;
        Vec3 pos{};
        float heading = 0;
    };
    static constexpr std::size_t kMaxPlaces = 64;
    const std::vector<Place>& Places() const { return places_; }
    void SetStorageDir(std::string dir) {
        storageDir_ = std::move(dir);
        std::string text;
        if (ReadText(storageDir_ + "trainer_places.txt", text)) LoadPlacesText(text);
        if (ReadText(storageDir_ + "trainer_settings.txt", text)) LoadSettingsText(text);
        if(ReadText(storageDir_+"trainer_favorites.txt",text))LoadFavorites(text);
        lastSettings_ = SettingsText();
    }
    // Writes trainer_settings.txt when what it would hold changed. Returns whether it wrote.
    bool SaveSettingsIfChanged() {
        SaveFavorites();
        if (storageDir_.empty()) return false;
        std::string text = SettingsText();
        if (text == lastSettings_) return false;
        if (!WriteText(storageDir_ + "trainer_settings.txt", text)) {
            Log("trainer: trainer_settings.txt could not be written");
            lastSettings_ = text;  // not again every two seconds
            return false;
        }
        lastSettings_ = std::move(text);
        return true;
    }

    // Which features are remembered: held switches of the player, weapons, world, time, weather, screen and skip
    // pages (not the ones that leave the player stuck or the world changed: freeze, no gravity, no collision,
    // invisible, fly, no-clip, paused game or clock, game speed, fleeing), a few values the held switches use,
    // and Fast-forward the opening scenes. Vehicle, spawn and teleport switches belong to the moment.
    bool Remembered(const Feature& f) const {
        if(f.id.rfind("editor.",0)==0||f.id.rfind("wardrobe.",0)==0||f.id.rfind("companion.",0)==0) return false;
        static const char* const kValues[] = {"tp.step", "world.radius", "spawn.distance", "player.moverate", "time.scale",
                                              "weather.type", "weapon.ammotype", "veh.boostspeed", "world.traffic", "world.peds",
                                              "money.amount", "money.bankstep"};
        static const char* const kOnce[] = {"skip.opening", "weapon.showhidden"};
        static const char* const kNever[] = {"player.freeze", "player.nogravity", "player.entitygravity", "player.nocollision",
                                             "player.invisible", "player.autowalk", "player.fly", "tp.noclip", "world.pause",
                                             "time.pause", "time.holdscale", "world.flee", "weapon.allowinputs", "money.nolimit"};
        auto in = [&f](const auto& list) {
            for (const char* id : list)
                if (f.id == id) return true;
            return false;
        };
        if (f.blocked || f.kind == Kind::Action || f.id.rfind("vise.",0)==0) return false;
        if (f.kind != Kind::Toggle) return in(kValues);
        if (in(kNever) || f.cat == Category::Vehicle || f.cat == Category::Spawn || f.cat == Category::Teleport) return false;
        return f.hold != Hold::None || in(kOnce);
    }
    std::string SettingsText() const {
        std::string s = std::string("# VIctoryTrainer ") + kVictoryTrainerVersion +
                        ": remembered settings, switches and values. Switch off \"Remember switches and values\" in Settings to forget them.\n";
        char b[160];
        std::snprintf(b, sizeof(b), "setting experimental %d\nsetting remember %d\nsetting status %d\nsetting reapply %d\n",
                      settings.allowExperimental ? 1 : 0, settings.remember ? 1 : 0, settings.showStatus ? 1 : 0, settings.reapplyMs);
        s += b;
        if (!settings.remember) return s;
        for (const Feature& f : features_) {
            if (!Remembered(f)) continue;
            if (f.kind == Kind::Toggle) {
                if (f.on) s += "on " + f.id + "\n";
            } else if (f.kind == Kind::Float) {
                std::snprintf(b, sizeof(b), "value %s %.3f\n", f.id.c_str(), static_cast<double>(f.f));
                s += b;
            } else {
                std::snprintf(b, sizeof(b), "value %s %d\n", f.id.c_str(), f.i);
                s += b;
            }
        }
        return s;
    }
    void LoadSettingsText(const std::string& text) {
        std::vector<std::string> on;
        std::vector<std::pair<std::string, std::string>> values;
        bool remember = true;
        for (const std::string& line : Lines(text)) {
            char kind[16] = {}, id[96] = {}, arg[64] = {};
            if (line.empty() || line[0] == '#' || std::sscanf(line.c_str(), "%15s %95s %63s", kind, id, arg) < 2) continue;
            const std::string k = kind, name = id;
            const int v = std::atoi(arg);
            if (k == "setting") {
                if (name == "experimental") settings.allowExperimental = v != 0;
                else if (name == "remember") remember = v != 0;
                else if (name == "status") settings.showStatus = v != 0;
                else if (name == "reapply" && v >= 100 && v <= 5000) settings.reapplyMs = v;
            } else if (k == "on") {
                on.push_back(name);
            } else if (k == "value") {
                values.emplace_back(name, arg);
            }
        }
        settings.remember = remember;
        if (!remember) return;
        int switches = 0, numbers = 0;
        for (const std::string& id : on) {
            Feature* f = Find(id);
            if (!f || f->kind != Kind::Toggle || !Remembered(*f)) continue;
            f->on = true;
            ++switches;
            if (f->hold == Hold::None) pendingApply_.push_back(f->id);
        }
        for (const auto& [id, arg] : values) {
            Feature* f = Find(id);
            if (!f || !Remembered(*f)) continue;
            if (f->kind == Kind::Float) {
                const float v = static_cast<float>(std::atof(arg.c_str()));
                if (!std::isfinite(v)) continue;
                f->f = v < f->fmin ? f->fmin : v > f->fmax ? f->fmax : v;
            } else {
                const int v = std::atoi(arg.c_str());
                const int hi = f->kind == Kind::Choice ? static_cast<int>(f->options.size()) - 1 : f->imax;
                const int lo = f->kind == Kind::Choice ? 0 : f->imin;
                f->i = v < lo ? lo : v > hi ? hi : v;
            }
            ++numbers;
        }
        char b[128];
        std::snprintf(b, sizeof(b), "trainer: remembered %d switch(es) and %d value(s) from trainer_settings.txt", switches, numbers);
        Log(b);
    }
    std::string PlacesText() const {
        std::string s = "# VIctoryTrainer saved places: x y z heading name\n";
        char b[96];
        for (const Place& p : places_) {
            std::snprintf(b, sizeof(b), "place %.3f %.3f %.3f %.4f ", static_cast<double>(p.pos.x), static_cast<double>(p.pos.y),
                          static_cast<double>(p.pos.z), static_cast<double>(p.heading));
            s += b + p.name + "\n";
        }
        return s;
    }
    void LoadPlacesText(const std::string& text) {
        places_.clear();
        for (const std::string& line : Lines(text)) {
            float x = 0, y = 0, z = 0, h = 0;
            int used = 0;
            if (line.rfind("place ", 0) != 0 || std::sscanf(line.c_str(), "place %f %f %f %f %n", &x, &y, &z, &h, &used) < 4 || used <= 0)
                continue;
            const Vec3 pos = V(x, y, z);
            if (!FinitePosition(pos) || !std::isfinite(h)) continue;
            std::string name = CleanName(line.substr(static_cast<std::size_t>(used)));
            if (name.empty()) name = "PLACE " + std::to_string(places_.size() + 1);
            if (places_.size() < kMaxPlaces) places_.push_back({name, pos, h});
        }
    }
    // What a typed or loaded name keeps: printable ASCII, no leading or trailing spaces, at most 32 characters.
    static std::string CleanName(const std::string& in) {
        std::string out;
        for (char ch : in)
            if (ch >= 0x20 && ch < 0x7F && (ch != ' ' || !out.empty())) out += ch;  // no leading spaces
        if (out.size() > 32) out.resize(32);
        while (!out.empty() && out.back() == ' ') out.pop_back();
        return out;
    }

private:
    static std::vector<std::string> Lines(const std::string& text) {
        std::vector<std::string> out;
        std::string line;
        for (char ch : text) {
            if (ch == '\n') {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                out.push_back(std::move(line));
                line.clear();
            } else {
                line += ch;
            }
        }
        if (!line.empty()) out.push_back(std::move(line));
        return out;
    }
    // stdio, not <fstream> (see trainer_main.cpp ReadLines).
    static bool ReadText(const std::string& path, std::string& out) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        out.clear();
        char buf[4096];
        for (std::size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) {
            if(out.size()+n>world_editor::MaxFileBytes){std::fclose(f);out.clear();return false;}
            out.append(buf,n);
        }
        std::fclose(f);
        return true;
    }
    // Written to a temporary file first, so a failed write never leaves half a file behind.
    static bool WriteText(const std::string& path, const std::string& text) {
        const std::string tmp = path + ".tmp";
        std::FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) return false;
        const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        if (std::fclose(f) != 0 || !ok) {
            std::remove(tmp.c_str());
            return false;
        }
        const std::string backup=path+".backup";
        bool hadOld=false;
        if(auto* old=std::fopen(path.c_str(),"rb")){std::fclose(old);hadOld=true;}
        if(hadOld){std::remove(backup.c_str());if(std::rename(path.c_str(),backup.c_str())!=0){std::remove(tmp.c_str());return false;}}
        if(std::rename(tmp.c_str(),path.c_str())==0)return true;
        if(hadOld)std::rename(backup.c_str(),path.c_str());
        std::remove(tmp.c_str());return false;
    }
    void SavePlaces() {
        if (!storageDir_.empty() && !WriteText(storageDir_ + "trainer_places.txt", PlacesText()))
            Log("trainer: trainer_places.txt could not be written");
    }

    // ---------------------------------------------------------------- 2.1.4: the saved places pages
    static constexpr int kNewPlaceRow = -1, kNoPlaceRow = -2;
    bool PlacesUsable() {
        Feature* f = Find("tp.places");
        return f && Usable(*f);
    }
    std::string DefaultPlaceName() const { return "PLACE " + std::to_string(places_.size() + 1); }
    void BuildPlaces(shvi::ui::Menu& menu) {
        if (!placesPage_ || !namePage_) return;
        auto& page = *placesPage_;
        page.ClearItems();
        placeRows_.clear();
        const bool usable = PlacesUsable();
        static const char* const kModes[] = {"go there", "rename it", "delete it"};
        page.Submenu("Save this spot", *namePage_)
            .Hint("Name it, then Enter saves where you stand (your vehicle comes along when you go there)")
            .Dim(!usable);
        placeRows_.push_back(kNewPlaceRow);
        page.Choice("Enter on a place", &placeMode_, {"Go there", "Rename", "Delete"}, [this] { placesDirty_ = true; })
            .Hint("Left / Right: what Enter does to a saved place");
        placeRows_.push_back(kNoPlaceRow);
        char head[48];
        std::snprintf(head, sizeof(head), "%zu saved place%s", places_.size(), places_.size() == 1 ? "" : "s");
        page.Section(places_.empty() ? std::string("Nothing saved yet") : std::string(head));
        placeRows_.push_back(kNoPlaceRow);
        const int mode = placeMode_ < 0 || placeMode_ > 2 ? 0 : placeMode_;
        for (std::size_t i = 0; i < places_.size(); ++i) {
            const Place& pl = places_[i];
            if (mode == 1) page.Submenu(pl.name, *namePage_);
            else page.Button(pl.name, [this, i] { PlaceAction(i); });
            char hint[128];
            std::snprintf(hint, sizeof(hint), "%.0f, %.0f, %.0f      Enter  %s", static_cast<double>(pl.pos.x), static_cast<double>(pl.pos.y),
                          static_cast<double>(pl.pos.z), kModes[mode]);
            page.Hint(hint).Dim(mode == 0 && !usable);
            placeRows_.push_back(static_cast<int>(i));
        }
        (void)menu;
    }
    void PlaceAction(std::size_t i) {
        if (i >= places_.size()) return;
        const std::string name = places_[i].name;
        if (placeMode_ == 2) {
            places_.erase(places_.begin() + static_cast<std::ptrdiff_t>(i));
            SavePlaces();
            placesDirty_ = true;
            Notify("Deleted the saved place " + name);
            return;
        }
        if (!PlacesUsable() || !Valid(ctx_.ped)) {
            Notify("Saved places need the player in the world");
            return;
        }
        Log("trainer: teleport to saved place " + name);
        TeleportTo(ctx_, places_[i].pos, places_[i].heading);
        Notify("Went to " + name);
    }
    // Entering the name page: from "Save this spot" (the player's place is taken now) or from a place (rename).
    void StartNaming(int placesRow) {
        const int target = placesRow >= 0 && placesRow < static_cast<int>(placeRows_.size()) ? placeRows_[static_cast<std::size_t>(placesRow)]
                                                                                             : kNewPlaceRow;
        renaming_ = target >= 0 && target < static_cast<int>(places_.size()) ? target : -1;
        nameQuery_ = renaming_ >= 0 ? places_[static_cast<std::size_t>(renaming_)].name : std::string();
        pendingPlaceOk_ = false;
        if (renaming_ < 0 && PlacesUsable() && Valid(ctx_.ped)) {
            pendingPlace_ = A::GET_ENTITY_COORDS(ctx_.Target(), true);
            pendingHeading_ = A::GET_ENTITY_HEADING(ctx_.Target());
            pendingPlaceOk_ = FinitePosition(pendingPlace_) && std::isfinite(pendingHeading_);
        }
    }
    void BuildNamePage(shvi::ui::Menu& menu) {
        if (!namePage_) return;
        auto& page = *namePage_;
        page.ClearItems();
        page.SetSearchBar("Name: " + nameQuery_ + "_");
        std::string name = CleanName(nameQuery_);
        if (name.empty()) name = renaming_ >= 0 && renaming_ < static_cast<int>(places_.size()) ? places_[static_cast<std::size_t>(renaming_)].name
                                                                                               : DefaultPlaceName();
        page.Button((renaming_ >= 0 ? "Rename to \"" : "Save as \"") + name + "\"", [this, &menu] {
                CommitName();
                menu.Handle(shvi::ui::Action::Back);
            })
            .Hint("Type letters, digits and spaces      Enter  save      Backspace  erase      Esc  cancel");
    }
    void CommitName() {
        std::string name = CleanName(nameQuery_);
        if (renaming_ >= 0 && renaming_ < static_cast<int>(places_.size())) {
            Place& pl = places_[static_cast<std::size_t>(renaming_)];
            if (!name.empty()) pl.name = name;
            Notify("Renamed to " + pl.name);
        } else if (!pendingPlaceOk_) {
            Notify("Not saved: the player's position could not be read");
            return;
        } else if (places_.size() >= kMaxPlaces) {
            Notify("Not saved: 64 saved places is the most");
            return;
        } else {
            if (name.empty()) name = DefaultPlaceName();
            places_.push_back({name, pendingPlace_, pendingHeading_});
            pendingPlaceOk_ = false;
            Notify("Saved this spot as " + name);
        }
        renaming_ = -1;
        nameQuery_.clear();
        SavePlaces();
        placesDirty_ = true;
    }

    // ---------------------------------------------------------------- 2.1.4: the search page (every page's rows)
    static constexpr int kMaxSearchRows = 60;
    std::string& QueryOf(Typing t) {
        switch (t) {
        case Typing::Weapon: return weaponQuery_;
        case Typing::All: return allQuery_;
        case Typing::Name: return nameQuery_;
        case Typing::Scenario: return scenarioQuery_;
        case Typing::Location: return locationQuery_;
        case Typing::Ped: return pedQuery_;
        default: return vehicleQuery_;
        }
    }
    void RebuildTyping(Typing t, shvi::ui::Menu& menu) {
        switch (t) {
        case Typing::Object: BuildEditorCatalog(menu); break;
        case Typing::Vehicle: BuildVehicleSearch(menu); break;
        case Typing::Weapon: BuildWeaponSearch(menu); break;
        case Typing::All: BuildSearchAll(menu); break;
        case Typing::Name: BuildNamePage(menu); break;
        case Typing::Scenario: case Typing::Location: case Typing::Ped: BuildViseCatalog(t, menu); break;
        case Typing::None: break;
        }
        menu.ResetCursor();
    }
    // How well a row's label matches (case- and punctuation-blind): 0 exact, 1 starts with it, 2 a word starts with
    // it, 3 contains it; -1 no match (Z-ROX's search order, settings and long lists after the rest).
    static int RankLabel(const std::string& label, const std::string& q) {
        const std::string key = SearchKey(label);
        if (key == q) return 0;
        if (key.rfind(q, 0) == 0) return 1;
        std::string word;
        for (std::size_t i = 0; i <= label.size(); ++i) {
            const char ch = i < label.size() ? label[i] : ' ';
            if (ch == ' ' || ch == '(' || ch == '/' || ch == '-' || ch == ':') {
                if (!word.empty() && SearchKey(word).rfind(q, 0) == 0) return 2;
                word.clear();
            } else {
                word += ch;
            }
        }
        return key.find(q) != std::string::npos ? 3 : -1;
    }
    // Source reuse: VISE trainer.cpp build_self_scenarios_all_page, adapted to SHVI calls.
    // Catalogs are searched only when their page is open; no per-frame scanning or thousands of Feature objects.
    void BuildViseCatalog(Typing t, shvi::ui::Menu& menu) {
        auto* target = t == Typing::Scenario ? scenarioPage_ : t == Typing::Location ? locationPage_ : pedPage_;
        if (!target) return;
        auto& page = *target;
        page.ClearItems();
        const auto q = SearchKey(QueryOf(t));
        page.SetSearchBar(q.empty() ? "Type a name or category" : "Search: " + QueryOf(t));
        const char* id = t == Typing::Scenario ? "vise.scenarios" : t == Typing::Location ? "vise.locations" : "vise.peds";
        Feature* gate = Find(id);
        const bool usable = gate && Usable(*gate);
        if (!usable) page.Section("Not available: required natives or experimental settings");
        if (t == Typing::Scenario && !vise_menu::kScenarioCatalog.empty()) {
            page.Button("Stop current scenario / clear tasks", [this, gate] {
                if (!gate || !Usable(*gate) || !Valid(ctx_.ped) || ctx_.inVehicle) return;
                A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, false);
            }).Hint("Free roam only; avoid missions and cutscenes").Dim(!usable);
        }
        std::size_t matches = 0, shown = 0;
        auto match = [&](const std::string& name, const std::string& category) {
            if (!q.empty() && SearchKey(name).find(q) == std::string::npos && SearchKey(category).find(q) == std::string::npos) return false;
            ++matches;
            if (shown >= kMaxSearchRows) return false;
            ++shown;
            return true;
        };
        if (t == Typing::Scenario) {
            for (const auto& entry : vise_menu::kScenarioCatalog) {
                std::string category = entry.category;
                for (const auto& cat : vise_menu::kScenarioCategories)
                    if (category == cat.id) { category += " " + std::string(cat.label); break; }
                if (!match(std::string(entry.display) + " " + entry.raw_name, category)) continue;
                page.Button(entry.display, [this, gate, entry, &menu] {
                    if (!gate || !Usable(*gate) || !Valid(ctx_.ped)) return;
                    if (ctx_.inVehicle) { Notify("Exit your vehicle before starting a scenario"); return; }
                    A::CLEAR_PED_TASKS_IMMEDIATELY(ctx_.ped, false, false);
                    const float heading = A::GET_ENTITY_HEADING(ctx_.ped);
                    A::TASK_START_SCENARIO_IN_PLACE_HASH(ctx_.ped, entry.hash, -1, true, 0u,
                        std::isfinite(heading) ? heading : 0.0f, false);
                    Notify(std::string("Scenario requested: ") + entry.display);
                    menu.SetOpen(false);
                }).Hint("Experimental: free roam only").Dim(!usable);
            }
        } else if (t == Typing::Location) {
            // Use the existing streamed teleport wrapper, not VISE's incompatible ground-sweep engine.
            auto add = [&](const char* name, const char* category, float x, float y, float z, float heading) {
                if (!match(name, category)) return;
                char info[120];
                std::snprintf(info, sizeof(info), "%s | %.1f, %.1f, %.1f", category, x, y, z);
                page.Button(name, [this, gate, x, y, z, heading, &menu] {
                    if (!gate || !Usable(*gate) || !Valid(ctx_.ped)) return;
                    if (ctx_.inVehicle) { Notify("Exit your vehicle before teleporting"); return; }
                    StreamTeleport(ctx_, V(x, y, z), heading);
                    menu.SetOpen(false);
                }).Hint(info).Dim(!usable);
            };
            for (const auto& e : vise_menu::kTeleportPresets) add(e.name, e.section, e.x, e.y, e.fallback_z, e.heading);
            for (const auto& e : vise_menu::kWorldPoiCatalog) {
                std::string category = e.category;
                for (const auto& cat : vise_menu::kWorldPoiCategories)
                    if (category == cat.id) { category += " " + std::string(cat.label); break; }
                add(e.name, category.c_str(), e.x, e.y, e.z, 0.0f);
            }
        } else {
            for (const auto& e : vise_menu::ped_catalog::kPedCatalog) {
                const auto& cats = vise_menu::ped_catalog::kPedCategories;
                const char* category = e.category_idx < cats.size() ? cats[e.category_idx].name : "NPC";
                if (!match(e.name, category)) continue;
                page.Button(e.name, [this, gate, e, &menu] {
                    if (!gate || !Usable(*gate) || !Valid(ctx_.ped)) return;
                    SpawnPed(ctx_, e.model_hash64);
                    menu.SetOpen(false);
                }).Hint(std::string(category) + " | Spawn NPC, not change protagonist").Dim(!usable);
            }
        }
        if (!matches) page.Section("No matching entries");
        else if (matches > shown) page.Section("Showing first 60; type more to narrow results");
    }

    void BuildSearchAll(shvi::ui::Menu& menu) {
        if (!searchAllPage_) return;
        auto& page = *searchAllPage_;
        page.ClearItems();
        page.SetSearchBar(allQuery_.empty() ? "Search all rows: type a name" : "Search: " + allQuery_);
        const std::string q = SearchKey(allQuery_);
        if (q.empty()) {
            page.Section("Type to search every page");
            return;
        }
        struct Hit {
            int rank;
            Feature* f;
            int setting;
        };
        std::vector<Hit> hits;
        for (Feature& f : features_) {
            if (!VisibleInMenu(f)) continue;
            int r = RankLabel(f.label, q);
            if (r < 0 && (SearchKey(SectionOf(f)).find(q) != std::string::npos || SearchKey(CategoryTitle(f.cat)).find(q) != std::string::npos)) r = 4;
            if (r < 0 && SearchKey(f.id).find(q) != std::string::npos) r = 5;
            if (r >= 0) hits.push_back({r, &f, -1});
        }
        const std::vector<SettingRow> rows = SettingRows();
        for (std::size_t i = 0; i < rows.size(); ++i) {
            int r = RankLabel(rows[i].label, q);
            if (r < 0 && SearchKey("settings").find(q) != std::string::npos) r = 4;
            if (r >= 0) hits.push_back({r + 1, nullptr, static_cast<int>(i)});  // settings after equal feature matches
        }
        std::stable_sort(hits.begin(), hits.end(), [this](const Hit& a, const Hit& b) { if(a.rank!=b.rank)return a.rank<b.rank;return a.f&&IsFavorite(a.f->id)&&(!b.f||!IsFavorite(b.f->id)); });
        int shown = 0;
        if (vehicleSearchPage_ && RankLabel("Search vehicles", q) >= 0) {
            page.Submenu("Search vehicles", *vehicleSearchPage_).Tag("Spawn", kTagCount).Hint("Spawn / Models:  type a model name or hex ID");
            ++shown;
        }
        for (const Hit& h : hits) {
            if (shown >= kMaxSearchRows) break;
            if (h.f) AddFeatureRow(page, *h.f, menu, true);
            else AddSettingRow(page, rows[static_cast<std::size_t>(h.setting)], true);
            ++shown;
        }
        if (!shown) page.Section("No matching rows");
    }

    // ---------------------------------------------------------------- 2.1.4: Super strength and Fly (Z-ROX)
    static constexpr const char* kDamageTypeMultiplier = "_0x3E81CFC1C0233E07";  // SET_PED_DAMAGE_TYPE_MULTIPLIER (Z-ROX layout)
    static constexpr std::int32_t kDamageFall = 10;                                // Z-ROX DamageType::FALL
    static constexpr float kStrongRun = 2.0f, kJumpUp = 9.0f, kJumpAhead = 4.0f;  // Z-ROX STRONG_RUN, JUMP_UP, JUMP_AHEAD
    static constexpr float kFlySpeed = 8.0f, kFlyFast = 25.0f, kFlyClimb = 6.0f;  // Z-ROX FLY_SPEED, FLY_FAST, FLY_CLIMB
    static constexpr float kFlyAccel = 20.0f, kFlyDecel = 28.0f, kHoverPull = 3.0f, kHoverMax = 2.0f, kFlyMaxDt = 0.25f;
    static constexpr float kFlyFloor = 0.6f;  // a descent stops this high above the ground

    bool FeatureOn(const char* id) {
        Feature* f = Find(id);
        return f && f->on;
    }
    void SetFallProof(const Ref& ped, bool on) {
        if (exists_(kDamageTypeMultiplier)) shvi::nativedb::PED::_0x3E81CFC1C0233E07(ped, kDamageFall, on ? 0.0f : 1.0f);
    }
    float RunMultiplier(float set) {
        return exists_("VI_RUN_MULTIPLIER") ? shvi::invoke<float>(shvi::sdk::EngineHash("VI_RUN_MULTIPLIER"), set) : -1.0f;
    }
    void ApplyStrength(Ctx& c, bool on) {
        RunMultiplier(on ? kStrongRun : 1.0f);
        if (on || !FeatureOn("player.fly")) SetFallProof(c.ped, on);
        strengthApplied_ = c.nowMs;
        Notify(on ? "Super strength: on (sprint twice as fast, Space jumps high, no fall damage)" : "Super strength: off");
    }
    void StepStrength(Ctx& c) {
        if (c.nowMs - strengthApplied_ >= 750) {  // kept: a new player ped (death, another character) starts without it
            strengthApplied_ = c.nowMs;
            RunMultiplier(kStrongRun);
            SetFallProof(c.ped, true);
        }
        if (!move_.jump || c.inVehicle || A::IS_ENTITY_IN_AIR(c.ped)) return;  // Z-ROX jump: from the ground, on foot
        const Vec3 fwd = A::GET_ENTITY_FORWARD_VECTOR(c.ped);
        const float ahead = A::GET_ENTITY_SPEED(c.ped) + kJumpAhead;
        A::SET_ENTITY_VELOCITY(c.ped, V(fwd.x * ahead, fwd.y * ahead, kJumpUp));
    }
    void SetFlyBody(const Ref& ped, bool flying) {
        A::SET_PED_GRAVITY(ped, !(flying || FeatureOn("player.nogravity")));
        A::SET_ENTITY_HAS_GRAVITY(ped, !(flying || FeatureOn("player.entitygravity")));
        A::SET_PED_CAN_RAGDOLL(ped, !(flying || FeatureOn("player.noragdoll")));
        SetFallProof(ped, flying || FeatureOn("player.strength"));
    }
    void ApplyFly(Ctx& c, bool on) {
        flyVel_ = V(0, 0, 0);
        flyHold_.reset();
        flyLastMs_ = c.nowMs;
        flyAsserted_ = c.nowMs;
        SetFlyBody(c.ped, on);
        if (!on) {
            Notify("Fly: off");
            return;
        }
        if (!c.inVehicle) {  // Z-ROX: lifted 0.5 m off the ground, rising gently
            MoveTo(c, Add(A::GET_ENTITY_COORDS(c.ped, true), V(0, 0, 0.5f)));
            A::SET_ENTITY_VELOCITY(c.ped, V(0, 0, 1.0f));
        }
        Notify(FeatureOn("tp.noclip") ? "Fly: on, once No-clip is off" : "Fly: on (W A S D, Space up, Ctrl or C down, Shift faster)");
    }
    void StepFly(Ctx& c) {
        const float dt = std::min(kFlyMaxDt, static_cast<float>(c.nowMs - flyLastMs_) / 1000.0f);
        flyLastMs_ = c.nowMs;
        if (c.inVehicle || FeatureOn("tp.noclip")) {  // Z-ROX: seated, or under No-clip, Fly waits
            flyVel_ = V(0, 0, 0);
            flyHold_.reset();
            return;
        }
        if (c.nowMs - flyAsserted_ >= 1000) {  // the game may give a new or reset ped its gravity back
            flyAsserted_ = c.nowMs;
            SetFlyBody(c.ped, true);
        }
        // fly_velocity: along where the camera looks, by the keys, and up or down
        const Vec3 rot = A::GET_GAMEPLAY_CAM_ROT(2);
        const float yaw = rot.z * 0.0174532925f, pitch = rot.x * 0.0174532925f;
        const Vec3 fwd = V(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
        const float flat = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
        const Vec3 right = flat > 1e-3f ? V(fwd.y / flat, -fwd.x / flat, 0) : V(0, 0, 0);
        auto unit = [](float v) { return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v; };
        Vec3 target = Mul(Add(Mul(fwd, unit(move_.ahead)), Mul(right, unit(move_.side))), move_.fast ? kFlyFast : kFlySpeed);
        target.z += unit(move_.up) * kFlyClimb;
        // eased_velocity: towards the target by at most FLY_ACCEL (speeding up) or FLY_DECEL (slowing down) per second
        const float step = (Len(target) < Len(flyVel_) ? kFlyDecel : kFlyAccel) * dt;
        const Vec3 d = Sub(target, flyVel_);
        flyVel_ = Len(d) <= step || Len(d) < 1e-6f ? target : Add(flyVel_, Mul(d, step / Len(d)));
        Vec3 v = flyVel_;
        const Vec3 pos = A::GET_ENTITY_COORDS(c.ped, true);
        if (Len(target) < 0.05f && Len(flyVel_) < 0.5f) {  // hover_pull: keys let go, hold the place it came to rest
            if (!flyHold_) flyHold_ = pos;
            Vec3 pull = Mul(Sub(*flyHold_, pos), kHoverPull);
            if (Len(pull) > kHoverMax) pull = Mul(pull, kHoverMax / Len(pull));
            v = Add(v, pull);
        } else {
            flyHold_.reset();
        }
        if (v.z < 0 && A::GET_ENTITY_HEIGHT_ABOVE_GROUND(c.ped, false) < kFlyFloor) v.z = 0;
        A::SET_ENTITY_VELOCITY(c.ped, v);
    }

    // ---------------------------------------------------------------- 2.1.5: money and items (Z-ROX)
    static constexpr std::uint32_t kCashItem = 0x7C407083u;    // CURRENCY_CASH
    static constexpr std::uint32_t kBodyArmour = 0xA4D3299Cu;  // "Body Armor" (Z-ROX ITEM_BODY_ARMOR)
    static constexpr std::int64_t kWalletLimit = 20000, kFillNoLimit = 1000000, kMostBank = 999999999999ll;
    static constexpr std::int64_t kCashAmounts[5] = {1000, 10000, 100000, 1000000, 10000000};
    static constexpr std::int64_t kBankSteps[3] = {100000, 1000000, 100000000};
    static constexpr std::uint32_t kMoneyAnyThreadMs = 750, kMoneyTimeoutMs = 6000, kMoneyCheckMs = 700;

public:
    static std::string Dollars(std::int64_t n) {
        const std::string digits = std::to_string(n < 0 ? -n : n);
        std::string out = n < 0 ? "-$" : "$";
        for (std::size_t i = 0; i < digits.size(); ++i) {
            if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
            out += digits[i];
        }
        return out;
    }
    // Z-ROX bank.rs after(): the balance after a step, within 0 and the most (a larger balance is kept when adding).
    static std::int64_t BankAfter(std::int64_t now, std::int64_t step) {
        if (step < 0) return now + step > 0 ? now + step : 0;
        const std::int64_t most = now > kMostBank ? now : kMostBank;
        return now > most - step ? most : now + step;
    }
    bool MoneyBusy() const { return moneyOp_.has_value(); }

private:
    struct MoneyOp {
        bool bank = false;
        std::uint32_t item = 0;
        std::int64_t amount = 0;  // give: how many; bank: the signed step
        std::int64_t before = 0;
        std::uint32_t start = 0, checkAt = 0;
        bool sent = false, quiet = false;
    };
    std::int64_t CashNow(int which) {
        return exists_("VI_CASH") ? shvi::invoke<std::int64_t>(shvi::sdk::EngineHash("VI_CASH"), which) : -1;
    }
    std::int64_t ItemCountNow(std::uint32_t item) {
        return exists_("VI_ITEM_COUNT") ? shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_ITEM_COUNT"), item) : -1;
    }
    bool StartMoneyOp(const MoneyOp& op) {
        if (moneyOp_) {
            if (!op.quiet) Notify("Still busy with the last money request");
            return false;
        }
        moneyOp_ = op;
        moneyOp_->start = ctx_.nowMs;
        StepMoney();
        return true;
    }
    bool StartGive(std::uint32_t item, std::int64_t amount, bool quiet) {
        MoneyOp op;
        op.item = item;
        op.amount = amount;
        op.quiet = quiet;
        op.before = item == kCashItem ? CashNow(0) : ItemCountNow(item);
        return StartMoneyOp(op);
    }
    void StartBank(int sign) {
        const Feature* s = Find("money.bankstep");
        MoneyOp op;
        op.bank = true;
        op.amount = sign * kBankSteps[s && s->i >= 0 && s->i < 3 ? s->i : 1];
        StartMoneyOp(op);
    }
    std::string GiveRefused(std::uint32_t item, int code) const {
        const bool cash = item == kCashItem;
        switch (code) {
        case -4: return cash ? "The wallet takes no more cash: it is at the game's limit (No wallet limit lifts it). The bank is separate"
                             : "No room for body armour yet: it needs the bag you get later in the story";
        case -2: return "The player has no inventory right now";
        case -1: return "The game has no such item";
        case -7: return "That amount is out of range";
        default: return std::string(cash ? "Giving cash" : "Giving body armour") + " failed (code " + std::to_string(code) + ")";
        }
    }
    // One money request at a time. Like weapon giving, the inventory calls want the main story script's tick;
    // after 0.75 s any script tick is used.
    void StepMoney() {
        if (!moneyOp_) return;
        MoneyOp& op = *moneyOp_;
        const std::uint32_t now = ctx_.nowMs;
        const bool anyThread = now - op.start >= kMoneyAnyThreadMs;
        if (!op.sent && now - op.start > kMoneyTimeoutMs) {
            const bool quiet = op.quiet;
            moneyOp_.reset();
            if (!quiet) Notify("Money: the game did not take the request in time");
            return;
        }
        if (op.bank) {
            const std::int64_t cur = CashNow(1);
            if (cur < 0) {
                moneyOp_.reset();
                Notify("The bank balance could not be read");
                return;
            }
            const std::int64_t want = BankAfter(cur, op.amount);
            const std::int64_t got = shvi::invoke<std::int64_t>(shvi::sdk::EngineHash("VI_SET_BANK"), want, anyThread);
            if (got == -3) return;  // waits for the story tick
            moneyOp_.reset();
            if (got >= 0) {
                Log("trainer: bank " + std::to_string(cur) + " -> " + std::to_string(got) + " (asked " + std::to_string(want) + ")");
                Notify("Bank: " + Dollars(got));
            } else if (got == -1) {
                Notify("This character has no bank money to change (the bank belongs to Jason and Lucia)");
            } else {
                Notify("The bank balance could not be changed (code " + std::to_string(got) + ")");
            }
            return;
        }
        if (!op.sent) {
            const int r = shvi::invoke<std::int32_t>(shvi::sdk::EngineHash("VI_GIVE_ITEM"), op.item,
                                                     static_cast<std::int32_t>(op.amount), anyThread);
            if (r == 3) return;  // waits for the story tick
            if (r != 1) {
                const MoneyOp failed = op;
                moneyOp_.reset();
                if (!failed.quiet) Notify(GiveRefused(failed.item, r));
                return;
            }
            op.sent = true;
            op.checkAt = now + kMoneyCheckMs;  // it lands on a later frame: say what really arrived then
            return;
        }
        if (static_cast<std::int32_t>(now - op.checkAt) < 0) return;
        const MoneyOp done = op;
        moneyOp_.reset();
        if (done.quiet) return;
        if (done.item == kCashItem) {
            const std::int64_t after = CashNow(0);
            const std::int64_t got = after - done.before;
            if (after < 0 || done.before < 0) Notify("Gave " + Dollars(done.amount));
            else if (got >= done.amount) Notify("+" + Dollars(done.amount) + ": " + Dollars(after) + " on hand");
            else Notify("+" + Dollars(got > 0 ? got : 0) + ": the wallet is full at " + Dollars(after) +
                        ", the game's limit for cash on hand (No wallet limit lifts it)");
        } else {
            const std::int64_t n = ItemCountNow(done.item);
            Notify(n > done.before ? "Body armour: " + std::to_string(n) + " in the inventory; put one on from there"
                                   : "Body armour did not arrive (the inventory has no place for it yet)");
        }
    }

private:
    static constexpr int kSlots = 9;
    struct Slot {
        Vec3 pos{};
        float heading = 0;
        bool used = false;
    };
    std::vector<Feature> features_;
    std::vector<ModelKey> models_;
    shvi::ui::Page* vehicleSearchPage_ = nullptr;
    std::string vehicleQuery_;
    shvi::ui::Page* scenarioPage_ = nullptr;
    shvi::ui::Page* locationPage_ = nullptr;
    shvi::ui::Page* pedPage_ = nullptr;
    std::string scenarioQuery_, locationQuery_, pedQuery_;
    Slot slots_[kSlots]{};
    Ctx ctx_;
    std::optional<WaypointLanding> waypoint_;
    Exists exists_;
    Clock clock_;
    std::function<bool()> canScriptCall_;
    ScriptCall callScript_;
    PinFn pinScript_;
    UnpinFn unpinScript_;
    std::string status_;
    std::string notice_;
    std::uint32_t noticeTime_ = 0;
    Ref registrationVehicle_{};
    std::uint32_t registrationStart_ = 0, registrationChecked_ = 0, registrationSerial_ = 0;
    std::uint32_t registrationGrant_ = 0, registrationPrevious_ = 0;
    std::uint32_t registrationCharacter_ = 0x072B3FF4u;  // 2.1.0: whose personal vehicle (Jason unless Lucia was opted in)
    bool registrationCheckOnly_ = false;                 // 2.1.0: "Check my personal vehicle" never sends the grant
    bool registrationSent_ = false, registrationFinalized_ = false;
    std::uint32_t lastTick_ = 0;
    float noclipInput_ = 0.0f;
    bool haveCore_ = false;
    // 2.1.4
    MoveInput move_{};
    std::uint32_t strengthApplied_ = 0, flyLastMs_ = 0, flyAsserted_ = 0;
    Vec3 flyVel_{};
    std::optional<Vec3> flyHold_;
    std::vector<std::string> pendingApply_;
    std::string storageDir_, lastSettings_;
    std::vector<Place> places_;
    std::vector<int> placeRows_;
    int placeMode_ = 0, renaming_ = -1, searchRootRow_ = -1;
    bool placesDirty_ = false, pendingPlaceOk_ = false;
    Vec3 pendingPlace_{};
    float pendingHeading_ = 0;
    std::string nameQuery_, allQuery_;
    shvi::ui::Page* placesPage_ = nullptr;
    shvi::ui::Page* namePage_ = nullptr;
    shvi::ui::Page* searchAllPage_ = nullptr;
    // 2.1.5
    std::optional<MoneyOp> moneyOp_;
    bool walletLifted_ = false;
};

}  // namespace trainer
