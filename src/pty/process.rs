use anyhow::{Context, Result};
use portable_pty::{
    native_pty_system,
    CommandBuilder,
    MasterPty,
    PtySize,
};

use std::io::{Read, Write};
use std::sync::mpsc::{self, Receiver, Sender};
use std::thread;

pub struct Pty {
    master: Box<dyn MasterPty + Send>,
    writer: Box<dyn Write + Send>,
}

impl Pty {
    pub fn spawn() -> Result<(Self, Receiver<Vec<u8>>)> {
        let pty_system = native_pty_system();

        let pair = pty_system
            .openpty(PtySize {
                rows: 40,
                cols: 120,
                pixel_width: 0,
                pixel_height: 0,
            })
            .context("failed to create PTY")?;

        let shell = std::env::var("SHELL")
            .unwrap_or_else(|_| "/bin/sh".to_string());

        println!("Starting shell: {shell}");

        let command = CommandBuilder::new(shell);

        pair.slave
            .spawn_command(command)
            .context("failed to spawn shell")?;

        let reader = pair
            .master
            .try_clone_reader()
            .context("failed to clone PTY reader")?;

        let writer = pair
            .master
            .take_writer()
            .context("failed to get PTY writer")?;

        let (tx, rx): (Sender<Vec<u8>>, Receiver<Vec<u8>>) = mpsc::channel();

        thread::spawn(move || {
            Self::read_loop(reader, tx);
        });

        let pty = Self {
            master: pair.master,
            writer,
        };

        Ok((pty, rx))
    }

    fn read_loop(mut reader: Box<dyn Read + Send>, tx: Sender<Vec<u8>>) {
        let mut buffer = [0u8; 8192];

        loop {
            match reader.read(&mut buffer) {
                Ok(0) => break,

                Ok(n) => {
                    if tx.send(buffer[..n].to_vec()).is_err() {
                        break;
                    }
                }

                Err(error) => {
                    eprintln!("PTY read error: {error}");
                    break;
                }
            }
        }
    }

    pub fn write(&mut self, data: &[u8]) -> Result<()> {
        self.writer.write_all(data)?;
        self.writer.flush()?;
        Ok(())
    }

    pub fn resize(&self, rows: u16, cols: u16) -> Result<()> {
        self.master.resize(PtySize {
            rows,
            cols,
            pixel_width: 0,
            pixel_height: 0,
        })?;

        Ok(())
    }
}