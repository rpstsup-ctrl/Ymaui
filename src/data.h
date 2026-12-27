#pragma once

#include "common.h"

enum ArtKind : int {
    ART_HEART = 0,
    ART_BLOOM = 1,
    ART_SNOW = 2,
    ART_FLAME = 3,
    ART_MOUNTAIN = 4,
    ART_NIGHT = 5,
    ART_BARS = 6,
    ART_SLEEP = 7,
    ART_DUO = 8,
    ART_CASTLE = 9,
    ART_RAIN = 10,
    ART_NEON = 11,
    ART_GRID = 12,
    ART_ORBIT = 13,
    ART_SUN = 14,
    ART_CLOUD = 15,
    ART_BOLT = 16,
    ART_ROSE = 17,
    ART_WAVE = 18,
    ART_ORB = 19
};

struct Track {
    std::string id;
    std::string yandexId;
    std::string title;
    std::string addition;
    std::string artist;
    int duration = 0;
    bool explicitFlag = false;
    ArtKind art = ART_HEART;
    Palette pal;
    uint8_t actMask = 0;
    uint8_t chrMask = 0;
    uint8_t moodMask = 0;
    uint8_t langMask = 0;
    std::vector<std::string> tags;
    float hue = -1.f;
    float energy = 0.7f;
};

struct Prefs {
    int act = -1;
    int chr = -1;
    int mood = -1;
    int lang = -1;
};

struct GroupDef {
    std::string title;
    std::vector<std::string> options;
};

struct Playlist {
    std::string title;
    int kind = 0;
    std::vector<int> tracks;
    int trackCount = 0;
    long long revision = 0;
};

struct LikedFilter {
    std::string id;
    std::string name;
    std::vector<int> tracks;
};

const std::vector<Track>& allTracks();
const std::vector<std::string>& playlistFilters();
const std::vector<GroupDef>& waveGroups();
const std::vector<int>& likedTrackIds();
const std::vector<int>& myWaveIds();
const std::vector<Playlist>& userPlaylists();
const std::vector<LikedFilter>& likedFilters();
float yandexCollectionHue();
const Palette& likedPalette();
const Palette& moodPalette(int index);

std::string fullTitle(const Track& t);
int findTrack(const std::string& id);
std::vector<int> filteredLiked(const std::vector<uint8_t>& liked, const std::string& query,
                               int filterIndex);
std::vector<int> waveQueue(const Prefs& prefs, bool* relaxed = nullptr);
bool trackMatchesPref(const Track& t, int group, int value);
bool trackMatchesQuery(const Track& t, const std::string& query);
