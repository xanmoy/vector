# Vector Engineering Documentation

> Internal engineering architecture, development workflow, design planning, and technical roadmap for Vector.

---

# 1. Project Definition

Vector is a native Linux terminal emulator.

The project is not a shell and does not attempt to replace shells such as:

- zsh
- bash
- fish
- sh
- nushell

Vector provides the environment in which these programs execute.

The core responsibility of Vector is:

```text
Input
  ↓
PTY
  ↓
Shell / Application
  ↓
PTY Output
  ↓
VT Parser
  ↓
Terminal State
  ↓
Renderer
  ↓
Window
```

---

# 2. Engineering Principles

Vector should follow these principles throughout development.

## 2.1 Separation of Responsibilities

The shell, PTY, terminal emulator, input layer, and renderer are separate responsibilities.

Do not place shell logic inside the terminal emulator.

Do not place terminal parsing inside the renderer.

Do not make the renderer responsible for terminal semantics.

---

## 2.2 Correctness Before Optimization

The implementation should first be behaviorally correct.

Optimization comes after measurement.

Preferred order:

```text
Correct
  ↓
Tested
  ↓
Measured
  ↓
Optimized
```

---

## 2.3 Stable Interfaces Between Subsystems

Subsystem boundaries should be explicit.

Important boundaries include:

```text
Input → Session
PTY → Terminal Parser
Parser → Terminal State
Terminal State → Renderer
Configuration → Application
```

---

## 2.4 Incremental Engineering

Do not build the complete terminal emulator in one step.

Each milestone should produce a working system.

For example:

```text
Window
  ↓
PTY
  ↓
Shell
  ↓
Terminal State
  ↓
Input
  ↓
Text Rendering
  ↓
GPU Rendering
  ↓
Advanced Terminal Features
```

---

# 3. High-Level Architecture

```text
┌────────────────────────────────────────────────────────────┐
│                        Vector Application                  │
│                                                            │
│  ┌───────────┐       ┌───────────────┐       ┌──────────┐ │
│  │   Input   │──────▶│   Session     │──────▶│   PTY    │ │
│  └───────────┘       │               │       └────┬─────┘ │
│                      │ Terminal      │            │       │
│                      │ Emulator      │◀───────────┘       │
│                      └───────┬───────┘                    │
│                              │                            │
│                        ┌─────▼──────┐                     │
│                        │ VT Parser  │                     │
│                        └─────┬──────┘                     │
│                              │                            │
│                        ┌─────▼──────┐                     │
│                        │   Screen   │                     │
│                        │   Cursor   │                     │
│                        │ Attributes │                     │
│                        └─────┬──────┘                     │
│                              │                            │
│                        ┌─────▼──────┐                     │
│                        │ Text/Glyph │                     │
│                        │   System   │                     │
│                        └─────┬──────┘                     │
│                              │                            │
│                        ┌─────▼──────┐                     │
│                        │   WGPU     │                     │
│                        │  Renderer  │                     │
│                        └────────────┘                     │
└────────────────────────────────────────────────────────────┘
```

---

# 4. Process Architecture

The primary Vector process owns the graphical application.

The shell is a child process connected through a PTY.

Conceptually:

```text
Vector Process
│
├── Window / UI
├── Input
├── Terminal Emulator
├── Renderer
└── PTY Master
      │
      └── PTY Slave
            │
            └── Shell Process
```

The PTY provides the terminal semantics expected by Unix terminal applications.

---

# 5. Threading Model

The initial implementation can use a small number of dedicated responsibilities.

Conceptually:

```text
Main Thread
├── Window events
├── Input events
├── Application state
└── Rendering scheduling

PTY Reader
└── Reads shell output

PTY Writer
└── Writes keyboard/application input
```

The implementation should avoid unnecessary threads.

The terminal state must have clear ownership.

---

# 6. Application Lifecycle

Startup:

```text
main()
  ↓
EventLoop
  ↓
Application Resume
  ↓
Create Window
  ↓
Initialize WGPU
  ↓
Create PTY
  ↓
Spawn Shell
  ↓
Create Terminal State
  ↓
Start Event Processing
```

Shutdown:

```text
Close Window
  ↓
Stop Application
  ↓
Terminate/close PTY
  ↓
Child Process exits
  ↓
Release Renderer
  ↓
Exit
```

---

# 7. PTY Architecture

The PTY subsystem is responsible for creating and maintaining the pseudo-terminal.

Current conceptual API:

```rust
pub struct Pty {
    master: Box<dyn MasterPty + Send>,
    writer: Box<dyn Write + Send>,
}
```

Responsibilities:

- create PTY
- spawn shell
- read PTY output
- write input
- resize PTY
- close PTY
- detect process termination

The PTY layer must not parse terminal escape sequences.

That belongs to the terminal emulator.

---

# 8. Shell Management

Vector should determine the user's configured shell.

Typical examples:

```text
/bin/zsh
/bin/bash
/usr/bin/fish
```

The shell is launched through the PTY.

Vector should not modify shell behavior unless explicitly required for terminal integration.

---

# 9. PTY Output Workflow

```text
Shell
 ↓
PTY slave
 ↓
PTY master
 ↓
Reader
 ↓
Byte stream
 ↓
VT Parser
 ↓
Terminal State
```

The reader should preserve byte order.

Terminal parsing must process the stream continuously.

---

# 10. PTY Input Workflow

```text
Keyboard Event
 ↓
Input Translation
 ↓
Terminal Mode Check
 ↓
PTY Writer
 ↓
Shell / Application
```

Examples:

```text
Character input
Arrow keys
Function keys
Ctrl+C
Ctrl+D
Tab
Enter
Backspace
Mouse events
```

---

# 11. PTY Resize

Terminal size is expressed in rows and columns.

When the Vector window changes size:

```text
Window Resize
 ↓
Calculate columns / rows
 ↓
Resize Terminal Screen
 ↓
Resize PTY
 ↓
Notify Shell
 ↓
Redraw
```

The PTY size and terminal screen size must remain consistent.

---

# 12. Terminal Emulator

The terminal emulator is the semantic core of Vector.

It receives bytes and modifies terminal state.

Conceptually:

```rust
pub struct Terminal {
    pub screen: Screen,
    pub cursor: Cursor,
}
```

The parser should remain a separate persistent component.

Preferred architecture:

```text
Terminal
├── Screen
├── Cursor
├── Modes
├── Attributes
└── State

TerminalParser
└── persistent VT parser
```

---

# 13. Persistent Parser

A persistent parser is required.

Incorrect design:

```text
process(data)
    create parser
    parse data
    destroy parser
```

This breaks terminal escape sequences when one sequence is split across PTY reads.

Correct design:

```text
TerminalParser
        │
        ▼
persistent parser state
        │
        ▼
multiple PTY reads
```

For example, a CSI sequence may arrive as:

```text
Read 1:
ESC [

Read 2:
31

Read 3:
m
```

The parser must preserve its state between reads.

---

# 14. VT Parsing

Vector uses the `vte` crate as the foundation for terminal protocol parsing.

The parser dispatches terminal actions to the terminal state.

```text
PTY bytes
    ↓
vte::Parser
    ↓
Perform implementation
    ↓
Terminal state mutation
```

---

# 15. VT Commands

The implementation should progressively support:

### C0 Controls

- BEL
- BS
- HT
- LF
- VT
- FF
- CR

### CSI

- CUU
- CUD
- CUF
- CUB
- CUP
- ED
- EL
- SGR
- scrolling
- insert/delete operations

### ESC

- terminal reset
- mode operations
- save/restore cursor

### OSC

Eventually:

- title
- hyperlinks
- clipboard-related protocols
- notifications
- shell integration

---

# 16. Screen Model

The screen is a rectangular grid.

```text
Screen
├── columns
├── rows
└── cells[]
```

A cell contains at minimum:

```text
character
foreground
background
bold
italic
underline
inverse
```

Future fields may include:

```text
wide-character state
hyperlink ID
dirty flag
combining characters
```

---

# 17. Cell Model

A terminal cell represents a logical display position.

Example:

```text
┌───────┐
│ Cell  │
├───────┤
│ char  │
│ fg    │
│ bg    │
│ style │
└───────┘
```

The renderer should consume cell state without implementing terminal semantics.

---

# 18. Cursor Model

Cursor state contains:

```text
row
column
visible
style
```

Future cursor styles:

```text
Block
Underline
Bar
```

Cursor rendering belongs to the renderer.

Cursor movement belongs to the terminal emulator.

---

# 19. Terminal Attributes

Attributes include:

- foreground color
- background color
- bold
- italic
- underline
- inverse
- dim
- strikethrough
- blink

SGR parsing changes the current terminal attributes.

When a printable character is written, the current attributes are copied into its cell.

---

# 20. Alternate Screen

Terminal applications such as editors commonly use an alternate screen.

Vector should maintain:

```text
Main Screen
Alternate Screen
```

Switching between them must preserve the appropriate screen state.

This is essential for:

```text
vim
less
top
htop
nano
tmux
```

---

# 21. Scrollback

Scrollback should eventually be separated from the visible screen.

Conceptually:

```text
Scrollback
──────────
historical rows
──────────
visible screen
──────────
```

The renderer should only render the visible region.

---

# 22. Input Architecture

Input must translate platform events into terminal input.

Layers:

```text
winit Event
 ↓
Vector Input Layer
 ↓
Terminal Input Mode
 ↓
Encoded bytes
 ↓
PTY
```

The input layer should understand:

- modifiers
- key codes
- text input
- application cursor mode
- application keypad mode
- mouse reporting

---

# 23. Text System

Vector uses `cosmic-text`.

Responsibilities:

- font discovery
- font fallback
- shaping
- Unicode handling
- glyph layout

The terminal emulator should not directly depend on font rendering details.

---

# 24. Glyph Pipeline

Target architecture:

```text
Cell
 ↓
Unicode Character
 ↓
Font Selection
 ↓
Shaping
 ↓
Glyph ID
 ↓
Glyph Cache
 ↓
Rasterization
 ↓
Glyph Atlas
 ↓
GPU
```

Repeated glyphs should not be rasterized repeatedly.

---

# 25. Glyph Cache

A glyph cache should key entries using properties such as:

```text
font
glyph ID
font size
weight
style
rendering mode
```

A cache miss causes rasterization.

A cache hit reuses the existing glyph.

---

# 26. Glyph Atlas

The target renderer should maintain one or more GPU-compatible atlases.

Conceptually:

```text
GPU Glyph Atlas
┌───────────────────────────┐
│ A │ B │ C │ D │ E │ ...   │
│───────────────────────────│
│ a │ b │ c │ d │ e │ ...   │
│───────────────────────────│
│ symbols / unicode / ...   │
└───────────────────────────┘
```

Cells reference glyph atlas regions instead of storing individual rasterized textures.

---

# 27. WGPU Renderer

WGPU provides the GPU abstraction.

The renderer is responsible for:

- surface configuration
- GPU device
- queue
- command encoding
- render passes
- buffers
- textures
- glyph atlas
- presentation

The renderer must not interpret ANSI/VT sequences.

---

# 28. Render Pipeline

Target rendering:

```text
Terminal State
      ↓
Determine Dirty Cells
      ↓
Generate Cell Instances
      ↓
Reference Glyph Atlas
      ↓
Upload/Update GPU Buffers
      ↓
WGPU Render Pass
      ↓
Present
```

---

# 29. Dirty Rendering

Eventually Vector should avoid redrawing unchanged terminal cells.

Each cell can have a dirty state.

```text
PTY output
 ↓
Changed cells
 ↓
Mark dirty
 ↓
Renderer consumes dirty region
 ↓
Clear dirty state
```

This becomes important during high-throughput terminal workloads.

---

# 30. Frame Scheduling

The current development implementation may request redraws aggressively.

That is acceptable during early development.

The production renderer should move toward event-driven redraw scheduling:

```text
Input
 ├── request redraw
 │
PTY output
 ├── request redraw
 │
Resize
 ├── request redraw
 │
Animation/cursor blink
 └── request redraw
```

Avoid an unconditional infinite redraw loop in the final architecture.

---

# 31. Cursor Rendering

The cursor is rendered separately from normal cell contents.

Reasons:

- blinking
- style changes
- visibility
- selection interaction
- terminal modes

---

# 32. Selection

Selection should operate on terminal coordinates.

```text
Start:
(column, row)

End:
(column, row)
```

The selection layer can then:

- highlight selected cells
- generate copied text
- interact with clipboard

---

# 33. Clipboard

Vector should eventually support:

- copy
- paste
- primary selection where appropriate
- clipboard integration

Clipboard handling must be kept separate from terminal parsing.

---

# 34. Tabs

A tab represents an independent session.

```text
Window
├── Tab
│   └── Session
├── Tab
│   └── Session
└── Tab
    └── Session
```

---

# 35. Panes

A pane is a visual container for a session.

Future architecture:

```text
Window
└── Layout
    ├── Pane
    │   └── Session
    └── Pane
        └── Session
```

The layout system should not own terminal state.

---

# 36. Configuration

Future configuration categories:

```text
Font
Font size
Theme
Colors
Cursor
Opacity
Padding
Scrollback
Shell
Startup command
Keybindings
Mouse behavior
Profiles
```

Configuration should be represented by explicit typed Rust structures rather than arbitrary string lookups throughout the codebase.

---

# 37. Profiles

A profile may eventually define:

```text
Profile
├── shell
├── working directory
├── font
├── font size
├── palette
├── cursor
├── scrollback
└── startup command
```

---

# 38. SSH Architecture

Vector should initially rely on the system SSH client.

```text
Vector
 ↓
PTY
 ↓
ssh
 ↓
Network
 ↓
Remote server
 ↓
Remote shell
```

Native SSH management can be added later without coupling SSH protocol implementation to the renderer.

---

# 39. Container Support

Container workflows should use the same terminal abstraction.

Example:

```text
Vector
 ↓
PTY
 ↓
podman / toolbox / distrobox
 ↓
container shell
```

Container-specific functionality should remain optional and modular.

---

# 40. Security Model

Vector executes arbitrary programs because that is fundamental to being a terminal emulator.

Therefore:

- do not silently execute OSC payloads
- treat hyperlinks as untrusted
- carefully handle clipboard protocols
- do not trust terminal escape sequences
- avoid unsafe FFI boundaries
- validate external input
- avoid unnecessary privileges

The terminal must assume that bytes received from a remote system may be malicious.

---

# 41. OSC Security

OSC sequences may contain URLs, titles, clipboard data, and other metadata.

Vector must not automatically perform privileged actions based solely on terminal output.

Potentially dangerous actions should require explicit user interaction.

---

# 42. C and C++ Policy

Vector is primarily a Rust project.

C/C++ may be used only when there is a compelling technical reason.

Examples:

- specialized native library integration
- platform-specific functionality
- performance-critical existing implementation
- mature C library with no suitable Rust equivalent

C/C++ should not be introduced merely because it is familiar.

---

# 43. FFI Rules

Any C/C++ integration should have a narrow boundary:

```text
Rust
 │
 ├── Safe API
 │
 ▼
FFI Boundary
 │
 ▼
C/C++
```

Rules:

1. Keep FFI isolated.
2. Prefer opaque handles.
3. Clearly document ownership.
4. Avoid passing Rust references across ABI boundaries.
5. Keep unsafe code localized.
6. Provide safe Rust wrappers.
7. Test the boundary independently.

---

# 44. Error Handling

Application errors should use `Result` where recovery is possible.

Subsystem-specific errors should provide useful context.

Examples:

```text
PTY creation failed
Shell spawn failed
GPU adapter unavailable
Surface configuration failed
Font loading failed
Renderer initialization failed
```

Avoid silently swallowing important errors.

---

# 45. Logging

Development logging should distinguish:

```text
INFO
WARN
ERROR
DEBUG
TRACE
```

Terminal byte streams should not be dumped continuously in production.

Diagnostic output that was useful during early development should eventually be replaced by controlled logging.

---

# 46. Performance Engineering

Performance should be measured using representative workloads.

Important workloads:

```text
cat large_file
yes
find /
git diff
cargo build
htop
vim
tmux
ssh
Unicode-heavy output
ANSI-heavy output
```

Important metrics:

- input latency
- frame time
- CPU usage
- GPU usage
- memory usage
- parser throughput
- glyph cache hit rate
- redraw count

---

# 47. Testing Strategy

Testing should exist at multiple levels.

## Unit Tests

Test:

- cursor
- screen
- cells
- colors
- modes

## Parser Tests

Feed byte sequences and verify terminal state.

Example:

```text
Input:
ESC [ 2 J

Expected:
Screen cleared
```

## PTY Tests

Verify:

- shell launches
- input reaches shell
- output returns
- resize works
- process termination works

## Renderer Tests

Verify:

- glyph layout
- glyph caching
- cell positioning
- resize behavior

## Integration Tests

Run realistic terminal applications.

---

# 48. Compatibility Testing

Eventually test against:

```text
bash
zsh
fish
tmux
vim
neovim
less
nano
top
htop
ssh
git
cargo
python
node
```

Terminal compatibility is a practical requirement.

---

# 49. Repository Engineering Workflow

Every feature should follow:

```text
Idea
 ↓
Scope
 ↓
Architecture review
 ↓
Implementation
 ↓
Unit tests
 ↓
Integration tests
 ↓
Performance check
 ↓
Documentation
 ↓
Review
 ↓
Merge
```

---

# 50. Feature Development Workflow

Before coding:

1. Define the feature.
2. Define what it does.
3. Define what it does not do.
4. Identify affected modules.
5. Identify compatibility requirements.
6. Identify security implications.
7. Identify performance implications.

Then implement.

---

# 51. Bug Fix Workflow

```text
Reproduce
 ↓
Minimize
 ↓
Identify subsystem
 ↓
Add regression test
 ↓
Fix
 ↓
Run complete test suite
 ↓
Document if architectural
```

Do not fix terminal bugs only by changing renderer behavior.

Find the subsystem where the semantic error occurs.

---

# 52. Architecture Change Workflow

Major changes should include:

```text
Problem
 ↓
Current design
 ↓
Limitations
 ↓
Proposed design
 ↓
Alternatives
 ↓
Trade-offs
 ↓
Migration plan
 ↓
Implementation
```

Architectural decisions should be documented.

---

# 53. Current Development State

The current project has established:

```text
Application
   ↓
Winit Window
   ↓
WGPU
   ↓
PTY
   ↓
Shell
   ↓
PTY Output
   ↓
Terminal Screen
   ↓
cosmic-text
```

The major missing piece is the production-quality GPU terminal renderer.

---

# 54. Current Milestone

## Milestone: Visible Interactive Terminal

Goal:

> Make Vector behave like a real graphical terminal for basic shell workloads.

Requirements:

- [x] Window
- [x] PTY
- [x] Shell
- [x] PTY output
- [x] Terminal state
- [x] Basic parser
- [x] Keyboard events
- [x] Text shaping
- [ ] Render terminal cells into the Vector window
- [ ] Write keyboard input into PTY
- [ ] Correct Enter behavior
- [ ] Correct backspace behavior
- [ ] Correct cursor rendering
- [ ] Correct resize

---

# 55. Milestone: Terminal Core

Requirements:

- persistent parser
- complete cursor movement
- SGR
- colors
- alternate screen
- scrolling
- terminal modes
- resize
- scrollback
- OSC foundation

---

# 56. Milestone: GPU Renderer

Requirements:

- glyph cache
- atlas
- GPU cell instances
- background rectangles
- glyph rendering
- cursor
- selection
- dirty regions
- efficient frame scheduling

---

# 57. Milestone: Usable Terminal

Requirements:

- copy
- paste
- mouse
- selection
- tabs
- panes
- profiles
- configuration
- themes
- search
- hyperlinks

---

# 58. Milestone: Advanced Terminal

Requirements:

- SSH session management
- container integration
- session persistence
- advanced OSC
- shell integration
- notifications
- accessibility

---

# 59. Milestone: Production

Requirements:

- compatibility suite
- performance benchmarks
- crash recovery
- packaging
- documentation
- accessibility
- security review
- stable configuration format
- release process

---

# 60. Definition of Done

A feature is not complete merely because it compiles.

A feature is considered complete when:

- implementation works
- ownership is clear
- errors are handled
- relevant tests exist
- regressions are covered
- performance is acceptable
- documentation is updated
- architecture remains understandable

---

# 61. Production Readiness

Vector should not be considered production-ready until:

```text
Terminal Core
     +
Renderer
     +
Input
     +
PTY
     +
Compatibility
     +
Accessibility
     +
Security
     +
Performance
     +
Packaging
```

are all sufficiently mature.

---

# 62. Known Development Risks

## Terminal Compatibility

Terminal emulation has a large compatibility surface.

Solution:

Build compatibility tests continuously.

## Renderer Complexity

GPU text rendering is significantly more complex than simply displaying text.

Solution:

Develop the renderer incrementally.

## Unicode

Unicode includes:

- combining characters
- wide characters
- grapheme clusters
- bidirectional text
- emoji
- font fallback

Solution:

Use mature text libraries and maintain a clear distinction between logical characters and display cells.

## Performance

High-volume terminal output can overwhelm naive renderers.

Solution:

Use batching, caching, dirty regions, and measured optimization.

---

# 63. Long-Term Architecture

The target architecture is:

```text
                         ┌─────────────────┐
                         │     Vector      │
                         │   Application   │
                         └────────┬────────┘
                                  │
               ┌──────────────────┼──────────────────┐
               │                  │                  │
        ┌──────▼──────┐    ┌──────▼──────┐    ┌──────▼──────┐
        │     UI      │    │   Session   │    │    Input    │
        └─────────────┘    └──────┬──────┘    └─────────────┘
                                  │
                           ┌──────▼──────┐
                           │     PTY     │
                           └──────┬──────┘
                                  │
                           ┌──────▼──────┐
                           │    Shell    │
                           └─────────────┘

PTY Output
    │
    ▼
┌───────────────┐
│  VT Parser    │
└───────┬───────┘
        │
        ▼
┌───────────────────────┐
│   Terminal Emulator   │
│                       │
│ Screen                │
│ Cursor                │
│ Attributes            │
│ Modes                 │
│ Scrollback             │
└───────────┬───────────┘
            │
            ▼
┌───────────────────────┐
│      Text System      │
│                       │
│ Shaping               │
│ Font Fallback         │
│ Glyph Cache            │
│ Glyph Atlas            │
└───────────┬───────────┘
            │
            ▼
┌───────────────────────┐
│     GPU Renderer      │
│         WGPU          │
└───────────┬───────────┘
            │
            ▼
         Window
```

---

# 64. Engineering Philosophy

Vector should remain understandable.

Avoid premature abstraction.

Avoid unnecessary dependencies.

Avoid copying terminal state between subsystems.

Avoid mixing UI concerns with terminal semantics.

Avoid putting terminal logic into GPU code.

Avoid optimizing code without measurements.

Prefer explicit ownership.

Prefer small modules.

Prefer testable components.

---

# 65. Final Product Goal

The final Vector should provide:

```text
A native Linux terminal
        +
Real PTY sessions
        +
Excellent VT compatibility
        +
Modern text rendering
        +
GPU acceleration
        +
Low latency
        +
Tabs
        +
Panes
        +
Profiles
        +
Themes
        +
Clipboard
        +
Mouse
        +
SSH workflows
        +
Container workflows
        +
Accessibility
```

The goal is not to build a toy terminal.

The goal is to build a serious terminal emulator with a modern engineering foundation.

---

# 66. The Core Rule

Vector should always preserve this separation:

```text
              SHELL
                │
        executes commands
                │
                ▼
               PTY
                │
        transports bytes
                │
                ▼
         VT TERMINAL CORE
                │
       interprets semantics
                │
                ▼
          TERMINAL STATE
                │
          describes cells
                │
                ▼
            RENDERER
                │
             draws
                │
                ▼
             WINDOW
```

This separation is the foundation of Vector.
