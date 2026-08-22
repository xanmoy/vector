// Terminal cursor state.

#[derive(Debug, Clone, Copy)]
pub enum CursorStyle {
    Block,
    Underline,
    Bar,
}

pub struct Cursor {
    pub column: usize,
    pub row: usize,

    pub visible: bool,

    pub style: CursorStyle,
}

impl Cursor {
    pub fn new() -> Self {
        Self {
            column: 0,
            row: 0,
            visible: true,
            style: CursorStyle::Block,
        }
    }

    pub fn home(&mut self) {
        self.column = 0;
        self.row = 0;
    }
}

impl Default for Cursor {
    fn default() -> Self {
        Self::new()
    }
}