# slide-guide-overlays - lightweight overlays for iRacing <!-- omit in toc -->

This project provides a lightweight front/rear axle slip angle overlay for iRacing, for analyzing understeer and oversteer in real time.

This is a fork of the original [iRon project by L. E. Spalt](https://github.com/lespalt/iRon) with additional features and overlays. The project's code base aims to be small, easy to modify, and free of external dependencies.

## Attribution

This project is based on **iRon** by **L. E. Spalt** (https://github.com/lespalt/iRon).

The original iRon project provided the foundation overlay system, iRacing SDK integration, and core overlays. This fork extends the original work with additional features like slip angle analysis overlays.

# Contents <!-- omit in toc -->

- [Where to Download](#where-to-download)
- [Overlays](#overlays)
  - [*Slip Angle Front/Rear*](#slip-angle-frontrear)
- [Installing & Running](#installing--running)
- [Configuration](#configuration)
- [VR (OpenXR)](#vr-openxr)
- [Building from source](#building-from-source)
- [Dependencies](#dependencies)
- [Bug reports and feature requests](#bug-reports-and-feature-requests)
- [Donations](#donations)

---

## Where to Download

This is a modified version of iRon. For the original iRon releases, visit [https://github.com/lespalt/iRon/releases](https://github.com/lespalt/iRon/releases).

To use this fork, you'll need to build from source (see "Building from source" below).

## Overlays

### *Slip Angle Front/Rear*

Shows the front and rear axle slip angles separately, so you can see which end of the car is sliding more (understeer vs. oversteer). Toggle it with shift-ctrl-s. Make the graph scroll faster or slower with shift-ctrl-] and shift-ctrl-[. The car geometry (CG-to-axle distances, steering ratio) is configurable per car; see [SLIP_ANGLE_FRONT_REAR.md](SLIP_ANGLE_FRONT_REAR.md) for the math and tuning guide.

#### More graphs around it

There are four places around your own slip graph: two above it and two below. Each is off, or shows one graph for one driver. Click the three lines in the lower left corner of your own graph and choose a place, a driver and a graph, or make the same choices under "Graphs" in the Slide Guide window, which also works before you're on track. The choices are saved, and the rows move, resize and appear in VR together with your own graph. The menu itself can't be used inside the headset.

| Graph | Shows |
| --- | --- |
| Slip angle | The same graph as your own, with that driver's car geometry |
| Inputs | Throttle (green), brake (red, filled) and steering (white) in one graph |
| Throttle, Brake | 0 to 100% |
| Steering | 180 degrees each way; turning left goes up |
| Speed | 0 to 200 mph, or 0 to 320 km/h if iRacing is set to metric |
| G-forces | 3 G each way: sideways (orange) and forward (blue) |
| Lap delta | 2 seconds each way against that driver's **own** best lap; faster goes up |
| Yaw rate | 60 degrees per second each way |

- The drivers are you, every teammate heard from since you started the app, everyone in a place now, "My relayed data": your own data as the team receives it, to check your connection, and the reference lap (see below). Your own graphs ("Me") and the reference lap need no team sharing.
- **Lined up:** a teammate's row shows what they did at the spot on track where you are now, the last time they passed it, so both graphs show the same corner above each other. It is on to begin with. Switch it off per place, in the overlay's menu or the Slide Guide window, to see what they are doing right now. "My relayed data" is always live.
- When a row can't be lined up, its label says so. "(live)": you are on pit road or out of the car, or iRacing gives no position. "(live, other track)": the teammate is on another track or layout. "(live, needs the new version)": the teammate has to update this app. "(not here yet)", with a flat line: they haven't been at this spot since you started the app.
- Your own slip graph keeps its place and size; the overlay grows around it. If it is near the top of the screen, a row above it can end up partly or completely off the screen. The overlay doesn't move by itself: use the places below, or drag it down.
- A teammate who isn't driving keeps the row, with a dimmed label and a flat line. A teammate on an older version of this app only has slip angle, steering, speed and yaw rate; the label of the other graphs says so.
- While a place shows a teammate, the overlay stays up when you leave the car, as long as iRacing is running, so you can watch their stint.
- Teammates stacked in an earlier version are carried over once, as slip angle graphs. There are four places, so of a longer stack the rest is left out.

#### The reference lap

Choose "Reference lap" as the driver of a place to compare with a whole lap, also when you drive alone. Its row shows what was done on that lap at the spot on track where you are now, for any of the graphs, and you can use it in several places at once. The label says whose lap it is and its time.

- To begin with it is your best lap for this track, layout and car. The app records your laps while it runs, so there is none until you finish your first one: from the start line to the start line, without a reset, a tow or the pits, and with a time from iRacing. Going off track doesn't rule a lap out. A faster lap replaces it.
- To compare with another lap, click the three lines on the overlay and open "Reference lap" at the bottom of the menu. "Use my last lap" and "Use Pauly's last lap" save that lap, and it stays the reference until you save another one. "My best lap" deletes the saved lap and goes back to your best. Your best lap is kept all along.
- A teammate's lap is offered once they have driven a complete lap on this track while you were both running the app. They need an up-to-date version of this app.
- To use a lap from an iRacing telemetry file (`.ibt`), click "Import lap..." in the Slide Guide window and choose the file. The window lists the complete laps in it, and "Use" saves one as the reference lap for the file's track and car, in place of a lap saved earlier. iRacing doesn't have to be running, and files from other drivers work too. iRacing only records these files while telemetry logging is on (alt-L in the car), in `Documents\iRacing\telemetry`. The laps follow the same rules as the ones the app records: a lap on which the car rolled backwards, after a spin for example, isn't listed. The slip angles use your current axle and steering settings, because the file doesn't have them.
- Laps are kept in `%LOCALAPPDATA%\SlideGuideOverlays\laps`, at most two files per track and car. To use another folder, set `laps_folder` under `General` in config.json to its full path. Don't put it inside the settings folder: every lap would reload the settings.

---

## Installing & Running

The app does not require installation. Just copy `slide-guide-overlays.exe` and `WebView2Loader.dll` to the same folder of your choice. Make sure the folder is not write protected, as the application will attempt to save its configuration file in the working directory.

To use it, simply run the executable. It doesn't matter whether you do this before or after launching iRacing. The Slide Guide window opens. It says whether iRacing is running and which teammate is driving, and has a switch for the overlay, the choices for the graphs around your own, a "Move & resize" button, and settings for VR, scroll speed and the name your teammates see. Closing the window only hides it: the overlays keep running, and the Slide Guide icon near the clock opens it again. To quit, click "Exit Slide Guide" in the window, right-click the icon and choose Exit, or press ctrl-shift-w. Messages go to `%TEMP%\slide-guide-overlays.log`. Once you're in the car in iRacing, the overlays should show up, and you can configure things to your liking. We recommend running iRacing in borderless window mode. Overlays *might* work in other modes as well, but this hasn't been extensively tested.

---

## Configuration

To place and resize the overlays, click "Move & resize" in the Slide Guide window or press ctrl-shift-m. This will enter a mode in which you can move overlays around with the mouse and resize them by dragging their bottom-right corner. It also works without iRacing: overlays that have nothing to show draw moving sample data. Click "Done moving" or press ctrl-shift-m again to go back to normal mode.

The overlay can be switched on and off at runtime in the Slide Guide window or with shift-ctrl-s. All hotkeys are configurable.

The window also has "Show in VR headset", "VR support" (see [VR](#vr-openxr)), "Scroll speed" (for all graphs, like the scroll hotkeys; drag the slider or type a value from 0.1 to 8) and "Your name for teammates" (leave it empty to use your iRacing name).

Certain aspects of the overlays, such as colors, font types, sizes etc. can be customized. To do that, open the file **config.json** that the application created and experiment by editing the (hopefully mostly self-explanatory) parameters. You can do that while the app is running -- the changes will take effect immediately whenever the file is saved.

_Note that currently, the config file will be created only after the overlays have been "touched" for the first time, usually by dragging or resizing them._

---

## VR (OpenXR)

The slip angle overlay can also be shown inside the headset. This works through an OpenXR API layer (`slide-guide-xr-layer.dll`) that the OpenXR loader puts into iRacing, so it works with any OpenXR runtime: SteamVR, Oculus/Meta (Quest Link, Air Link, Rift), Windows Mixed Reality, Pimax, Varjo and others.

1. Build the solution. The exe, `slide-guide-xr-layer.dll`, `XR_APILAYER_slideguide_overlay.json` and the install scripts all end up in `x64\Release`.
2. Run `slide-guide-overlays.exe` and choose Install next to "VR support" in the Slide Guide window. Windows asks for administrator rights, and the layer is registered machine-wide. Remove undoes it. If you move the folder, choose Install again. If another copy is already registered, such as the installed one, choose Remove first and then Install. The buttons run `install-vr-layer.ps1` and `uninstall-vr-layer.ps1` in that folder, which you can also run yourself. The installer registers the layer too, on every install and update, also if you removed it before.
3. Start iRacing in **OpenXR** mode (iRacing's native Oculus and OpenVR modes are not supported). For Oculus/Meta headsets, set Meta Quest Link (Oculus) as the active OpenXR runtime, or use SteamVR's.
4. The overlay appears in VR whenever it's showing on the desktop.

The panel is fixed in the cockpit, relative to your recentered head position. To place it from inside the headset, press ctrl-shift-m to enter move & resize mode, then:

- **Arrow keys:** move it left, right, up and down
- **Ctrl-up / ctrl-down:** move it farther away or closer
- **Shift-right / shift-left:** make it wider or narrower
- **Shift-up / shift-down:** make it taller or shorter
- **Shift-ctrl-up / shift-ctrl-down:** tilt it so its face turns up (top away from you) or down

Each press moves or resizes it 1 cm, or tilts it 1° (`vr_move_step`, `vr_resize_step` and `vr_rotate_step` under `General`), and holding a key repeats. The arrow keys only belong to the overlay while this mode is on. Press ctrl-shift-m again to leave it, which saves the placement.

You can also edit the placement directly in `config.json` under `OverlaySlipAngleFrontRear` (changes apply live):

| Key | Default | Meaning |
|-----|---------|---------|
| `vr_enabled` | `true` | Mirror the overlay into VR ("Show in VR headset" in the window) |
| `vr_pos_x` / `vr_pos_y` / `vr_pos_z` | `0` / `-0.25` / `-0.6` | Position in meters: right / up / back (negative z is forward) |
| `vr_yaw` | `0` | Degrees; positive turns the panel to face right (for a panel on your left) |
| `vr_pitch` | `20` | Degrees; positive tilts the top away so a low panel faces up at you |
| `vr_width` | `0.3` | Panel width in meters |
| `vr_height` | `0` | Panel height in meters; `0` follows the window's aspect ratio. Set automatically the first time you resize in move & resize mode |

The panel's resolution is the desktop window's size, so a larger window gives a sharper panel. If nothing shows up, check `%TEMP%\slide-guide-xr-layer.log`, which the layer writes each time iRacing starts. The exe must run on the same GPU as iRacing. To disable the layer without uninstalling it, set the environment variable `DISABLE_XR_APILAYER_SLIDEGUIDE_OVERLAY=1`.

---

## Building from source

This app is built with Visual Studio 2022. The free version should suffice, though I haven't verified it. The project/solution files should work out of the box. Depending on your Visual Studio setup, you may need to install additional prerequisites (static libs) needed to build DirectX applications.

---

## Dependencies

There are no runtime dependencies other than standard Windows components like DirectX.  Those should already be present on most if not all systems that can run iRacing. The Slide Guide window uses the Microsoft Edge WebView2 runtime, which is part of Windows 11 and most Windows 10 PCs; without it, a message links to the download, and the overlays and hotkeys still work.

Build dependencies (most notably the iRacing SDK, picojson, the OpenXR SDK headers in `openxr/` and the WebView2 SDK header and loader in `webview2/`) are kept to a minimum and are included in the repository.

---

## Bug reports and feature requests

If you encounter a problem, please file a github issue and I'll do my best to address it. Pull requests with fixes are welcome too, of course.

If you'd like to see a specific feature added, feel free to file a github issue as well. If it's something small, I may actually get to it :-) No promises though, as unfortunately the time I can spend on this project is quite limited.

---

## Donations

If you like this project enough to wonder whether you can contribute financially: first of all, thank you! I'm not looking for donations, but **please consider giving to Ukraine-related charities instead**.
