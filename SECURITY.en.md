<p align="right"><a href="SECURITY.md">Русский</a> · <strong>English</strong></p>

# Security Policy

The current and only supported version is **0.3.2**. Security fixes are released for the
latest release.

## How to report a vulnerability

Do not create a public issue with the details of a vulnerability. Use a private GitHub
Security Advisory: the repository's **Security** tab → **Report a vulnerability**.
Describe the version, steps to reproduce, consequences, and, if possible, a proposed fix.

Attach only the minimum data needed to reproduce. Do not send real OAuth tokens,
`session.dat`, cookies, account IDs, or other people's personal data — replace them with
fake values. If a token has already been exposed publicly, revoke it in your Yandex
account.

## How the token is stored

- The OAuth token is stored in memory and in `%LOCALAPPDATA%\Ymaui\session.dat`,
  encrypted via Windows DPAPI for the current user. If this directory is unavailable,
  `.ymaui-cache\session.dat` next to `Ymaui.exe` is used.
- The token is not written to logs. For search, it is passed to the system `curl.exe` via
  stdin, not via the command line. Deleting `session.dat` removes the saved sign-in.
- A token pasted in the sign-in window, imported from the Yandex Music app, or set in
  `YANDEX_MUSIC_TOKEN` grants full access to the account — do not publish it.
- Sign in with code uses Yandex's OAuth device flow; the resulting token is saved in the
  same way via DPAPI.

## Network, telemetry, and data

- The app has no telemetry, analytics, or servers of its own. Requests go to the Yandex
  Music API and CDN, and to Yandex OAuth during sign-in with code; search is performed by
  the system `curl.exe`. To check for and download updates, the app accesses the GitHub API
  and release files without the Yandex Music token. Before installation, the archive is
  verified against the SHA-256 from the same release; if they do not match, the file is
  not run.
- `Install.bat` downloads the archive and `.sha256` of the latest release from GitHub,
  verifies the SHA-256 via `certutil`, and copies the files to
  `%LOCALAPPDATA%\Programs\Ymaui`.
- Discord RPC (if an Application ID is specified) communicates only with a locally
  running Discord over a named pipe and passes the track title, artist, position, and
  duration; the Yandex token is not passed. SMTC is a local Windows API.
- The encrypted session and the cover cache are stored locally and are not included in
  the release archive.
- Search uses `curl.exe --ssl-no-revoke`: certificate revocation checking is disabled,
  otherwise the request hangs on some networks. This limitation is described in the
  README.

## What is not considered a vulnerability

- The lack of code signing and the SmartScreen warning: builds are not signed.
- The limitations from the Limitations section of the README, including operation without
  `curl.exe` and the lack of loading further search result pages.
