//! VIctory Trainer: finds values in the running game's memory and sets or freezes them (money,
//! health, ammo, wanted level). Single player, the game under VIctory on this PC only.
//!
//! Finding a value: type what the game shows (your money, say), First scan; change it in the game
//! (spend some), type the new value, Next scan; repeat until a few addresses are left, then add one
//! to the cheat list and name it. The addresses hold until the game is started again.

#![windows_subsystem = "windows"]

mod mem;

use std::sync::mpsc::{Receiver, channel};
use std::time::{Duration, Instant};

use eframe::egui::{self, Color32, RichText};

use mem::{Game, Kind, Matches, Test};

const ACCENT: Color32 = Color32::from_rgb(0xff, 0x6b, 0x9d);
const OK: Color32 = Color32::from_rgb(0x3d, 0xd6, 0x8c);
const WARN: Color32 = Color32::from_rgb(0xf0, 0xb4, 0x29);
const DIM: Color32 = Color32::from_gray(150);

#[derive(Clone, Debug, serde::Serialize, serde::Deserialize)]
struct Cheat {
    label: String,
    address: u64,
    kind: Kind,
    /// The value it is held at, if frozen.
    frozen: Option<u32>,
    /// What to type in its box.
    #[serde(skip)]
    edit: String,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Page {
    Scan,
    Cheats,
    Wanted,
    Help,
}

struct App {
    game: Option<std::sync::Arc<Game>>,
    status: String,
    page: Page,
    kind: Kind,
    value: String,
    matches: Option<Matches>,
    busy: Option<(Receiver<Result<Matches, (Matches, String)>>, Instant, &'static str)>,
    cheats: Vec<Cheat>,
    last_freeze: Instant,
    last_attach: Instant,
    wanted: Option<usize>,
}

impl App {
    fn new() -> App {
        let mut app = App {
            game: None,
            status: String::new(),
            page: Page::Scan,
            kind: Kind::I32,
            value: String::new(),
            matches: None,
            busy: None,
            cheats: Vec::new(),
            last_freeze: Instant::now(),
            last_attach: Instant::now() - Duration::from_secs(10),
            wanted: None,
        };
        app.attach();
        app
    }

    /// Attaches to the biggest running `victory.exe` (the game, not a shader job).
    fn attach(&mut self) {
        self.last_attach = Instant::now();
        if self.game.as_ref().is_some_and(|g| g.alive()) {
            return;
        }
        if self.game.take().is_some() {
            self.status = "The game has ended: its addresses are gone. Start it and scan again.".into();
            self.matches = None;
            for c in &mut self.cheats {
                c.frozen = None;
            }
        }
        match mem::find().first() {
            Some(&(pid, mb)) if mb > 2000 => match Game::open(pid) {
                Ok(g) => {
                    self.status = format!("Attached to the game (victory.exe, process {pid}, {mb} MB).");
                    self.game = Some(std::sync::Arc::new(g));
                }
                Err(e) => self.status = e,
            },
            Some(&(pid, _)) => self.status = format!("victory.exe (process {pid}) is still starting: waiting for the game to load."),
            None => self.status = "The game is not running. Start it with your VIctory build, then come back.".into(),
        }
    }

    fn scan(&mut self, first: bool, test: Option<Test>) {
        let Some(game) = self.game.clone() else { return };
        let kind = self.kind;
        let test = match test {
            Some(t) => t,
            None => match kind.parse(&self.value) {
                Some(v) => Test::Exactly(v),
                None => {
                    self.status = format!("\"{}\" is not a {}.", self.value, kind.name().to_lowercase());
                    return;
                }
            },
        };
        let (send, recv) = channel();
        let previous = if first { None } else { self.matches.take() };
        if !first && previous.is_none() {
            self.status = "Do a first scan before a next one.".into();
            return;
        }
        std::thread::spawn(move || {
            let result = match (previous, test) {
                (None, Test::Exactly(v)) => Ok(mem::first_scan(&game, kind, v)),
                (None, _) => unreachable!(),
                (Some(m), t) => mem::next_scan(&game, m, t),
            };
            let _ = send.send(result);
        });
        self.busy = Some((recv, Instant::now(), if first { "first scan" } else { "next scan" }));
    }

    fn poll(&mut self) {
        if let Some((recv, started, what)) = &self.busy
            && let Ok(result) = recv.try_recv()
        {
            let took = started.elapsed().as_secs_f32();
            let what = *what;
            match result {
                Ok(m) => {
                    self.status = format!("{what}: {} matches in {took:.1} s.", m.count());
                    self.matches = Some(m);
                }
                Err((m, why)) => {
                    self.status = why;
                    self.matches = Some(m);
                }
            }
            self.busy = None;
        }
        // Frozen values written back ten times a second.
        if self.last_freeze.elapsed() >= Duration::from_millis(100) {
            self.last_freeze = Instant::now();
            if let Some(game) = &self.game {
                for c in &self.cheats {
                    if let Some(v) = c.frozen {
                        game.set(c.address, c.kind, v);
                    }
                }
            }
        }
        if self.last_attach.elapsed() >= Duration::from_secs(3) {
            self.attach();
        }
    }

    fn add_cheat(&mut self, address: u64, kind: Kind, label: &str) -> usize {
        self.cheats.push(Cheat { label: label.into(), address, kind, frozen: None, edit: String::new() });
        self.cheats.len() - 1
    }

    fn scan_page(&mut self, ui: &mut egui::Ui) {
        ui.heading("Find a value");
        ui.label(RichText::new("Type the value the game shows, First scan. Change it in the game, type the new value, Next scan. Repeat until a few are left.").color(DIM));
        ui.add_space(8.0);
        let busy = self.busy.is_some();
        ui.horizontal(|ui| {
            ui.label("Type:");
            egui::ComboBox::from_id_salt("kind").selected_text(self.kind.name()).show_ui(ui, |ui| {
                for k in Kind::ALL {
                    if ui.selectable_value(&mut self.kind, k, k.name()).changed() {
                        self.matches = None;
                    }
                }
            });
            ui.label("Value:");
            ui.add_sized([140.0, 24.0], egui::TextEdit::singleline(&mut self.value));
        });
        ui.add_space(6.0);
        let attached = self.game.is_some();
        ui.horizontal(|ui| {
            if ui.add_enabled(attached && !busy, egui::Button::new("First scan").min_size(egui::vec2(120.0, 30.0))).clicked() {
                self.scan(true, None);
            }
            let has = self.matches.is_some();
            if ui.add_enabled(attached && !busy && has, egui::Button::new("Next scan (exact)").min_size(egui::vec2(150.0, 30.0))).clicked() {
                self.scan(false, None);
            }
            let list = self.matches.as_ref().is_some_and(|m| m.list().is_some());
            for (name, t) in [("Changed", Test::Changed), ("Unchanged", Test::Unchanged), ("Increased", Test::Increased), ("Decreased", Test::Decreased)] {
                if ui.add_enabled(attached && !busy && list, egui::Button::new(name)).clicked() {
                    self.scan(false, Some(t));
                }
            }
            if ui.add_enabled(!busy, egui::Button::new("Start over")).clicked() {
                self.matches = None;
                self.status = "Cleared.".into();
            }
        });
        if let Some((_, started, what)) = &self.busy {
            ui.horizontal(|ui| {
                ui.spinner();
                ui.label(format!("{what}... {:.0} s", started.elapsed().as_secs_f32()));
            });
        }
        ui.add_space(8.0);
        let Some(m) = &self.matches else { return };
        ui.label(RichText::new(format!("{} matches", m.count())).strong());
        let Some(list) = m.list() else {
            ui.label(RichText::new("Too many to list: change the value in the game and scan for the new one.").color(DIM));
            return;
        };
        if list.len() > 300 {
            ui.label(RichText::new("Shown once 300 or fewer are left.").color(DIM));
            return;
        }
        let kind = m.kind();
        let rows: Vec<(u64, u32)> = list.to_vec();
        let game = self.game.clone();
        let mut add: Option<u64> = None;
        egui::ScrollArea::vertical().max_height(360.0).show(ui, |ui| {
            egui::Grid::new("matches").striped(true).num_columns(3).show(ui, |ui| {
                ui.label(RichText::new("Address").strong());
                ui.label(RichText::new("Now").strong());
                ui.label("");
                ui.end_row();
                for (at, _) in rows {
                    ui.label(RichText::new(format!("{at:#014x}")).monospace());
                    let now = game.as_ref().and_then(|g| g.get(at, kind)).map(|v| kind.show(v)).unwrap_or_else(|| "?".into());
                    ui.label(now);
                    if ui.button("Add to cheats").clicked() {
                        add = Some(at);
                    }
                    ui.end_row();
                }
            });
        });
        if let Some(at) = add {
            self.add_cheat(at, kind, "New value");
            self.page = Page::Cheats;
        }
    }

    fn cheats_page(&mut self, ui: &mut egui::Ui) {
        ui.heading("Cheats");
        ui.label(RichText::new("Name each value, set it, or freeze it (written back ten times a second). Set one as the wanted level for the Wanted page.").color(DIM));
        ui.add_space(8.0);
        let game = self.game.clone();
        let mut remove = None;
        let mut make_wanted = None;
        for (i, c) in self.cheats.iter_mut().enumerate() {
            egui::Frame::group(ui.style()).show(ui, |ui| {
                ui.horizontal(|ui| {
                    ui.add_sized([150.0, 22.0], egui::TextEdit::singleline(&mut c.label));
                    ui.label(RichText::new(format!("{:#x}", c.address)).monospace().color(DIM));
                    let now = game.as_ref().and_then(|g| g.get(c.address, c.kind)).map(|v| c.kind.show(v)).unwrap_or_else(|| "?".into());
                    ui.label(RichText::new(format!("now {now}")).strong());
                    ui.add_sized([90.0, 22.0], egui::TextEdit::singleline(&mut c.edit));
                    if ui.button("Set").clicked()
                        && let (Some(g), Some(v)) = (&game, c.kind.parse(&c.edit))
                    {
                        g.set(c.address, c.kind, v);
                        if c.frozen.is_some() {
                            c.frozen = Some(v);
                        }
                    }
                    let mut frozen = c.frozen.is_some();
                    if ui.checkbox(&mut frozen, "Freeze").changed() {
                        c.frozen = if frozen { game.as_ref().and_then(|g| g.get(c.address, c.kind)) } else { None };
                    }
                    if ui.button("Wanted level").on_hover_text("Use this one on the Wanted page").clicked() {
                        make_wanted = Some(i);
                    }
                    if ui.button("Remove").clicked() {
                        remove = Some(i);
                    }
                });
            });
        }
        if let Some(i) = make_wanted {
            self.cheats[i].label = "Wanted level".into();
            self.wanted = Some(i);
            self.page = Page::Wanted;
        }
        if let Some(i) = remove {
            self.cheats.remove(i);
            self.wanted = match self.wanted {
                Some(w) if w == i => None,
                Some(w) if w > i => Some(w - 1),
                w => w,
            };
        }
        if self.cheats.is_empty() {
            ui.label(RichText::new("None yet: find a value on the Find page first.").color(DIM));
        }
    }

    fn wanted_page(&mut self, ui: &mut egui::Ui) {
        ui.heading("Wanted level");
        let Some(i) = self.wanted.filter(|&i| i < self.cheats.len()) else {
            ui.label("Not found yet. How to find it:");
            for step in [
                "1. In the game, get one wanted star (bump a police car, for example).",
                "2. Find page: type Whole number, value 1, First scan.",
                "3. Get a second star. Value 2, Next scan (exact).",
                "4. Lose the police until no stars are left. Value 0, Next scan (exact).",
                "5. Repeat until a few are left. Add them to the cheats, Set one to 3: the one that makes three stars appear is it.",
                "   Press \"Wanted level\" on that one.",
                "If nothing is left after step 3, start over with Byte as the type.",
            ] {
                ui.label(step);
            }
            return;
        };
        let game = self.game.clone();
        let c = &mut self.cheats[i];
        let now = game.as_ref().and_then(|g| g.get(c.address, c.kind));
        let stars = now.map(|v| c.kind.show(v)).unwrap_or_else(|| "?".into());
        ui.label(RichText::new(format!("Now: {stars} stars")).size(22.0).strong().color(ACCENT));
        ui.label(RichText::new(format!("at {:#x}", c.address)).monospace().color(DIM));
        ui.add_space(10.0);
        ui.horizontal(|ui| {
            for n in 0..=5u32 {
                let label = if n == 0 { "Clear (0)".to_string() } else { format!("{} {n}", "*".repeat(n as usize)) };
                if ui.add(egui::Button::new(RichText::new(label).size(18.0)).min_size(egui::vec2(80.0, 40.0))).clicked()
                    && let Some(g) = &game
                {
                    let bits = match c.kind {
                        Kind::F32 => (n as f32).to_bits(),
                        _ => n,
                    };
                    g.set(c.address, c.kind, bits);
                    if c.frozen.is_some() {
                        c.frozen = Some(bits);
                    }
                }
            }
        });
        ui.add_space(10.0);
        let mut never = c.frozen == Some(0);
        if ui.checkbox(&mut never, RichText::new("Never wanted (hold at 0)").size(16.0)).changed() {
            c.frozen = never.then_some(0);
        }
        let mut hold = c.frozen.is_some() && c.frozen != Some(0);
        if ui.checkbox(&mut hold, "Hold at the current level").changed() {
            c.frozen = if hold { now } else { None };
        }
        ui.add_space(8.0);
        ui.label(RichText::new("Setting the number changes what the game counts. If the stars on screen change but the police do not, the game keeps its chase elsewhere too: tell me and we look further.").color(DIM).small());
    }

    fn help_page(&mut self, ui: &mut egui::Ui) {
        ui.heading("How it works");
        for line in [
            "The trainer reads and writes the memory of the running game (victory.exe), as Cheat Engine does.",
            "Money: Whole number, your money as the HUD shows it. Spend or earn some, Next scan with the new amount.",
            "Health and armour are usually Decimal; a full bar is often 100 or 200.",
            "Addresses hold until the game is started again; then find them again (a few scans).",
            "Only for single player in your own copy of the game.",
        ] {
            ui.label(line);
            ui.add_space(4.0);
        }
    }
}

impl eframe::App for App {
    fn logic(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.poll();
        ctx.request_repaint_after(Duration::from_millis(100));
    }

    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        egui::Panel::left("nav").exact_size(170.0).resizable(false).show_inside(ui, |ui| {
            ui.add_space(6.0);
            ui.label(RichText::new("VIctory Trainer").size(20.0).strong().color(ACCENT));
            ui.add_space(14.0);
            for (p, name) in [(Page::Scan, "Find a value"), (Page::Cheats, "Cheats"), (Page::Wanted, "Wanted level"), (Page::Help, "Help")] {
                if ui.add_sized([150.0, 32.0], egui::Button::selectable(self.page == p, RichText::new(name).size(15.0))).clicked() {
                    self.page = p;
                }
                ui.add_space(4.0);
            }
        });
        egui::Panel::bottom("status").exact_size(34.0).show_inside(ui, |ui| {
            let color = if self.game.is_some() { OK } else { WARN };
            ui.label(RichText::new(&self.status).color(color));
        });
        egui::CentralPanel::default().show_inside(ui, |ui| {
            egui::ScrollArea::vertical().auto_shrink([false, false]).show(ui, |ui| match self.page {
                Page::Scan => self.scan_page(ui),
                Page::Cheats => self.cheats_page(ui),
                Page::Wanted => self.wanted_page(ui),
                Page::Help => self.help_page(ui),
            });
        });
    }
}

fn main() -> eframe::Result {
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default()
            .with_title("VIctory Trainer")
            .with_inner_size([900.0, 620.0])
            .with_min_inner_size([760.0, 480.0])
            .with_always_on_top(),
        ..eframe::NativeOptions::default()
    };
    eframe::run_native(
        "VIctory Trainer",
        options,
        Box::new(|creation| {
            creation.egui_ctx.set_visuals(egui::Visuals::dark());
            Ok(Box::new(App::new()))
        }),
    )
}
