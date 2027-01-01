#pragma once

#include "audio.h"
#include "common.h"
#include "data.h"
#include "discord_rpc.h"
#include "renderer.h"

#include <random>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class App {
public:
    App();
    ~App();

    void init(Renderer& renderer, const std::string& baseDir);
    void shutdown();
    void onRendererResumed();
    void resize(int width, int height);
    void tick(double now, double dt);
    void draw(Renderer& renderer);

    void mouseMove(int x, int y);
    void mouseDown(int x, int y);
    void mouseUp(int x, int y);
    void mouseWheel(int delta);
    void contextMenuAt(int x, int y);
    void keyDown(int vk);
    void mediaKey(int vk);
    void setPlaying(bool play);
    bool isPlaying() const;
    bool audioFadeActive() const;
    bool authAnimating() const;
    void charInput(wchar_t ch);
    void focusLost();
    int cursorKind() const { return cursor_; }
    int preferredFps() const;
    const std::string& version() const { return appVersion_; }
    void setHoverAfterFrame();

    void selfTest(std::string& out);

private:
    enum Screen { SCR_WAVE = 0, SCR_COLLECTION = 1, SCR_LIKED = 2, SCR_PLAYLIST = 3 };
    enum CursorKind { CUR_ARROW = 0, CUR_HAND = 1, CUR_IBEAM = 2 };
    enum AudioState { AUDIO_EMPTY = 0, AUDIO_LOADING = 1, AUDIO_READY = 2, AUDIO_ERROR = 3 };
    enum DragKind {
        DRAG_NONE = 0,
        DRAG_SEEK_HERO = 1,
        DRAG_SEEK_MINI = 2,
        DRAG_VOLUME = 3,
        DRAG_SETTINGS_BRIGHTNESS = 4,
        DRAG_SEEK_EXPANDED = 5
    };
    enum UpdatePhase {
        UPDATE_IDLE = 0,
        UPDATE_CHECKING = 1,
        UPDATE_AVAILABLE = 2,
        UPDATE_DOWNLOADING = 3,
        UPDATE_INSTALLING = 4
    };
    enum IconSlot {
        ICON_NAV_VIBE = 4000,
        ICON_NAV_COLLECTION,
        ICON_LIKE,
        ICON_LIKED,
        ICON_SHUFFLE,
        ICON_DOWNLOAD,
        ICON_MORE,
        ICON_SEARCH,
        ICON_VOLUME,
        ICON_VOLUME_OFF,
        ICON_PREV,
        ICON_NEXT,
        ICON_CLOSE,
        ICON_RESET,
        ICON_ARROW_RIGHT,
        ICON_PLAY_PLAIN,
        ICON_PAUSE_PLAIN,
        ICON_LIGHTNING,
        ICON_ARROW_LEFT,
        ICON_BRAND,
        ICON_BRAND_LARGE,
        ICON_PIN,
        ICON_REPEAT,
        ICON_CHEVRON_DOWN,
        ICON_MENU_ADD_PLAYLIST,
        ICON_MENU_WAVE,
        ICON_MENU_DISLIKE,
        ICON_MENU_TRASH,
        ICON_MENU_EDIT,
        ICON_MENU_PLUS,
        ICON_MENU_CHEVRON_RIGHT,
        ICON_LAST
    };
    static constexpr int kLikedCoverSlot = 3800;
    static constexpr int kPlaylistCoverBase = 3810;
    static constexpr int kMaxAccountPlaylists = 100;
    static_assert(kPlaylistCoverBase + kMaxAccountPlaylists <= ICON_NAV_VIBE,
                  "playlist covers overlap icon slots");
    static_assert(ICON_LAST <= 4096, "icon slots exceed the cover table");

    struct Region {
        int id = 0;
        Rect rect;
        int cursor = 0;
    };
    struct LikeOutcome;

    float sidebarW() const;
    float pagePad() const;
    int likedSlot() const;
    int trackCount() const;
    const Track& track(int index) const;
    double currentDuration() const;
    double shownProgress() const;
    bool isPreviewClip() const;
    float settingsEase() const;

    void updateHover();
    void updatePresence();
    int hitIndex(float x, float y) const;
    const Region* findRegion(int id) const;
    void addRegion(int id, Rect rect, int cursor = 0);
    float hoverAmt(int id) const;
    Col mixHover(Col base, Col hovered, int id, float maxHover = 1.f) const;
    void toast(const std::string& message);
    float pageIntro() const;
    float scrollY() const;
    float waveRound() const;

    void beginAudio(int index, bool playWhenReady);
    void togglePlay();
    void selectTrack(int index, bool newCover);
    void nextTrack(bool autoAdvance);
    void prevTrack();
    void seekTo(double seconds);
    void seekBy(double seconds);
    void startQueue(int context, const std::vector<int>& ids, int trackIndex);
    void playTrackFromVisible(int index);
    void applyWavePrefs();
    void refreshWave();
    void clearWaveSource();
    void toggleLike(int index);
    void goScreen(Screen screen);
    void listenLiked();
    void shuffleLiked();
    void listenPlaylist();
    void shufflePlaylist();
    void downloadLiked();
    void resetLikedFilters();
    void applyLikedFilters(const std::vector<YandexTrackFilter>& incoming);
    void toggleMute();
    void setVolume(float value);
    void invoke(int id);
    void updateSliderFromMouse(int id, float x);
    void updateVolumeFromMouse(float y);
    void updateBrightnessFromMouse(float x);
    void pasteClipboard();
    float trackHueFor(int index) const;
    float trackEnergyFor(int index) const;
    Palette wavePaletteFor(int index) const;
    std::vector<int> visibleLikedIds() const;
    int indexForYandexId(const std::string& yandexId) const;
    int ensureLiveTrack(const YandexWaveTrack& wt);
    std::vector<std::string> waveSeedsFromPrefs() const;
    void requestWaveSession(bool userRequest, bool keepPlaying);
    void requestWaveNext(bool urgent);
    void queueWaveFeedback(const std::string& type, int index, double played = 0.0,
                           double total = 0.0);
    void noteWavePlaybackStarted();
    void applyWaveSession(const LikeOutcome& outcome);
    void appendWaveBatch(const std::vector<YandexWaveTrack>& tracks);
    void saveWaveForSource();
    bool resumeSavedWave();
    bool hasAccount() const { return !likeToken_.empty(); }
    const std::vector<Playlist>& playlistsNow() const;
    std::vector<std::string> likedFilterNamesNow() const;
    void openPlaylist(int index);
    void requestAccountLibrary();
    void applyAccountLibrary(const LikeOutcome& outcome);
    void requestPlaylistTracks(int index);
    void applyPlaylistTracks(const LikeOutcome& outcome);
    void queueCoverDownload(int index, const std::string& url, const std::string& path,
                            bool playlist);
    void ensurePlaylistCover(int index);
    void submitAuthToken(const std::string& token);
    void pasteAuthFromClipboard();
    void importInstalledAuth();
    void requestDeviceLogin();
    bool copyAuthCode();
    void showAuthOverlay();
    void dismissAuthOverlay();
    void finishAuthClose();
    void completeLogin(const LikeOutcome& outcome);
    void drawAuth(Renderer& r);
    void drawIntro(Renderer& r);
    void drawWaveSourcePill(Renderer& r, float cx, float alpha);
    void drawGeneralSettings(Renderer& r);
    void drawTrackMenu(Renderer& r);
    void drawPlaylistMenu(Renderer& r);
    void drawMenuItem(Renderer& r, int layer, Rect row, int rid, int iconSlot,
                      const std::string& label, bool chevron = false, bool danger = false,
                      float alpha = 1.f);
    void drawWaveSearch(Renderer& r);
    void openTrackMenu(int index);
    void requestAddToPlaylist(int trackIndex, int playlistIndex);
    void requestCreatePlaylist(const std::string& title, int trackIndex = -1);
    void requestRemoveTrackFromPlaylist(int trackIndex);
    void requestRenamePlaylist(int playlistIndex, const std::string& title);
    void requestDeletePlaylist(int playlistIndex);
    void requestRemovePlaylistLike(int playlistIndex);
    void requestPlaylistReorder(int playlistIndex, int fromIndex, int toIndex);
    void submitPlaylistRename();
    void requestToggleDislike(int trackIndex);
    void requestWaveByTrack(int trackIndex);
    void pastePlaylistName();
    void pasteWaveSearch();
    void pasteInto(std::string& destination, size_t maxChars);
    std::vector<int> waveSearchResults() const;
    void requestTrackSearch(const std::string& query);
    void loadAppSettings();
    void saveAppSettings();
    void loadPins();
    bool savePins();
    bool isPlaylistPinned(const std::string& key) const;
    bool isTrackPinned(const std::string& yandexId) const;
    std::string coverUrlForTrack(int index) const;
    std::string playlistKey(const Playlist& pl) const;
    int accountPlaylistIndexForKey(const std::string& key) const;
    void togglePlaylistPin(int playlistIndex);
    void toggleTrackPin(int trackIndex);
    void unpinPinnedPlaylist(int pinnedPos);
    void unpinPinnedTrack(int pinnedPos);
    void openPinnedPlaylist(int pinnedPos);
    void playPinnedTrack(int pinnedPos);
    void toggleLikedPin();
    void playPinnedLiked();
    std::vector<int> allLikedIds() const;
    void cancelPendingPinnedPlay();
    void beginWaveRemoval(int waveId);
    void beginPlaylistRemoval(const std::string& key);
    float waveRemovalProgress(int waveId) const;
    float playlistRemovalProgress(const std::string& key) const;
    bool hasPendingPlaylistRemoval() const;
    void updateRemovals(double dt);
    void removeAccountPlaylistLocal(int index);
    void loadWavePresets();
    bool saveWavePresets();
    void toggleWavePin(int presetIndex);
    void openWavePreset(int presetIndex);
    void deleteWavePreset(int presetIndex);
    void createWaveDraft();
    std::vector<std::string> defaultPinnedKeys() const;
    void loadPinnedOrder();
    bool savePinnedOrder();
    void syncPinnedOrder();
    void updatePinnedDrag();
    void finishPinnedDrag(bool commit);
    void closeTrackMenu();
    void closePlaylistMenu();
    void dismissAddDialog();
    void dismissContextMenu();
    void openWaveRename(int presetIndex);
    void closeWaveRename();
    void submitWaveRename();
    bool anyOverlayClosing() const;
    void openExpandedPlayer();
    void closeExpandedPlayer();

    void drawSidebarBg(Renderer& r);
    void drawSidebarContent(Renderer& r, int layer);
    void drawSidebarPins(Renderer& r);
    void drawAddDialog(Renderer& r);
    void drawContextMenu(Renderer& r);
    void drawWaveRename(Renderer& r);
    void drawWave(Renderer& r);
    void drawCollection(Renderer& r);
    void drawLiked(Renderer& r);
    void drawPlaylist(Renderer& r);
    void drawTrackRow(Renderer& r, int layer, int trackIndex, Rect row, bool narrow,
                        int playlistPos = -1, bool dragging = false);
    void drawMiniPlayer(Renderer& r);
    void drawExpandedPlayer(Renderer& r);
    void cancelTrackDrag();
    bool updateButtonVisible() const;
    void drawUpdateButton(Renderer& r);
    void requestUpdateCheck(bool userInitiated = false);
    void startUpdateDownload();
    bool launchSelfUpdate();
    void drawVolumePopover(Renderer& r);
    void drawLikedMenu(Renderer& r);
    void drawSettings(Renderer& r);
    void drawToast(Renderer& r);
    void drawHeart(Renderer& r, int layer, float cx, float cy, float size, bool filled, Col color,
                   float alpha = 1.f, float scale = 1.f);
    void drawMultiline(Renderer& r, int layer, float cx, float cy, const std::vector<std::string>& lines,
                       float size, float lineHeight, Col color, float alpha = 1.f, float scale = 1.f);
    void drawCentered(Renderer& r, int layer, float cx, float cy, const std::string& text, float size,
                      Col color, float alpha = 1.f);
    void drawPageTitle(Renderer& r, int layer, float x, float y, const std::string& text, float size,
                       float maxWidth);
    void drawRoundButton(Renderer& r, int layer, Rect rect, int regionId, bool active, bool pressed,
                         float alpha = 1.f);
    void drawSearchIcon(Renderer& r, int layer, float cx, float cy, Col color);
    void drawLikeIcon(Renderer& r, int layer, float cx, float cy, float baseSize, int trackIndex);
    void drawPlayButton(Renderer& r, int layer, Rect rect, int regionId, bool primary, float iconScale,
                        float alpha = 1.f);
    bool drawIcon(Renderer& r, int layer, int slot, Rect rect, Col tint, float alpha = 1.f);
    void ensureCover(int index);
    void drainEvictedCovers();
    void loadRendererAssets();
    void scheduleTrackCoverRetry(int index);
    void schedulePlaylistCoverRetry(int index);
    bool hasWaveSource() const;
    void prefetchCovers();
    void likeWorkerMain();

    struct LikeJob {
        int index = -1;
        bool target = false;
        unsigned long long gen = 0;
        bool refresh = false;
        int waveOp = 0;
        std::string trackId;
        std::vector<std::string> waveSeeds;
        std::string waveSessionId;
        YandexWaveFeedback waveFeedback;
        std::string authToken;
        std::string coverUrl;
        std::string coverPath;
        std::string playlistUid;
        std::string playlistOwnerUid;
        std::string playlistKey;
        int playlistKind = 0;
        std::string playlistTitle;
        std::string query;
        long long revision = 0;
        int fromIndex = 0;
        int toIndex = 0;
        std::string deviceCode;
        int pollInterval = 5;
        std::string updateZipUrl;
        std::string updateShaUrl;
        std::string updateZipPath;
        std::string updateApiUrl;
    };
    struct LikeOutcome {
        int index = -1;
        bool target = false;
        unsigned long long gen = 0;
        bool ok = false;
        bool refresh = false;
        int waveOp = 0;
        std::string error;
        std::vector<std::string> likedIds;
        std::string waveSessionId;
        std::string waveName;
        std::string waveBatchId;
        std::vector<std::string> waveSeeds;
        std::vector<YandexWaveTrack> waveTracks;
        YandexAccountLibrary library;
        std::vector<YandexWaveTrack> playlistTracks;
        std::string accountUid;
        std::string accountName;
        std::string playlistKey;
        int playlistKind = 0;
        long long revision = 0;
        int createdKind = 0;
        std::string playlistTitle;
        std::string trackId;
        std::string query;
        std::vector<YandexWaveTrack> searchTracks;
        int fromIndex = 0;
        int toIndex = 0;
        std::string deviceCode;
        std::string userCode;
        std::string verificationUrl;
        std::string loginToken;
        int pollInterval = 5;
        int expiresIn = 600;
        bool pending = false;
        std::string updateTag;
        std::string updateZipUrl;
        std::string updateShaUrl;
    };
    struct PinnedTrack {
        std::string yandexId;
        std::string title;
        std::string artist;
        std::string coverUrl;
        int duration = 1;
    };
    struct WavePreset {
        int id = 0;
        Prefs prefs;
        std::string title;
        int color = 0;
        bool pinned = false;
    };
    struct PinnedRowAnim {
        float y = 0.f;
        float alpha = 0.f;
        bool removing = false;
        int kind = 0;  // 0 = playlist, 1 = wave preset, 2 = track
        int target = 0;
        int pinPos = 0;
        std::string title;
        std::string subtitle;
        int waveColor = -1;
    };
    struct PendingRemoval {
        int kind = 0;  // 0 = wave preset, 1 = playlist
        int id = 0;    // wave id
        std::string key;  // playlist identity
        float progress = 0.f;
    };
    struct TrackRemovalGhost {
        int playlistIndex = -1;
        int trackIndex = -1;
        int position = 0;
        float progress = 0.f;
    };

    Renderer* renderer_ = nullptr;
    std::string baseDir_;

    int width_ = 1280;
    int height_ = 800;
    double now_ = 0.0;
    double dt_ = 0.016;
    Screen screen_ = SCR_WAVE;
    double screenChangedAt_ = -10.0;
    int current_ = 8;
    std::vector<int> queue_;
    int queueIndex_ = 0;
    int queueContext_ = 0;
    int queuePlaylistIndex_ = 0;
    bool playing_ = false;
    bool shuffle_ = false;
    double progress_ = 0.0;
    double seekPreview_ = -1.0;
    std::vector<uint8_t> liked_;
    std::vector<uint8_t> coverTried_;
    std::vector<uint8_t> coverAttempts_;
    std::vector<double> coverRetryAt_;
    std::vector<Track> dynamicTracks_;
    std::vector<std::string> dynamicCoverPaths_;
    std::vector<std::string> dynamicCoverUrls_;
    std::vector<uint8_t> dynamicCoverQueued_;
    std::vector<std::string> staticCoverUrls_;
    std::vector<std::string> staticCoverPaths_;
    std::vector<uint8_t> staticCoverQueued_;
    std::unordered_map<std::string, int> dynamicByYandexId_;
    bool accountLibraryLoaded_ = false;
    bool accountLibraryFetching_ = false;
    std::string libraryUid_;
    double libraryRefreshAt_ = -10.0;
    int likedFetchFailures_ = 0;
    double likedRefreshRetryAt_ = -10.0;
    std::string accountUid_;
    std::string accountName_;
    std::vector<Playlist> accountPlaylists_;
    std::vector<int> accountLikedOrder_;
    std::unordered_set<std::string> dislikedYandexIds_;
    std::vector<std::string> playlistCoverUrls_;
    std::vector<std::string> playlistCoverPaths_;
    std::vector<uint8_t> playlistCoverTried_;
    std::vector<uint8_t> playlistCoverQueued_;
    std::vector<uint8_t> playlistCoverLoaded_;
    std::vector<uint8_t> playlistCoverAttempts_;
    std::vector<double> playlistCoverRetryAt_;
    bool playlistLoading_ = false;
    int playlistLoadingIndex_ = -1;
    unsigned long long playlistLoadGen_ = 0;
    bool authOverlay_ = false;
    bool authBusy_ = false;
    bool authClosing_ = false;
    float authAnim_ = 0.f;
    double authCopiedAt_ = -10.0;
    bool hasInstalledSession_ = false;
    std::string authError_;
    std::string authPendingToken_;
    unsigned long long authSeq_ = 0;
    bool authDeviceActive_ = false;
    bool authDevicePolling_ = false;
    std::string authDeviceCode_;
    std::string authUserCode_;
    std::string authVerifyUrl_;
    int authDeviceInterval_ = 5;
    double authDeviceNextPollAt_ = 0.0;
    double authDeviceExpiresAt_ = 0.0;
    unsigned long long authDeviceGen_ = 0;
    int settingsMode_ = 0;  // 0 = wave setup, 1 = general settings
    bool disableIntroAnimation_ = false;
    bool coverAnimationEnabled_ = true;
    bool waveVibrationEnabled_ = true;
    float waveFixedHue_ = -1.f;
    int appBrightness_ = 100;
    bool introActive_ = false;
    double introStartedAt_ = -1.0;
    bool presenceEnabled_ = false;
    int trackMenuIndex_ = -1;
    int trackMenuPage_ = 0;
    bool newPlaylistOpen_ = false;
    int trackMenuScroll_ = 0;
    float trackMenuAnim_ = 0.f;
    float trackSubmenuAnim_ = 0.f;
    float trackMenuAnchorX_ = -1.f;
    float trackMenuAnchorY_ = -1.f;
    bool trackMenuPreferLeft_ = false;
    bool trackMenuClosing_ = false;
    int playlistMenuIndex_ = -1;
    int playlistMenuPage_ = -1;
    std::string playlistMenuKey_;
    float playlistMenuAnim_ = 0.f;
    bool playlistMenuClosing_ = false;
    Rect playlistMenuButtonRect_;
    std::string playlistRename_;
    std::string playlistName_;
    int addDialogMode_ = 0;  // 0 = closed, 1 = choose playlist/wave, 2 = wave editor
    bool addDialogClosing_ = false;
    float addDialogAnim_ = 0.f;
    Prefs waveDraft_;
    int waveDraftColor_ = 0;
    int contextMenuKind_ = 0;  // 0 = none, 1 = playlist, 2 = wave preset
    int contextMenuIndex_ = -1;
    std::string contextMenuPlaylistKey_;
    int contextMenuWaveId_ = 0;
    bool contextMenuOpen_ = false;
    float contextMenuAnim_ = 0.f;
    float contextMenuX_ = 0.f;
    float contextMenuY_ = 0.f;
    bool waveRenameOpen_ = false;
    bool waveRenameClosing_ = false;
    int waveRenameId_ = 0;
    float waveRenameAnim_ = 0.f;
    std::string waveRenameText_;
    std::vector<std::string> pinnedPlaylistKeys_;
    std::vector<PinnedTrack> pinnedTracks_;
    bool likedPinned_ = false;
    std::vector<WavePreset> wavePresets_;
    std::vector<PendingRemoval> removals_;
    TrackRemovalGhost playlistTrackGhost_;
    std::unordered_map<int, float> playlistRowOffsets_;
    bool libraryRefreshDeferred_ = false;
    UpdatePhase updatePhase_ = UPDATE_IDLE;
    std::string appVersion_;
    std::string updateTag_;
    std::string updateZipUrl_;
    std::string updateShaUrl_;
    std::string updateZipPath_;
    std::string updateError_;
    std::string updateStatus_;
    unsigned long long updateGen_ = 0;
    bool updateAllowHttp_ = false;
    bool updateCheckNotify_ = false;
    std::string pinsPath_;
    std::string wavePresetsPath_;
    int nextWavePresetId_ = 1;
    bool pendingPinnedPlaylistPlay_ = false;
    std::string pendingPinnedPlaylistKey_;
    std::unordered_map<std::string, PinnedRowAnim> pinnedRowAnim_;
    std::unordered_set<std::string> pinnedEntering_;
    std::vector<std::string> pinnedOrder_;
    std::string pinOrderPath_;
    bool pinnedOrderCustom_ = false;
    std::unordered_map<int, std::string> pinnedOpenRegionKeys_;
    std::string pinDragKey_;
    bool pinDragArmed_ = false;
    bool pinDragActive_ = false;
    bool pinDragReordered_ = false;
    bool trackDragArmed_ = false;
    bool trackDragActive_ = false;
    int trackDragStartY_ = 0;
    int trackDragFrom_ = -1;
    int trackDragTarget_ = -1;
    int trackDragCurrent_ = -1;
    int trackDragPlaylist_ = -1;
    std::vector<int> trackDragOriginalOrder_;
    std::vector<int> trackDragRowKeys_;
    std::unordered_map<int, float> trackDragRowY_;
    bool playlistReorderBusy_ = false;
    int pinDragStartX_ = 0;
    int pinDragStartY_ = 0;
    float pinnedScroll_ = 0.f;
    float pinnedMaxScroll_ = 0.f;
    Rect pinnedListRect_;
    float searchAnim_ = 0.f;
    std::string waveQuery_;
    std::string searchDismissQuery_;
    std::vector<int> searchDismissIds_;
    bool waveSearchFocused_ = false;
    int waveSearchScroll_ = 0;
    std::vector<int> waveSearchApiResults_;
    std::string waveSearchFor_;
    bool waveSearchLoading_ = false;
    bool waveSearchFailed_ = false;
    unsigned long long waveSearchGen_ = 0;
    double waveSearchLastInputAt_ = -10.0;
    bool libraryRefreshPending_ = false;
    bool waveSessionActive_ = false;
    std::string waveSessionId_;
    std::string waveName_;
    std::vector<std::string> waveSeeds_;
    unsigned long long waveNewGen_ = 0;
    unsigned long long waveNextGen_ = 0;
    bool waveCreating_ = false;
    bool waveFetching_ = false;
    bool waveRequestUser_ = false;
    bool waveRequestPlaying_ = false;
    double waveNextAt_ = -10.0;
    bool wavePendingAdvance_ = false;
    bool wavePendingAdvanceAuto_ = false;
    std::vector<int> savedWaveQueue_;
    int savedWaveIndex_ = 0;
    bool hasSavedWave_ = false;
    bool waveByTrack_ = false;
    int waveByTrackSeed_ = -1;
    std::string waveByTrackTitle_;
    std::vector<std::string> waveSeedOverride_;
    float wavePillAnim_ = 0.f;
    std::vector<std::string> wavePillCacheLines_;
    int wavePillCacheSlot_ = 0;
    std::unordered_map<int, std::string> waveTrackBatch_;
    std::unordered_set<int> waveStarted_;
    std::string likeToken_;
    unsigned long long likeSeq_ = 0;
    std::unordered_map<int, unsigned long long> likeGen_;
    std::unordered_set<int> pendingLikes_;
    std::thread likeWorker_;
    std::mutex likeMutex_;
    std::condition_variable likeCv_;
    std::deque<LikeJob> likeJobs_;
    std::vector<LikeOutcome> likeOutcomes_;
    bool likeQuit_ = false;
    Prefs prefs_;
    std::string query_;
    int filter_ = 0;
    std::vector<YandexTrackFilter> likedFilters_;
    std::unordered_map<std::string, uint32_t> likedFilterMasks_;
    int selectedPlaylist_ = 0;
    bool collectionListView_ = false;
    float collectionViewAnim_ = 1.f;
    bool collectionViewPrevList_ = false;
    bool searchFocused_ = false;
    bool settingsOpen_ = false;
    float settingsAnim_ = 0.f;
    double settingsOpenedAt_ = -10.0;
    double refreshAt_ = -10.0;
    bool volumeOpen_ = false;
    bool volumeHoverSuppressed_ = false;
    float volumeAnim_ = 0.f;
    float volumeBeforeMute_ = 0.7f;
    bool expandedOpen_ = false;
    float expandedAnim_ = 0.f;
    float expandedControlsAnim_ = 0.f;
    bool repeatTrack_ = false;
    bool likedMenuOpen_ = false;
    double likedMenuAt_ = -10.0;
    float volume_ = 0.7f;
    float playVisual_ = 0.f;
    std::unordered_map<int, double> likeAnimAt_;
    double coverSwapAt_ = -10.0;
    int coverShownTrack_ = -1;
    int coverFadeFrom_ = -1;
    double titlePulseAt_ = -10.0;
    double auraPulseAt_ = -10.0;
    double shuffleAt_ = -10.0;
    float pointerX_ = 0.f, pointerY_ = 0.f;
    float pointerTargetX_ = 0.f, pointerTargetY_ = 0.f;
    float scroll_ = 0.f, scrollTarget_ = 0.f, maxScroll_ = 0.f;
    float lastListTop_ = -1.f;
    std::unordered_map<int, std::pair<float, float>> hueEnergyOverrides_;
    Palette auraPal_;
    bool auraPalInit_ = false;
    double auraTime_ = 0.0;
    double lastWaveFastAt_ = -10.0;
    float auraActivity_ = 1.f;
    float auraEnergy_ = 0.7f;
    float auraBeat_ = 0.f;
    float auraLevelAvg_ = 0.10f;
    std::string toast_;
    double toastAt_ = -10.0;
    double toastUntil_ = -10.0;
    int mouseX_ = 0, mouseY_ = 0;
    int hoverId_ = 0;
    int pressedId_ = 0;
    int cursor_ = CUR_ARROW;
    DragKind drag_ = DRAG_NONE;
    std::vector<Region> regions_;
    bool regionsSuppressed_ = false;
    std::unordered_map<int, float> hoverAnim_;
    AudioEngine audio_;
    DiscordRpc discord_;
    AudioState audioState_ = AUDIO_EMPTY;
    int audioTrack_ = -1;
    std::string audioError_;
    // Temporary files written by cover jobs are cleared together with the
    // ordinary audio cache; only the DPAPI session file is persistent.
    bool noDeviceWarned_ = false;
    std::mt19937 rng_;
    Rect likedMoreRect_;
    Rect volumeButtonRect_;
    Rect volumePopoverRect_;
    Rect heroSeekRect_;
    Rect miniSeekRect_;
    Rect expandedCoverRect_;
    Rect expandedSeekRect_;
    int expandedCoverShownTrack_ = -1;
    int expandedCoverFadeFrom_ = -1;
    double expandedCoverSwapAt_ = -10.0;
    Rect volumeSliderRect_;
    Rect settingsBrightnessRect_;
};
