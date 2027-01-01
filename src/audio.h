#pragma once

#include <string>
#include <vector>

// Loads official Yandex Music audio for a track and plays it through XAudio2.
// Without an account token the public API returns the official preview clip;
// YANDEX_MUSIC_TOKEN enables full-length playback when the account allows it.
class AudioEngine {
public:
    struct Impl;

    AudioEngine();
    ~AudioEngine();

    void init(const std::string& fallbackDir = {});
    void shutdown();
    void load(const std::string& yandexId, const std::string& token);
    int poll(std::string& error);  // 1 = ready, -1 = error, 0 = waiting
    bool ready() const;
    double duration() const;
    bool startAt(double seconds);
    void stop();
    void setVolume(float volume);
    void tickFade(float dt);
    bool fadeActive() const;
    bool audioAvailable() const;
    std::string token() const;
    void setToken(const std::string& token);
    float levelAt(double seconds) const;

private:
    Impl* d_;
};

bool yandexSetTrackLike(const std::string& token, const std::string& trackId, bool liked,
                        std::string& err);
bool yandexFetchLikedTrackIds(const std::string& token, std::vector<std::string>& ids,
                              std::string& err);

struct YandexWaveTrack {
    std::string id;
    std::string title;
    std::string artist;
    std::string coverPath;
    std::string coverUrl;
    std::string batchId;
    int durationMs = 0;
    float hue = -1.f;
    float energy = 0.7f;
    bool liked = false;
};

struct YandexWaveFeedback {
    std::string type;
    std::string trackId;
    std::string batchId;
    std::string from;
    double playedSeconds = 0.0;
    double totalSeconds = 0.0;
};

struct YandexWaveResult {
    std::string sessionId;
    std::string batchId;
    std::string name;
    std::vector<std::string> seeds;
    std::vector<YandexWaveTrack> tracks;
};

bool yandexWaveNewSession(const std::string& token, const std::vector<std::string>& seeds,
                          YandexWaveResult& out, std::string& err);
bool yandexWaveNextTracks(const std::string& token, const std::string& sessionId,
                          YandexWaveResult& out, std::string& err);
bool yandexWaveSendFeedback(const std::string& token, const std::string& sessionId,
                            const YandexWaveFeedback& feedback, std::string& err);

bool yandexValidateToken(const std::string& token, std::string& uid, std::string& name,
                         std::string& err);
bool yandexDownloadCover(const std::string& url, const std::string& path, std::string& err);
std::string yandexInstalledMusicToken();

// DPAPI-encrypted per-Windows-user token storage. The token is never written
// to logs or to the repository.
std::string authLoadToken(const std::string& fallbackDir);
bool authSaveToken(const std::string& token, const std::string& fallbackDir, std::string& err);
bool authClearToken(const std::string& fallbackDir, std::string& err);

struct YandexAccountPlaylist {
    int kind = 0;
    int trackCount = 0;
    long long revision = 0;
    std::string title;
    std::string coverUrl;
    std::string ownerUid;
    bool liked = false;
};

struct YandexTrackFilter {
    std::string id;
    std::string name;
    std::vector<std::string> trackIds;
};

struct YandexAccountLibrary {
    std::string uid;
    std::string name;
    std::vector<YandexWaveTrack> likedTracks;
    std::vector<std::string> dislikedIds;
    std::vector<YandexAccountPlaylist> playlists;
    std::vector<YandexAccountPlaylist> likedPlaylists;
    std::vector<YandexTrackFilter> filters;
    bool filtersFetched = false;
    bool likedPlaylistsFetched = false;
};

bool yandexFetchAccountLibrary(const std::string& token, YandexAccountLibrary& out,
                               std::string& err);
bool yandexFetchPlaylistTracks(const std::string& token, const std::string& uid, int kind,
                               std::vector<YandexWaveTrack>& out, long long* revisionOut,
                               std::string& err);
bool yandexRemovePlaylistLike(const std::string& token, const std::string& uid,
                              const std::string& ownerUid, int kind, std::string& err);
bool yandexSetTrackDislike(const std::string& token, const std::string& trackId, bool disliked,
                           std::string& err);
bool yandexCreatePlaylist(const std::string& token, const std::string& uid,
                          const std::string& title, int& kindOut, long long& revisionOut,
                          std::string& err);
bool yandexAddTrackToPlaylist(const std::string& token, const std::string& uid, int kind,
                              long long revision, const std::string& trackId,
                              long long& newRevision, std::string& err);
bool yandexRemoveTrackFromPlaylist(const std::string& token, const std::string& uid, int kind,
                                   const std::string& trackId, long long& newRevision,
                                   std::string& err);
bool yandexMoveTrackInPlaylist(const std::string& token, const std::string& uid, int kind,
                               long long revision, int fromIndex, int toIndex,
                               const std::string& trackId, long long& newRevision,
                               std::string& err);
bool yandexRenamePlaylist(const std::string& token, const std::string& uid, int kind,
                          const std::string& title, std::string& err);
bool yandexDeletePlaylist(const std::string& token, const std::string& uid, int kind,
                          std::string& err);
bool yandexSearchTracks(const std::string& token, const std::string& query,
                        std::vector<YandexWaveTrack>& out, std::string& err);
bool yandexDeviceCode(const std::string& clientId, std::string& deviceCode,
                      std::string& userCode, std::string& verificationUrl,
                      int& interval, int& expiresIn, std::string& err);
bool yandexDeviceToken(const std::string& clientId, const std::string& clientSecret,
                       const std::string& deviceCode, std::string& token, bool& pending,
                       int& interval, std::string& err);

bool ymauiFetchLatestRelease(const std::string& apiUrl, std::string& tag, std::string& zipUrl,
                             std::string& shaUrl, std::string& err);
bool ymauiDownloadUpdate(const std::string& zipUrl, const std::string& shaUrl,
                         const std::string& zipPath, std::string& err);
