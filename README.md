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

For this fork, download `SlideGuideOverlays.msi` from the [latest release](https://github.com/tinetti/slide-guide-overlays/releases/latest) and run it. Windows warns about an unknown publisher the first time, because the app isn't signed with a paid certificate: click "More info", then "Run anyway". To see your teammates' data, paste the team key on the "Settings" tab of the Slide Guide window.

If you have version 2026.12.27 or older, install this one by hand the same way: those can't update to it by themselves. Your settings, laps and team key are kept.

You can run the installer while iRacing is running. iRacing then keeps the VR layer it has loaded and uses the new one the next time you start it.

After that, the app looks for a newer release each time it starts. When there is one, the "Settings" tab of the Slide Guide window has an orange dot. The Update button there looks again each time you click it. It says so if you have the newest version; otherwise it shows the new version and asks before it installs it. Close iRacing before you update.

You can also build it yourself (see "Building from source" below).

## Overlays

### *Slip Angle Front/Rear*

Shows the front and rear axle slip angles separately, so you can see which end of the car is sliding more (understeer vs. oversteer). Other graphs, your teammates' data and a reference lap can be shown beside or behind it. Show or hide everything with shift-ctrl-s. Make the graph scroll faster or slower with shift-ctrl-] and shift-ctrl-[. The car geometry (CG-to-axle distances, steering ratio) is configurable per car; see [SLIP_ANGLE_FRONT_REAR.md](SLIP_ANGLE_FRONT_REAR.md) for the math and tuning guide.

#### Panels and stacks

A panel shows one or more metrics. A metric is a graph for one driver: "Brake" is your own brake, "Brake (Austin)" is Austin's. Up to 5 metrics are in the foreground and up to 5 in the background, where they are fainter. An older version of the app shows only the first 3 and 2 of a layout that you export. Panels directly above each other form a stack, which moves and resizes as one. You can have up to 4 stacks of up to 5 panels each, anywhere on the screen. The corner list, both sides of the corner marker, Reference Side and corner time are live widgets: they go between the panels of a stack, or float in a place of their own.

1. To begin with there is one panel: your own slip angle. Click "Move & resize" in the Slide Guide window, drag the panel to where you want it, drag its bottom-right corner to resize it, and click "Done moving".
2. On the "Panels" tab the window draws your stacks as they look on the screen, with sample curves instead of live ones. Above them are the metrics. Choose whose they are ("Me", "Reference", "Teammate 1" or "Teammate 2"), and drag one onto a panel: onto its top half for the foreground, or its bottom half for the background.
3. Drag a metric to the other half of its panel or to another panel to move it. To remove it, drag it back to the metrics at the top or click its ×. A panel without curves is gone, together with its strips.
4. For a new panel in the same stack, drop a metric on "New panel above" or "New panel below", or click them for one with your slip angle. "New panel somewhere else" works the same way, starts a new stack and turns "Move & resize" on.
5. Gear and Corner Delta are strips above or below a panel. Drop them on "Drop above the graph" or "Drop below the graph", which show while you drag one. The newest one goes to the outside.
6. "Live widgets" has the corner list, both sides of the corner marker, Reference Side and corner time (see below). Drag one between two panels, or onto "Floating" to give it a place of its own. Each can be in a layout once, so dragging it again moves it. In a stack it keeps its size, in the middle, and makes the stack higher. While it floats, you can resize it in "Move & resize". It is part of the layout: each layout has its own.
7. Drag a panel by its curves to change the order, to put it in another stack, or onto "New panel somewhere else" to give it a stack of its own. The arrows move a panel within its stack. Escape cancels any drag.

The same graph can't be in the foreground twice, not even for two drivers, because it has the same color. Neither can Inputs together with Throttle, Brake or Steering. If you drop such a metric in the foreground, it goes to the background, and the window says so. Every panel needs a curve in the foreground: when the last one there leaves, the first one from the background moves up.

While a panel is on screen you can do the same with the mouse, without the window: click the three lines in its lower left corner. The menu that opens is for that panel. At the top are its metrics, each with "Move to background" or "Move to foreground" and "Remove". Strips have "Move above the graph" or "Move below the graph". Below them are "Add to foreground" and "Add to background", "Above the graph" and "Below the graph" for strips, who the two teammates are, "Add above" and "Add below", "Move up" and "Move down", "New panel somewhere else", "Live widgets" (where each of them is, or "Off"), the reference lap (see below) and "Remove", which removes the whole panel. What isn't possible is gray, for example a graph that is already in the foreground, a sixth panel in a stack, or removing the only panel you have. To hide that one too, click "Hide panels" in the window or press shift-ctrl-s. The menu can't be used inside the headset.

The Slide Guide window can be resized, and opens in the same size the next time.

| Graph | Shows |
| --- | --- |
| Slip Angle | Front (orange) and rear (blue) slip angles, with that driver's car geometry. The area between them has the color of the one that is larger. In the background there is only that area, without lines |
| Inputs | Throttle (green), brake (red, filled) and steering (white) in one graph |
| Throttle, Brake | 0 to 100%. To begin with there is only a line from 2 to 98%, so not while the pedal is released or fully pressed |
| Steering | 180 degrees each way; turning left goes up |
| Speed | 0 to 200 mph, or 0 to 320 km/h if iRacing is set to metric |
| G-Forces | 3 G each way: sideways (purple) and forward (pink) |
| Lap Delta | 2 seconds each way against that driver's **own** best lap; faster goes up |
| Yaw Rate | 60 degrees per second each way |
| Gear | A strip above or below the panel, in blue: brighter for lower gears, with the gear's number where it fits. Neutral and reverse are gray, but the neutral of a normal shift isn't shown. The current gear is a large number in a box beside the panel |
| Corner Delta | A strip above or below the panel, only for you: a section for each corner with its number and how much longer it took you than the reference lap, in seconds. Green is faster, red slower and gray within 0.05 seconds; the color is full from 0.3 seconds. The corner you are in changes until the next one begins, so the straight after it counts too. Dark gray: no time, for example after an Active Reset into the corner |

- **Gray lines:** every panel has the same three, at 10, 50 and 90% of the graph's height. The middle one is the brightest. Speed, for example, is 100 mph there, and steering is straight.
- **Strips** make the window higher, by their own height. The curves keep their place and their size, and the strips line up with them. A panel can have up to 5 on each side. Layouts from older versions, which had them inside the panel, are changed by themselves: the corner delta goes above the panel and gears go below it. A panel with only a gear or a corner delta gives it to the panel above it, or to the one below if it is the first. Reference Side, which was in the panel too, becomes a live widget above it, as high as it was.
- **Several gears at one panel:** the first one from the top is the highest strip and has the numbers. The others are thinner, with a smaller number in the box. Where the second gear is another one than the first, the panel has a tint and the number has its color: white if the second one is lower, pink if it is higher. Differences shorter than 0.3 seconds, from shifting a bit earlier or later, aren't marked.
- **Incidents:** where iRacing counted one, the panel has a red line with the points on it, like "4x", or "4x Pauly" for a teammate. A 2x that becomes a 4x within 1.5 seconds is one line. iRacing often counts an incident a moment after it happened, so look just to the left of the line for the cause. A teammate's incident shows when you get to the spot where they had it, like the rest of their data. Teammates on an older version that doesn't send incidents have none, and neither does the reference lap.
- **The box beside the panels** makes the stack wider while a panel in it has a gear, or shows whose corner it is (see "Team session optimum" below). The curves don't move or change size. It is on the right, or on the left if it only fits on the screen there. It can cover another stack right beside it: move that one a bit.

- **Teammates:** there are two, for all panels at once. Choose who they are on the "Teammate 1" and "Teammate 2" tabs above the metrics, or in a panel's menu. When you choose someone else, every panel with that teammate follows. You can choose everyone heard from since you started the app, and yourself ("(relay)" after your name): your own data as the team receives it, to check your connection. Your own data ("Me") and the reference lap need no team sharing.
- **Lined up:** a teammate's metric shows what they did at the spot on track where you are now, the last time they passed it, so everything in your panels is about the same corner. Your own data through the relay is always live.
- When a teammate can't be lined up, the panel's title says so after their name. "live": you are on pit road or out of the car, or iRacing gives no position. "live, other track": the teammate is on another track or layout. "live, needs the new version": the teammate has to update this app. "not here yet", with a flat line: they haven't been at this spot since you started the app.
- Adding a panel above or below another one doesn't move or resize that panel: the stack grows, and only the panels beyond the new one make room. Near the top of the screen, a panel added above can end up partly or completely off the screen. The stack doesn't move by itself: add below instead, or drag it down.
- A teammate who isn't driving keeps their place, with a dimmed name and a flat line. A teammate on an older version of this app only has slip angle, steering, speed and yaw rate; the title says so for the others. Versions before the gear was added don't send it either. Laps of teammates whose version is older than Reference Side don't show on which side they drove.
- A stack with a teammate in it, in the foreground or background, stays up when you leave the car, as long as iRacing is running, so you can watch their stint. The other stacks hide until you're back in the car.
- Panels from earlier versions are kept. Each has one metric then. Only the first two teammates in them are carried over: panels for anyone else are removed.

#### Layouts

A layout is a set of panels with their places on screen and in VR, for example one for practice and one for the race. The buttons on the "Panels" tab, above the metrics, are your layouts. Click one to switch to it. You start with "My layout", which has the panels you already had.

- **Changes are kept by themselves:** when you change a metric, a panel, or where a stack is, that is part of the open layout at once.
- **Undo** takes back the last change to the open layout, one with each click. Moving a stack with the mouse is one change, and so are key presses less than a second apart. It goes back up to 50 changes, but not to before you opened the layout or started the app. To try something out and keep the layout as it is, duplicate it first.
- **Export and Import:** "Export" writes the panels as you see them now to a `.sglayout` file that you can send to someone. "Import" adds the layout in such a file to yours, without opening it. If it was made on a screen of another size, the panels keep their size and their distance to the middle of the screen. A file has no teammates or other settings in it.
- **The "⋯" button** has "New" (a layout with one panel, your own slip angle), "Duplicate" (a copy of the open layout), "Rename" and "Delete", which asks first, because it can't be undone. You can have up to 20 layouts, and there is always one.
- Names have up to 32 characters. A name that is already in use gets a number, like "Race (2)".
- The two teammates and everything on the "Settings" tab are the same for all layouts, and saved right away.

#### The reference lap

Add metrics from "Reference" to compare with a whole lap, also when you drive alone. They show what was done on that lap at the spot on track where you are now, for any of the graphs and in as many panels as you like. Your slip angle in the foreground with the reference lap's in the background is a good start. The "Panels" tab says which lap it is and its time, and you choose another one in the list beside it. It is also in every panel's menu, under "Reference lap", and counts for all panels:

- **My best lap:** your fastest lap ever for this track, layout and car.
- **Saved lap:** one that you picked yourself, for example a teammate's or an imported one (see below).
- **Session best lap:** your fastest lap of this iRacing session. Practice, qualifying and race of one event are the same session.
- **Session optimum:** the fastest corners of all your laps in this session, joined into one lap. After each lap it takes over every corner that you drove faster, so it only gets better.
- **All-time optimum:** the same for all your laps since this version of the app. At first it can be slower than your best lap, because that one can be from an earlier version.
- **Team best lap:** the fastest lap of you and your teammates in this session, with any car. The list says whose it is.
- **Team session optimum:** like the session optimum, but also with the corners of teammates who drive the same car as you. While it is shown, every panel with a metric from "Reference" also says whose corner it is: a strip below it, under any others, has a color for each driver, and the box beside the panel has the first three letters of the name of whoever was quickest where you are now. You are always blue. One color all the way means that one driver is quickest everywhere, or that no teammate with this version and your car has finished a lap yet. If a lap changes who is quickest in a corner, you see that the next time you get there.
- **Pauly's optimum:** the fastest corners of one teammate in this session, with any car. There is one for each teammate the app has heard from. It starts again when they change cars.

If there is no such lap yet, you see the session optimum meanwhile, or else your best lap. The window and the panel's title say so. Until you choose, the saved lap is shown if there is one, and otherwise your best lap.

- The app records your laps while it runs, so there is no reference until you finish your first one: from the start line to the start line, without a reset, a tow or the pits, and with a time from iRacing. A lap on which iRacing gave you an incident, for going off track for example, can't become your best lap or part of an optimum. One within 2.5 seconds after the finish line rules out both laps, because iRacing counts it a little late. A lap without incidents counts about 2.5 seconds after the line, so stay in the car until then; nothing changes in the middle of a lap.
- A corner includes the straight after it, so a good exit counts. It ends half a second before you lift for the next corner, after at least a second at full throttle on your best lap. The straight after the start/finish line is a part of its own, because your speed there comes from the lap before. When a new best lap moves these borders, the optimum stays and later laps are compared at the new ones. The message file lists them. An optimum has no lap delta.
- Teammates' laps count from the moment you join the session until you leave it or change cars, whichever session they are in themselves, as long as they drive on the same track. The rules are those for your own laps. They are not kept on disk: after you restart the app, the team's laps start with your own again.
- **Every teammate must update this app** for the team's laps to be complete. An earlier version doesn't send its car and incidents, so its laps count in none of these three. All the rest works as before, and the window names teammates who need to update.
- A lap that an earlier version saved can have a very short gap right after the start/finish line, in the curves and in the colored strip. It goes when a new lap takes that place.
- To save a lap, also one with an incident, click the three lines on any panel and open "Reference lap" in the menu. "Use my last lap" and "Use Pauly's last lap" save that lap in place of the one saved earlier, and choose "Saved lap". Choosing something else keeps it.
- The session's laps are still there after you restart the app or iRacing, until you join another session. In offline testing they are gone when you close either of them, because iRacing doesn't number those sessions.
- A teammate's lap is offered once they have driven a complete lap on this track while you were both running the app. They need an up-to-date version of this app.
- To use a lap from an iRacing telemetry file (`.ibt`), click "Import iRacing IBT" in the Slide Guide window and choose the file. The window lists the complete laps in it, and "Use" saves one for the file's track and car, in place of a lap saved earlier, and chooses "Saved lap". iRacing doesn't have to be running, and files from other drivers work too. iRacing only records these files while telemetry logging is on (alt-L in the car), in `Documents\iRacing\telemetry`. The laps follow the same rules as the ones the app records: a lap on which the car rolled backwards, after a spin for example, isn't listed. The slip angles use your current axle and steering settings, because the file doesn't have them.
- To use a lap from [Garage 61](https://garage61.net), export it there as CSV, join a session with its track and car, click "Import Garage61 CSV" and choose the file. The file doesn't say under which names iRacing knows its track and car, so "Use" saves the lap for those of the session you are in. The window shows both and warns if they look different; "Use anyway" saves the lap all the same, for when only the spelling differs. Keep the file's name, because the driver, car, track and lap time are read from it. Laps through the pit lane can't be used, and there is no lap delta. As with `.ibt` files, the slip angles use your current axle and steering settings.
- Laps also keep the gear of every spot, for the Gear graph. Laps that were saved by an earlier version have no gears, and the title says "no gear in this lap"; import one again, or use "Use my last lap", to get them. A best lap from an earlier version gets them only when you beat it. That best lap stays, also if you had an incident on it. An earlier version of this app can't read the laps that this version saves, and saves your next one over your best lap.
- Laps are kept in `%LOCALAPPDATA%\SlideGuideOverlays\laps`, at most five files per track and car. To use another folder, set `laps_folder` under `General` in config.json to its full path.

---

## Installing & Running

The app does not require installation. Just copy `slide-guide-overlays.exe` and `WebView2Loader.dll` to the same folder of your choice. Make sure the folder is not write protected, as the application will attempt to save its configuration file in the working directory.

To use it, simply run the executable. It doesn't matter whether you do this before or after launching iRacing. The Slide Guide window opens. It says whether iRacing is running and which teammate is driving, and has a "Move & resize" button and two tabs: "Panels" with your layouts and panels, a button to hide or show them and the reference lap, and "Settings" for where they show, VR support, how many seconds the graphs show and the name your teammates see. Closing the window only hides it: the overlays keep running, and the Slide Guide icon near the clock opens it again. To quit, click "Exit Slide Guide" in the window, right-click the icon and choose Exit, or press ctrl-shift-w. Messages go to `%TEMP%\slide-guide-overlays.log`. Once you're in the car in iRacing, your panels show up, and you can configure things to your liking. We recommend running iRacing in borderless window mode. Overlays *might* work in other modes as well, but this hasn't been extensively tested.

---

## Configuration

To place and resize your panels, click "Move & resize" in the Slide Guide window or press ctrl-shift-m. This will enter a mode in which you can move each stack around with the mouse and resize it by dragging its bottom-right corner. It also works without iRacing: panels that have nothing to show draw moving sample data. Click "Done moving" or press ctrl-shift-m again to go back to normal mode.

If all your panels are too big or too small on this PC, for example with a layout from a teammate, change the zoom instead. It makes all stacks smaller or bigger together, around the middle of your main screen, from 25% to 200%. Your monitors and VR have a zoom each (see [VR](#vr-openxr)). In "Move & resize", hold ctrl and press + or - for your monitors, or shift-ctrl and + or - for VR; the keys on the number pad work too. On a keyboard where + needs shift, such as a US one, press ctrl and that key without shift for your monitors. In normal mode these keys belong to your other programs. Both zooms are also on the "Settings" tab. A zoom belongs to this PC, not to a layout: it never changes what is saved about your stacks, and isn't in a file you export. The text on the panels keeps its size, which you set with "Text size on monitors" and "Text size in VR" on the "Settings" tab, from 50% to 300%. In a panel too low for it, the text gets smaller. "Show text on the panels" switches the names at the top of the panels off, on your monitors and in VR at once, and the slip angle readout if you have it. The gears and the names of the quickest drivers stay.

Two more sliders are on the same tab. "Opacity of the panels" lets iRacing show through everything on the panels, on your monitors and in VR, from 10% to 100%. At 100% they are solid. "Opacity of the gear mismatch" is for the white or pink tint where two gears differ, from 0% (no tint) to 100%; to begin with it is 20%.

All panels can be shown and hidden at runtime with "Hide panels" and "Show panels" in the Slide Guide window or with shift-ctrl-s, on your monitors and in VR at once. On the "Settings" tab, "Show on monitors" and "Show in VR headset" choose where they show. Without the VR layer (see [VR](#vr-openxr)) nothing is drawn for a headset, whatever the second one says. With only the second one on, they are in the headset and not on your desktop, except during "Move & resize". Change them in the Slide Guide window then, because the menu on the panels is out of reach. All hotkeys are configurable.

"Show throttle and brake only from 2 to 98%", on the same tab, is on to begin with. Switch it off to see the line of the Throttle and Brake graphs all the time. The Inputs graph always shows everything.

The window also has "Show in VR headset", "VR support" (see [VR](#vr-openxr)), "Seconds shown" (how much time all graphs show, whatever their width: fewer seconds scroll faster; drag the slider, type a value from 1 to 120 or use shift-ctrl-] for less and shift-ctrl-[ for more), the two zooms (`zoom_screen` and `zoom_vr` under `General` in config.json), the two text sizes (`text_screen` and `text_vr`), the four opacities (`opacity` for the panels, `slip_fill` for the area between the lines of a slip angle in the foreground, `border` and `gear_tint`), "Size of the corner delta" (how high its strip is, from 100 to 300%; the window grows with it; the text grows with it, but gets smaller in a corner that is too narrow; `corner_delta_size`), "Corners" (what counts as a corner of your reference lap: how long you are at full throttle before it, how long off it, and how far before the lift it starts; `corner_full_ms`, `corner_off_ms` and `corner_border_m`), "Corner list" and "Corner marker" (see below) and "Your name for teammates" (leave it empty to use your iRacing name).

The live widget "Corner List" is a table of these corners: the time of the reference lap (REF), and your best clean one (BEST), your average (AVG) and your last one (LAST) in this session. AVG is of the best 3 of your last 5 clean passes, or of all if there are fewer. The bars behind the times show how a corner compares to the reference and to the other corners in the same column: red is slower than the reference, green is faster, and gray is within 0.05 seconds. The corner that loses the most has a full, bright red bar, the next one a shorter and darker one, and so on; the same goes for green. The length shows the order, not how much time it was. A corner includes the straight after it. The last row is for the whole lap, with colored times instead of bars. Repeating one corner with Active Reset counts too. The corner you are in runs live, and gets its bar when you finish it. Its text follows its size, so the text sizes don't change it, and the zooms only while it is in a stack with panels. If it is too low for all corners, it shows the ones around you. "Hide panels" and the switches for monitors and VR are for live widgets too. If it says "Import or save the reference again", your reference lap was saved by an older version, without the times for this.

The live widget "Corner Time" shows the corner you are in and how far you are ahead of or behind the reference lap in it, live, for example "5 +0.21": red is slower, green is faster, and gray is within 0.05 seconds. A corner includes the straight after it, so you can read its result until the next one starts. If you didn't drive the start of the corner, for example after an Active Reset, only its number shows.

The live widget "Reference Side" shows where you are and how you turn compared with the reference lap, as it is now. The middle is its line, and the arrows are on the side where your car is: too far right of that line, they are on the right, up to 3 meters. They point to where you have to turn more: arrows to the left mean more yaw rate to the left, and the more arrows, the more, up to 20 degrees per second. That is what your yaw rate lacks compared with the reference at your speed, and more while you point another way than it did. A dash means that you turn like the reference. They match how the reference turned and pointed, so they don't lead you back to its line. Until the app knows your position, which takes a corner or two after you leave the pits, the arrows are in the middle and only their direction counts. After an Active Reset to a spot you drove before, it is back at once. The reference lap needs data that older versions didn't save: if it says "Save or import a newer lap", do that, or drive a faster one. "Needs the new version" means that the teammate whose lap it is has to update this app.

The live widgets "Corner Marker Left" and "Corner Marker Right" show which corner it is and flash the gear for it, to begin with on the left and on the right of the screen. The small number at the bottom, beside an arrow that points where the corner goes, is the corner's: green on the side the corner turns to, gray on the other. It appears at twice the distance of "Corner starts before the lift" (but not before the straight that leads to the corner), or with the first flash if that comes earlier, and goes with the last flash. Between corners and on pit road nothing shows. The large number in a cog above it is the lowest gear that your reference lap uses in the corner ("-" if the lap has no gears). It flashes three times, only on the side the corner turns to. The third flash is where your reference lap lifts, or where it brakes if you choose "Brake point" for "Last flash at" (a corner without braking keeps the lift). The first two count down to it. The third stays for a second. "Time between flashes" is 333 ms to begin with and can be from 100 to 2000 (`corner_marker_at` and `corner_flash_ms`). A bell rings with each flash, higher the third time; "Bell" switches it off (`corner_bell`), and the slider beside it sets the volume from 5 to 100% (`corner_bell_volume`), with a strike to hear it. While a side floats, clicks go to whatever is below it. If you had the list or the marker switched on in an older version, all your layouts have them, where they were.

Certain aspects of the overlays, such as colors, font types, sizes etc. can be customized. To do that, open the file **config.json** that the application created and experiment by editing the (hopefully mostly self-explanatory) parameters. Exit the app first: it reads the file only when it starts, and overwrites your edits when it saves a setting.

Your panels are saved in it under `Layout`: a list of `stacks`, each with its position, size, VR placement and `panels`, and the two teammates (`mates`). These are the panels in use, including changes you haven't saved to a layout. The layouts themselves are in `saved`, each with an `id`, `name` and `stacks`, and `open` is the id of the one you are using. A panel has its metrics in `front` and `back`. Anything invalid there is left out, and is gone after the next change in the app. If no panel is left, you get your own slip angle.

**Going back to an older version:** versions up to 2026.12.30.2 don't know strips outside the panels and live widgets. They leave them out, and remove them from all your layouts when they next save a setting. So before the first save that changes your old layouts to the new form, the app copies the file to `config.before-widgets.json` in the same folder (`%APPDATA%\SlideGuideOverlays` if the app is installed). If it can't, it doesn't save anything, and the window says so in red. To go back:

1. Exit the app.
2. Rename `config.json` to something else, to keep what you changed since.
3. Copy `config.before-widgets.json` to `config.json`. If there are several, the one with the highest number is the newest.
4. Uninstall Slide Guide Overlays in the Windows settings, because Windows doesn't install an older version over a newer one. Your settings and laps stay.
5. Install the older version, start it, and start iRacing again. The app offers the update again at each start; just don't take it.

The copy also has your team key, so don't give it to others. The app never changes or deletes it.

_Note that currently, the config file will be created only after you change something for the first time, usually by moving or adding a panel._

---

## VR (OpenXR)

Your panels can also be shown inside the headset: every stack, each in its own place there. This works through an OpenXR API layer (`slide-guide-xr-layer.dll`) that the OpenXR loader puts into iRacing, so it works with any OpenXR runtime: SteamVR, Oculus/Meta (Quest Link, Air Link, Rift), Windows Mixed Reality, Pimax, Varjo and others.

1. Build the solution. The exe, `slide-guide-xr-layer.dll` and `XR_APILAYER_slideguide_overlay.json` all end up in `x64\Release`.
2. Run `slide-guide-overlays.exe` and choose Install next to "VR support" on the "Settings" tab of the Slide Guide window. Windows asks for administrator rights, and the layer is registered machine-wide. Remove undoes it. If you move the folder, choose Install again. If another copy is already registered, such as the installed one, choose Remove first and then Install. A first install with the installer registers the layer too. Updates leave it as it is.
3. Start iRacing in **OpenXR** mode (iRacing's native Oculus and OpenVR modes are not supported). For Oculus/Meta headsets, set Meta Quest Link (Oculus) as the active OpenXR runtime, or use SteamVR's.
4. A stack appears in VR whenever it's showing on the desktop, or would be if "Show on monitors" weren't off.

After an update of this app, start iRacing again: an older layer shows only your stacks with panels, or only one of them, and not every live widget that floats. The "Settings" tab says so if it notices.

The stacks are fixed in the cockpit, relative to your recentered head position. To place them from inside the headset, press ctrl-shift-m to enter move & resize mode. The keys below change one stack, or one floating live widget: the one with the thick orange outline (with a single one there is no such outline):

- **Ctrl-shift-n:** select the next stack or floating live widget (`vr_select_hotkey` under `General`). Clicking a stack on the desktop selects it too, and so does adding one. While you drag a stack with the mouse, the others disappear from the headset until you let go.
- **Arrow keys:** move it left, right, up and down
- **Ctrl-up / ctrl-down:** move it farther away or closer
- **Shift-right / shift-left:** make it wider or narrower
- **Shift-up / shift-down:** make it taller or shorter
- **Shift-ctrl-up / shift-ctrl-down:** tilt it so its face turns up (top away from you) or down
- **Shift-ctrl-right / shift-ctrl-left:** turn it so its face turns to the right or left

Shift-ctrl and + or - zoom all stacks in VR together: their size, and how far they are to the side and up or down from the default place, but not how far away they are. The keys above still change the saved placement, so a step looks smaller at a smaller zoom.

Each press moves or resizes it 1 cm, or tilts or turns it 1° (`vr_move_step`, `vr_resize_step` and `vr_rotate_step` under `General`), and holding a key repeats. These keys only belong to the app while this mode is on. Press ctrl-shift-m again to leave it. The new placement is part of the open layout, and "Undo" on the "Panels" tab takes it back.

You can also edit the placement directly in `config.json`, in each entry of `stacks` under `Layout` (while the app is not running). It describes one panel's height of the stack; the others are placed above and below it. `vr_enabled` ("Show in VR headset" in the window, `true` by default) is for all stacks, and is under `OverlaySlipAngleFrontRear`.

| Key | Default | Meaning |
|-----|---------|---------|
| `vr_pos_x` / `vr_pos_y` / `vr_pos_z` | `0` / `-0.25` / `-0.6` | Position in meters: right / up / back (negative z is forward) |
| `vr_yaw` | `0` | Degrees; positive turns the panel to face right (for a panel on your left) |
| `vr_pitch` | `20` | Degrees; positive tilts the top away so a low panel faces up at you |
| `vr_width` | `0.4` | Width of the stack in meters |
| `vr_height` | `0` | Height of one panel in the stack, in meters; `0` follows that panel's shape on the desktop. Set automatically the first time you resize in move & resize mode |

The panel is drawn for the headset separately, with 2500 pixels per meter, so its window on your monitors, the zoom there and the text size there make no difference. Text is 6.4 mm at 100%, however large the panel is. If nothing shows up, check `%TEMP%\slide-guide-xr-layer.log`, which the layer writes each time iRacing starts. The exe must run on the same GPU as iRacing. To disable the layer without uninstalling it, set the environment variable `DISABLE_XR_APILAYER_SLIDEGUIDE_OVERLAY=1`.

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
