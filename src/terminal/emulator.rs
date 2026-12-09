// Core terminal state.
// This module does not know about WGPU, PTYs, shells, or operating systems.

use super::{
    cursor::Cursor,
    screen::Screen,
};

pub struct Terminal {
    pub screen: Screen,
    pub cursor: Cursor,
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
        }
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
        self.screen.clear();
        self.cursor.home();
    }
}

#[cfg(test)]
mod tests {
    use super::Terminal;

    #[test]
    fn wrapping_at_bottom_scrolls_screen() {
        let mut terminal = Terminal::new(2, 2);
        for character in "abcde".chars() {
            terminal.put_char(character);
        }
        let text: String = terminal.screen.cells.iter().map(|cell| cell.character).collect();
        assert_eq!(text, "cde ");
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
