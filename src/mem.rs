//! The game's process and its memory: found by name (`victory.exe`), read and written as a debugger
//! would (`ReadProcessMemory`, `WriteProcessMemory`), scanned for values as Cheat Engine does.
//!
//! A scan looks at the memory the process can write (committed, private or mapped, read-write):
//! the title's own allocations live there (and our emulator's, which later scans weed out). The
//! first scan keeps its matches as one bit per aligned slot of each region (a few hundred MB at most
//! for a 4-byte value); once they are few enough they become a list of addresses with their values,
//! and every later scan reads only those.

use std::ffi::c_void;

use windows_sys::Win32::Foundation::{CloseHandle, HANDLE, INVALID_HANDLE_VALUE};
use windows_sys::Win32::System::Diagnostics::Debug::{ReadProcessMemory, WriteProcessMemory};
use windows_sys::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, PROCESSENTRY32W, Process32FirstW, Process32NextW, TH32CS_SNAPPROCESS,
};
use windows_sys::Win32::System::Memory::{
    MEM_COMMIT, MEM_MAPPED, MEM_PRIVATE, MEMORY_BASIC_INFORMATION, PAGE_EXECUTE_READWRITE, PAGE_GUARD, PAGE_READWRITE,
    VirtualQueryEx,
};
use windows_sys::Win32::System::ProcessStatus::{K32GetProcessMemoryInfo, PROCESS_MEMORY_COUNTERS};
use windows_sys::Win32::System::Threading::{
    OpenProcess, PROCESS_QUERY_INFORMATION, PROCESS_VM_OPERATION, PROCESS_VM_READ, PROCESS_VM_WRITE,
};

/// What a value is in memory.
#[derive(Clone, Copy, Debug, PartialEq, Eq, serde::Serialize, serde::Deserialize)]
pub enum Kind {
    /// A whole number, 4 bytes (money, ammo, wanted level in most games of this family).
    I32,
    /// A decimal number, 4 bytes (health, armour).
    F32,
    /// One byte (a small counter or a flag).
    U8,
}

impl Kind {
    pub const ALL: [Kind; 3] = [Kind::I32, Kind::F32, Kind::U8];
    pub fn name(self) -> &'static str {
        match self {
            Kind::I32 => "Whole number (4 bytes)",
            Kind::F32 => "Decimal (4 bytes)",
            Kind::U8 => "Byte",
        }
    }
    pub fn size(self) -> usize {
        match self {
            Kind::U8 => 1,
            _ => 4,
        }
    }
    /// The bits of `text` as this kind, if it reads as one.
    pub fn parse(self, text: &str) -> Option<u32> {
        let t = text.trim().replace(',', "");
        match self {
            Kind::I32 => t.parse::<i64>().ok().and_then(|v| i32::try_from(v).ok()).map(|v| v as u32),
            Kind::F32 => t.parse::<f32>().ok().map(f32::to_bits),
            Kind::U8 => t.parse::<u8>().ok().map(u32::from),
        }
    }
    pub fn show(self, bits: u32) -> String {
        match self {
            Kind::I32 => (bits as i32).to_string(),
            Kind::F32 => format!("{:.3}", f32::from_bits(bits)),
            Kind::U8 => (bits & 0xff).to_string(),
        }
    }
    fn from_bytes(self, b: &[u8]) -> u32 {
        match self {
            Kind::U8 => u32::from(b[0]),
            _ => u32::from_le_bytes([b[0], b[1], b[2], b[3]]),
        }
    }
    /// Whether `now` is `wanted` (decimals: within a small tolerance, as the game rounds them).
    fn equal(self, now: u32, wanted: u32) -> bool {
        match self {
            Kind::F32 => (f32::from_bits(now) - f32::from_bits(wanted)).abs() <= 0.5_f32.max(f32::from_bits(wanted).abs() * 1e-4),
            _ => now == wanted,
        }
    }
    fn greater(self, a: u32, b: u32) -> bool {
        match self {
            Kind::I32 => (a as i32) > (b as i32),
            Kind::F32 => f32::from_bits(a) > f32::from_bits(b),
            Kind::U8 => (a & 0xff) > (b & 0xff),
        }
    }
}

/// A running process of the game.
pub struct Game {
    #[allow(dead_code)]
    pub pid: u32,
    handle: HANDLE,
}

// SAFETY: a process handle may be used from any thread.
unsafe impl Send for Game {}
unsafe impl Sync for Game {}

impl Drop for Game {
    fn drop(&mut self) {
        // SAFETY: our own handle.
        unsafe { CloseHandle(self.handle) };
    }
}

/// The running `victory.exe` processes: id and private bytes (MB), the biggest first.
pub fn find() -> Vec<(u32, u64)> {
    let mut found = Vec::new();
    // SAFETY: a snapshot of the process list, walked and closed.
    unsafe {
        let snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if snap == INVALID_HANDLE_VALUE {
            return found;
        }
        let mut entry: PROCESSENTRY32W = std::mem::zeroed();
        entry.dwSize = size_of::<PROCESSENTRY32W>() as u32;
        let mut ok = Process32FirstW(snap, &mut entry);
        while ok != 0 {
            let len = entry.szExeFile.iter().position(|&c| c == 0).unwrap_or(entry.szExeFile.len());
            let name = String::from_utf16_lossy(&entry.szExeFile[..len]).to_ascii_lowercase();
            if name.starts_with("victory") && name.ends_with(".exe") && !name.contains("unified") && !name.contains("trainer") {
                let h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, 0, entry.th32ProcessID);
                let mut mb = 0;
                if !h.is_null() {
                    let mut c: PROCESS_MEMORY_COUNTERS = std::mem::zeroed();
                    c.cb = size_of::<PROCESS_MEMORY_COUNTERS>() as u32;
                    if K32GetProcessMemoryInfo(h, &mut c, c.cb) != 0 {
                        mb = c.PagefileUsage as u64 >> 20;
                    }
                    CloseHandle(h);
                }
                found.push((entry.th32ProcessID, mb));
            }
            ok = Process32NextW(snap, &mut entry);
        }
        CloseHandle(snap);
    }
    found.sort_by(|a, b| b.1.cmp(&a.1));
    found
}

impl Game {
    pub fn open(pid: u32) -> Result<Game, String> {
        // SAFETY: a plain open of a process of the same user.
        let handle = unsafe {
            OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION, 0, pid)
        };
        if handle.is_null() {
            return Err(format!("could not open process {pid}: {}", std::io::Error::last_os_error()));
        }
        Ok(Game { pid, handle })
    }

    /// Whether the process still runs.
    pub fn alive(&self) -> bool {
        let mut b = [0u8; 1];
        // Any readable byte of it: the start of its first region.
        self.regions().first().is_some_and(|r| self.read(r.0, &mut b))
    }

    /// The memory the game can write: (start, size), in address order.
    pub fn regions(&self) -> Vec<(u64, usize)> {
        let mut out = Vec::new();
        let mut at: u64 = 0x10000;
        loop {
            // SAFETY: a query into a structure of ours.
            let mut info: MEMORY_BASIC_INFORMATION = unsafe { std::mem::zeroed() };
            let n = unsafe { VirtualQueryEx(self.handle, at as *const c_void, &mut info, size_of::<MEMORY_BASIC_INFORMATION>()) };
            if n == 0 {
                break;
            }
            let base = info.BaseAddress as u64;
            let size = info.RegionSize;
            let writable = info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE) != 0 && info.Protect & PAGE_GUARD == 0;
            if info.State == MEM_COMMIT && (info.Type == MEM_PRIVATE || info.Type == MEM_MAPPED) && writable {
                out.push((base, size));
            }
            let next = base.saturating_add(size as u64);
            if next <= at {
                break;
            }
            at = next;
        }
        out
    }

    pub fn read(&self, at: u64, into: &mut [u8]) -> bool {
        let mut got = 0usize;
        // SAFETY: reading into our own buffer.
        let ok = unsafe { ReadProcessMemory(self.handle, at as *const c_void, into.as_mut_ptr().cast(), into.len(), &mut got) };
        ok != 0 && got == into.len()
    }

    pub fn write(&self, at: u64, bytes: &[u8]) -> bool {
        let mut put = 0usize;
        // SAFETY: writing from our own buffer into the game's memory, as asked.
        let ok = unsafe { WriteProcessMemory(self.handle, at as *const c_void, bytes.as_ptr().cast(), bytes.len(), &mut put) };
        ok != 0 && put == bytes.len()
    }

    pub fn get(&self, at: u64, kind: Kind) -> Option<u32> {
        let mut b = [0u8; 4];
        self.read(at, &mut b[..kind.size()]).then(|| kind.from_bytes(&b))
    }

    pub fn set(&self, at: u64, kind: Kind, bits: u32) -> bool {
        self.write(at, &bits.to_le_bytes()[..kind.size()])
    }
}

/// How a later scan narrows the matches down.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Test {
    Exactly(u32),
    Changed,
    Unchanged,
    Increased,
    Decreased,
}

/// The matches of a scan so far.
pub enum Matches {
    /// Many: a bit per aligned slot of each region (start, slots' bits). Only exact scans narrow them.
    Bits { kind: Kind, regions: Vec<(u64, Vec<u64>)>, count: u64 },
    /// Few: each address and the value it had at the last scan.
    List { kind: Kind, items: Vec<(u64, u32)> },
}

/// At most this many matches become a list (16 bytes each).
const LIST_MAX: u64 = 4_000_000;
/// Bytes read at a time.
const CHUNK: usize = 8 << 20;

impl Matches {
    pub fn count(&self) -> u64 {
        match self {
            Matches::Bits { count, .. } => *count,
            Matches::List { items, .. } => items.len() as u64,
        }
    }
    pub fn kind(&self) -> Kind {
        match self {
            Matches::Bits { kind, .. } | Matches::List { kind, .. } => *kind,
        }
    }
    /// The addresses (and last values) if they are a list.
    pub fn list(&self) -> Option<&[(u64, u32)]> {
        match self {
            Matches::List { items, .. } => Some(items),
            Matches::Bits { .. } => None,
        }
    }
}

/// The first scan: every slot of the writable memory that holds `wanted`.
pub fn first_scan(game: &Game, kind: Kind, wanted: u32) -> Matches {
    let regions = game.regions();
    let step = kind.size();
    let threads = std::thread::available_parallelism().map_or(4, |n| n.get()).clamp(2, 8);
    let next = std::sync::atomic::AtomicUsize::new(0);
    let mut found: Vec<(u64, Vec<u64>, u64)> = Vec::new();
    std::thread::scope(|s| {
        let handles: Vec<_> = (0..threads)
            .map(|_| {
                s.spawn(|| {
                    let mut mine = Vec::new();
                    let mut buf = vec![0u8; CHUNK];
                    loop {
                        let i = next.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
                        let Some(&(base, size)) = regions.get(i) else { break };
                        let slots = size / step;
                        let mut bits = vec![0u64; slots.div_ceil(64)];
                        let mut n = 0u64;
                        let mut off = 0usize;
                        while off < size {
                            let len = CHUNK.min(size - off);
                            if game.read(base + off as u64, &mut buf[..len]) {
                                let mut j = 0;
                                while j + step <= len {
                                    if kind.equal(kind.from_bytes(&buf[j..j + step]), wanted) {
                                        let slot = (off + j) / step;
                                        bits[slot / 64] |= 1 << (slot % 64);
                                        n += 1;
                                    }
                                    j += step;
                                }
                            }
                            off += len;
                        }
                        if n > 0 {
                            mine.push((base, bits, n));
                        }
                    }
                    mine
                })
            })
            .collect();
        for h in handles {
            found.extend(h.join().unwrap_or_default());
        }
    });
    found.sort_by_key(|f| f.0);
    let count = found.iter().map(|f| f.2).sum();
    let bits = Matches::Bits { kind, regions: found.into_iter().map(|(b, bits, _)| (b, bits)).collect(), count };
    into_list_if_few(game, bits)
}

/// Bits become a list once they are few enough.
fn into_list_if_few(game: &Game, m: Matches) -> Matches {
    match m {
        Matches::Bits { kind, regions, count } if count <= LIST_MAX => {
            let step = kind.size() as u64;
            let mut items = Vec::with_capacity(count as usize);
            for (base, bits) in &regions {
                for (w, &word) in bits.iter().enumerate() {
                    let mut word = word;
                    while word != 0 {
                        let b = word.trailing_zeros() as u64;
                        word &= word - 1;
                        let at = base + (w as u64 * 64 + b) * step;
                        items.push((at, 0));
                    }
                }
            }
            refresh(game, kind, &mut items);
            Matches::List { kind, items }
        }
        other => other,
    }
}

/// Reads the current value of each item (in runs of nearby addresses).
fn refresh(game: &Game, kind: Kind, items: &mut [(u64, u32)]) {
    let size = kind.size();
    let mut i = 0;
    let mut buf = vec![0u8; 1 << 16];
    while i < items.len() {
        let start = items[i].0;
        let mut j = i;
        while j + 1 < items.len() && items[j + 1].0 + size as u64 - start <= buf.len() as u64 {
            j += 1;
        }
        let len = (items[j].0 + size as u64 - start) as usize;
        if game.read(start, &mut buf[..len]) {
            for item in &mut items[i..=j] {
                let o = (item.0 - start) as usize;
                item.1 = kind.from_bytes(&buf[o..o + size]);
            }
        } else {
            for item in &mut items[i..=j] {
                item.1 = game.get(item.0, kind).unwrap_or(item.1);
            }
        }
        i = j + 1;
    }
}

/// A later scan: keeps the matches that pass `test` now.
pub fn next_scan(game: &Game, m: Matches, test: Test) -> Result<Matches, (Matches, String)> {
    match m {
        Matches::Bits { kind, regions, .. } => {
            let Test::Exactly(wanted) = test else {
                let count = regions.iter().map(|r| r.1.iter().map(|w| u64::from(w.count_ones())).sum::<u64>()).sum();
                return Err((
                    Matches::Bits { kind, regions, count },
                    "Too many matches to compare with before: scan for an exact value first.".into(),
                ));
            };
            let step = kind.size();
            let mut out = Vec::new();
            let mut count = 0u64;
            let mut buf = vec![0u8; CHUNK];
            for (base, mut bits) in regions {
                let size = bits.len() * 64 * step;
                let mut off = 0;
                let mut n = 0u64;
                while off < size {
                    let len = CHUNK.min(size - off);
                    let words = (off / step / 64)..((off + len) / step).div_ceil(64).min(bits.len());
                    if bits[words.clone()].iter().any(|&w| w != 0) {
                        let ok = game.read(base + off as u64, &mut buf[..len]);
                        for w in words {
                            let mut word = bits[w];
                            let mut kept = 0u64;
                            while word != 0 {
                                let b = word.trailing_zeros() as usize;
                                word &= word - 1;
                                let o = (w * 64 + b) * step - off;
                                if ok && o + step <= len && kind.equal(kind.from_bytes(&buf[o..o + step]), wanted) {
                                    kept |= 1 << b;
                                }
                            }
                            n += u64::from(kept.count_ones());
                            bits[w] = kept;
                        }
                    }
                    off += len;
                }
                if n > 0 {
                    count += n;
                    out.push((base, bits));
                }
            }
            Ok(into_list_if_few(game, Matches::Bits { kind, regions: out, count }))
        }
        Matches::List { kind, mut items } => {
            let before: Vec<u32> = items.iter().map(|i| i.1).collect();
            refresh(game, kind, &mut items);
            let mut kept = Vec::with_capacity(items.len());
            for ((at, now), was) in items.into_iter().zip(before) {
                let keep = match test {
                    Test::Exactly(v) => kind.equal(now, v),
                    Test::Changed => now != was,
                    Test::Unchanged => now == was,
                    Test::Increased => kind.greater(now, was),
                    Test::Decreased => kind.greater(was, now),
                };
                if keep {
                    kept.push((at, now));
                }
            }
            Ok(Matches::List { kind, items: kept })
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Scans this test's own process: a value put in memory is found, narrowed and written.
    #[test]
    fn finds_narrows_and_writes_a_value_in_a_process() {
        let mut target = Box::new([0i32; 1024]);
        target[700] = 1_234_567;
        let at = (&target[700] as *const i32) as u64;
        let game = Game::open(std::process::id()).expect("open ourselves");
        let m = first_scan(&game, Kind::I32, 1_234_567u32);
        assert!(m.list().is_some_and(|l| l.iter().any(|i| i.0 == at)), "found");
        target[700] = 42;
        let m = next_scan(&game, m, Test::Exactly(42)).ok().expect("narrowed");
        let l = m.list().expect("a list");
        assert!(l.iter().any(|i| i.0 == at));
        assert!(game.set(at, Kind::I32, 7));
        assert_eq!(std::hint::black_box(&target)[700], 7);
    }

    #[test]
    fn kinds_parse_and_show() {
        assert_eq!(Kind::I32.parse("2,480"), Some(2480));
        assert_eq!(Kind::I32.show(Kind::I32.parse("-5").unwrap()), "-5");
        assert_eq!(Kind::F32.show(Kind::F32.parse("100").unwrap()), "100.000");
        assert_eq!(Kind::U8.parse("300"), None);
        assert!(Kind::F32.equal(Kind::F32.parse("99.99").unwrap(), Kind::F32.parse("100").unwrap()));
    }
}
