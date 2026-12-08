/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * victory_density: crowd and traffic density for the launcher's World density and draw distance rows
 * (Classy's launcher uses the same variables).
 *
 * A ScriptHook VI plugin (plain C, ABI 1). Every frame it calls the game's
 * density functions with the multipliers the launcher passes in its Game Options:
 *   VICTORY_WORLD_PED_DENSITY      pedestrians on foot and in scenarios
 *   VICTORY_WORLD_TRAFFIC_DENSITY  moving traffic
 *   VICTORY_WORLD_PARKED_DENSITY   parked cars
 * Each is 0.0 to 1.0 (1.0 is the game's own). A variable that is not set, or not
 * a number in that range, leaves that density to the game. It also sets draw
 * distances and vehicle detail (see "Draw distances" below). Story Mode only: the
 * host stops every plugin as soon as it sees an online session.
 *
 * Built with VIctoryTrainer (CMake target victory_density -> shvi/plugins/victory_density.asi).
 * Classy's build copies it into the bundled VIctoryTrainer profile next to trainer.asi.
 */
#include <shvi/shvi.h>

#include <stdio.h>
#include <stdlib.h>

static const shvi_api* g_api;

typedef struct {
    const char* env;
    const char* label;
    const char* natives[2];
    float value;
    int active;
    int available[2];
} Knob;

static Knob g_knobs[] = {
    {"VICTORY_WORLD_PED_DENSITY", "pedestrians", {"SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", "SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME"}},
    {"VICTORY_WORLD_TRAFFIC_DENSITY", "traffic", {"SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", "SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME"}},
    {"VICTORY_WORLD_PARKED_DENSITY", "parked cars", {"SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", NULL}},
};
#define KNOBS (sizeof(g_knobs) / sizeof(g_knobs[0]))

/* The multiplier `name` asks for: 0.0 to 1.0, else not active. */
static int read_multiplier(const char* name, float* out) {
    const char* text = getenv(name);
    char* end;
    float value;
    if (!text || !*text) return 0;
    value = strtof(text, &end);
    while (*end == ' ' || *end == '\t') ++end;
    if (end == text || *end || !(value >= 0.0f && value <= 1.0f)) return 0;
    *out = value;
    return 1;
}

static int exists(const char* native) {
    if (!native) return 0;
    if (!SHVI_API_HAS(g_api, native_exists)) return 1;
    return g_api->native_exists(shvi_engine_hash(native));
}

static void call_float(const char* native, float value) {
    g_api->native_init(shvi_engine_hash(native));
    g_api->native_push64(shvi_f2u(value));
    g_api->native_call();
}

/* --- Draw distances ------------------------------------------------------
 * VICTORY_WORLD_PED_DISTANCE and VICTORY_WORLD_VEHICLE_DISTANCE
 * (metres, 10 to 2000): every live entity of that
 * kind gets SET_ENTITY_LOD_DIST, the distance past which the game does not draw
 * it. VICTORY_WORLD_VEHICLE_LOD (0.1 to 1.0): SET_VEHICLE_LOD_MULTIPLIER, lower
 * detail models sooner. The player, the player's vehicle and mission entities
 * are left alone. Applied again twice a second, for entities that appear. */
typedef struct {
    const char* env;
    const char* label;
    uint32_t kind;
    int metres;
} Reach;

static Reach g_reach[] = {
    {"VICTORY_WORLD_PED_DISTANCE", "people", SHVI_ENTITY_PED, 0},
    {"VICTORY_WORLD_VEHICLE_DISTANCE", "vehicles", SHVI_ENTITY_VEHICLE, 0},
};
#define REACHES (sizeof(g_reach) / sizeof(g_reach[0]))
/* Props are not done: making a script handle for each of the ~4,300 objects
 * (world_get_all with refs) trips the game's assert at 0x140D3BBEF from the
 * handle maker 0x1402A6520, and the game crashes (2026-11-28). People (~30) and
 * vehicles (~150) are the sizes the trainer already makes handles for; a list
 * longer than this is cut here too. */
#define MAX_ENTITIES 512
static shvi_entity_ref g_entities[MAX_ENTITIES];
static float g_vehicle_lod;

static int read_metres(const char* name) {
    const char* text = getenv(name);
    char* end;
    long value;
    if (!text || !*text) return 0;
    value = strtol(text, &end, 10);
    while (*end == ' ' || *end == '\t') ++end;
    if (end == text || *end || value < 10 || value > 2000) return 0;
    return (int)value;
}

static int same(shvi_entity_ref a, shvi_entity_ref b) { return a.lo == b.lo && a.hi == b.hi; }

static shvi_entity_ref call_ref(const char* native, const shvi_entity_ref* of) {
    shvi_entity_ref r;
    uint64_t* out;
    g_api->native_init(shvi_engine_hash(native));
    if (of) {
        g_api->native_push64(of->lo);
        g_api->native_push64(of->hi);
        g_api->native_push64(0); /* GET_VEHICLE_PED_IS_USING's bool */
    }
    out = g_api->native_call();
    r.lo = out[0];
    r.hi = out[1];
    return r;
}

static int is_mission(shvi_entity_ref e) {
    g_api->native_init(shvi_engine_hash("IS_ENTITY_A_MISSION_ENTITY"));
    g_api->native_push64(e.lo);
    g_api->native_push64(e.hi);
    return (int)(g_api->native_call()[0] & 1);
}

/* Entities of the kind being done, and how far through them this pass is. */
static int g_count, g_next;
#define PER_FRAME 256

/* Sets up to PER_FRAME entities of `r`'s list; returns 1 when the list is done. */
static int apply_reach(const Reach* r, shvi_entity_ref me, shvi_entity_ref ride) {
    int end = g_next + PER_FRAME, i;
    if (end > g_count) end = g_count;
    for (i = g_next; i < end; ++i) {
        shvi_entity_ref e = g_entities[i];
        if ((!e.lo && !e.hi) || same(e, me) || same(e, ride)) continue;
        g_api->native_init(shvi_engine_hash("DOES_ENTITY_EXIST"));
        g_api->native_push64(e.lo);
        g_api->native_push64(e.hi);
        if (!(g_api->native_call()[0] & 1) || is_mission(e)) continue;
        if (r->metres) {
            g_api->native_init(shvi_engine_hash("SET_ENTITY_LOD_DIST"));
            g_api->native_push64(e.lo);
            g_api->native_push64(e.hi);
            g_api->native_push64((uint64_t)(uint32_t)r->metres);
            g_api->native_call();
        }
        if (r->kind == SHVI_ENTITY_VEHICLE && g_vehicle_lod > 0.0f) {
            g_api->native_init(shvi_engine_hash("SET_VEHICLE_LOD_MULTIPLIER"));
            g_api->native_push64(e.lo);
            g_api->native_push64(e.hi);
            g_api->native_push64(shvi_f2u(g_vehicle_lod));
            g_api->native_call();
        }
    }
    g_next = end;
    return g_next >= g_count;
}

/* Whether `r` has anything to do. */
static int reach_on(const Reach* r) { return r->metres || (r->kind == SHVI_ENTITY_VEHICLE && g_vehicle_lod > 0.0f); }

static void script_main(void* user) {
    char text[256];
    size_t i, j;
    int any = 0, reach = 0, kind = -1, wait = 0;
    int tools;
    (void)user;
    tools = SHVI_API_HAS(g_api, world_get_all) && exists("SET_ENTITY_LOD_DIST") && exists("PLAYER_PED_ID")
         && exists("GET_VEHICLE_PED_IS_USING") && exists("IS_ENTITY_A_MISSION_ENTITY") && exists("DOES_ENTITY_EXIST");
    {
        float lod;
        if (read_multiplier("VICTORY_WORLD_VEHICLE_LOD", &lod) && lod >= 0.1f) {
            if (tools && exists("SET_VEHICLE_LOD_MULTIPLIER")) {
                g_vehicle_lod = lod;
                snprintf(text, sizeof(text), "victory_density: vehicle detail x%.2f (VICTORY_WORLD_VEHICLE_LOD)", lod);
            } else {
                snprintf(text, sizeof(text), "victory_density: vehicle detail: a function it needs is not in this build; left to the game");
            }
            g_api->log(text);
        }
    }
    if (getenv("VICTORY_WORLD_OBJECT_DISTANCE") && *getenv("VICTORY_WORLD_OBJECT_DISTANCE"))
        g_api->log("victory_density: VICTORY_WORLD_OBJECT_DISTANCE is ignored (props crash the game's handle maker)");
    for (i = 0; i < REACHES; ++i) {
        Reach* r = &g_reach[i];
        r->metres = read_metres(r->env);
        if (r->metres && !tools) {
            g_api->log("victory_density: draw distances: a function they need is not in this build; left to the game");
            r->metres = 0;
        }
        if (r->metres) {
            snprintf(text, sizeof(text), "victory_density: %s drawn to %d m (%s)", r->label, r->metres, r->env);
            g_api->log(text);
        }
        if (reach_on(r)) reach = 1;
    }
    for (i = 0; i < KNOBS; ++i) {
        Knob* k = &g_knobs[i];
        k->active = read_multiplier(k->env, &k->value);
        for (j = 0; j < 2; ++j) {
            k->available[j] = exists(k->natives[j]);
        }
        if (k->active && !k->available[0] && !k->available[1]) {
            snprintf(text, sizeof(text), "victory_density: %s: no density function in this build; left to the game", k->label);
            g_api->log(text);
            k->active = 0;
        }
        if (k->active) {
            snprintf(text, sizeof(text), "victory_density: %s at %.2f (%s)", k->label, k->value, k->env);
            g_api->log(text);
            any = 1;
        }
    }
    if (!any && !reach) {
        g_api->log("victory_density: no density or draw distance set in the launcher; nothing to do");
        return;
    }
    for (;;) {
        for (i = 0; i < KNOBS; ++i) {
            const Knob* k = &g_knobs[i];
            if (!k->active) continue;
            for (j = 0; j < 2; ++j) {
                if (k->available[j]) call_float(k->natives[j], k->value);
            }
        }
        /* Draw distances: one kind at a time, PER_FRAME entities a frame, then
         * the next kind after a short pause (so new entities get it within a second
         * or so, without a long frame when there are thousands of props). */
        if (reach) {
            if (kind < 0) {
                if (wait > 0) {
                    --wait;
                } else {
                    static size_t turn;
                    size_t tries;
                    for (tries = 0; tries < REACHES && kind < 0; ++tries) {
                        turn = (turn + 1) % REACHES;
                        if (reach_on(&g_reach[turn])) kind = (int)turn;
                    }
                    if (kind >= 0) {
                        g_count = g_api->world_get_all(g_reach[kind].kind, g_entities, MAX_ENTITIES);
                        if (g_count < 0) g_count = 0;
                        if (g_count > MAX_ENTITIES) g_count = MAX_ENTITIES;
                        g_next = 0;
                    }
                }
            }
            if (kind >= 0) {
                shvi_entity_ref me = call_ref("PLAYER_PED_ID", NULL);
                shvi_entity_ref ride = call_ref("GET_VEHICLE_PED_IS_USING", &me);
                if (apply_reach(&g_reach[kind], me, ride)) {
                    kind = -1;
                    wait = 10;
                }
            }
        }
        g_api->script_wait(0);
    }
}

SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!shvi_api_compatible(api)) return SHVI_E_ABI_MISMATCH;
    g_api = api;
    return api->script_register(SHVI_THIS_MODULE, script_main, NULL);
}
