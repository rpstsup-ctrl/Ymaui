<p align="right"><a href="README.md">Русский</a> · <strong>English</strong></p>

<p align="center"><img src="assets/icons/app.png" width="112" alt="Ymaui"></p>

# Ymaui

**Version 0.5.0.** An unofficial open-source music client for Windows, inspired by
Yandex Music: C++20, Direct3D 11, XAudio2, and Media Foundation. A single native
process, with no Electron or browser shell. The project is not affiliated with Yandex
and is not an official client.

Repository: [rpstsup-ctrl/Ymaui](https://github.com/rpstsup-ctrl/Ymaui)

<p align="center">
  <a href="https://github.com/rpstsup-ctrl/Ymaui/releases"><img alt="Release" src="https://img.shields.io/github/v/release/rpstsup-ctrl/Ymaui?style=flat-square&amp;color=ffe500&amp;label=release"></a>
  <img alt="Windows 10/11" src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square&amp;logo=windows&amp;logoColor=white">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&amp;logo=cplusplus&amp;logoColor=white">
  <a href="LICENSE"><img alt="MIT" src="https://img.shields.io/badge/license-MIT-2ea44f?style=flat-square"></a>
</p>

## Resource usage

Measurements for 0.4.0 were taken at idle.

| | Ymaui 0.4.0 | Yandex Music |
|---|---:|---:|
| Memory | ~32 MB | ~704 MB |
| CPU | ~0.6% | ~2.8% |

In 0.5.0, the background blur buffers were reduced from about 10.4 MB to 1.9 MB for a
1440×900 window, lowering video memory usage.

## Installation

Open Command Prompt (`cmd`) and paste one command:

```bat
curl.exe -fsSL --ssl-no-revoke "https://raw.githubusercontent.com/rpstsup-ctrl/Ymaui/main/Install.bat?v=3" -o "%TEMP%\Ymaui-Install.bat" && "%TEMP%\Ymaui-Install.bat"
```

`Install.bat` finds the latest stable release itself, downloads the archive and the
SHA-256 file, verifies the checksum, installs Ymaui to `%LOCALAPPDATA%\Programs\Ymaui`
without administrator rights, creates a **Ymaui** shortcut in the Start menu, and
launches the app. Windows 10 1803 or later and an internet connection are required.
Close any running Ymaui before installing.

The command stays the same from version to version: the installer always fetches the
latest stable release. The installer source is in the repository root:
[Install.bat](Install.bat).

### Manual install from the archive

1. Download the required `Ymaui-*-win64.zip` from
   [Releases](https://github.com/rpstsup-ctrl/Ymaui/releases).
2. Extract the archive completely.
3. Run `Ymaui.exe`.

Administrator rights and additional programs are not required. You do not need to
build the app from source to run it either.

On first launch with no saved session, a sign-in window opens: you can sign in with a
code, paste an OAuth token, or import the login from the installed Yandex Music app.
Without signing in, the catalog and playback are unavailable.

### SmartScreen warning

Builds are not signed with a publisher certificate, so Windows Defender SmartScreen may
show "Windows protected your PC". This is a normal warning for new unsigned programs,
not a sign of a virus. Download the installer and archive only from this repository; if
you like, verify the SHA-256 from the `.sha256` file and click
"More info → Run anyway".

This window can only be fully removed with a trusted code signature and a reputation
with Microsoft; the certificate is not included in the repository.

## Screenshots

<p align="center">
  <img src="docs/screenshots/my-wave-05.webp" width="80%" alt="My Wave">
</p>
<p align="center">
  <img src="docs/screenshots/my-wave-source-05.webp" width="80%" alt="My Wave: source “Весёлое”">
</p>
<p align="center">
  <img src="docs/screenshots/my-wave-settings-05.webp" width="80%" alt="Wave settings">
</p>

<details>
<summary>Additional screenshots</summary>

<p align="center">
  <img src="docs/screenshots/search-05.webp" width="80%" alt="Track search">
</p>
<p align="center">
  <img src="docs/screenshots/playlists-05.webp" width="80%" alt="Playlists">
</p>
<p align="center">
  <img src="docs/screenshots/player-05.webp" width="80%" alt="Expanded player">
</p>

</details>

## Features

- **Yandex Music-like styling:** a dark interface with a yellow accent; glass menus,
  popovers, and dialogs with true Gaussian background blur, icons in menu items, and no
  drop shadows; rounded buttons and player controls. The backgrounds of "Liked",
  playlists, Collection, and Settings are flat; Settings have no blur, and their selected
  states are neutral, without yellow.
- **Yandex Music account sign-in:** sign-in with a code in the browser (the code can be
  copied with the button next to it or with `Ctrl+C`), pasting an OAuth token,
  importing the login of the installed app, or the `YANDEX_MUSIC_TOKEN` environment
  variable. The token is not written to logs and does not get into the repository; on
  disk it is stored encrypted via Windows DPAPI.
- **Windows SMTC (System Media Transport Controls):** the title and artist of the
  current track, its status, and its position are visible in the Windows system
  overlay; play/pause, next, and previous track work from there as well.
- **Discord RPC:** shows the track title, artist, and time in your Discord profile while
  Discord for Windows is running. Enabled by default; you can point it at your own
  Discord application — see [Discord RPC](#discord-rpc).
- **Smooth track transitions and even volume:** the old track fades out briefly and the
  new one fades in (crossfade); volume is leveled by RMS with peak limiting.
- **Minimize and tray:** a normal minimize sends the window to the taskbar, while the
  close button hides Ymaui in the notification area. Clicking the icon opens a compact
  gray panel: three small white Previous, Play/Pause, and Next icons, with "Open" and
  "Exit" below. Double-clicking the icon brings the window back. You can quit completely
  with the "Exit" button in this panel. If Windows does not allow the icon to be
  created, closing asks whether to close the app. While the window is hidden in the tray,
  Direct3D resources are released and recreated on return together with the covers.
  Launching again from a shortcut or the taskbar does not open a second copy; it shows the
  already running window, including when it is hidden in the tray.
- **My Wave** via official Rotor sessions: `rotor/session/new`, `tracks`, and the
  `trackStarted`, `trackFinished`, `skip`, `like`, and `unlike` feedbacks (plus
  `dislike`/`undislike` from the track menu). The queue is replenished in advance.
  Below the heading is a wave source badge with cover art and an ×: the selected
  preset, track, or playlist is visible in it, and the × resets the source.
- **Recommendation settings** on the official seeds from `rotor/wave/settings`:
  activity, character, mood, and language. The "…" button in the wave controls and the
  "Customize wave" entry in Settings open the same panel.
- **Track search in the left sidebar.** Searches all of Yandex Music through the
  official `/search` endpoint and at the same time searches the loaded tracks. Results
  open in a dropdown over any screen; a click queues them in "Now from search".
- **Playlists:** the "Add" button in "Collection" opens a choice of "Playlist / Wave".
  Immediately after "Add" comes "Liked", then your playlists, then liked playlists owned
  by other people, then wave presets. Your own playlists can be created, renamed, and
  deleted (including via right-click on a card), tracks can be added and removed, and
  likes and dislikes can be set. In your own account playlists, tracks are dragged by
  the row: on hover, the same three-bar handle as on pinned items appears on the left,
  and the new order is saved to Yandex. "Liked" has no drag-and-drop. In the "Add to
  playlist" menu, each playlist shows its cover and name; a long list scrolls with the
  mouse wheel without a scrollbar. Covers are fetched from Yandex by `kind` (including
  mosaic covers via `itemsUri`) and do not get mixed up after the list changes.
  Liked playlists owned by other people are read-only: you can listen to them, pin them,
  and remove the like with confirmation, but you cannot rename or delete them, or change
  their track list or order. The playlists page switches between a tile grid and a list
  with a smooth animation; the choice is remembered between launches. In list view the
  rows are flat, with no cards or outlines at rest; a faint background and outline
  appear on hover, and every row has a right arrow.
- **Wave presets:** the wizard in the center is styled as a full settings panel:
  character tiles, round moods, and centered headings and buttons. The color of the
  round gradient cover from the "Wave color" palette is picked by clicking a circle;
  "Back" returns to the playlists. A preset starts My Wave with these settings, is
  stored locally, and can be renamed via right-click.
- **Pinned items in the sidebar:** "Liked" and playlists are pinned via right-click on
  a card, tracks via "…" and the cover menu on My Wave, and wave presets via
  right-click. The pin on the left unpins an item; rows appear and disappear smoothly,
  the list scrolls smoothly without a scrollbar, and it persists between launches.
  Pinned rows can be dragged; the default order is "Liked", playlists, waves, tracks,
  and a custom order is saved. Clicking a pinned playlist or "Liked" plays the tracks
  in order without opening the page; clicking a wave preset starts a wave with its
  settings. When the expanded player opens, pinned rows stay in place until the sliding
  panel covers them.
- **Track menu** opens with the "…" button in lists, the mini player, and the expanded
  player, and by right-clicking the large cover of the current track on the wave. The
  items are ordered: "Add to playlist", "Pin"/"Unpin", then "My Wave by track", "Repeat
  track", and "Dislike". On your own playlist page there is also "Remove from playlist";
  liked playlists owned by other people do not have that item. A like is set with a heart.
  Row menus open to the left of the "…" button at the row level, menus on My Wave open
  near the click, and the "…" menu in a playlist header opens below its button.
- **Wave appearance:** an animated ASCII wave, colors from the track's `hue`/`energy` and
  the account's `userCollectionHue`, sound reactivity (RMS over PCM, attack/release
  smoothing); pause switches the wave to a gray muted mode. The "My Wave" heading follows
  the same palette: in "Auto" mode it follows the track and collection, and with a fixed
  "Wave color" it follows the selected hue. In the "Appearance" settings you can turn the
  startup ASCII splash ("Appearance animation"), the cover appearance animation, and wave
  vibration on or off, and choose the wave color. With the animation off, the cover changes
  with a smooth crossfade. There is also a "Brightness" slider (0–100, default 100): it
  changes the brightness of the whole app interface, not the Windows monitor; the value is
  saved between launches. Zero gives the minimum visible brightness, roughly the previous
  5%.
- **Smooth animations:** the search dropdown, the track and playlist menus, context
  menus, the "Add" window, and the wave wizard appear and close smoothly (when closing
  they dissolve in place instead of sliding down); pinned rows appear and disappear
  smoothly, the volume panel appears and disappears smoothly, and deleted wave and
  playlist cards shrink and dissolve; removing a track from your playlist immediately
  removes the row — it fades out smoothly while the rows below slide up (on error the list
  is reloaded from the server). Returning from
  "Collection" to "My Wave" comes with a smooth screen reveal, and clearing the search
  with the × fades out the text, the ×, and the results. The sign-in window appears
  and closes smoothly, including after "Change token" and "Cancel".
- **Updates:** on launch the app checks the latest stable GitHub release (pre-releases
  are not offered). If it is newer than
  the installed version, an "Update" button appears in the bottom-right corner: the
  archive is downloaded, verified against the SHA-256 from the release, the files are
  replaced, and the app restarts in the new version. The general settings show the
  current version, and a "Check for updates" button and its result are available.
  Write access to the app folder is required; otherwise install the new release via
  `Install.bat` or manually. The session, created waves, pinned items, and their order
  are stored separately in `%LOCALAPPDATA%\Ymaui` and are not affected by updates.
- **ASCII splash screen at launch** (about 1.9 s): a black start, characters gather
  into a wave, then the yellow `Ymaui` lettering appears smoothly. The animation can be
  disabled in Settings.
- **Account library and "Liked" filters:** collection, "Liked", playlists, likes, and
  dislikes. Lists refresh when you return to the section; "Liked" is re-read about every
  6 seconds. A like from the app appears in the list immediately and rolls back on error.
  Above the "Liked" list there are filters: "Всё", "Бодрое", "Электроника", "Рэп и
  хип-хоп", "Весёлое", "Танцевальная", "Поп", "Грустное". Their names and track lists are
  requested from Yandex via `POST /filters/tracks`. The selected filter narrows the list,
  search, and Listen/shuffle/download actions, and the selected chip is kept when the
  library refreshes. "Всё" and up to seven categories with at least eight tracks each are
  shown; when the server is unavailable, "Всё" remains.
- **Player:** full playback with an account (including UGC), a mini player, seeking,
  volume, shuffle, media keys, and the `Space`, `←`, `→`, `↑`, `↓` hotkeys. The
  mini-player seek bar has a larger hit area, a knob, and the remaining time on the right.
  Clicking the cover on My Wave or in the mini player opens the expanded player; clicking
  a track in a list no longer opens it. The expanded player has a cover-derived background,
  the cover, title and artist, elapsed and total time under the progress bar, seeking,
  repeat, like, the track menu, and track switching; it has no volume button — volume is
  still available in the My Wave controls. It opens and closes smoothly; when the track
  changes, the cover uses the reveal animation or a crossfade and the background color
  transitions smoothly. Toast notifications in the expanded player are centered across the
  whole window.
- **Streaming audio and cache:** Media Foundation decodes the MP3 in chunks during
  playback; the full PCM is never written to disk. The MP3 cache in
  `%LOCALAPPDATA%\Ymaui\cache` is capped at 512 MiB: least recently used files are
  removed, and temporary files from interrupted downloads and older versions are cleaned
  on launch. RMS volume leveling and wave reactivity are preserved.

## Discord RPC

RPC is enabled by default and uses the **Ymaui** Discord application (Application ID
`1587798577948917804`). While Discord for Windows is running, your profile shows the
track title, artist, position, and duration. If Discord is not running, RPC is inactive
and does not affect playback.

To use your own Discord application, override the Application ID (digits only,
10–32 characters). Sources in priority order:

1. the `YMAUI_DISCORD_CLIENT_ID` environment variable;
2. the `discord_client_id.txt` file next to `Ymaui.exe`;
3. the file `%LOCALAPPDATA%\Ymaui\discord_client_id.txt`.

No app verification or Discord approval is needed. The application's name, description,
tags, and icon are set in the
[Discord Developer Portal](https://discord.com/developers/applications). Ymaui connects
only to a locally running Discord over a named pipe and sends the track title, artist,
position, and duration; the Yandex token is not sent.

## Sign-in and session storage

1. **Sign in with code**: the app shows a code and opens `https://ya.ru/device` in the
   browser. The code can be copied with the "Copy" button next to it or with `Ctrl+C`.
   Enter the code in your Yandex account and confirm sign-in; after that Ymaui gets the
   token itself and completes the sign-in. The code is valid for a limited time; you
   can request a new one if needed.
2. **Paste token**: copy the OAuth token starting with `y0_` and click the button or
   press `Ctrl+V` in the sign-in window.
3. **Import login from Yandex Music**: if the official client is installed on this PC,
   the button takes its current session and verifies it through the API.
4. **`YANDEX_MUSIC_TOKEN`**: set the environment variable before launch. On first
   launch the token is saved in the encrypted storage.

The session is stored in `%LOCALAPPDATA%\Ymaui\session.dat` (DPAPI, current Windows
user only); if the directory is unavailable, it is stored in `.ymaui-cache\session.dat`
next to the `exe`. You can remove the saved login by deleting this file. A saved login
from earlier versions is migrated automatically.

The token grants access to the account, so never share it with anyone. It does not get
into git, logs, or the command line: the search request passes it to the system
`curl.exe` through stdin.

## Building from source

Nothing needs to be built to run the app; installing via `Install.bat` or using the
ready-made archive from Releases is enough.

<details>
<summary>Commands for developers</summary>

Windows 10/11 x64, PowerShell 5.1+, and Zig 0.17.1 are required. A convenient way to
install Zig:

```powershell
pip install ziglang==0.17.1
```

If Zig is already installed, it is enough for `zig` to be in `PATH` or in the `ZIG`
variable.

```powershell
.\build.ps1                 # release build: dist\Ymaui.exe
.\build.ps1 -Console        # debug build with a console: dist\Ymaui-dev.exe
.\build.ps1 -Package        # release + archive release\Ymaui-<version>-win64.zip and .sha256
.\dist\Ymaui.exe --selftest # quick check without starting the UI
```

`-Package` creates an archive with `Ymaui.exe`, the `assets` folder, `README.md`,
`README.en.md`, `LICENSE`, `THIRD_PARTY_NOTICES.md`, `THIRD_PARTY_NOTICES.en.md`,
`CHANGELOG.md`, `CHANGELOG.en.md`, `CONTRIBUTING.md`, `CONTRIBUTING.en.md`,
`SECURITY.md`, `SECURITY.en.md`, `VERSION`, `Install.bat`, and `docs/screenshots`
for the README.
The build copies `assets` into `dist\assets` from scratch every time, so old files do
not accumulate.
The `src/Ymaui.rc` resources embed the app icon in the exe and version 0.5.0 in its
file properties.

The release archive is attached to the GitHub Release. Code signing requires a trusted
publisher certificate and a separate signing step; the repository has no certificate.

</details>

## Project structure

```text
src/                 C++20: app, UI, sound, rendering, shaders, catalog
src/smtc.*           Windows system media player integration
src/discord_rpc.*    local Discord RPC
assets/fonts/        UI fonts (third-party, see THIRD_PARTY_NOTICES.md)
assets/icons/        icons, app.png/app.ico, and the Ymaui lettering
assets/covers/       only the standard "Liked" cover (liked.jpg)
src/Ymaui.rc         exe resources: app icon and version 0.5.0
Install.bat          installer: release, SHA-256, Start menu shortcut
build.ps1            build, packaging, and version
README.md            Russian documentation (default)
*.en.md              English documentation, including this file
CHANGELOG.md         version history
docs/screenshots/    screenshots for the README
VERSION              current version (0.5.0)
```

Album and track covers, except for the standard "Liked" cover
(`assets/covers/liked.jpg`), are not included in the repository: for a signed-in
account they are downloaded from Yandex Music into the local `.ymaui-cache/live` cache;
until a cover is loaded, procedural graphics are shown.

## What connects to Yandex Music

- code sign-in: `POST https://oauth.yandex.ru/device/code` and
  `POST https://oauth.yandex.ru/token`;
- `POST /rotor/session/new`, `POST /rotor/session/{id}/tracks`,
  `POST /rotor/session/{id}/feedbacks/`;
- `GET /rotor/wave/settings`, `GET /rotor/station/user:onyourwave/info`;
- `GET /account/status`, `GET /users/{uid}/likes/tracks`, `GET /tracks?track-ids=…`;
- "Liked" filters: `POST /filters/tracks` with the liked track IDs;
- `GET /users/{uid}/playlists/list`, `GET /users/{uid}/playlists/{kind}`;
- `GET /search?text=…&type=track&page=0&nocorrect=false`;
- like and unlike: `/users/{uid}/likes/tracks/…`;
- liked playlists: `GET /users/{uid}/likes/playlists`;
- removing a like from a playlist: `POST /users/{uid}/likes/playlists/remove`;
- dislike and undislike: `/users/{uid}/dislikes/tracks/…`;
- creating a playlist `POST /users/{uid}/playlists/create`, renaming
  `POST /users/{uid}/playlists/{kind}/name`, deleting `POST .../delete`;
- changing the track list and order via `POST .../change-relative` (form-urlencoded
  `diff` + `revision`);
- `download-info` and audio links for full playback;
- track and playlist covers.

Names, metadata, audio, recommendations, and covers belong to their rights holders.

## Limitations

- Uploading a custom playlist cover is not implemented yet.
- The Windows system overlay shows the track title, artist, status, and position; the
  track cover and seeking from the overlay itself are not supported yet.
- Discord RPC shows a status only while Discord for Windows is running.
- The tray works through the standard `Shell_NotifyIcon`. If Windows does not let the
  icon be created, closing asks whether to close the app. A normal minimize always
  goes to the taskbar. Third-party taskbar replacements must support Windows
  notification area icons.
- Auto-update replaces files in the folder `Ymaui.exe` was launched from; with an
  `Install.bat` installation this is `%LOCALAPPDATA%\Programs\Ymaui`, which is writable.
  If the folder is read-only, install the new release via `Install.bat` or manually.
- For "Liked", "Всё" and up to seven server-provided filters are shown, each with at least
  eight tracks. If the filters server is unavailable, only "Всё" and search remain.
- Search in Yandex Music returns the first 20 tracks, with no loading of further pages.
- The audio cache is stored in `%LOCALAPPDATA%\Ymaui\cache` and capped at 512 MiB; least
  recently used MP3 files are removed. If the directory is not writable, the app uses
  `.ymaui-cache` next to the `exe`.
- `WinHTTP`/Schannel receives a 403 page from Yandex's protection on `/search`, so the
  request is made by the system `%SystemRoot%\System32\curl.exe` (included in Windows
  10 1803+). The token is passed via stdin, not via the command line. For this request,
  certificate revocation checking is disabled (`--ssl-no-revoke`); otherwise it hangs
  on some networks. Without `curl.exe`, search works only over loaded tracks.
- UI text is not selectable with the mouse: the interface is drawn by its own engine.
  For the sign-in code there is a "Copy" button.
- Physical Fn keys have not been tested; media keys were verified via window messages.
- The interface is currently only in Russian.

## Security

- The OAuth token is not committed to the repository; see `.gitignore` and
  `SECURITY.md`.
- The app has no telemetry and no servers of its own. Network requests go to the Yandex
  Music API and CDN, Yandex OAuth (during code sign-in), and GitHub (update checks and
  installation); search uses the system `curl.exe`. The Yandex Music token is not sent
  to GitHub, and the release archive is verified against the SHA-256 from the same
  release.
- Code sign-in uses the OAuth device flow: requests go to `oauth.yandex.ru`, and the
  resulting token is stored via Windows DPAPI.
- Discord RPC connects only to a locally running Discord over a named pipe and sends
  the track title, artist, position, and duration; the Yandex token is not sent. SMTC
  is a local Windows API and makes no network requests.
- The cover cache and the encrypted session are stored locally and are not included in
  the release archive.
- Report vulnerabilities through GitHub Security Advisories; details are in
  [SECURITY.en.md](SECURITY.en.md).

## Authors

- **Developer:** [rpstsup-ctrl](https://github.com/rpstsup-ctrl)

## License and third-party materials

The source code is distributed under the MIT License; see [LICENSE](LICENSE).
Third-party materials are described in
[THIRD_PARTY_NOTICES.en.md](THIRD_PARTY_NOTICES.en.md). The YS fonts, icons, and the
standard "Liked" cover from Yandex Music are not covered by MIT and belong to their
rights holders; replace them or obtain permission before public distribution. Other
covers are not included in the repository. The yellow `Ymaui` lettering is the
project's mark.

Version history is in [CHANGELOG.en.md](CHANGELOG.en.md). Contributions are covered in
[CONTRIBUTING.en.md](CONTRIBUTING.en.md).
