Slide Guide Overlays
====================

A small overlay for iRacing that shows front and rear axle slip angles, for
understeer/oversteer analysis, on your monitor and (through OpenXR) in VR.

Start it from the Start menu (or the desktop shortcut, if you chose one). The Slide Guide window
opens, and your overlay shows up while you're driving.

THE WINDOW
  Shows whether iRacing is running and which teammate is driving, and has a
  switch for the overlay.
  - Graphs: see MORE GRAPHS below.
  - Move & resize: drag an overlay to move it, drag its bottom-right corner to
    resize it. This works without iRacing too, with moving sample data. Click
    "Done moving" when you're finished.
  - Show in VR headset: turns the overlay in VR on or off.
  - Scroll speed: how fast the graphs move. Drag the slider, or type a number
    from 0.1 to 8.
  - Your name for teammates: leave it empty to use your iRacing name.
  Closing the window only hides it; the overlays keep running. Click the Slide
  Guide icon near the clock to open it again. To quit, use "Exit Slide Guide"
  in the window, or right-click the icon and choose Exit.
  The window needs Microsoft Edge WebView2, which is part of Windows 11 and
  most Windows 10 PCs. Without it you get a message with a download link; the
  overlays and hotkeys still work.
  Troubleshooting log: %TEMP%\slide-guide-overlays.log

MORE GRAPHS
  There are four places around your own slip graph, two above and two below.
  Each is off, or shows one graph for one driver: slip angle, inputs, throttle,
  brake, steering, speed, G-forces, lap delta or yaw rate. Choose them under
  "Graphs" in the window, or on the overlay itself: click the three lines in
  the lower left corner of your own graph. Your choices are saved.
  - You can choose yourself, everyone heard from since you started the app, and
    "My relayed data": your own data as the team receives it, to check your
    connection.
  - Steering: left goes up. Lap delta compares with that driver's own best lap,
    and faster goes up.
  - Lined up: a teammate's row shows what they did at the spot on track where
    you are now, the last time they passed it. Switch it off per row to see what
    they are doing right now. If a row can't be lined up, its label says "live"
    and why: you're on pit road or out of the car, they're on another track, or
    they need to update this app. "Not here yet" means they haven't been at
    this spot since you started the app.
  - Your own graph keeps its place and size. If it's near the top of the
    screen, a row above it can end up off the screen: use the places below, or
    drag the overlay down.
  - A teammate who isn't driving keeps a flat line and a dimmed label. A
    teammate on an older version doesn't send everything; the label says so.
  - While a place shows a teammate, the overlay also shows when you're not in
    the car, as long as iRacing is running.
  - Teammates stacked in an older version are carried over once, up to four.

REFERENCE LAP
  Choose "Reference lap" as the driver of a place to compare with a whole lap,
  also when you drive alone. The row shows what was done on that lap at the spot
  on track where you are now.
  - It is your best lap for this track and car. There is none until you finish a
    complete lap with a time from iRacing while the app runs, without the pits
    or a reset. A faster lap replaces it.
  - To use another lap, click the three lines on the overlay and open "Reference
    lap": "Use my last lap", or a teammate's last lap. It is saved until you
    choose another one. "My best lap" goes back to your best.
  - A teammate's lap is offered after they finished one on this track. They need
    an up-to-date version of this app.

HOTKEYS
  ctrl-shift-m       Move & resize mode (drag the overlay; drag the bottom-right
                     corner to resize). While it's on, the arrow keys move the
                     VR panel, ctrl-up/down move it away/closer, shift-arrows
                     resize it, shift-ctrl-up/down tilt it, shift-ctrl-
                     left/right turn it.
  shift-ctrl-s       Show/hide the slip angle overlay
  shift-ctrl-]  [    Scroll speed up / down
  ctrl-shift-w       Exit

VR
  The installer registers an OpenXR API layer, so the overlay appears inside
  iRacing when it runs in OpenXR mode (works with SteamVR, Oculus/Meta, WMR and
  other OpenXR runtimes). Start Slide Guide Overlays before or after iRacing.
  To turn VR off, use "Show in VR headset" in the window.
  "VR support" in the window shows whether the layer is registered. Remove
  unregisters it and Install registers it again; both ask for administrator
  rights. Restart iRacing afterwards. Installing a newer version of Slide Guide
  Overlays also registers it again.
  Troubleshooting log: %TEMP%\slide-guide-xr-layer.log

FILES
  Installed to C:\Program Files\Slide Guide Overlays. Settings are saved in
  %APPDATA%\SlideGuideOverlays\config.json (created the first time you change
  a setting). Laps are saved in %LOCALAPPDATA%\SlideGuideOverlays\laps.
  Installing a newer version keeps both.

UNINSTALL
  Settings > Apps > Installed apps > Slide Guide Overlays > Uninstall.
  Close iRacing and exit Slide Guide (right-click its icon near the clock)
  first. You're asked whether to delete your settings and saved laps too.
