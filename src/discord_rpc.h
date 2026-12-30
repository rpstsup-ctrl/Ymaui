#pragma once

#include <string>

// Discord Rich Presence over the local IPC pipe (\\.\pipe\discord-ipc-0..9).
// Connecting, the handshake, retries and reading replies happen on a background thread.
// All public methods are non-blocking and meant for the UI thread; only kernel32 is used.
// The Discord application id is supplied by the caller. Ymaui passes its public
// Application ID by default (see readDiscordClientId in app.cpp); an empty clientId
// is still a no-op.
class DiscordRpc {
public:
    DiscordRpc();
    ~DiscordRpc();
    DiscordRpc(const DiscordRpc&) = delete;
    DiscordRpc& operator=(const DiscordRpc&) = delete;

    // Enables Rich Presence for this Discord application id and starts the worker.
    // The same id does nothing; a different id reconnects with a fresh handshake.
    void start(const std::string& clientId);

    // Stops the worker and closes the pipe (Discord removes the presence on disconnect).
    // Joins the worker, so a blocking pipe write cannot outlive the app by more than a
    // moment. Must not be called from the worker thread itself.
    void stop();
    void shutdown() { stop(); }

    // Sets the Rich Presence: details = title, state = artist. playing=true adds the
    // timeline (timestamps.start = now - positionSeconds, timestamps.end = start + duration
    // when the duration is known; sent in milliseconds, the unit Discord uses); playing=false
    // shows "paused" without timestamps, so call clear() when playback really stops.
    // positionSeconds/durationSeconds are seconds and durationSeconds <= 0 means "unknown".
    // Safe to call every frame: unchanged input and normal playback progress are ignored,
    // seeks of more than 2 s restart the timeline, and SET_ACTIVITY requests are coalesced
    // to at most one per 4.5 s (Discord's limit is 5 per 20 s). An empty title clears.
    void update(const std::string& title, const std::string& artist, bool playing,
                double positionSeconds, double durationSeconds);

    // Removes the activity from the Discord profile but keeps the connection open.
    void clear();

private:
    struct Impl;
    Impl* d_;
};
