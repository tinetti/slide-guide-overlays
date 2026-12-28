Slide Guide Overlays
====================

A small overlay for iRacing that shows front and rear axle slip angles, for
understeer/oversteer analysis, on your monitor and (through OpenXR) in VR. It
can show other graphs, your teammates and a reference lap too.

Start it from the Start menu or the desktop shortcut. The Slide Guide window
opens. Your slip angle shows up while you're driving. To place it, click "Move &
resize" there, drag the panel to where you want it and click "Done moving".

THE WINDOW
  Shows whether iRacing is running and which teammate is driving, and has a
  switch to show your panels.
  - If a teammate you've heard from since you started the app has an older
    version of it than you, a line under "Panels" says who.
  - Panels: see PANELS below.
  - Move & resize: drag a stack to move it, drag its bottom-right corner to
    resize it. This works without iRacing too, with moving sample data. Click
    "Done moving" when you're finished.
  - Show in VR headset: turns your panels in VR on or off.
  - Show throttle and brake only from 2 to 98%: on to begin with. The Throttle
    and Brake graphs then have no line while the pedal is released or fully
    pressed. The Inputs graph always shows everything.
  - Seconds shown: how much time the graphs show, 40 to begin with. With fewer
    seconds they move faster. Drag the slider, or type a number from 1 to 120.
  - Your name for teammates: leave it empty to use your iRacing name.
  - Team key: see TEAM KEY below.
  Closing the window only hides it; the overlays keep running. Click the Slide
  Guide icon near the clock to open it again. To quit, use "Exit Slide Guide"
  in the window, or right-click the icon and choose Exit.
  The window needs Microsoft Edge WebView2, which is part of Windows 11 and
  most Windows 10 PCs. Without it you get a message with a download link; the
  overlays and hotkeys still work.
  Troubleshooting log: %TEMP%\slide-guide-overlays.log

NEW VERSIONS
  The bottom of the window shows which version you have. Each time the app
  starts, it looks on GitHub for a newer one. If there is one, that line and the
  menu of the icon near the clock say so. Nothing is installed by itself, and
  nothing about you or your PC is sent along.
  To install it, close iRacing and click Update next to that line. The app
  downloads the new version, checks it and exits, Windows asks for administrator
  rights, and the app starts again. Your settings, laps, team key and VR support
  stay as they are. If you say no, or something goes wrong, you keep the version
  you have and can click Update again.
  To switch this off, exit the app and set "check_updates" to false in the
  "General" part of config.json (see FILES).

PANELS
  A panel shows one graph for one driver: slip angle, inputs, throttle, brake,
  steering, speed, G-forces, lap delta or yaw rate. Panels directly above each
  other form a stack, which moves and resizes as one. You can have up to 4
  stacks of up to 5 panels each. To begin with there is one: your slip angle.
  - In the window: choose each panel's driver and graph. "Add above" and "Add
    below" put more in the same stack, and "New panel somewhere else" starts a
    new stack.
  - On a panel: click the three lines in its lower left corner. That panel's
    menu has the same choices, also "Move up", "Move down" and "Remove". What
    isn't possible is gray. The only panel you have can't be removed; to hide
    it, use the switch in the window or shift-ctrl-s.
  - You can choose yourself, everyone heard from since you started the app, the
    reference lap (see below) and "My relayed data": your own data as the team
    receives it, to check your connection.
  - Steering: left goes up. Lap delta compares with that driver's own best lap,
    and faster goes up.
  - Lined up: a teammate's panel shows what they did at the spot on track where
    you are now, the last time they passed it. Switch it off per panel to see
    what they are doing right now. If a panel can't be lined up, its label says
    "live" and why: you're on pit road or out of the car, they're on another
    track, or they need to update this app. "Not here yet" means they haven't
    been at this spot since you started the app.
  - Adding a panel above or below another one doesn't move or resize that panel.
    Near the top of the screen, a panel added above can end up off the screen:
    add below instead, or drag the stack down.
  - A teammate who isn't driving keeps a flat line and a dimmed label. A
    teammate on an older version doesn't send everything; the label says so.
  - A stack with a teammate in it also shows when you're not in the car, as long
    as iRacing is running.
  - Your panels are saved in config.json (see FILES) under "Layout". Panels from
    versions before this one aren't carried over: add them again.

REFERENCE LAP
  Choose "Reference lap" as the driver of a panel to compare with a whole lap,
  also when you drive alone. It shows what was done on that lap at the spot on
  track where you are now.
  - It is your best lap for this track and car. There is none until you finish a
    complete lap with a time from iRacing while the app runs, without the pits
    or a reset. A faster lap replaces it.
  - To use another lap, click the three lines on any panel and open "Reference
    lap": "Use my last lap", or a teammate's last lap. It is saved until you
    choose another one. "My best lap" goes back to your best.
  - A teammate's lap is offered after they finished one on this track. They need
    an up-to-date version of this app.

TEAM KEY
  With the team key you and your teammates see each other's data. Copy it and
  paste it next to "Team key" on the "Settings" tab of the Slide Guide window. It
  is saved at once, and the window doesn't show it again. You do this only once:
  new versions keep it. To replace it, paste another one.

HOTKEYS
  ctrl-shift-m       Move & resize mode (drag a stack; drag its bottom-right
                     corner to resize). While it's on, the arrow keys move the
                     selected stack in VR, ctrl-up/down move it away/closer,
                     shift-arrows resize it, shift-ctrl-up/down tilt it,
                     shift-ctrl-left/right turn it.
  ctrl-shift-n       In that mode: select the next stack for these keys. It has
                     a thick orange outline. A click on a stack selects it too.
  shift-ctrl-s       Show/hide your panels
  shift-ctrl-]  [    Scroll faster / slower: show less / more time
  ctrl-shift-w       Exit

VR
  The first install registers an OpenXR API layer, so your panels appear inside
  iRacing when it runs in OpenXR mode (works with SteamVR, Oculus/Meta, WMR and
  other OpenXR runtimes). Every stack has its own place there; see HOTKEYS for
  how to move them. Start Slide Guide Overlays before or after iRacing.
  To turn VR off, use "Show in VR headset" in the window.
  "VR support" in the window shows whether the layer is registered. Remove
  unregisters it and Install registers it again; both ask for administrator
  rights. Restart iRacing afterwards. New versions leave it as it is.
  If you run the installer while iRacing is running, iRacing uses the new layer
  the next time you start it.
  Troubleshooting log: %TEMP%\slide-guide-xr-layer.log

FILES
  Installed to C:\Program Files\Slide Guide Overlays. Settings are saved in
  %APPDATA%\SlideGuideOverlays\config.json (created when you enter the team key or first
  change a setting). Laps are saved in %LOCALAPPDATA%\SlideGuideOverlays\laps.
  Installing a newer version keeps both.

UNINSTALL
  Settings > Apps > Installed apps > Slide Guide Overlays > Uninstall.
  Close iRacing and exit Slide Guide (right-click its icon near the clock)
  first. Your settings and laps stay. To delete those too, delete the folders
  %APPDATA%\SlideGuideOverlays and %LOCALAPPDATA%\SlideGuideOverlays.
