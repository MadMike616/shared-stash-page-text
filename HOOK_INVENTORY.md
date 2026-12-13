# Hook Inventory — Shared Stash Page Text

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Shared Stash Page Text |
| Plugin ID | shared-stash-page-text |
| Release version | 1.2.1 |
| Inventory updated | 2026-12-13 |
| Source revision | v1.2.1 release source |
| D2R build(s) audited | 3.4.95032 / D2RLoader 1.4.1; in-game behavior confirmed |
| D2RLoader SDK / Plugin ABI | SDK 0.5.0 at 8d6bf3633554800f0f870d9ae84fc1935ce223a3 / ABI 5 |
| Audit status | Complete |

## Scope and method

Inspected all compiled source: src/plugin.cpp, src/notes_input.inc, src/notes_native_padding.inc, src/notes_line_height.inc, src/notes_character_bridge.inc, src/notes_custom_color.inc, src/notes_color_picker.inc and src/plugin.rc, plus CMake/config metadata. Complete interception-site audit. Only intended startup/error logging remains; no temporary native diagnostic detours or verbose state dumps are compiled. Ordinary SDK callbacks are not counted as hooks.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes |
|---|---|---|---|---|---|---|---|
| H-01 | Win32 input-message | WH_GETMESSAGE on the host window thread | N/A | Observe note clicks/right-clicks, picker swatches/sliders and Escape; translate armed note character keys once; queue UTF-16 characters or paste for native UI insertion | Current-process visible Unicode host window; exact HWND/foreground; HC_ACTION with PM_REMOVE; note hit bounds, native focus and armed page/handle generation | src/notes_character_bridge.inc: NoteBridgeMessageHook / HandleNoteBridgeMessage | Calls CallNextHookEx. No global keyboard hook, WNDPROC replacement, hidden EDIT, native detour or custom caret. |

## Known collision overlaps

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| Quest Reward Reset | Host thread WH_GETMESSAGE chain | Shared Windows message channel | quest-reward-reset-plugin/src/plugin.cpp installs WH_GETMESSAGE and calls CallNextHookEx; notes consumes only its note/picker-scoped input. |
| Pyre Stash Search | Keyboard input path | Possible shared input channel, different hook target | pyre-stashsearch/src/plugin.cpp uses WH_KEYBOARD_LL and forwards only when its own search editor is active. Notes disarms on outside clicks. |

These are source-supported channel overlaps, not a compatibility guarantee. Unavailable third-party sources remain unknown.

## Audit notes

Three native stash helpers are read-only calls, not hook sites: FindStockPanel RVA 0x846190, GetBankTab RVA 0x23AF50 and GetPreviousSeason RVA 0x23B910. Their checks plus visibility/page witnesses at 0x23A62B, 0x23AEF9 and 0x23AE48 are unchanged.

Thirteen additional expected-byte witnesses validate owned native input access: PanelManager load 0x8461A3 (global 0x3440170); child-array/count 0x854767; parent 0x854780; input vtable reference 0x886CA8 (vtable 0x1D77A60); margin initialization 0x886F2C; margin resolution reset 0x88B0F1; text measurement 0x903CD0; ancestor scale/parent 0x1E6759; font selection 0x903050; insertion font field 0x887B4E; native insertion 0x887B30; selection byte-range writes 0x88820C; and enabled-color cache selection/copy 0x88EA31. Ordinary native functions are called, never replaced. Validate names, unique direct-child ownership, native type, bounds, known margins, byte length and selection ranges at use; faults fail closed.

Only owned input padding fields 0x73C, 0x75C and 0x770 (16 bytes each), plus custom input current/cache RGBA fields 0x660 and 0x70C (16 bytes each), are written directly. Color writes require exact panel/child ownership, native input vtable and validated 0–255 channel values. The root/background/input rectangles, text and event bindings use SDK UI-thread services. Native insertion runs only from UI callbacks after rechecking native focus, bound page/handle and queued generation. The Windows hook queues text without touching native UI. Queued characters are drained before native UI messages change focus; stale owners/pages are rejected. No note contents are logged.

TranslateMessage handles normal keyboard layout/dead-key translation. Handled character keys are changed to WM_NULL to avoid a second host translation. Backspace, arrows, Home/End and native selection shortcuts pass through. Unicode character messages and explicit Ctrl+V paste feed the native editor with UTF-8 byte-boundary limits. Outside clicks, system/function/console shortcuts and focus loss release capture; another note click is required to arm it. Hook cleanup stops capture, removes the Windows hook and waits for active callbacks.

Native line measurement uses the actual style/ancestor scale and temporarily selects/restores the same font used by native insertion. SDK rectangle updates preserve the configured center and click bounds while reserving enough integer pixel height. Measure on open/rebind/viewport change, not unchanged frames. Existing notes/configuration, IHT metadata and stored geometry are preserved.

164 headless checks cover the missing-character bridge path, translation once, native insertion notifications, middle caret/selection replacement, Unicode pairs and byte limits, paste, focus/page rejection, shortcut release, queued edits before focus changes, scale rounding, viewport changes and existing save/input lifecycle. Additional checks cover right-click from a defocused note, presets, RGB sliders, Apply/Cancel, custom color writes, page/stash cancellation, stale commands, persistence retry, IHT choice preservation and Escape behavior. User confirmed the final notes plugin works correctly, including the picker and its hover isolation. The 164 headless checks also cover clipboard and persistence paths. No temporary diagnostic hooks/logging are present.

The picker uses its own SDK panel/resources. SDK screen rectangles drive both its overlay gradient rendering and click/drag hitboxes. Passive decoration is disabled after native open; only Apply/Cancel retain native button input. No additional native or Windows hook sites are added.

1.2.1 keeps all hook sites and nineteen native access contracts unchanged. The picker root is now the native Modal subclass of Panel, with drawTint disabled and the native modal priority retained. Native modal lifetime provides hover/focus isolation; no tooltip hook, foreign widget mutation, or mouse-coordinate spoofing is used. Button rect scale applies to both artwork and SDK-reported hit bounds. Captured 1.4.1 Modal RTTI registers Panel as its base; drawTint is checked by Modal::Draw. Native modal hover behavior was confirmed in-game.
