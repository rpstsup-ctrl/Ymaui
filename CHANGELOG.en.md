<p align="right"><a href="CHANGELOG.md">Русский</a> · <strong>English</strong></p>

# Changelog

## 0.5.0 — Yandex Music-like styling, blur, and "Liked" filters

### Added

- **Yandex Music-like styling.** A dark interface with a yellow accent: rounded buttons
  and player controls, icons in menu items, and a nested playlist picker with covers in
  "Add to playlist". Menus, popovers, and dialogs are glassy with true Gaussian background
  blur; the glass panels and toast no longer cast shadows, and the glass tint is even.
- **"Liked" filters.** Above the liked-tracks list: "Всё", "Бодрое", "Электроника", "Рэп и
  хип-хоп", "Весёлое", "Танцевальная", "Поп", "Грустное". Their names and track lists come
  from Yandex's server (`POST /filters/tracks`). "Всё" plus up to seven categories with at
  least eight tracks each are shown. The filter narrows the list, search, Listen, shuffle,
  and download actions; the selected chip is kept when the library refreshes and is outlined
  in yellow.
- **Mini player:** the seek hit area is increased to 22 px, the bar with its knob is more
  noticeable, and the remaining time is always shown on the right.
- **Track menu:** added "Repeat track". The order is "Add to playlist", "Pin"/"Unpin",
  "My Wave by track", "Repeat track", "Dislike", and, on your own playlist, "Remove from
  playlist".
- **Smooth track removal from a playlist.** The row disappears immediately without waiting
  for the server: it fades out while the rows below slide up. If the server rejects the
  removal, the list is reloaded from the server.
- **Settings and backgrounds.** Wave and general settings no longer use blur and have a
  flat dark background; selected options, toggles, the brightness slider, and the active
  sidebar item are neutral without yellow. The backgrounds of "Liked", playlists,
  Collection, and Settings are flat.

### Changed

- **Menus and anchoring.** Row menus open to the left of the "…" button at the row level,
  menus on My Wave open near the click, and the "…" menu in a playlist header opens below its
  button instead of in the center of the window.
- **Expanded player.** The volume button and its popover are removed; volume remains in the
  My Wave controls. The toast is centered across the whole window instead of in the area to
  the right of the sidebar. Clicking a track in a list no longer opens the expanded player
  automatically — only the cover does; a double-click on a playlist tile no longer plays a
  track from the list that was just opened.
- **Blur.** The filter was rewritten as a dense Gaussian at quarter resolution with a 4×4
  downsample and two-stage upscale, removing the square grid and "ghosting". The blur
  buffers were reduced from about 10.4 MB to 1.9 MB for a 1440×900 window; the backbuffer is
  sampled directly through an SRV without a full-size frame copy.
- **Pinned rows** stay visible until the sliding expanded-player panel covers them. The
  pinned list moved to a separate layer so its clipping no longer affects the player or the
  "Liked" menu.
- Version `0.5.0` in the title bar, tray, settings, and exe properties.

### Fixed

- The "Liked" menu shows "Play from the start", "Shuffle playlist", and "Download list"
  again; the pinned-row layer clip had covered them.
- Pinned icons no longer disappear before the player opens; the player background fills the
  whole window again.
- The "…" menu in a playlist header opens below the button and flips above it when there is
  not enough space below.
- Track removal from a playlist no longer waits for the network; on error the list returns
  to the server state.
- The toast in the expanded player is centered in the window; the menu and toast no longer
  have a shadow or a lighter top strip.
- A double-click guard was added after opening a list from Collection, and clicking a track
  no longer opens the expanded player.

### Documentation

- README, CHANGELOG, and SECURITY were updated to 0.5.0; the README screenshots were
  replaced with the current main and additional set.
- `LICENSE` contains the canonical MIT text; third-party materials remain in
  `THIRD_PARTY_NOTICES`, and GitHub detects the license as MIT again.

## 0.4.0 — liked playlists from other owners and the expanded player

### Added

- **Liked playlists owned by other people in the collection.** After your own playlists
  and before wave presets, playlists you liked in Yandex Music are shown. You can listen
  to them, pin them in the sidebar, and remove the like via right-click → "Remove like"
  with confirmation. Renaming, deleting, changing the track list or order, and "Remove
  from playlist" are unavailable for them; your own playlists can still be edited. Their
  tracks are loaded by the playlist owner, and old pins keep working.
- **Expanded player.** Clicking the cover on My Wave or in the mini player opens a large
  player: the background is built from the cover's average color, the cover grows
  smoothly, and below it are the title, artist, elapsed and total time beneath the
  progress bar, seeking, current-track repeat, like, the "…" menu, previous, play/pause,
  and next. It closes with the chevron or `Esc`. When the track changes, the cover uses
  the same reveal animation as My Wave (or a crossfade when cover animation is off), and
  the background color transitions smoothly to the new one. Buttons appear when hovering
  over the cover, and icons and circles fade together.
- **Mini player:** the "…" button opens the current track menu, and the cover opens the
  expanded player.
- **Collection list view:** rows are flat — no cards or outlines at rest, with a faint
  background and outline on hover; every row now has a right arrow. Switching between
  "Tiles" and "List" is smooth.
- **Confirmation cancel:** "Remove like" → "Cancel", or "Back" / `Esc`, closes the menu
  and returns to the collection without reopening the action list.

### Fixed

- The library loads even when the liked-playlists request is temporarily unavailable: the
  rest of the collection and the previous likes of the same account are kept, and the
  request is retried with increasing delays.
- Service icons and covers no longer overlap, covers no longer shift after rows are
  deleted, and selection/pin/reorder races are fixed.
- Removing a like from a playlist is accepted only after the server confirms it.
- Current-track repeat is reset when the queue or screen changes; pending playback of a
  pinned playlist is cancelled when moving to another section.
- UIDs from API responses are validated; the token is not sent over insecure addresses,
  and the update script builds its lines more safely.
- Version `0.4.0` in the window title, tray, settings, and exe properties.

## 0.3.3 — My Wave heading and a list view for the collection

### Fixed

- Launching the app again, including from a shortcut pinned to the taskbar, no longer
  creates a second copy: it shows the already running window, even when it is hidden in
  the tray. Previously several copies and several tray icons could appear.

### Changed

- The "My Wave" heading is now about 28% less bright (two 15% steps).
- The ASCII wave is brighter: about 3.5% brighter than in 0.3.2.
- On pause, the "My Wave" heading fades out and desaturates together with the backdrop
  wave, then returns to its normal look on resume.
- On the playlists page, next to "Вы собрали · N", there is now a "Tiles / List" switch.
  In list view, "Add", "Liked", playlists, and wave presets are shown as compact rows
  with covers; the selected view is remembered between launches.
- In Appearance settings, above "Appearance animation", there is now a "Brightness"
  slider from 0 to 100 (default 100). It changes the brightness of the whole app
  interface, not the Windows monitor; the value is saved between launches. Zero gives
  the minimum visible brightness, roughly the previous 5%.
- The current track menu on My Wave now opens by right-clicking the large cover; a left
  click on the cover no longer opens the menu.
- The volume panel now appears and closes smoothly instead of disappearing instantly.
- Version `0.3.3` in the window title, tray tooltip, settings, and exe properties.
- The rendering engine remains Direct3D 11; the rest of the interface is unchanged.

## 0.3.2 — stable release: streaming audio, bounded cache, and lightweight tray

The first stable release after 0.3.1. It includes the changes from `0.3.2-beta.1` and
`0.3.2-beta.2` plus the fixes below; the `0.3.2-beta.x` pre-releases are superseded by
this version. `Install.bat` and auto-update offer it as the latest stable release.

### Fixed

- Non-ASCII paths: settings, pins, wave presets, the pinned order, the "Liked" list, the
  update script, the audio cache, and cover loading now work with Cyrillic or other
  non-ASCII Windows user names. Previously tracks would not play and some data was not
  saved in such a profile.
- ID collision: with a large track list, clicking the like heart could play a different
  track. The ID ranges for play, like, and the track menu are now separate.
- Liked-list parsing is more robust: nested JSON arrays and duplicates are handled, and
  tracks with `available: false` are excluded from My Wave.
- Playlist covers no longer disappear after the account library is refreshed.
- Token changes: background jobs and the audio worker now get a consistent token copy,
  with no data race on the strings.
- Settings, pins, waves, order, session data, covers, the liked list, and the update
  script are written through a temporary file and an atomic replace. A failed write no
  longer truncates the previous data.
- Authenticated requests no longer follow redirects, and other requests cannot downgrade
  HTTPS to HTTP. Track IDs are validated, and cache file names are sanitized.
- Update: the window closes before background threads are stopped; the script waits up to
  120 seconds for the old process and runs `--selftest` on the new exe before replacing
  files.
- The installer creates the Start menu shortcut through PowerShell, so it no longer
  breaks with Cyrillic profile paths.
- `ResizeBuffers`: on failure the new size is not committed, and the attempt is retried.
- `--selftest` now also checks a file write and read in a Cyrillic directory.
- The window close button hides Ymaui in the tray, and a normal minimize sends the
  window to the taskbar again.
- If Windows rejects the tray icon, closing asks whether to close the application
  instead of exiting silently. Icon creation is retried up to three times.
- The full PCM of the current track is no longer written to a temporary file or kept
  entirely in memory. An orphaned `decode_*.pcm` from an older version is removed on
  launch.

### Changed

- Streaming playback: a one-time MP3 analysis computes the duration, normalization gain,
  and the envelope for the wave; then Media Foundation delivers PCM in 0.25 s chunks with
  about 2 s queued ahead. Crossfades, pause, seeking, RMS volume leveling, and wave
  reactivity are preserved.
- The MP3/preview cache in `%LOCALAPPDATA%\Ymaui\cache` is capped at 512 MiB. When it
  grows past the limit, the least recently used files are removed; the active and
  currently playing MP3 files are protected. On the first launch of 0.3.2, excess old
  files are removed down to this limit.
- When the window is hidden in the tray, Direct3D resources are released: device,
  swapchain, backbuffer, covers, font atlases, shaders, pipelines, and buffers. On return
  they are recreated at the current window size, and covers are loaded again. A normal
  minimize to the taskbar does not suspend the renderer.
- Discord RPC is enabled by default and uses the **Ymaui** application (Application ID
  `1587798577948917804`). The description, tags, and icon are set in the Discord
  Developer Portal. A custom Application ID can be supplied via
  `YMAUI_DISCORD_CLIENT_ID`, `discord_client_id.txt` next to `Ymaui.exe`, or
  `%LOCALAPPDATA%\Ymaui\discord_client_id.txt`.
- Track covers: an LRU cache of 64 textures instead of unbounded accumulation. An evicted
  cover is reloaded when you return to the track; downloaded covers in
  `.ymaui-cache/live` are reused after a restart.
- Less memory: minimum vertex buffers were reduced from 2×1 MiB to 2×256 KiB; the audio
  worker starts on first playback rather than at startup. In the control test the private
  working set dropped by about 2 MB idle and 1.7 MB with playback.
- Size: the exe is built with `-Os`, `-ffunction-sections`, `-fdata-sections`,
  `-fno-rtti`, and `--gc-sections`, and became about 37% smaller (2.29 → 1.45 MB). The
  README icon was reduced, screenshots were converted to WebP, and extra screenshots were
  removed; the release archive is more than three times smaller.
- The tray menu is now a compact gray 148×104 block: three small white icons (previous,
  play/pause, next) at the top and the "Open" and "Exit" text rows below.
- `Install.bat` accepts an optional shortcut name (fifth argument). This lets you install
  a build into a separate folder without replacing another installed release.
- Version `0.3.2` in the window title, tray tooltip, settings, and exe properties.
- The rendering engine remains Direct3D 11; the rest of the app interface is unchanged.

### Limitations

- Uploading a custom playlist cover is not implemented yet.
- The Windows system overlay does not show the track cover and cannot seek.
- Discord RPC shows a status only while Discord for Windows is running.
- The tray relies on the standard `Shell_NotifyIcon`; third-party taskbar replacements
  must support Windows notification area icons.
- Yandex Music search returns the first 20 tracks; without the system `curl.exe`, search
  covers only the loaded tracks.

## 0.3.2-beta.2 — compact tray menu and minimize fix

A test build. The stable 0.3.1 release remains available separately; install this version
separately via `Install.bat` or manually from the archive.

### Fixed

- The window close button hides Ymaui in the tray, and a normal minimize sends the
  window to the taskbar again.
- If Windows rejects the tray icon, closing asks whether to close the application
  instead of exiting silently. Icon creation is retried up to three times.

### Changed

- The tray menu is now a compact gray 148×104 block: three small white icons (previous,
  play/pause, next) at the top and the "Open" and "Exit" text rows below.
- `Install.bat` accepts an optional shortcut name (fifth argument). This lets you install
  the pre-release into a separate folder without replacing 0.3.1 or its shortcut.
- Version `0.3.2-beta.2` in the window title, tray tooltip, settings, and exe properties.
- The rest of the app interface is unchanged; the rendering engine remains Direct3D 11.

## 0.3.2-beta.1 — non-ASCII paths, cover cache, fixes, and smaller size

A test build. The stable 0.3.1 release remains available separately; install this version
manually from the archive.

### Fixed

- Non-ASCII paths: settings, pins, wave presets, the pinned order, the "Liked" list, the
  update script, the audio cache, and cover loading now work with Cyrillic or other
  non-ASCII Windows user names. Previously tracks would not play and some data was not
  saved in such a profile.
- ID collision: with a large track list, clicking the like heart could play a different
  track. The ID ranges for play, like, and the track menu are now separate.
- Liked-list parsing is more robust: nested JSON arrays and duplicates are handled, and
  tracks with `available: false` are excluded from My Wave.
- Playlist covers no longer disappear after the account library is refreshed.
- The decoded PCM of the old track is released immediately on a new load or an error
  instead of staying until the end of the session.
- Token changes: background jobs and the audio worker now get a consistent token copy,
  with no data race on the strings.
- Settings, pins, waves, order, session data, covers, the liked list, and the update
  script are written through a temporary file and an atomic replace. A failed write no
  longer truncates the previous data.
- Authenticated requests no longer follow redirects, and other requests cannot downgrade
  HTTPS to HTTP. Track IDs are validated, and cache file names are sanitized.
- Update: the window closes before background threads are stopped; the script waits up to
  120 seconds for the old process and runs `--selftest` on the new exe before replacing
  files.
- The installer creates the Start menu shortcut through PowerShell, so it no longer
  breaks with Cyrillic profile paths.
- `ResizeBuffers`: on failure the new size is not committed, and the attempt is retried.
- `--selftest` now also checks a file write and read in a Cyrillic directory.

### Changed

- Track covers: an LRU cache of 64 textures instead of unbounded accumulation. An evicted
  cover is reloaded when you return to the track; downloaded covers in
  `.ymaui-cache/live` are reused after a restart.
- Less memory: minimum vertex buffers were reduced from 2×1 MiB to 2×256 KiB; the audio
  worker starts on first playback rather than at startup. In the control test the private
  working set dropped by about 2 MB idle and 1.7 MB with playback.
- Size: the exe is built with `-Os`, `-ffunction-sections`, `-fdata-sections`,
  `-fno-rtti`, and `--gc-sections`, and became about 37% smaller (2.29 → 1.45 MB). The
  README icon was reduced and screenshots were converted to WebP; the release archive is
  more than three times smaller. Screenshot links in the README now point to WebP.
- Version `0.3.2-beta.1` in the window title, tray tooltip, settings, and exe properties.
- The rendering engine remains Direct3D 11, and the app interface is unchanged.

### Limitations

- Auto-update does not offer this test build; install it manually from the archive.
- The MP3/preview cache in `%LOCALAPPDATA%\Ymaui\cache` is still unbounded.
- The full PCM of the current track is still written to disk temporarily; streaming
  decoding and releasing D3D resources when hiding to the tray were not implemented.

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
