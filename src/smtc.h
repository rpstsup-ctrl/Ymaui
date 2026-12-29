#pragma once

#include <windows.h>

#include <string>

// System Media Transport Controls (Windows 10/11) for Ymaui.
//
// Call smtcInit() on the UI thread after creating the main window, drive the state from
// the UI thread with smtcSetEnabled()/smtcUpdate() as the track changes, and call
// smtcShutdown() before exit. Button presses arrive on that same thread as window messages:
//
//   case WM_YMAUI_SMTC_BUTTON:
//       switch (wp) {
//           case SMTC_BUTTON_PLAY:      app.setPlaying(true); break;
//           case SMTC_BUTTON_PAUSE:     app.setPlaying(false); break;
//           case SMTC_BUTTON_NEXT:      app.mediaKey(VK_MEDIA_NEXT_TRACK); break;
//           case SMTC_BUTTON_PREVIOUS:  app.mediaKey(VK_MEDIA_PREV_TRACK); break;
//           case SMTC_BUTTON_STOP:      app.mediaKey(VK_MEDIA_STOP); break;
//       }
//       return 0;
//
// Typical state push (title/artist/album/coverPath are UTF-8):
//   smtcSetEnabled(!title.empty());
//   smtcUpdate(title, artist, album, playing, canPrev, canNext, position, duration, coverPath);
//
// All functions are no-ops when SMTC is not initialized, so the app keeps working when
// WinRT/SMTC is unavailable.

// Window message posted to the HWND passed to smtcInit() when a media button is pressed.
// wParam is one of the SmtcButton values below; lParam is 0. Handled on the UI thread.
inline constexpr UINT WM_YMAUI_SMTC_BUTTON = WM_APP + 0x53;

enum SmtcButton : WPARAM {
    SMTC_BUTTON_PLAY = 1,
    SMTC_BUTTON_PAUSE = 2,
    SMTC_BUTTON_TOGGLE_PLAY_PAUSE = 3,  // never posted; for callers that map Play/Pause to a toggle
    SMTC_BUTTON_NEXT = 4,
    SMTC_BUTTON_PREVIOUS = 5,
    SMTC_BUTTON_STOP = 6,
};

// Creates SMTC for hwnd and subscribes to ButtonPressed. Call on the window's UI thread.
// Returns false if WinRT/SMTC is unavailable; the rest of the API then safely no-ops.
// Calling it again while initialized returns true and keeps the existing session.
bool smtcInit(HWND hwnd);

// Unsubscribes and releases everything created by smtcInit(). Safe to call at any time,
// including twice or without a successful init. The requested enabled state is kept for
// a later smtcInit().
void smtcShutdown();

// Shows or hides the transport controls (ISystemMediaTransportControls::IsEnabled).
// Controls start hidden: call smtcSetEnabled(true) when a track is loaded and false when
// there is none. Call on the UI thread.
void smtcSetEnabled(bool enabled);

// Publishes the current track state from the UI thread. Cheap to call every frame:
// unchanged fields are skipped and timeline updates are throttled internally.
//   title/artist/album: UTF-8 metadata (Title, Artist, AlbumTitle)
//   playing: Playing or Paused status; enables Play when paused and Pause when playing
//   canPrev/canNext: availability of the Previous/Next buttons
//   positionSeconds/durationSeconds: seek bar timeline; durationSeconds <= 0 hides it
//   coverPath: reserved for a future thumbnail implementation and currently ignored
void smtcUpdate(const std::string& title, const std::string& artist, const std::string& album,
                bool playing, bool canPrev, bool canNext, double positionSeconds = 0.0,
                double durationSeconds = 0.0, const std::string& coverPath = {});
