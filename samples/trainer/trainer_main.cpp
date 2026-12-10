// ScriptHook VI trainer plugin. One source, every platform:
//   PC: trainer.asi -> <game>\shvi\plugins\     PS5: trainer.so -> /data/shvi/plugins/
//
// F4 opens/closes. Numpad 8/2 or arrow keys move, 4/6 or left/right change a value, 5/Enter selects,
// 0/Backspace goes back. F3 or / searches every page. With no-clip on, W/S (or numpad 9/3) move along the
// camera; with Fly on, W A S D, Space, Ctrl or C and Shift fly.
//
// All game logic is in trainer.hpp. This file is the host glue: input, the frame loop and drawing
// through whatever the host binds behind shvi/vi_ui.hpp (the overlay draw list on the Xbox build).
// A feature is offered only when the installed native table binds every native it calls; install
// nativedb/db/<build>/native_table_full.json as <game>\shvi\natives\<build>.json to get the full set.
#include "trainer.hpp"

#include <shvi/platform.h>
#include <shvi/vi_ui.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace {

std::uint32_t NowMs() {
    using namespace std::chrono;
    return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::atomic<bool> g_menuOpen{false};
std::mutex g_inputMutex;
std::deque<std::uint32_t> g_pendingInput;
std::atomic<int> g_forward{0}, g_back{0};
std::array<std::atomic<bool>, 256> g_held{};  // 2.1.3: which keys are down, for releasing input after a search
std::atomic<int> g_jumps{0};                   // 2.1.4: Space presses, for Super strength's jump

void ClearMenuInput() {
    std::lock_guard lock(g_inputMutex);
    g_pendingInput.clear();
}

std::uint32_t PopMenuKey() {
    std::lock_guard lock(g_inputMutex);
    if (g_pendingInput.empty()) return 0;
    const auto key = g_pendingInput.front();
    g_pendingInput.pop_front();
    return key;
}

void OnKey(std::uint32_t vk, int isDown, void*) {
    const bool was = vk < g_held.size() && g_held[vk].exchange(isDown != 0);
    if (vk == 0x20 && isDown && !was) g_jumps.fetch_add(1);
    if (vk == 'W' || vk == shvi::ui::vk::Numpad9) g_forward = isDown ? 1 : 0;
    if (vk == 'S' || vk == shvi::ui::vk::Numpad3) g_back = isDown ? 1 : 0;
    static const shvi::ui::KeyMap keys;
    if (!isDown) return;
    const auto action = keys.Map(vk);
    const bool open=g_menuOpen.load();
    if (!open && action!=shvi::ui::Action::Open) return;
    if (was && (action==shvi::ui::Action::Open || action==shvi::ui::Action::Select)) return;
    const bool textKey = open && (trainer::Trainer::IsVehicleQueryKey(vk) || vk == 0x1B || trainer::Trainer::IsSearchKey(vk) || vk==0x76);
    if (action == shvi::ui::Action::None && !textKey) return;
    std::lock_guard lock(g_inputMutex);
    if (g_pendingInput.size() < 64) g_pendingInput.push_back(vk);
}

// The lines of a text file without their '\n' (like std::getline), or false if it cannot be opened. stdio, not
// <fstream>: iostreams pull libc++'s whole locale machinery into the PS5 image, which must fit in the few MiB
// GTA VI leaves free.
bool ReadLines(const std::string& path, std::vector<std::string>& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string line;
    char buf[512];
    bool any = false;
    while (std::fgets(buf, sizeof(buf), f)) {
        line += buf;
        any = true;
        if (!line.empty() && line.back() == '\n') {
            line.pop_back();
            out.push_back(std::move(line));
            line.clear();
            any = false;
        }
    }
    if (any) out.push_back(std::move(line));
    std::fclose(f);
    return true;
}

// Unattended test: shvi\trainer_autorun.txt, one step per line: "<seconds> <feature id> [on|off|number]".
// Seconds count from the first frame in which the player ped exists. Each step and a status line every
// ten seconds go to shvi.log, so a run can be judged from the log alone.
struct AutoStep {
    float at = 0;
    std::string id, arg;
    bool done = false;
};
std::vector<AutoStep> LoadAutorun(const std::string& shviDir) {
    std::vector<AutoStep> steps;
    std::vector<std::string> lines;
    ReadLines(shviDir + "trainer_autorun.txt", lines);
    for (const std::string& line : lines) {
        if (line.empty() || line[0] == '#') continue;
        AutoStep st;
        char id[96] = {}, arg[64] = {};
        if (std::sscanf(line.c_str(), "%f %95s %63s", &st.at, id, arg) >= 2) {
            st.id = id;
            st.arg = arg;
            steps.push_back(st);
        }
    }
    return steps;
}

// One autorun or command step: a feature id with an optional value, or a settings pseudo step. Logs what it did.
void RunStep(trainer::Trainer& t, const std::string& id, const std::string& arg, const char* when) {
    char b[320];
    if (id == "settings.experimental") {
        t.settings.allowExperimental = arg != "off";
        t.Refresh();
        std::snprintf(b, sizeof(b), "trainer: %s experimental features %s", when, t.settings.allowExperimental ? "allowed" : "locked");
        shvi::api()->log(b);
        return;
    }
    if (id == "settings.pintask") { t.settings.pinTask = arg != "off"; return; }
    if (id == "settings.luciapersonal") { t.settings.luciaPersonal = arg == "on"; return; }
    if (id == "weapon.givehash") {  // 2.1.3: give one weapon by hash or name (the search page's first result)
        const bool ok = t.GiveWeaponByQuery(arg);
        std::snprintf(b, sizeof(b), "trainer: %s weapon.givehash %s -> %s", when, arg.c_str(), ok ? "queued" : "refused");
        shvi::api()->log(b);
        return;
    }
    if (id == "settings.runblocked") {
        t.settings.runBlocked = arg != "off";
        t.Refresh();
        std::snprintf(b, sizeof(b), "trainer: %s blocked features %s", when, t.settings.runBlocked ? "allowed" : "off");
        shvi::api()->log(b);
        return;
    }
    trainer::Feature* f = t.Find(id);
    if (!f) {
        std::snprintf(b, sizeof(b), "trainer: %s %s: no such feature", when, id.c_str());
        shvi::api()->log(b);
        return;
    }
    if (f->kind == trainer::Kind::Toggle) f->on = arg != "off";
    else if ((f->kind == trainer::Kind::Int || f->kind == trainer::Kind::Choice) && !arg.empty()) f->i = std::atoi(arg.c_str());
    else if (f->kind == trainer::Kind::Float && !arg.empty()) f->f = static_cast<float>(std::atof(arg.c_str()));
    bool ok = t.Activate(*f);
    std::snprintf(b, sizeof(b), "trainer: %s %s %s -> %s%s%s", when, id.c_str(), arg.c_str(), ok ? "called" : "refused",
                  f->available ? "" : " missing ", f->available ? "" : f->missing.c_str());
    shvi::api()->log(b);
}

// "call NAME arg..." in a command file: one native by name, for read-backs while testing a feature. Arguments:
// ped / veh (the player's ped or vehicle, two cells), i:N, u:HEX, f:X, b:0|1. Logs the first two return cells.
void CallNative(trainer::Trainer& t, const std::string& line) {
    char name[96] = {};
    int used = 0;
    if (std::sscanf(line.c_str(), "call %95s%n", name, &used) < 1) return;
    const shvi_api* a = shvi::api();
    std::uint64_t hash = shvi_engine_hash(name);
    char b[320];
    if (!a->native_exists || !a->native_exists(hash)) {
        std::snprintf(b, sizeof(b), "trainer: call %s: not bound", name);
        a->log(b);
        return;
    }
    a->native_init(hash);
    const char* p = line.c_str() + used;
    for (char tok[64]; std::sscanf(p, "%63s%n", tok, &used) == 1; p += used) {
        std::string s = tok;
        const auto& c = t.Context();
        if (s == "ped" || s == "veh") {
            const trainer::Ref& r = s == "ped" ? c.ped : c.veh;
            a->native_push64(r.lo);
            a->native_push64(r.hi);
        } else if (s.rfind("i:", 0) == 0) a->native_push64(static_cast<std::uint64_t>(static_cast<std::int64_t>(std::atoll(s.c_str() + 2))));
        else if (s.rfind("u:", 0) == 0) a->native_push64(std::strtoull(s.c_str() + 2, nullptr, 16));
        else if (s.rfind("f:", 0) == 0) a->native_push64(shvi_f2u(static_cast<float>(std::atof(s.c_str() + 2))));
        else if (s.rfind("b:", 0) == 0) a->native_push64(std::atoi(s.c_str() + 2) ? 1 : 0);
    }
    const std::uint64_t* r = a->native_call();
    std::snprintf(b, sizeof(b), "trainer: call %s -> 0x%llX 0x%llX (as float %.3f, as int %d)", line.c_str() + 5, (unsigned long long)r[0],
                  (unsigned long long)r[1], shvi_u2f(r[0]), static_cast<int>(static_cast<std::int32_t>(r[0])));
    a->log(b);
}

// Commands for a test run: shvi\trainer_cmd.txt, one "<feature id> [on|off|number]" per line, read and deleted
// when it appears. "wait <ms>" pauses between lines; "call ..." calls a native (CallNative). Nothing happens while
// the file does not exist.
struct CommandFile {
    std::string path;
    std::vector<std::pair<std::string, std::string>> queue;
    std::uint32_t lastPoll = 0, resumeAt = 0;
    void Step(trainer::Trainer& t, std::uint32_t now) {
        if (queue.empty() && now - lastPoll > 500) {
            lastPoll = now;
            std::vector<std::string> lines;
            if (!ReadLines(path, lines)) return;
            for (std::string& line : lines) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (line.empty() || line[0] == '#') continue;
                char id[96] = {}, arg[64] = {};
                if (line.rfind("call ", 0) == 0) queue.emplace_back("call", line);
                else if (std::sscanf(line.c_str(), "%95s %63s", id, arg) >= 1) queue.emplace_back(id, arg);
            }
            std::remove(path.c_str());
        }
        while (!queue.empty() && now >= resumeAt) {
            auto [id, arg] = queue.front();
            queue.erase(queue.begin());
            if (id == "wait") { resumeAt = now + static_cast<std::uint32_t>(std::atoi(arg.c_str())); return; }
            if (id == "call") { CallNative(t, arg); continue; }
            RunStep(t, id, arg, "cmd");
        }
    }
};

void ScriptMain(void*) {
    using namespace shvi;
    static trainer::Trainer t;  // resource callback user pointer remains valid for process lifetime
    ui::Style style;
    style.maxVisible = 16;
    vi::EngineBackend backend;

    // The shvi folder, from this plugin's own path (<game>\shvi\plugins\trainer.asi, or /data/shvi/ on
    // PS5). Not from the process exe: under a host such as VIctory that is the host's exe, not the game's.
    std::string shviDir;
    {
        char dir[1024] = {};
        shvi_mod_data_dir(dir, sizeof(dir));
        shviDir = dir;
    }
    // Optional model list for the spawner: shvi\trainer_models.txt, one model name or 0xHASH per line.
    {
        // 2.0.1+: the searchable catalog (trainer_vehicle_catalog.txt) first, then the user's own trainer_models.txt.
        std::vector<std::string> models;
        for (const char* file : {"trainer_vehicle_catalog.txt", "trainer_models.txt"}) {
            std::vector<std::string> lines;
            ReadLines(shviDir + file, lines);
            for (std::string& line : lines) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
                if (!line.empty()) models.push_back(line);
            }
        }
        t.SetModelList(models);
        t.SetModelFile(shviDir + "trainer_models.txt");
    }
    // 2.1.4: remembered switches and values (trainer_settings.txt) and saved places (trainer_places.txt).
    t.SetStorageDir(shviDir);
    { // User-supplied named objects; bounded, no unlicensed game-derived catalog.
        std::vector<std::string> rows;ReadLines(shviDir+"trainer_objects.txt",rows);
        std::vector<std::pair<trainer::ModelKey,std::string>> entries;
        for(const auto& row:rows) {if(row.empty()||row[0]=='#'||row.size()>160)continue;const auto hash=trainer::ParseHashEntry(row);if(hash)entries.emplace_back(hash,row);if(entries.size()>=2048)break;}
        t.SetObjectCatalog(entries);
    }

    std::vector<AutoStep> autorun = LoadAutorun(shviDir);
    CommandFile commands;
    commands.path = shviDir + "trainer_cmd.txt";
    std::uint32_t worldSince = 0, lastStatusLog = 0;
    if (!autorun.empty()) {
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: autorun with %zu step(s)", autorun.size());
        api()->log(b);
    }

    auto menu = std::make_unique<ui::Menu>("VI TRAINER");
    std::uint32_t lastRefresh = 0;
    bool built = false, lastExperimental = t.settings.allowExperimental;
    // 2.1.3: after a search page closes, the game's controls stay off until the keys held at that moment
    // are released (at most a second), so the Enter or Esc that closed it never reaches the game.
    bool wasSearching = false;
    bool wasEditorClick=false;
    std::uint32_t releaseUntil = 0;
    std::vector<std::uint32_t> heldAtClose;
    int lastUsable = -1, keyLog = 0;

    {
        char b[96];
        std::snprintf(b, sizeof(b), "trainer: started, F4 opens the menu (VIctoryTrainer %s)", trainer::kVictoryTrainerVersion);
        api()->log(b);
    }
    for (;;) {
        // The host binds its native table once the game is ready; look again every two seconds and
        // rebuild the menu when what is usable changed.
        std::uint32_t now = NowMs();
        if (!built || now - lastRefresh > 2000 || lastExperimental != t.settings.allowExperimental) {
            lastRefresh = now;
            t.Refresh();
            if (built && t.SaveSettingsIfChanged()) api()->log("trainer: remembered switches and values saved");
            int usable = 0;
            for (auto& f : t.Features()) usable += t.Usable(f) ? 1 : 0;
            if (!built || usable != lastUsable || lastExperimental != t.settings.allowExperimental) {
                bool wasOpen = built && menu->IsOpen();
                std::vector<int> path = built ? menu->Path() : std::vector<int>{};
                menu = std::make_unique<ui::Menu>("VI TRAINER");
                t.BuildMenu(*menu);
                menu->RestorePath(path);
                menu->SetOpen(wasOpen);
                if (usable != lastUsable) t.LogAvailability();
                lastUsable = usable;
                lastExperimental = t.settings.allowExperimental;
                built = true;
            }
        }

        t.SetNoclipInput(t.IsSearchOpen(*menu) ? 0.0f : static_cast<float>(g_forward.load() - g_back.load()));
        {  // 2.1.4: Fly and Super strength read the keys directly; nothing while a page takes typed text
            auto down = [](std::uint32_t vk) { return g_held[vk].load(); };
            trainer::Trainer::MoveInput in;
            const int jumps = g_jumps.exchange(0);
            if (!t.IsSearchOpen(*menu)) {
                in.ahead = static_cast<float>((down('W') ? 1 : 0) - (down('S') ? 1 : 0));
                in.side = static_cast<float>((down('D') ? 1 : 0) - (down('A') ? 1 : 0));
                const bool sink = down(0x11) || down(0xA2) || down(0xA3) || down('C');
                in.up = static_cast<float>((down(0x20) ? 1 : 0) - (sink ? 1 : 0));
                in.fast = down(0x10) || down(0xA0) || down(0xA1);
                in.jump = jumps > 0;
            }
            t.SetMoveInput(t.ViseCameraActive() ? trainer::Trainer::MoveInput{} : in);
            trainer::vise_bridge::CameraInput cam;
            if (!menu->IsOpen() && !t.IsSearchOpen(*menu)) {
                cam.ahead=in.ahead; cam.side=in.side;
                cam.up=static_cast<float>((down(0x20)||down('E'))-(down(0x11)||down('Q')));
                cam.pitch=static_cast<float>(down('I')-down('K'));
                cam.yaw=static_cast<float>(down('J')-down('L'));
                cam.fast=in.fast; cam.slow=down(0x12); cam.resetRoll=down('R');
            }
            if(SHVI_API_HAS(api(),mouse_delta_read)&&api()->mouse_delta_read) {
                std::int32_t dx=0,dy=0;api()->mouse_delta_read(&dx,&dy);
                auto* mouse=t.Find("editor.mouse");
                if(mouse&&mouse->on&&t.ViseCameraActive()&&!menu->IsOpen()) {
                    cam.mouseYaw=-std::clamp(dx,-500,500)*0.002f;
                    cam.mousePitch=-std::clamp(dy,-500,500)*0.002f;
                }
            }
            const bool click=down(0x01);
            if(click&&!wasEditorClick&&t.EditorControlsActive()&&!menu->IsOpen())t.EditorPick(down(0x10)||down(0xA0)||down(0xA1));
            wasEditorClick=click;
            t.SetViseCameraInput(cam);
        }
        t.Tick(menu->IsOpen());

        if (!autorun.empty() && trainer::Valid(t.Context().ped)) {
            if (!worldSince) {
                worldSince = now;
                api()->log("trainer: autorun clock started (player ped exists)");
            }
            float secs = (now - worldSince) / 1000.0f;
            if (now - lastStatusLog > 10000) {
                lastStatusLog = now;
                api()->log(("trainer: status " + t.Status()).c_str());
            }
            for (auto& st : autorun) {
                if (st.done || secs < st.at) continue;
                st.done = true;
                char when[32];
                std::snprintf(when, sizeof(when), "autorun t=%.0fs", secs);
                RunStep(t, st.id, st.arg, when);
            }
        }
        if (trainer::Valid(t.Context().ped)) commands.Step(t, now);

        while (const auto key = PopMenuKey()) {
            if (!menu->IsOpen() && key!=ui::vk::F4) continue;
            const auto a = t.HandleMenuKey(*menu, key);
            g_menuOpen.store(menu->IsOpen());
            if (a != ui::Action::None && keyLog < 60) {  // log the first navigation events
                ++keyLog;
                static const char* const kNames[] = {"none", "open", "up", "down", "left", "right", "select", "back"};
                const auto& items = menu->Current().Items();
                int cur = menu->Cursor();
                char b[256];
                std::snprintf(b, sizeof(b), "trainer: key %s -> menu %s, page '%s', item %d of %zu '%s'", kNames[static_cast<int>(a)],
                              menu->IsOpen() ? "open" : "closed", menu->Current().Title().c_str(), cur, items.size(),
                              cur >= 0 && cur < static_cast<int>(items.size()) ? items[static_cast<std::size_t>(cur)].label.c_str() : "");
                api()->log(b);
            }
        }
        const bool searching = t.IsSearchOpen(*menu);
        if (wasSearching && !searching) {
            heldAtClose.clear();
            for (std::uint32_t vk = 0; vk < g_held.size(); ++vk)
                if (g_held[vk].load()) heldAtClose.push_back(vk);
            releaseUntil = now + 1000;
            if (!menu->IsOpen()) ClearMenuInput();
            api()->log(menu->IsOpen() ? "trainer: search closed" : "trainer: search closed with the menu; game controls return once keys are released");
        }
        wasSearching = searching;
        bool releasing = false;
        if (releaseUntil) {
            for (std::uint32_t vk : heldAtClose) releasing = releasing || g_held[vk].load();
            if (!releasing || static_cast<std::int32_t>(now - releaseUntil) >= 0) {
                releaseUntil = 0;
                releasing = false;
            }
        }
        if(SHVI_API_HAS(api(),input_capture)&&api()->input_capture)
            api()->input_capture((menu->IsOpen()||releasing||t.ViseCameraOwnsInput())?1:0);
        if (menu->IsOpen() || releasing) vi::DisableMenuControls();
        if (searching || releasing || t.ViseCameraActive()) t.BlockGameplayControls();

        if ((t.settings.showStatus || t.HasNotice()) && !t.Status().empty()) {  // a small dark pill at the top left
            ui::DrawCmd bg, d;
            d.kind = ui::DrawCmd::Text;
            d.text = t.Status();
            d.scale = 0.25f;
            d.font = ui::font::Bold;
            d.color = {235, 235, 240, 255};
            const float padX = 0.006f, h = 0.026f;
            bg.kind = ui::DrawCmd::Rect;
            bg.x = 0.008f;
            bg.y = 0.010f;
            bg.w = ui::TextWidth(d.text, d.scale, d.font, style) + 2 * padX;
            bg.h = h;
            bg.color = {0, 0, 0, 170};
            d.x = bg.x + padX;
            d.y = bg.y + (h - d.scale * style.textHeight) * 0.5f;
            ui::DrawCmd edge = bg;
            edge.w = 0.0018f;
            edge.color = style.accent;
            backend.Draw(bg);
            backend.Draw(edge);
            backend.Draw(d);
        }
        t.DrawEditor(backend);
        ui::Submit(backend, menu->Layout(style));
        wait(0);
    }
}

}  // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* a) {
    if (!shvi_api_compatible(a)) return SHVI_E_ABI_MISMATCH;
    shvi::api() = a;
    int rc = a->keyboard_register(&OnKey, nullptr);
    if (rc != SHVI_OK) return rc;
    return a->script_register(SHVI_THIS_MODULE, ScriptMain, nullptr);
}
