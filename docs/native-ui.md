# Native desktop frontend

Status: proposed; existing renderer remains intact until a replacement is validated.

Use Rust with GTK4, Libadwaita and GTK4 VTE bindings. VTE owns terminal emulation, PTY lifecycle, selection, clipboard, scrollback, Unicode and accessibility. GTK owns window actions, focus, menus, tabs and settings. Avoid maintaining a second terminal engine in the production frontend unless there is a demonstrated requirement.

Acceptance: Fedora Wayland and X11 smoke tests, shell startup and exit, keyboard shortcuts, mouse selection, clipboard, scrollback, tabs, font and color settings, accessibility, idle CPU and memory measurements, CI and installable desktop package. Keep the experimental WGPU implementation available until the native frontend passes these gates. Do not claim GNOME Terminal parity without runtime evidence.
