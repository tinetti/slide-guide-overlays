# Import a reference lap from an .ibt file

**Why:** the app only knows laps driven while it was running. iRacing's telemetry files (`.ibt`) hold everything a
reference lap needs, so earlier laps, and files from other people, can become the reference. A shared online lap
database is planned next.

**Goal:** pick an `.ibt` file in the Slide Guide window, see its complete laps, save one as the reference lap.

**Non-goals:** scanning folders, the shared database, `.blap`/`.olap` files, judging laps by off-tracks.

## Design

- "Import lap..." beside the reference lap in the Graphs section opens the Windows file picker, in
  `Documents\iRacing\telemetry` the first time.
- The file is read in pieces on a worker thread. `LapRecorder` finds the laps, so the rules are those of live laps.
- The window lists car, track, driver and the laps with their times, the fastest marked, each with a "Use" button.
- "Use" saves the lap as the saved lap for the **file's** track and car, replacing one that is there. The best lap is not
  touched. iRacing doesn't have to run; if that car and track are loaded, the overlay changes at once.
- The lap carries the name of the file's driver and the slip geometry set at the time of the import.
- A file that can't be used says why in the window.
- The reader (`IbtFile`) returns ordinary `Lap`s and knows nothing of the window, so the database can use it later.

## Approaches

1. **Pick a file in the window** (chosen by John): full control, some new UI.
2. Import automatically when a track and car load: no work for the user, but needs a scanner and an index.
3. One-time bulk import from the command line: least code, has to be run again for new files.

Within 1, reading in the web page would duplicate the lap rules in JavaScript, and a separate tool is one more program.
