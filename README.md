<p align="center">
  <img src="assets/icon.png" alt="Vector" width="112">
</p>
<h1 align="center">Vector</h1>
<p align="center"><strong>A clean, native terminal for Linux.</strong></p>
<p align="center">Minimal by design. Built for everyday command-line workflows.</p>
<p align="center">
  <a href="https://github.com/xanmoy/vector/actions/workflows/native-ci.yml"><img src="https://github.com/xanmoy/vector/actions/workflows/native-ci.yml/badge.svg" alt="Native Fedora CI"></a>
  <img src="https://img.shields.io/badge/platform-Linux-333333" alt="Linux">
  <img src="https://img.shields.io/badge/UI-GTK4%20%2B%20Libadwaita-3584e4" alt="GTK4 and Libadwaita">
  <img src="https://img.shields.io/badge/terminal-VTE-555555" alt="VTE">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0%2B-blue" alt="GPL"></a>
</p>
<p align="center"><a href="#quick-start">Quick start</a> · <a href="#features">Features</a> · <a href="#architecture">Architecture</a> · <a href="https://github.com/xanmoy/vector/issues">Issues</a></p>

## Overview

Vector is a native Linux terminal emulator with a restrained interface, comfortable typography and desktop-native window controls. Its design emphasizes simplicity without imitating another operating system.

The current desktop application uses GTK4, Libadwaita and VTE. The original Rust/WGPU terminal engine remains in the repository as a separate experimental implementation.

**Status:** Active development, version 0.1.0. Not yet a stable release.

## Features

- Real PTY sessions using your configured shell.
- Native window controls and system-themed header.
- Compact tabs with automatic single-tab bar hiding.
- Dynamic session titles and keyboard tab navigation.
- Mouse selection, clipboard actions and context menu.
- 50,000 lines of scrollback per session by default.
- Font zoom, terminal reset, searchable scrollback and visible scrollbar.
- Multiple windows, grouped graphical actions and a keyboard shortcut reference.
- Persistent graphical preferences for font, theme, scrollback and cursor shape.
- Desktop launcher and application icon.

VTE provides the underlying terminal protocol, text rendering and input handling. Comprehensive compatibility and performance testing remain in progress.

## Quick start

### Fedora

```bash
sudo dnf install git gcc meson ninja-build pkgconf-pkg-config \
    gtk4-devel libadwaita-devel vte291-gtk4-devel

git clone https://github.com/xanmoy/vector.git
cd vector
meson setup build-native native
meson compile -C build-native
./build-native/vector
```

Fedora is the primary development target. Other distributions need equivalent GTK4, Libadwaita and VTE GTK4 development packages; their builds have not yet been verified.

### Update

```bash
git pull --ff-only origin main
meson compile -C build-native
./build-native/vector
```

### Install and uninstall

Optional system installation:

```bash
sudo meson install -C build-native
vector
```

Remove the installed application, launcher and icon:

```bash
sudo ninja -C build-native uninstall
```

For development, running the executable directly is recommended.

## Configuration

Open **Preferences** from the application menu or press Ctrl + comma. Settings are stored in `~/.config/vector/preferences.ini` (or `$XDG_CONFIG_HOME/vector/preferences.ini`):

```ini
[terminal]
font=Monospace 12
theme=dark
scrollback=50000
cursor=block
```

The terminal theme accepts `light` or `dark`; scrollback is limited to 100–200,000 lines. Cursor shape accepts `block`, `ibeam` or `underline`. Saving through the graphical preferences applies settings to all open terminal windows and future sessions. Manual file edits are read when creating a new session. Interactive synchronization testing is still pending.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl + Shift + N | New window |
| Ctrl + Shift + F | Find |
| Ctrl + Shift + T | New tab |
| Ctrl + Shift + W | Close tab |
| Ctrl + Page Up / Page Down | Previous / next tab |
| Ctrl + Shift + C / V | Copy / paste |
| Ctrl + Shift + A | Select all |
| Ctrl + Plus / Minus | Zoom in / out |
| Ctrl + 0 | Reset zoom |
| Ctrl + Shift + R | Reset terminal |
| Ctrl + comma | Preferences |
| Ctrl + Shift + ? | Keyboard shortcuts reference |

All listed actions are also available through the graphical application menu.

## Architecture

```mermaid
flowchart TD
    A[GTK4 / Libadwaita application] --> B[Tab and session management]
    B --> C[VTE terminal widget]
    C <--> D[PTY]
    D <--> E[Shell and command-line programs]
```

| Component | Responsibility |
| --- | --- |
| GTK4 | Windowing, input and widgets |
| Libadwaita | Native desktop interface and tabs |
| VTE | Terminal emulation, PTY, rendering and scrollback |
| Meson / Ninja | Native build and installation |
| Rust / WGPU | Separate experimental terminal engine |

## Repository

```text
vector/
├── native/          # Current desktop application and Meson build
├── src/             # Experimental Rust terminal engine
├── assets/          # Application branding
├── docs/            # Engineering documentation
├── .github/         # CI workflows
├── Cargo.toml       # Rust prototype manifest
└── LICENSE
```

## Development and validation

The native Fedora CI workflow builds the GTK4 application, validates staged installation and desktop integration, and runs a headless X11 shell lifecycle smoke test that checks PTY attachment. The separate Linux CI workflow covers the Rust prototype.

```bash
meson compile -C build-native
```

For the experimental Rust engine, with its own toolchain and dependencies:

```bash
cargo check
cargo test
```

Manual desktop testing is still required for session lifecycle, Unicode, clipboard, resize behavior, Wayland/X11, and resource usage.

## Roadmap

- Interactive regression tests for search, clipboard, input and preferences.
- Session management and protection against accidental process termination.
- Wayland runtime validation.
- Accessibility and compatibility testing.
- Performance benchmarks and stability checks.
- RPM and Flatpak distribution.

## Contributing

Bug reports and contributions are welcome. Include your Linux distribution, desktop environment, build output and reproducible steps when reporting an issue.

## License

GNU General Public License v3.0 or later. See [LICENSE](LICENSE).
