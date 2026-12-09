// Core terminal state.
// This module does not know about WGPU, PTYs, shells, or operating systems.

use super::{
    cursor::Cursor,
    screen::Screen,
};

pub struct Terminal {
    pub screen: Screen,
    pub cursor: Cursor,
    pub style: super::cell::Cell,
    pub cursor_visible: bool,
    primary_screen: Option<(Screen, Cursor)>,
    pub scrollback: std::collections::VecDeque<Vec<super::cell::Cell>>,
}

impl Terminal {
    pub fn new(
        columns: usize,
        rows: usize,
    ) -> Self {
        Self {
            screen: Screen::new(
                columns,
                rows,
            ),
            cursor: Cursor::new(),
            style: Default::default(),
            cursor_visible: true,
            primary_screen: None,
            scrollback: std::collections::VecDeque::new(),
        }
    }

    pub fn set_alternate_screen(&mut self, enabled: bool) {
        if enabled && self.primary_screen.is_none() {
            let screen = Screen::new(self.screen.columns, self.screen.rows);
            let primary = std::mem::replace(&mut self.screen, screen);
            let cursor = std::mem::replace(&mut self.cursor, Cursor::new());
            self.primary_screen = Some((primary, cursor));
        } else if !enabled {
            if let Some((screen, cursor)) = self.primary_screen.take() {
                let (columns, rows) = (self.screen.columns, self.screen.rows);
                self.screen = screen;
                self.cursor = cursor;
                self.resize(columns, rows);
            }
        }
    }

    pub fn resize(&mut self, columns: usize, rows: usize) {
        let columns = columns.max(1);
        let rows = rows.max(1);
        if columns == self.screen.columns && rows == self.screen.rows {
            return;
        }
        let mut screen = Screen::new(columns, rows);
        for row in 0..rows.min(self.screen.rows) {
            for column in 0..columns.min(self.screen.columns) {
                if let (Some(source), Some(target)) = (self.screen.get(column, row), screen.get_mut(column, row)) {
                    *target = *source;
                }
            }
        }
        self.screen = screen;
        self.cursor.row = self.cursor.row.min(rows - 1);
        self.cursor.column = self.cursor.column.min(columns - 1);
    }

    pub fn put_char(
        &mut self,
        character: char,
    ) {
        if self.cursor.column >= self.screen.columns {
            self.new_line();
        }

        if self.cursor.row >= self.screen.rows {
            return;
        }

        if let Some(cell) = self
            .screen
            .get_mut(
                self.cursor.column,
                self.cursor.row,
            )
        {
            *cell = self.style;
            cell.character = character;
        }

        self.cursor.column += 1;
    }

    pub fn new_line(&mut self) {
        self.carriage_return();
        self.line_feed();
    }

    pub fn carriage_return(&mut self) {
        self.cursor.column = 0;
    }

    pub fn line_feed(&mut self) {
        if self.screen.rows == 0 || self.screen.columns == 0 {
            return;
        }
        if self.cursor.row + 1 < self.screen.rows {
            self.cursor.row += 1;
        } else {
            let columns = self.screen.columns;
            if self.primary_screen.is_none() {
                if self.scrollback.len() >= 10_000 {
                    self.scrollback.pop_front();
                }
                self.scrollback.push_back(self.screen.cells[..columns].to_vec());
            }
            self.screen.cells.copy_within(columns.., 0);
            let last_row = (self.screen.rows - 1) * columns;
            self.screen.cells[last_row..].fill(Default::default());
        }
    }

    pub fn backspace(&mut self) {
        if self.cursor.column > 0 {
            self.cursor.column -= 1;
        }
    }

    pub fn tab(&mut self) {
        let next_tab =
            ((self.cursor.column / 8) + 1) * 8;

        self.cursor.column = next_tab.min(
            self.screen.columns
                .saturating_sub(1),
        );
    }

    pub fn reset(&mut self) {
        self.set_alternate_screen(false);
        self.cursor_visible = true;
        self.screen.clear();
        self.cursor.home();
        self.style = Default::default();
        self.scrollback.clear();
    }
}

#[cfg(test)]
mod tests {
    use super::Terminal;

    #[test]
    fn resize_preserves_visible_cells_and_clamps_cursor() {
        let mut terminal = Terminal::new(4, 3);
        terminal.put_char('a');
        terminal.cursor.row = 2;
        terminal.cursor.column = 3;
        terminal.resize(2, 2);
        assert_eq!(terminal.screen.get(0, 0).unwrap().character, 'a');
        assert_eq!(terminal.screen.cells.len(), 4);
        assert_eq!(terminal.cursor.row, 1);
        assert_eq!(terminal.cursor.column, 1);
    }

    #[test]
    fn wrapping_at_bottom_scrolls_screen() {
        let mut terminal = Terminal::new(2, 2);
        for character in "abcde".chars() {
            terminal.put_char(character);
        }
        let text: String = terminal.screen.cells.iter().map(|cell| cell.character).collect();
        assert_eq!(text, "cde ");
        assert_eq!(terminal.scrollback.len(), 1);
        assert_eq!(terminal.scrollback[0][0].character, 'a');
        assert_eq!(terminal.cursor.row, 1);
        assert_eq!(terminal.cursor.column, 1);
    }

    #[test]
    fn line_feed_preserves_column_when_scrolling() {
        let mut terminal = Terminal::new(3, 1);
        terminal.put_char('a');
        terminal.line_feed();
        assert_eq!(terminal.cursor.column, 1);
        assert_eq!(terminal.cursor.row, 0);
        assert!(terminal.screen.cells.iter().all(|cell| cell.character == ' '));
    }
}
