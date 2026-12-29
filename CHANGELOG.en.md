<p align="right"><a href="CHANGELOG.md">Русский</a> · <strong>English</strong></p>

# Changelog

## 0.3.1 — 32 MB RAM, smooth background wave, and regular minimizing

### Fixed

- Regular window minimizing now sends Ymaui to the taskbar, like other applications.
  The app hides to the tray only via the close button; the "Close" item in the tray
  panel still exits.

### Changed

- Playback memory: ~29 MB idle, ~32 MB with a track playing (private working set).
  Decoded PCM is no longer kept entirely in RAM: it is written to a temporary file in
  `%LOCALAPPDATA%\Ymaui\cache`, played through a memory-mapped view, and deleted after
  switching tracks or exiting. In 0.3, memory use on a long track reached ~81 MB.
- A visible window without focus renders the wave at 60 FPS instead of 10. In the active
  window and in the tray, the rate is the same as before.
- CPU in a visible inactive window: ~0.4–0.6% of total CPU on 16 threads (in 0.3 —
  about 0.06%). The increase comes from 60 FPS in the background instead of 10. The
  frame rate in the active window did not change.
- The font atlas is more tightly packed without changing font sizes.
- The version in settings and file properties is `0.3.1`. Auto-update from 0.3 and
  pre-release builds will offer 0.3.1: the version number is newer than 0.3, and the
  stable version is newer than 0.3.1-beta.1.
- The app name shows the version: the window title and tray tooltip are
  "Ymaui 0.3.1", and the exe properties show the version and a description with 0.3.1.
- Documentation and release descriptions are now available in English. Russian remains
  the default, with a language switch at the top of the files and descriptions.
- The rendering engine remains Direct3D 11.

### Limitations

- The full PCM of the current track is temporarily written to disk in
  `%LOCALAPPDATA%\Ymaui\cache` (~20–50 MB per track) and deleted after switching or
  exiting.
- Discord RPC remains an experimental feature and is not enabled without an Application
  ID.

## 0.3 — SMTC, Discord RPC, smooth audio, and tray

### Added

- Windows SMTC: the title and artist of the current track, status and position in the
  Windows system overlay, and play/pause, next, and previous track controls.
- Discord RPC (experimental): a "listening" status with the track title, artist, and
  time. Enabled after specifying an Application ID (the `discord_client_id.txt` file
  next to `Ymaui.exe`, in `%LOCALAPPDATA%\Ymaui`, or the `YMAUI_DISCORD_CLIENT_ID`
  environment variable).
- Crossfade when switching tracks: the old audio fades out and the new audio fades in.
  Volume is leveled by RMS with peak limiting.
- Minimizing to the tray with a compact control panel: previous track, play/pause,
  next, "Open", and "Close". Double-clicking the icon restores the window.
- Signing in to Yandex Music with a code: the app shows the code, opens `ya.ru/device`
  in the browser, and obtains the token itself after confirmation.
- A "Copy" button next to the sign-in code and copying the code with `Ctrl+C`.
- Smooth appearance and closing of the sign-in window, including after "Change token"
  and "Cancel".
- Playlist covers in the "Add to playlist" menu; a long list scrolls with the mouse
  wheel without a scrollbar.
- The "Cover appearance animation" setting in the "Appearance" section: when enabled,
  the cover appears from top to bottom; when disabled, it changes smoothly via
  crossfade.
- `Install.bat`: installation of the latest release with a single command from `cmd`,
  SHA-256 verification, installation to `%LOCALAPPDATA%\Programs\Ymaui` without
  administrator rights, a Start menu shortcut, and launching the app. The README now
  describes this installation method first, with the manual archive below.

### Changed

- The app is built with the WinRT system libraries for SMTC; the `src/smtc.*` and
  `src/discord_rpc.*` sources are included in the repository.
- Volume normalization takes RMS and peak into account so tracks sound more even, but
  without clipping.
- The main loop does not reduce the update rate during audio fade-out, including when
  the window is hidden in the tray.
- The window close button hides Ymaui in the tray; to exit completely, use the "Close"
  button in the tray panel. If the icon could not be created, closing exits the app.
- The tray panel has been redrawn: the previous/next and play/pause buttons are more
  compact, and "Open" and "Close" are arranged vertically, one below the other.
- Dragging tracks in the account's custom playlists now works like pinned rows: a
  three-line handle appears on hover, the whole row can be dragged, and rows shift
  smoothly to follow the dragged one. The new order is saved via `change-relative`.
  There is no dragging in "Liked".
- Auto-update does not touch `%LOCALAPPDATA%\Ymaui`: `session.dat`, `waves.dat`,
  `pins.dat`, and `pin_order.dat` are preserved. The 0.2 format is read in 0.3; verified
  on a copy of the data.
- The startup ASCII splash screen and the "Appearance animation" toggle are preserved;
  the wave source badge again shows the selected source and is reset by the ×. Along
  with it, the "My Wave: …" and "My Wave by track: …" pop-up toasts that overlapped it
  have been removed.

### Removed

- Demo mode and sign-in without an account: without signing in, the catalog and
  playback are unavailable. The built-in demo playlists and the set of likes have been
  removed.
- Pop-up toasts that duplicated the wave source badge.

### Limitations

- SMTC displays metadata and time but does not load the track cover and does not accept
  seeking from the system overlay.
- Discord RPC is an experimental feature; it is inactive without an Application ID, and
  a running Discord is required for the status.
- Sign-in with a code requires a browser for confirmation.
- Track dragging works only in the account's custom playlists.
- Interface text cannot be selected with the mouse (the interface is drawn by its own
  engine); there is a copy button for the sign-in code.

## 0.2 — pinned items, wave presets, animations, and updates

### Added

- Pinning "Liked" via right-click on the card in "Collection". A pinned collection
  starts all liked tracks and remains in the sidebar after a restart.
- Deleting wave presets and playlists in "Collection" is now smooth: the card shrinks
  and dissolves, after which the list rebuilds.
- Update checks at startup. If a newer release appears on GitHub, a yellow "Update"
  button appears in the bottom-right corner: the archive is downloaded, verified by
  SHA-256, the app closes, replaces its files, and launches the new version.
- The app version is shown at the bottom of the general settings, and a manual update
  check is available: the check result and an "Update" button if a new version is
  available.
- Returning from "Collection" to "My Wave" now smoothly reveals the screen; clearing
  the search with the × smoothly hides the entered text, the ×, and the dropdown
  results.
- Pinning playlists via right-click on the card in "Collection": "Delete playlist",
  "Rename", "Pin". Tracks are pinned via "…" in playlists and "Liked", as well as via
  the cover menu on "My Wave".
- The "PINNED" section under "Collection": first playlists, then wave presets, then
  tracks. The pin on the left unpins. The list scrolls smoothly with the mouse wheel
  without a scrollbar; rows appear and disappear smoothly. Search, "My Wave",
  "Collection", and "Settings" stay in place.
- Clicking a pinned playlist immediately starts its tracks in order (if the tracks are
  not loaded yet, it starts them after loading). Clicking a pinned wave preset starts
  it with its settings; clicking a track plays it.
- In "Playlists", the "New playlist" tile has been replaced by an "Add" button with a
  "Playlist / Wave" choice. The wave preset wizard opens in the center in the style of
  the full settings panel: character tiles, round moods, centered headings and buttons.
  The cover is round and gradient, from the "Wave color" palette. A preset can be pinned
  or deleted via right-click; it is stored in `%LOCALAPPDATA%\Ymaui\waves.dat`.
- Smooth appearance and closing animations for the track and playlist menus, context
  menus, the "Add" window, and the wave wizard.

### Changed

- Immediately after "Add" in "Playlists" comes "Liked", then user playlists and wave
  presets.
- Pinned rows can be dragged. The default order is "Liked" → playlists → waves → tracks;
  the custom order is saved in `%LOCALAPPDATA%\Ymaui\pin_order.dat`.
- Closing the track and playlist menus is faster and no longer shifts the window down:
  the menu dissolves smoothly in place. Context menus, "Add", and wave renaming close
  the same way.
- The "My Wave" heading is tinted with the palette of the current wave: in "Auto" mode
  it follows the track and collection; with a fixed "Wave color", it follows the
  selected shade.
- Clicking a pinned playlist starts its tracks in order and does not open the playlist
  page.
- Wave presets can now be renamed via right-click. The cover color changes by clicking
  the circle in the "Add" window and in the wizard; the selected color is used when
  creating. "Back" from the wizard returns directly to playlists.
- Fixed clipping at the edges of rounded buttons and round icons: the shapes now have
  extra margin for antialiasing, and wave and settings circles are drawn in full.
- Memory consumption is reduced: covers are decoded with a limit of 256 px, icons — 64
  px.

## 0.1re — renamed to Ymaui

### Changed

- The project has been renamed to Ymaui: repository, window, `Ymaui.exe`, archives, and
  documentation. The app icon remains the same, and the `Ymaui` lettering is done in the
  previous logo style. The version is 0.1re.
- A saved sign-in from previous versions is migrated automatically on first launch.

### Fixed

- Play/pause button on Bluetooth headphones: after a pause, playback starts again;
  separate play and pause commands are handled.

## 0.1s — fixes

### Fixed

- The "New playlist" button in "Collection" now opens a name entry window and creates a
  playlist via the API; creation from the track menu continues to work.
- Track covers in "Liked" and playlists are now loaded for tracks from the local catalog
  as well: cover URLs are taken from Yandex Music responses.
- A failed cover load no longer blocks it forever: the app retries with a delay, and a
  corrupted cache file is deleted and downloaded again.
- "My Wave by track": the badge always shows the original track and its cover; in the
  Mood wave, the cover changes with the current track. Wave refresh uses the original
  track.

### Documentation and build

- The README has been simplified for users, and "My Wave" screenshots have been added;
  the README now includes a comparison of memory and CPU consumption with the official
  client; `docs/screenshots` is included in the release archive.

## 0.1r — first public release

### Features

- A native music client for Windows in C++20: Direct3D 11, XAudio2, and Media
  Foundation, a single process with no Electron or browser shell.
- Signing in to a Yandex Music account: pasting an OAuth token, importing the sign-in of
  the installed app, and the `YANDEX_MUSIC_TOKEN` environment variable. The token is
  stored in DPAPI, is not written to logs, and is not passed on the command line. There
  is a demo mode without sign-in.
- "My Wave" on official Rotor sessions: a queue with prefetching, feedback events
  `trackStarted`, `trackFinished`, `skip`, `like`, `unlike`, `dislike`/`undislike`, and
  settings for activity, character, mood, and language.
- Track search in the sidebar: across all of Yandex Music via the system `curl.exe`
  (token via stdin) and across loaded tracks.
- Playlists: creation, renaming, deletion, adding and removing tracks, likes and
  dislikes, covers by `kind`, and mosaic covers.
- Account library: collection, "Liked", playlists, likes, and dislikes. The "Liked" list
  is refreshed periodically, a new like appears at the top, and on error the like is
  rolled back.
- Track menu: add to playlist, create a playlist with the track, "My Wave by track",
  "Dislike", "Remove from playlist".
- Player: full playback, 30-second previews without sign-in, mini player, seeking,
  volume, shuffle, media keys, and hotkeys.
- Animated ASCII wave: colors from `hue`/`energy` and `userCollectionHue`, sound
  reactivity, dimming on pause. The ASCII splash screen with the `Ymaui` lettering can
  be disabled in settings; menus and dropdowns appear with animation.
- Covers of the signed-in account are loaded from the API into a local cache; in demo
  mode, procedural graphics are used.
- A black-and-white app icon in the exe and window, version 0.1r in file properties, and
  a standard cover for "Liked".

### Fixed

- Playlist covers are determined by `kind`, including mosaic covers, and do not get
  mixed up after the playlist contents change.
- The "…" button in the wave controls opens the recommendation settings again.
- The track menu opens from the cover of the current track.
- Likes and dislikes are synced with the account; a like is preserved when the library
  is refreshed.
- Search across loaded tracks is case-insensitive for both Latin and Cyrillic.
- The audio cache checks the directory for writability: if `%LOCALAPPDATA%\Ymaui\cache`
  is unavailable, `.ymaui-cache` next to `exe` is used, so playback works in a
  restricted environment too.

### Documentation and build

- README, MIT license, third-party notices, security policy, and contribution
  guidelines.
- `build.ps1 -Package` creates `release/Ymaui-0.1r-win64.zip` and a `.sha256` file; the
  archive includes the exe, `assets`, and project documentation.
