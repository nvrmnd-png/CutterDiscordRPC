#!/usr/bin/env bash
set -euo pipefail

REPO="nvrmnd-png/CutterDiscordRPC"
FLATPAK_ID="re.rizin.cutter"
SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

say() { printf '\033[1;36m::\033[0m %s\n' "$1"; }
warn() { printf '\033[1;33m!!\033[0m %s\n' "$1"; }
die() { printf '\033[1;31mxx\033[0m %s\n' "$1" >&2; exit 1; }

find_appimage() {
    local candidate
    for candidate in "$HOME"/Applications/*utter*.AppImage "$HOME"/Downloads/*utter*.AppImage \
        "$HOME"/.local/bin/*utter*.AppImage /opt/*utter*.AppImage; do
        [ -f "$candidate" ] && { printf '%s' "$candidate"; return 0; }
    done
    return 1
}

detect_flavor() {
    local found=()
    command -v cutter >/dev/null && found+=("system")
    command -v flatpak >/dev/null && flatpak info "$FLATPAK_ID" >/dev/null 2>&1 && found+=("flatpak")
    APPIMAGE="$(find_appimage || true)"
    [ -n "$APPIMAGE" ] && found+=("appimage")

    [ ${#found[@]} -gt 0 ] || die "No Cutter installation found."
    if [ ${#found[@]} -eq 1 ]; then
        FLAVOR="${found[0]}"
        return
    fi

    printf '\nSeveral Cutter installations found:\n'
    local i=1
    for f in "${found[@]}"; do printf '  %d) %s\n' "$i" "$f"; i=$((i + 1)); done
    printf '\n'
    read -rp "Choice [1]: " pick
    FLAVOR="${found[$((${pick:-1} - 1))]}"
    [ -n "$FLAVOR" ] || die "Invalid choice."
}

plugin_dir() {
    case "$FLAVOR" in
    flatpak) printf '%s/.var/app/%s/data/rizin/cutter/plugins/native' "$HOME" "$FLATPAK_ID" ;;
    *)
        case "$(uname -s)" in
        Darwin) printf '%s/Library/Application Support/rizin/cutter/plugins/native' "$HOME" ;;
        Linux) printf '%s/rizin/cutter/plugins/native' "${XDG_DATA_HOME:-$HOME/.local/share}" ;;
        *) die "Unsupported platform. On Windows build with CMake and copy the DLL to %APPDATA%\\rizin\\cutter\\plugins\\native" ;;
        esac
        ;;
    esac
}

detect_versions() {
    case "$FLAVOR" in
    system)
        CUTTER_VER="$(cutter -v 2>/dev/null | head -1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' || true)"
        QT_VER="$(qmake6 -query QT_VERSION 2>/dev/null || pkg-config --modversion Qt6Core 2>/dev/null || true)"
        RZ_VER="$(pkg-config --modversion rz_core 2>/dev/null || true)"
        ;;
    flatpak)
        CUTTER_VER="$(flatpak run --command=cutter "$FLATPAK_ID" -v 2>/dev/null | head -1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' || true)"
        QT_VER="$(flatpak run --command=sh "$FLATPAK_ID" -c 'pkg-config --modversion Qt6Core' 2>/dev/null || true)"
        RZ_VER="$(flatpak run --command=sh "$FLATPAK_ID" -c 'pkg-config --modversion rz_core' 2>/dev/null || true)"
        ;;
    appimage)
        CUTTER_VER="$("$APPIMAGE" -v 2>/dev/null | head -1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' || true)"
        QT_VER=""
        RZ_VER=""
        ;;
    esac
    [ -n "$CUTTER_VER" ] || CUTTER_VER="unknown"
    say "Flavor ${FLAVOR}, Cutter ${CUTTER_VER}, Qt ${QT_VER:-unknown}, rizin ${RZ_VER:-unknown}"
}

asset_name() {
    printf 'CutterDiscordRPC-%s-%s-%s-cutter%s-qt%s.so' \
        "$(uname -s | tr '[:upper:]' '[:lower:]')" "$(uname -m)" "$FLAVOR" \
        "$CUTTER_VER" "$(printf '%s' "${QT_VER:-unknown}" | cut -d. -f1,2)"
}

install_prebuilt() {
    local asset url target
    asset="$(asset_name)"
    url="https://github.com/${REPO}/releases/latest/download/${asset}"
    target="$(plugin_dir)"

    say "Looking for ${asset}"
    mkdir -p "$target"
    if ! curl -fsSL "$url" -o "${target}/CutterDiscordRPC.so"; then
        rm -f "${target}/CutterDiscordRPC.so"
        warn "No prebuilt binary published for this exact combination."
        warn "See https://github.com/${REPO}/releases for what is available."
        return 1
    fi
    return 0
}

build_system() {
    local missing=()
    for tool in cmake g++ pkg-config; do
        command -v "$tool" >/dev/null || missing+=("$tool")
    done
    [ -n "${RZ_VER:-}" ] || missing+=("rizin development files")
    if [ ${#missing[@]} -gt 0 ]; then
        warn "Missing: ${missing[*]}"
        warn "On Debian or Ubuntu: sudo apt install cmake g++ qt6-base-dev rizin-dev"
        die "Install the missing pieces and run this script again."
    fi

    say "Configuring"
    cmake -S "$SOURCE_DIR" -B "$SOURCE_DIR/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
    say "Building"
    cmake --build "$SOURCE_DIR/build" -j "$(nproc 2>/dev/null || echo 2)" >/dev/null
    say "Installing"
    cmake --install "$SOURCE_DIR/build" >/dev/null
}

build_flatpak() {
    flatpak info "${FLATPAK_ID}" --show-runtime >/dev/null 2>&1 ||
        die "Flatpak runtime for ${FLATPAK_ID} not available."
    say "Building inside the Flatpak sandbox, this needs the matching SDK"

    flatpak run --devel --filesystem="$SOURCE_DIR" --command=sh "$FLATPAK_ID" -c "
        set -e
        cmake -S '$SOURCE_DIR' -B '$SOURCE_DIR/build-flatpak' -DCMAKE_BUILD_TYPE=Release
        cmake --build '$SOURCE_DIR/build-flatpak' -j
    " || die "Flatpak build failed. Install the SDK with: flatpak install org.kde.Sdk"

    local target
    target="$(plugin_dir)"
    mkdir -p "$target"
    cp "$SOURCE_DIR/build-flatpak/CutterDiscordRPC.so" "$target/CutterDiscordRPC.so"
}

install_from_source() {
    case "$FLAVOR" in
    system) build_system ;;
    flatpak) build_flatpak ;;
    appimage)
        warn "An AppImage ships its own Qt and rizin but no development headers,"
        warn "so a native plugin cannot be compiled against it."
        warn "Either install Cutter from your package manager or as a Flatpak,"
        warn "or wait for a prebuilt matching this AppImage."
        die "Nothing to build against."
        ;;
    esac
}

main() {
    local mode="${1:-}"
    detect_flavor
    detect_versions

    if [ -z "$mode" ]; then
        printf '\n  1) Download a prebuilt plugin (fast)\n  2) Build from source\n\n'
        read -rp "Choice [1]: " answer
        case "${answer:-1}" in
        1) mode="--prebuilt" ;;
        2) mode="--build" ;;
        *) die "Invalid choice." ;;
        esac
    fi

    case "$mode" in
    --prebuilt) install_prebuilt || { say "Falling back to a source build"; install_from_source; } ;;
    --build) install_from_source ;;
    *) die "Usage: $0 [--prebuilt|--build]" ;;
    esac

    local installed
    installed="$(plugin_dir)/CutterDiscordRPC.so"
    [ -s "$installed" ] || die "Installation failed, ${installed} is missing or empty."
    say "Installed to ${installed}"
    say "Restart Cutter, then check Plugins > Discord Rich Presence"
}

main "$@"
