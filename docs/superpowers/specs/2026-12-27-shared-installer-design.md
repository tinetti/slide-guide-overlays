# Shared installer that asks for the team key

## Why

John, Pauly and Austin should all use the same installer. The team key must not be in it, and each
person should enter the key only once.

## What happens

1. Setup looks for `General.team_key` in `%APPDATA%\SlideGuideOverlays\config.json`, or in the old
   per-user install's config if that is the one about to be migrated.
2. If there is a key (any non-empty value), setup doesn't ask for one and doesn't write to the config.
3. If there is none, setup asks after the first Install click, before the administrator prompt:

       Team key
       Paste the team key to share data with your teammates.
       You only need to do this once.
       [********************************]
                         [ Continue ]  [ Skip ]

   - Spaces and line breaks around the key are removed. Anything but 64 hex characters gives a
     message and asks again.
   - The text is masked, and the key is never logged, shown or passed on a command line.
   - Skip installs without team sharing. The next install asks again.
4. After the elevated stage succeeds, and after migrating an old config, setup saves the key to
   `config.json`, creating the file if needed and keeping all other settings.
5. If `config.json` can't be read as JSON, setup leaves it alone, doesn't ask, and says so at the end.

Uninstall stays as it is: the key goes only if the user chooses to delete their settings.

## Removed

`build-installer.ps1 -TeamKeyFile` and `-ConfigFile`, `installer/users/`, and the code in `setup.ps1`
that reads `team_key.txt` and `config_overrides.json` (with `Merge-Overrides`). There is then one
package, always without a key. Existing names and relay hosts in people's configs stay. On a new PC
the name is the iRacing name, and can be changed in the window.

## PAULY_AND_AUSTIN_OPEN_THIS.txt

Holds the key and these steps: run the installer, paste the key when asked, click Continue. Generated
on the Sim PC from the saved key file, without displaying the key, and uploaded to the Drive folder
beside the installer. Never committed (the name goes in `.gitignore`), because the repo is public.
John deletes it, also from Drive's trash, once both have installed. No installer refers to it.

Before uploading: John confirms that only the three of them can open the folder.

## Approaches

- **Setup asks for the key (John's choice).** One step during an install people do anyway.
- A key field in the Slide Guide window. Also allows changing the key later, but needs an app change.
- Editing `config.json` by hand. No code, but easy to get wrong, and the file may not exist yet.

## Not included

Changing a key that is already set. If the key is ever replaced, `team_key` has to be edited or
removed in `config.json`; after removal, setup asks again.

## Tests

`tests/sim-pc.sh installer` replaces the override test with tests of the functions that find, check
and save the key: no config, empty key, existing key unchanged, other settings kept, invalid keys
rejected, damaged config unchanged. It also checks that the package has no key file. The dialog is
checked by hand with one install on the Sim PC.

README.txt and CLAUDE.md are updated to match.
