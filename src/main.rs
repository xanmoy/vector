// Terminal emulator: Winit + WGPU + PTY + VT parser.
// Keyboard input is sent to the PTY, shell output is parsed into
// terminal state, and TextRenderer prepares the terminal text for GPU rendering.

mod pty;
mod renderer;
mod terminal;

use std::sync::{Arc, mpsc::Receiver};

use anyhow::Result;

use pty::process::Pty;

use renderer::text::TextRenderer;

use terminal::{Terminal, TerminalParser};

use winit::{
    application::ApplicationHandler,
    dpi::PhysicalSize,
    event::{ElementState, KeyEvent, WindowEvent},
    event_loop::{ActiveEventLoop, EventLoop},
    keyboard::{KeyCode, PhysicalKey, ModifiersState},
    window::{Window, WindowId},
};

struct TerminalApp {
    window: Option<Arc<Window>>,
    wake: winit::event_loop::EventLoopProxy<()>,
    modifiers: ModifiersState,
    clipboard: Option<arboard::Clipboard>,
    renderer: Option<Renderer>,

    // Running shell / process.
    pty: Option<Pty>,

    // Bytes produced by the PTY reader.
    pty_rx: Option<Receiver<Vec<u8>>>,
    shell_closed: bool,

    // Terminal state.
    terminal: Option<Terminal>,

    // Persistent VT parser.
    parser: Option<TerminalParser>,
}

struct Renderer {
    surface: wgpu::Surface<'static>,
    device: wgpu::Device,
    queue: wgpu::Queue,
    config: wgpu::SurfaceConfiguration,
    size: PhysicalSize<u32>,
    direct_upload: bool,

    // Text shaping / layout.
    text: TextRenderer,
}

impl TerminalApp {
    fn new(wake: winit::event_loop::EventLoopProxy<()>) -> Self {
        Self {
            wake,
            window: None,
            modifiers: ModifiersState::empty(),
            clipboard: arboard::Clipboard::new().ok(),
            renderer: None,
            pty: None,
            pty_rx: None,
            shell_closed: false,
            terminal: None,
            parser: None,
        }
    }

    // ---------------------------------------------------------
    // Keyboard → PTY
    // ---------------------------------------------------------

    fn resize_terminal(&mut self, size: PhysicalSize<u32>) {
        if size.width == 0 || size.height == 0 {
            return;
        }
        // Provisional cell metrics for the 16px monospace font.
        let columns = (size.width / 10).clamp(1, u16::MAX as u32) as u16;
        let rows = (size.height / 20).clamp(1, u16::MAX as u32) as u16;
        if let Some(pty) = &self.pty {
            if let Err(error) = pty.resize(rows, columns) {
                eprintln!("PTY resize error: {error}");
                return;
            }
        }
        if let Some(terminal) = &mut self.terminal {
            terminal.resize(columns as usize, rows as usize);
        }
        if let Some(renderer) = &mut self.renderer {
            renderer.text.buffer.set_size(Some(size.width as f32), Some(size.height as f32));
        }
    }

    fn handle_key_event(&mut self, event: KeyEvent) {
        if event.state != ElementState::Pressed {
            return;
        }

        let Some(pty) = &mut self.pty else {
            return;
        };

        if self.modifiers.control_key() && self.modifiers.shift_key() && event.physical_key == PhysicalKey::Code(KeyCode::KeyV) {
            if let Some(clipboard) = &mut self.clipboard {
                if let Ok(text) = clipboard.get_text() {
                    if !text.contains(['\n', '\r']) {
                        if let Err(error) = pty.write(text.as_bytes()) { eprintln!("Paste failed: {error}"); }
                    } else { eprintln!("Multiline paste disabled until confirmation UI is available"); }
                }
            }
            return;
        }
        if self.modifiers.control_key() && !self.modifiers.alt_key() && !self.modifiers.shift_key() {
            if let PhysicalKey::Code(code) = event.physical_key {
                let keys = [KeyCode::KeyA,KeyCode::KeyB,KeyCode::KeyC,KeyCode::KeyD,KeyCode::KeyE,KeyCode::KeyF,KeyCode::KeyG,KeyCode::KeyH,KeyCode::KeyI,KeyCode::KeyJ,KeyCode::KeyK,KeyCode::KeyL,KeyCode::KeyM,KeyCode::KeyN,KeyCode::KeyO,KeyCode::KeyP,KeyCode::KeyQ,KeyCode::KeyR,KeyCode::KeyS,KeyCode::KeyT,KeyCode::KeyU,KeyCode::KeyV,KeyCode::KeyW,KeyCode::KeyX,KeyCode::KeyY,KeyCode::KeyZ];
                if let Some(index) = keys.iter().position(|key| *key == code) {
                    if let Err(error) = pty.write(&[(index + 1) as u8]) { eprintln!("PTY write error: {error}"); }
                    return;
                }
            }
        }

        // Normal text input.
        //
        // This handles characters such as:
        //
        // a b c
        // 1 2 3
        // @ # $
        // etc.
        if let Some(text) = event.text {
            if !text.is_empty() {
                if let Err(error) = pty.write(text.as_bytes()) {
                    eprintln!("PTY write error: {error}");
                }

                return;
            }
        }

        // Terminal control keys.
        let bytes: &[u8] = match event.physical_key {
            // Enter
            PhysicalKey::Code(KeyCode::Enter) => b"\r",

            // Backspace
            PhysicalKey::Code(KeyCode::Backspace) => b"\x7f",

            // Tab
            PhysicalKey::Code(KeyCode::Tab) => b"\t",

            // Escape
            PhysicalKey::Code(KeyCode::Escape) => b"\x1b",

            // Arrow keys
            PhysicalKey::Code(KeyCode::ArrowUp) => b"\x1b[A",

            PhysicalKey::Code(KeyCode::ArrowDown) => b"\x1b[B",

            PhysicalKey::Code(KeyCode::ArrowRight) => b"\x1b[C",

            PhysicalKey::Code(KeyCode::ArrowLeft) => b"\x1b[D",

            // Home / End
            PhysicalKey::Code(KeyCode::Home) => b"\x1b[H",

            PhysicalKey::Code(KeyCode::End) => b"\x1b[F",

            // Delete
            PhysicalKey::Code(KeyCode::Delete) => b"\x1b[3~",

            // Page Up / Page Down
            PhysicalKey::Code(KeyCode::PageUp) => b"\x1b[5~",

            PhysicalKey::Code(KeyCode::PageDown) => b"\x1b[6~",

            _ => return,
        };

        if let Err(error) = pty.write(bytes) {
            eprintln!("PTY write error: {error}");
        }
    }

    // ---------------------------------------------------------
    // PTY → Terminal
    // ---------------------------------------------------------

    fn process_pty_output(&mut self) -> bool {
        let mut chunks = Vec::new();

        if let Some(rx) = &self.pty_rx {
            for _ in 0..64 {
                match rx.try_recv() {
                    Ok(data) => chunks.push(data),
                    Err(std::sync::mpsc::TryRecvError::Empty) => break,
                    Err(std::sync::mpsc::TryRecvError::Disconnected) => {
                        self.shell_closed = true;
                        break;
                    }
                }
            }
        }

        let changed = !chunks.is_empty();
        for data in chunks {
            if let (Some(terminal), Some(parser)) = (&mut self.terminal, &mut self.parser) {
                parser.process(terminal, &data);
            }
        }
        changed
    }

    // ---------------------------------------------------------
    // Terminal → Text renderer
    // ---------------------------------------------------------

    fn update_renderer(&mut self) {
        let Some(terminal) = &self.terminal else {
            return;
        };

        let Some(renderer) = &mut self.renderer else {
            return;
        };

        renderer.text.update(terminal);
    }

    // ---------------------------------------------------------
    // WGPU rendering
    // ---------------------------------------------------------

    fn render(&mut self) {
        let Some(renderer) = self.renderer.as_mut() else {
            return;
        };

        let output = match renderer.surface.get_current_texture() {
            wgpu::CurrentSurfaceTexture::Success(texture) => texture,

            wgpu::CurrentSurfaceTexture::Suboptimal(texture) => texture,

            wgpu::CurrentSurfaceTexture::Lost | wgpu::CurrentSurfaceTexture::Outdated => {
                let size = renderer.size;
                renderer.resize(size);
                return;
            }

            wgpu::CurrentSurfaceTexture::Timeout | wgpu::CurrentSurfaceTexture::Occluded => {
                return;
            }

            wgpu::CurrentSurfaceTexture::Validation => {
                eprintln!("Surface validation error.");
                return;
            }
        };

        // Bootstrap renderer: rasterize terminal text and upload it directly
        // to the acquired surface when the backend supports COPY_DST.
        if renderer.direct_upload {
            let width = renderer.config.width;
            let height = renderer.config.height;
            let mut pixels = renderer.text.render_rgba(width, height);
            if matches!(renderer.config.format, wgpu::TextureFormat::Bgra8Unorm | wgpu::TextureFormat::Bgra8UnormSrgb) {
                for pixel in pixels.chunks_exact_mut(4) {
                    pixel.swap(0, 2);
                }
            }
            renderer.queue.write_texture(
                wgpu::TexelCopyTextureInfo {
                    texture: &output.texture,
                    mip_level: 0,
                    origin: wgpu::Origin3d::ZERO,
                    aspect: wgpu::TextureAspect::All,
                },
                &pixels,
                wgpu::TexelCopyBufferLayout {
                    offset: 0,
                    bytes_per_row: Some(width * 4),
                    rows_per_image: Some(height),
                },
                wgpu::Extent3d { width, height, depth_or_array_layers: 1 },
            );
            renderer.queue.submit(std::iter::empty());
            renderer.queue.present(output);
            return;
        }

        let view = output
            .texture
            .create_view(&wgpu::TextureViewDescriptor::default());

        let mut encoder = renderer
            .device
            .create_command_encoder(&wgpu::CommandEncoderDescriptor {
                label: Some("Vector Render Encoder"),
            });

        {
            let _render_pass = encoder.begin_render_pass(&wgpu::RenderPassDescriptor {
                label: Some("Vector Render Pass"),

                color_attachments: &[Some(wgpu::RenderPassColorAttachment {
                    view: &view,
                    depth_slice: None,
                    resolve_target: None,

                    ops: wgpu::Operations {
                        load: wgpu::LoadOp::Clear(wgpu::Color {
                            r: 0.04,
                            g: 0.04,
                            b: 0.05,
                            a: 1.0,
                        }),

                        store: wgpu::StoreOp::Store,
                    },
                })],

                depth_stencil_attachment: None,
                timestamp_writes: None,
                occlusion_query_set: None,
                multiview_mask: None,
            });
        }

        renderer.queue.submit(Some(encoder.finish()));

        renderer.queue.present(output);
    }
}

// =============================================================
// Renderer
// =============================================================

impl Renderer {
    async fn new(window: Arc<Window>) -> Self {
        let size = window.inner_size();

        println!("Creating WGPU instance...");

        let instance = wgpu::Instance::new(wgpu::InstanceDescriptor {
            backends: wgpu::Backends::all(),

            flags: wgpu::InstanceFlags::default(),

            memory_budget_thresholds: wgpu::MemoryBudgetThresholds::default(),

            backend_options: wgpu::BackendOptions::default(),

            display: None,
        });

        println!("Creating WGPU surface...");

        let surface = instance
            .create_surface(window)
            .expect("Failed to create WGPU surface");

        println!("Requesting GPU adapter...");

        let adapter = instance
            .request_adapter(&wgpu::RequestAdapterOptions {
                power_preference: wgpu::PowerPreference::HighPerformance,

                compatible_surface: Some(&surface),

                force_fallback_adapter: false,

                ..Default::default()
            })
            .await
            .expect("Failed to find a suitable GPU adapter");

        let adapter_info = adapter.get_info();

        println!("GPU: {}", adapter_info.name);

        println!("Backend: {:?}", adapter_info.backend);

        println!("Creating GPU device...");

        let (device, queue) = adapter
            .request_device(&wgpu::DeviceDescriptor {
                label: Some("Vector GPU Device"),

                required_features: wgpu::Features::empty(),

                required_limits: wgpu::Limits::default(),

                experimental_features: wgpu::ExperimentalFeatures::disabled(),

                memory_hints: wgpu::MemoryHints::Performance,

                trace: wgpu::Trace::Off,
            })
            .await
            .expect("Failed to create GPU device");

        println!("GPU device created.");

        let mut config = surface
            .get_default_config(&adapter, size.width.max(1), size.height.max(1))
            .expect("Surface is not supported by this GPU");

        let capabilities = surface.get_capabilities(&adapter);
        let direct_upload = capabilities.usages.contains(wgpu::TextureUsages::COPY_DST)
            && matches!(config.format, wgpu::TextureFormat::Rgba8Unorm | wgpu::TextureFormat::Rgba8UnormSrgb | wgpu::TextureFormat::Bgra8Unorm | wgpu::TextureFormat::Bgra8UnormSrgb);
        if direct_upload {
            config.usage |= wgpu::TextureUsages::COPY_DST;
        } else {
            eprintln!("Surface does not support direct terminal text upload; text rendering unavailable on this backend.");
        }
        surface.configure(&device, &config);

        println!("WGPU surface configured.");

        let text = TextRenderer::new();

        println!("Text renderer initialized.");

        Self {
            surface,
            device,
            queue,
            config,
            size,
            direct_upload,
            text,
        }
    }

    fn resize(&mut self, size: PhysicalSize<u32>) {
        if size.width == 0 || size.height == 0 {
            return;
        }

        self.size = size;

        self.config.width = size.width;

        self.config.height = size.height;

        self.surface.configure(&self.device, &self.config);
    }
}

// =============================================================
// Winit application
// =============================================================

impl ApplicationHandler for TerminalApp {
    fn resumed(&mut self, event_loop: &ActiveEventLoop) {
        if self.window.is_some() {
            return;
        }

        println!("Creating window...");

        let window = event_loop
            .create_window(
                Window::default_attributes()
                    .with_title("Vector")
                    .with_inner_size(winit::dpi::LogicalSize::new(1000.0, 650.0)),
            )
            .expect("Failed to create window");

        let window = Arc::new(window);

        println!("Window created.");

        let renderer = pollster::block_on(Renderer::new(Arc::clone(&window)));

        println!("Renderer initialized.");

        // -----------------------------------------------------
        // PTY
        // -----------------------------------------------------

        println!("Starting PTY...");

        let (pty, rx) = match Pty::spawn(self.wake.clone()) {
            Ok(result) => result,

            Err(error) => {
                eprintln!("Failed to start PTY: {error}");
                event_loop.exit();
                return;
            }
        };

        println!("PTY started.");

        self.pty = Some(pty);
        self.pty_rx = Some(rx);

        // -----------------------------------------------------
        // Terminal
        // -----------------------------------------------------

        // Temporary terminal size.
        //
        // Later this will be calculated from:
        //
        // window size
        //      ↓
        // font metrics
        //      ↓
        // columns × rows
        //      ↓
        // PTY resize

        self.terminal = Some(Terminal::new(120, 40));

        self.parser = Some(TerminalParser::new());

        // -----------------------------------------------------
        // Finish initialization
        // -----------------------------------------------------

        self.window = Some(window);
        self.renderer = Some(renderer);
        if let Some(window) = &self.window {
            let size = window.inner_size();
            self.resize_terminal(size);
        }

        if let Some(window) = &self.window {
            window.request_redraw();
        }
    }

    fn about_to_wait(&mut self, event_loop: &ActiveEventLoop) {
        if self.process_pty_output() {
            if let Some(window) = &self.window {
                window.request_redraw();
            }
        }
        if self.shell_closed {
            event_loop.exit();
            return;
        }
        event_loop.set_control_flow(winit::event_loop::ControlFlow::Wait);
    }

    fn user_event(&mut self, event_loop: &ActiveEventLoop, _event: ()) {
        if self.process_pty_output() {
            if let Some(window) = &self.window { window.request_redraw(); }
        }
        if self.shell_closed { event_loop.exit(); }
    }

    fn window_event(
        &mut self,
        event_loop: &ActiveEventLoop,
        _window_id: WindowId,
        event: WindowEvent,
    ) {
        match event {
            // -------------------------------------------------
            // Close
            // -------------------------------------------------
            WindowEvent::CloseRequested => {
                println!("Closing Vector...");

                event_loop.exit();
            }

            // -------------------------------------------------
            // Resize
            // -------------------------------------------------
            WindowEvent::Resized(size) => {
                if let Some(renderer) = &mut self.renderer {
                    renderer.resize(size);
                }
                self.resize_terminal(size);

                if let Some(window) = &self.window {
                    window.request_redraw();
                }
            }

            // -------------------------------------------------
            // Keyboard
            // -------------------------------------------------
            WindowEvent::ModifiersChanged(modifiers) => {
                self.modifiers = modifiers.state();
            }
            WindowEvent::KeyboardInput { event, .. } => {
                self.handle_key_event(event);
            }

            // -------------------------------------------------
            // Redraw
            // -------------------------------------------------
            WindowEvent::RedrawRequested => {
                self.process_pty_output();

                self.update_renderer();

                self.render();
            }

            _ => {}
        }
    }
}

// =============================================================
// Main
// =============================================================

fn main() -> Result<()> {
    println!("Starting Vector...");

    let event_loop = EventLoop::<()>::with_user_event().build()?;

    let mut app = TerminalApp::new(event_loop.create_proxy());

    event_loop.run_app(&mut app)?;

    Ok(())
}
