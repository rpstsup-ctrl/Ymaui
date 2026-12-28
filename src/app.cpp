#include "app.h"

#include "region_ids.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {

bool containsInt(const std::vector<int>& v, int value) {
    return std::find(v.begin(), v.end(), value) != v.end();
}

std::string tracksWord(int n) {
    int a = std::abs(n) % 100;
    int b = a % 10;
    if (a > 10 && a < 20) return "треков";
    if (b == 1) return "трек";
    if (b >= 2 && b <= 4) return "трека";
    return "треков";
}

std::string countLabel(int n) {
    return std::to_string(n) + " " + tracksWord(n);
}

std::string trimSpaces(const std::string& text) {
    size_t a = 0;
    size_t b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t' || text[a] == '\r' || text[a] == '\n')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t' || text[b - 1] == '\r' ||
                     text[b - 1] == '\n')) {
        --b;
    }
    return text.substr(a, b - a);
}

std::string coverSafeId(const std::string& id) {
    std::string safe;
    for (char c : id) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        safe.push_back(ok ? c : '_');
        if (safe.size() >= 90) break;
    }
    return safe;
}

std::string liveTrackCoverPath(const std::string& baseDir, const std::string& yandexId) {
    return baseDir + ".ymaui-cache/live/cover_" + coverSafeId(yandexId) + ".jpg";
}

std::string livePlaylistCoverPath(const std::string& baseDir, const std::string& uid, int kind) {
    return baseDir + ".ymaui-cache/live/playlist_" + coverSafeId(uid) + "_" +
           std::to_string(kind) + ".jpg";
}

bool deleteUtf8File(const std::string& path) {
    if (path.empty()) return false;
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.data(), static_cast<int>(path.size()),
                                      nullptr, 0);
    if (n <= 0) return false;
    std::wstring wide(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.data(), static_cast<int>(path.size()), wide.data(), n);
    for (wchar_t& c : wide) {
        if (c == L'/') c = L'\\';
    }
    return DeleteFileW(wide.c_str()) != 0;
}

}  // namespace

namespace {

float wrapHue(float h) {
    h = std::fmod(h, 360.f);
    return h < 0.f ? h + 360.f : h;
}

float pick01(float seed) {
    const float v = std::sin(seed * 12.9898f + 78.233f) * 43758.5453f;
    return v - std::floor(v);
}

Col hueColor(float h, float saturation, float lightness) {
    const float hh = wrapHue(h) / 60.f;
    const float c = (1.f - std::fabs(2.f * lightness - 1.f)) * saturation;
    const float x = c * (1.f - std::fabs(std::fmod(hh, 2.f) - 1.f));
    float r = 0.f, g = 0.f, b = 0.f;
    if (hh < 1.f) r = c, g = x;
    else if (hh < 2.f) r = x, g = c;
    else if (hh < 3.f) g = c, b = x;
    else if (hh < 4.f) g = x, b = c;
    else if (hh < 5.f) r = x, b = c;
    else r = c, b = x;
    const float m = lightness - 0.5f * c;
    return Col{r + m, g + m, b + m, 1.f};
}

float rgbHue(const Col& c) {
    const float mx = std::max({c.r, c.g, c.b});
    const float mn = std::min({c.r, c.g, c.b});
    const float d = mx - mn;
    if (d < 0.0001f) return 300.f;
    float h = 0.f;
    if (mx == c.r) h = 60.f * std::fmod((c.g - c.b) / d, 6.f);
    else if (mx == c.g) h = 60.f * ((c.b - c.r) / d + 2.f);
    else h = 60.f * ((c.r - c.g) / d + 4.f);
    return wrapHue(h);
}

}  // namespace

float App::trackHueFor(int index) const {
    auto it = hueEnergyOverrides_.find(index);
    if (it != hueEnergyOverrides_.end() && it->second.first >= 0.f) return it->second.first;
    const Track& t = track(index);
    if (t.hue >= 0.f) return t.hue;
    const float derived = rgbHue(t.pal.hi);
    return derived >= 0.f ? derived : 300.f;
}

float App::trackEnergyFor(int index) const {
    auto it = hueEnergyOverrides_.find(index);
    if (it != hueEnergyOverrides_.end() && it->second.second > 0.f) return it->second.second;
    const Track& t = track(index);
    return t.energy > 0.f ? t.energy : 0.7f;
}

Palette App::wavePaletteFor(int index) const {
    // Same hue triples Yandex Music's vibe animation derives from the track
    // hue and the account's collection hue: three two-colour bands, smoothly
    // keyed from the current track instead of a fixed magenta ramp.
    const float trackHue = waveFixedHue_ >= 0.f ? wrapHue(waveFixedHue_) : trackHueFor(index);
    const float base = wrapHue(trackHue + 280.f);
    const float seed = trackHue * 0.071f + static_cast<float>(index) * 1.73f;
    float middleStart = wrapHue(base + 40.f + 40.f * pick01(seed + 1.f));
    const float topEnd = wrapHue(base + 30.f + 10.f * pick01(seed + 2.f));
    const float middleEnd = wrapHue(middleStart + 30.f + 10.f * pick01(seed + 3.f));
    const float collection =
        wrapHue((waveFixedHue_ >= 0.f ? wrapHue(waveFixedHue_) : yandexCollectionHue()) + 280.f);
    const float bottomEnd = wrapHue(collection + 30.f + 10.f * pick01(seed + 4.f));

    Palette p;
    p.hi = mixc(hueColor(base, 0.64f, 0.58f), hueColor(topEnd, 0.64f, 0.58f), 0.5f);
    p.mid = mixc(hueColor(middleStart, 0.62f, 0.43f),
                 hueColor(middleEnd, 0.62f, 0.43f), 0.5f);
    p.lo = mixc(hueColor(base, 0.54f, 0.22f), hueColor(topEnd, 0.54f, 0.22f), 0.5f);
    // The bottom band in the Yandex shader is the dim base layer: keep its
    // collection-hue tint in the background instead of flooding the whole mesh.
    p.bg = mixc(hueColor(collection, 0.34f, 0.065f),
                hueColor(bottomEnd, 0.34f, 0.065f), 0.5f);
    return p;
}

App::App() {
    const auto& tracks = allTracks();
    liked_.assign(tracks.size(), 0);
    for (int id : likedTrackIds()) {
        if (id >= 0 && id < static_cast<int>(liked_.size())) liked_[id] = 1;
    }
    coverTried_.assign(tracks.size(), 0);
    coverAttempts_.assign(tracks.size(), 0);
    coverRetryAt_.assign(tracks.size(), 0.0);
    staticCoverUrls_.assign(tracks.size(), {});
    staticCoverPaths_.assign(tracks.size(), {});
    staticCoverQueued_.assign(tracks.size(), 0);
    queue_ = waveQueue(prefs_);
    if (queue_.empty()) {
        for (int i = 0; i < static_cast<int>(tracks.size()); ++i) queue_.push_back(i);
    }
    current_ = queue_.empty() ? 0 : queue_[0];
    queueIndex_ = 0;
    queueContext_ = 0;
    rng_.seed(static_cast<uint32_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() & 0xffffffffu));
}

App::~App() { shutdown(); }

void App::init(Renderer& renderer, const std::string& baseDir) {
    renderer_ = &renderer;
    baseDir_ = baseDir;
    if (!baseDir_.empty() && baseDir_.back() != '/' && baseDir_.back() != '\\') baseDir_.push_back('/');
    width_ = renderer.width();
    height_ = renderer.height();
    loadAppSettings();
    introActive_ = !disableIntroAnimation_;
    introStartedAt_ = -1.0;
    renderer.loadCoverImage(likedSlot(), baseDir_ + "assets/covers/liked.jpg");
    const auto& playlists = playlistsNow();
    for (int i = 0; i < static_cast<int>(playlists.size()); ++i) {
        renderer.loadCoverImage(kPlaylistCoverBase + i,
                                baseDir_ + "assets/covers/playlist_" +
                                    std::to_string(playlists[i].kind) + ".jpg");
    }
    static const struct {
        int slot;
        const char* file;
    } icons[] = {
        {ICON_NAV_VIBE, "nav_vibe"},         {ICON_NAV_COLLECTION, "nav_collection"},
        {ICON_LIKE, "like"},                 {ICON_LIKED, "liked"},
        {ICON_SHUFFLE, "shuffle"},           {ICON_DOWNLOAD, "download"},
        {ICON_MORE, "more"},                 {ICON_SEARCH, "search"},
        {ICON_VOLUME, "volume"},             {ICON_VOLUME_OFF, "volume_off"},
        {ICON_PREV, "prev"},                 {ICON_NEXT, "next"},
        {ICON_CLOSE, "close"},               {ICON_RESET, "reset"},
        {ICON_ARROW_RIGHT, "arrow_right"},   {ICON_PLAY_PLAIN, "play_plain"},
        {ICON_PAUSE_PLAIN, "pause_plain"},   {ICON_LIGHTNING, "lightning"},
        {ICON_ARROW_LEFT, "arrow_left"},     {ICON_BRAND, "Ymaui_wordmark_small"},
        {ICON_BRAND_LARGE, "Ymaui_wordmark"},
    };
    for (const auto& ic : icons) {
        renderer.loadCoverImage(ic.slot, baseDir_ + "assets/icons/" + ic.file + ".png");
    }
    audio_.init(baseDir_);
    audio_.setVolume(volume_);
    likeToken_ = audio_.token();
    likeWorker_ = std::thread([this] { likeWorkerMain(); });
    static const struct {
        const char* id;
        float hue;
        float energy;
    } initialHues[] = {
        {"149121495", 188.f, 0.881f}, {"14496707", 32.f, 0.956f},
        {"134046699", 70.f, 0.85f},   {"120544628", 53.f, 0.85f},
        {"134907332", 160.f, 0.85f},  {"45702395", 128.f, 0.718f},
    };
    for (const auto& entry : initialHues) {
        const auto& all = allTracks();
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            if (all[i].yandexId == entry.id) {
                hueEnergyOverrides_[i] = {entry.hue, entry.energy};
                break;
            }
        }
    }
    if (!likeToken_.empty()) {
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            LikeJob job;
            job.refresh = true;
            likeJobs_.push_back(job);
        }
        likeCv_.notify_one();
        requestWaveSession(false, playing_);
        requestAccountLibrary();
    } else {
        authOverlay_ = true;
        hasInstalledSession_ = !yandexInstalledMusicToken().empty();
    }
}

void App::loadAppSettings() {
    disableIntroAnimation_ = false;
    waveVibrationEnabled_ = true;
    waveFixedHue_ = -1.f;
    std::ifstream f(baseDir_ + "Ymaui-settings.ini");
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.rfind("intro_animation=", 0) == 0) {
            disableIntroAnimation_ = line.substr(16) == "0";
        } else if (line.rfind("wave_vibration=", 0) == 0) {
            waveVibrationEnabled_ = line.substr(15) != "0";
        } else if (line.rfind("wave_hue=", 0) == 0) {
            waveFixedHue_ = std::strtof(line.substr(9).c_str(), nullptr);
            if (waveFixedHue_ < 0.f) waveFixedHue_ = -1.f;
        }
    }
}

void App::saveAppSettings() {
    std::ofstream f(baseDir_ + "Ymaui-settings.ini", std::ios::trunc);
    if (!f) return;
    f << "intro_animation=" << (disableIntroAnimation_ ? 0 : 1) << "\n";
    f << "wave_vibration=" << (waveVibrationEnabled_ ? 1 : 0) << "\n";
    f << "wave_hue=" << waveFixedHue_ << "\n";
}

void App::scheduleTrackCoverRetry(int index) {
    if (index < 0 || index >= trackCount()) return;
    if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 0;
    if (index >= static_cast<int>(coverAttempts_.size()) ||
        index >= static_cast<int>(coverRetryAt_.size())) {
        if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
        return;
    }
    static constexpr double kRetryDelays[] = {2.0, 5.0, 10.0, 20.0};
    constexpr int kRetryCount = static_cast<int>(sizeof(kRetryDelays) / sizeof(kRetryDelays[0]));
    const int failed = ++coverAttempts_[index];
    if (failed > kRetryCount) {
        coverTried_[index] = 1;
        coverRetryAt_[index] = 0.0;
        return;
    }
    coverRetryAt_[index] = now_ + kRetryDelays[failed - 1];
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[cover] retry track=%s attempt=%d in %.0fs\n",
                 track(index).yandexId.c_str(), failed, kRetryDelays[failed - 1]);
#endif
}

void App::ensureCover(int index) {
    if (!renderer_ || index < 0 || index >= trackCount()) return;
    if (index < static_cast<int>(coverTried_.size()) && coverTried_[index]) return;
    if (renderer_->hasCoverImage(index)) return;
    const int staticN = static_cast<int>(allTracks().size());
    if (index < staticN) {
        if (index >= static_cast<int>(staticCoverUrls_.size()) ||
            index >= static_cast<int>(staticCoverPaths_.size()) ||
            index >= static_cast<int>(staticCoverQueued_.size())) {
            return;
        }
        if (!staticCoverUrls_[index].empty()) {
            if (index < static_cast<int>(coverRetryAt_.size()) && coverRetryAt_[index] > now_) return;
            if (!staticCoverPaths_[index].empty()) {
                if (renderer_->loadCoverImage(index, staticCoverPaths_[index])) {
                    if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
                    if (index < static_cast<int>(coverAttempts_.size())) coverAttempts_[index] = 0;
                    return;
                }
                deleteUtf8File(staticCoverPaths_[index]);
                staticCoverPaths_[index].clear();
                staticCoverQueued_[index] = 0;
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[cover] unreadable track=%s, scheduling retry\n",
                             track(index).yandexId.c_str());
#endif
                scheduleTrackCoverRetry(index);
                return;
            }
            if (!staticCoverQueued_[index]) {
                queueCoverDownload(index, staticCoverUrls_[index],
                                   liveTrackCoverPath(baseDir_, track(index).yandexId), false);
                staticCoverQueued_[index] = 1;
            }
            return;
        }
        if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
        renderer_->loadCoverImage(index, baseDir_ + "assets/covers/" + allTracks()[index].id + ".jpg");
        return;
    }
    const size_t d = static_cast<size_t>(index - staticN);
    if (d >= dynamicCoverPaths_.size()) return;
    if (index < static_cast<int>(coverRetryAt_.size()) && coverRetryAt_[index] > now_) return;
    if (!dynamicCoverPaths_[d].empty()) {
        if (renderer_->loadCoverImage(index, dynamicCoverPaths_[d])) {
            if (index < static_cast<int>(coverTried_.size())) coverTried_[index] = 1;
            if (index < static_cast<int>(coverAttempts_.size())) coverAttempts_[index] = 0;
            return;
        }
        // A broken cached image (or a transient texture failure) must not stick forever.
        deleteUtf8File(dynamicCoverPaths_[d]);
        dynamicCoverPaths_[d].clear();
        if (d < dynamicCoverQueued_.size()) dynamicCoverQueued_[d] = 0;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] unreadable track=%s, scheduling retry\n",
                     track(index).yandexId.c_str());
#endif
        scheduleTrackCoverRetry(index);
        return;
    }
    if (d < dynamicCoverUrls_.size() && !dynamicCoverUrls_[d].empty()) {
        if (d < dynamicCoverQueued_.size() && !dynamicCoverQueued_[d]) {
            queueCoverDownload(index, dynamicCoverUrls_[d],
                               liveTrackCoverPath(baseDir_, track(index).yandexId), false);
            dynamicCoverQueued_[d] = 1;
        }
    } else if (index < static_cast<int>(coverTried_.size())) {
        coverTried_[index] = 1;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] no url for track=%s\n", track(index).yandexId.c_str());
#endif
    }
}

void App::prefetchCovers() {
    if (!renderer_) return;
    auto ready = [&](int id) {
        return id >= 0 && id < trackCount() && id < static_cast<int>(coverTried_.size()) &&
               coverTried_[id];
    };
    int one = -1;
    if (screen_ == SCR_WAVE) {
        const int candidates[4] = {
            current_,
            queue_.empty() ? -1 : queue_[(queueIndex_ + static_cast<int>(queue_.size()) - 1) %
                                         static_cast<int>(queue_.size())],
            queue_.empty() ? -1 : queue_[(queueIndex_ + 1) % static_cast<int>(queue_.size())],
            queue_.empty() ? -1 : queue_[(queueIndex_ + 2) % static_cast<int>(queue_.size())],
        };
        for (int id : candidates) {
            if (!ready(id)) {
                one = id;
                break;
            }
        }
        if (one >= 0) ensureCover(one);
        return;
    }
    if (lastListTop_ < 0.f) return;
    std::vector<int> ids;
    if (screen_ == SCR_LIKED) {
        ids = visibleLikedIds();
    } else if (screen_ == SCR_PLAYLIST) {
        const auto& playlists = playlistsNow();
        if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
        ids = playlists[selectedPlaylist_].tracks;
    } else {
        return;
    }
    const float rowH = 58.f;
    const float viewBottom = static_cast<float>(height_) - 92.f;
    const int first = std::max(0, static_cast<int>(std::floor((scroll_ - lastListTop_) / rowH)));
    const int last =
        static_cast<int>(std::ceil((scroll_ + viewBottom - lastListTop_) / rowH));
    for (int i = last + 1; i < static_cast<int>(ids.size()) && i <= last + 12; ++i) {
        if (!ready(ids[i])) {
            ensureCover(ids[i]);
            return;
        }
    }
    for (int i = first - 1; i >= 0 && i >= first - 6; --i) {
        if (!ready(ids[i])) {
            ensureCover(ids[i]);
            return;
        }
    }
}

void App::likeWorkerMain() {
    for (;;) {
        LikeJob job;
        {
            std::unique_lock<std::mutex> lock(likeMutex_);
            likeCv_.wait(lock, [&] { return likeQuit_ || !likeJobs_.empty(); });
            if (likeQuit_) return;
            job = likeJobs_.front();
            likeJobs_.pop_front();
        }
        LikeOutcome out;
        out.index = job.index;
        out.target = job.target;
        out.gen = job.gen;
        out.refresh = job.refresh;
        out.waveOp = job.waveOp;
        out.playlistKind = job.playlistKind;
        out.playlistTitle = job.playlistTitle;
        out.trackId = job.trackId;
        if (job.waveOp != 0) {
            YandexWaveResult wr;
            if (job.waveOp == 1) {
                out.ok = yandexWaveNewSession(likeToken_, job.waveSeeds, wr, out.error);
            } else if (job.waveOp == 2) {
                out.ok = yandexWaveNextTracks(likeToken_, job.waveSessionId, wr, out.error);
            } else if (job.waveOp == 3) {
                out.ok = yandexWaveSendFeedback(likeToken_, job.waveSessionId, job.waveFeedback,
                                                out.error);
            } else if (job.waveOp == 4) {
                out.ok = yandexValidateToken(job.authToken, out.accountUid, out.accountName,
                                             out.error);
            } else if (job.waveOp == 5) {
                out.ok = yandexDownloadCover(job.coverUrl, job.coverPath, out.error);
            } else if (job.waveOp == 6) {
                out.ok = yandexFetchAccountLibrary(likeToken_, out.library, out.error);
            } else if (job.waveOp == 7) {
                out.ok = yandexFetchPlaylistTracks(likeToken_, job.playlistUid, job.playlistKind,
                                                   out.playlistTracks, &out.revision, out.error);
            } else if (job.waveOp == 8) {
                int kind = 0;
                long long revision = 0;
                out.ok = yandexCreatePlaylist(likeToken_, job.playlistUid, job.playlistTitle, kind,
                                              revision, out.error);
                out.createdKind = kind;
                out.revision = revision;
                if (out.ok && !job.trackId.empty()) {
                    long long newRevision = revision;
                    out.ok = yandexAddTrackToPlaylist(likeToken_, job.playlistUid, kind, revision,
                                                      job.trackId, newRevision, out.error);
                    out.revision = newRevision;
                }
            } else if (job.waveOp == 9) {
                long long newRevision = job.revision;
                out.ok = yandexAddTrackToPlaylist(likeToken_, job.playlistUid, job.playlistKind,
                                                  job.revision, job.trackId, newRevision, out.error);
                out.revision = newRevision;
            } else if (job.waveOp == 10) {
                out.ok = yandexSetTrackDislike(likeToken_, job.trackId, job.target, out.error);
            } else if (job.waveOp == 11) {
                out.ok = yandexSearchTracks(likeToken_, job.query, out.searchTracks, out.error);
            } else if (job.waveOp == 12) {
                out.ok = yandexRemoveTrackFromPlaylist(likeToken_, job.playlistUid, job.playlistKind,
                                                       job.trackId, out.revision, out.error);
            } else if (job.waveOp == 13) {
                out.ok = yandexRenamePlaylist(likeToken_, job.playlistUid, job.playlistKind,
                                              job.playlistTitle, out.error);
            } else if (job.waveOp == 14) {
                out.ok = yandexDeletePlaylist(likeToken_, job.playlistUid, job.playlistKind,
                                              out.error);
            }
            out.query = job.query;
            if (job.waveOp == 1 || job.waveOp == 2) {
                out.waveSessionId = wr.sessionId.empty() ? job.waveSessionId : wr.sessionId;
                out.waveBatchId = wr.batchId;
                out.waveName = wr.name;
                out.waveSeeds = wr.seeds;
                out.waveTracks = std::move(wr.tracks);
            }
        } else if (job.refresh) {
            out.ok = yandexFetchLikedTrackIds(likeToken_, out.likedIds, out.error);
        } else {
            out.ok = yandexSetTrackLike(likeToken_, job.trackId, job.target, out.error);
        }
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            likeOutcomes_.push_back(std::move(out));
        }
    }
}

int App::indexForYandexId(const std::string& yandexId) const {
    const auto& all = allTracks();
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        if (all[i].yandexId == yandexId) return i;
    }
    const auto it = dynamicByYandexId_.find(yandexId);
    return it == dynamicByYandexId_.end() ? -1 : it->second;
}

std::vector<int> App::visibleLikedIds() const {
    if (accountLibraryLoaded_) {
        std::vector<int> ids;
        for (const int i : accountLikedOrder_) {
            if (i < 0 || i >= trackCount() || i >= static_cast<int>(liked_.size()) || !liked_[i]) {
                continue;
            }
            if (trackMatchesQuery(track(i), query_)) ids.push_back(i);
        }
        return ids;
    }
    std::vector<int> ids = filteredLiked(liked_, query_, filter_);
    if (filter_ != 0) return ids;
    const int staticN = static_cast<int>(allTracks().size());
    for (int i = staticN; i < trackCount(); ++i) {
        if (i >= static_cast<int>(liked_.size()) || !liked_[i]) continue;
        if (trackMatchesQuery(track(i), query_)) ids.push_back(i);
    }
    return ids;
}

int App::ensureLiveTrack(const YandexWaveTrack& wt) {
    const int existing = indexForYandexId(wt.id);
    if (existing >= 0) {
        if (wt.hue >= 0.f) hueEnergyOverrides_[existing] = {wt.hue, wt.energy};
        const int staticN = static_cast<int>(allTracks().size());
        if (existing >= staticN && !wt.coverUrl.empty()) {
            const size_t d = static_cast<size_t>(existing - staticN);
            if (d < dynamicCoverUrls_.size() && dynamicCoverUrls_[d].empty()) {
                dynamicCoverUrls_[d] = wt.coverUrl;
            }
        } else if (existing < staticN && !wt.coverUrl.empty() &&
                   existing < static_cast<int>(staticCoverUrls_.size()) &&
                   staticCoverUrls_[existing].empty()) {
            staticCoverUrls_[existing] = wt.coverUrl;
            if (existing < static_cast<int>(coverTried_.size())) coverTried_[existing] = 0;
            if (existing < static_cast<int>(coverAttempts_.size())) coverAttempts_[existing] = 0;
            if (existing < static_cast<int>(coverRetryAt_.size())) coverRetryAt_[existing] = 0.0;
            if (existing < static_cast<int>(staticCoverQueued_.size())) {
                staticCoverQueued_[existing] = 0;
            }
            if (existing < static_cast<int>(staticCoverPaths_.size())) {
                staticCoverPaths_[existing].clear();
            }
        }
        return existing;
    }
    // Slots 770..3799 belong to runtime tracks; liked/playlist/icon art starts at 3800.
    if (dynamicTracks_.size() >= 3000) return -1;
    const int staticN = static_cast<int>(allTracks().size());
    Track t;
    t.id = "live_" + wt.id;
    t.yandexId = wt.id;
    t.title = wt.title.empty() ? "Без названия" : wt.title;
    t.artist = wt.artist.empty() ? "Яндекс Музыка" : wt.artist;
    t.duration = std::max(1, wt.durationMs / 1000);
    t.art = ART_ORB;
    t.pal = moodPalette(0);
    t.hue = wt.hue;
    t.energy = wt.energy;
    const int index = staticN + static_cast<int>(dynamicTracks_.size());
    dynamicTracks_.push_back(std::move(t));
    dynamicCoverPaths_.push_back(wt.coverPath);
    dynamicCoverUrls_.push_back(wt.coverUrl);
    dynamicCoverQueued_.push_back(0);
    dynamicByYandexId_[wt.id] = index;
    liked_.push_back(wt.liked ? 1 : 0);
    coverTried_.push_back(0);
    coverAttempts_.push_back(0);
    coverRetryAt_.push_back(0.0);
    if (wt.hue >= 0.f) hueEnergyOverrides_[index] = {wt.hue, wt.energy};
    return index;
}

std::vector<std::string> App::waveSeedsFromPrefs() const {
    static const char* activities[] = {
        "activity:wake-up", "activity:road-trip", "activity:work-background",
        "activity:workout", "activity:fall-asleep",
    };
    static const char* diversity[] = {
        "settingDiversity:favorite", "settingDiversity:discover", "settingDiversity:popular",
    };
    static const char* moods[] = {
        "settingMoodEnergy:active", "settingMoodEnergy:fun", "settingMoodEnergy:calm",
        "settingMoodEnergy:sad",
    };
    static const char* languages[] = {
        "settingLanguage:russian", "settingLanguage:not-russian", "settingLanguage:without-words",
    };
    std::vector<std::string> seeds{"user:onyourwave"};
    if (prefs_.act >= 0 && prefs_.act < 5) seeds.emplace_back(activities[prefs_.act]);
    if (prefs_.chr >= 0 && prefs_.chr < 3) seeds.emplace_back(diversity[prefs_.chr]);
    if (prefs_.mood >= 0 && prefs_.mood < 4) seeds.emplace_back(moods[prefs_.mood]);
    if (prefs_.lang >= 0 && prefs_.lang < 3) seeds.emplace_back(languages[prefs_.lang]);
    return seeds;
}

void App::queueWaveFeedback(const std::string& type, int index, double played, double total) {
    if (!waveSessionActive_ || waveSessionId_.empty() || queueContext_ != 0 || index < 0) return;
    const auto it = waveTrackBatch_.find(index);
    if (it == waveTrackBatch_.end() || it->second.empty()) return;
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    YandexWaveFeedback fb;
    fb.type = type;
    fb.trackId = track(index).yandexId;
    fb.batchId = it->second;
    fb.from = "user:onyourwave";
    fb.playedSeconds = played;
    fb.totalSeconds = total;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 3;
        job.waveSessionId = waveSessionId_;
        job.waveFeedback = fb;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::noteWavePlaybackStarted() {
    if (queueContext_ != 0 || !waveSessionActive_) return;
    if (waveStarted_.insert(current_).second) queueWaveFeedback("trackStarted", current_);
}

void App::requestWaveSession(bool userRequest, bool keepPlaying) {
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    if (userRequest && queueContext_ == 0 && waveSessionActive_ && waveStarted_.count(current_)) {
        queueWaveFeedback("skip", current_, progress_, currentDuration());
        waveStarted_.erase(current_);
    }
    const unsigned long long gen = ++waveNewGen_;
    ++waveNextGen_;
    waveCreating_ = true;
    waveFetching_ = false;
    waveRequestUser_ = userRequest;
    waveRequestPlaying_ = keepPlaying;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    hasSavedWave_ = false;
    savedWaveQueue_.clear();
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 1;
        job.gen = gen;
        job.waveSeeds = waveSeedOverride_.empty() ? waveSeedsFromPrefs() : waveSeedOverride_;
        likeJobs_.push_back(std::move(job));
    }
    waveSeedOverride_.clear();
    likeCv_.notify_one();
}

void App::requestWaveNext(bool urgent) {
    if (queueContext_ != 0 || !waveSessionActive_ || waveSessionId_.empty()) return;
    if (waveFetching_ || waveCreating_ || likeToken_.empty() || !likeWorker_.joinable()) return;
    if (!urgent && now_ - waveNextAt_ < 1.8) return;
    waveFetching_ = true;
    waveNextAt_ = now_;
    const unsigned long long gen = ++waveNextGen_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.waveOp = 2;
        job.gen = gen;
        job.waveSessionId = waveSessionId_;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyWaveSession(const LikeOutcome& outcome) {
    if (!outcome.ok || outcome.waveSessionId.empty()) return;
    if (!waveRequestUser_ && (queueContext_ != 0 || audioState_ != AUDIO_EMPTY || audioTrack_ >= 0 ||
                              playing_)) {
        waveSessionActive_ = false;
        return;
    }
    std::vector<int> ids;
    for (const auto& wt : outcome.waveTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || containsInt(ids, idx)) continue;
        ids.push_back(idx);
        waveTrackBatch_[idx] = wt.batchId.empty() ? outcome.waveBatchId : wt.batchId;
    }
    if (ids.empty()) {
        waveSessionActive_ = false;
        return;
    }
    waveSessionActive_ = true;
    waveSessionId_ = outcome.waveSessionId;
    waveName_ = outcome.waveName.empty() ? "Моя волна" : outcome.waveName;
    waveSeeds_ = outcome.waveSeeds.empty() ? waveSeedsFromPrefs() : outcome.waveSeeds;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] session name='%s' tracks=%zu seeds=%zu first=%d id=%s\n",
                 waveName_.c_str(), ids.size(), waveSeeds_.size(), ids[0],
                 track(ids[0]).yandexId.c_str());
#endif
    waveCreating_ = false;
    waveFetching_ = false;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    waveNextAt_ = -10.0;
    ++waveNextGen_;
    hasSavedWave_ = false;
    savedWaveQueue_.clear();
    waveStarted_.clear();
    waveTrackBatch_.clear();
    for (const auto& wt : outcome.waveTracks) {
        const int idx = indexForYandexId(wt.id);
        if (idx >= 0) waveTrackBatch_[idx] = wt.batchId.empty() ? outcome.waveBatchId : wt.batchId;
    }
    queueContext_ = 0;
    queue_ = ids;
    queueIndex_ = 0;
    current_ = queue_[0];
    progress_ = 0.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    if (waveRequestUser_) {
        playing_ = waveRequestPlaying_;
        beginAudio(current_, playing_);
    }
}

void App::appendWaveBatch(const std::vector<YandexWaveTrack>& tracks) {
    int added = 0;
    for (const auto& wt : tracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || containsInt(queue_, idx)) continue;
        queue_.push_back(idx);
        waveTrackBatch_[idx] = wt.batchId.empty() ? std::string() : wt.batchId;
        ++added;
    }
    if (added == 0) {
        waveNextAt_ = now_ + 1.2;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] appended=0 (all duplicates) queue=%zu\n", queue_.size());
#endif
        return;
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] appended=%d queue=%zu remaining=%zu\n", added, queue_.size(),
                 queue_.size() - static_cast<size_t>(queueIndex_ + 1));
#endif
    if (!wavePendingAdvance_) return;
    const bool autoAdv = wavePendingAdvanceAuto_;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    if (queueIndex_ + 1 >= static_cast<int>(queue_.size())) return;
    ++queueIndex_;
    current_ = queue_[queueIndex_];
    progress_ = 0.0;
    if (autoAdv) playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::saveWaveForSource() {
    if (queueContext_ != 0 || !waveSessionActive_ || hasWaveSource() || queue_.empty()) return;
    hasSavedWave_ = true;
    savedWaveQueue_ = queue_;
    savedWaveIndex_ = queueIndex_ + 1;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[wave] save for source: queue=%zu resume=%d\n", queue_.size(),
                 savedWaveIndex_);
#endif
    if (waveStarted_.erase(current_)) queueWaveFeedback("skip", current_, progress_, currentDuration());
}

bool App::resumeSavedWave() {
    if (!hasSavedWave_ || savedWaveQueue_.empty() || !waveSessionActive_) return false;
    hasSavedWave_ = false;
    queueContext_ = 0;
    queue_ = savedWaveQueue_;
    savedWaveQueue_.clear();
    progress_ = 0.0;
    wavePendingAdvance_ = false;
    wavePendingAdvanceAuto_ = false;
    waveNextAt_ = -10.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    if (savedWaveIndex_ >= 0 && savedWaveIndex_ < static_cast<int>(queue_.size())) {
        queueIndex_ = savedWaveIndex_;
        current_ = queue_[queueIndex_];
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] resume: queue=%zu index=%d current=%d\n", queue_.size(),
                     queueIndex_, current_);
#endif
        beginAudio(current_, playing_);
    } else {
        queueIndex_ = static_cast<int>(queue_.size()) - 1;
        current_ = queue_[queueIndex_];
        wavePendingAdvance_ = true;
        wavePendingAdvanceAuto_ = false;
        audio_.stop();
        audioState_ = AUDIO_EMPTY;
        audioTrack_ = -1;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[wave] resume at end: queue=%zu, requesting next batch\n",
                     queue_.size());
#endif
        requestWaveNext(true);
    }
    return true;
}

const std::vector<Playlist>& App::playlistsNow() const {
    return accountLibraryLoaded_ ? accountPlaylists_ : userPlaylists();
}

std::vector<std::string> App::likedFilterNamesNow() const {
    if (accountLibraryLoaded_) return {"Всё"};
    std::vector<std::string> names;
    for (const auto& f : playlistFilters()) names.push_back(f);
    return names;
}

void App::openPlaylist(int index) {
    const auto& playlists = playlistsNow();
    if (index < 0 || index >= static_cast<int>(playlists.size())) return;
    selectedPlaylist_ = index;
    goScreen(SCR_PLAYLIST);
    if (accountLibraryLoaded_ && index < static_cast<int>(accountPlaylists_.size())) {
        requestPlaylistTracks(index);
    }
}

void App::queueCoverDownload(int index, const std::string& url, const std::string& path,
                             bool playlist) {
    if (!likeWorker_.joinable() || url.empty() || path.empty()) return;
    LikeJob job;
    job.waveOp = 5;
    job.index = playlist ? -1 - index : index;
    if (playlist && index >= 0 && index < static_cast<int>(accountPlaylists_.size())) {
        job.playlistKind = accountPlaylists_[index].kind;
    }
    job.coverUrl = url;
    job.coverPath = path;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::schedulePlaylistCoverRetry(int index) {
    if (index < 0 || index >= static_cast<int>(playlistCoverTried_.size())) return;
    playlistCoverTried_[index] = 0;
    if (index >= static_cast<int>(playlistCoverAttempts_.size()) ||
        index >= static_cast<int>(playlistCoverRetryAt_.size())) {
        playlistCoverTried_[index] = 1;
        return;
    }
    static constexpr double kRetryDelays[] = {2.0, 5.0, 10.0, 20.0};
    constexpr int kRetryCount = static_cast<int>(sizeof(kRetryDelays) / sizeof(kRetryDelays[0]));
    const int failed = ++playlistCoverAttempts_[index];
    if (failed > kRetryCount) {
        playlistCoverTried_[index] = 1;
        playlistCoverRetryAt_[index] = 0.0;
        return;
    }
    playlistCoverRetryAt_[index] = now_ + kRetryDelays[failed - 1];
#ifdef YMAUI_CONSOLE
    const int kind = index < static_cast<int>(accountPlaylists_.size())
                         ? accountPlaylists_[index].kind
                         : 0;
    std::fprintf(stderr, "[cover] retry playlist kind=%d attempt=%d in %.0fs\n", kind, failed,
                 kRetryDelays[failed - 1]);
#endif
}

void App::ensurePlaylistCover(int index) {
    if (!accountLibraryLoaded_ || index < 0 ||
        index >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const size_t n = accountPlaylists_.size();
    if (playlistCoverUrls_.size() < n) {
        playlistCoverUrls_.resize(n);
        playlistCoverPaths_.resize(n);
        playlistCoverTried_.resize(n, 0);
        playlistCoverQueued_.resize(n, 0);
        playlistCoverLoaded_.resize(n, 0);
        playlistCoverAttempts_.resize(n, 0);
        playlistCoverRetryAt_.resize(n, 0.0);
    }
    if (playlistCoverLoaded_[index]) return;
    if (playlistCoverTried_[index]) return;
    if (index < static_cast<int>(playlistCoverRetryAt_.size()) &&
        playlistCoverRetryAt_[index] > now_) {
        return;
    }
    if (!playlistCoverPaths_[index].empty()) {
        if (renderer_ &&
            renderer_->loadCoverImage(kPlaylistCoverBase + index, playlistCoverPaths_[index])) {
            playlistCoverLoaded_[index] = 1;
            if (index < static_cast<int>(playlistCoverAttempts_.size())) {
                playlistCoverAttempts_[index] = 0;
            }
            return;
        }
        deleteUtf8File(playlistCoverPaths_[index]);
        playlistCoverPaths_[index].clear();
        playlistCoverQueued_[index] = 0;
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[cover] unreadable playlist kind=%d, scheduling retry\n",
                     accountPlaylists_[index].kind);
#endif
        schedulePlaylistCoverRetry(index);
        return;
    }
    if (!playlistCoverUrls_[index].empty() && !playlistCoverQueued_[index]) {
        const std::string path = livePlaylistCoverPath(baseDir_, accountUid_,
                                                       accountPlaylists_[index].kind);
        queueCoverDownload(index, playlistCoverUrls_[index], path, true);
        playlistCoverQueued_[index] = 1;
    } else if (playlistCoverUrls_[index].empty()) {
        playlistCoverTried_[index] = 1;
    }
}

void App::requestAccountLibrary() {
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    if (accountLibraryFetching_) {
        libraryRefreshPending_ = true;
        return;
    }
    accountLibraryFetching_ = true;
    LikeJob job;
    job.waveOp = 6;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyAccountLibrary(const LikeOutcome& outcome) {
    accountLibraryFetching_ = false;
    if (!outcome.ok) {
        if (!accountLibraryLoaded_ &&
            (outcome.error.find("401") != std::string::npos ||
             outcome.error.find("403") != std::string::npos)) {
            authOverlay_ = true;
            authError_ = "Сохранённый вход больше не действует — вставьте новый токен.";
            hasInstalledSession_ = !yandexInstalledMusicToken().empty();
        }
        return;
    }
    accountUid_ = outcome.library.uid;
    accountName_ = outcome.library.name;
    accountLibraryLoaded_ = true;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] account=%s playlists=%zu liked=%zu\n",
                 accountName_.c_str(), outcome.library.playlists.size(),
                 outcome.library.likedTracks.size());
#endif
    libraryRefreshAt_ = now_;
    const std::vector<Playlist> oldPlaylists = accountPlaylists_;
    const std::vector<std::string> oldCoverUrls = playlistCoverUrls_;
    const std::vector<std::string> oldCoverPaths = playlistCoverPaths_;
    const std::vector<uint8_t> oldCoverLoaded = playlistCoverLoaded_;
    const std::vector<uint8_t> oldCoverTried = playlistCoverTried_;
    const std::vector<uint8_t> oldCoverQueued = playlistCoverQueued_;
    const std::vector<uint8_t> oldCoverAttempts = playlistCoverAttempts_;
    const std::vector<double> oldCoverRetryAt = playlistCoverRetryAt_;
    const int oldSelectedKind =
        (selectedPlaylist_ >= 0 && selectedPlaylist_ < static_cast<int>(oldPlaylists.size()))
            ? oldPlaylists[selectedPlaylist_].kind
            : 0;
    const int oldQueueKind =
        (queueContext_ == 3 && queuePlaylistIndex_ >= 0 &&
         queuePlaylistIndex_ < static_cast<int>(oldPlaylists.size()))
            ? oldPlaylists[queuePlaylistIndex_].kind
            : 0;
    accountPlaylists_.clear();
    for (const auto& p : outcome.library.playlists) {
        if (accountPlaylists_.size() >= 50) break;
        Playlist pl;
        pl.title = p.title;
        pl.kind = p.kind;
        pl.trackCount = p.trackCount;
        pl.revision = p.revision;
        accountPlaylists_.push_back(std::move(pl));
    }
    playlistCoverUrls_.clear();
    playlistCoverPaths_.clear();
    playlistCoverLoaded_.clear();
    playlistCoverTried_.clear();
    playlistCoverQueued_.clear();
    playlistCoverAttempts_.clear();
    playlistCoverRetryAt_.clear();
    for (size_t i = 0; i < accountPlaylists_.size() &&
                       i < outcome.library.playlists.size();
         ++i) {
        const auto& p = outcome.library.playlists[i];
        playlistCoverUrls_.push_back(p.coverUrl);
        playlistCoverPaths_.push_back({});
        playlistCoverLoaded_.push_back(0);
        playlistCoverTried_.push_back(0);
        playlistCoverQueued_.push_back(0);
        playlistCoverAttempts_.push_back(0);
        playlistCoverRetryAt_.push_back(0.0);
        for (size_t old = 0; old < oldPlaylists.size(); ++old) {
            if (oldPlaylists[old].kind != p.kind) continue;
            accountPlaylists_[i].tracks = oldPlaylists[old].tracks;
            accountPlaylists_[i].revision =
                std::max(accountPlaylists_[i].revision, oldPlaylists[old].revision);
            accountPlaylists_[i].trackCount =
                std::max(accountPlaylists_[i].trackCount,
                         static_cast<int>(oldPlaylists[old].tracks.size()));
            if (old < oldCoverUrls.size() && oldCoverUrls[old] == p.coverUrl &&
                old < oldCoverPaths.size()) {
                playlistCoverPaths_[i] = oldCoverPaths[old];
                if (old < oldCoverLoaded.size()) playlistCoverLoaded_[i] = oldCoverLoaded[old];
                if (old < oldCoverTried.size()) playlistCoverTried_[i] = oldCoverTried[old];
                if (old < oldCoverQueued.size()) playlistCoverQueued_[i] = oldCoverQueued[old];
                if (old < oldCoverAttempts.size()) {
                    playlistCoverAttempts_[i] = oldCoverAttempts[old];
                }
                if (old < oldCoverRetryAt.size()) playlistCoverRetryAt_[i] = oldCoverRetryAt[old];
            }
            break;
        }
    }
    std::fill(playlistCoverLoaded_.begin(), playlistCoverLoaded_.end(), 0);
    if (oldSelectedKind > 0) {
        for (int i = 0; i < static_cast<int>(accountPlaylists_.size()); ++i) {
            if (accountPlaylists_[i].kind == oldSelectedKind) {
                selectedPlaylist_ = i;
                break;
            }
        }
    }
    if (oldQueueKind > 0) {
        for (int i = 0; i < static_cast<int>(accountPlaylists_.size()); ++i) {
            if (accountPlaylists_[i].kind == oldQueueKind) {
                queuePlaylistIndex_ = i;
                break;
            }
        }
    }
    std::vector<std::pair<int, uint8_t>> pendingLiked;
    for (const int idx : pendingLikes_) {
        if (idx >= 0 && idx < static_cast<int>(liked_.size())) {
            pendingLiked.push_back({idx, liked_[idx]});
        }
    }
    std::fill(liked_.begin(), liked_.end(), 0);
    std::vector<int> order;
    for (const auto& wt : outcome.library.likedTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx < 0 || idx >= static_cast<int>(liked_.size())) continue;
        if (!containsInt(order, idx)) order.push_back(idx);
    }
    for (const int idx : order) liked_[idx] = 1;
    for (const auto& pending : pendingLiked) {
        const int idx = pending.first;
        if (idx < 0 || idx >= static_cast<int>(liked_.size())) continue;
        liked_[idx] = pending.second;
        order.erase(std::remove(order.begin(), order.end(), idx), order.end());
        if (pending.second) order.insert(order.begin(), idx);
    }
    accountLikedOrder_ = std::move(order);
    dislikedYandexIds_.clear();
    for (const std::string& id : outcome.library.dislikedIds) dislikedYandexIds_.insert(id);
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] liked-order=%zu first=%s\n", accountLikedOrder_.size(),
                 accountLikedOrder_.empty() ? "" : track(accountLikedOrder_.front()).yandexId.c_str());
#endif
    filter_ = 0;
    if (selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) selectedPlaylist_ = 0;
    playlistLoading_ = false;
    playlistLoadingIndex_ = -1;
    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
        accountPlaylists_[selectedPlaylist_].tracks.empty()) {
        requestPlaylistTracks(selectedPlaylist_);
    }
    if (selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) selectedPlaylist_ = 0;
    if (playlistMenuIndex_ >= static_cast<int>(accountPlaylists_.size())) {
        playlistMenuPage_ = -1;
        playlistMenuIndex_ = -1;
    }
    if (libraryRefreshPending_) {
        libraryRefreshPending_ = false;
        requestAccountLibrary();
    }
}

void App::requestPlaylistTracks(int index) {
    if (!accountLibraryLoaded_ || index < 0 || index >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    if (accountPlaylists_[index].kind <= 0) return;
    if (playlistLoading_ && playlistLoadingIndex_ == index) return;
    playlistLoading_ = true;
    playlistLoadingIndex_ = index;
    LikeJob job;
    job.waveOp = 7;
    job.index = index;
    job.gen = ++playlistLoadGen_;
    job.playlistUid = accountUid_;
    job.playlistKind = accountPlaylists_[index].kind;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::applyPlaylistTracks(const LikeOutcome& outcome) {
    if (outcome.gen != playlistLoadGen_) return;
    playlistLoading_ = false;
    playlistLoadingIndex_ = -1;
    const int index = outcome.index;
    if (!outcome.ok || index < 0 || index >= static_cast<int>(accountPlaylists_.size())) {
        if (!outcome.ok) toast("Не удалось загрузить плейлист");
        return;
    }
    Playlist& pl = accountPlaylists_[index];
    pl.tracks.clear();
    for (const auto& wt : outcome.playlistTracks) {
        const int idx = ensureLiveTrack(wt);
        if (idx >= 0 && !containsInt(pl.tracks, idx)) pl.tracks.push_back(idx);
    }
    pl.trackCount = static_cast<int>(pl.tracks.size());
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[library] playlist=%d kind=%d tracks=%d\n", index,
                 accountPlaylists_[index].kind, pl.trackCount);
#endif
    if (selectedPlaylist_ == index && pl.trackCount == 0) toast("В плейлисте нет доступных треков");
}

void App::openTrackMenu(int index) {
    if (index < 0 || index >= trackCount()) return;
    trackMenuIndex_ = index;
    trackMenuPage_ = 0;
    trackMenuScroll_ = 0;
    trackMenuAnim_ = 0.f;
    playlistName_.clear();
    newPlaylistOpen_ = false;
    playlistMenuPage_ = -1;
    playlistMenuIndex_ = -1;
    settingsOpen_ = false;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    searchFocused_ = false;
}

std::vector<int> App::waveSearchResults() const {
    std::vector<int> ids;
    if (waveQuery_.empty()) return ids;
    if (waveSearchFor_ == waveQuery_) {
        for (const int index : waveSearchApiResults_) {
            if (index >= 0 && index < trackCount() && !containsInt(ids, index)) ids.push_back(index);
        }
    }
    for (int i = 0; i < trackCount(); ++i) {
        if (!containsInt(ids, i) && trackMatchesQuery(track(i), waveQuery_)) ids.push_back(i);
    }
    return ids;
}

void App::requestTrackSearch(const std::string& query) {
    if (query.empty() || likeToken_.empty() || !likeWorker_.joinable()) return;
    waveSearchLoading_ = true;
    waveSearchFailed_ = false;
    LikeJob job;
    job.waveOp = 11;
    job.gen = ++waveSearchGen_;
    job.query = query;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::requestAddToPlaylist(int trackIndex, int playlistIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (trackIndex < 0 || trackIndex >= trackCount() || playlistIndex < 0 ||
        playlistIndex >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0) return;
    LikeJob job;
    job.waveOp = 9;
    job.index = trackIndex;
    job.trackId = track(trackIndex).yandexId;
    job.playlistUid = accountUid_;
    job.playlistKind = pl.kind;
    job.revision = pl.revision;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Добавляю в «" + pl.title + "»…");
}

void App::requestCreatePlaylist(const std::string& title, int trackIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    std::string clean = title;
    while (!clean.empty() && (clean.front() == ' ' || clean.front() == '\t')) clean.erase(clean.begin());
    while (!clean.empty() && (clean.back() == ' ' || clean.back() == '\t' || clean.back() == '\r' ||
                              clean.back() == '\n')) {
        clean.pop_back();
    }
    if (clean.empty() || utf8Count(clean) > 60) {
        toast("Введите название плейлиста (до 60 символов)");
        return;
    }
    if (trackIndex >= trackCount()) return;
    LikeJob job;
    job.waveOp = 8;
    job.index = trackIndex;
    if (trackIndex >= 0) job.trackId = track(trackIndex).yandexId;
    job.playlistUid = accountUid_;
    job.playlistTitle = clean;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Создаю плейлист «" + clean + "»…");
}

void App::requestRemoveTrackFromPlaylist(int trackIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (screen_ != SCR_PLAYLIST || selectedPlaylist_ < 0 ||
        selectedPlaylist_ >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    if (trackIndex < 0 || trackIndex >= trackCount()) return;
    const Playlist& pl = accountPlaylists_[selectedPlaylist_];
    if (pl.kind <= 0) return;
    LikeJob job;
    job.waveOp = 12;
    job.index = selectedPlaylist_;
    job.playlistUid = accountUid_;
    job.playlistKind = pl.kind;
    job.trackId = track(trackIndex).yandexId;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Удаляю трек из плейлиста…");
}

void App::requestRenamePlaylist(int playlistIndex, const std::string& title) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0) return;
    const std::string clean = trimSpaces(title);
    if (clean.empty() || utf8Count(clean) > 60) {
        toast("Введите название плейлиста (до 60 символов)");
        return;
    }
    LikeJob job;
    job.waveOp = 13;
    job.index = playlistIndex;
    job.playlistUid = accountUid_;
    job.playlistKind = pl.kind;
    job.playlistTitle = clean;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Переименовываю плейлист…");
}

void App::requestDeletePlaylist(int playlistIndex) {
    if (likeToken_.empty() || accountUid_.empty()) {
        toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(accountPlaylists_.size())) return;
    const Playlist& pl = accountPlaylists_[playlistIndex];
    if (pl.kind <= 0) return;
    LikeJob job;
    job.waveOp = 14;
    job.index = playlistIndex;
    job.playlistUid = accountUid_;
    job.playlistKind = pl.kind;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast("Удаляю плейлист «" + pl.title + "»…");
}

void App::submitPlaylistRename() {
    if (playlistMenuPage_ != 1 || playlistMenuIndex_ < 0 ||
        playlistMenuIndex_ >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const std::string clean = trimSpaces(playlistRename_);
    if (clean.empty()) {
        toast("Введите название плейлиста");
        return;
    }
    if (utf8Count(clean) > 60) {
        toast("Название плейлиста — до 60 символов");
        return;
    }
    const int index = playlistMenuIndex_;
    playlistMenuPage_ = -1;
    playlistMenuIndex_ = -1;
    requestRenamePlaylist(index, clean);
}

void App::requestToggleDislike(int trackIndex) {
    if (likeToken_.empty() || trackIndex < 0 || trackIndex >= trackCount()) {
        if (likeToken_.empty()) toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    const std::string id = track(trackIndex).yandexId;
    const bool target = dislikedYandexIds_.count(id) == 0;
    LikeJob job;
    job.waveOp = 10;
    job.index = trackIndex;
    job.trackId = id;
    job.target = target;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
    toast(target ? "Ставлю «не нравится»…" : "Убираю «не нравится»…");
}

void App::requestWaveByTrack(int trackIndex) {
    if (likeToken_.empty() || trackIndex < 0 || trackIndex >= trackCount()) {
        if (likeToken_.empty()) toast("Нужно войти в аккаунт Яндекс Музыки");
        return;
    }
    waveByTrack_ = true;
    waveByTrackSeed_ = trackIndex;
    waveByTrackTitle_ = track(trackIndex).title;
    prefs_ = Prefs{};
    waveSeedOverride_.clear();
    waveSeedOverride_.push_back("track:" + track(trackIndex).yandexId);
    requestWaveSession(true, playing_);
    goScreen(SCR_WAVE);
    toast("Моя волна по треку: " + track(trackIndex).title);
}

void App::pastePlaylistName() {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(playlistName_) >= 60) break;
                appendUtf8(playlistName_, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

void App::pasteWaveSearch() {
    const bool wasEmpty = waveQuery_.empty();
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(waveQuery_) >= 72) break;
                appendUtf8(waveQuery_, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    waveSearchScroll_ = 0;
    waveSearchLastInputAt_ = now_;
    if (wasEmpty) searchAnim_ = 0.f;
}

void App::pasteInto(std::string& destination, size_t maxChars) {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            for (const wchar_t* p = w; *p; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(destination) >= maxChars) break;
                appendUtf8(destination, static_cast<uint32_t>(ch));
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
}

void App::submitAuthToken(const std::string& token) {
    std::string t = token;
    const auto isSpace = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!t.empty() && isSpace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
    while (!t.empty() && isSpace(static_cast<unsigned char>(t.back()))) t.pop_back();
    if (t.size() < 30 || t.rfind("y0_", 0) != 0) {
        authError_ = "Нужен OAuth-токен Яндекса, начинающийся с y0_";
        return;
    }
    if (authBusy_) return;
    authPendingToken_ = std::move(t);
    authBusy_ = true;
    authError_.clear();
    LikeJob job;
    job.waveOp = 4;
    job.gen = ++authSeq_;
    job.authToken = authPendingToken_;
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::pasteAuthFromClipboard() {
    if (!OpenClipboard(nullptr)) {
        authError_ = "Не удалось открыть буфер обмена";
        return;
    }
    std::string token;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            bool inToken = false;
            for (const wchar_t* p = w; *p; ++p) {
                if (!inToken && p[0] == L'y' && p[1] == L'0' && p[2] == L'_') inToken = true;
                if (inToken) {
                    const wchar_t c = *p;
                    const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                                    (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
                    if (!ok) break;
                    token.push_back(static_cast<char>(c));
                }
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    if (token.empty()) {
        authError_ = "В буфере нет токена (скопируйте его и нажмите ещё раз)";
        return;
    }
    submitAuthToken(token);
}

void App::importInstalledAuth() {
    const std::string installed = yandexInstalledMusicToken();
    if (installed.empty()) {
        authError_ = "Яндекс Музыка на этом ПК не найдена или в неё не входили";
        hasInstalledSession_ = false;
        return;
    }
    submitAuthToken(installed);
}

void App::completeLogin(const LikeOutcome& outcome) {
    authBusy_ = false;
    if (!outcome.ok) {
        authError_ = outcome.error.empty() ? "Токен не подошёл" : outcome.error;
        authPendingToken_.clear();
        return;
    }
    std::string saveErr;
    if (!authSaveToken(authPendingToken_, baseDir_, saveErr)) {
        authError_ = saveErr;
        return;
    }
    audio_.setToken(authPendingToken_);
    likeToken_ = authPendingToken_;
    SecureZeroMemory(authPendingToken_.data(), authPendingToken_.size());
    authPendingToken_.clear();
    authOverlay_ = false;
    authDismissed_ = false;
    authError_.clear();
    std::fill(liked_.begin(), liked_.end(), 0);
    filter_ = 0;
    accountUid_ = outcome.accountUid;
    accountName_ = outcome.accountName;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[auth] login ok account=%s\n", accountName_.c_str());
#endif
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.refresh = true;
        likeJobs_.push_back(job);
    }
    likeCv_.notify_one();
    requestWaveSession(true, playing_);
    requestAccountLibrary();
}

void App::shutdown() {
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        likeQuit_ = true;
    }
    likeCv_.notify_all();
    if (likeWorker_.joinable()) likeWorker_.join();
    audio_.shutdown();
}

void App::resize(int width, int height) {
    width_ = std::max(320, width);
    height_ = std::max(240, height);
    if (screen_ != SCR_WAVE) scrollTarget_ = std::min(scrollTarget_, maxScroll_);
}

int App::trackCount() const {
    return static_cast<int>(allTracks().size() + dynamicTracks_.size());
}
const Track& App::track(int index) const {
    const auto& tracks = allTracks();
    if (index >= static_cast<int>(tracks.size()) && index < trackCount()) {
        return dynamicTracks_[static_cast<size_t>(index - static_cast<int>(tracks.size()))];
    }
    return tracks[std::clamp(index, 0, static_cast<int>(tracks.size()) - 1)];
}

int App::likedSlot() const { return kLikedCoverSlot; }

float App::sidebarW() const {
    if (width_ < 1100) return 200.f;
    return 236.f;
}

float App::pagePad() const {
    if (width_ >= 1500) return 48.f;
    if (width_ >= 1200) return 38.f;
    return 28.f;
}

double App::currentDuration() const {
    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && audio_.duration() > 0.2) {
        return audio_.duration();
    }
    return static_cast<double>(track(current_).duration);
}

double App::shownProgress() const {
    if ((drag_ == DRAG_SEEK_HERO || drag_ == DRAG_SEEK_MINI) && seekPreview_ >= 0.0) {
        return seekPreview_;
    }
    return progress_;
}

bool App::isPreviewClip() const {
    return audioState_ == AUDIO_READY && audioTrack_ == current_ && audio_.duration() > 0.2 &&
           audio_.duration() < static_cast<double>(track(current_).duration) - 1.5;
}

float App::settingsEase() const { return settingsAnim_; }

float App::pageIntro() const {
    return easeOutCubic(static_cast<float>((now_ - screenChangedAt_) / 0.34));
}

float App::scrollY() const {
    return scroll_ + (screen_ == SCR_WAVE ? 0.f : (1.f - pageIntro()) * 24.f);
}

float App::waveRound() const { return height_ < 760 ? 42.f : 46.f; }

void App::addRegion(int id, Rect rect, int cursor) {
    regions_.push_back(Region{id, rect, cursor});
}

int App::hitIndex(float x, float y) const {
    for (int i = static_cast<int>(regions_.size()) - 1; i >= 0; --i) {
        if (regions_[i].rect.has(x, y)) return i;
    }
    return -1;
}

const App::Region* App::findRegion(int id) const {
    for (int i = static_cast<int>(regions_.size()) - 1; i >= 0; --i) {
        if (regions_[i].id == id) return &regions_[i];
    }
    return nullptr;
}

void App::updateHover() {
    int idx = hitIndex(static_cast<float>(mouseX_), static_cast<float>(mouseY_));
    if (idx >= 0) {
        hoverId_ = regions_[idx].id;
        cursor_ = regions_[idx].cursor;
    } else {
        hoverId_ = 0;
        cursor_ = CUR_ARROW;
    }
}

void App::setHoverAfterFrame() { updateHover(); }

float App::hoverAmt(int id) const {
    auto it = hoverAnim_.find(id);
    return it == hoverAnim_.end() ? 0.f : it->second;
}

Col App::mixHover(Col base, Col hovered, int id, float maxHover) const {
    return mixc(base, hovered, clampf(hoverAmt(id) * maxHover, 0.f, 1.f));
}

void App::toast(const std::string& message) {
    toast_ = message;
    toastAt_ = now_;
    toastUntil_ = now_ + 2.9;
}

void App::tick(double now, double dt) {
    now_ = now;
    dt_ = std::clamp(dt, 0.0, 0.25);
    if (introActive_) {
        if (introStartedAt_ < 0.0) introStartedAt_ = now_;
        if (now_ - introStartedAt_ >= 1.90) introActive_ = false;
    }
    const float k = std::min(1.f, static_cast<float>(dt_) * 15.f);
    const float target = settingsOpen_ ? 1.f : 0.f;
    settingsAnim_ += (target - settingsAnim_) * k;
    if (!settingsOpen_ && settingsAnim_ < 0.004f) settingsAnim_ = 0.f;
    if (settingsOpen_ && settingsAnim_ > 0.996f) settingsAnim_ = 1.f;
    const float menuK = std::min(1.f, static_cast<float>(dt_) * 15.f);
    auto stepMenuAnim = [&](float& value, bool open) {
        const float menuTarget = open ? 1.f : 0.f;
        value += (menuTarget - value) * menuK;
        if (open && value > 0.996f) value = 1.f;
        if (!open && value < 0.004f) value = 0.f;
    };
    stepMenuAnim(trackMenuAnim_, trackMenuIndex_ >= 0 || newPlaylistOpen_);
    stepMenuAnim(playlistMenuAnim_, playlistMenuPage_ >= 0);
    stepMenuAnim(searchAnim_, !waveQuery_.empty());
    const float pillTarget = hasWaveSource() ? 1.f : 0.f;
    wavePillAnim_ += (pillTarget - wavePillAnim_) * std::min(1.f, static_cast<float>(dt_) * 12.f);
    if (pillTarget > 0.f && wavePillAnim_ > 0.996f) wavePillAnim_ = 1.f;
    if (pillTarget == 0.f && wavePillAnim_ < 0.006f) wavePillAnim_ = 0.f;

    updateHover();
    const float hk = std::min(1.f, static_cast<float>(dt_) * 18.f);
    if (hoverId_ != 0) {
        float& v = hoverAnim_[hoverId_];
        v += (1.f - v) * hk;
        if (v > 0.995f) v = 1.f;
    }
    for (auto it = hoverAnim_.begin(); it != hoverAnim_.end();) {
        if (it->first == hoverId_) {
            ++it;
            continue;
        }
        it->second += (0.f - it->second) * hk;
        if (it->second < 0.01f) it = hoverAnim_.erase(it);
        else ++it;
    }

    if (screen_ == SCR_WAVE && settingsAnim_ < 0.55f) {
        const float sw = sidebarW();
        const float mainW = static_cast<float>(width_) - sw;
        const float cx = sw + mainW * 0.5f;
        pointerTargetX_ = clampf((static_cast<float>(mouseX_) - cx) / (mainW * 0.5f), -1.f, 1.f);
        pointerTargetY_ = clampf((static_cast<float>(mouseY_) - static_cast<float>(height_) * 0.43f) /
                                     (static_cast<float>(height_) * 0.55f),
                                 -1.f, 1.f);
    } else {
        pointerTargetX_ = 0.f;
        pointerTargetY_ = 0.f;
    }
    const float pk = std::min(1.f, static_cast<float>(dt_) * 3.0f);
    pointerX_ += (pointerTargetX_ - pointerX_) * pk;
    pointerY_ += (pointerTargetY_ - pointerY_) * pk;

    {
        const Palette targetPal = wavePaletteFor(current_);
        if (!auraPalInit_) {
            auraPal_ = targetPal;
            auraPalInit_ = true;
        }
        const float ck = 1.f - std::exp(-static_cast<float>(dt_) * 0.95f);
        auraPal_.hi = mixc(auraPal_.hi, targetPal.hi, ck);
        auraPal_.mid = mixc(auraPal_.mid, targetPal.mid, ck);
        auraPal_.lo = mixc(auraPal_.lo, targetPal.lo, ck);
        auraPal_.bg = mixc(auraPal_.bg, targetPal.bg, ck);
        const float targetEnergy = playing_ ? trackEnergyFor(current_) : 0.2f;
        auraEnergy_ += (targetEnergy - auraEnergy_) *
                       (1.f - std::exp(-static_cast<float>(dt_) * 3.f));
        auraActivity_ += ((playing_ ? 1.f : 0.f) - auraActivity_) *
                         (1.f - std::exp(-static_cast<float>(dt_) * 6.f));
        auraTime_ += dt_ * (playing_ ? std::max(0.35f, auraEnergy_) : 0.2f);
        if (screen_ == SCR_WAVE) {
            const bool fast = settingsOpen_ || settingsAnim_ > 0.004f || volumeOpen_ ||
                              likedMenuOpen_ || hoverId_ != 0 || pressedId_ != 0 ||
                              drag_ != DRAG_NONE || (now_ - coverSwapAt_) < 0.6 ||
                              (now_ - titlePulseAt_) < 0.6 || (now_ - auraPulseAt_) < 0.6 ||
                              (wavePillAnim_ > 0.006f && wavePillAnim_ < 0.994f) ||
                              (now_ - screenChangedAt_) < 0.4;
            if (fast) lastWaveFastAt_ = now_;
        }
    }

    scrollTarget_ = clampf(scrollTarget_, 0.f, std::max(0.f, maxScroll_));
    const float sk = 1.f - std::exp(-static_cast<float>(dt_) * 13.f);
    scroll_ += (scrollTarget_ - scroll_) * sk;
    if (std::fabs(scrollTarget_ - scroll_) < 0.25f) scroll_ = scrollTarget_;

    if (audioState_ == AUDIO_LOADING) {
        std::string err;
        const int status = audio_.poll(err);
        if (status == 1) {
            audioState_ = AUDIO_READY;
            progress_ = 0.0;
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[audio] ready track=%d dur=%.2f output=%d\n", audioTrack_,
                         audio_.duration(), audio_.audioAvailable() ? 1 : 0);
#endif
            if (!audio_.audioAvailable()) {
                if (!noDeviceWarned_) {
                    noDeviceWarned_ = true;
                    toast("Нет устройства вывода — беззвучный режим");
                }
            } else if (playing_) {
                audio_.startAt(0.0);
            }
        } else if (status < 0) {
            audioState_ = AUDIO_ERROR;
            audioError_ = err.empty() ? "неизвестная ошибка" : err;
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[audio] error track=%d: %s\n", audioTrack_, err.c_str());
#endif
            audio_.stop();
            playing_ = false;
            toast("Не удалось включить трек: " + audioError_);
        }
    }

    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && playing_) {
        noteWavePlaybackStarted();
        const double dur = audio_.duration();
        if (dur > 0.1) {
            progress_ += dt_;
            if (progress_ >= dur - 0.025) {
                if (queueContext_ == 0 && waveSessionActive_ &&
                    waveStarted_.erase(current_) > 0) {
                    queueWaveFeedback("trackFinished", current_, dur, dur);
                }
                nextTrack(true);
            }
        }
    }
    {
        float rawLevel = 0.f;
        if (waveVibrationEnabled_ && playing_ && audioState_ == AUDIO_READY &&
            audioTrack_ == current_) {
            rawLevel = audio_.levelAt(progress_);
        }
        auraLevelAvg_ +=
            (rawLevel - auraLevelAvg_) * std::min(1.f, static_cast<float>(dt_) * 0.45f);
        float beatTarget = 0.f;
        if (rawLevel > 0.001f) {
            // Baseline trigger lowered by 7% versus the original 0.06 RMS floor.
            const float base = std::clamp((rawLevel - 0.0558f) * 1.4f, 0.f, 0.42f);
            const float transient =
                std::clamp((rawLevel - auraLevelAvg_) * 9.f, 0.f, 0.58f);
            beatTarget = std::clamp(base + transient, 0.f, 1.f);
        }
        const float beatK =
            beatTarget > auraBeat_ ? std::min(1.f, static_cast<float>(dt_) * 18.f)
                                   : std::min(1.f, static_cast<float>(dt_) * 5.0f);
        auraBeat_ += (beatTarget - auraBeat_) * beatK;
        if (auraBeat_ < 0.002f) auraBeat_ = 0.f;
    }
    {
        std::vector<LikeOutcome> outcomes;
        {
            std::lock_guard<std::mutex> lock(likeMutex_);
            outcomes.swap(likeOutcomes_);
        }
        for (auto& outcome : outcomes) {
            if (outcome.waveOp == 4) {
                if (outcome.gen == authSeq_) completeLogin(outcome);
                continue;
            }
            if (outcome.waveOp == 5) {
                if (outcome.index < 0) {
                    int pi = -1;
                    for (int i = 0; i < static_cast<int>(accountPlaylists_.size()); ++i) {
                        if (accountPlaylists_[i].kind == outcome.playlistKind) {
                            pi = i;
                            break;
                        }
                    }
                    if (pi >= 0 && pi < static_cast<int>(playlistCoverPaths_.size())) {
                        if (outcome.ok) {
                            playlistCoverPaths_[pi] = livePlaylistCoverPath(
                                baseDir_, accountUid_, outcome.playlistKind);
                            playlistCoverTried_[pi] = 0;
                            playlistCoverLoaded_[pi] = 0;
                            if (pi < static_cast<int>(playlistCoverAttempts_.size())) {
                                playlistCoverAttempts_[pi] = 0;
                            }
                            if (pi < static_cast<int>(playlistCoverRetryAt_.size())) {
                                playlistCoverRetryAt_[pi] = 0.0;
                            }
                        } else {
                            schedulePlaylistCoverRetry(pi);
                        }
                        playlistCoverQueued_[pi] = 0;
                    }
#ifdef YMAUI_CONSOLE
                    if (!outcome.ok) {
                        std::fprintf(stderr, "[cover] playlist kind=%d failed: %s\n",
                                     outcome.playlistKind, outcome.error.c_str());
                    }
#endif
                } else if (outcome.index >= 0 && outcome.index < trackCount()) {
                    const int staticN = static_cast<int>(allTracks().size());
                    if (outcome.index < staticN) {
                        if (outcome.index < static_cast<int>(staticCoverPaths_.size())) {
                            if (outcome.ok) {
                                staticCoverPaths_[outcome.index] =
                                    liveTrackCoverPath(baseDir_, track(outcome.index).yandexId);
                                coverTried_[outcome.index] = 0;
                                if (outcome.index < static_cast<int>(coverAttempts_.size())) {
                                    coverAttempts_[outcome.index] = 0;
                                }
                                if (outcome.index < static_cast<int>(coverRetryAt_.size())) {
                                    coverRetryAt_[outcome.index] = 0.0;
                                }
                            } else {
                                scheduleTrackCoverRetry(outcome.index);
                            }
                            if (outcome.index < static_cast<int>(staticCoverQueued_.size())) {
                                staticCoverQueued_[outcome.index] = 0;
                            }
                        }
                    } else if (outcome.index < trackCount()) {
                        const size_t d = static_cast<size_t>(outcome.index - staticN);
                        if (d < dynamicCoverPaths_.size()) {
                            if (outcome.ok) {
                                dynamicCoverPaths_[d] =
                                    liveTrackCoverPath(baseDir_, track(outcome.index).yandexId);
                                coverTried_[outcome.index] = 0;
                                if (outcome.index < static_cast<int>(coverAttempts_.size())) {
                                    coverAttempts_[outcome.index] = 0;
                                }
                                if (outcome.index < static_cast<int>(coverRetryAt_.size())) {
                                    coverRetryAt_[outcome.index] = 0.0;
                                }
                            } else {
                                scheduleTrackCoverRetry(outcome.index);
                            }
                            if (d < dynamicCoverQueued_.size()) dynamicCoverQueued_[d] = 0;
                        }
                    }
#ifdef YMAUI_CONSOLE
                    if (outcome.ok) {
                        std::fprintf(stderr, "[cover] ok track=%s\n",
                                     track(outcome.index).yandexId.c_str());
                    } else {
                        std::fprintf(stderr, "[cover] track=%s failed: %s\n",
                                     track(outcome.index).yandexId.c_str(), outcome.error.c_str());
                    }
#endif
                }
                continue;
            }
            if (outcome.waveOp == 6) {
                applyAccountLibrary(outcome);
                continue;
            }
            if (outcome.waveOp == 7) {
                applyPlaylistTracks(outcome);
                continue;
            }
            if (outcome.waveOp == 8) {
                if (outcome.createdKind > 0) requestAccountLibrary();
                if (outcome.ok) {
                    trackMenuIndex_ = -1;
                    newPlaylistOpen_ = false;
                    toast(outcome.trackId.empty() ? "Плейлист создан"
                                                  : "Плейлист создан, трек добавлен");
                } else if (outcome.createdKind > 0) {
                    toast("Плейлист создан, но трек не добавился");
                } else {
                    toast("Не удалось создать плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 9) {
                if (outcome.ok) {
                    for (auto& pl : accountPlaylists_) {
                        if (pl.kind == outcome.playlistKind) {
                            pl.revision = outcome.revision;
                            pl.trackCount += 1;
                        }
                    }
                    trackMenuIndex_ = -1;
                    requestAccountLibrary();
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ >= 0) {
                        requestPlaylistTracks(selectedPlaylist_);
                    }
                    toast("Трек добавлен в плейлист");
                } else {
                    toast("Не удалось добавить трек в плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 10) {
                if (outcome.ok) {
                    const std::string id = track(outcome.index).yandexId;
                    if (outcome.target) dislikedYandexIds_.insert(id);
                    else dislikedYandexIds_.erase(id);
                    queueWaveFeedback(outcome.target ? "dislike" : "undislike", outcome.index);
                    trackMenuIndex_ = -1;
                    toast(outcome.target ? "Отмечено: не нравится" : "Оценка убрана");
                } else {
                    toast("Не удалось изменить оценку");
                }
                continue;
            }
            if (outcome.waveOp == 11) {
                if (outcome.gen != waveSearchGen_) continue;
                waveSearchLoading_ = false;
                waveSearchFor_ = outcome.query;
                waveSearchFailed_ = !outcome.ok;
                waveSearchApiResults_.clear();
                if (outcome.ok) {
                    for (const auto& wt : outcome.searchTracks) {
                        const int idx = ensureLiveTrack(wt);
                        if (idx >= 0 && !containsInt(waveSearchApiResults_, idx)) {
                            waveSearchApiResults_.push_back(idx);
                        }
                    }
                }
#ifdef YMAUI_CONSOLE
                std::fprintf(stderr, "[search] query='%s' ok=%d results=%zu err='%s'\n",
                             outcome.query.c_str(), outcome.ok ? 1 : 0,
                             outcome.searchTracks.size(), outcome.error.c_str());
#endif
                continue;
            }
            if (outcome.waveOp == 12) {
                if (outcome.ok && outcome.index >= 0 &&
                    outcome.index < static_cast<int>(accountPlaylists_.size())) {
                    Playlist& pl = accountPlaylists_[outcome.index];
                    if (outcome.revision > 0) pl.revision = outcome.revision;
                    const auto it = std::find_if(
                        pl.tracks.begin(), pl.tracks.end(), [&](int ti) {
                            return ti >= 0 && ti < trackCount() &&
                                   track(ti).yandexId == outcome.trackId;
                        });
                    if (it != pl.tracks.end()) pl.tracks.erase(it);
                    if (pl.trackCount > 0) pl.trackCount -= 1;
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ == outcome.index) {
                        requestPlaylistTracks(outcome.index);
                    }
                    requestAccountLibrary();
                    toast("Трек удалён из плейлиста");
                } else {
                    toast("Не удалось удалить трек из плейлиста");
                    if (screen_ == SCR_PLAYLIST && selectedPlaylist_ == outcome.index) {
                        requestPlaylistTracks(outcome.index);
                    }
                }
                continue;
            }
            if (outcome.waveOp == 13) {
                if (outcome.ok) {
                    if (outcome.index >= 0 &&
                        outcome.index < static_cast<int>(accountPlaylists_.size())) {
                        accountPlaylists_[outcome.index].title = outcome.playlistTitle;
                    }
                    requestAccountLibrary();
                    toast("Плейлист переименован");
                } else {
                    toast("Не удалось переименовать плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 14) {
                if (outcome.ok) {
                    playlistMenuPage_ = -1;
                    playlistMenuIndex_ = -1;
                    if (screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
                    requestAccountLibrary();
                    toast("Плейлист удалён");
                } else {
                    toast("Не удалось удалить плейлист");
                }
                continue;
            }
            if (outcome.waveOp == 3) continue;
            if (outcome.waveOp == 1) {
                if (outcome.gen != waveNewGen_) continue;
                waveCreating_ = false;
                if (outcome.ok) {
                    applyWaveSession(outcome);
                } else if (waveRequestUser_) {
                    toast("Не удалось обновить Мою волну");
                }
                continue;
            }
            if (outcome.waveOp == 2) {
                if (outcome.gen != waveNextGen_) continue;
                waveFetching_ = false;
                if (!outcome.ok || !waveSessionActive_ ||
                    outcome.waveSessionId != waveSessionId_) {
                    waveNextAt_ = now_ + 2.0;
                    continue;
                }
                if (queueContext_ != 0) {
                    waveNextAt_ = -10.0;
                    continue;
                }
                appendWaveBatch(outcome.waveTracks);
                continue;
            }
            if (outcome.refresh) {
                if (!outcome.ok) continue;
                std::unordered_set<std::string> accountLikes(outcome.likedIds.begin(),
                                                              outcome.likedIds.end());
                for (int i = 0; i < trackCount() && i < static_cast<int>(liked_.size()); ++i) {
                    if (pendingLikes_.count(i)) continue;
                    liked_[i] = accountLikes.count(track(i).yandexId) ? 1 : 0;
                }
                continue;
            }
            auto gen = likeGen_.find(outcome.index);
            if (gen == likeGen_.end() || gen->second != outcome.gen) continue;
            pendingLikes_.erase(outcome.index);
            if (!outcome.ok && outcome.index >= 0 &&
                outcome.index < static_cast<int>(liked_.size())) {
                liked_[outcome.index] = outcome.target ? 0 : 1;
                if (accountLibraryLoaded_) {
                    accountLikedOrder_.erase(
                        std::remove(accountLikedOrder_.begin(), accountLikedOrder_.end(),
                                    outcome.index),
                        accountLikedOrder_.end());
                    if (!outcome.target) {
                        accountLikedOrder_.insert(accountLikedOrder_.begin(), outcome.index);
                    }
                }
                toast(outcome.target ? "Яндекс не добавил трек в лайки"
                                     : "Яндекс не убрал трек из лайков");
            }
        }
    }
    if (!waveQuery_.empty() && !likeToken_.empty() && likeWorker_.joinable() &&
        waveSearchFor_ != waveQuery_ && !waveSearchLoading_ &&
        now_ - waveSearchLastInputAt_ >= 0.30) {
        requestTrackSearch(waveQuery_);
    }
    if (queueContext_ == 0 && waveSessionActive_ && !waveCreating_ && !waveFetching_ &&
        !queue_.empty() && queueIndex_ + 2 >= static_cast<int>(queue_.size())) {
        requestWaveNext(false);
    }
    if (accountLibraryLoaded_ && screen_ == SCR_LIKED && now_ - libraryRefreshAt_ > 6.0) {
        requestAccountLibrary();
    }
    if (renderer_) prefetchCovers();
}

void App::beginAudio(int index, bool /*playWhenReady*/) {
    if (index < 0 || index >= trackCount()) return;
    audio_.stop();
    audioTrack_ = index;
    audioState_ = AUDIO_LOADING;
    audioError_.clear();
    audio_.load(track(index).yandexId, std::string());
}

void App::selectTrack(int index, bool newCover) {
    if (index < 0 || index >= trackCount()) return;
    current_ = index;
    progress_ = 0.0;
    if (newCover) {
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
    }
}

void App::togglePlay() {
    if (audioState_ == AUDIO_ERROR) {
        playing_ = true;
        progress_ = 0.0;
        beginAudio(current_, true);
        return;
    }
    if (playing_) {
        playing_ = false;
        audio_.stop();
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[media] paused\n");
#endif
        return;
    }
    playing_ = true;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[media] playing\n");
#endif
    if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
        if (progress_ >= currentDuration() - 0.05) progress_ = 0.0;
        audio_.startAt(progress_);
    } else if (audioState_ == AUDIO_LOADING && audioTrack_ == current_) {
        // The worker is still fetching; playback begins as soon as poll() installs it.
    } else {
        progress_ = 0.0;
        beginAudio(current_, true);
    }
}

void App::setPlaying(bool play) {
    if (playing_ != play) togglePlay();
}

void App::startQueue(int context, const std::vector<int>& ids, int trackIndex) {
    if (ids.empty()) return;
    if (context != 0) {
        if (waveCreating_) {
            ++waveNewGen_;
            waveCreating_ = false;
        }
        saveWaveForSource();
    }
    queueContext_ = context;
    if (context == 3) queuePlaylistIndex_ = selectedPlaylist_;
    queue_ = ids;
    auto it = std::find(queue_.begin(), queue_.end(), trackIndex);
    if (it == queue_.end()) {
        queue_.insert(queue_.begin(), trackIndex);
        queueIndex_ = 0;
    } else {
        queueIndex_ = static_cast<int>(it - queue_.begin());
    }
    current_ = trackIndex;
    progress_ = 0.0;
    playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, true);
}

bool App::hasWaveSource() const {
    return queueContext_ != 0 || waveByTrack_ || prefs_.act >= 0 || prefs_.chr >= 0 ||
           prefs_.mood >= 0 || prefs_.lang >= 0;
}

void App::clearWaveSource() {
    prefs_ = Prefs{};
    waveByTrack_ = false;
    waveByTrackSeed_ = -1;
    waveByTrackTitle_.clear();
    if (resumeSavedWave()) return;
    if (!likeToken_.empty() && likeWorker_.joinable()) {
        requestWaveSession(true, playing_);
        return;
    }
    applyWavePrefs();
}

void App::nextTrack(bool autoAdvance) {
    if (queueContext_ == 0 && waveSessionActive_) {
        if (queue_.empty()) return;
        if (queueIndex_ + 1 < static_cast<int>(queue_.size())) {
            if (waveStarted_.erase(current_)) {
                queueWaveFeedback("skip", current_, progress_, currentDuration());
            }
            ++queueIndex_;
            current_ = queue_[queueIndex_];
            progress_ = 0.0;
            if (autoAdvance) playing_ = true;
            coverSwapAt_ = now_;
            titlePulseAt_ = now_;
            auraPulseAt_ = now_;
            beginAudio(current_, playing_);
            return;
        }
        if (waveStarted_.erase(current_)) {
            queueWaveFeedback("skip", current_, progress_, currentDuration());
        }
        wavePendingAdvance_ = true;
        wavePendingAdvanceAuto_ = autoAdvance;
        if (autoAdvance) playing_ = true;
        requestWaveNext(true);
        return;
    }
    if (queue_.empty()) {
        queueContext_ = 0;
        queue_.clear();
        for (int i = 0; i < trackCount(); ++i) {
            if (i != current_) queue_.push_back(i);
        }
        queue_.insert(queue_.begin(), current_);
        queueIndex_ = 0;
    }
    if (queue_.empty()) return;
    int next = queueIndex_;
    if (shuffle_ && queue_.size() > 1) {
        do {
            next = static_cast<int>(rng_() % queue_.size());
        } while (next == queueIndex_);
    } else {
        next = (queueIndex_ + 1) % static_cast<int>(queue_.size());
    }
    queueIndex_ = next;
    current_ = queue_[next];
    progress_ = 0.0;
    if (autoAdvance) playing_ = true;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::prevTrack() {
    if (audioState_ == AUDIO_READY && audioTrack_ == current_ && progress_ > 3.0) {
        progress_ = 0.0;
        if (playing_) audio_.startAt(0.0);
        return;
    }
    if (queue_.empty()) return;
    if (queueContext_ == 0 && waveSessionActive_) {
        if (queueIndex_ <= 0) {
            progress_ = 0.0;
            if (playing_) audio_.startAt(0.0);
            return;
        }
        if (waveStarted_.erase(current_)) {
            queueWaveFeedback("skip", current_, progress_, currentDuration());
        }
        --queueIndex_;
        current_ = queue_[queueIndex_];
        progress_ = 0.0;
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
        beginAudio(current_, playing_);
        return;
    }
    int prev = queueIndex_;
    if (shuffle_ && queue_.size() > 1) {
        do {
            prev = static_cast<int>(rng_() % queue_.size());
        } while (prev == queueIndex_);
    } else {
        prev = (queueIndex_ - 1 + static_cast<int>(queue_.size())) % static_cast<int>(queue_.size());
    }
    queueIndex_ = prev;
    current_ = queue_[prev];
    progress_ = 0.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::seekTo(double seconds) {
    if (audioState_ != AUDIO_READY || audioTrack_ != current_) return;
    const double dur = audio_.duration();
    if (dur <= 0.1) return;
    progress_ = std::clamp(seconds, 0.0, std::max(0.0, dur - 0.05));
    if (playing_) audio_.startAt(progress_);
}

void App::seekBy(double seconds) {
    if (audioState_ != AUDIO_READY || audioTrack_ != current_) return;
    seekTo(progress_ + seconds);
}

void App::applyWavePrefs() {
    waveByTrack_ = false;
    waveByTrackSeed_ = -1;
    waveByTrackTitle_.clear();
    waveSeedOverride_.clear();
    if (!likeToken_.empty() && likeWorker_.joinable()) {
        requestWaveSession(true, playing_);
        return;
    }
    bool relaxed = false;
    std::vector<int> ids = waveQueue(prefs_, &relaxed);
    if (ids.empty()) {
        for (int i = 0; i < trackCount(); ++i) ids.push_back(i);
    }
    queueContext_ = 0;
    queue_ = ids;
    queueIndex_ = 0;
    current_ = queue_[0];
    progress_ = 0.0;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
    if (relaxed) toast("Мало треков — фильтр смягчён");
}

void App::refreshWave() {
    if (!likeToken_.empty() && likeWorker_.joinable()) {
        if (waveByTrack_) {
            if (waveByTrackSeed_ >= 0 && waveByTrackSeed_ < trackCount()) {
                waveSeedOverride_ = {"track:" + track(waveByTrackSeed_).yandexId};
            } else {
                waveSeedOverride_.clear();
            }
        }
        refreshAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
        requestWaveSession(true, playing_);
        toast("Обновляю Мою волну…");
        return;
    }
    if (queue_.empty() || queueContext_ != 0) {
        bool relaxed = false;
        queue_ = waveQueue(prefs_, &relaxed);
        if (queue_.empty()) {
            for (int i = 0; i < trackCount(); ++i) queue_.push_back(i);
        }
        queueContext_ = 0;
        queueIndex_ = 0;
    } else if (queue_.size() > 1) {
        queueIndex_ = (queueIndex_ + 1) % static_cast<int>(queue_.size());
    }
    current_ = queue_[queueIndex_];
    progress_ = 0.0;
    refreshAt_ = now_;
    coverSwapAt_ = now_;
    titlePulseAt_ = now_;
    auraPulseAt_ = now_;
    beginAudio(current_, playing_);
}

void App::toggleLike(int index) {
    if (index < 0 || index >= trackCount()) return;
    const bool was = liked_[index] != 0;
    const bool target = !was;
    liked_[index] = target ? 1 : 0;
    if (accountLibraryLoaded_) {
        accountLikedOrder_.erase(
            std::remove(accountLikedOrder_.begin(), accountLikedOrder_.end(), index),
            accountLikedOrder_.end());
        if (target) accountLikedOrder_.insert(accountLikedOrder_.begin(), index);
    }
    queueWaveFeedback(target ? "like" : "unlike", index);
    likeAnimAt_[index] = now_;
    toast(was ? "Убрано из «Мне нравится»" : "Добавлено в «Мне нравится»");
    const unsigned long long gen = ++likeSeq_;
    likeGen_[index] = gen;
    if (likeToken_.empty() || !likeWorker_.joinable()) return;
    pendingLikes_.insert(index);
    {
        std::lock_guard<std::mutex> lock(likeMutex_);
        LikeJob job;
        job.index = index;
        job.target = target;
        job.gen = gen;
        job.trackId = track(index).yandexId;
        likeJobs_.push_back(std::move(job));
    }
    likeCv_.notify_one();
}

void App::goScreen(Screen screen) {
    if (screen_ == screen) {
        scrollTarget_ = 0.f;
        searchFocused_ = false;
        volumeOpen_ = false;
        likedMenuOpen_ = false;
        return;
    }
    screen_ = screen;
    screenChangedAt_ = now_;
    lastListTop_ = -1.f;
    scrollTarget_ = 0.f;
    scroll_ = 0.f;
    searchFocused_ = false;
    volumeOpen_ = false;
    likedMenuOpen_ = false;
    pressedId_ = 0;
    hoverId_ = 0;
    waveSearchFocused_ = false;
    waveQuery_.clear();
    waveSearchScroll_ = 0;
    trackMenuIndex_ = -1;
    newPlaylistOpen_ = false;
    playlistMenuPage_ = -1;
    playlistMenuIndex_ = -1;
    if (screen == SCR_WAVE) {
        coverSwapAt_ = now_;
        titlePulseAt_ = now_;
        auraPulseAt_ = now_;
    }
    if (accountLibraryLoaded_ && (screen == SCR_COLLECTION || screen == SCR_LIKED) &&
        (screen == SCR_LIKED || now_ - libraryRefreshAt_ > 12.0)) {
        requestAccountLibrary();
    }
}

void App::playTrackFromVisible(int index) {
    if (!waveQuery_.empty()) {
        auto ids = waveSearchResults();
        startQueue(4, ids, index);
        waveSearchFocused_ = false;
    } else if (screen_ == SCR_LIKED) {
        auto ids = visibleLikedIds();
        startQueue(2, ids, index);
    } else if (screen_ == SCR_PLAYLIST) {
        const auto& playlists = playlistsNow();
        if (selectedPlaylist_ >= 0 && selectedPlaylist_ < static_cast<int>(playlists.size())) {
            startQueue(3, playlists[selectedPlaylist_].tracks, index);
        }
    }
}

void App::listenLiked() {
    if (playing_ && queueContext_ == 2) {
        togglePlay();
        return;
    }
    if (queueContext_ == 2 && !queue_.empty() && containsInt(queue_, current_)) {
        playing_ = true;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            audio_.startAt(progress_);
        } else if (audioState_ == AUDIO_ERROR || audioTrack_ != current_) {
            beginAudio(current_, true);
        }
        return;
    }
    auto ids = visibleLikedIds();
    if (ids.empty()) {
        toast("Под этот запрос нет треков");
        return;
    }
    startQueue(2, ids, ids[0]);
}

void App::shuffleLiked() {
    if (shuffle_) {
        shuffle_ = false;
        shuffleAt_ = now_;
        toast("Перемешивание выключено");
        return;
    }
    shuffle_ = true;
    shuffleAt_ = now_;
    toast("Перемешивание включено");
    auto ids = visibleLikedIds();
    if (ids.empty()) return;
    int pick = static_cast<int>(rng_() % ids.size());
    startQueue(2, ids, ids[pick]);
}

void App::listenPlaylist() {
    const auto& playlists = playlistsNow();
    if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
    const auto& ids = playlists[selectedPlaylist_].tracks;
    if (ids.empty()) {
        if (accountLibraryLoaded_) {
            if (!playlistLoading_) requestPlaylistTracks(selectedPlaylist_);
            toast("Загружаю плейлист…");
        } else {
            toast("Нет доступных треков");
        }
        return;
    }
    const bool sameQueue = queueContext_ == 3 && queue_ == ids;
    if (sameQueue && playing_) {
        togglePlay();
        return;
    }
    if (sameQueue && containsInt(queue_, current_)) {
        playing_ = true;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            audio_.startAt(progress_);
        } else if (audioState_ == AUDIO_ERROR || audioTrack_ != current_) {
            beginAudio(current_, true);
        }
        return;
    }
    startQueue(3, ids, ids[0]);
}

void App::shufflePlaylist() {
    const auto& playlists = playlistsNow();
    if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
    const auto& ids = playlists[selectedPlaylist_].tracks;
    if (shuffle_) {
        shuffle_ = false;
        shuffleAt_ = now_;
        toast("Перемешивание выключено");
        return;
    }
    shuffle_ = true;
    shuffleAt_ = now_;
    toast("Перемешивание включено");
    if (ids.empty()) {
        if (accountLibraryLoaded_) {
            if (!playlistLoading_) requestPlaylistTracks(selectedPlaylist_);
            toast("Загружаю плейлист…");
        } else {
            toast("Нет доступных треков");
        }
    } else {
        startQueue(3, ids, ids[rng_() % ids.size()]);
    }
}

void App::downloadLiked() {
    likedMenuOpen_ = false;
    auto ids = visibleLikedIds();
    if (ids.empty()) {
        toast("Список пуст");
        return;
    }
    const std::string path = baseDir_ + "mne-nravitsya.txt";
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        toast("Не удалось сохранить список");
        return;
    }
    f << "\xEF\xBB\xBF";
    f << "МНЕ НРАВИТСЯ\n";
    f << "========================\n\n";
    int n = 1;
    for (int idx : ids) {
        const Track& t = track(idx);
        f << (n < 10 ? "0" : "") << n << ". " << fullTitle(t) << " — " << t.artist << " ["
          << formatTime(t.duration) << "]  (Яндекс Музыка, id " << t.yandexId << ")\n";
        ++n;
    }
    f << "\nИсточник метаданных и аудио: Яндекс Музыка (api.music.yandex.net)\n";
    toast("Список сохранён");
}

void App::resetLikedFilters() {
    query_.clear();
    filter_ = 0;
    searchFocused_ = false;
    scrollTarget_ = 0.f;
    scroll_ = 0.f;
}

void App::toggleVolumePopover() {
    volumeOpen_ = !volumeOpen_;
    likedMenuOpen_ = false;
}

void App::setVolume(float value) {
    volume_ = clampf(value, 0.f, 1.f);
    audio_.setVolume(volume_);
}

void App::updateSliderFromMouse(int id, float x) {
    const float fx = static_cast<float>(x);
    if (id == RID_SEEK_HERO || id == RID_MINI_SEEK) {
        const Rect* r = nullptr;
        const Region* reg = findRegion(id);
        if (reg) r = &reg->rect;
        else if (id == RID_SEEK_HERO) r = &heroSeekRect_;
        else r = &miniSeekRect_;
        if (!r || r->w <= 1.f) return;
        const double frac = std::clamp((fx - r->x) / r->w, 0.f, 1.f);
        const double dur = (audioState_ == AUDIO_READY && audioTrack_ == current_ &&
                            audio_.duration() > 0.2)
                               ? audio_.duration()
                               : static_cast<double>(track(current_).duration);
        seekPreview_ = frac * dur;
    }
}

void App::updateVolumeFromMouse(float y) {
    const float h = volumeSliderRect_.h;
    if (h <= 1.f) return;
    setVolume(std::clamp(1.f - (y - volumeSliderRect_.y) / h, 0.f, 1.f));
}

void App::invoke(int id) {
    if (id <= 0) return;
    if (id >= RID_TRACK_MORE_BASE && id < RID_TRACK_MORE_BASE + trackCount()) {
        openTrackMenu(id - RID_TRACK_MORE_BASE);
        return;
    }
    if (id >= RID_TRACK_MENU_PLAYLIST_BASE && id < RID_TRACK_MENU_PLAYLIST_BASE + 50) {
        if (trackMenuIndex_ >= 0) {
            const int trackIndex = trackMenuIndex_;
            trackMenuIndex_ = -1;
            requestAddToPlaylist(trackIndex, id - RID_TRACK_MENU_PLAYLIST_BASE);
        }
        return;
    }
    if (id >= RID_PLAY_TRACK_BASE && id < RID_PLAY_TRACK_BASE + trackCount()) {
        playTrackFromVisible(id - RID_PLAY_TRACK_BASE);
        return;
    }
    if (id >= RID_LIKE_TRACK_BASE && id < RID_LIKE_TRACK_BASE + trackCount()) {
        toggleLike(id - RID_LIKE_TRACK_BASE);
        return;
    }
    if (id >= RID_SETTINGS_SWATCH_BASE && id < RID_SETTINGS_SWATCH_BASE + 9) {
        static const float hues[] = {52.f, 18.f, 330.f, 292.f, 258.f, 220.f, 188.f, 148.f};
        const int k = id - RID_SETTINGS_SWATCH_BASE;
        waveFixedHue_ = (k == 0) ? -1.f : hues[std::clamp(k - 1, 0, 7)];
        saveAppSettings();
        return;
    }
    if (id >= RID_PREF_BASE && id < RID_PREF_BASE + 32) {
        const int k = id - RID_PREF_BASE;
        const int group = k / 8;
        const int value = k % 8;
        int* slot = nullptr;
        if (group == 0) slot = &prefs_.act;
        else if (group == 1) slot = &prefs_.chr;
        else if (group == 2) slot = &prefs_.mood;
        else if (group == 3) slot = &prefs_.lang;
        if (!slot) return;
        if (value < static_cast<int>(waveGroups()[group].options.size())) {
            *slot = (*slot == value) ? -1 : value;
            applyWavePrefs();
        }
        return;
    }
    if (id >= RID_FILTER_BASE &&
        id < RID_FILTER_BASE + static_cast<int>(likedFilterNamesNow().size())) {
        filter_ = id - RID_FILTER_BASE;
        scrollTarget_ = 0.f;
        searchFocused_ = false;
        return;
    }
    if (id >= RID_OPEN_PLAYLIST_BASE && id < RID_OPEN_PLAYLIST_BASE + 50) {
        const int index = id - RID_OPEN_PLAYLIST_BASE;
        if (index >= 0 && index < static_cast<int>(playlistsNow().size())) {
            openPlaylist(index);
        }
        return;
    }
    switch (id) {
        case RID_NAV_WAVE: goScreen(SCR_WAVE); break;
        case RID_NAV_COLLECTION: goScreen(SCR_COLLECTION); break;
        case RID_LIKED_BACK: goScreen(SCR_COLLECTION); break;
        case RID_NAV_SETTINGS:
            if (settingsOpen_ && settingsMode_ == 1) {
                settingsOpen_ = false;
            } else {
                settingsOpen_ = true;
                settingsMode_ = 1;
                settingsOpenedAt_ = now_;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_OPEN_LIKED: goScreen(SCR_LIKED); break;
        case RID_PLAYLIST_BACK: goScreen(SCR_COLLECTION); break;
        case RID_COLLECTION_BACK: goScreen(SCR_WAVE); break;
        case RID_NEW_PLAYLIST:
            if (likeToken_.empty() || accountUid_.empty()) {
                toast("Нужно войти в аккаунт Яндекс Музыки");
            } else if (!accountLibraryLoaded_) {
                toast("Библиотека ещё загружается — попробуйте через секунду");
                requestAccountLibrary();
            } else {
                playlistName_.clear();
                trackMenuIndex_ = -1;
                trackMenuPage_ = 2;
                trackMenuAnim_ = 0.f;
                newPlaylistOpen_ = true;
                playlistMenuPage_ = -1;
                playlistMenuIndex_ = -1;
                settingsOpen_ = false;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
                searchFocused_ = false;
            }
            break;
        case RID_AUTH_PASTE: pasteAuthFromClipboard(); break;
        case RID_AUTH_IMPORT: importInstalledAuth(); break;
        case RID_AUTH_OFFLINE:
            authOverlay_ = false;
            authDismissed_ = true;
            break;
        case RID_WAVE_SEARCH:
            waveSearchFocused_ = true;
            searchFocused_ = false;
            break;
        case RID_WAVE_SEARCH_CLEAR:
            waveQuery_.clear();
            waveSearchScroll_ = 0;
            waveSearchFor_.clear();
            waveSearchApiResults_.clear();
            waveSearchFailed_ = false;
            waveSearchLastInputAt_ = now_;
            waveSearchFocused_ = true;
            break;
        case RID_PLAYLIST_MENU:
            if (screen_ == SCR_PLAYLIST && selectedPlaylist_ >= 0 &&
                selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
                accountPlaylists_[selectedPlaylist_].kind > 0) {
                playlistMenuIndex_ = selectedPlaylist_;
                playlistMenuPage_ = 0;
                playlistMenuAnim_ = 0.f;
                trackMenuIndex_ = -1;
                settingsOpen_ = false;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_PLAYLIST_MENU_CLOSE:
            playlistMenuPage_ = -1;
            playlistMenuIndex_ = -1;
            break;
        case RID_PLAYLIST_MENU_RENAME:
            if (playlistMenuPage_ == 0 && playlistMenuIndex_ >= 0 &&
                playlistMenuIndex_ < static_cast<int>(accountPlaylists_.size())) {
                playlistRename_ = accountPlaylists_[playlistMenuIndex_].title;
                playlistMenuPage_ = 1;
            }
            break;
        case RID_PLAYLIST_MENU_DELETE:
            if (playlistMenuPage_ == 0) playlistMenuPage_ = 2;
            break;
        case RID_PLAYLIST_MENU_BACK:
            if (playlistMenuPage_ == 1 || playlistMenuPage_ == 2) {
                playlistMenuPage_ = 0;
            } else {
                playlistMenuPage_ = -1;
                playlistMenuIndex_ = -1;
            }
            break;
        case RID_PLAYLIST_MENU_NAME:
            break;
        case RID_PLAYLIST_MENU_SUBMIT:
            submitPlaylistRename();
            break;
        case RID_PLAYLIST_MENU_CONFIRM:
            if (playlistMenuPage_ == 2 && playlistMenuIndex_ >= 0 &&
                playlistMenuIndex_ < static_cast<int>(accountPlaylists_.size())) {
                const int index = playlistMenuIndex_;
                playlistMenuPage_ = -1;
                playlistMenuIndex_ = -1;
                requestDeletePlaylist(index);
            }
            break;
        case RID_TRACK_MENU_ADD_PLAYLIST:
            if (trackMenuIndex_ >= 0) {
                if (likeToken_.empty()) {
                    toast("Нужно войти в аккаунт Яндекс Музыки");
                } else if (!accountLibraryLoaded_) {
                    toast("Библиотека ещё загружается — попробуйте через секунду");
                    requestAccountLibrary();
                } else {
                    trackMenuPage_ = 1;
                }
            }
            break;
        case RID_TRACK_MENU_WAVE:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                trackMenuIndex_ = -1;
                requestWaveByTrack(idx);
            }
            break;
        case RID_TRACK_MENU_DISLIKE:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                requestToggleDislike(idx);
                if (likeToken_.empty()) trackMenuIndex_ = -1;
            }
            break;
        case RID_TRACK_MENU_REMOVE_PLAYLIST:
            if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                trackMenuIndex_ = -1;
                requestRemoveTrackFromPlaylist(idx);
            }
            break;
        case RID_TRACK_MENU_CREATE:
            trackMenuPage_ = 2;
            playlistName_.clear();
            break;
        case RID_TRACK_MENU_SUBMIT: {
            const std::string name = playlistName_;
            if (newPlaylistOpen_) {
                if (name.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    newPlaylistOpen_ = false;
                    trackMenuPage_ = 0;
                    requestCreatePlaylist(name);
                }
            } else if (trackMenuIndex_ >= 0) {
                const int idx = trackMenuIndex_;
                if (name.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    trackMenuIndex_ = -1;
                    requestCreatePlaylist(name, idx);
                }
            }
            break;
        }
        case RID_TRACK_MENU_BACK:
            if (newPlaylistOpen_) {
                newPlaylistOpen_ = false;
                playlistName_.clear();
            }
            trackMenuPage_ = 0;
            break;
        case RID_TRACK_MENU_CLOSE:
            trackMenuIndex_ = -1;
            newPlaylistOpen_ = false;
            break;
        case RID_TRACK_MENU_NAME: break;
        case RID_WAVE_FILTER_CLEAR: clearWaveSource(); break;
        case RID_PLAYLIST_LISTEN: listenPlaylist(); break;
        case RID_PLAYLIST_SHUFFLE: shufflePlaylist(); break;
        case RID_PLAY:
        case RID_MINI_PLAY: togglePlay(); break;
        case RID_PREV:
        case RID_MINI_PREV: prevTrack(); break;
        case RID_NEXT:
        case RID_MINI_NEXT: nextTrack(false); break;
        case RID_LIKE_CURRENT:
        case RID_MINI_LIKE: toggleLike(current_); break;
        case RID_SHUFFLE:
            shuffle_ = !shuffle_;
            shuffleAt_ = now_;
            toast(shuffle_ ? "Перемешивание включено" : "Перемешивание выключено");
            break;
        case RID_VOLUME_BTN: toggleVolumePopover(); break;
        case RID_SETTINGS_OPEN:
            if (screen_ == SCR_WAVE) {
                settingsOpen_ = true;
                settingsMode_ = 0;
                settingsOpenedAt_ = now_;
                volumeOpen_ = false;
                likedMenuOpen_ = false;
            }
            break;
        case RID_WAVE_COVER:
            if (screen_ == SCR_WAVE) openTrackMenu(current_);
            break;
        case RID_SETTINGS_CLOSE:
        case RID_SETTINGS_BACKDROP: settingsOpen_ = false; break;
        case RID_SETTINGS_REFRESH: refreshWave(); break;
        case RID_SETTINGS_INTRO:
            disableIntroAnimation_ = !disableIntroAnimation_;
            if (disableIntroAnimation_) introActive_ = false;
            saveAppSettings();
            break;
        case RID_SETTINGS_VIBRATION:
            waveVibrationEnabled_ = !waveVibrationEnabled_;
            saveAppSettings();
            break;
        case RID_SETTINGS_CHANGE_TOKEN:
            authOverlay_ = true;
            authBusy_ = false;
            authError_.clear();
            hasInstalledSession_ = !yandexInstalledMusicToken().empty();
            break;
        case RID_SETTINGS_REFRESH_LIBRARY:
            requestAccountLibrary();
            toast("Обновляю библиотеку…");
            break;
        case RID_SETTINGS_WAVE_OPTS: settingsMode_ = 0; break;
        case RID_LISTEN: listenLiked(); break;
        case RID_LIKED_SHUFFLE: shuffleLiked(); break;
        case RID_LIKED_MORE:
            likedMenuOpen_ = !likedMenuOpen_;
            likedMenuAt_ = now_;
            volumeOpen_ = false;
            break;
        case RID_LIKED_DOWNLOAD:
        case RID_MENU_DOWNLOAD: downloadLiked(); break;
        case RID_SEARCH: searchFocused_ = true; break;
        case RID_RESET_LIKED: resetLikedFilters(); break;
        case RID_MENU_DISMISS: likedMenuOpen_ = false; break;
        case RID_MENU_RESTART: {
            likedMenuOpen_ = false;
            auto ids = visibleLikedIds();
            if (ids.empty()) toast("Ничего не найдено");
            else startQueue(2, ids, ids[0]);
            break;
        }
        case RID_MENU_SHUFFLE: {
            likedMenuOpen_ = false;
            shuffle_ = true;
            shuffleAt_ = now_;
            auto ids = visibleLikedIds();
            if (ids.empty()) toast("Ничего не найдено");
            else startQueue(2, ids, ids[rng_() % ids.size()]);
            break;
        }
        case RID_VOL_DISMISS: volumeOpen_ = false; break;
        default: break;
    }
}

void App::mouseMove(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    updateHover();
    if (drag_ == DRAG_SEEK_HERO) updateSliderFromMouse(RID_SEEK_HERO, static_cast<float>(x));
    else if (drag_ == DRAG_SEEK_MINI) updateSliderFromMouse(RID_MINI_SEEK, static_cast<float>(x));
    else if (drag_ == DRAG_VOLUME) updateVolumeFromMouse(static_cast<float>(y));
}

void App::mouseDown(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    updateHover();
    int idx = hitIndex(static_cast<float>(x), static_cast<float>(y));
    if (idx < 0) {
        pressedId_ = 0;
        return;
    }
    const int id = regions_[idx].id;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[input] down %d,%d -> id=%d\n", x, y, id);
#endif
    if (id != RID_SEARCH && id != 0) searchFocused_ = false;
    if (id != RID_WAVE_SEARCH && id != RID_WAVE_SEARCH_CLEAR) {
        waveSearchFocused_ = false;
    }
    if (id == RID_SEEK_HERO) {
        drag_ = DRAG_SEEK_HERO;
        pressedId_ = 0;
        updateSliderFromMouse(id, static_cast<float>(x));
        return;
    }
    if (id == RID_MINI_SEEK) {
        drag_ = DRAG_SEEK_MINI;
        pressedId_ = 0;
        updateSliderFromMouse(id, static_cast<float>(x));
        return;
    }
    if (id == RID_VOL_SLIDER) {
        drag_ = DRAG_VOLUME;
        pressedId_ = 0;
        updateVolumeFromMouse(static_cast<float>(y));
        return;
    }
    pressedId_ = id;
}

void App::mouseUp(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    if (drag_ == DRAG_SEEK_HERO || drag_ == DRAG_SEEK_MINI) {
        const double target = seekPreview_ >= 0.0 ? seekPreview_ : progress_;
        drag_ = DRAG_NONE;
        pressedId_ = 0;
        seekPreview_ = -1.0;
        if (audioState_ == AUDIO_READY && audioTrack_ == current_) {
            seekTo(target);
        } else if (audioState_ != AUDIO_LOADING) {
            progress_ = std::clamp(target, 0.0, currentDuration());
        }
        updateHover();
        return;
    }
    if (drag_ != DRAG_NONE) {
        drag_ = DRAG_NONE;
        pressedId_ = 0;
        updateHover();
        return;
    }
    const int id = pressedId_;
    pressedId_ = 0;
    if (id != 0) {
        int idx = hitIndex(static_cast<float>(x), static_cast<float>(y));
        if (idx >= 0 && regions_[idx].id == id) {
#ifdef YMAUI_CONSOLE
            std::fprintf(stderr, "[input] up %d,%d -> invoke %d\n", x, y, id);
#endif
            invoke(id);
        }
    }
    updateHover();
}

void App::mouseWheel(int delta) {
    if (newPlaylistOpen_) return;
    if (trackMenuIndex_ >= 0 && trackMenuPage_ == 1) {
        const int maxScroll =
            std::max(0, static_cast<int>(accountPlaylists_.size()) - 8);
        trackMenuScroll_ =
            std::clamp(trackMenuScroll_ - (delta / 120), 0, maxScroll);
        return;
    }
    if (trackMenuIndex_ >= 0) return;
    if (playlistMenuPage_ >= 0) return;
    if (!waveQuery_.empty()) {
        const int maxScroll = std::max(0, static_cast<int>(waveSearchResults().size()) - 8);
        waveSearchScroll_ = std::clamp(waveSearchScroll_ - (delta / 120), 0, maxScroll);
        return;
    }
    if (screen_ == SCR_WAVE) return;
    if (settingsOpen_ || settingsAnim_ > 0.01f || likedMenuOpen_ || volumeOpen_) return;
    scrollTarget_ = clampf(scrollTarget_ - (static_cast<float>(delta) / 120.f) * 78.f, 0.f,
                           std::max(0.f, maxScroll_));
}

void App::pasteClipboard() {
    if (!OpenClipboard(nullptr)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h));
        if (w) {
            int added = 0;
            for (const wchar_t* p = w; *p && added < 64; ++p) {
                wchar_t ch = *p;
                if (ch == L'\r' || ch == L'\n' || ch == L'\t') ch = L' ';
                if (ch < 32) continue;
                if (utf8Count(query_) >= 72) break;
                appendUtf8(query_, static_cast<uint32_t>(ch));
                ++added;
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    scrollTarget_ = 0.f;
}

void App::keyDown(int vk) {
    if (vk == VK_MEDIA_NEXT_TRACK || vk == VK_MEDIA_PREV_TRACK || vk == VK_MEDIA_PLAY_PAUSE ||
        vk == VK_MEDIA_STOP || vk == VK_F8 || vk == VK_F7) {
        mediaKey(vk);
        return;
    }
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (authOverlay_) {
        if (ctrl && vk == 'V') pasteAuthFromClipboard();
        return;
    }
    if (playlistMenuPage_ >= 0) {
        if (playlistMenuPage_ == 1) {
            if (ctrl && vk == 'V') {
                pasteInto(playlistRename_, 80);
            } else if (vk == VK_BACK) {
                popLastUtf8(playlistRename_);
            } else if (vk == VK_RETURN) {
                submitPlaylistRename();
            } else if (vk == VK_ESCAPE) {
                playlistMenuPage_ = 0;
            }
        } else if (vk == VK_ESCAPE) {
            if (playlistMenuPage_ == 2) {
                playlistMenuPage_ = 0;
            } else {
                playlistMenuPage_ = -1;
                playlistMenuIndex_ = -1;
            }
        }
        return;
    }
    if (newPlaylistOpen_) {
        if (ctrl && vk == 'V') {
            pastePlaylistName();
        } else if (vk == VK_BACK) {
            popLastUtf8(playlistName_);
        } else if (vk == VK_RETURN) {
            if (playlistName_.empty()) {
                toast("Введите название плейлиста");
            } else {
                const std::string name = playlistName_;
                newPlaylistOpen_ = false;
                trackMenuPage_ = 0;
                requestCreatePlaylist(name);
            }
        } else if (vk == VK_ESCAPE) {
            newPlaylistOpen_ = false;
            trackMenuPage_ = 0;
        }
        return;
    }
    if (trackMenuIndex_ >= 0) {
        if (trackMenuPage_ == 2) {
            if (ctrl && vk == 'V') {
                pastePlaylistName();
            } else if (vk == VK_BACK) {
                popLastUtf8(playlistName_);
            } else if (vk == VK_RETURN) {
                if (playlistName_.empty()) {
                    toast("Введите название плейлиста");
                } else {
                    const int idx = trackMenuIndex_;
                    const std::string name = playlistName_;
                    trackMenuPage_ = 0;
                    trackMenuIndex_ = -1;
                    requestCreatePlaylist(name, idx);
                }
            } else if (vk == VK_ESCAPE) {
                trackMenuPage_ = 1;
            }
            return;
        }
        if (vk == VK_ESCAPE) trackMenuIndex_ = -1;
        return;
    }
    if (waveSearchFocused_) {
        if (ctrl && vk == 'V') {
            pasteWaveSearch();
        } else if (vk == VK_BACK) {
            popLastUtf8(waveQuery_);
            waveSearchScroll_ = 0;
            waveSearchLastInputAt_ = now_;
        } else if (vk == VK_ESCAPE || vk == VK_RETURN) {
            waveSearchFocused_ = false;
        }
        return;
    }
    if (vk == VK_ESCAPE) {
        if (settingsOpen_ || settingsAnim_ > 0.01f) settingsOpen_ = false;
        else if (likedMenuOpen_) likedMenuOpen_ = false;
        else if (volumeOpen_) volumeOpen_ = false;
        else if (searchFocused_) searchFocused_ = false;
        else if (!waveQuery_.empty()) {
            waveQuery_.clear();
            waveSearchScroll_ = 0;
        }
        else if (screen_ == SCR_LIKED || screen_ == SCR_PLAYLIST) goScreen(SCR_COLLECTION);
        else if (screen_ == SCR_COLLECTION) goScreen(SCR_WAVE);
        return;
    }
    if (settingsOpen_ || settingsAnim_ > 0.01f) return;
    if (likedMenuOpen_) return;
    if (searchFocused_ && screen_ == SCR_LIKED) {
        if (ctrl && vk == 'V') {
            pasteClipboard();
        } else if (vk == VK_BACK) {
            popLastUtf8(query_);
            scrollTarget_ = 0.f;
        } else if (vk == VK_RETURN) {
            searchFocused_ = false;
        }
        return;
    }
    if (vk == VK_SPACE) {
        togglePlay();
    } else if (vk == VK_LEFT) {
        seekBy(-5.0);
    } else if (vk == VK_RIGHT) {
        seekBy(5.0);
    } else if (vk == VK_UP) {
        setVolume(volume_ + 0.05f);
    } else if (vk == VK_DOWN) {
        setVolume(volume_ - 0.05f);
    }
}

void App::mediaKey(int vk) {
    if (vk == VK_MEDIA_NEXT_TRACK || vk == VK_F8) {
        nextTrack(false);
    } else if (vk == VK_MEDIA_PREV_TRACK || vk == VK_F7) {
        prevTrack();
    } else if (vk == VK_MEDIA_PLAY_PAUSE) {
        togglePlay();
    } else if (vk == VK_MEDIA_STOP) {
        if (playing_) togglePlay();
    }
}

void App::charInput(wchar_t ch) {
    if (playlistMenuPage_ == 1) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistRename_) >= 80) return;
        appendUtf8(playlistRename_, static_cast<uint32_t>(ch));
        return;
    }
    if (trackMenuIndex_ >= 0 && trackMenuPage_ == 2) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistName_) >= 60) return;
        appendUtf8(playlistName_, static_cast<uint32_t>(ch));
        return;
    }
    if (newPlaylistOpen_) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(playlistName_) >= 60) return;
        appendUtf8(playlistName_, static_cast<uint32_t>(ch));
        return;
    }
    if (waveSearchFocused_) {
        if (ch < 32 || ch == 127) return;
        if (utf8Count(waveQuery_) >= 72) return;
        if (waveQuery_.empty()) searchAnim_ = 0.f;
        appendUtf8(waveQuery_, static_cast<uint32_t>(ch));
        waveSearchScroll_ = 0;
        waveSearchLastInputAt_ = now_;
        return;
    }
    if (!searchFocused_ || screen_ != SCR_LIKED) return;
    if (settingsOpen_ || likedMenuOpen_ || volumeOpen_) return;
    if (ch < 32 || ch == 127) return;
    if (utf8Count(query_) >= 72) return;
    appendUtf8(query_, static_cast<uint32_t>(ch));
    scrollTarget_ = 0.f;
}

void App::focusLost() {
    searchFocused_ = false;
    pressedId_ = 0;
    drag_ = DRAG_NONE;
}

void App::selfTest(std::string& out) {
    int failures = 0;
    std::string lines;
    auto check = [&](bool ok, const std::string& name) {
        lines += std::string(ok ? "ok   " : "FAIL ") + name + "\n";
        if (!ok) ++failures;
    };
    const auto& tracks = allTracks();
    check(tracks.size() >= 12, "real catalog has enough tracks");
    bool idsOk = true;
    for (const auto& t : tracks) {
        if (t.id.empty() || t.title.empty() || t.artist.empty() || t.duration <= 0 || t.yandexId.empty())
            idsOk = false;
        for (char c : t.yandexId) {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ||
                  c == '-')) idsOk = false;
        }
    }
    check(idsOk, "tracks carry real Yandex Music ids and metadata");
    std::vector<uint8_t> allLiked(tracks.size(), 1);
    check(static_cast<int>(filteredLiked(allLiked, "", 0).size()) == static_cast<int>(tracks.size()),
          "empty filter lists the whole liked playlist");
    bool filtersOk = true;
    for (int f = 1; f < static_cast<int>(playlistFilters().size()); ++f) {
        if (filteredLiked(allLiked, "", f).empty()) filtersOk = false;
    }
    check(filtersOk, "every playlist filter has real tracks");
    auto pink = filteredLiked(allLiked, "pink", 0);
    check(std::find(pink.begin(), pink.end(), findTrack("break-it-off")) != pink.end(),
          "search folds Latin case");
    auto noch = filteredLiked(allLiked, "НОЧЬ", 0);
    check(std::find(noch.begin(), noch.end(), findTrack("noch-mylancore")) != noch.end(),
          "search folds Cyrillic case");
    check(filteredLiked(allLiked, "zzzz-no-such-track", 0).empty(), "search returns empty for miss");
    const std::vector<std::string> expectedFilters = {
        "Всё", "Бодрое", "Электроника", "Рэп и хип-хоп", "Весёлое", "Танцевальная", "Поп", "Грустное"};
    check(playlistFilters() == expectedFilters && likedFilters().size() == expectedFilters.size() &&
              filteredLiked(allLiked, "", 7).size() == likedFilters()[7].tracks.size(),
          "official Yandex liked categories");
    Prefs none;
    check(static_cast<int>(waveQueue(none).size()) == static_cast<int>(tracks.size()),
          "empty wave prefs keep the full catalog");
    Prefs sleepy;
    sleepy.act = 4;
    sleepy.mood = 2;
    bool relaxed = false;
    auto sleepyIds = waveQueue(sleepy, &relaxed);
    bool match = !sleepyIds.empty();
    for (int id : sleepyIds) {
        if (!trackMatchesPref(tracks[id], 0, 4) || !trackMatchesPref(tracks[id], 2, 2)) match = false;
    }
    check(match && !relaxed, "strict wave settings select matching tracks");
    Prefs odd;
    odd.act = 4;
    odd.chr = 2;
    odd.mood = 1;
    odd.lang = 1;
    auto oddIds = waveQueue(odd, &relaxed);
    check(!oddIds.empty() && relaxed, "impossible wave settings fall back to a non-empty queue");
    check(formatTime(154) == "02:34" && formatTime(61) == "01:01", "time formatting");
    check(queue_.size() == tracks.size() && queueIndex_ == 0 && current_ == myWaveIds()[0] &&
              queue_.size() >= myWaveIds().size(),
          "initial wave queue starts with Yandex My Wave recommendations");
    check(liked_.size() == tracks.size() && likedTrackIds().size() > 600 &&
              liked_[findTrack("rivet-gun")] == 0,
          "favorites come from the signed-in Yandex Music account");
    out = lines;
    if (failures == 0) out += "selftest: PASS\n";
    else out += "selftest: " + std::to_string(failures) + " failure(s)\n";
}

int App::preferredFps() const {
    if (introActive_) return 120;
    if (screen_ != SCR_WAVE) return 120;
    return (now_ - lastWaveFastAt_) < 0.30 ? 120 : 60;
}
