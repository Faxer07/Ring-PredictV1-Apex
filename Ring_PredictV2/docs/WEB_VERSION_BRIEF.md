# Ring Predictor for the phone's browser

* **Date:** 2026-12-28
* **Request:** "make this exact program but made for a mobile device, fully operational and add features specifically for
  mobile devices. Dont make it an app, make it a web browser. the idea is to be able to take a picture of a ring on a phone
  besides capturing your screen." Plus skeleton loaders, semantic colors, a clutter check, soft surfaces and smooth
  transitions.

## Overview

A web page that does what the Windows program does, laid out for a phone. A player opens the map in the game, points the
phone at the monitor or TV, and the page reads the map and the ring out of the camera picture. Then it shows where the last
ring is likely to close.

The phone lies beside the keyboard or leans against the monitor. It is held in one hand, for a few seconds, in the middle of
a match. So the camera has to be one tap away on every page, and the answer has to fit on the screen with the map.

## Analysis

**A photo of a screen is a much worse picture than a screenshot.** It is tilted, blurred, has a pattern of its own (moiré)
and lamps mirrored in it. The reader for screenshots failed on every tilted photo it was given. The reader now has a second
way of looking that straightens the picture first (`MapFinder::findInPhoto`). It was measured on photos made by a simulator
from real screenshots, not on photos taken with a phone. That is the largest open risk of this version.

**Two copies of the odds would drift apart.** Rewriting the prediction in JavaScript would give a second program with its own
mistakes. The C++ sources of the Windows program run in the browser instead, compiled to WebAssembly. The sentences on the
screen come from the same files.

**A phone does not wait.** The page has to show something useful within a second on a mobile connection. The odds need 0.3 MB
and start with the page. The reader needs 2.1 MB more, 1.3 of them pictures to compare with, and loads in the background.

**The camera is not always allowed.** The person may refuse it, and some apps show web pages without camera access. The
phone's own camera app, opened by a file field, gives the same photo in one more tap. Both ways lead to the same reading.

**A phone closes pages behind your back.** The rings are saved after every change and are back when the page is opened again.

**Some things of the Windows program have no meaning in a page.** A page cannot see key presses in a game, and it cannot
draw over one. The hotkeys and the overlay are replaced by the camera button and by a view that fills the phone's screen.

## Goals and non-goals

Goals:

* Every function of the Windows program except hotkeys, overlay and data folder: reading a picture, placing and dragging
  rings, zoom, undo, new game, the warning for rings that stick out, the odds, the five maps with their locations, importing,
  exporting and resetting the data.
* Taking the picture with the phone's camera, by itself as soon as the map is in view or with a button.
* Pictures from the photo library, by paste, and by capturing the screen where a browser offers it (on computers).
* Works offline after the first visit, except inside claude.ai.
* No picture and no ring leaves the phone.

Non-goals:

* An app from a store, or a prompt to install one.
* Accounts, a server, or anything that counts visitors.
* A timer for the match. It would compete with the odds for the same place on the screen.
* Browsers older than Safari 16.4 (iOS 16.4), Chrome 95 and Firefox 114. They get a sentence that says so.

## Alternatives weighed

| Alternative | Why not |
| --- | --- |
| Send the photo to a server and read it there | Needs a server that someone pays for, and pictures of people's rooms would leave their phones |
| Rewrite the reader and the odds in JavaScript | Two programs to keep equal, and the reader is 1,700 lines built on OpenCV |
| `opencv.js`, the ready-made build | 8 to 10 MB, most of it unused, and it does not contain the reader |
| A framework such as React | The page has four screens. Plain modules load without a build step and stay readable |
| One WebAssembly module for everything | The odds would wait for the reader's 3 MB |

## Decisions

1. **Place.** `Ring_PredictV2/web`: `engine` holds the C++ for the browser, `site` the page, `tests` the checks.
2. **Two modules, each in its own worker.** `odds` holds the session, `reader` reads pictures. The page itself only draws, so
   it stays smooth while a photo is being read.
3. **Four places at the bottom of the screen:** Home, Photo, Maps, Settings. The thumb reaches them, and the camera is one tap
   away from everywhere.
4. **The live camera reads by itself.** A quick look at a camera frame takes 0.4 to 0.8 seconds on the test machine, a full
   look at a photo 0.5 to 1.2 seconds. When a quick look finds the map, the same frame gets the full look. A button takes the
   picture at any time.
5. **Zoom keeps the ring in the middle.** Close up, the map slides under a ring that stays put, so the finger never covers
   the place that matters. On the whole map a ring follows the finger, with a magnifier above it. Two fingers zoom freely.
6. **The labels of the specification stay as they are,** in capitals where it has capitals. New labels follow the same style.
7. **The reading waits for a yes.** As in the Windows program: check it, change the map or the ring, `CONFIRM` or `DISCARD`.

## Screens

```
 Home, before the first ring       Home, with a ring                Photo
┌───────────────────────────┐    ┌───────────────────────────┐    ┌───────────────────────────┐
│ ■ RING PREDICTOR          │    │ ■ RING PREDICTOR   UPLOAD │    │                           │
│                           │    │ [2]  [3]  [4]             │    │  ┌─                   ─┐  │
│ CALL THE LAST RING BEFORE │    │ ┌───────────────────────┐ │    │                           │
│ IT CLOSES                 │    │ │                       │ │    │      the live camera      │
│ UPLOAD A SCREENSHOT OF ...│    │ │   map, ring, odds     │ │    │                           │
│ [      TAKE PHOTO       ] │    │ │                       │ │    │  └─                   ─┘  │
│ [UPLOAD SCRE...][TAP THE ]│    │ │ ZOOM IN          UNDO │ │    │  Aim at the map on your   │
│                           │    │ └───────────────────────┘ │    │  screen                   │
│ E-DISTRICT  OLYMPUS  ...  │    │ ◔ 43%  1 ENERGY BANK      │    │                           │
│ ┌───────────────────────┐ │    │        60 M NORTH-WEST    │    │  library   (( o ))  zoom  │
│ │                       │ │    │  2 25% ...   3 15% ...    │    │                           │
├───────────────────────────┤    ├───────────────────────────┤    ├───────────────────────────┤
│ Home  Photo Maps Settings │    │ Home  Photo Maps Settings │    │ Home  Photo Maps Settings │
└───────────────────────────┘    └───────────────────────────┘    └───────────────────────────┘
```

## Look

Black, red and white stay the program's colors. Red means the program itself and the places where a game may end. Four more
colors carry meaning, each with a sign and words beside it, never alone:

| Token | Color | Used for |
| --- | --- | --- |
| `--good` | green | a reading with high confidence, a change that worked |
| `--info` | blue | something is under way, a hint |
| `--warn` | orange | medium confidence, a ring where rings hardly ever land |
| `--bad` | light red with a sign | no map found, rings that contradict each other, low confidence |

There is no yellow, as in the specification. Surfaces are soft: charcoal on black, lit from above, with a shadow below and
no hard outlines. A pressed button sinks in.

Whatever takes longer than a moment shows its outline first (skeleton): the map picture, the odds at the start, the reading
of a photo, the pictures of the maps. Changes glide: pages cross over, the map glides to a ring, figures and bars grow to
their new size. With "reduce motion" switched on, the phone shows the end state at once.

## How it is checked

* The interface between page and odds is tested in C++ with the other tests of the Windows program.
* The modules give the same answers as the Windows program for the same rings and pictures.
* The page is driven in the browser engines of Chrome, Safari and Firefox at phone size: photo, upload, live camera (played
  from a file), tapping, dragging, pinching, offline, import, reset.
* Every screen is measured for text contrast (at least 4.5 to 1), touch targets (at least 44 pixels) and anything that sticks
  out sideways.
