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

## Startup animation, transitions, and DualShock 4 touchpad

- On cold launch, show a clean intro: fade in the wordmark "Horizon", hold briefly, then fade/slide it away into the home screen. Keep it short, skippable with Cross/Start, and never replay it when returning from a submenu.
- Animate screen changes with lightweight fades and small position/scale transitions. Animate focused buttons with a restrained highlight/scale/underline response on focus and activation. Use a short pressed state before triggering the action where safe.
- Implement a visible on-screen cursor driven by the DualShock 4 touchpad. Read touchpad contact and absolute touch coordinates from the PS4 pad input API (or the SDL2 joystick events only if they expose the required touch data on this Orbis build); map the touch surface to the 1280x720 UI coordinate space, clamp to bounds, and hide or dim the cursor after inactivity.
- A touchpad tap/click should activate the item under the cursor. Keep Cross as confirm and Circle as back. D-pad/analog navigation must remain fully usable, and keyboard/mouse support should not regress.
- Avoid pretending a standard SDL2 mouse event automatically represents the DS4 touchpad. Verify the actual Orbis/SDL input event path and button mapping on hardware before marking touchpad support complete.
- Keep animations frame-time based, not frame-count based; cap the UI frame rate and avoid allocations, expensive blur, and unnecessary full-screen redraw effects. The intro must not block startup or input.


## Implemented first UI pass (Horizon 1.16 branch)

- Added a short HORIZON splash animation with fade-in/fade-out and automatic transition to the home screen; controller, keyboard, or mouse input skips it.
- Added a lightweight selected-row motion accent and a visible on-screen pointer.
- Added native Orbis ScePad polling for DualShock 4 touch data. Touch coordinates are mapped using the controller-reported touch resolution to the 1280x720 UI; first contact activates the item under the pointer. The current SDL2 port does not expose SDL controller touchpad event types, so touch input uses ScePad directly.
- Kept existing D-pad/Cross/Circle and mouse controls.

## Hardware verification still required

The native ScePad path now initializes the active system user and polls OrbisPadData directly. Test ScePad module initialization, touch coordinate orientation/range, tap/click behavior, intro skip, and controller navigation on the target PS4; CI compilation cannot prove hardware input behavior. The first multi-pane HorizonMC-inspired layout is implemented in `src/ps4/main.cpp`: top navigation for Home, Worlds, Multiplayer, Packs and Settings; a persistent profile/instance sidebar; a main Play/Import dashboard; secondary home tabs; and captures/changelog panels. Keyboard, joystick hat, mouse and native ScePad touch navigation are wired to the UI. Up to four local profiles can be added, selected and persisted in `/data/horizon/profiles.txt` (generated names for now). Worlds reads folders from `saves`; Packs lists files from `mods` and `resourcepacks`. Server browsing/connection, actual world launch, mod loading, editable profile names and Microsoft sign-in remain pending integrations; no fake authentication is provided. The import flow and Java/JNI preflight remain connected to their existing code paths. The complete launcher is not yet feature-complete, and all UI/input behavior still needs a physical PS4 test.
