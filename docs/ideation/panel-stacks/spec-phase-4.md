# Implementation Spec: Panel Stacks - Phase 4: All stacks in VR

**Contract**: ./contract.md
**Estimated Effort**: L

## Technical Approach

Give every stack its own **slot** in the shared memory and its own quad in the headset. The mapping keeps its name, version and 4096 bytes. It becomes 4 slots, each a complete `VrSharedHeader` at a fixed distance of 1024 bytes. Slot 0 sits where the header is today, so an older layer keeps showing it and a newer layer with an older exe finds slots 1 to 3 empty or stale. The 1024-byte distance leaves the header room to grow by appended fields without moving the other slots.

In the exe, `VrPublisher` gets a slot number and otherwise works as now. In the layer, everything in `SessionState` that belongs to one picture moves into a `SlotState`; `xrEndFrame` prepares each slot and appends a quad for each one that is showing.

This DLL runs on iRacing's render thread. The existing rules hold for all slots **together**: nothing waits for the exe, the keyed mutex is taken with timeout 0, an image that was not waited on is never released, and the DLL depends only on kernel32.

A Move & resize hotkey selects the stack that the arrow keys move.

## Decisions Considered and Rejected

_Carried from the contract; consult before making gap decisions._

- **All stacks appear in VR, each with its own position** — rejected: one chosen stack, or all stacks drawn on one flat panel. One flat panel can't give stacks their own depth or angle.
- **Extend the existing shared memory with one slot per stack, without changing its version** — rejected: a separate mapping per stack. Simpler to discover, and an older layer still shows the first stack.
- **A key selects the stack that the arrow keys move in VR** — rejected: selecting only by clicking, which is awkward while wearing a headset.
- **At most 4 stacks of 5 panels** — rejected: 8 stacks, or 2. Limits the time spent on iRacing's render thread.

## Feedback Strategy

**Inner-loop command**: `tests/sim-pc.sh unit`

**Playground**: unit tests for the slot rules; `smoke vrstacks` reads the real shared memory from PowerShell. The layer itself runs only inside iRacing with a headset, so its decisions belong in pure functions that the tests can call.

**Why this approach**: A mistake in the layer can crash or slow down iRacing, and no automated test can load it there.

## File Changes

### Modified Files

| File Path | Changes |
| --- | --- |
| `VrShared.h` | Slots and the pure slot rules |
| `VrPublisher.h` | Slot number |
| `VrPublisher.cpp` | Slot number, texture names, stats per slot |
| `xr_layer/layer.cpp` | `SlotState` per slot, several quads |
| `Overlay.h` | Which slot to publish to; selection hook |
| `Overlay.cpp` | Create the publisher with its slot; outline the selected stack |
| `OverlaySlipAngleFrontRear.h` | Every stack shows in VR; slot and selection |
| `main.cpp` | Slot assignment, select hotkey, nudge only the selected stack |
| `tests/telemetry_tests.cpp` | `suite vrslots: ok` |
| `tests/smoke.ps1` | New case `vrstacks` |
| `tests/sim-pc.sh` | New case in the list |
| `tests/sim-pc.ps1` | Same (`ValidateSet`) |
| `README.md` | Several stacks in VR and the select key |
| `installer/README.txt` | Same |
| `CLAUDE.md` | VR section and hotkeys |

## Implementation Details

### Protocol (`VrShared.h`)

```cpp
#define VR_SHARED_SLOTS       4
#define VR_SHARED_SLOT_STRIDE 1024      // never change: slot 0 is the header older layers read
static_assert( sizeof(VrSharedHeader) <= VR_SHARED_SLOT_STRIDE, "..." );
static_assert( VR_SHARED_SLOTS * VR_SHARED_SLOT_STRIDE <= VR_SHARED_MAPPING_SIZE, "..." );

// `base` = start of the mapping
inline VrSharedHeader* vrSlot( void* base, int slot );
inline bool vrSlotShowing( const VrSharedHeader& h, uint64_t nowMs );             // magic, version, visible, heartbeat <= 1 s old
inline int  vrQuadRoom( uint32_t appLayers, uint32_t maxLayers, int wanted );     // never more than there is room for, never negative
```

- Keep the file free of project headers. A heartbeat slightly newer than `nowMs` counts as fresh; don't let the unsigned subtraction wrap.
- Add `static_assert`s on the present field offsets (`heartbeatMs` 8, `texName` 32, `visible` 224, `heightM` 252, `latestTex` 448, `bufferedGen` 452) and size 456, so an accidental change fails the build.

**Feedback loop**: fresh, 1000 ms and 1001 ms old, and future heartbeats; `maxLayers` 16 with 0, 13, 16 and 17 app layers; `maxLayers` 0. Check: `tests/sim-pc.sh unit`

### Publisher

- `VrPublisher( int slot )`: map the whole 4096 bytes, keep a pointer to the start for unmapping, and work on `vrSlot()`. Clear only its own slot, and carry over that slot's `textureGen` if its magic is valid. The destructor hides only its own slot.
- Several publishers each open the same mapping by name; that is fine within one process.
- Texture names must contain the slot (`..._Tex_<pid>_<slot>_<gen>_<i>`): each slot counts generations separately.
- One stats line per slot is fine; include the slot number.

### Slot assignment

- A stack keeps its slot for the life of its overlay instance; `syncStacks()` gives a new instance the lowest free slot, so after a start the first stack has slot 0. With 4 slots and at most 4 stacks there is always one free, because instances are deleted before new ones are created.
- When the stack in slot 0 is removed, the others stay put. With an older layer nothing shows until a restart; accept that.
- With `vr_enabled` off, no publisher exists and no slot is visible.

### Layer

```cpp
struct SlotState { /* swapchain, images, swapWidth/Height, hasImage, acquiredIdx, imageReady, nextSwapchainAttemptMs,
                      openedGen, lastSeq, buffered, texWidth/Height, sharedTex[2], sharedMutex[2], loggedWaitError */ };
// SessionState keeps: session, device, context, space, maxLayers, swapFormat, failed, mapping, base pointer, slots[VR_SHARED_SLOTS]
```

1. `openMapping()` maps `VR_SHARED_MAPPING_SIZE` bytes and logs that this layer shows up to 4 stacks. John looks for that line, so make it clear (for example `multi-stack layer: up to 4 stacks`).
2. The functions for swapchain, textures and copying take a `SlotState&` and its header. An error in one slot (textures, swapchain, wait) only affects that slot; only "no usable format" stops all.
3. **Wait budget**: `xrWaitSwapchainImage` may use its 1 ms timeout once per frame over all slots. After one timeout in a frame, the other slots use timeout 0.
4. A slot that isn't showing appends no quad but keeps its swapchain, so that returning is cheap. Release the shared textures as today, when a new generation is opened or the session ends.
5. Collect the showing slots in slot order, cut to `vrQuadRoom()`, and build the quads in a fixed `XrCompositionLayerQuad quads[VR_SHARED_SLOTS]`. Never a growing vector: `layers` holds pointers to them. With none, call the runtime with the original `info`.
6. Stats keep `frames/s`, which John's 3% check uses, and the layer's own time. "quad shown" becomes the average number of quads per frame.

**Feedback loop**: only the pure rules can be tested here; build both configurations' DLL and check that it exports `xrNegotiateLoaderApiLayerInterface`. Check: `tests/sim-pc.sh build`

### Selecting a stack

- `General.vr_select_hotkey`, default `ctrl-shift-n`, registered only in Move & resize together with the nudge keys, and listed in the startup log. Each press selects the next stack in layout order. Pressing it doesn't save or reload the config.
- The selected stack id lives in `main.cpp`. It starts as the first stack; when that stack is removed, the first one is selected again; a newly added stack becomes selected.
- Pressing the mouse on a stack in Move & resize selects it too (`WM_ENTERSIZEMOVE` in `windowProc` calls a virtual `onSelect()`; it only records the id).
- The selected stack gets a thicker orange outline in Move & resize. It is drawn into the overlay, so it shows in the headset too. With one stack, draw no selection.
- Nudge keys call `nudgeVr()` on the selected stack only.

**Feedback loop**: three stacks, press the key 0 to 3 times, then nudge, and compare all slots. Check: `tests/sim-pc.sh smoke vrstacks`

### Smoke case `vrstacks`

Read `Local\SlideGuideOverlaysVR` with .NET `MemoryMappedFile` (the test runs in the same desktop session) and check:

- an empty layout has no visible slot (or no mapping);
- three stacks give three visible slots with different texture names, their own positions and fresh heartbeats;
- the select key plus an arrow key changes only the selected slot's position, saved once on leaving Move & resize;
- removing the middle stack hides only its slot, and the others keep their texture generation;
- removing the last panel leaves no visible slot; turning VR off hides all.

## Testing Requirements

### Unit Tests

| Test File | Coverage |
| --- | --- |
| `tests/telemetry_tests.cpp` | Slot addresses and offsets, showing rule, quad room, one stale slot among fresh ones |

### Manual Testing

- [ ] John: with iRacing closed, build and install the new package, start iRacing in OpenXR mode, find the multi-stack line in `%TEMP%\slide-guide-xr-layer.log`, and see and move 4 stacks separately
- [ ] John: same car, track and settings with 1 and then 4 stacks; frames/s in the stats lines drops by no more than 3%

## Error Handling

| Error Scenario | Handling Strategy |
| --- | --- |
| One slot's texture or swapchain fails | Log once, skip that slot; swapchains retry at most once a second |
| The runtime has too few layers left | Show the first slots that fit |
| Hotkey already in use | Log it, as for the nudge keys; clicking still selects |

## Failure Modes

| Component | Failure Mode | Trigger | Impact | Mitigation |
| --- | --- | --- | --- | --- |
| Layer | iRacing's frame rejected | More layers than the runtime allows | Black headset | `vrQuadRoom()` with tests |
| Layer | iRacing stalls | Several images not ready in one frame | Dropped frames | One 1 ms wait per frame in total |
| Layer | Dangling quad pointers | Growing a vector | Crash in iRacing | Fixed array |
| Protocol | Old picture shown | Older exe or a crash leaves slots 1 to 3 behind | Ghost panel | Heartbeat checked per slot |
| Protocol | Older layer still loaded | Package installed while iRacing ran | Only slot 0 shows | Log line; install with iRacing closed |
| Publisher | Texture name collision | Two slots with the same generation | Texture creation fails | Slot in the name |
| Selection | Arrow keys do nothing | Selected stack was removed | Confusing | Select the first stack again |

## Validation Commands

```bash
tests/sim-pc.sh build
tests/sim-pc.sh unit
for c in vrstacks vrlayer stacks move settings; do tests/sim-pc.sh smoke $c || break; done
tests/sim-pc.sh installer
```

## Rollout Considerations

- John's two headset checks come before merging.
- **Monitoring**: the stats lines in `%TEMP%\slide-guide-xr-layer.log`.
- **Rollback plan**: revert this phase's commit; phase 2's "first stack only" still works with both layer versions.
