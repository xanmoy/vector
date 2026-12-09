use cosmic_text::{
    Attrs,
    Buffer,
    Color,
    FontSystem,
    Family,
    Metrics,
    Shaping,
    SwashCache,
};

use crate::terminal::Terminal;

pub struct TextRenderer {
    pub font_system: FontSystem,
    pub swash_cache: SwashCache,
    pub buffer: Buffer,
    cells: Vec<crate::terminal::cell::Cell>,
    columns: usize,
    cursor: (usize, usize),
    cursor_visible: bool,
}

impl TextRenderer {
    pub fn new() -> Self {
        let mut font_system = FontSystem::new();

        let metrics = Metrics::new(
            16.0,
            20.0,
        );

        let mut buffer =
            Buffer::new(
                &mut font_system,
                metrics,
            );

        buffer.set_size(
            Some(2000.0),
            Some(1000.0),
        );

        Self {
            font_system,
            swash_cache: SwashCache::new(),
            buffer,
            cells: Vec::new(),
            columns: 0,
            cursor: (0, 0),
            cursor_visible: true,
        }
    }

    pub fn update(
        &mut self,
        terminal: &Terminal,
    ) {
        self.cursor_visible = terminal.cursor_visible;
        self.cells.clone_from(&terminal.screen.cells);
        self.columns = terminal.screen.columns;
        self.cursor = (terminal.cursor.column.min(self.columns.saturating_sub(1)), terminal.cursor.row);
        let mut text = String::new();

        for row in 0..terminal.screen.rows {
            for column in 0..terminal.screen.columns {
                if let Some(cell) =
                    terminal.screen.get(
                        column,
                        row,
                    )
                {
                    text.push(
                        cell.character,
                    );
                }
            }

            text.push('\n');
        }

        self.buffer.set_text(
            &text,
            &Attrs::new().family(Family::Monospace),
            Shaping::Advanced,
            None,
        );

        self.buffer.shape_until_scroll(
            &mut self.font_system,
            false,
        );
    }

    pub fn render_rgba(
        &mut self,
        width: u32,
        height: u32,
    ) -> Vec<u8> {
        let mut pixels =
            vec![
                0u8;
                (width * height * 4)
                    as usize
            ];

        // Terminal background.
        for pixel in
            pixels.chunks_exact_mut(4)
        {
            pixel[0] = 10;
            pixel[1] = 10;
            pixel[2] = 12;
            pixel[3] = 255;
        }

        // Paint cell backgrounds using the provisional 10x20 pixel grid.
        if self.columns > 0 {
            for (index, cell) in self.cells.iter().enumerate() {
                let color = if cell.inverse { cell.foreground } else { cell.background };
                let x = (index % self.columns) * 10;
                let y = (index / self.columns) * 20;
                for py in y..(y + 20).min(height as usize) {
                    for px in x..(x + 10).min(width as usize) {
                        let offset = (py * width as usize + px) * 4;
                        pixels[offset..offset + 4].copy_from_slice(&[color.r, color.g, color.b, 255]);
                    }
                }
            }
        }

        // Terminal text color.
        let text_color =
            Color::rgb(
                230,
                230,
                235,
            );

        let cells = &self.cells;
        let columns = self.columns;
        self.buffer.draw(
            &mut self.font_system,
            &mut self.swash_cache,
            text_color,
            |x, y, w, h, color| {
                let rgba =
                    color.as_rgba();

                for row in 0..h {
                    for column in 0..w {
                        let px =
                            x + column as i32;

                        let py =
                            y + row as i32;

                        if px < 0
                            || py < 0
                            || px >= width as i32
                            || py >= height as i32
                        {
                            continue;
                        }

                        let index =
                            (
                                py as u32
                                    * width
                                    + px as u32
                            ) as usize
                                * 4;

                        let foreground = if columns > 0 && (px as usize / 10) < columns {
                            cells.get((py as usize / 20) * columns + px as usize / 10).map(|cell| if cell.inverse { cell.background } else { cell.foreground })
                        } else { None };
                        let rgb = foreground.map(|c| [c.r,c.g,c.b]).unwrap_or([rgba[0],rgba[1],rgba[2]]);
                        let alpha = u32::from(rgba[3]);
                        for channel in 0..3 {
                            pixels[index + channel] = ((u32::from(rgb[channel]) * alpha
                                + u32::from(pixels[index + channel]) * (255 - alpha)
                                + 127) / 255) as u8;
                        }
                        pixels[index + 3] = 255;
                    }
                }
            },
        );

        // Underline cursor, kept separate from the terminal cell contents.
        if !self.cursor_visible {
            return pixels;
        }
        let (column, row) = self.cursor;
        for y in (row * 20 + 18)..(row * 20 + 20).min(height as usize) {
            for x in (column * 10)..(column * 10 + 10).min(width as usize) {
                let offset = (y * width as usize + x) * 4;
                pixels[offset..offset + 4].copy_from_slice(&[230,230,230,255]);
            }
        }
        pixels
    }
}