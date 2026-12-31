# Ring_PredictV2 in Blood

Ring_PredictV2 written again in [Blood](https://github.com/anomalyco/blood) 0.0.29. It reads the map and the ring off a screenshot of Apex Legends and shows where the last ring is likely to close. The version in C++ stays in `../Ring_PredictV2`, and this one uses its data, map pictures, fonts and test screenshots.

There are two programs in here:

- **The Windows program** has the same pages, hotkeys, overlay and settings as the C++ one. It needs neither Qt nor OpenCV: one `RingPredictor.exe` of about 2.5 MB next to its fonts, map pictures and data.
- **The web page** is the page of `../Ring_PredictV2/web` with both of its C++ engines replaced by Blood ones. It isn't published.

The Windows program only takes pictures of the screen. It doesn't read the game's memory, puts nothing into the game and sends it no input. Clicks go through the overlay to the game.

## Build and test

Install Blood 0.0.29 and Clang 16 or newer with its linker. Then, in this folder:

```sh
blood check
blood test --release
web/build.sh /tmp/page            # the web page is then in /tmp/page/web/dist
```

On Windows, in a prompt with the Visual Studio build tools:

```powershell
pwsh desktop/build.ps1 C:\RingPredictor
python desktop/try.py C:\RingPredictor C:\pictures    # presses the hotkeys over a stand-in game; needs Pillow
```

GitHub does all of this for every pull request (`.github/workflows/ring-predict-v2-blood.yml`) and keeps the Windows program as a download, `Ring_PredictV2-Blood-windows`.

## Use the Windows program

Start `RingPredictor.exe`. Set the game to Borderless Window, open its map and press ALT+Z. ALT+Y shows or hides the overlay. Both can be changed in Settings.

Settings are kept in `%APPDATA%\Ring_PredictV2\config.json` and data files in `%APPDATA%\Ring_PredictV2\data`. That isn't where the C++ version keeps its settings, so hotkeys changed there have to be set again.

| Option | What it does |
|---|---|
| `--data-dir FOLDER` | Uses the data files in this folder |
| `--settings FILE` | Uses this settings file |
| `--quit-after MS` | Ends after so many milliseconds |
| `--look FOLDER` | Saves what the program sees of every screen, and ends. For finding out why a map isn't read |
| `--log FILE` | Writes down every message of the status line |

## Where things are

| Folder | What is in it |
|---|---|
| `core` | Data files and their rules, the odds, the rings of a game, the words on the pages |
| `vision` | The map reader: finds the map in a picture and the rings on it |
| `desktop` | The Windows program. `app.blood` is the program without its window, `program/main.blood` the windows, hotkeys and capture |
| `web` | The two engines for the page, and what changes in the page around them |
| `tools` | Reads pictures from the command line |

## Differences from the C++ version

- During a drag of the window's edge the page keeps its old size. It is painted anew when the button is let go.
- Screen readers don't see the controls. All of them can be used with the keyboard.
