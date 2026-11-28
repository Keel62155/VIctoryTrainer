# VIctory Trainer

A memory trainer for **Grand Theft Auto VI (Xbox Series build) running on PC under
[VIctory](https://github.com/Marvisak/VIctory)** or one of its forks (cool_fox, VIctory-NVIDIA,
VIctoryUnified, ...). It finds values in the running game's memory and lets you **set or freeze**
them: money, health, armour, ammo and the **wanted level**.

It works the way Cheat Engine does: you search for a number the game shows, change it in the game,
search again, and repeat until only the right address is left.

> **Single player only, in your own copy of the game.** The trainer touches nothing online, contains
> no game files, and does not bypass any protection. It only reads and writes the memory of the
> `victory.exe` process running on your own PC.

**Status: early (0.1.0).** Finding, setting and freezing values works. Nobody has published where
GTA VI keeps its values yet, so you find them yourself (a few scans each, below). Spawning
characters, cars or weapons needs the game's own script functions, which have not been mapped yet:
not in this version.

## Download and run

1. Download `VIctoryTrainer-v0.1.0-win64.zip` from the Releases page and unzip it anywhere.
2. Start the game with your VIctory build and load your save.
3. Start `VIctoryTrainer.exe`. It finds the game by itself; the line at the bottom turns green.

Windows 10 or 11, 64-bit. The window stays on top of the game. Clicking it takes the focus from the
game: with DLSS frame generation on, the game shows its real frames only until you click back into
it.

## Find a value

1. **Find a value** page: pick the type, type the value the game shows, press **First scan**.
2. Change the value in the game (spend some money, take some damage).
3. Type the new value, press **Next scan (exact)**.
4. Repeat until a few addresses are left (they are listed once 300 or fewer remain).
5. **Add to cheats** on one, name it, and **Set** a value or **Freeze** it.

If you can't read the value off the screen, scan once for it as best you can and narrow down with
**Changed**, **Unchanged**, **Increased** and **Decreased** instead.

| Value | Type to try first | Notes |
|---|---|---|
| Money | Whole number | Exactly as the HUD shows it. |
| Health, armour | Decimal | A full bar is often 100 or 200. |
| Ammo | Whole number | In the clip, or carried. |
| Wanted level | Whole number, then Byte | See below. |

## Wanted level

The **Wanted level** page has buttons for **0 to 5 stars**, **Never wanted** (held at 0) and **Hold
at the current level**, once you have found the address:

1. In the game, get one wanted star.
2. **Find a value**: Whole number, value `1`, **First scan**.
3. Get a second star: value `2`, **Next scan (exact)**.
4. Lose the police until no stars are left: value `0`, **Next scan (exact)**.
5. Repeat until a few are left. Add them to the cheats and **Set** one to `3`: the one that makes
   three stars appear is it. Press **Wanted level** on that one.

If nothing is left after step 3, press **Start over** and try **Byte** as the type.

If the stars change but the police do not, the game keeps its chase somewhere else as well: please
open an issue with what you saw.

## Good to know

- **Addresses hold until the game is started again.** After a restart, find them again (a few
  scans). Remembering them across restarts (pointer scanning) is planned.
- Setting values the game does not expect can crash it or break a mission. Keep a copy of your save.
- The first scan reads all of the game's writable memory (many GB) and can take a few seconds.

## Build from source

Install [Rust](https://rustup.rs/) (1.88 or newer) and the Visual Studio Build Tools ("Desktop
development with C++"), then:

```
cargo build --release
```

The program is `target\release\VIctoryTrainer.exe`. `cargo test --release` runs the tests, one of
which scans the test's own process to check finding, narrowing and writing.

## How it works

- `src/mem.rs`: finds `victory.exe` (the biggest one, which is the game rather than a shader job),
  lists the memory it can write (committed, private or mapped, read-write) and scans it on several
  threads. The first scan keeps its matches as one bit per aligned slot; once 4 million or fewer
  remain they become a list of addresses with their last values, and every later scan reads only
  those.
- `src/main.rs`: the window (egui): the scanner, the cheat list (frozen values are written back ten
  times a second) and the wanted-level page.

## Licence

GPL-3.0-or-later, as VIctory. See `LICENSE`.

Not affiliated with or endorsed by Rockstar Games, Take-Two Interactive or Microsoft. Grand Theft
Auto is a trademark of Take-Two Interactive.
