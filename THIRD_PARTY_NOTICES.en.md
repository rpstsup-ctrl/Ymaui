<p align="right"><a href="THIRD_PARTY_NOTICES.md">Русский</a> · <strong>English</strong></p>

# Third-Party Materials

Ymaui's source code is distributed under the MIT license (see [LICENSE](LICENSE)).
The materials listed below are not covered by MIT. Naming a rights holder does not mean
that they have approved the project or granted permission to use their materials.

## stb_image v2.34

`src/stb_image.h` is the stb_image v2.34 library (Copyright (c) 2017 Sean Barrett).
It is distributed under a dual license: MIT or public domain (Unlicense), at your
choice. The texts of both licenses are at the end of the `src/stb_image.h` file.

## Fonts, icons, and the Yandex Music name

- `assets/fonts/YSText-Medium.ttf` and `assets/fonts/YSText-Bold.ttf` are YS Text
  fonts; `assets/fonts/YSMusic-HeadlineBold.ttf` is the YS Music Headline font.
- The icons in `assets/icons/` (except `Ymaui_wordmark.png`, `Ymaui_wordmark_small.png`,
  and `pin.png`) are taken from the Yandex Music interface. `app.png` and `app.ico` are
  composed from Yandex Music's white star icon on a black background.
- Fonts and icons are not covered by MIT. The rights to them belong to their rights
  holders; the MIT license does not grant the right to distribute them. Before
  distributing these files, replace them or obtain permission from the rights holder.
- `assets/icons/Ymaui_wordmark.png` and `assets/icons/Ymaui_wordmark_small.png` are
  Ymaui's own branding.
- `assets/icons/pin.png` is the project's own pin icon for pinned items.
- The name "Yandex Music", the logo, and the trademarks belong to their rights holders.
  The project is not affiliated with Yandex and is not an official client.

## Covers and content from Yandex Music

Album and playlist covers, except the standard "Liked" cover
(`assets/covers/liked.jpg`), are not part of the repository. For a signed-in account,
they are loaded from the Yandex Music API into the local `.ymaui-cache/live` cache; in
demo mode, procedural graphics are used. The `liked.jpg` image is taken from Yandex
Music's artwork and is not covered by MIT. Names and metadata of the demo catalog
(`src/data.cpp`), audio, recommendations, covers, and other materials obtained via the
API belong to their rights holders and are not covered by MIT. `docs/screenshots/`
contains screenshots of the interface with track covers from Yandex Music; they are not
covered by MIT either.

## Windows system components

Ymaui uses Windows system libraries: Direct3D 11, DXGI, D3DCompiler, XAudio2, Media
Foundation, WinHTTP, DPAPI/Crypt32, GDI/User32, DWM, and others. They are not part of the
repository and are not distributed with it; their use is governed by the Windows terms
and the Microsoft license.

## Build tools

- **Zig 0.17.1** (MIT license) is the compiler and linker; it is not part of the
  repository and is not needed to run `Ymaui.exe`. The built exe may contain statically
  linked standard library and runtime components from the Zig distribution (for example,
  mingw-w64 and libc++); their own licenses apply to them.
- **Python and pip** are used only to install Zig and are not part of the build.
