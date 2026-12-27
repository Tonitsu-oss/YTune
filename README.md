<p align="center"><img src="assets/banner.png" alt="YTune: YouTube Music in the PS5's own Music card"></p>

<p align="center">
  <img src="https://img.shields.io/badge/PS5_firmware-tested_on_13.20-e0203c?style=for-the-badge&labelColor=3a0a12" alt="Tested on PS5 firmware 13.20">
  <img src="https://img.shields.io/badge/status-experimental-ff5a1f?style=for-the-badge&labelColor=3a0a12" alt="Status: experimental">
  <img src="https://img.shields.io/badge/license-GPL--3.0-e0203c?style=for-the-badge&labelColor=3a0a12" alt="License: GPL-3.0">
</p>

# YTune

YouTube Music on a jailbreaked PS5, inside the console's own Music card, playing in the background over games.
YTune answers the Music card's requests with your YouTube Music playlists, and plays the songs through the console's
music service. No phone, PC or USB drive has to stay connected, and no Spotify app or account is needed.

> **Experimental.** Developed and tested on firmware 13.20. Other firmware is new in v0.3.2: users got sound and the
> Music card on 10.01, 14.00 and 14.40 with the test builds, and the player controls on 14.x are still being fixed.
> It changes running system processes: use it at your own risk.

<img src="assets/line.svg" alt="" width="100%">

## Features

- Your playlists, liked songs and albums in the Music card, up to 1500 songs each
- On the web page, the artists you subscribe to, with their albums and singles
- Play, pause, skip, seek, volume, shuffle and repeat from the console's own controls
- Song title, artist and square cover art in the PS menu
- A web page to control it from a phone or PC on the same network: `http://<PS5-IP>:5757`
- Optional: save what you play to your YouTube and YouTube Music history (off until you turn it on, see [below](#save-plays-to-your-youtube-history))
- Sign in from your phone: scan the QR code on the console and type a short code at Google

<img src="assets/line.svg" alt="" width="100%">

## Setup

### What you need

- A jailbroken PS5 that can load ELF payloads. Firmware 13.20 is the one it is tested on
- Your kernel payload (kstuff)
- An internet connection on the console, and a YouTube account
- A phone or PC, to sign in. On the same network as the PS5, it can also control the music

You do not need the Spotify app.

### 1. Get the files

| File | What it does | When to load it |
|---|---|---|
| `ytune-menu.elf` | YTune itself: the player and the Music card | Once after each console restart |
| `ytune-app.elf` | Opens the YTune page in the console's browser, then exits | Whenever you want the page |
| `YTune-app.zip` | Optional: the same as `ytune-app.elf`, as an app for the Media tab. New, not confirmed yet | Install the folder inside with your usual homebrew loader |

**With [Payload Manager](https://github.com/itsPLK/ps5-payload-manager):**

1. In **Settings**, turn on **Multiple Payload Sources**, then open **Manage Sources**. On the console it shows an
   address to open on your phone or PC.
2. Press **Add Source** and paste this URL:

   ```
   https://raw.githubusercontent.com/Tonitsu-oss/YTune/main/payloads.json
   ```

   Added the old address, with `toniesjgf-oss`? Remove it and add this one: the GitHub account has a new name.

3. Install **YTune Menu** and **YTune App** from the YTune source.

   Had **YTune Card** before v0.3.2? It is now called **YTune Menu**. Remove the old entry, and never load both.

**By hand:** download both files from the [releases](https://github.com/Tonitsu-oss/YTune/releases) and send them with
the payload loader you already use.

### 2. Start YTune

1. Save and close your game, then restart the console. Never load YTune over a copy that is already running.
2. Load kstuff.
3. Load nanoDNS (or a similar DNS payload).
4. Load `ytune-menu.elf` **once**. The PS5 menus restart, so the screen can go away for a moment. This is normal.
5. Wait for the **YTune: ready** notice before you open the Music card.

### 3. Sign in (first time only)

1. The console's browser opens a page with a QR code. If it does not, load `ytune-app.elf`.
2. Scan the code with a phone on the same network, or open `http://<PS5-IP>:5757` on a PC. To stay on the console,
   choose **Control here on the PS5**.
3. Press **Sign in to YouTube**. The page shows a Google address and a code.
4. Open that address on your phone or PC, type the code and accept with the account that has your music.
5. The button changes to **Sign out** and your playlists appear on the page.

<p align="center"><img src="assets/sign-in.png" width="300" alt="The YTune page on a phone, showing the Google address and the sign-in code (hidden here) under the Sign in to YouTube button"></p>

The sign-in is kept on the console, so you do not repeat this after a restart.

### 4. Play music

Open the **Music** card from the PS button menu, choose **YTune** and pick a playlist. You can go back to your game: the
music keeps playing. The page at `http://<PS5-IP>:5757` can also search, or play a pasted playlist link.

### Save plays to your YouTube history

Press **Save to YouTube history** on the page to turn it on. A song counts after 30 seconds, or half of a shorter one. It
stays on after a restart, and signing out turns it off. The songs go to your YouTube Music history
too, since v0.3.3. It also affects your YouTube recommendations. Experimental: confirmed on one account.

### After each restart

YTune does not start by itself. Load kstuff, nanoDNS (or a similar DNS payload) and `ytune-menu.elf` again, and wait for **YTune: ready**.

To stop the music program, press **Turn off** on the page. To remove YTune from the menus completely, restart the console.

### If something goes wrong

| What you see | What to do |
|---|---|
| **YTune is not running: load ytune-menu first** | Load `ytune-menu.elf`, wait for **YTune: ready**, then load `ytune-app.elf` |
| **another copy is already open**, **the previous session was not cleaned up** or **already running** | Restart the console and load it once |
| **install failed** or **the menus kept restarting** | Restart the console and try again. If it repeats, open an issue with your firmware version and `/data/spotify-card/log.txt` |
| **could not open the browser** | Open `http://<PS5-IP>:5757` on your phone or PC |
| The page does not open on the phone | Check that the phone is on the same network as the PS5, not on mobile data or guest Wi-Fi |
| **The PS5 could not reach YouTube or Google** (older versions only say **resolve** or **connect**) | Check the console's internet connection and DNS. If your PS5 uses nanoDNS, load it before YTune. A DNS or firewall that blocks updates may block Google too: allow `googleapis.com`, `youtube.com`, `googlevideo.com` and `ytimg.com`, and keep Sony's update servers blocked |
| The menus restart twice | Wait for **YTune: ready**. This can happen right after a console restart, and YTune recovers by itself |
| The sign-in code expired | Press **Sign in to YouTube** again for a new one |

Read the [privacy notes](#privacy-and-security) before you share a log.

<img src="assets/line.svg" alt="" width="100%">

## Privacy and security

- **The page has no password.** Anyone on your network can control the music and sign you out. Do not forward port 5757
  to the internet.
- Your YouTube session is stored on the console in `/data/ytm/auth.json`. Treat it like a password: **never share the
  `/data/ytm` folder**.
- Logs are in `/data/ytm/ytm.log` and `/data/spotify-card/`. They contain song and playlist names, playlist ids and
  searches. Read them before you attach them to an issue.
- What you play is reported to your YouTube history only if you turn that on.
- YTune talks to YouTube and Google only. It has no server of its own and collects nothing.

<img src="assets/line.svg" alt="" width="100%">

## Build

Only needed if you want to change the code. The steps are for Linux or WSL.

1. Install `clang` and `lld` 18, `g++`, `make`, `python3`, `node` and `git`.
2. Get the dependencies:

   | Variable | What it points to |
   |---|---|
   | `PS5_PAYLOAD_SDK` | the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) |
   | `YTRADIO` | a checkout of [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio) at commit `d2bd374` |
   | `FFMPEG_MIN` | FFmpeg built with miami-ytradio's `tools/build-ffmpeg.sh` (step 4) |
   | `PORTS` | a folder with the `include/` and `lib/` of PS5 builds of curl, OpenSSL, libpsl, zstd, zlib and libiconv, for example from [pacbrew](https://github.com/ps5-payload-dev/pacbrew-repo) |

3. Get YTune, and write your paths in a file called `local.env` inside it (git ignores this file):

   ```bash
   git clone https://github.com/Tonitsu-oss/YTune.git
   cd YTune
   cat > local.env <<'END'
   PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk
   YTRADIO=/path/to/miami-ytradio
   FFMPEG_MIN=/path/to/ffmpeg-min
   PORTS=/path/to/ports
   END
   ```

4. Build FFmpeg once, from the [FFmpeg 7.0.2 source](https://ffmpeg.org/releases/ffmpeg-7.0.2.tar.xz):

   ```bash
   source local.env
   git -C "$YTRADIO" checkout d2bd374
   PS5_PAYLOAD_SDK="$PS5_PAYLOAD_SDK" FFMPEG_MIN="$FFMPEG_MIN" FFMPEG_SRC=/path/to/ffmpeg-7.0.2 \
     bash "$YTRADIO/tools/build-ffmpeg.sh"
   ```

5. Run `bash compile.sh`. It runs the tests first and writes `ytune-menu.elf` and `ytune-app.elf` to `dist/`.

<img src="assets/line.svg" alt="" width="100%">

## How it is organised

- `app/`: the player, the web page and the YouTube library
- `card/`: the code that enters the PS5 menus (`payload/`) and the script that runs in the Music card (`js/spcard.js`)
- `transport/`: the audio engine
- `tests/`: run on every build

<img src="assets/line.svg" alt="" width="100%">

## Credits

- [librespot-ps5](https://github.com/stupiditytries/librespot-ps5): the audio engine (GPL-3.0-or-later)
- [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio): YouTube access and decoding; `app/source_retry.cpp`
  is based on it (GPL-3.0)
- [ps5-spotify-card](https://github.com/Maksio2019/ps5-spotify-card) by Maksio2019: the Music card hook (MIT)
- [ps5-discord-ng](https://github.com/geodox/ps5-discord-ng) by geodox: process attach and hook discovery (MIT)
- [ps5-native-app-boilerplate](https://github.com/BlackBearRevived/ps5-native-app-boilerplate) by BlackBearReloaded: the
  base and the clean-room libc of the app in `YTune-app.zip` (GPL-3.0). Its source is `YTune-app-source.zip` in the release
- [shsrv](https://github.com/ps5-payload-dev/shsrv) by John Törnblom: the ELF loader (GPL-3.0-or-later)

<img src="assets/line.svg" alt="" width="100%">

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Parts under other licenses keep their notices.

YTune is a personal project, not affiliated with Google, YouTube, Sony or Spotify. Their names and trademarks belong to
them. No Sony code is included. You are responsible for following YouTube's terms of service.
