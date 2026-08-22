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
        self.cursor.column = 0;

        if self.cursor.row + 1 < self.screen.rows {
            self.cursor.row += 1;
        }
    }

    pub fn carriage_return(&mut self) {
        self.cursor.column = 0;
    }

    pub fn line_feed(&mut self) {
        if self.cursor.row + 1 < self.screen.rows {
            self.cursor.row += 1;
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