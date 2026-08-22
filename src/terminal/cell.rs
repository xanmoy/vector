// A single terminal grid cell.

#[derive(Clone, Copy, Debug)]
pub struct Color {
    pub r: u8,
    pub g: u8,
    pub b: u8,
}

impl Color {
    pub const DEFAULT_FG: Self = Self {
        r: 230,
        g: 230,
        b: 230,
    };

    pub const DEFAULT_BG: Self = Self {
        r: 10,
        g: 10,
        b: 12,
    };
}

#[derive(Clone, Copy, Debug)]
pub struct Cell {
    pub character: char,

    pub foreground: Color,
    pub background: Color,

    pub bold: bool,
    pub italic: bool,
    pub underline: bool,

    pub inverse: bool,
}

impl Default for Cell {
    fn default() -> Self {
        Self {
            character: ' ',

            foreground: Color::DEFAULT_FG,
            background: Color::DEFAULT_BG,

            bold: false,
            italic: false,
            underline: false,

            inverse: false,
        }
    }
}