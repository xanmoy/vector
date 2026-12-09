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
            'm' => {}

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
