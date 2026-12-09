// VT/ANSI parser.
// Converts raw terminal escape sequences into operations on Terminal.

use vte::{
    Params,
    Parser,
    Perform,
};

use super::emulator::Terminal;

pub struct TerminalParser {
    parser: Parser,
}

impl TerminalParser {
    pub fn new() -> Self {
        Self {
            parser: Parser::new(),
        }
    }

    pub fn process(
        &mut self,
        terminal: &mut Terminal,
        data: &[u8],
    ) {
        let mut performer =
            TerminalPerformer {
                terminal,
            };

        self.parser.advance(
            &mut performer,
            data,
        );
    }
}

impl Default for TerminalParser {
    fn default() -> Self {
        Self::new()
    }
}

struct TerminalPerformer<'a> {
    terminal: &'a mut Terminal,
}

impl Perform for TerminalPerformer<'_> {
    fn print(
        &mut self,
        character: char,
    ) {
        self.terminal.put_char(character);
    }

    fn execute(
        &mut self,
        byte: u8,
    ) {
        match byte {
            // Backspace
            0x08 => {
                self.terminal.backspace();
            }

            // Horizontal tab
            0x09 => {
                self.terminal.tab();
            }

            // Line feed
            0x0A => {
                self.terminal.line_feed();
            }

            // Vertical tab
            0x0B => {
                self.terminal.line_feed();
            }

            // Form feed
            0x0C => {
                self.terminal.line_feed();
            }

            // Carriage return
            0x0D => {
                self.terminal.carriage_return();
            }

            // Bell
            0x07 => {
                // TODO:
                // terminal bell / notification
            }

            _ => {}
        }
    }

    fn csi_dispatch(
        &mut self,
        params: &Params,
        _intermediates: &[u8],
        _ignore: bool,
        action: char,
    ) {
        if !_ignore && _intermediates == b"?" && matches!(action, 'h' | 'l') {
            let enabled = action == 'h';
            for param in params.iter() {
                match param.first().copied() {
                    Some(25) => self.terminal.cursor_visible = enabled,
                    Some(47 | 1047 | 1049) => self.terminal.set_alternate_screen(enabled),
                    _ => {}
                }
            }
            return;
        }
        if _ignore || !_intermediates.is_empty() {
            return;
        }
        let values: Vec<u16> = params
            .iter()
            .filter_map(|param| {
                param.first().copied()
            })
            .collect();

        match action {
            // -------------------------------------------------
            // CUU — Cursor Up
            // CSI n A
            // -------------------------------------------------

            'A' => {
                let amount =
                    values.first()
                        .copied()
                        .unwrap_or(1).max(1);

                self.terminal.cursor.row =
                    self.terminal.cursor.row
                        .saturating_sub(
                            amount as usize
                        );
            }

            // -------------------------------------------------
            // CUD — Cursor Down
            // CSI n B
            // -------------------------------------------------

            'B' => {
                let amount =
                    values.first()
                        .copied()
                        .unwrap_or(1).max(1);

                self.terminal.cursor.row =
                    (
                        self.terminal.cursor.row
                            + amount as usize
                    )
                    .min(
                        self.terminal
                            .screen
                            .rows
                            .saturating_sub(1),
                    );
            }

            // -------------------------------------------------
            // CUF — Cursor Forward
            // CSI n C
            // -------------------------------------------------

            'C' => {
                let amount =
                    values.first()
                        .copied()
                        .unwrap_or(1).max(1);

                self.terminal.cursor.column =
                    (
                        self.terminal.cursor.column
                            + amount as usize
                    )
                    .min(
                        self.terminal
                            .screen
                            .columns
                            .saturating_sub(1),
                    );
            }

            // -------------------------------------------------
            // CUB — Cursor Back
            // CSI n D
            // -------------------------------------------------

            'D' => {
                let amount =
                    values.first()
                        .copied()
                        .unwrap_or(1).max(1);

                self.terminal.cursor.column =
                    self.terminal.cursor.column
                        .saturating_sub(
                            amount as usize
                        );
            }

            // -------------------------------------------------
            // CUP — Cursor Position
            // CSI row ; column H
            // -------------------------------------------------

            'H' | 'f' => {
                let row =
                    values.first()
                        .copied()
                        .unwrap_or(1)
                        .max(1);

                let column =
                    values.get(1)
                        .copied()
                        .unwrap_or(1)
                        .max(1);

                self.terminal.cursor.row =
                    (row as usize - 1)
                        .min(
                            self.terminal
                                .screen
                                .rows
                                .saturating_sub(1),
                        );

                self.terminal.cursor.column =
                    (column as usize - 1)
                        .min(
                            self.terminal
                                .screen
                                .columns
                                .saturating_sub(1),
                        );
            }

            // -------------------------------------------------
            // ED — Erase Display
            // CSI n J
            // -------------------------------------------------

            'J' => {
                let mode =
                    values.first()
                        .copied()
                        .unwrap_or(0);

                match mode {
                    // Cursor → end
                    0 => {
                        let row =
                            self.terminal.cursor.row;

                        let column =
                            self.terminal.cursor.column;

                        for r in row
                            ..self.terminal.screen.rows
                        {
                            let start =
                                if r == row {
                                    column
                                } else {
                                    0
                                };

                            for c in start
                                ..self.terminal.screen.columns
                            {
                                if let Some(cell) =
                                    self.terminal.screen
                                        .get_mut(c, r)
                                {
                                    *cell =
                                        Default::default();
                                }
                            }
                        }
                    }

                    // Beginning → cursor
                    1 => {
                        let row =
                            self.terminal.cursor.row;

                        let column =
                            self.terminal.cursor.column;

                        for r in 0..=row {
                            let end =
                                if r == row {
                                    column
                                } else {
                                    self.terminal.screen.columns
                                };

                            for c in 0..=end {
                                if let Some(cell) =
                                    self.terminal.screen
                                        .get_mut(c, r)
                                {
                                    *cell =
                                        Default::default();
                                }
                            }
                        }
                    }

                    // Entire screen
                    2 => {
                        self.terminal
                            .screen
                            .clear();
                    }

                    _ => {}
                }
            }

            // -------------------------------------------------
            // EL — Erase Line
            // CSI n K
            // -------------------------------------------------

            'K' => {
                let mode =
                    values.first()
                        .copied()
                        .unwrap_or(0);

                let row =
                    self.terminal.cursor.row;

                let column =
                    self.terminal.cursor.column;

                match mode {
                    // Cursor → end
                    0 => {
                        for c in column
                            ..self.terminal.screen.columns
                        {
                            if let Some(cell) =
                                self.terminal.screen
                                    .get_mut(c, row)
                            {
                                *cell =
                                    Default::default();
                            }
                        }
                    }

                    // Beginning → cursor
                    1 => {
                        for c in 0..=column {
                            if let Some(cell) =
                                self.terminal.screen
                                    .get_mut(c, row)
                            {
                                *cell =
                                    Default::default();
                            }
                        }
                    }

                    // Entire line
                    2 => {
                        for c in
                            0..self.terminal.screen.columns
                        {
                            if let Some(cell) =
                                self.terminal.screen
                                    .get_mut(c, row)
                            {
                                *cell =
                                    Default::default();
                            }
                        }
                    }

                    _ => {}
                }
            }

            'G' | '`' => {
                self.terminal.cursor.column = (values.first().copied().unwrap_or(1).max(1) as usize - 1).min(self.terminal.screen.columns.saturating_sub(1));
            }
            'd' => {
                self.terminal.cursor.row = (values.first().copied().unwrap_or(1).max(1) as usize - 1).min(self.terminal.screen.rows.saturating_sub(1));
            }
            'X' => {
                let row = self.terminal.cursor.row;
                let start = self.terminal.cursor.column;
                let count = values.first().copied().unwrap_or(1).max(1) as usize;
                for column in start..start.saturating_add(count).min(self.terminal.screen.columns) {
                    if let Some(cell) = self.terminal.screen.get_mut(column, row) {
                        *cell = Default::default();
                    }
                }
            }

            // SGR — colors/styles.
            //
            // We will implement:
            // 0   reset
            // 1   bold
            // 3   italic
            // 4   underline
            // 30-37 foreground
            // 40-47 background
            // 90-97 bright foreground
            // etc.
            'm' => apply_sgr(&mut self.terminal.style, &values),

            _ => {}
        }
    }

    fn esc_dispatch(
        &mut self,
        _intermediates: &[u8],
        _ignore: bool,
        byte: u8,
    ) {
        match byte {
            // RIS — full terminal reset.
            b'c' => {
                self.terminal.reset();
            }

            _ => {}
        }
    }

    fn osc_dispatch(
        &mut self,
        _params: &[&[u8]],
        _bell_terminated: bool,
    ) {
        // OSC will eventually handle:
        //
        // - terminal title
        // - hyperlinks
        // - notifications
        // - clipboard integration
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn split_escape_sequence_preserves_parser_state() {
        let mut terminal = Terminal::new(8, 3);
        let mut parser = TerminalParser::new();
        parser.process(&mut terminal, b"\x1b[2;");
        parser.process(&mut terminal, b"3HX");
        assert_eq!(terminal.screen.get(2, 1).unwrap().character, 'X');
    }

    #[test]
    fn erase_characters_does_not_move_cursor() {
        let mut terminal = Terminal::new(8, 2);
        let mut parser = TerminalParser::new();
        parser.process(&mut terminal, b"abcd\x1b[2G\x1b[2X");
        assert_eq!(terminal.cursor.column, 1);
        assert_eq!(terminal.screen.get(1, 0).unwrap().character, ' ');
        assert_eq!(terminal.screen.get(3, 0).unwrap().character, 'd');
    }
}


fn palette(index: u16) -> super::cell::Color {
    use super::cell::Color;
    const BASE: [(u8,u8,u8);16] = [
        (0,0,0),(205,49,49),(13,188,121),(229,229,16),
        (36,114,200),(188,63,188),(17,168,205),(229,229,229),
        (102,102,102),(241,76,76),(35,209,139),(245,245,67),
        (59,142,234),(214,112,214),(41,184,219),(255,255,255),
    ];
    let (r,g,b) = match index {
        0..=15 => BASE[index as usize],
        16..=231 => {
            let n = index - 16;
            let level = |v: u16| if v == 0 { 0 } else { (55 + 40*v) as u8 };
            (level(n/36),level((n/6)%6),level(n%6))
        }
        232..=255 => { let v = (8 + 10*(index-232)) as u8; (v,v,v) }
        _ => (0,0,0),
    };
    Color { r,g,b }
}

fn apply_sgr(style: &mut super::cell::Cell, values: &[u16]) {
    use super::cell::Color;
    let mut iter = values.iter().copied();
    if values.is_empty() { *style = Default::default(); }
    while let Some(code) = iter.next() {
        match code {
            0 => *style = Default::default(),
            1 => style.bold = true,
            3 => style.italic = true,
            4 => style.underline = true,
            7 => style.inverse = true,
            22 => style.bold = false,
            23 => style.italic = false,
            24 => style.underline = false,
            27 => style.inverse = false,
            30..=37 => style.foreground = palette(code-30),
            40..=47 => style.background = palette(code-40),
            90..=97 => style.foreground = palette(code-90+8),
            100..=107 => style.background = palette(code-100+8),
            39 => style.foreground = Color::DEFAULT_FG,
            49 => style.background = Color::DEFAULT_BG,
            38 | 48 => {
                let color = match iter.next() {
                    Some(5) => iter.next().filter(|v| *v <= 255).map(palette),
                    Some(2) => match (iter.next(),iter.next(),iter.next()) {
                        (Some(r),Some(g),Some(b)) if r<=255 && g<=255 && b<=255 => Some(Color {r:r as u8,g:g as u8,b:b as u8}),
                        _ => None,
                    },
                    _ => break,
                };
                if let Some(color) = color {
                    if code == 38 { style.foreground = color; } else { style.background = color; }
                }
            }
            _ => {}
        }
    }
}

#[cfg(test)]
mod sgr_tests {
    use super::*;
    #[test]
    fn rendition_is_applied_and_reset() {
        let mut terminal = Terminal::new(8, 2);
        let mut parser = TerminalParser::new();
        parser.process(&mut terminal, b"\x1b[1;38;2;12;34;56mA\x1b[0mB");
        let a = terminal.screen.get(0,0).unwrap();
        assert!(a.bold);
        assert_eq!((a.foreground.r,a.foreground.g,a.foreground.b),(12,34,56));
        assert!(!terminal.screen.get(1,0).unwrap().bold);
    }
}


#[cfg(test)]
mod alternate_tests {
    use super::*;
    #[test]
    fn alternate_screen_restores_primary_content() {
        let mut terminal = Terminal::new(8, 2);
        let mut parser = TerminalParser::new();
        parser.process(&mut terminal, b"A\x1b[?1049hB\x1b[?25l");
        assert_eq!(terminal.screen.get(0,0).unwrap().character, 'B');
        assert!(!terminal.cursor_visible);
        parser.process(&mut terminal, b"\x1b[?1049l\x1b[?25h");
        assert_eq!(terminal.screen.get(0,0).unwrap().character, 'A');
        assert!(terminal.cursor_visible);
    }
}
