# Horizon Launcher PS4 — HorizonMC visual direction

Reference: https://horizonmc.app/launcher and its published launcher-window image.

## Visual structure to adapt

- 1280x720 landscape layout, dark navy/purple background with a subtle star field.
- Fixed left sidebar for instances/profiles, with a compact add action and selected-profile card.
- Top navigation row for Home, Worlds, Multiplayer, Packs, and Settings.
- Main content area with edition/profile chips, a large Horizon title, concise status text, a prominent Play action, version selector, and folder/import shortcut.
- Secondary tabs for Overview, Mods, Worlds, Multiplayer, and Packs.
- Lower content panels for screenshots and changelog/status.
- Purple accent for primary actions; restrained translucent panels and thin separators.

## PS4 adaptation

- Preserve SDL2 and the existing Orbis build path; do not introduce desktop-only UI dependencies.
- Render with cached primitives and a small number of static textures. Avoid per-frame allocations, expensive blur, and high-cost shader effects.
- Use short alpha/position transitions and a capped frame loop; keep DualShock 4 navigation first-class.
- Provide visible focus states and button hints for Cross/Confirm and Circle/Back.
- Make all actions reachable from controller navigation; mouse support remains secondary.

## Functional requirements

- Profiles: multiple saved local profiles; Microsoft sign-in only through a legitimate supported authentication flow and only for an account that owns Java Edition. Never store passwords or print tokens in logs.
- Local profile: a player-chosen local name for single-player and servers that explicitly allow offline-mode connections. Do not spoof identities or bypass online authentication.
- Import: allow selecting/scanning supported USB/data locations and importing user-provided game files; validate paths and required files before copying.
- Play: show explicit readiness checks. Do not present a decorative Play button as a working Minecraft launch until the Java runtime, JNI, SDL3/LWJGL graphics, audio, input, and game arguments are actually integrated and verified.

## Validation gate

A successful GitHub Actions build proves compilation and packaging only. The redesigned launcher must still be tested on a physical PS4 Slim with GoldHEN for rendering, controller focus, import behavior, memory use, and startup stability.
