# Settee: handoff

Written 29 December 2026, at the end of the first working session. This file is
meant to be enough on its own: the chat it came from isn't available to you.

**State in one line:** version 0.3.2 plays video on Linux and is built, packaged and
test-run on Windows by GitHub Actions, HDR output included, but nobody has yet run it
on a real Windows PC, HDR TV or gamepad.

## 1. What it is, who it's for, where it runs

A universal media player with functionality similar to VLC, but with a modern, clean
interface meant for a TV. What the owner asked for:

- a focus on gamepad control, while staying easy to use with mouse and keyboard
- local, network and DLNA files
- reuse of existing open source code wherever possible
- easy launching from Steam Big Picture
- a GitHub repo

"Settee" is a placeholder name chosen by Claude. The owner hasn't commented on it.

| Platform | Status |
|---|---|
| Windows x64 | Main target (the owner's PC is Windows x64). Built and test-run in CI (Qt 6.12, mpv 0.42, software Direct3D); **never on real hardware**. |
| Linux x64 | Builds and runs. This is where everything below was tested (Ubuntu 24.04, Qt 6.4.2, mpv 0.37, SDL 2.30, software OpenGL under Xvfb). |
| Steam Deck | Not requested or tested. The code recognises its environment variable. |
| macOS | Not considered. |

Repo: `https://github.com/paulkarnowski-spec/settee` (private), branch `main`.

## 2. Stack and architecture

C++20, Qt 6 (Qt Quick/QML), libmpv, SDL2, CMake + Ninja.

| Choice | Why |
|---|---|
| **libmpv** | Plays practically everything VLC does (FFmpeg underneath), with good subtitles, hardware decoding, and an API made for embedding under a custom interface. |
| **Qt Quick** | GPU-drawn, animated, scales to any resolution, and has a proper focus system. One codebase for Windows and Linux. |
| **C++ rather than Python** | Rendering and scanning run on separate threads; Python's lock could cause dropped frames, and packaging is heavier. |
| **SDL2** | Handles Xbox, PlayStation, Nintendo and Steam Input pads. SDL3 wasn't in the Ubuntu 24.04 repositories. |
| **Own DLNA client** (about 350 lines) | Only discovery and browsing are needed, and Qt already supplies the networking and XML. |

### How it fits together

```
SDL pad -> Gamepad --key events--> App::sendKey -> window -> QML focus item
keyboard / mouse --------------------------------> window -> QML focus item

QML pages --> core  (Player)  --> libmpv --> MpvItem draws frames beneath the QML
                                             (Direct3D 11 on Windows, OpenGL on Linux)
          --> hdr   (Hdr) decides when the window and the TV are in HDR
          --> files (Browser) --> disk / UNC share (worker thread) or Dlna (async)
          --> history, dlna, app (settings, places, shares, Steam)
image://thumb/<base64url path> --> Thumbnails (one worker thread, own mpv handle)
```

- C++ objects are exposed to QML as context properties: `app`, `core`, `files`,
  `dlna`, `history`, `startFullscreen`. QML files reach the main window through its
  id, `root`.
- **Input has a single path.** Pad buttons become ordinary Qt key events, so pages
  only handle keys. `app.inputMode` (`pad`, `keys`, `mouse`) decides which button
  hints show, whether the cursor shows, and whether the on-screen keyboard appears.
- **Sizes:** everything is multiplied by `Theme.u`, which is 1 at 1080p.
- **The play queue is Settee's, not mpv's**, so titles, thumbnails and resume
  positions stay attached to each item. Opening a file queues its siblings.
- **Lifetimes:** the mpv handle is a `shared_ptr` also held by the renderer, because
  the render context must be freed before the core. mpv must not load a file until
  the render context exists; `Player::setRenderReady()` handles that.
- **Navigation:** `Main.qml` holds `screen` (`home`, `browser`, `settings`) and
  `trail` (the folder stack). The player covers whatever is underneath.

### Files

| Path | Purpose |
|---|---|
| `src/main.cpp` | Startup, command line, single instance, `--automation` |
| `src/player.*` | mpv core and queue |
| `src/mpvitem_d3d11.*`, `src/mpvitem_gl.*` | The video surface on Windows and on Linux; same QML name, one is compiled |
| `src/hdr.*`, `src/hdr_win.cpp` | When to be in HDR; the Windows calls that switch the screen |
| `src/browser.*` | List model for any folder, wherever it lives |
| `src/dlna.*`, `src/didl.*` | SSDP discovery and SOAP browsing; XML parsing |
| `src/gamepad.*` | SDL to key events, with accelerating repeat |
| `src/app.*` | Settings, drives, shares, credentials, input mode, cursor, keep-awake |
| `src/rtx.*` | When to ask for NVIDIA RTX upscaling and RTX HDR |
| `src/history.*`, `src/media.*` | Resume positions; file types and shared helpers |
| `src/thumbnails.*` | Local artwork or an extracted frame, cached on disk |
| `src/steam.*`, `src/vdf.*` | Adds the Steam shortcut and artwork |
| `qml/` | Interface. `Main.qml` is the window, `Theme.qml` the colours and icons |
| `tests/` | Qt Test: `tst_vdf`, `tst_dlna`, `tst_history`, `tst_hdr`, `tst_rtx`. `make_clips.sh` and `check_shots.py` measure CI's screenshots |
| `.github/workflows/windows.yml` | Windows build, tests, package (`packaging/windows-bundle.sh`) and a run of it |
| `packaging/` | Icon, `.rc`, `.desktop`, `make_art.py` (draws the icon and Steam art) |

### Controls

| Action | Pad | Keyboard |
|---|---|---|
| Select | A | Enter |
| Back | B | Esc / Backspace |
| Options | Y or Start | F10 / Menu |
| Play/pause | X | Space |
| Skip (controls hidden) | Left / Right | Left / Right |
| Jump 60 s | LT / RT | – |
| Previous/next file | LB / RB | P / N |
| Page through a folder | LB / RB | PgUp / PgDn |
| Previous/next chapter | – | PgUp / PgDn |
| Volume, mute | Right stick, click it | + / -, M |
| Show/hide controls | View | I |
| Subtitles, audio | on-screen buttons | V or S, B or A |
| Speed | in the options panel | [ and ] |
| Full screen | – | F / F11 |
| Open an address | on the home screen | Ctrl+O |

Mouse: click pauses, double-click toggles full screen, wheel changes volume, and
right-click opens options.

## 3. Features

"Seen working" means confirmed by running it on Linux. "Written" means the code is
there but nobody has confirmed that it works.

### Done and seen working (Linux)
- Video playback, with title, seek bar, chapter mark, time and buttons
- Pause with Select, and Back returning to the home screen
- Opening a file from the command line
- Home screen: places, media servers, network actions, clock, button hints
- DLNA discovery and top-level browsing against a real server (MiniDLNA)
- Settings page display and movement
- Button hints switching between keyboard and pad
- Thumbnail extraction to the disk cache, and saving positions to `history.json`

### Done and covered by unit tests (all three suites passed on their last run)
- DLNA device, listing and paging code, including dropping non-http addresses
- Steam's binary VDF: byte-exact round trip, damaged files refused, others' entries kept
- Resume and "watched" rules, history on disk, title clean-up

### Partly done: written but unconfirmed
- **Gamepad:** every input works on the owner's controller (model not recorded). Other
  makes, and their button labels, are untried.
- **Windows-only:** listing a server's shares, drive list, keep-awake
- **Steam:** Add to Steam works on the owner's PC. Opening from Big Picture isn't reported yet.
- Local folder browsing with pictures or list, sorting, paging, options menu
- DLNA subtitles supplied by the server
- Player side panels: subtitles, audio (night mode, output device), queue, and
  picture/playback (speed, shape, fill, deinterlace, brightness, repeat, chapters)
- Continue watching, resuming, autoplay of the next file
- On-screen keyboard, "Add a network folder", "Open an address", all dialogs
- Music view with cover art, image viewing, playlists, drag and drop
- Mouse control, second launch handing its file to the running window
- Surround passthrough, preferred languages, interface size, web video via yt-dlp
  (needs yt-dlp installed)

- **HDR on Windows** (section 4): everything but the last step is tested, using
  `SETTEE_SIMULATE_HDR=1`. Real output is confirmed on the owner's TV.

### Planned: not started
- Matching the display's refresh rate to the video
- Disc support: DVD/Blu-ray folders and ISO files
- Keep-awake on Linux
- Browsing SMB directly on Linux (shares must be mounted for now)
- Finding Windows shares automatically (the name has to be typed for now)
- Search, translations, online subtitle download, casting to other devices

## 4. Decisions, and what was rejected

- **mpv's OpenGL render API, not a native mpv window under a transparent one.** One
  window means simpler focus and overlay behaviour and the same code on both
  platforms. That's still true with HDR, thanks to mpv 0.42's Direct3D 11 render API.
- **HDR (Windows only).** The window has an HDR10 surface (Qt's `_qt_sg_hdr_format`)
  whenever Windows has HDR on for that screen. mpv draws PQ/BT.2020 straight into it,
  and the interface goes through `qml/hdr.frag` to land at 203 nits. For an HDR film in
  full screen, `Hdr` turns the screen's HDR mode on and off again 2.5 s after leaving
  the player; the film is held while the TV changes over. Qt fixes a surface's format
  when it's made, so `remakeWindow()` in `main.cpp` makes a new window each time.
- **HDR limits.** mpv 0.42's render API uses its older `gpu` renderer. Dolby Vision
  profile 5 (no HDR10 layer) will have wrong colours; other profiles play as HDR10. mpv's
  development version offers `gpu-next` here and picks it by default, so a later mpv
  should fix it without changes. No HDR10 metadata is sent: mpv fits the film to the
  screen's reported peak instead, which Settings can override.
- **Python/PySide6 rejected** for the threading and packaging reasons in section 2.
- **Pad input as key events**, rather than separate pad handling on each page.
- **Shares use the operating system.** Windows opens UNC paths natively, so there is
  no SMB library. Settee doesn't store passwords.
- **DLNA addresses must be http(s).** Otherwise a hostile server could point mpv at
  local files or its special protocols.
- **Steam's shortcut file is edited directly**, with a `.settee-backup` copy, and only
  while Steam is closed, because Steam overwrites the file on exit.
- **Thumbnails use a second mpv handle**, so no FFmpeg tools need shipping. They pause
  during playback.
- **No Qt Quick Controls**: few standard controls were needed, and it's less to ship.
- **MSYS2 (UCRT64) is the intended Windows toolchain**, since it packages Qt, mpv and
  SDL2 together. Chosen but not tried.
- **Seeks are batched** (280 ms) so holding a button doesn't flood a slow NAS.
- **Private repo, GPL-3 licence file.** Both were Claude's choices. The licence was
  picked because common mpv/FFmpeg builds are GPL. The owner hasn't confirmed it.
- **Look:** dark blue-grey ground, cream focus, amber only for progress and "on"
  states, Figtree type, Lucide icons.

Things that failed on Qt 6.4, so they don't get reintroduced:
- `font.features` needs a newer Qt.
- `Item` has final property names such as `bottom`; don't declare your own.
- QML files in a `qml/` resource subfolder couldn't see `MpvItem`. `CMakeLists.txt`
  now aliases them into the module root.

## 5. Known bugs and open questions

### Fixed
- **Focus disappearing.** It wasn't page changes: `PlayerPage`'s 4-second hide timer was
  started by mpv's first `pause` notification, and took focus while hidden and disabled.
- **Thumbnails drawn as one flat colour**, caused by `mipmap` in `RoundedImage.qml`.

- **Side menus jumping and changing the volume** (found on the owner's PC). Rows scrolling
  under a still mouse count as hovering, so hover handlers must ask `app.pointing()`, and
  lists only follow the selection for keys and pads. `--automation` has `move:x,y`,
  `click` and `wheel:n` to test this.

- **Thumbnails missing for good, now and then.** The thumbnailer's mpv ran with `idle=no`
  and could quit before being given its file; the empty result was then cached. It now
  idles, and old empty results are tried again.

- **Pop-up questions stuck on the first answer** with keys or a pad: a ListView with
  `interactive: false` ignores arrow keys unless `keyNavigationEnabled` is set.

- **RTX Video** goes through mpv's `d3d11vpp` filter, labelled `@rtx`, which `Player`
  adds only once a film is playing: a filter that fails at the start costs the picture.
  It's removed before each file and when the window is remade, because it holds the old
  D3D11 device. Refusals by the driver only show up as mpv log messages. Qt creates its
  device without `D3D11_CREATE_DEVICE_VIDEO_SUPPORT`; if RTX or d3d11va decoding turns
  out not to work on a real card, look there first. `SETTEE_SIMULATE_RTX=1` offers it on
  any machine, to test refusal. Confirmed on the owner's
  RTX card: it starts, and the owner sees the difference.
  The NVIDIA app reports both upscaling and HDR as active when Settee asks for them.

- **Sending HDR10 metadata was tried and taken out.** `SetHDRMetaData` on Qt's swapchain
  (through the private `qrhid3d11_p.h`) was accepted by Windows but made no difference on
  the owner's TV, and Microsoft advises against it. The code is in the history: "Experiment:
  send the film's HDR10 metadata to the screen".
- **Refresh rate matching** was turned down: the owner's TV handles changes badly.

- `Hdr` decides nothing until `setWindow()`. In 0.3.0 any mode but Automatic was applied
  before the window existed, so with HDR already on Settee stayed in SDR.
- **HDR modes:** "Automatic" switches the screen for HDR films and for RTX HDR; "HDR films
  only" (`film`) goes by the film itself, and also switches back when an ordinary film
  follows an HDR one. Neither touches a screen that already had HDR on.

- **Starting a film** (`player.cpp`): it resumes from the keyframe before the saved place,
  because reaching the exact spot over a slow link meant seconds of silent decoding. RTX
  waits for the first picture. If a film has data but doesn't move for 5 s, `checkStart()`
  seeks to where it is, once, and "Slow start" in About this file says so. The owner saw
  films from the network not start until they skipped; that was never reproduced
  here, but they say it's gone with these changes.
- **Seek previews** (`seekpreview.cpp`): a second mpv with the software renderer, started the
  first time the seek bar is used. The keyframe comes first, then the exact frame if nobody
  has moved on. Web video through yt-dlp gets only the time.
  mpv leaves the fourth byte of "bgr0" undefined; it must be set to 0xff, or the picture is
  invisible in HDR, where the interface is a layer (0.3.0 and 0.3.1 did that). To see such
  faults on Linux, set `QSG_ATLAS_SIZE_LIMIT=1`. A film that can't be opened is tried 4 times.
- **Favourites** are in `settings.ini` as { uri, title, detail, icon }.
- mpv 0.42 ignores `vid=auto` when it's already auto, even if it dropped the track: go
  through `no`.
- When the player's controls hide, focus goes to `idle`. `page.forceActiveFocus()` isn't
  enough: a FocusScope hands it back to the hidden button, which eats the arrow keys.
- With the mouse, only what's under the pointer is highlighted, though focus stays put.

### Test traps
- In a container with software OpenGL, mpv 0.37 often draws nothing but black. Stock
  `mpv --vo=gpu --gpu-sw=yes` does the same, so it isn't Settee.
- mpv 0.37 can abort while thumbnailing 10-bit FFV1. HEVC and H.264 are fine.

### Smaller issues
- Launching with a file and then pressing Back goes to Home, not the file's folder.
- Linux lists every mount under `/mnt` as a USB drive.
- A bad file stops the queue instead of skipping to the next one.

### Questions for the owner
1. Is "Settee" the name to keep?
2. Are GPL-3 and a private repo right?
4. Which controller will be used, and is there a NAS or DLNA server to test with?
5. Does Linux/Steam Deck matter, or is Windows enough?

## 6. Build and run

### Linux (Ubuntu 24.04, works)
```bash
sudo apt install build-essential cmake ninja-build pkg-config libmpv-dev libsdl2-dev \
  qt6-base-dev qt6-declarative-dev qt6-declarative-private-dev qt6-shadertools-dev \
  libgl-dev qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-models qml6-module-qtqml-workerscript
cmake -S . -B build -G Ninja
ninja -C build
ctest --test-dir build --output-on-failure
./build/settee --windowed
```

### Windows
Every push builds one: the `Settee-windows-x64` download on the Actions run. By hand, in an MSYS2 **UCRT64** shell:
```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-shadertools,mpv,SDL2}
cmake -S . -B build -G Ninja
ninja -C build
./build/settee.exe --windowed
```
It runs from that shell. Shipping it also needs the Qt files (`windeployqt6`) and
every dependent DLL copied beside the exe.

### Command line
`settee [--fullscreen | --windowed] [--profile <folder>] [--add-to-steam] [files or addresses]`

It starts full screen by default. `--profile` keeps settings, history and cache in one
folder, which is good for testing. `SETTEE_MPV_LOG=<file>` writes mpv's log. An
`mpv.conf` in the `mpv` folder inside Settee's config folder is honoured.

### Driving it without a screen
The hidden `--automation` option sends key presses and saves screenshots:
```bash
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -s "-screen 0 1920x1080x24" ./build/settee --fullscreen \
  --profile /tmp/p --automation "wait:1500;Down;Select;wait:1000;shot:/tmp/a.png;quit"
```
Key names are Qt's without `Key_`. `Select`, `Back`, `Menu` and
`MediaTogglePlayPause` are what the pad sends.

## 7. Next three things, in order

The owner's TV is a Samsung UE55KS7000 (2016, 4K, sold as 1000 nits or more). HDR from a
PC needs "HDMI UHD Color" on for that HDMI port. One review says these sets need HDR10
metadata to reach full brightness, which Settee can't send yet, so compare against
another player.

The Windows build runs on the owner's PC. HDR works there: "About this
file" says it's on, and the owner says the picture looks right on the TV. The power
button's Sleep and Shut down have only been simulated (`SETTEE_SIMULATE_POWER=1`; always
set it when automating those). DLNA and network
folders with a password work there too. The owner keeps Windows in
HDR all the time, but has tried it off:
turning HDR on and off automatically works. Hardware decoding works there.

1. **Test on the owner's PC and TV**: an HDR film (does the TV report HDR, does it switch
   back?), and launching from Big Picture.
2. Walk through every page, panel and dialog in the "unconfirmed" list with `--automation`.
3. Fix what turns up.

**To release:** raise the version in `CMakeLists.txt`, write `packaging/notes/<version>.md`,
merge to main, then run the Windows workflow there with "Publish a release" ticked
(Actions > Windows > Run workflow). It tests the build and the installer (`packaging/settee.nsi`, NSIS, per user, unsigned) and then publishes both
the installer and a zip as a GitHub release, tag included.
