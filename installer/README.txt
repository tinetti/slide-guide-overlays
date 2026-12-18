Slide Guide Overlays
====================

A small overlay for iRacing that shows front and rear axle slip angles, for
understeer/oversteer analysis, on your monitor and (through OpenXR) in VR.

Start it from the Start menu (or the desktop shortcut, if you chose one). It shows the overlay
while you're driving.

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
  To turn VR off, set "vr_enabled": false in config.json.
  Troubleshooting log: %TEMP%\slide-guide-xr-layer.log

FILES
  Installed to C:\Program Files\Slide Guide Overlays. Settings are saved in
  %APPDATA%\SlideGuideOverlays\config.json (created the first time you move
  the overlay). Installing a newer version keeps your settings.

UNINSTALL
  Settings > Apps > Installed apps > Slide Guide Overlays > Uninstall.
  Close iRacing first. You're asked whether to delete your settings too.
