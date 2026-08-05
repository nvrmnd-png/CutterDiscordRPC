# Rich Presence Art Assets

Source images that get uploaded in the Discord Developer Portal under
**Rich Presence → Art Assets**.

## Requirements

* PNG, square, **at least 512×512 px** (Discord scales down, never up)
* Transparency is fine, Discord renders the large image with rounded corners
* The **key** in the portal has to match the file name without its extension

## Expected keys

The large image is not a key. It is a hosted URL, defined as
`DiscordApp::kLargeImage` in `src/Config.h`. Everything below is a small image
that sits in the lower right corner of the large one.

* `arch_x86_64.png` for x86 64
* `arch_x86.png` for x86 (32 or 16 bit)
* `arch_arm64.png` for AArch64
* `arch_arm.png` for ARM (32 bit)
* `arch_mips.png` for MIPS
* `arch_ppc.png` for PowerPC
* `arch_riscv.png` for RISC V
* `arch_unknown.png` for every other architecture
* `state_debugging.png` replaces the architecture icon while the debugger runs
* `state_emulating.png` replaces it during emulation

The mapping from Rizin architecture to key lives in `src/CutterState.cpp`,
function `CutterState::architectureAssetKey()`.

## Notes

* The plugin works without any asset. If one is missing, Discord simply shows
  no image there, the text stays the same.
* After an upload it takes **up to 10 minutes** until Discord serves the
  images, so a missing image right after uploading is normal.
* The Cutter logo is copyrighted by the Cutter project
  (https://github.com/rizinorg/cutter). That is unproblematic for private use,
  anyone publishing the plugin with their own assets should clear the usage
  rights or use their own icon.
