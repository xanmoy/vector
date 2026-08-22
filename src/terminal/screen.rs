// Terminal screen grid.

use super::cell::Cell;

pub struct Screen {
    pub columns: usize,
    pub rows: usize,

    pub cells: Vec<Cell>,
}

impl Screen {
    pub fn new(
        columns: usize,
        rows: usize,
    ) -> Self {
        Self {
            columns,
            rows,
            cells: vec![
                Cell::default();
                columns * rows
            ],
        }
    }

    pub fn get(
        &self,
        column: usize,
        row: usize,
    ) -> Option<&Cell> {
        if column >= self.columns
            || row >= self.rows
        {
            return None;
        }

        let index =
            row * self.columns + column;

        self.cells.get(index)
    }

    pub fn get_mut(
        &mut self,
        column: usize,
        row: usize,
    ) -> Option<&mut Cell> {
        if column >= self.columns
            || row >= self.rows
        {
            return None;
        }

        let index =
            row * self.columns + column;

        self.cells.get_mut(index)
    }

    pub fn clear(&mut self) {
        self.cells.fill(
            Cell::default()
        );
    }
}