//! Platform-independent launcher state and settings.
//! A PS4 renderer can map controller/keyboard events to these actions.

use std::{fs, io, path::{Path, PathBuf}};

const CONFIG_HEADER: &str = "HORIZON_CONFIG_V1";

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LauncherConfig {
    pub minecraft_dir: Option<PathBuf>,
}

impl Default for LauncherConfig {
    fn default() -> Self { Self { minecraft_dir: None } }
}

impl LauncherConfig {
    /// Persist the selected .minecraft directory in a small, versioned text file.
    pub fn save(&self, path: impl AsRef<Path>) -> io::Result<()> {
        let value = self.minecraft_dir.as_ref()
            .map(|p| p.to_string_lossy().into_owned())
            .unwrap_or_default();
        if value.contains('\\n') || value.contains('\\r') {
            return Err(io::Error::new(io::ErrorKind::InvalidInput, "path contains a line break"));
        }
        let temp = path.as_ref().with_extension("tmp");
        fs::write(&temp, format!("{CONFIG_HEADER}\\n{value}\\n"))?;
        fs::rename(temp, path)?;
        Ok(())
    }

    pub fn load(path: impl AsRef<Path>) -> io::Result<Self> {
        let text = fs::read_to_string(path)?;
        let mut lines = text.lines();
        if lines.next() != Some(CONFIG_HEADER) {
            return Err(io::Error::new(io::ErrorKind::InvalidData, "unsupported Horizon config"));
        }
        let value = lines.next().unwrap_or_default();
        Ok(Self {
            minecraft_dir: if value.is_empty() { None } else { Some(PathBuf::from(value)) },
        })
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Screen {
    Home,
    Import,
    Settings,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum UiAction {
    Up,
    Down,
    Confirm,
    Back,
    OpenImport,
    OpenSettings,
    Home,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LauncherState {
    pub screen: Screen,
    pub selected: usize,
}

impl Default for LauncherState {
    fn default() -> Self { Self { screen: Screen::Home, selected: 0 } }
}

impl LauncherState {
    /// Apply a logical action. The platform frontend supplies controller,
    /// keyboard, or mouse events; this module stays independent of Orbis.
    pub fn apply(&mut self, action: UiAction) {
        match action {
            UiAction::Home => { self.screen = Screen::Home; self.selected = 0; }
            UiAction::OpenImport => { self.screen = Screen::Import; self.selected = 0; }
            UiAction::OpenSettings => { self.screen = Screen::Settings; self.selected = 0; }
            UiAction::Back => { self.screen = Screen::Home; self.selected = 0; }
            UiAction::Up => { self.selected = self.selected.saturating_sub(1); }
            UiAction::Down => { self.selected = (self.selected + 1).min(self.item_count() - 1); }
            UiAction::Confirm => {}
        }
    }

    fn item_count(&self) -> usize {
        match self.screen {
            Screen::Home => 3,
            Screen::Import => 2,
            Screen::Settings => 2,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn settings_round_trip() {
        let dir = tempfile::tempdir().unwrap();
        let file = dir.path().join("horizon.conf");
        let config = LauncherConfig { minecraft_dir: Some(PathBuf::from("/mnt/usb/.minecraft")) };
        config.save(&file).unwrap();
        assert_eq!(LauncherConfig::load(&file).unwrap(), config);
    }

    #[test]
    fn empty_settings_round_trip() {
        let dir = tempfile::tempdir().unwrap();
        let file = dir.path().join("horizon.conf");
        let config = LauncherConfig::default();
        config.save(&file).unwrap();
        assert_eq!(LauncherConfig::load(&file).unwrap(), config);
    }

    #[test]
    fn menu_navigation_stays_in_bounds() {
        let mut state = LauncherState::default();
        state.apply(UiAction::Up);
        assert_eq!(state.selected, 0);
        state.apply(UiAction::Down);
        state.apply(UiAction::Down);
        state.apply(UiAction::Down);
        assert_eq!(state.selected, 2);
        state.apply(UiAction::OpenImport);
        assert_eq!(state.screen, Screen::Import);
        assert_eq!(state.selected, 0);
    }
}
