# Shared Stash Page Text

Version **1.2.1** for **D2RLoader 1.4.1**, built with **PluginSDK 0.5.0 / Plugin ABI 5**.

Download the DLL or installation ZIP from the [latest release](https://github.com/MadMike616/shared-stash-page-text/releases/latest).

Shared Stash Page Text displays an editable, colored note above the Shared stash page indicator. It supports up to 1,000 pages and hides the note on other stash tabs.

## Update 1.2.1

The picker uses compact, uniformly scaled Apply/Cancel buttons. Its native modal presentation blocks underlying item hover tooltips while open, and returns ordinary hover behavior when closed.

Right-click a note to open a compact color picker with 16 presets, RGB sliders and a color preview. Apply saves the chosen color to the current page; Cancel, Escape or an outside click discards the draft. Changing pages or closing the Shared stash also cancels the picker. Custom colors apply immediately and remain in the page TOML.

Press **Enter** or **Escape** while editing to save and release note focus. Escape in the picker cancels the picker instead.

Text, caret, selection and hit testing use the native game input. A scoped Windows message bridge supplies missing character input only after clicking this note. Clicking elsewhere or using a system/console shortcut releases capture. The measured native font fits the field at the current UI scale, keeping its configured center. One DLL supports different resolutions without per-resolution configuration or compilation.

Existing note text, colors, geometry and IHT choices retain their format. Only one note field is visible and enabled at a time. Failed saves remain pending and retry. Native typing, the color picker, compact buttons, Escape behavior and hover isolation were confirmed working in game. Automated validation passes 164 checks.

## Install

Download the DLL and `SHA256SUMS.txt` from the same release, verify the checksum, and copy `d2rl-shared-stash-page-text.dll` to the mod's `d2rloader/plugins/` folder with D2RLoader closed. First launch creates `d2rloader/config/shared-stash-page-text.toml`. Keep an existing TOML when updating to preserve all notes, colors and placement settings. The installation ZIP contains no default TOML to overwrite them.

## Using notes

Click the note and type. Press **Enter**, **Escape**, or click outside the field to save and release focus. Right-click for the color picker. Each page has its own note and color in `d2rloader/config/shared-stash-page-text.toml`. The editor saves its current page before switching pages. Notes persist across game sessions.

Page tracking reads the game's selected Shared page, including arrow, mouse-wheel, controller and page-jump input. The note hides when the stash closes, a different tab is selected, or the page exceeds the configured count.

## Configuration

Set `page_count` to the Shared stash page count in your mod, from 1 to 1,000. Pages can be left blank between notes.

```toml
[pages.1]
text = "Perfect gems"
color = "#79D7FF"

[pages.2]
text = "Runes"
color = "#FFD27F"
```

Colors use `#RRGGBB`. Note edits save through the loader's TOML API. The plugin manages `current_page` and `shared_tab_selected`; do not edit those values. When lowering `page_count`, back up notes above the new limit because only configured pages are written on save.

| Setting | Description |
|---|---|
| `window_x`, `window_y` | Offsets from the screen anchor in virtual UI coordinates. |
| `window_width`, `window_height` | Note field dimensions. |
| `anchor_x`, `anchor_y` | Normalized screen anchor positions from 0 to 1. |
| `font_size` | Text size in virtual UI coordinates; default 23, valid 8–96. |
| `font` | Native game font by default; Formal and BlizzardGlobal aliases are supported. Legacy Exocet names retain the default game font. |

Text, caret, selection and the click area belong to the same native input widget. Restart D2RLoader after changing placement or text-size settings.

## I Hate TOMLs exclusions

Embedded defaults include `[iht]` with `exclude = false`. To exclude this plugin from IHT, set it to `true` and restart D2RLoader. Existing true/false choices are preserved when notes or colors save. Exclusion hides the IHT entry and prevents IHT from copying or restoring this TOML; the notes plugin continues to work normally. Keep a separate backup of your notes. When editing files manually, update the corresponding saved IHT copy too.

## Compatibility

Requires Windows x64, D2RLoader 1.4.1 with ABI 5 and the SDK native-input/widget, overlay-frame, panel, resource, shared-event and lifecycle services. Native stash readers, input-padding correction, custom color updates and font measurement validate their expected instructions and field layouts before loading. Unknown layouts fail closed. See [HOOK_INVENTORY.md](HOOK_INVENTORY.md) for native stash-reader validation limits.

## Build

Use CMake 3.29+, Visual Studio 2022 or newer and the Windows SDK:

```powershell
cmake -S . -B ../build-shared-notes -A x64
cmake --build ../build-shared-notes --config Release --target shared_stash_page_text
```

CMake pins SDK 0.5.0 at `8d6bf3633554800f0f870d9ae84fc1935ce223a3` and generates the embedded-default header before compilation. The DLL is `../build-shared-notes/Release/d2rl-shared-stash-page-text.dll`. Release uses the static MSVC runtime (`/MT`). If duplicate `PATH`/`Path` environment keys break the Visual Studio generator, use the x64 Developer Command Prompt and the NMake generator with `-DCMAKE_BUILD_TYPE=Release` instead. Keep generated files outside the source tree.

The `tests/` directory contains the 164-check headless suite. Compile `tests/notes-tests.cpp` in an x64 Developer Command Prompt using C++20, `/O2 /MT /utf-8`, the pinned SDK include directory and the CMake-generated `generated/` include directory. Link `user32.lib` and `gdi32.lib`; run the resulting executable without arguments. These tests use mock services and never launch the game.

## Acknowledgements and license

Thanks to PyreFly for the StashSearch reference and insight into native text input and tooltip layering. Available under the [MIT License](LICENSE).

If you redistribute this plugin or a modified version, credit to **MadMike** in your README or release description is appreciated. This credit is optional under the MIT License and is not an additional license condition. MIT's copyright and license notice requirements still apply.

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for release history.
