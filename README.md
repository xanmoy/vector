# Vector

<p align="center">
  <strong>A modern, high-performance terminal emulator for Linux.</strong>
</p>

<p align="center">
  Built primarily in Rust with a native windowing layer, real PTY sessions,
  a VT terminal emulator, and a GPU-accelerated rendering architecture.
</p>

---

## Overview

**Vector** is a terminal emulator for Linux designed from the ground up around a clean separation between the terminal application, the shell, the terminal emulator, and the renderer.

Vector does **not** replace your shell.

Your existing `zsh`, `bash`, `fish`, `sh`, `tmux`, `ssh`, and other terminal programs continue to work normally. Vector provides the graphical terminal environment in which those programs run.

The fundamental model is:

```text
                 Vector
                    │
        ┌───────────┴───────────┐
        │                       │
     Input                   Renderer
        │                       │
        └──────────┬────────────┘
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

The long-term goal is to build a serious terminal emulator comparable in capability to established Linux terminals while maintaining a modern Rust architecture and a high-performance GPU rendering pipeline.

---

## What Makes Vector Special?

### Native Rust Architecture

Vector is primarily implemented in Rust, with subsystem boundaries designed for maintainability, correctness, and performance.

### Real PTY Sessions

Vector creates real pseudo-terminals and launches the user's configured shell.

```text
Vector
  └── PTY
       └── /bin/zsh
```

The shell remains a separate process.

### Full Terminal Emulation

The terminal emulator maintains:

- screen cells
- cursor state
- terminal modes
- escape-sequence state
- colors
- text attributes
- scrolling
- alternate screen
- scrollback

### GPU Rendering

Vector uses **WGPU** as the rendering abstraction.

The intended rendering pipeline is:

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
GPU Buffers
      │
      ▼
WGPU
      │
      ▼
Window
```

### Modern Text Stack

Vector uses `cosmic-text` for text layout and shaping, with the rendering architecture designed to evolve toward a persistent glyph cache and GPU glyph atlas.

### Shell Agnostic

Vector does not care whether you use:

```text
zsh
bash
fish
sh
nushell
tmux
```

or another terminal program.

### SSH Friendly

SSH is simply another terminal workload:

```text
Vector → PTY → ssh → Remote Shell
```

Future versions may provide native session management around SSH without reinventing the SSH protocol.

---

## Current Status

Vector is an **early-stage engineering project**.

The current implementation has already established the core foundation:

- native application window
- WGPU initialization
- GPU surface configuration
- PTY creation
- shell spawning
- PTY output handling
- terminal screen representation
- cursor state
- VT parsing foundation
- keyboard event handling
- text shaping integration
- glyph rasterization experiments

The graphical terminal renderer is still under active development.

Vector is **not production-ready yet**.

---

## Architecture

```text
┌──────────────────────────────────────────────────────────────┐
│                         Vector Application                    │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  ┌──────────────┐     ┌────────────────┐     ┌─────────────┐ │
│  │    Input     │────▶│    Session     │────▶│    PTY      │ │
│  │ Keyboard     │     │                │     │             │ │
│  │ Mouse        │     │ Terminal       │     │ Shell       │ │
│  │ IME          │     │ Emulator       │     │ Process     │ │
│  └──────────────┘     └───────┬────────┘     └──────┬──────┘ │
│                               │                     │        │
│                               │              stdout │        │
│                               │                     ▼        │
│                         ┌─────▼──────┐          PTY Input    │
│                         │ VT Parser  │                     │
│                         └─────┬──────┘                     │
│                               │                            │
│                         ┌─────▼──────┐                     │
│                         │  Terminal  │                     │
│                         │   Screen   │                     │
│                         │   Cursor   │                     │
│                         └─────┬──────┘                     │
│                               │                            │
│                         ┌─────▼──────┐                     │
│                         │ Text/Glyph │                     │
│                         │   System   │                     │
│                         └─────┬──────┘                     │
│                               │                            │
│                         ┌─────▼──────┐                     │
│                         │   WGPU     │                     │
│                         │  Renderer  │                     │
│                         └────────────┘                     │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

---

## Repository Structure

The project is being developed incrementally. The architecture is expected to grow toward:

```text
src/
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
│
├── session/
│
├── config/
│
└── ui/
```

Not every planned module exists yet.

The repository structure will evolve as each subsystem becomes independently useful.

---

## Installation

### Fedora

Vector is currently developed primarily on Linux/Fedora.

Install the required development dependencies:

```bash
sudo dnf install \
    gcc \
    gcc-c++ \
    make \
    pkg-config \
    wayland-devel \
    libxkbcommon-devel \
    fontconfig-devel
```

Install Rust using Rustup if Rust is not already available:

```bash
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh
```

Restart your shell or load Cargo:

```bash
source "$HOME/.cargo/env"
```

---

## Building from Source

Clone the repository:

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

Release build:

```bash
cargo build --release
```

Run the release build:

```bash
cargo run --release
```

---

## Development Commands

Check:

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

Format:

```bash
cargo fmt
```

Lint:

```bash
cargo clippy
```

Test:

```bash
cargo test
```

Release:

```bash
cargo build --release
```

---

## Terminal Sessions

Every Vector terminal session is conceptually:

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

This allows multiple sessions to eventually coexist inside:

- tabs
- panes
- windows
- background sessions

---

## Terminal Input

Keyboard input follows:

```text
Keyboard Event
      │
      ▼
Input Translation
      │
      ▼
Terminal / PTY
      │
      ▼
Shell
```

For example:

```text
User presses "a"
        ↓
Vector receives key event
        ↓
Vector writes "a" to PTY
        ↓
Shell receives "a"
```

Terminal applications can also request special keyboard and mouse modes. Those modes are part of the terminal emulator rather than the shell.

---

## Terminal Output

Shell and terminal applications write bytes into the PTY.

```text
Shell / Application
        │
        ▼
PTY
        │
        ▼
Vector PTY Reader
        │
        ▼
VT Parser
        │
        ▼
Terminal State
        │
        ▼
Renderer
```

This is the central data path of Vector.

---

## Text Rendering

Vector uses `cosmic-text` for:

- font discovery
- font fallback
- Unicode text handling
- shaping
- glyph layout

The long-term renderer is expected to use:

```text
Character
   ↓
Font Selection
   ↓
Text Shaping
   ↓
Glyph ID
   ↓
Glyph Cache
   ↓
Glyph Atlas
   ↓
GPU
```

The current implementation is deliberately incremental and is not yet the final renderer.

---

## SSH

Vector does not need to implement the SSH protocol itself.

Normal usage works through the user's installed SSH client:

```bash
ssh user@example.com
```

Conceptually:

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

Native SSH session management is a future feature.

---

## Planned Features

### Terminal Core

- [ ] Persistent VT parser
- [ ] Comprehensive ANSI/VT compatibility
- [ ] SGR colors
- [ ] Text attributes
- [ ] Cursor modes
- [ ] Terminal modes
- [ ] Alternate screen
- [ ] Scrollback
- [ ] Proper scrolling
- [ ] Resize propagation
- [ ] OSC support
- [ ] Hyperlinks

### Rendering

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

### Interaction

- [x] Basic keyboard event handling
- [ ] Complete keyboard translation
- [ ] IME
- [ ] Mouse reporting
- [ ] Selection
- [ ] Clipboard
- [ ] Search
- [ ] URL detection

### Sessions

- [ ] Tabs
- [ ] Split panes
- [ ] Session management
- [ ] Profiles
- [ ] Session restoration
- [ ] SSH management
- [ ] Container workflows

### User Experience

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

## Performance

Performance is a first-class engineering requirement.

Vector is intended to minimize:

- input latency
- unnecessary redraws
- memory allocations
- glyph rasterization
- CPU/GPU synchronization
- terminal-state copying

Performance decisions should be validated with benchmarks rather than assumptions.

---

## Contributing

Vector is an engineering project and contributions are welcome.

Before implementing a significant feature:

1. Understand the relevant subsystem.
2. Check the architecture documentation.
3. Define the expected behavior.
4. Identify compatibility implications.
5. Identify performance implications.
6. Implement the smallest correct change.
7. Add or update tests.
8. Run formatting and linting.
9. Document architectural changes.

For significant architectural changes, discuss the design before implementation.

See [`docs/Documentation.md`](docs/Documentation.md) for the complete engineering workflow.

---

## Design Philosophy

Vector follows three fundamental rules:

> **The shell executes commands.**

> **The terminal emulator interprets terminal protocols.**

> **The renderer draws terminal state.**

These responsibilities should remain separated.

Vector should not become a shell.

It should become an excellent terminal.

---

## License

Vector is licensed under the GNU General Public License v3.0 or later.

See [`LICENSE`](LICENSE).

---

## Project Status

Vector is experimental software under active development.

Expect incomplete features, architectural changes, rendering limitations, and breaking changes while the core architecture is being established.
