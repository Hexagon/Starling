//! Runs random instructions here and in the 8086 of Hemulator, and compares everything.
use emu_core::cpu_8086::{Cpu8086, Memory8086};
use std::collections::BTreeMap;
const SIZE: usize = 0x30000;           // MEM_SIZE in cpu.h
#[repr(C)]
struct C { start: [u16; 8], r: [u16; 8], s: [u16; 4], ip: u16, halted: u16 }
extern "C" { static mut cpu: C; static mut wrapped: i32; fn cpu_reset(m: *mut u8); fn cpu_run(n: u32);
    fn cpu_segment(n: i32, v: u16); fn cpu_flags() -> u16; fn cpu_set_flags(f: u16); }
#[no_mangle] extern "C" fn port_in(p: u16) -> u8 { p as u8 ^ 0x5A }
#[no_mangle] extern "C" fn port_out(_: u16, _: u8) {}
#[no_mangle] extern "C" fn far_read(_: u32) -> u8 { 0xFF }
#[no_mangle] extern "C" fn far_write(_: u32, _: u8) {}
#[no_mangle] extern "C" fn bios(_: i32) {}
struct M(Vec<u8>);
impl Memory8086 for M {
    fn read(&self, a: u32) -> u8 { self.0.get((a & 0xFFFFF) as usize).copied().unwrap_or(0xFF) }
    fn write(&mut self, a: u32, v: u8) { if let Some(b) = self.0.get_mut((a & 0xFFFFF) as usize) { *b = v } }
    fn io_read(&mut self, p: u16) -> u8 { p as u8 ^ 0x5A }
}
struct Rng(u64);
impl Rng { fn n(&mut self) -> u32 { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; (self.0 >> 20) as u32 } }
fn undefined(code: &[u8]) -> u16 { // flags that the 8088 leaves open
    let (op, m) = (code[0], code[1] >> 3 & 7);
    match op {
        0x27 | 0x2F => 0x800, 0x37 | 0x3F => 0x8C4, 0xD4 | 0xD5 => 0x811,
        0x08..=0x0D | 0x20..=0x25 | 0x30..=0x35 | 0x84 | 0x85 | 0xA8 | 0xA9 => 0x10,
        0x80..=0x83 if matches!(m, 1 | 4 | 6) => 0x10,
        0xD0 | 0xD1 => 0x10, 0xD2 | 0xD3 => 0x810,
        0xF6 | 0xF7 if m < 2 => 0x10, 0xF6 | 0xF7 if m == 4 || m == 5 => 0xD4, 0xF6 | 0xF7 if m > 5 => 0x8D5,
        _ => 0,
    }
}
fn main() {
    let count: usize = std::env::args().nth(1).and_then(|n| n.parse().ok()).unwrap_or(300);
    let mut rng = Rng(0x1234_5678_9ABC); let mut bad: BTreeMap<String, (usize, String)> = BTreeMap::new();
    let mut total = 0;
    let base: Vec<u8> = (0..SIZE).map(|_| rng.n() as u8).collect();
    let mut mine = base.clone(); let mut reference = Cpu8086::new(M(base.clone()));
    for op in 0..=255u8 {
        // Not on every 8086 model of the reference: 0F, 60-6F, C0/C1/C8/C9, D6, F1; waits: 9B, D8-DF
        if matches!(op, 0x0F | 0x60..=0x6F | 0xC0 | 0xC1 | 0xC8 | 0xC9 | 0xD6 | 0xF0 | 0xF1 | 0xF4 | 0x9B | 0xD8..=0xDF) { continue }
        for _ in 0..count {
            let mut code: Vec<u8> = (0..8).map(|_| rng.n() as u8).collect(); code[0] = op;
            if matches!(op, 0x26 | 0x2E | 0x36 | 0x3E) { code[1] = [0x8B, 0x89, 0x01, 0xA1, 0xA4, 0xC4, 0x80][rng.n() as usize % 7] }
            if matches!(op, 0xF2 | 0xF3) { code[1] = [0xA4, 0xA5, 0xA6, 0xA7, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF][rng.n() as usize % 10] }
            let at = if (0x26..=0x3E).contains(&op) && op & 7 == 6 { 1 } else { 0 };
            let m = code[at + 1] >> 3 & 7; let o = code[at];
            // Not instructions
            if o == 0xFF && (m == 7 || (matches!(m, 3 | 5) && code[at + 1] >= 0xC0)) || o == 0xFE && m > 1
                || matches!(o, 0x8D | 0xC4 | 0xC5) && code[at + 1] >= 0xC0 || o == 0x8E && (m > 3 || m == 1) || o == 0x8C && m > 3
                || matches!(o, 0x8F | 0xC6 | 0xC7) && m != 0 || matches!(o, 0xF6 | 0xF7) && m == 1 || matches!(o, 0xD0..=0xD3) && m == 6 { continue }
            let mut r: [u16; 8] = std::array::from_fn(|_| rng.n() as u16);
            if matches!(op, 0xF2 | 0xF3) { r[1] %= 20 }
            if matches!(op, 0xD2 | 0xD3) { r[1] = r[1] & 0xFF00 | rng.n() as u16 % 20 }
            let s: [u16; 4] = std::array::from_fn(|i| if i == 1 { 0x800 } else { rng.n() as u16 % 0x1100 });
            let ip = 0x100 + rng.n() as u16 % 0x4000; let flags = rng.n() as u16 & 0xCD5 | 0xF002;
            let pc = 0x8000 + ip as usize;
            for (i, b) in code.iter().enumerate() { mine[pc + i] = *b; reference.memory.0[pc + i] = *b }
            unsafe {
                cpu_reset(mine.as_mut_ptr()); cpu.r = r; for i in 0..4 { cpu_segment(i, s[i as usize]) }
                cpu.ip = ip; cpu_set_flags(flags); wrapped = 0;
                let q = &mut reference; q.reset();
                (q.ax, q.cx, q.dx, q.bx, q.sp, q.bp, q.si, q.di) = (r[0] as _, r[1] as _, r[2] as _, r[3] as _, r[4] as _, r[5] as _, r[6] as _, r[7] as _);
                q.es = s[0]; q.cs = s[1]; q.ss = s[2]; q.ds = s[3]; q.ip = ip as _; q.flags = flags as _;
                cpu_run(1);
                q.step(); let mut n = 0;
                while matches!(op, 0xF2 | 0xF3) && q.ip as u16 == ip && n < 100 { q.step(); n += 1 }
                let have = [cpu.r[0], cpu.r[1], cpu.r[2], cpu.r[3], cpu.r[4], cpu.r[5], cpu.r[6], cpu.r[7], cpu.s[0], cpu.s[1], cpu.s[2], cpu.s[3], cpu.ip];
                let want = [q.ax as u16, q.cx as u16, q.dx as u16, q.bx as u16, q.sp as u16, q.bp as u16, q.si as u16, q.di as u16, q.es, q.cs, q.ss, q.ds, q.ip as u16];
                let mask = 0xFD5 & !undefined(&code[at..]);
                let (f, g) = (cpu_flags() & mask, q.flags as u16 & mask);
                let mem = mine == q.memory.0;
                // An interrupt has pushed the open flags too
                let faulted = matches!(op, 0xF6 | 0xF7 | 0xD4) && have[9] != 0x800 && have == want;
                if wrapped == 0 { total += 1;
                    if have != want || (f != g && !faulted) || (!mem && !faulted) {
                        let key = format!("{o:02X}/{}", if matches!(o, 0x80..=0x83 | 0xC6 | 0xC7 | 0xD0..=0xD3 | 0xF6 | 0xF7 | 0xFE | 0xFF) { m.to_string() } else if matches!(op,0xF2|0xF3){format!("{:02X}",code[1])} else { "-".into() });
                        let e = bad.entry(key).or_insert_with(|| (0, format!("{code:02X?} r={r:04X?} s={s:04X?} f={flags:04X}\n   have {have:04X?} {f:04X}\n   want {want:04X?} {g:04X} mem {mem}"))); e.0 += 1;
                    } }
                if !mem { mine.copy_from_slice(&base); q.memory.0.copy_from_slice(&base) }
            }
        }
    }
    println!("{total} instructions, {} kinds differ", bad.len());
    for (k, (n, t)) in &bad { println!("{k}: {n}x {t}") }
    std::process::exit(!bad.is_empty() as i32);
}
