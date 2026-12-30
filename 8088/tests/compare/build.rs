use std::process::Command;
fn main() {
    let out = std::env::var("OUT_DIR").unwrap();
    let ok = Command::new("gcc").args(["-O2", "-DTEST", "-c", "../../src/cpu.c", "-o"]).arg(format!("{out}/cpu.o")).status().unwrap().success()
        && Command::new("ar").args(["rcs"]).arg(format!("{out}/libcpu8088.a")).arg(format!("{out}/cpu.o")).status().unwrap().success();
    assert!(ok);
    println!("cargo:rustc-link-search={out}\ncargo:rustc-link-lib=static=cpu8088\ncargo:rerun-if-changed=../../src/cpu.c\ncargo:rerun-if-changed=../../src/cpu.h");
}
