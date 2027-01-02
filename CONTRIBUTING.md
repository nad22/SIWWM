# Contributing

Thank you for your interest! Corrections to the documentation, photos of your own build, and reports about other hardware are as welcome as code.

**SIWWM or 240-MP?** The menus and most modules come from [240-MP](https://github.com/anthonycaccese/240-MP), and TV mode comes from [MiSTer TV Simulator](https://github.com/killer1500nw/MiSTer-TV-Simulator). A change that is useful there without the VCR hardware is best offered there first, so that everyone gets it. Report problems with SIWWM [here](https://github.com/nad22/SIWWM/issues/new/choose), not to those projects, unless they also happen in the original.

## Getting Started

1. Build SIWWM: see [Building](BUILDING.md).
2. Read the [Software Overview](docs/20-software-architecture.md) for the VCR parts and [Architecture](ARCHITECTURE.md) for modules and views.
3. Fork the repository, work on a branch, and open a pull request against `main`. For larger changes, open an [issue](https://github.com/nad22/SIWWM/issues) first to discuss the idea.

## Submitting code

### Principles to keep in mind

1. **Baseline on remote control as an input device**: All experiences should be built so they can be interacted with via up/down/left/right enter and esc/backspace.  More complex inputs should be avoided so that users can navigate via a simple usb remote.
2. **Lay out screens for 240p/480i on a CRT**: Design layouts and size elements to display well on a CRT TV.  Consider overscan when placing elements on screen.  If you leverage the `root.sh` and `root.sw` properties for sizing you'll get responsive display for LCD tvs out of the box.
3. **Keep modules self contained**:  If your module just relies on QML then you can simply add your module in a `/modules/[module name]` directory with a `manifest.json` and SIWWM will pick it up for display.  If your module requires a backend then you'll also need to register it in `/src/main.cpp`.  But other than that please keep all of your module source in a `/src/modules/[module name]` folder.  See [Anatomy of a Module](ARCHITECTURE.md#anatomy-of-a-module) for the full layout.
4. **Don't add tracking or analytics**: Do not include any mechanisms for tracking or reporting usage to an external source that you maintain.  A module should only ever write details to the local settings folder.  If a module relies on connecting to a 3rd party API (example: the Plex module) then it should only communicate with that API directly.
5. **Browse & Hand-off**: Think of SIWWM and its modules as a way to browse structured content (either on a filesystem or via an API response) and to hand-off to a purpose built tool for an action (like how it relies on MPV for video playback which is purpose built for that ask).  The approach is to leverage existing, purpose built applications that exist on a system and not bundle everything into SIWWM.

### Understanding the codebase

SIWWM is a **browsing shell** plus a set of **self-contained modules**. The shell (`AppCore`) discovers modules at startup, exposes settings, and routes actions; each module owns its own QML views and, optionally, a C++ backend. When the user plays something, the shell hands off to a purpose-built tool (mpv for video).

For the full reference — module anatomy, `manifest.json` setting types, `AppCore` / `registerModule`, backend patterns, and the QML view/navigation contract — see **[ARCHITECTURE.md](ARCHITECTURE.md)**.

### Adding a new module

A module is a folder under `modules/` with a `manifest.json` and QML views, plus an optional C++ backend. At a high level:

1. **Create `modules/[name]/`** with a `manifest.json` (identity + settings) and `assets/images/logo.svg`. See the [manifest.json reference](ARCHITECTURE.md#manifestjson-reference).
2. **Add QML views** under `modules/[name]/views/`, with `Root.qml` as the entry point (the module router) plus list/detail views. Follow the [QML view patterns](ARCHITECTURE.md#qml-view-patterns).
3. **(Optional) Add a C++ backend** under `src/modules/[name]/`, add the `.cpp` to `CMakeLists.txt`, and register it with one `registerModule(...)` call in `src/main.cpp`. See [AppCore → registerModule](ARCHITECTURE.md#registermodule--wiring-a-backend-in).

4. **(Optional) Contribute main-menu rows** by declaring `Q_INVOKABLE QVariantList get_menu_entries()` on the backend — `AppCore` probes for it and appends `{name, params}` rows to the main menu, with no changes to the app shell. See [Probed, not connected](ARCHITECTURE.md#probed-not-connected).

A pure-QML module needs **no C++ changes** — the shell discovers it from its manifest. `PlexBackend` is the most complete backend and the best one to study.

**If your module hands off the whole screen** to an external program, use `DisplayHandoff` (`src/util/DisplayHandoff.h`) — never re-implement the VT/DRM ioctls. `MpvController` and the scripts module's `ScriptLauncher` are both worked examples; see [Adding a different hand-off target](ARCHITECTURE.md#adding-a-different-hand-off-target) for the traps, all of which end in a black screen with no way back if you get them wrong.

### Changing an existing module

- **Don't break saved settings.** Users' choices live in `config.json` keyed by setting `key`. Keep existing keys stable (or migrate carefully) so an update doesn't reset someone's configuration.
- **Preserve the manifest contract.** If you add a setting, follow the existing [setting types](ARCHITECTURE.md#setting-types); if it needs dynamic options, wire up the `dynamicOptionsReady` / `apply_slot` pattern rather than inventing a new mechanism.
- **Follow the existing view and navigation patterns** in that module — the `navigateTo` / `goBack` contract and `navListState` position restoration. Don't introduce a different nav style.
- **Reuse shared `Components`** (e.g. `AppBar`) instead of re-implementing them.
- **Keep it self-contained** — module source stays under `modules/[name]` and `src/modules/[name]`.

### Use a Consistent Coding Style

- Please follow the same style as the source you are editing.
- If you are contributing new code, keep the style consistent with other similar works.
- Parameterize as much as possible, try to avoid hard coded values whenever you can.
- **C++**: backends are `QObject` subclasses — use `Q_INVOKABLE` for slots QML calls and `signals:` for callbacks to QML, and persist state as JSON in the data directory (see [C++ Backend Patterns](ARCHITECTURE.md#c-backend-patterns)).
- **QML**: views are `FocusScope`s that declare `navParams` and communicate via the `navigateTo` / `goBack` signals — never call router functions directly (see [QML View Patterns](ARCHITECTURE.md#qml-view-patterns)).

### Testing

Run the [tests](BUILDING.md#tests), then test by hand:

- **Build and run** on a Raspberry Pi or a desktop.
- **Navigate with a remote or keyboard only.** Every screen must be reachable, and you must be able to leave it.
- **Check the layout** on a CRT (mind the overscan) or in 4:3, and on HDMI.
- **Check that settings** survive a restart and that existing settings still load.
- **Hardware changes:** keep the servo safety monitor and the time limits working. Test LOAD and EJECT with your hand near the power switch.

Say in the pull request what you could not test.

### Licenses

The TV simulator is GPL-2.0 only and SIWWM is GPL-3.0. Do not copy code between `third_party/tv-simulator` and the rest of the project. Changes to the simulator go to [its fork](https://github.com/nad22/MiSTer-TV-Simulator/tree/siwwm) first.

### Note on AI Use

AI tools are welcome; large parts of this project were written with them. You are expected to understand the code you submit. Describe in the pull request which parts were generated and how you checked them.

### Best-practices checklist

Before opening a PR, please check your change against these:

- [ ] **Remote-only navigation** works end to end — up/down/left/right, enter, and esc/backspace. No mouse or complex input added.
- [ ] **Sized and positioned elements using the `root.sh` / `root.sw` properties**, did not hardcode pixel sizes, and kept CRT overscan in mind.
- [ ] **Avoided hardcoded values** where a parameter or existing variable would do.
- [ ] **Didn't add tracking or analytics.** The only network calls (if needed) are direct to the third-party API the module integrates with.
- [ ] **Only writes to the local data directory** (`config.json` and module state files) — nothing outside it.
- [ ] **Browse & hand-off** — heavy lifting (like playback) is handed to a purpose-built tool, not bundled in.

## License

By contributing, you agree your contributions are licensed under the GPL-3.0 (see [LICENSE](LICENSE)).
