// The patcher's runtime has no entry point (the game's entry stub calls truekeys_start); the
// stand-in DLL has one (DllMain: standin.rs).
fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    if !std::env::var("TARGET").is_ok_and(|t| t.contains("windows-msvc")) {
        return;
    }
    // Freestanding: no C runtime or default libraries; relocatable (the patcher places it).
    println!("cargo:rustc-cdylib-link-arg=/NODEFAULTLIB");
    println!("cargo:rustc-cdylib-link-arg=/DYNAMICBASE");
    if std::env::var_os("CARGO_FEATURE_STANDIN").is_some() {
        println!("cargo:rustc-cdylib-link-arg=/ENTRY:truekeys_dll_main");
        // The original FidelityFX loader's exports, each a jump to the original (standin.rs).
        for (export, internal) in [
            ("ffxConfigure", "truekeys_ffx_configure"),
            ("ffxCreateContext", "truekeys_ffx_create_context"),
            ("ffxDestroyContext", "truekeys_ffx_destroy_context"),
            ("ffxDispatch", "truekeys_ffx_dispatch"),
            ("ffxQuery", "truekeys_ffx_query"),
        ] {
            println!("cargo:rustc-cdylib-link-arg=/EXPORT:{export}={internal}");
        }
    } else {
        println!("cargo:rustc-cdylib-link-arg=/NOENTRY");
    }
}
