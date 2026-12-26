<p align="center"><img src="assets/banner.png" alt="YTune: YouTube Music in the PS5's own Music card"></p>

<p align="center">
  <img src="https://img.shields.io/badge/PS5_firmware-13.20-e0203c?style=for-the-badge&labelColor=3a0a12" alt="PS5 firmware 13.20">
  <img src="https://img.shields.io/badge/status-experimental-ff5a1f?style=for-the-badge&labelColor=3a0a12" alt="Status: experimental">
  <img src="https://img.shields.io/badge/license-GPL--3.0-e0203c?style=for-the-badge&labelColor=3a0a12" alt="License: GPL-3.0">
</p>

# YTune

YouTube Music on a jailbreaked PS5, inside the console's own Music card, playing in the background over games.

YTune answers the Music card's requests with your YouTube Music playlists, and plays the songs through the console's
music service. No phone, PC or USB drive has to stay connected, and no Spotify app or account is needed.

> **Experimental.** Tested on one console, firmware 13.20 only. Its hooks and offsets are for that firmware.
> It changes running system processes: use it at your own risk.
> The features below are confirmed on that console. The code here is a cleaned-up version of that build: it passes the
> tests, but this exact version, also the one in the v0.1.0 download, has not run on a console yet.

<img src="assets/line.svg" alt="" width="100%">

## Features

- Your playlists, liked songs and albums in the Music card, up to 1500 songs each
- Play, pause, skip, seek, volume, shuffle and repeat from the console's own controls
- Song title, artist and square cover art in the PS menu
- A web page to control it from a phone or PC on the same network: `http://<PS5-IP>:5757`
- Sign in by QR code, on the console

<img src="assets/line.svg" alt="" width="100%">

## Use

You need a PS5 that can load ELF payloads. Get `ytune-card.elf` and `ytune-app.elf` from the
[releases](https://github.com/toniesjgf-oss/ytune/releases), or add this source in [Payload Manager](https://github.com/itsPLK/ps5-payload-manager)
to install them from there:

```
https://raw.githubusercontent.com/toniesjgf-oss/ytune/main/payloads.json
```

1. Restart the console. Never load YTune over a copy that is already running.
2. Load your kernel payload (kstuff), then `ytune-card.elf`. The menus restart once.
3. Wait for the "YTune: ready" notice, then load `ytune-app.elf` to open the page and sign in.

<img src="assets/line.svg" alt="" width="100%">

## Privacy and security

- **The page has no password.** Anyone on your network can control the music and sign you out. Do not forward port 5757
  to the internet.
- Your YouTube session is stored on the console in `/data/ytm/auth.json`. Treat it like a password: **never share the
  `/data/ytm` folder**.
- Logs are in `/data/ytm/ytm.log` and `/data/spotify-card/`. They contain song and playlist names, playlist ids and
  searches. Read them before you attach them to an issue.
- YTune talks to YouTube and Google only. It has no server of its own and collects nothing.

<img src="assets/line.svg" alt="" width="100%">

## Build

On Linux or WSL, with `clang`/`lld` 18, `g++`, `python3` and `node`:

| Variable | What it points to |
|---|---|
| `PS5_PAYLOAD_SDK` | the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) |
| `YTRADIO` | a checkout of [miami-ytradio](https://github.com/tepaseointenso/miami-ytradio) at commit `d2bd374` |
| `FFMPEG_MIN` | FFmpeg built with miami-ytradio's `tools/build-ffmpeg.sh` |
| `PORTS` | PS5 builds of curl, OpenSSL, libpsl, zstd, zlib and libiconv, for example from [pacbrew](https://github.com/ps5-payload-dev/pacbrew-repo) |

Set them in the environment or in a `local.env` file, then run `bash compile.sh`. It runs the tests first and writes
both files to `dist/`.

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
- [shsrv](https://github.com/ps5-payload-dev/shsrv) by John Törnblom: the ELF loader (GPL-3.0-or-later)

<img src="assets/line.svg" alt="" width="100%">

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Parts under other licenses keep their notices.

YTune is a personal project, not affiliated with Google, YouTube, Sony or Spotify. Their names and trademarks belong to
them. No Sony code is included. You are responsible for following YouTube's terms of service.
