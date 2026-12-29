<p align="right"><a href="CONTRIBUTING.md">Русский</a> · <strong>English</strong></p>

# Contributing

Thank you for your interest in Ymaui. The project is small, so for noticeable changes,
please open an issue and describe the task first, and only then send a PR.

## Building and testing

You need Windows 10/11 x64, PowerShell 5.1+, and Python with pip.

```powershell
pip install ziglang==0.17.1
.\build.ps1                 # release: dist\Ymaui.exe
.\build.ps1 -Console        # debug build with console: dist\Ymaui-dev.exe
.\build.ps1 -Package        # release + release\Ymaui-<version>-win64.zip and .sha256
.\dist\Ymaui.exe --selftest # self-test without starting the UI
```

`-Console` and `-Package` cannot be used together. If Zig is already installed in `PATH`
or set in the `ZIG` variable, the `pip install` command is not needed. Before a PR, make
sure that `.\build.ps1 -Package` builds without errors and that `--selftest` ends with the
line `selftest: PASS`.

## PR and commit rules

- One PR — one topic. Briefly describe what changes and why, and how you tested it.
- Commits: a short imperative subject with a prefix (`feat:`, `fix:`, `docs:`, `ci:`, etc.).
  Use a commit body only if you need to explain why the change was made.
- Follow the style of the surrounding code: C++20 in `src/`, and as few new dependencies
  as possible.
- If you change behavior or the build, update the README and CHANGELOG when it affects
  users.

## What not to commit

- **Tokens and secrets:** Yandex OAuth tokens (`y0_…`), `Authorization` headers,
  `YANDEX_MUSIC_TOKEN`, `.env*`, certificates and signing keys (`*.pfx`, `*.p12`,
  `*.pem`, `*.key`).
- **Local sessions and caches:** `session.dat`, `.ymaui-cache/`, `test-cache/`,
  `mne-nravitsya.txt`, `*.log`.
- **Build and test artifacts:** `dist/`, `release/`, `.zig-cache*/`, `*.pdb`,
  `*.o`, `*.obj`, `*.zip` and `*.sha256` archives.
- **Screenshots and drafts:** `screenshots/`, `RAW/`, `output/`, `scratch*`.
- **Third-party content:** album and playlist covers (except the standard
  `assets/covers/liked.jpg`), as well as fonts, icons, and other materials without
  distribution rights. See [THIRD_PARTY_NOTICES.en.md](THIRD_PARTY_NOTICES.en.md) for
  details.

Do not attach real tokens, logs, `session.dat`, or personal data to issues or PRs
either. Report vulnerabilities privately as described in
[SECURITY.en.md](SECURITY.en.md).
