## Changes

- Updated for D2RLoader 1.4.1 with PluginSDK 0.5.0 / Plugin ABI 5.
- Restored centered native text editing with matching caret placement and automatic font-height fitting across resolutions.
- Added a right-click color picker with 16 presets, RGB sliders, a preview, and compact Apply/Cancel buttons. Colors apply and save per Shared stash page.
- Escape saves and releases note focus; Escape in the picker cancels the draft.
- The picker blocks underlying item hover tooltips and restores ordinary hover behavior when closed.
- Existing notes, colors, placement settings and IHT exclusion choices remain compatible.

## Compatibility

Windows x64; D2RLoader 1.4.1; PluginSDK 0.5.0 / Plugin ABI 5. Validated with D2R 3.4.95032. Required native layouts are checked at startup; no explicit whole-game version gate is added.

## Install

With D2RLoader closed, copy `d2rl-shared-stash-page-text.dll` to `mods/<ModName>/d2rloader/plugins/`. First launch creates the plugin TOML if missing. Keep your existing TOML when upgrading. The ZIP has no default TOML to overwrite notes.
