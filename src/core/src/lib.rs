//! Horizon's platform-independent Minecraft data importer.
//! This crate deliberately does not launch Minecraft or claim PS4 compatibility.


pub mod launcher;
pub use launcher::{LauncherConfig, LauncherState, Screen, UiAction};
use std::{
    fs::{self, File},
    io::{self, copy},
    path::{Component, Path, PathBuf},
};
use zip::ZipArchive;

const REQUIRED_DIRS: &[&str] = &["assets", "libraries", "versions"];
const MAX_ENTRIES: usize = 250_000;
const MAX_UNPACKED_BYTES: u64 = 32 * 1024 * 1024 * 1024;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ArchiveReport {
    pub minecraft_root: String,
    pub entries: usize,
    pub uncompressed_bytes: u64,
    pub has_assets: bool,
    pub has_libraries: bool,
    pub has_versions: bool,
}

#[derive(Debug)]
pub enum ImportError {
    Io(io::Error),
    Zip(zip::result::ZipError),
    MissingMinecraftFolder,
    MissingRequiredDirectory(&'static str),
    TooManyEntries,
    ArchiveTooLarge,
    UnsafePath,
    UnsupportedEntry,
}

impl std::fmt::Display for ImportError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Io(e) => write!(f, "I/O error: {e}"),
            Self::Zip(e) => write!(f, "ZIP error: {e}"),
            Self::MissingMinecraftFolder => write!(f, "ZIP does not contain a .minecraft folder"),
            Self::MissingRequiredDirectory(d) => write!(f, "Missing .minecraft/{d}/"),
            Self::TooManyEntries => write!(f, "ZIP contains too many entries"),
            Self::ArchiveTooLarge => write!(f, "Uncompressed archive exceeds 32 GiB"),
            Self::UnsafePath => write!(f, "ZIP contains an unsafe path"),
            Self::UnsupportedEntry => write!(f, "ZIP contains an unsupported special file"),
        }
    }
}
impl std::error::Error for ImportError {}
impl From<io::Error> for ImportError { fn from(e: io::Error) -> Self { Self::Io(e) } }
impl From<zip::result::ZipError> for ImportError { fn from(e: zip::result::ZipError) -> Self { Self::Zip(e) } }

fn safe_relative_path(name: &str) -> Result<PathBuf, ImportError> {
    let path = Path::new(name);
    if path.is_absolute() || name.contains('\\') {
        return Err(ImportError::UnsafePath);
    }
    for component in path.components() {
        match component {
            Component::Normal(_) | Component::CurDir => {}
            _ => return Err(ImportError::UnsafePath),
        }
    }
    Ok(path.to_path_buf())
}

fn inspect_archive<R: io::Read + io::Seek>(archive: &mut ZipArchive<R>) -> Result<ArchiveReport, ImportError> {
    if archive.len() > MAX_ENTRIES { return Err(ImportError::TooManyEntries); }
    let mut root: Option<String> = None;
    let mut total = 0u64;
    let mut assets = false;
    let mut libraries = false;
    let mut versions = false;

    for i in 0..archive.len() {
        let file = archive.by_index(i)?;
        let name = file.name().to_owned();
        let path = safe_relative_path(&name)?;
        let mut parts = path.components();
        let first = match parts.next() {
            Some(Component::Normal(p)) => p.to_string_lossy().into_owned(),
            _ => return Err(ImportError::UnsafePath),
        };
        if first != ".minecraft" && first != "minecraftps4" { continue; }
        if let Some(existing) = &root {
            if existing != &first { return Err(ImportError::UnsafePath); }
        } else { root = Some(first); }

        if let Some(Component::Normal(dir)) = parts.next() {
            match dir.to_string_lossy().as_ref() {
                "assets" => assets = true,
                "libraries" => libraries = true,
                "versions" => versions = true,
                _ => {}
            }
        }
        // Reject Unix symlinks and other special files.
        if let Some(mode) = file.unix_mode() {
            let kind = mode & 0o170000;
            if kind != 0 && kind != 0o100000 && kind != 0o040000 {
                return Err(ImportError::UnsupportedEntry);
            }
        }
        total = total.checked_add(file.size()).ok_or(ImportError::ArchiveTooLarge)?;
        if total > MAX_UNPACKED_BYTES { return Err(ImportError::ArchiveTooLarge); }
    }

    if root.is_none() { return Err(ImportError::MissingMinecraftFolder); }
    if !assets { return Err(ImportError::MissingRequiredDirectory("assets")); }
    if !libraries { return Err(ImportError::MissingRequiredDirectory("libraries")); }
    if !versions { return Err(ImportError::MissingRequiredDirectory("versions")); }
    Ok(ArchiveReport {
        minecraft_root: root.clone().unwrap_or_else(|| ".minecraft".into()),
        entries: archive.len(),
        uncompressed_bytes: total,
        has_assets: assets,
        has_libraries: libraries,
        has_versions: versions,
    })
}

/// Inspect the ZIP and require the standard Minecraft data directories.
pub fn inspect_zip(path: impl AsRef<Path>) -> Result<ArchiveReport, ImportError> {
    let file = File::open(path)?;
    let mut archive = ZipArchive::new(file)?;
    inspect_archive(&mut archive)
}

/// Extract only the .minecraft tree below destination, rejecting traversal,
/// symlinks, oversized archives and ZIPs missing required Minecraft folders.
pub fn import_zip(zip_path: impl AsRef<Path>, destination: impl AsRef<Path>) -> Result<ArchiveReport, ImportError> {
    let file = File::open(zip_path)?;
    let mut archive = ZipArchive::new(file)?;
    let report = inspect_archive(&mut archive)?;
    let destination = destination.as_ref();
    fs::create_dir_all(destination)?;

    for i in 0..archive.len() {
        let mut entry = archive.by_index(i)?;
        let relative = safe_relative_path(entry.name())?;
        let root_name = match relative.components().next() {
            Some(Component::Normal(name)) => {
                let name = name.to_string_lossy();
                if name == ".minecraft" || name == "minecraftps4" {
                    name.into_owned()
                } else {
                    continue;
                }
            }
            _ => continue,
        };
        let inner = relative.strip_prefix(Path::new(&root_name))
            .map_err(|_| ImportError::UnsafePath)?;
        let output = destination.join(".minecraft").join(inner);
        if entry.is_dir() {
            fs::create_dir_all(&output)?;
            continue;
        }
        if let Some(parent) = output.parent() { fs::create_dir_all(parent)?; }
        let mut out = File::create(&output)?;
        copy(&mut entry, &mut out)?;
    }
    Ok(report)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;
    use zip::{write::SimpleFileOptions, ZipWriter};

    fn make_zip(path: &Path, entries: &[(&str, &[u8])]) {
        let file = File::create(path).unwrap();
        let mut zip = ZipWriter::new(file);
        for (name, data) in entries {
            zip.start_file(*name, SimpleFileOptions::default()).unwrap();
            zip.write_all(data).unwrap();
        }
        zip.finish().unwrap();
    }

    #[test]
    fn validates_and_extracts_minecraft_folder() {
        let temp = tempfile::tempdir().unwrap();
        let archive = temp.path().join("minecraft.zip");
        make_zip(&archive, &[
            (".minecraft/assets/indexes/test.json", b"{}"),
            (".minecraft/libraries/example.jar", b"library"),
            (".minecraft/versions/1.20/1.20.json", b"{}"),
        ]);
        let out = temp.path().join("usb-import");
        let report = import_zip(&archive, &out).unwrap();
        assert!(report.has_assets && report.has_libraries && report.has_versions);
        assert_eq!(fs::read(out.join(".minecraft/assets/indexes/test.json")).unwrap(), b"{}");
    }

    #[test]
    fn imports_minecraftps4_root_into_standard_directory() {
        let temp = tempfile::tempdir().unwrap();
        let archive = temp.path().join("minecraftps4.zip");
        make_zip(&archive, &[
            ("minecraftps4/assets/indexes/test.json", b"{}"),
            ("minecraftps4/libraries/example.jar", b"library"),
            ("minecraftps4/versions/1.20/1.20.json", b"{}"),
        ]);
        let out = temp.path().join("usb-import");
        let report = import_zip(&archive, &out).unwrap();
        assert_eq!(report.minecraft_root, "minecraftps4");
        assert_eq!(fs::read(out.join(".minecraft/assets/indexes/test.json")).unwrap(), b"{}");
    }

    #[test]
    fn rejects_zip_without_minecraft_root() {
        let temp = tempfile::tempdir().unwrap();
        let archive = temp.path().join("wrong.zip");
        make_zip(&archive, &[("other/file.txt", b"x")]);
        assert!(matches!(inspect_zip(&archive), Err(ImportError::MissingMinecraftFolder)));
    }

    #[test]
    fn rejects_path_traversal() {
        assert!(matches!(safe_relative_path(".minecraft/../../outside"), Err(ImportError::UnsafePath)));
        assert!(matches!(safe_relative_path("../outside"), Err(ImportError::UnsafePath)));
    }

    #[test]
    fn rejects_incomplete_minecraft_tree() {
        let temp = tempfile::tempdir().unwrap();
        let archive = temp.path().join("incomplete.zip");
        make_zip(&archive, &[(".minecraft/assets/a", b"x")]);
        assert!(matches!(inspect_zip(&archive), Err(ImportError::MissingRequiredDirectory("libraries"))));
    }
}
