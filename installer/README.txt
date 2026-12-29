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
  button to hide or show your panels.
  - If a teammate you've heard from since you started the app has an older
    version of it than you, a line under "Panels" says who.
  - Panels: see PANELS below.
  - You can resize the window. It opens in the same size the next time.
  - Move & resize: drag a stack to move it, drag its bottom-right corner to
    resize it. This works without iRacing too, with moving sample data. Click
    "Done moving" when you're finished.
  - Show in VR headset: turns your panels in VR on or off.
  - Show throttle and brake only from 2 to 98%: on to begin with. The Throttle
    and Brake graphs then have no line while the pedal is released or fully
    pressed. The Inputs graph always shows everything.
  - Seconds shown: how much time the graphs show, 40 to begin with. With fewer
    seconds they move faster. Drag the slider, or type a number from 1 to 120.
  - Zoom on monitors, Zoom in VR: makes all your panels on this PC smaller or
    bigger together, from 25 to 200%. Your layouts stay as they are. The headset
    shows the picture from your desktop: if you only use VR, leave the zoom on
    monitors at 100%, or the panels get coarser.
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
  Click Update next to that line to look again at any time. It says so if you
  have the newest version. If there is a newer one, close iRacing first: Update
  then shows the version and asks whether to install it. If you say yes, the app
  downloads the new version, checks it and exits, Windows asks for administrator
  rights, and the app starts again. Your settings, laps, team key and VR support
  stay as they are. If you say no, or something goes wrong, you keep the version
  you have and can click Update again.
  To switch off the check at the start, exit the app and set "check_updates" to false in the
  "General" part of config.json (see FILES).

PANELS
  A panel shows one or more metrics. A metric is a graph for one driver: "Brake"
  is your own brake, "Brake (Austin)" is Austin's. The graphs are Slip Angle,
  Inputs, Throttle, Brake, Steering, Speed, G-Forces, Lap Delta and Yaw Rate.
  A panel has up to 5 metrics in the foreground and up to 5 in the background,
  where they are fainter. Panels directly above each other form a stack, which
  moves and resizes as one. You can have up to 4 stacks of up to 5 panels each.
  To begin with there is one panel: your slip angle.
  - In the window: choose whose metrics you want at the top, and drag one onto a
    panel, onto its top half for the foreground or its bottom half for the
    background. Drop it on "New panel above", "New panel below" or "New panel
    somewhere else" for a new panel. Drag a metric to another place to move it,
    or back to the top to remove it. Drag a panel by its curves to move it.
  - On a panel: click the three lines in its lower left corner. That panel's
    menu has the same choices. What isn't possible is gray. The only panel you
    have can't be removed; to hide it, use "Hide panels" in the window or
    shift-ctrl-s.
  - The same graph can't be in the foreground twice, not even for two drivers.
    Neither can Inputs together with Throttle, Brake or Steering. Dropped there
    in the window, such a metric goes to the background.
  - Teammates: there are two, for all panels at once. Choose who they are under
    "Teammate 1" and "Teammate 2" in the window, or in a panel's menu. You can
    choose everyone heard from since you started the app, and yourself with
    "(relay)" after your name: your own data as the team receives it, to check
    your connection.
  - Steering: left goes up. Lap delta compares with that driver's own best lap,
    and faster goes up.
  - A teammate's metrics show what they did at the spot on track where you are
    now, the last time they passed it. If that isn't possible, the panel's title
    says "live" and why: you're on pit road or out of the car, they're on
    another track, or they need to update this app. "Not here yet" means they
    haven't been at this spot since you started the app.
  - Adding a panel above or below another one doesn't move or resize that panel.
    Near the top of the screen, a panel added above can end up off the screen:
    add below instead, or drag the stack down.
  - A teammate who isn't driving keeps a flat line and a dimmed name. A teammate
    on an older version doesn't send everything; the title says so.
  - A stack with a teammate in it also shows when you're not in the car, as long
    as iRacing is running.
  - Your panels are saved in config.json (see FILES) under "Layout". Panels from
    earlier versions are kept, but only the first two teammates in them: panels
    for anyone else are removed.

LAYOUTS
  A layout is a set of panels with their places on screen and in VR, for example
  one for practice and one for the race. The buttons above the metrics on the
  "Panels" tab are your layouts: click one to switch. You start with "My
  layout", which has the panels you already had.
  - An orange dot means that you changed panels or moved a stack since you last
    saved the layout. "Save" keeps the changes, "Reset" goes back to what you
    saved last. Unsaved changes are still there after a restart.
  - If you switch with unsaved changes, the window asks whether to save or
    discard them.
  - The "..." button has New, Duplicate, Rename and Delete. You can have up to 20
    layouts.
  - It also has "Export to file", which writes the panels as you see them now to
    a file (.sglayout) that you can send to someone, and "Import file", which
    adds the layout in such a file to yours without opening it.
  - "Share with teammates", also there, sends the panels as you see them now to
    every teammate who is running the app. A line says who received it.
  - A layout that a teammate shares is offered on the "Panels" tab, with "Add"
    and "Dismiss". "Add" puts it with your layouts without opening it. Nothing
    changes on your screen by itself.
  - The two teammates and everything on the "Settings" tab are the same for all
    layouts.

REFERENCE LAP
  Add metrics from "Reference" to compare with a whole lap, also when you drive
  alone. They show what was done on that lap at the spot on track where you are
  now, for example your slip angle in the foreground and that lap's behind it.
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
  ctrl and + or -    In that mode: zoom all panels on your monitors. With
                     shift-ctrl: in VR. Also on the number pad. If + needs
                     shift on your keyboard, press ctrl and that key only.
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
