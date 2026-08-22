<p align="center">
  <img src="https://github.com/xanmoy/vector/blob/main/assets/icon.png" alt="Vector Logo" width="96">
</p>

<h1 align="center">Vector</h1>

<p align="center">
  <strong>A modern, high-performance terminal emulator for Linux.</strong>
</p>

<p align="center">
  Built primarily in Rust with real PTY sessions, VT terminal emulation,
  modern text shaping, and GPU-accelerated WGPU rendering.
</p>

<p align="center">
  <a href="https://github.com/xanmoy/vector/blob/main/LICENSE">
    <img src="https://img.shields.io/badge/License-GPL%20v3%2B-blue.svg" alt="License: GPL v3+">
  </a>
  <a href="https://github.com/xanmoy/vector">
    <img src="https://img.shields.io/badge/platform-Linux-111827.svg" alt="Platform: Linux">
  </a>
  <a href="https://www.rust-lang.org/">
    <img src="https://img.shields.io/badge/built%20with-Rust-orange.svg" alt="Built with Rust">
  </a>
  <a href="https://wgpu.rs/">
    <img src="https://img.shields.io/badge/graphics-WGPU-7c3aed.svg" alt="Graphics: WGPU">
  </a>
  <a href="https://github.com/xanmoy/vector/blob/main/docs/Documentation.md">
    <img src="https://img.shields.io/badge/docs-Documentation-4c566a.svg" alt="Documentation">
  </a>
</p>

<p align="center">
  <a href="https://github.com/xanmoy/vector">GitHub</a>
  ·
  <a href="https://github.com/xanmoy/vector/issues">Issues</a>
  ·
  <a href="https://github.com/xanmoy/vector/discussions">Discussions</a>
  ·
  <a href="https://github.com/xanmoy/vector/blob/main/docs/Documentation.md">Documentation</a>
</p>

---

## Overview

**Vector** is a Linux terminal emulator designed around a strict separation between the graphical application, PTY/session management, terminal emulation, and rendering.

Vector is **not a shell**.

Your existing `zsh`, `bash`, `fish`, `sh`, `tmux`, `ssh`, and other terminal programs continue to work normally. Vector provides the graphical terminal environment in which those programs run.

```text
                         Vector
                            │
              ┌─────────────┴─────────────┐
              │                           │
            Input                      Renderer
              │                           │
              └─────────────┬─────────────┘
                            │
                     Terminal Emulator
                            │
                        VT Parser
                            │
                     Terminal State
                            │
                           PTY
                            │
                          Shell
                    zsh / bash / fish
```

The long-term goal is a serious, native Linux terminal with excellent compatibility, responsive interaction, and a modern GPU rendering pipeline.

---

## What Makes Vector Special?

### Native Rust Architecture

Vector is primarily written in Rust, with explicit subsystem boundaries designed for correctness, maintainability, and performance.

### Real PTY Sessions

Vector creates real pseudo-terminals and launches the user's configured shell.

```text
Vector
  └── PTY
       └── /bin/zsh
```

The shell remains a separate process.

### Full Terminal Emulation

The terminal core is responsible for terminal semantics rather than the renderer.

It maintains:

- screen cells
- cursor state
- terminal modes
- VT/ANSI parser state
- colors
- text attributes
- scrolling
- alternate screen
- scrollback

### GPU Rendering

Vector uses **WGPU** as its graphics abstraction.

The target rendering pipeline is:

```text
Terminal Screen
      │
      ▼
Text Layout
      │
      ▼
Glyph Cache
      │
      ▼
GPU Buffers / Glyph Atlas
      │
      ▼
WGPU
      │
      ▼
Window
```

### Modern Text Stack

Vector uses `cosmic-text` for:

- font discovery
- font fallback
- Unicode text handling
- text shaping
- glyph layout

### Shell Agnostic

Vector does not implement a shell. It works with the shell already installed on your system.

Examples:

```text
zsh
bash
fish
sh
nu
tmux
```

### SSH Friendly

SSH works through the same PTY and terminal-emulation pipeline:

```text
Vector → PTY → ssh → Remote Shell
```

Native SSH session management is planned for a future release.

---

## Current Status

Vector is an **early-stage engineering project** and is not production-ready.

### Implemented

- [x] Native application window
- [x] WGPU initialization
- [x] GPU surface configuration
- [x] PTY creation
- [x] Shell spawning
- [x] PTY output handling
- [x] Terminal screen representation
- [x] Cursor state
- [x] Basic VT parsing
- [x] Keyboard event handling
- [x] `cosmic-text` integration
- [x] Glyph rasterization experiments

### In Development

- [ ] Interactive graphical terminal rendering
- [ ] Persistent VT parser
- [ ] PTY keyboard input
- [ ] Complete ANSI/VT compatibility
- [ ] GPU glyph atlas
- [ ] Efficient cell rendering
- [ ] Cursor rendering
- [ ] Selection and clipboard

---

# Installation

Vector currently targets Linux. The primary development environment is Fedora, but the project is designed around standard Linux/Wayland components.

## Prerequisites

Before building Vector, install:

- Git
- Rust toolchain
- Cargo
- C compiler
- C++ compiler
- Make
- `pkg-config`
- Wayland development files
- `libxkbcommon` development files
- Fontconfig development files
- FreeType development files
- Vulkan development/loader files
- a working graphics driver

---

## Fedora

On Fedora 44, install the development toolchain and native dependencies:

```bash
sudo dnf install \
    gcc \
    gcc-c++ \
    make \
    pkgconf-pkg-config \
    wayland-devel \
    libxkbcommon-devel \
    fontconfig-devel \
    freetype-devel \
    vulkan-loader-devel \
    vulkan-headers
```

Fedora provides `wayland-devel` and `vulkan-loader-devel` as the relevant development packages for Wayland/Vulkan development. citeturn0search3turn0search14

If you already have some of these packages installed, DNF will simply report them as already installed.

### Verify the toolchain

```bash
gcc --version
g++ --version
make --version
pkg-config --version
```

Verify Vulkan:

```bash
vulkaninfo --summary
```

If `vulkaninfo` is not installed:

```bash
sudo dnf install vulkan-tools
```

A working Vulkan driver is also required for the GPU backend used by WGPU.

---

## Ubuntu / Debian

Install the build toolchain and development libraries:

```bash
sudo apt update

sudo apt install \
    build-essential \
    pkg-config \
    libwayland-dev \
    libxkbcommon-dev \
    libfontconfig1-dev \
    libfreetype6-dev \
    libvulkan-dev \
    vulkan-tools
```

Then verify:

```bash
gcc --version
cargo --version
vulkaninfo --summary
```

---

## Arch Linux

Install the development toolchain and required libraries:

```bash
sudo pacman -S --needed \
    base-devel \
    pkgconf \
    wayland \
    libxkbcommon \
    fontconfig \
    freetype2 \
    vulkan-headers \
    vulkan-icd-loader \
    vulkan-tools
```

Fontconfig and FreeType provide the font discovery/rendering stack used by Linux applications, while Vulkan's loader and headers provide the graphics development/runtime pieces. citeturn0search0turn0search9

---

## Rust

Vector uses the stable Rust toolchain.

If Rust is not installed:

```bash
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
```

Load Cargo into the current shell:

```bash
source "$HOME/.cargo/env"
```

Verify:

```bash
rustc --version
cargo --version
```

Update Rust:

```bash
rustup update stable
```

---

# Building from Source

Clone Vector:

```bash
git clone <repository-url>
cd vector
```

Check the project:

```bash
cargo check
```

Build:

```bash
cargo build
```

Run:

```bash
cargo run
```

For an optimized build:

```bash
cargo build --release
```

Run the release build:

```bash
cargo run --release
```

---

# Development Commands

### Check

```bash
cargo check
```

### Build

```bash
cargo build
```

### Run

```bash
cargo run
```

### Release

```bash
cargo build --release
```

### Format

```bash
cargo fmt
```

### Lint

```bash
cargo clippy
```

### Test

```bash
cargo test
```

### Full local check

Before committing a substantial change:

```bash
cargo fmt --check
cargo check
cargo clippy
cargo test
```

---

# Architecture

```text
┌──────────────────────────────────────────────────────────────┐
│                       Vector Application                     │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  ┌──────────────┐     ┌────────────────┐     ┌────────────┐ │
│  │    Input     │────▶│    Session     │────▶│    PTY     │ │
│  │ Keyboard     │     │                │     │            │ │
│  │ Mouse        │     │ Terminal       │     │ Shell      │ │
│  │ IME          │     │ Emulator       │     │ Process    │ │
│  └──────────────┘     └───────┬────────┘     └─────┬──────┘ │
│                               │                    │        │
│                               ▼                    │        │
│                         ┌────────────┐             │        │
│                         │ VT Parser  │◀────────────┘        │
│                         └─────┬──────┘                      │
│                               │                             │
│                         ┌─────▼──────┐                      │
│                         │  Terminal  │                      │
│                         │   Screen   │                      │
│                         │   Cursor   │                      │
│                         └─────┬──────┘                      │
│                               │                             │
│                         ┌─────▼──────┐                      │
│                         │ Text/Glyph │                      │
│                         │   System   │                      │
│                         └─────┬──────┘                      │
│                               │                             │
│                         ┌─────▼──────┐                      │
│                         │    WGPU    │                      │
│                         │  Renderer  │                      │
│                         └────────────┘                      │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

---

# Repository Structure

```text
vector/
├── Cargo.toml
├── Cargo.lock
├── LICENSE
├── README.md
│
├── docs/
│   └── Documentation.md
│
├── assets/
│   └── vector-logo.svg
│
└── src/
    ├── main.rs
    │
    ├── pty/
    │   ├── mod.rs
    │   └── process.rs
    │
    ├── terminal/
    │   ├── mod.rs
    │   ├── cell.rs
    │   ├── cursor.rs
    │   ├── screen.rs
    │   └── emulator.rs
    │
    ├── renderer/
    │   ├── mod.rs
    │   └── text.rs
    │
    ├── input/
    ├── session/
    ├── config/
    └── ui/
```

Not every planned module exists yet. The repository will grow incrementally as each subsystem becomes independently useful.

---

# Terminal Data Flow

## Input

```text
Keyboard Event
      │
      ▼
Input Translation
      │
      ▼
Terminal Mode
      │
      ▼
PTY Writer
      │
      ▼
Shell / Application
```

## Output

```text
Shell / Application
      │
      ▼
PTY
      │
      ▼
PTY Reader
      │
      ▼
VT Parser
      │
      ▼
Terminal State
      │
      ▼
Text / Glyph System
      │
      ▼
GPU Renderer
      │
      ▼
Window
```

---

# Terminal Sessions

A Vector session conceptually contains:

```text
Session
├── PTY
├── Child Process
├── Terminal Emulator
│   ├── Parser
│   ├── Screen
│   ├── Cursor
│   └── Terminal Modes
├── Input
└── Renderer
```

This architecture allows future support for:

- tabs
- split panes
- multiple windows
- background sessions
- session restoration

---

# Text Rendering

Vector's text stack is based on `cosmic-text`.

The target pipeline is:

```text
Character
   │
   ▼
Font Selection
   │
   ▼
Text Shaping
   │
   ▼
Glyph ID
   │
   ▼
Glyph Cache
   │
   ▼
Glyph Atlas
   │
   ▼
GPU
```

The current implementation is intentionally incremental. Glyph rasterization is being established before the final GPU atlas/cell renderer is introduced.

---

# SSH

Vector does not need to implement the SSH protocol to support SSH sessions.

Normal usage:

```bash
ssh user@example.com
```

Architecture:

```text
Vector
  │
  ▼
PTY
  │
  ▼
ssh
  │
  ▼
Remote SSH Server
  │
  ▼
Remote Shell
```

Native SSH session management is planned separately from the terminal core.

---

# Planned Features

## Terminal Core

- [ ] Persistent VT parser
- [ ] Comprehensive ANSI/VT compatibility
- [ ] SGR colors
- [ ] Text attributes
- [ ] Cursor modes
- [ ] Terminal modes
- [ ] Alternate screen
- [ ] Scrollback
- [ ] Scrolling
- [ ] Resize propagation
- [ ] OSC support
- [ ] Hyperlinks

## Renderer

- [x] WGPU initialization
- [x] Text shaping prototype
- [x] Glyph rasterization prototype
- [ ] Persistent glyph cache
- [ ] GPU glyph atlas
- [ ] Cell renderer
- [ ] Cursor renderer
- [ ] Selection renderer
- [ ] Dirty-region rendering
- [ ] Efficient frame scheduling
- [ ] HiDPI support

## Interaction

- [x] Basic keyboard event handling
- [ ] Complete keyboard translation
- [ ] IME
- [ ] Mouse reporting
- [ ] Selection
- [ ] Clipboard
- [ ] Search
- [ ] URL detection

## Sessions

- [ ] Tabs
- [ ] Split panes
- [ ] Session management
- [ ] Profiles
- [ ] Session restoration
- [ ] SSH management
- [ ] Container workflows

## User Experience

- [ ] Themes
- [ ] Configuration
- [ ] Custom fonts
- [ ] Font size controls
- [ ] Cursor configuration
- [ ] Transparency
- [ ] Keyboard shortcuts
- [ ] Preferences
- [ ] Accessibility

---

# Performance

Performance is a first-class engineering requirement.

Vector is intended to minimize:

- input latency
- unnecessary redraws
- memory allocations
- repeated glyph rasterization
- CPU/GPU synchronization
- unnecessary terminal-state copying

Important future benchmark workloads include:

```text
cat large_file
yes
git diff
cargo build
htop
vim
neovim
tmux
ssh
Unicode-heavy output
ANSI-heavy output
```

Performance decisions should be based on measurements rather than assumptions.

---

# Contributing

Vector is an engineering project and contributions are welcome.

Before implementing a significant feature:

1. Understand the relevant subsystem.
2. Read the architecture documentation.
3. Define expected behavior.
4. Identify compatibility implications.
5. Identify security implications.
6. Identify performance implications.
7. Implement the smallest correct change.
8. Add or update tests.
9. Run formatting and linting.
10. Update documentation.

For significant architectural changes, discuss the design before implementation.

See [`docs/Documentation.md`](docs/Documentation.md) for the engineering architecture and development workflow.

---

# Design Philosophy

Vector follows three fundamental rules:

> **The shell executes commands.**

> **The terminal emulator interprets terminal protocols.**

> **The renderer draws terminal state.**

These responsibilities should remain separated.

Vector should not become a shell.

It should become an excellent terminal.

---

# License

Vector is licensed under the **GNU General Public License v3.0 or later**.

See [`LICENSE`](LICENSE).

---

# Project Status

Vector is experimental software under active development.

Expect incomplete features, architectural changes, rendering limitations, and breaking changes while the core architecture is being established.
