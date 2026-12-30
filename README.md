# Settee

A media player for the TV, for Windows PCs in the living room. It works from the sofa with
a controller, and just as well with a keyboard or mouse.

![The home screen, with films to continue watching](docs/home.png)

![Playing a film with the options menu open](docs/player.png)

## Install

Download the newest version from [Releases](https://github.com/paulkarnowski-spec/settee/releases/latest):

- **`Settee-…-setup.exe`** installs it for your account, with no administrator needed.
- **`Settee-…-windows-x64.zip`** runs without installing. Unzip it and open `settee.exe`.

Settee isn't signed, so Windows may say it's from an unknown publisher. Choose **More info**,
then **Run anyway**. To upgrade, run the newer installer; your settings and watch history stay.

## What it does

- Plays films, music and pictures from the computer, network folders and DLNA media servers
- Favourite folders on the home screen: open a folder's options and add it
- Pictures of the film above the seek bar as you move along it
- HDR10 output. It switches Windows' HDR on for HDR films, and off again afterwards
- NVIDIA RTX Video upscaling, and RTX HDR for ordinary video (off by default)
- Subtitles, audio tracks, chapters, playback speed and picture options
- Continue watching, with thumbnails
- Quit, sleep or shut down from the home screen
- Adds itself to Steam, to open from Big Picture

Playback is by [mpv](https://mpv.io).

## Controls

| | Controller | Keyboard |
|---|---|---|
| Move, or skip while watching | D-pad or left stick | Arrow keys |
| Select | A | Enter |
| Back | B | Esc |
| Options | Y or Menu | F10 |
| Play or pause | X | Space |
| Back or forward a minute | LT / RT | |
| Previous or next file | LB / RB | P / N |
| Previous or next chapter | | Page Up / Page Down |
| Volume | Right stick up or down | + / − |
| Mute | Press the right stick | M |
| Show or hide the controls | View | I |
| Subtitles, audio | | S, A |
| Slower, faster | | [ , ] |
| Full screen | | F11 |

With a mouse, the wheel changes the volume while a film plays.

## HDR

Turn on HDR for the TV's HDMI port first (Samsung calls it HDMI UHD Color). While an HDR film
plays full screen, **Options → About this file** says whether HDR is on, and if not, why.
Settings has a brightness limit if highlights look wrong.

## RTX Video

With an NVIDIA RTX card, Settings has two switches under Screen, also in the options menu
while a film plays:

- **RTX upscaling** sharpens video that is smaller than the screen. HDR video is left alone.
- **RTX HDR** turns ordinary video into HDR, switching the TV to HDR for the film.
  To switch the TV only for films that are HDR themselves, set **HDR** to **HDR films only**.

Turn on RTX video enhancement in the NVIDIA app as well: Settee can only ask, and the driver
decides. **Options → About this file** says what was asked for, and whether it was refused.

## Known limits

- Dolby Vision profile 5 films show wrong colours. Other profiles play as HDR10.
- HDR10 metadata isn't sent to the TV, so some TVs may not reach their full brightness.
- HDR output is for Windows only. On Linux, HDR films are converted for an ordinary screen.

## Build it

On Windows, in an [MSYS2](https://www.msys2.org) **UCRT64** shell:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-shadertools,mpv,SDL2}
cmake -S . -B build -G Ninja
ninja -C build
./build/settee.exe --windowed
```

It needs Qt 6.8 and mpv 0.42 or later on Windows. [HANDOFF.md](HANDOFF.md) covers Linux, how the
code is laid out, testing and making a release.

## Licence

[GPL-3.0](LICENSE). The Windows downloads include other free software, listed with its licences
in the `licenses` folder.
