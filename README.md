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

---

## Installing & Running

The app does not require installation. Just copy the executable to a folder of your choice. Make sure the folder is not write protected, as the application will attempt to save its configuration file in the working directory.

To use it, simply run the executable. It doesn't matter whether you do this before or after launching iRacing. A console window will pop up, indicating that the overlays are running. Once you're in the car in iRacing, the overlays should show up, and you can configure things to your liking. We recommend running iRacing in borderless window mode. Overlays *might* work in other modes as well, but this hasn't been extensively tested.

---

## Configuration

To place and resize the overlays, press shift-ctrl-r. This will enter a mode in which you can move overlays around with the mouse and resize them by dragging their bottom-right corner. Press shift-ctrl-r again to go back to normal mode.

Overlays can be switched on and off at runtime using the hotkeys displayed during startup. All hotkeys are configurable.

Certain aspects of the overlays, such as colors, font types, sizes etc. can be customized. To do that, open the file **config.json** that the application created and experiment by editing the (hopefully mostly self-explanatory) parameters. You can do that while the app is running -- the changes will take effect immediately whenever the file is saved.

_Note that currently, the config file will be created only after the overlays have been "touched" for the first time, usually by dragging or resizing them._

---

## Building from source

This app is built with Visual Studio 2022. The free version should suffice, though I haven't verified it. The project/solution files should work out of the box. Depending on your Visual Studio setup, you may need to install additional prerequisites (static libs) needed to build DirectX applications.

---

## Dependencies

There are no runtime dependencies other than standard Windows components like DirectX.  Those should already be present on most if not all systems that can run iRacing.

Build dependencies (most notably the iRacing SDK and picojson) are kept to a minimum and are included in the repository.

---

## Bug reports and feature requests

If you encounter a problem, please file a github issue and I'll do my best to address it. Pull requests with fixes are welcome too, of course.

If you'd like to see a specific feature added, feel free to file a github issue as well. If it's something small, I may actually get to it :-) No promises though, as unfortunately the time I can spend on this project is quite limited.

---

## Donations

If you like this project enough to wonder whether you can contribute financially: first of all, thank you! I'm not looking for donations, but **please consider giving to Ukraine-related charities instead**.
