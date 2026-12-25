Slide Guide Overlays
====================

A small overlay for iRacing that shows front and rear axle slip angles, for
understeer/oversteer analysis, on your monitor and (through OpenXR) in VR.

Start it from the Start menu (or the desktop shortcut, if you chose one). The Slide Guide window
opens, and your overlay shows up while you're driving.

THE WINDOW
  Shows whether iRacing is running and which teammate is driving, and has a
  switch for the overlay.
  - Teammates: see STACKING TEAMMATES below.
  - Move & resize: drag an overlay to move it, drag its bottom-right corner to
    resize it. This works without iRacing too, with moving sample data. Click
    "Done moving" when you're finished.
  - Show in VR headset: turns the overlay in VR on or off.
  - Scroll speed: how fast the graphs move.
  - Your name for teammates: leave it empty to use your iRacing name.
  Closing the window only hides it; the overlays keep running. Click the Slide
  Guide icon near the clock to open it again. To quit, use "Exit Slide Guide"
  in the window, or right-click the icon and choose Exit.
  The window needs Microsoft Edge WebView2, which is part of Windows 11 and
  most Windows 10 PCs. Without it you get a message with a download link; the
  overlays and hotkeys still work.
  Troubleshooting log: %TEMP%\slide-guide-overlays.log

STACKING TEAMMATES
  Your teammates' graphs can be shown above or below your own. Choose Off,
  Above or Below for each teammate under "Teammates" in the window, or on the
  overlay itself: click the three lines in the lower left corner of your own
  graph. Your choices are saved.
  - The list has everyone heard from since you started the app, and everyone
    who is stacked now. "My relayed data" is your own graph as the team
    receives it, to check your connection.
  - Your own graph keeps its place and size. If it's near the top of the
    screen, a teammate above it can end up off the screen: choose Below, or
    drag the overlay down.
  - A teammate who isn't driving keeps a flat line and a dimmed name.
  - While someone is stacked, the overlay also shows when you're not in the
    car, as long as iRacing is running.
  - This replaces the separate Teammate overlay of older versions. If you used
    it, choose your teammates once; the old setting isn't carried over.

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
  Troubleshooting log: %TEMP%\slide-guide-xr-layer.log

FILES
  Installed to C:\Program Files\Slide Guide Overlays. Settings are saved in
  %APPDATA%\SlideGuideOverlays\config.json (created the first time you change
  a setting). Installing a newer version keeps your settings.

UNINSTALL
  Settings > Apps > Installed apps > Slide Guide Overlays > Uninstall.
  Close iRacing and exit Slide Guide (right-click its icon near the clock)
  first. You're asked whether to delete your settings too.
