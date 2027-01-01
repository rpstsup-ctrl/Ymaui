#include "app.h"

#include "region_ids.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

Rect expanded(Rect r, float d) {
    return Rect{r.x - d, r.y - d, r.w + 2.f * d, r.h + 2.f * d};
}

std::string countLabel(int n) {
    int a = std::abs(n) % 100;
    int b = std::abs(n) % 10;
    const char* word = "треков";
    if (!(a > 10 && a < 20)) {
        if (b == 1) word = "трек";
        else if (b >= 2 && b <= 4) word = "трека";
    }
    return std::to_string(n) + " " + word;
}

constexpr float kWaveSwatchHues[8] = {52.f, 18.f, 330.f, 292.f, 258.f, 220.f, 188.f, 148.f};

bool pinKeyNumber(const std::string& key, long& value) {
    if (key.size() < 2) return false;
    char* end = nullptr;
    value = std::strtol(key.c_str() + 1, &end, 10);
    return end != key.c_str() + 1 && *end == '\0';
}

Col hsvColor(float h, float s, float v, float a = 1.f) {
    h = std::fmod(h, 360.f);
    if (h < 0.f) h += 360.f;
    const float c = v * s;
    const float hp = h / 60.f;
    const float x = c * (1.f - std::fabs(std::fmod(hp, 2.f) - 1.f));
    float rr = 0.f, gg = 0.f, bb = 0.f;
    if (hp < 1.f) rr = c, gg = x;
    else if (hp < 2.f) rr = x, gg = c;
    else if (hp < 3.f) gg = c, bb = x;
    else if (hp < 4.f) gg = x, bb = c;
    else if (hp < 5.f) rr = x, bb = c;
    else rr = c, bb = x;
    const float m = v - c;
    return Col{rr + m, gg + m, bb + m, a};
}

void drawWavePresetOrb(Renderer& r, int layer, Rect rect, int colorIndex, float alpha = 1.f) {
    if (rect.w <= 1.f || rect.h <= 1.f || alpha <= 0.004f) return;
    const float hue = kWaveSwatchHues[std::clamp(colorIndex, 0, 7)];
    const float d = std::min(rect.w, rect.h);
    r.addShape(layer, rect, d * 0.5f, hsvColor(hue, 0.35f, 1.f, alpha),
               hsvColor(hue, 0.72f, 0.80f, alpha));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.22f, rect.y + rect.h * 0.38f, rect.w * 0.62f,
                    rect.h * 0.54f},
               d * 0.27f, hsvColor(hue, 0.78f, 0.58f, 0.14f * alpha),
               hsvColor(hue, 0.86f, 0.42f, 0.22f * alpha));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.16f, rect.y + rect.h * 0.11f, rect.w * 0.48f,
                    rect.h * 0.42f},
               d * 0.21f, hsvColor(hue, 0.18f, 1.f, 0.54f * alpha),
               hsvColor(hue, 0.28f, 1.f, 0.05f * alpha));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.27f, rect.y + rect.h * 0.18f, rect.w * 0.18f,
                    rect.h * 0.13f},
               d * 0.065f, rgba(0xffffff, 0.48f * alpha), rgba(0xffffff, 0.05f * alpha));
    r.addOutline(layer, rect, d * 0.5f, rgba(0xffffff, 0.18f * alpha), 1.f);
}

void drawMoodOrb(Renderer& r, int layer, Rect rect, int moodIndex, float opacity = 1.f) {
    if (rect.w <= 1.f || rect.h <= 1.f || opacity <= 0.004f) return;
    const Palette& p = moodPalette(std::clamp(moodIndex, 0, 3));
    const float d = std::min(rect.w, rect.h);
    r.addShape(layer, rect, d * 0.5f, alpha(p.hi, opacity), alpha(p.lo, opacity), 1.1f,
               rgba(0xffffff, 0.16f * opacity));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.22f, rect.y + rect.h * 0.38f, rect.w * 0.62f,
                    rect.h * 0.54f},
               d * 0.27f, alpha(p.mid, 0.16f * opacity), alpha(p.lo, 0.26f * opacity));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.16f, rect.y + rect.h * 0.11f, rect.w * 0.48f,
                    rect.h * 0.42f},
               d * 0.21f, alpha(mixc(p.hi, rgba(0xffffff), 0.40f), 0.55f * opacity),
               alpha(p.hi, 0.04f * opacity));
    r.addShape(layer,
               Rect{rect.x + rect.w * 0.27f, rect.y + rect.h * 0.18f, rect.w * 0.18f,
                    rect.h * 0.13f},
               d * 0.065f, rgba(0xffffff, 0.46f * opacity), rgba(0xffffff, 0.04f * opacity));
    r.addOutline(layer, rect, d * 0.5f, rgba(0xffffff, 0.18f * opacity), 1.f);
}

}  // namespace

void App::drawMultiline(Renderer& r, int layer, float cx, float cy,
                        const std::vector<std::string>& lines, float size, float lineHeight,
                        Col color, float alpha, float scale) {
    if (lines.empty()) return;
    const float sz = size * scale;
    const float lh = lineHeight * scale;
    const float total = lh * static_cast<float>(lines.size() - 1) + sz;
    const float firstY = cy - total * 0.5f - 0.01f * sz;
    for (size_t i = 0; i < lines.size(); ++i) {
        r.addText(layer, cx, firstY + static_cast<float>(i) * lh, lines[i], sz, color, 1, alpha);
    }
}

void App::drawCentered(Renderer& r, int layer, float cx, float cy, const std::string& text,
                       float size, Col color, float alpha) {
    r.addText(layer, cx, cy - 0.53f * size, text, size, color, 1, alpha);
}

bool App::drawIcon(Renderer& r, int layer, int slot, Rect rect, Col tint, float alpha) {
    if (!r.hasCoverImage(slot)) return false;
    r.addIcon(layer, rect, slot, tint, alpha);
    return true;
}

void App::drawHeart(Renderer& r, int layer, float cx, float cy, float size, bool filled, Col color,
                    float alpha, float scale) {
    static const std::vector<std::string> outline = {
        " .#.#.", " #...#", " .###.", " ..#..",
    };
    static const std::vector<std::string> solid = {
        " .#.#.", " #####", " #####", " ..#..",
    };
    drawMultiline(r, layer, cx, cy, filled ? solid : outline, size, size * 0.92f, color, alpha, scale);
}

void App::drawLikeIcon(Renderer& r, int layer, float cx, float cy, float baseSize, int trackIndex) {
    const bool liked = trackIndex >= 0 && trackIndex < static_cast<int>(liked_.size()) && liked_[trackIndex];
    float pop = 0.f;
    auto it = likeAnimAt_.find(trackIndex);
    if (it != likeAnimAt_.end()) {
        const float p = static_cast<float>((now_ - it->second) / 0.34);
        if (p >= 0.f && p < 1.f) pop = 1.f - p;
    }
    const float scale = 1.f + 0.28f * pop;
    const Col col = liked ? rgba(0xff628f) : rgba(0xebe7e2, 0.95f);
    drawHeart(r, layer, cx, cy, baseSize, liked, col, 1.f, scale);
}

void App::drawRoundButton(Renderer& r, int layer, Rect rect, int regionId, bool active, bool pressed) {
    const float h = hoverAmt(regionId);
    Col top = mixHover(rgba(0x1a1a1e), rgba(0x2c2c30), regionId);
    Col bot = mixHover(rgba(0x101012), rgba(0x1e1e22), regionId);
    if (pressed) {
        top = brighten(top, 0.80f);
        bot = brighten(bot, 0.80f);
    }
    if (active) {
        top = mixc(top, rgba(0x2d2a1f), 0.7f);
        bot = mixc(bot, rgba(0x1d1a12), 0.7f);
    }
    const Col border = active ? rgba(0xffe500, 0.72f)
                              : mixc(rgba(0xffffff, 0.18f), rgba(0xffffff, 0.38f), h);
    r.addShape(layer, rect, rect.w * 0.5f, top, bot, 1.2f, border);
}

void App::drawPlayButton(Renderer& r, int layer, Rect rect, int regionId, bool primary, float iconScale) {
    const float h = hoverAmt(regionId);
    const float press = pressedId_ == regionId ? 1.f : 0.f;
    drawRoundButton(r, layer, rect, regionId, false, pressedId_ == regionId);
    const bool loading = playing_ && audioState_ == AUDIO_LOADING;
    const int slot = playing_ ? ICON_PAUSE_PLAIN : ICON_PLAY_PLAIN;
    Col tint = mixc(rgba(0xffe500), rgba(0xffff90), std::min(1.f, h * 0.65f));
    if (press > 0.f) tint = brighten(tint, 0.84f);
    const float isz = rect.w * iconScale * (primary ? 0.44f : 0.50f);
    if (loading) {
        static const char spin[] = {'|', '/', '-', '\\'};
        char s[2] = {spin[static_cast<int>(now_ * 11.0) & 3], 0};
        drawCentered(r, layer, rect.cx(), rect.cy(), s, rect.w * 0.34f, tint);
    } else if (playing_) {
        if (!drawIcon(r, layer, slot, Rect{rect.cx() - isz * 0.5f, rect.cy() - isz * 0.5f, isz, isz},
                      tint)) {
            drawCentered(r, layer, rect.cx(), rect.cy(), "||", rect.w * 0.32f, tint);
        }
    } else {
        if (!drawIcon(r, layer, slot, Rect{rect.cx() - isz * 0.5f, rect.cy() - isz * 0.5f, isz, isz},
                      tint)) {
            drawCentered(r, layer, rect.cx() + 1.f, rect.cy(), ">", rect.w * 0.44f, tint);
        }
    }
}

void App::drawSearchIcon(Renderer& r, int layer, float cx, float cy, Col color) {
    if (!drawIcon(r, layer, ICON_SEARCH, Rect{cx - 9.f, cy - 9.f, 18.f, 18.f}, color)) {
        drawMultiline(r, layer, cx, cy, {" .--.", "(    )", " '--'/"}, 7.6f, 6.7f, color, 0.96f);
    }
}

void App::drawPageTitle(Renderer& r, int layer, float x, float y, const std::string& text, float size,
                        float maxWidth) {
    const bool bold = r.hasBoldUi();
    const std::string fitted = bold ? r.fitBoldText(text, size, maxWidth)
                                    : r.fitText(text, size, maxWidth);
    r.addText(layer, x, y, fitted, size, rgba(0xf7f3ed), 0, 1.f, bold);
}

void App::drawSidebarBg(Renderer& r) {
    const float sw = sidebarW();
    r.addShape(0, Rect{0.f, 0.f, sw, static_cast<float>(height_)}, 0.f, rgba(0x0b0b0e),
               rgba(0x070709));
    r.addBox(0, Rect{sw - 1.f, 0.f, 1.f, static_cast<float>(height_)}, rgba(0xffffff, 0.055f));
}

void App::drawSidebarContent(Renderer& r, int layer) {
    const float sw = sidebarW();
    // Project logo: the yellow nav-vibe mark followed by lowercase lettering.
    if (r.hasCoverImage(ICON_BRAND)) {
        r.addImage(layer, Rect{8.f, 18.f, 210.f, 56.f}, ICON_BRAND, 0.f, 1.f, 1.f);
    } else {
        const bool hasMark =
            drawIcon(r, layer, ICON_NAV_VIBE, Rect{10.f, 29.f, 34.f, 34.f}, rgba(0xffe500));
        r.addText(layer, hasMark ? 52.f : 22.f, 26.f, "ymaui", 28.f, rgba(0xffe500), 0, 1.f,
                  true);
    }

    // Sidebar track search sits above the navigation sections.
    {
        const Rect sb{16.f, 80.f, sw - 32.f, 38.f};
        const bool focused = waveSearchFocused_;
        const bool clearing =
            waveQuery_.empty() && !searchDismissQuery_.empty() && searchAnim_ > 0.004f;
        const float searchFade = easeOutCubic(clampf(searchAnim_, 0.f, 1.f));
        r.addShape(layer, sb, 19.f, rgba(0x1b1b1e, 0.96f), rgba(0x141416, 0.96f), 1.1f,
                   focused ? rgba(0xffe500, 0.44f) : rgba(0xc6c2c0, 0.14f));
        drawSearchIcon(r, layer, sb.x + 20.f, sb.cy(),
                       focused ? rgba(0xffe500) : rgba(0xb7b3af));
        const float tx = sb.x + 38.f;
        const float maxText = sb.w - 70.f;
        if (waveQuery_.empty()) {
            r.addText(layer, tx, sb.y + 11.f, "Поиск треков", 13.f, rgba(0x8d8986));
        } else {
            r.addText(layer, tx, sb.y + 11.f, r.fitText(waveQuery_, 13.f, maxText), 13.f,
                      rgba(0xf2eff0));
        }
        if (clearing) {
            r.addText(layer, tx, sb.y + 11.f,
                      r.fitText(searchDismissQuery_, 13.f, maxText), 13.f, rgba(0xf2eff0),
                      0, searchFade);
        }
        if (focused && std::fmod(now_, 1.1) < 0.55) {
            const std::string shown = waveQuery_.empty() ? "" : r.fitText(waveQuery_, 13.f, maxText);
            r.addBox(layer, Rect{tx + r.textWidth(shown, 13.f) + 2.f, sb.y + 10.f, 1.5f, 18.f},
                     rgba(0xffe500));
        }
        addRegion(RID_WAVE_SEARCH, sb, CUR_IBEAM);
        if (!waveQuery_.empty() || clearing) {
            const float xvis = searchFade;
            const float size = 24.f * (0.64f + 0.36f * xvis);
            const Rect cb{sb.right() - 29.f + (24.f - size) * 0.5f,
                          sb.y + 7.f + (24.f - size) * 0.5f, size, size};
            r.addShape(layer, cb, size * 0.5f, rgba(0x303034, xvis), rgba(0x28282c, xvis));
            if (!drawIcon(r, layer, ICON_CLOSE,
                          Rect{cb.cx() - 6.f, cb.cy() - 6.f, 12.f, 12.f},
                          rgba(0xe6e2de, xvis))) {
                drawCentered(r, layer, cb.cx(), cb.cy(), "x", 11.5f, rgba(0xe6e2de, xvis));
            }
            if (!waveQuery_.empty()) {
                addRegion(RID_WAVE_SEARCH_CLEAR, expanded(cb, 4.f), CUR_HAND);
            }
        }
    }

    float navY = 132.f;
    for (int i = 0; i < 2; ++i) {
        const Rect item{16.f, navY, sw - 32.f, 48.f};
        const int id = i == 0 ? RID_NAV_WAVE : RID_NAV_COLLECTION;
        const bool active = i == 0 ? screen_ == SCR_WAVE : screen_ != SCR_WAVE;
        const Col bg = active ? rgba(0x1b1b1e)
                              : mixHover(rgba(0x000000, 0.f), rgba(0x141416), id, 0.9f);
        r.addBox(layer, item, bg, 14.f);
        if (active) r.addOutline(layer, item, 14.f, rgba(0xffffff, 0.055f), 1.f);
        const Rect plate{item.x + 10.f, item.y + 8.f, 32.f, 32.f};
        r.addShape(layer, plate, 9.f, active ? rgba(0x28282b) : rgba(0x1c1c1f),
                   rgba(0x151518), 1.f, rgba(0xffffff, 0.05f));
        const Col ic = active ? rgba(0xf7f4ef) : mixHover(rgba(0xaeaba6), rgba(0xffffff), id);
        if (!drawIcon(r, layer, i == 0 ? ICON_NAV_VIBE : ICON_NAV_COLLECTION,
                      Rect{plate.cx() - 11.f, plate.cy() - 11.f, 22.f, 22.f}, ic)) {
            drawCentered(r, layer, plate.cx(), plate.cy(), i == 0 ? "*" : "<3", 14.f, ic);
        }
        const Col tc = active ? rgba(0xf7f4ee) : mixHover(rgba(0xadaaa6), rgba(0xffffff), id);
        r.addText(layer, item.x + 54.f, item.y + 15.f, i == 0 ? "Моя волна" : "Коллекция", 15.f, tc);
        addRegion(id, item, CUR_HAND);
        navY += 54.f;
    }

    // General settings entry, anchored to the bottom of the sidebar.
    {
        const Rect item{16.f, static_cast<float>(height_) - 64.f, sw - 32.f, 48.f};
        const bool active = settingsOpen_ && settingsMode_ == 1;
        const Col bg = active ? rgba(0x1b1b1e)
                              : mixHover(rgba(0x000000, 0.f), rgba(0x141416), RID_NAV_SETTINGS, 0.9f);
        r.addBox(layer, item, bg, 14.f);
        if (active) r.addOutline(layer, item, 14.f, rgba(0xffffff, 0.055f), 1.f);
        const Rect plate{item.x + 10.f, item.y + 8.f, 32.f, 32.f};
        r.addShape(layer, plate, 9.f, active ? rgba(0x28282b) : rgba(0x1c1c1f),
                   rgba(0x151518), 1.f, rgba(0xffffff, 0.05f));
        const Col ic =
            active ? rgba(0xffe500) : mixHover(rgba(0xaeaba6), rgba(0xffffff), RID_NAV_SETTINGS);
        if (!drawIcon(r, layer, ICON_MORE, Rect{plate.cx() - 11.f, plate.cy() - 11.f, 22.f, 22.f},
                      ic)) {
            drawCentered(r, layer, plate.cx(), plate.cy(), "...", 14.f, ic);
        }
        r.addText(layer, item.x + 54.f, item.y + 15.f, "Настройки", 15.f,
                  active ? rgba(0xffe500)
                         : mixHover(rgba(0xadaaa6), rgba(0xffffff), RID_NAV_SETTINGS));
        addRegion(RID_NAV_SETTINGS, item, CUR_HAND);
    }

}

void App::drawSidebarPins(Renderer& r) {
    const float sw = sidebarW();
    struct PinRow {
        int kind = 0;  // 0 = playlist, 1 = wave preset, 2 = track, 3 = liked
        int pinPos = 0;
        int target = 0;
        std::string key;
    };
    pinnedOpenRegionKeys_.clear();
    syncPinnedOrder();
    std::vector<PinRow> rows;
    std::unordered_map<std::string, int> playlistPositions;
    for (int i = 0; i < static_cast<int>(pinnedPlaylistKeys_.size()); ++i) {
        playlistPositions.emplace(pinnedPlaylistKeys_[i], i);
    }
    std::unordered_map<int, int> waveIndexById;
    for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
        waveIndexById.emplace(wavePresets_[i].id, i);
    }
    std::unordered_map<std::string, int> trackPositions;
    for (int i = 0; i < static_cast<int>(pinnedTracks_.size()); ++i) {
        trackPositions.emplace(pinnedTracks_[i].yandexId, i);
    }
    for (const auto& key : pinnedOrder_) {
        if (key == "L") {
            if (likedPinned_) rows.push_back({3, 0, 0, key});
            continue;
        }
        if (key.size() < 2) continue;
        if (key[0] == 'P') {
            if (!accountLibraryLoaded_) continue;
            const std::string playlistPin = key.substr(1);
            const auto pos = playlistPositions.find(playlistPin);
            if (pos == playlistPositions.end()) continue;
            const int index = accountPlaylistIndexForKey(playlistPin);
            if (index >= 0) rows.push_back({0, pos->second, index, key});
        } else if (key[0] == 'W') {
            long id = 0;
            if (!pinKeyNumber(key, id)) continue;
            const auto it = waveIndexById.find(static_cast<int>(id));
            if (it == waveIndexById.end() || !wavePresets_[it->second].pinned) continue;
            rows.push_back({1, it->second, it->second, key});
        } else if (key[0] == 'T') {
            const std::string id = key.substr(1);
            const auto pos = trackPositions.find(id);
            if (pos == trackPositions.end()) continue;
            const int index = indexForYandexId(id);
            if (index >= 0) rows.push_back({2, pos->second, index, key});
        }
    }
    if (rows.empty() && pinnedRowAnim_.empty()) {
        pinnedMaxScroll_ = 0.f;
        pinnedListRect_ = Rect{};
        return;
    }

    const float headerY = 248.f;
    const float listTop = headerY + 22.f;
    const float listBottom = static_cast<float>(height_) - 74.f;
    const float listH = std::max(0.f, listBottom - listTop);
    const float rowH = 46.f;
    const float rowInnerH = 44.f;
    const float wheelTop = 238.f;
    pinnedMaxScroll_ = std::max(0.f, static_cast<float>(rows.size()) * rowH - listH);
    pinnedScroll_ = std::clamp(pinnedScroll_, 0.f, pinnedMaxScroll_);
    pinnedListRect_ = Rect{8.f, wheelTop, sw - 16.f, std::max(0.f, listBottom - wheelTop)};

    const float ky = 1.f - std::exp(-static_cast<float>(dt_) * 13.f);
    const float ka = 1.f - std::exp(-static_cast<float>(dt_) * 15.f);
    auto fillRow = [&](PinnedRowAnim& anim, int kind, int target, int pinPos) {
        anim.kind = kind;
        anim.target = target;
        anim.pinPos = pinPos;
        if (kind == 0) {
            if (target >= 0 && target < static_cast<int>(accountPlaylists_.size())) {
                anim.title = accountPlaylists_[target].title;
                anim.subtitle = "Плейлист";
            }
            anim.waveColor = -1;
        } else if (kind == 1) {
            if (target >= 0 && target < static_cast<int>(wavePresets_.size())) {
                anim.title = wavePresets_[target].title;
                anim.subtitle = "Моя волна";
                anim.waveColor = wavePresets_[target].color;
            }
        } else if (kind == 3) {
            anim.title = "Мне нравится";
            anim.subtitle = "Коллекция";
            anim.waveColor = -1;
        } else {
            if (target >= 0 && target < trackCount()) {
                const Track& t = track(target);
                anim.title = t.title;
                anim.subtitle = t.artist;
            }
            anim.waveColor = -1;
        }
    };

    std::unordered_set<std::string> currentKeys;
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const PinRow& row = rows[i];
        const float targetY =
            listTop + static_cast<float>(i) * rowH - pinnedScroll_;
        currentKeys.insert(row.key);
        auto it = pinnedRowAnim_.find(row.key);
        if (it == pinnedRowAnim_.end()) {
            PinnedRowAnim anim;
            const bool entering = pinnedEntering_.erase(row.key) > 0;
            anim.y = targetY + (entering ? 16.f : 0.f);
            anim.alpha = entering ? 0.f : 1.f;
            fillRow(anim, row.kind, row.target, row.pinPos);
            it = pinnedRowAnim_.emplace(row.key, std::move(anim)).first;
        } else {
            pinnedEntering_.erase(row.key);
            fillRow(it->second, row.kind, row.target, row.pinPos);
            it->second.removing = false;
        }
        PinnedRowAnim& anim = it->second;
        anim.y += (targetY - anim.y) * ky;
        anim.alpha += (1.f - anim.alpha) * ka;
        if (anim.alpha > 0.996f) anim.alpha = 1.f;
    }
    for (auto it = pinnedRowAnim_.begin(); it != pinnedRowAnim_.end();) {
        if (!currentKeys.count(it->first)) {
            it->second.removing = true;
            it->second.alpha += (0.f - it->second.alpha) * ka;
            if (it->second.alpha < 0.018f) it = pinnedRowAnim_.erase(it);
            else ++it;
        } else {
            ++it;
        }
    }
    if (rows.empty() && pinnedRowAnim_.empty()) return;

    r.addText(2, 28.f, headerY, "ЗАКРЕПЛЕНО", 10.5f, rgba(0x807c79));
    if (listH <= 1.f) return;
    r.setClip(5, Rect{0.f, listTop, sw, listH});

    auto drawRow = [&](const PinnedRowAnim& anim, bool active, const std::string& key) {
        if (anim.alpha <= 0.004f) return;
        if (anim.y + rowH < listTop - 1.f || anim.y > listBottom + 1.f) return;
        const float ry = anim.y;
        const float a = anim.alpha;
        const float rowX = 16.f;
        const float rowW = sw - 32.f;
        const Rect row{rowX, ry, rowW, rowInnerH};
        const int openRid =
            anim.kind == 3
                ? RID_PINNED_LIKED
                : (anim.kind == 0 ? RID_PINNED_PLAYLIST_BASE
                                  : anim.kind == 1 ? RID_PINNED_WAVE_BASE : RID_PINNED_TRACK_BASE) +
                      anim.pinPos;
        const int unpinRid =
            anim.kind == 3
                ? RID_PINNED_UNPIN_LIKED
                : (anim.kind == 0 ? RID_PINNED_UNPIN_PLAYLIST_BASE
                                  : anim.kind == 1 ? RID_PINNED_UNPIN_WAVE_BASE
                                                   : RID_PINNED_UNPIN_TRACK_BASE) +
                      anim.pinPos;
        bool selected = false;
        if (anim.kind == 0) {
            selected = screen_ == SCR_PLAYLIST && selectedPlaylist_ == anim.target;
        } else if (anim.kind == 1) {
            if (anim.target >= 0 && anim.target < static_cast<int>(wavePresets_.size())) {
                const Prefs& p = wavePresets_[anim.target].prefs;
                selected = screen_ == SCR_WAVE && queueContext_ == 0 && prefs_.act == p.act &&
                           prefs_.chr == p.chr && prefs_.mood == p.mood && prefs_.lang == p.lang;
            }
        } else if (anim.kind == 3) {
            selected = screen_ == SCR_LIKED || queueContext_ == 2;
        } else {
            selected = queueContext_ == 5 && current_ == anim.target;
        }
        const float hover = active ? hoverAmt(openRid) : 0.f;
        const bool dragging = active && !key.empty() && key == pinDragKey_;
        if (dragging) {
            r.addShape(5, row, 12.f, rgba(0xffffff, 0.08f * a), rgba(0xffffff, 0.045f * a), 1.f,
                       rgba(0xffe500, 0.32f * a));
        } else if (selected) {
            r.addShape(5, row, 12.f, rgba(0x1b1b1e, a), rgba(0x1b1b1e, a));
        } else if (hover > 0.01f) {
            r.addShape(5, row, 12.f, rgba(0xffffff, 0.045f * hover * a),
                       rgba(0xffffff, 0.025f * hover * a));
        }
        const Rect cov{row.x + 28.f, ry + 6.f, 32.f, 32.f};
        if (anim.kind == 3) {
            if (r.hasCoverImage(likedSlot())) {
                r.addImage(5, cov, likedSlot(), 8.f, 1.f, a);
            } else {
                r.artCover(5, cov, ART_HEART, likedPalette(), now_, 8.f, 1.f, a, 0.7f);
            }
        } else if (anim.kind == 0) {
            const bool valid = anim.target >= 0 &&
                               anim.target < static_cast<int>(accountPlaylists_.size());
            if (valid) ensurePlaylistCover(anim.target);
            if (valid && anim.target < static_cast<int>(playlistCoverLoaded_.size()) &&
                playlistCoverLoaded_[anim.target] &&
                r.hasCoverImage(kPlaylistCoverBase + anim.target)) {
                r.addImage(5, cov, kPlaylistCoverBase + anim.target, 8.f, 1.f, a);
            } else {
                r.artCover(5, cov, ART_BARS,
                           Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8),
                                   rgba(0x101024)},
                           now_, 8.f, 1.f, a,
                           static_cast<float>(std::max(0, anim.target)) * 0.5f);
            }
        } else if (anim.kind == 1) {
            drawWavePresetOrb(r, 5, cov, anim.waveColor, a);
        } else {
            const bool valid = anim.target >= 0 && anim.target < trackCount();
            if (valid) ensureCover(anim.target);
            if (valid && r.hasCoverImage(anim.target)) {
                r.addImage(5, cov, anim.target, 8.f, 1.f, a);
            } else if (valid) {
                const Track& tr = track(anim.target);
                r.artCover(5, cov, tr.art, tr.pal, now_, 8.f, 1.f, a, 0.6f);
            } else {
                r.artCover(5, cov, ART_BARS,
                           Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8),
                                   rgba(0x101024)},
                           now_, 8.f, 1.f, a, 0.f);
            }
        }
        const Rect pinBtn{row.x + 2.f, ry + 8.f, 24.f, 28.f};
        const float pinHover = active ? hoverAmt(unpinRid) : 0.f;
        if (pinHover > 0.01f) {
            r.addShape(5, pinBtn, 8.f, rgba(0xffffff, 0.07f * pinHover * a),
                       rgba(0xffffff, 0.03f * pinHover * a));
        }
        const Col pinCol =
            mixc(rgba(0x9a9691), rgba(0xffe500), pinHover);
        if (!drawIcon(r, 5, ICON_PIN,
                      Rect{pinBtn.cx() - 8.f, pinBtn.cy() - 8.f, 16.f, 16.f}, pinCol, a)) {
            drawCentered(r, 5, pinBtn.cx(), pinBtn.cy(), "P", 11.f, pinCol, a);
        }
        const float textX = cov.right() + 10.f;
        const float maxTextW = row.right() - textX - 16.f;
        const Col titleCol = selected ? rgba(0xffe500) : rgba(0xeae6e1);
        r.addText(5, textX, ry + 7.f, r.fitText(anim.title, 12.5f, maxTextW), 12.5f, titleCol, 0,
                  a);
        r.addText(5, textX, ry + 24.f, r.fitText(anim.subtitle, 10.5f, maxTextW), 10.5f,
                  rgba(0x878481), 0, a);
        const float gripA = active ? std::max(hover * 0.45f, dragging ? 0.7f : 0.f) * a : 0.f;
        if (gripA > 0.01f) {
            for (int g = 0; g < 3; ++g) {
                r.addBox(5, Rect{row.right() - 11.f, ry + 18.f + static_cast<float>(g) * 4.f, 6.f,
                                 1.4f},
                         rgba(0xffffff, gripA));
            }
        }
        if (active && a > 0.55f) {
            const float topY = std::max(ry, listTop);
            const float botY = std::min(ry + rowInnerH, listBottom);
            if (botY - topY > 4.f) {
                addRegion(openRid, Rect{row.x, topY, row.w, botY - topY}, CUR_HAND);
                pinnedOpenRegionKeys_[openRid] = key;
                const float pinTop = std::max(pinBtn.y, listTop);
                const float pinBot = std::min(pinBtn.bottom(), listBottom);
                if (pinBot - pinTop > 4.f) {
                    addRegion(unpinRid, Rect{pinBtn.x, pinTop, pinBtn.w, pinBot - pinTop},
                              CUR_HAND);
                }
            }
        }
    };

    for (const auto& kv : pinnedRowAnim_) {
        if (kv.second.removing) drawRow(kv.second, false, std::string());
    }
    for (const PinRow& row : rows) {
        auto it = pinnedRowAnim_.find(row.key);
        if (it != pinnedRowAnim_.end()) drawRow(it->second, true, row.key);
    }
}

void App::drawWaveSourcePill(Renderer& r, float cx, float alpha) {
    if (alpha <= 0.006f) return;
    const float fs = 18.5f;
    const float lineH = 24.f;
    const bool bold = r.hasBoldUi();
    const float mainW = static_cast<float>(width_) - sidebarW();
    const float maxTextW = clampf(mainW * 0.40f, 240.f, 430.f);
    std::vector<std::string> lines;
    int imageSlot = current_;
    const bool active = hasWaveSource();

    const bool queueSource =
        active && (queueContext_ == 2 || queueContext_ == 3 || queueContext_ == 4 ||
                   queueContext_ == 5);
    if (!active) {
        lines = wavePillCacheLines_;
        imageSlot = wavePillCacheSlot_;
    } else if (queueSource) {
        std::string label = "Сейчас из «Мне нравится»";
        if (queueContext_ == 5) {
            label = "Сейчас из закреплённого";
            imageSlot = current_;
        } else if (queueContext_ == 4) {
            label = "Сейчас из поиска";
            imageSlot = current_;
        } else if (queueContext_ == 3) {
            const auto& playlists = playlistsNow();
            if (queuePlaylistIndex_ >= 0 && queuePlaylistIndex_ < static_cast<int>(playlists.size())) {
                label = "Сейчас из плейлиста «" + playlists[queuePlaylistIndex_].title + "»";
                ensurePlaylistCover(queuePlaylistIndex_);
                if (queuePlaylistIndex_ < static_cast<int>(playlistCoverLoaded_.size()) &&
                    playlistCoverLoaded_[queuePlaylistIndex_]) {
                    imageSlot = kPlaylistCoverBase + queuePlaylistIndex_;
                }
            } else {
                label = "Сейчас из плейлиста";
            }
        } else {
            imageSlot = likedSlot();
        }
        std::string line;
        size_t pos = 0;
        while (pos < label.size()) {
            size_t next = label.find(' ', pos);
            if (next == std::string::npos) next = label.size();
            else if (next == pos) {
                ++pos;
                continue;
            }
            const std::string word = label.substr(pos, next - pos);
            const std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && r.textWidth(candidate, fs, bold) > maxTextW) {
                lines.push_back(r.fitText(line, fs, maxTextW, bold));
                line = word;
            } else {
                line = candidate;
            }
            pos = next;
        }
        if (!line.empty()) lines.push_back(r.fitText(line, fs, maxTextW, bold));
    } else if (waveByTrack_) {
        const bool seedValid = waveByTrackSeed_ >= 0 && waveByTrackSeed_ < trackCount();
        if (seedValid) imageSlot = waveByTrackSeed_;
        ensureCover(imageSlot);
        lines.push_back(r.fitText("Волна по треку", fs, maxTextW, bold));
        const std::string seedTitle =
            !waveByTrackTitle_.empty()
                ? waveByTrackTitle_
                : (seedValid ? track(waveByTrackSeed_).title : std::string("Моя волна"));
        lines.push_back(r.fitText(seedTitle, fs, maxTextW, bold));
    } else {
        std::vector<std::string> tokens;
        const auto& groups = waveGroups();
        const int values[4] = {prefs_.act, prefs_.chr, prefs_.mood, prefs_.lang};
        for (int g = 0; g < 4; ++g) {
            if (values[g] >= 0 && values[g] < static_cast<int>(groups[g].options.size())) {
                tokens.push_back(groups[g].options[values[g]]);
            }
        }
        if (tokens.empty()) return;
        std::string line;
        for (const auto& token : tokens) {
            const std::string candidate = line.empty() ? token : line + " · " + token;
            if (!line.empty() && r.textWidth(candidate, fs, bold) > maxTextW) {
                lines.push_back(line);
                line = token;
            } else {
                line = candidate;
            }
        }
        if (!line.empty()) lines.push_back(line);
        if (lines.size() > 4) lines.resize(4);
        for (auto& ln : lines) ln = r.fitText(ln, fs, maxTextW, bold);
        ensureCover(current_);
    }
    if (active) {
        wavePillCacheLines_ = lines;
        wavePillCacheSlot_ = imageSlot;
    }
    if (lines.empty()) return;
    float textW = 0.f;
    for (const auto& ln : lines) textW = std::max(textW, r.textWidth(ln, fs, bold));
    const float coverS = 44.f;
    const float padX = 14.f;
    const float gap = 12.f;
    const float closeD = 30.f;
    const float pillW = std::min(mainW - 32.f, padX + coverS + gap + textW + gap + closeD + padX);
    const float textH = static_cast<float>(lines.size()) * lineH;
    const float pillH = std::max(coverS + 16.f, textH + 26.f);
    const float py = 22.f - (1.f - alpha) * 10.f;
    const Rect pill{cx - pillW * 0.5f, py, pillW, pillH};
    r.addShape(2, pill, std::min(pillH * 0.5f, 34.f), rgba(0x0d0d0f, 0.62f * alpha),
               rgba(0x151517, 0.64f * alpha), 1.f, rgba(0xffffff, 0.08f * alpha));

    const Rect thumb{pill.x + padX, pill.y + (pill.h - coverS) * 0.5f, coverS, coverS};
    if (r.hasCoverImage(imageSlot)) {
        r.addImage(2, thumb, imageSlot, 10.f, 1.f, alpha);
    } else if (queueContext_ == 2) {
        r.artCover(2, thumb, ART_HEART, likedPalette(), now_, 10.f, 1.f, alpha, 0.7f);
    } else if (!queueSource && waveByTrack_ && waveByTrackSeed_ >= 0 &&
               waveByTrackSeed_ < trackCount()) {
        const Track& seed = track(waveByTrackSeed_);
        r.artCover(2, thumb, seed.art, seed.pal, now_, 10.f, 1.f, alpha, 0.6f);
    } else {
        r.artCover(2, thumb, track(current_).art, track(current_).pal, now_, 10.f, 1.f, alpha, 0.6f);
    }

    const float textX = thumb.right() + gap;
    const float textY = pill.y + (pill.h - textH) * 0.5f;
    for (size_t i = 0; i < lines.size(); ++i) {
        r.addText(2, textX, textY + static_cast<float>(i) * lineH, lines[i], fs, rgba(0xffe500), 0,
                  alpha, bold);
    }

    const Rect closeRect{pill.right() - padX - closeD, pill.y + (pill.h - closeD) * 0.5f, closeD,
                         closeD};
    const float ch = hoverAmt(RID_WAVE_FILTER_CLEAR);
    r.addShape(2, closeRect, closeD * 0.5f, rgba(0xffe500), rgba(0xffe500));
    if (ch > 0.01f) {
        r.addBox(2, Rect{closeRect.x, closeRect.y, closeRect.w, closeRect.h},
                 rgba(0xffffff, 0.16f * ch * alpha), closeD * 0.5f);
    }
    if (!drawIcon(r, 2, ICON_CLOSE,
                  Rect{closeRect.cx() - 7.f, closeRect.cy() - 7.f, 14.f, 14.f}, rgba(0x11112e),
                  alpha)) {
        drawCentered(r, 2, closeRect.cx(), closeRect.cy() - 1.f, "x", 16.f, rgba(0x11112e, alpha));
    }
    if (alpha > 0.55f) addRegion(RID_WAVE_FILTER_CLEAR, expanded(closeRect, 5.f), CUR_HAND);
}


void App::drawWave(Renderer& r) {
    const float sw = sidebarW();
    const float mainX = sw;
    const float mainW = static_cast<float>(width_) - mainX;
    const float cx = mainX + mainW * 0.5f;
    const float H = static_cast<float>(height_);
    const bool tight = H < 760.f;

    const float titleW = std::min(mainW * 0.84f, 1180.f);
    const float titleH = std::min(clampf(titleW * 0.185f, 96.f, 190.f), H * 0.25f);
    const float titleCY = H * 0.29f;
    const Rect titleRect{cx - titleW * 0.5f, titleCY - titleH * 0.5f, titleW, titleH};
    const float coverSize = clampf(H * 0.235f, 136.f, 232.f);
    const float coverTop = H * 0.50f;
    const Rect coverRect{cx - coverSize * 0.5f, coverTop, coverSize, coverSize};
    waveCoverRect_ = coverRect;
    const float round = waveRound();
    const float pillH = tight ? 50.f : 58.f;
    const float pillW = clampf(mainW * 0.40f, 240.f, 470.f);
    const float gap = tight ? 8.f : 10.f;
    const float metaTop = coverTop + coverSize + (tight ? 12.f : 18.f);
    const float rowCY = metaTop + pillH * 0.5f;
    const float rowW = round * 4.f + pillW + gap * 4.f;
    const float rowX = cx - rowW * 0.5f;
    const Rect volRect{rowX, rowCY - round * 0.5f, round, round};
    const Rect shufRect{rowX + round + gap, rowCY - round * 0.5f, round, round};
    const Rect pillRect{rowX + 2.f * (round + gap), rowCY - pillH * 0.5f, pillW, pillH};
    const Rect likeRect{rowX + 2.f * (round + gap) + pillW + gap, rowCY - round * 0.5f, round, round};
    const Rect setRect{likeRect.x + round + gap, rowCY - round * 0.5f, round, round};
    volumeButtonRect_ = volRect;

    const float playD = clampf(H * 0.082f, 58.f, 80.f);
    const float ctrlCY = metaTop + pillH + (tight ? 12.f : 16.f) + playD * 0.5f;
    const float skipOff = playD * 0.5f + 48.f * 0.95f;
    const Rect prevHit{cx - skipOff - 24.f, ctrlCY - 24.f, 48.f, 48.f};
    const Rect nextHit{cx + skipOff - 24.f, ctrlCY - 24.f, 48.f, 48.f};
    const Rect playRect{cx - playD * 0.5f, ctrlCY - playD * 0.5f, playD, playD};

    // The large moving backdrop and the extruded title are pure pixel-shader work.
    const Rect auraRect{mainX, H * 0.44f - H * 0.56f, mainW, H * 1.12f};
    const float auraPulse = pulseValue(now_, auraPulseAt_, 0.72f) * 0.85f +
                            pulseValue(now_, titlePulseAt_, 0.5f) * 0.42f;
    r.artAura(1, auraRect, auraTime_, 1.f, auraPulse, pointerX_, pointerY_, auraPal_,
              auraActivity_, now_, auraBeat_);
    const float titleAlpha = 1.f - wavePillAnim_;
    if (titleAlpha > 0.006f) {
        r.updateTitleMask(static_cast<int>(std::lround(titleRect.w)),
                          static_cast<int>(std::lround(titleRect.h)));
        r.artTitle(1, titleRect, now_, titleAlpha, pulseValue(now_, titlePulseAt_, 0.55f),
                   auraPal_, auraActivity_);
    }
    if (wavePillAnim_ > 0.006f) drawWaveSourcePill(r, cx, wavePillAnim_);

    // Cover artwork is real Yandex Music imagery, not character art.
    const float sourceFade = 1.f - expandedAnim_;
    r.addBox(2, Rect{coverRect.x - 1.f, coverRect.y + 13.f, coverRect.w + 2.f, coverRect.h},
             rgba(0x000000, 0.38f * sourceFade), 20.f);
    r.addBox(2, Rect{coverRect.x - 7.f, coverRect.y + 24.f, coverRect.w + 14.f, coverRect.h},
             rgba(0x000000, 0.22f * sourceFade), 26.f);
    if (current_ != coverShownTrack_) {
        coverFadeFrom_ = coverShownTrack_;
        coverShownTrack_ = current_;
    }
    ensureCover(current_);
    if (coverAnimationEnabled_) {
        const float revealT = clampf(static_cast<float>((now_ - coverSwapAt_) / 0.38), 0.f, 1.f);
        const float reveal = 0.025f + 0.975f * revealT * revealT * (3.f - 2.f * revealT);
        if (r.hasCoverImage(current_)) {
            r.addImage(2, coverRect, current_, 13.f, reveal, sourceFade);
        } else {
            r.artCover(2, coverRect, track(current_).art, track(current_).pal, now_, 13.f, reveal,
                       sourceFade, 0.8f);
        }
    } else {
        // When the generated reveal is off, crossfade smoothly from the previous cover.
        const float fadeT = clampf(static_cast<float>((now_ - coverSwapAt_) / 0.28), 0.f, 1.f);
        const float fade = fadeT * fadeT * (3.f - 2.f * fadeT);
        const int previous = coverFadeFrom_;
        if (previous >= 0 && previous < trackCount() && previous != current_ && fade < 0.999f) {
            const Track& prev = track(previous);
            ensureCover(previous);
            if (r.hasCoverImage(previous)) {
                r.addImage(2, coverRect, previous, 13.f, 1.f, (1.f - fade) * sourceFade);
            } else {
                r.artCover(2, coverRect, prev.art, prev.pal, now_, 13.f, 1.f,
                           (1.f - fade) * sourceFade, 0.8f);
            }
        }
        if (r.hasCoverImage(current_)) {
            r.addImage(2, coverRect, current_, 13.f, 1.f, fade * sourceFade);
        } else {
            r.artCover(2, coverRect, track(current_).art, track(current_).pal, now_, 13.f, 1.f,
                       fade * sourceFade, 0.8f);
        }
    }
    addRegion(RID_WAVE_COVER, coverRect, CUR_HAND);

    // Volume.
    drawRoundButton(r, 2, volRect, RID_VOLUME_BTN, volumeOpen_, pressedId_ == RID_VOLUME_BTN);
    Col volInk = mixHover(rgba(0xe8e4df), rgba(0xffffff), RID_VOLUME_BTN);
    if (volume_ <= 0.001f) volInk = rgba(0x7b7774);
    if (!drawIcon(r, 2, volume_ <= 0.001f ? ICON_VOLUME_OFF : ICON_VOLUME,
                  Rect{volRect.cx() - 9.f, volRect.cy() - 9.f, 18.f, 18.f}, volInk)) {
        drawMultiline(r, 2, volRect.cx(), volRect.cy(),
                      {"   /|", "  / |", " /  |))", "/___|))"}, 8.4f, 7.7f, volInk);
    }
    addRegion(RID_VOLUME_BTN, volRect, CUR_HAND);

    // Shuffle.
    drawRoundButton(r, 2, shufRect, RID_SHUFFLE, shuffle_, pressedId_ == RID_SHUFFLE);
    {
        const Col sc = shuffle_ ? rgba(0xffe500)
                                : mixHover(rgba(0xe5e1dc), rgba(0xffffff), RID_SHUFFLE);
        if (!drawIcon(r, 2, ICON_SHUFFLE,
                      Rect{shufRect.cx() - 9.f, shufRect.cy() - 9.f, 18.f, 18.f}, sc)) {
            drawCentered(r, 2, shufRect.cx(), shufRect.cy(), shuffle_ ? "~>" : "~/>", 14.f, sc);
        }
    }
    addRegion(RID_SHUFFLE, shufRect, CUR_HAND);

    // Current-track capsule.
    r.addShape(2, pillRect, pillH * 0.5f, rgba(0x19191c, 0.9f), rgba(0x101012, 0.92f), 1.f,
               rgba(0xffffff, 0.065f));
    const Track& cur = track(current_);
    const double dur = currentDuration();
    const double prog = std::clamp(shownProgress(), 0.0, dur);
    const float ratio = dur > 0.0 ? static_cast<float>(prog / dur) : 0.f;
    // The capsule itself fills like a progress bar, left to right.
    if (ratio > 0.0002f) {
        const Rect fillRect{pillRect.x + 2.f, pillRect.y + 2.f, pillRect.w - 4.f, pillRect.h - 4.f};
        r.addFill(2, fillRect, fillRect.h * 0.5f, ratio, rgba(0x9c9da2, 0.28f),
                  rgba(0x74757b, 0.18f));
    }
    const float pfs = tight ? 14.f : 15.5f;
    const std::string artist = cur.artist.empty() ? std::string("Яндекс Музыка") : cur.artist;
    const std::string title = fullTitle(cur);
    const std::string full = artist + " — " + title;
    const float textCY = pillRect.y + pillRect.h * 0.38f;
    const float py = textCY - 0.53f * pfs;
    if (r.textWidth(full, pfs) <= pillRect.w - 32.f) {
        const float total = r.textWidth(full, pfs);
        const float sx = pillRect.cx() - total * 0.5f;
        const std::string first = artist + " — ";
        const float w1 = r.textWidth(first, pfs);
        r.addText(2, sx, py, first, pfs, rgba(0xb1aeaa));
        r.addText(2, sx + w1, py, title, pfs, rgba(0xf6f2ec));
    } else {
        drawCentered(r, 2, pillRect.cx(), textCY, r.fitText(full, pfs, pillRect.w - 32.f), pfs,
                     rgba(0xf4f0eb));
    }
    const float tfs = 9.2f;
    const float tY = pillRect.y + pillRect.h - 20.f;
    r.addText(2, pillRect.x + 14.f, tY, formatTime(static_cast<int>(std::floor(prog))), tfs,
              rgba(0xa09d9a));
    r.addText(2, pillRect.right() - 14.f, tY, formatTime(static_cast<int>(std::lround(dur))), tfs,
              rgba(0xa09d9a), 2);
    heroSeekRect_ = pillRect;
    addRegion(RID_SEEK_HERO, heroSeekRect_, CUR_HAND);

    // Favorite.
    drawRoundButton(r, 2, likeRect, RID_LIKE_CURRENT, liked_[current_] != 0,
                    pressedId_ == RID_LIKE_CURRENT);
    {
        const Col lc = liked_[current_] ? rgba(0xff628f)
                                        : mixHover(rgba(0xe5e1dc), rgba(0xffffff), RID_LIKE_CURRENT);
        if (!drawIcon(r, 2, liked_[current_] ? ICON_LIKED : ICON_LIKE,
                      Rect{likeRect.cx() - 10.f, likeRect.cy() - 10.f, 20.f, 20.f}, lc)) {
            drawLikeIcon(r, 2, likeRect.cx(), likeRect.cy(), round * 0.18f, current_);
        }
    }
    addRegion(RID_LIKE_CURRENT, likeRect, CUR_HAND);

    // Wave settings trigger: three dots to the right of the heart.
    drawRoundButton(r, 2, setRect, RID_SETTINGS_OPEN, false, pressedId_ == RID_SETTINGS_OPEN);
    {
        const Col mc = mixHover(rgba(0xe8e4df), rgba(0xffffff), RID_SETTINGS_OPEN);
        if (!drawIcon(r, 2, ICON_MORE,
                      Rect{setRect.cx() - 10.f, setRect.cy() - 10.f, 20.f, 20.f}, mc)) {
            drawCentered(r, 2, setRect.cx(), setRect.cy(), "···", 21.f, mc);
        }
    }
    addRegion(RID_SETTINGS_OPEN, setRect, CUR_HAND);

    // Previous / next.
    auto drawSkip = [&](const Rect& hit, int id, bool isNext) {
        const float h = hoverAmt(id);
        const float press = pressedId_ == id ? 1.f : 0.f;
        drawRoundButton(r, 2, hit, id, false, pressedId_ == id);
        const Col c = press > 0.f ? rgba(0xffffff) : mixc(rgba(0xd0ccc7), rgba(0xffffff), h);
        const float isz = clampf(playD * 0.32f, 18.f, 24.f);
        if (!drawIcon(r, 2, isNext ? ICON_NEXT : ICON_PREV,
                      Rect{hit.cx() - isz * 0.5f, ctrlCY - isz * 0.5f, isz, isz}, c)) {
            drawCentered(r, 2, hit.cx(), ctrlCY, isNext ? ">|" : "|<", playD * 0.42f, c);
        }
        addRegion(id, hit, CUR_HAND);
    };
    drawSkip(prevHit, RID_PREV, false);
    drawSkip(nextHit, RID_NEXT, true);

    drawPlayButton(r, 2, playRect, RID_PLAY, true, 1.f);
    addRegion(RID_PLAY, playRect, CUR_HAND);

}

void App::drawTrackRow(Renderer& r, int layer, int trackIndex, Rect row, bool narrow,
                       int playlistPos, bool dragging) {
    const Track& t = track(trackIndex);
    ensureCover(trackIndex);
    const int playId = RID_PLAY_TRACK_BASE + trackIndex;
    const int likeId = RID_LIKE_TRACK_BASE + trackIndex;
    const int moreId = RID_TRACK_MORE_BASE + trackIndex;
    const int dragId = playlistPos >= 0 ? RID_TRACK_DRAG_BASE + playlistPos : 0;
    const float h = hoverAmt(playId);
    const float hl = hoverAmt(likeId);
    const float hm = hoverAmt(moreId);
    const float hd = dragId ? hoverAmt(dragId) : 0.f;
    const float hh = std::max({h, hl, hm, hd});
    const bool cur = trackIndex == current_;
    const bool showCoverState = cur || hh > 0.12f;
    if (dragging) {
        r.addShape(layer, row, 12.f, rgba(0xffffff, 0.08f), rgba(0xffffff, 0.045f), 1.f,
                   rgba(0xffe500, 0.32f));
    } else if (cur) {
        r.addBox(layer, row, rgba(0x18181b, 0.94f), 12.f);
        r.addOutline(layer, row, 12.f, rgba(0xffffff, 0.055f), 1.f);
    } else if (hh > 0.01f) {
        r.addBox(layer, row, rgba(0x18181b, 0.8f * hh), 12.f);
    }
    addRegion(playId, row, CUR_HAND);
    const float shift = playlistPos >= 0 ? 30.f : 0.f;
    if (dragId) {
        const float gripHover = std::max(hoverAmt(playId), hd);
        const float gripA = std::max(gripHover * 0.45f, dragging ? 0.7f : 0.f);
        if (gripA > 0.01f) {
            const Col grip = rgba(0xffffff, gripA);
            for (int g = 0; g < 3; ++g) {
                r.addBox(layer,
                         Rect{row.x + 15.f, row.cy() - 4.7f + static_cast<float>(g) * 4.f, 6.f, 1.4f},
                         grip);
            }
        }
        addRegion(dragId, Rect{row.x, row.y, 36.f, row.h}, CUR_HAND);
    }

    const float coverS = narrow ? 44.f : 46.f;
    const Rect cov{row.x + 6.f + shift, row.cy() - coverS * 0.5f, coverS, coverS};
    const float sc = 1.f + 0.035f * h;
    const Rect cc = expanded(cov, coverS * (sc - 1.f) * 0.5f);
    if (r.hasCoverImage(trackIndex)) {
        r.addImage(layer, cc, trackIndex, 9.f, 1.f, 1.f);
    } else {
        r.artCover(layer, cc, t.art, t.pal, now_, 9.f, 1.f, 1.f, 0.6f);
    }

    const float durW = r.textWidth("00:00", 11.5f);
    const Rect moreRect{row.right() - 12.f - 24.f, row.cy() - 14.f, 24.f, 28.f};
    const float durX = moreRect.x - 12.f - durW;
    const float likeCX = durX - 22.f;
    const Rect likeRect{likeCX - 16.f, row.cy() - 16.f, 32.f, 32.f};
    const float copyX = row.x + 6.f + shift + coverS + 12.f;
    const float copyMax = std::max(48.f, (likeRect.x - 8.f) - copyX);
    const float exW = t.explicitFlag ? 26.f : 0.f;
    const float titleSize = narrow ? 14.2f : 15.f;
    const std::string title = r.fitText(fullTitle(t), titleSize, copyMax - exW);
    const Col titleCol = cur ? rgba(0xffffff) : rgba(0xf0edf0);
    r.addText(layer, copyX, row.y + 9.f, title, titleSize, titleCol);
    if (t.explicitFlag) {
        r.addText(layer, copyX + r.textWidth(title, titleSize) + 7.f, row.y + 10.f, "(!)", 10.5f,
                  rgba(0x959294));
    }
    r.addText(layer, copyX, row.y + 32.f, r.fitText(t.artist, 12.2f, copyMax), 12.2f,
              rgba(0x858285));
    r.addText(layer, durX, row.cy() - 0.53f * 11.5f, formatTime(t.duration), 11.5f,
              rgba(0x8e8b8d));

    if (hl > 0.01f) {
        const float rr = 16.f + 2.f * hl;
        r.addBox(layer, Rect{likeCX - rr, row.cy() - rr, rr * 2.f, rr * 2.f},
                 rgba(0xffffff, 0.07f * hl), rr);
    }
    {
        const float isz = narrow ? 17.f : 18.f;
        Col lc = liked_[trackIndex] ? rgba(0xff628f)
                                    : mixc(rgba(0xc7c3be), rgba(0xffffff), hl);
        if (liked_[trackIndex]) lc = mixc(lc, rgba(0xffffff), hl * 0.35f);
        if (!drawIcon(r, layer, liked_[trackIndex] ? ICON_LIKED : ICON_LIKE,
                      Rect{likeCX - isz * 0.5f, row.cy() - isz * 0.5f, isz, isz}, lc)) {
            drawLikeIcon(r, layer, likeCX, row.cy(), narrow ? 7.3f : 7.7f, trackIndex);
        }
    }
    addRegion(likeId, likeRect, CUR_HAND);

    {
        if (hm > 0.01f) {
            r.addBox(layer, expanded(moreRect, 2.f), rgba(0xffffff, 0.07f * hm), 13.f);
        }
        const Col mc = mixc(rgba(0x8e8b8d), rgba(0xffffff), hm);
        if (!drawIcon(r, layer, ICON_MORE,
                      Rect{moreRect.cx() - 9.f, moreRect.cy() - 9.f, 18.f, 18.f}, mc)) {
            drawCentered(r, layer, moreRect.cx(), moreRect.cy(), "...", 14.f, mc);
        }
        addRegion(moreId, expanded(moreRect, 5.f), CUR_HAND);
    }

    if (showCoverState) {
        const bool showPause = cur && playing_;
        const Col oc = cur ? (playing_ ? rgba(0xffe500) : rgba(0xffffff)) : rgba(0xffe500, 0.95f);
        const float isz = coverS * 0.42f;
        if (!drawIcon(r, layer, showPause ? ICON_PAUSE_PLAIN : ICON_PLAY_PLAIN,
                      Rect{cov.cx() - isz * 0.5f, cov.cy() - isz * 0.5f, isz, isz}, oc)) {
            drawCentered(r, layer, cov.cx(), cov.cy(), showPause ? "||" : ">", coverS * 0.50f, oc);
        }
    }
}

void App::drawCollection(Renderer& r) {
    const float sw = sidebarW();
    const float mainX = sw;
    const float mainW = static_cast<float>(width_) - mainX;
    r.addShape(0, Rect{mainX, 0.f, mainW, static_cast<float>(height_)}, 0.f, rgba(0x111113),
               rgba(0x08080a));
    const float pad = pagePad();
    const float x = mainX + pad;
    const float contentW = mainW - 2.f * pad;
    const float top = 30.f - scrollY();

    const float backH = hoverAmt(RID_COLLECTION_BACK);
    const Rect backRect{x, top + 4.f, 30.f, 30.f};
    r.addShape(1, backRect, 15.f, mixc(rgba(0x232327), rgba(0x343439), backH),
               mixc(rgba(0x1b1b1f), rgba(0x2a2a2f), backH), 1.f, rgba(0xffffff, 0.06f));
    if (!drawIcon(r, 1, ICON_ARROW_LEFT,
                  Rect{backRect.cx() - 8.f, backRect.cy() - 8.f, 16.f, 16.f},
                  mixc(rgba(0xd7d3d0), rgba(0xffffff), backH))) {
        drawCentered(r, 1, backRect.cx(), backRect.cy() - 1.f, "<", 19.f,
                     mixc(rgba(0xd7d3d0), rgba(0xffffff), backH));
    }
    addRegion(RID_COLLECTION_BACK, expanded(backRect, 5.f), CUR_HAND);

    const float titleSize = width_ >= 1300 ? 44.f : 40.f;
    const float titleX = x + 42.f;
    drawPageTitle(r, 1, titleX, top, "Плейлисты", titleSize, contentW - 42.f);

    const auto& playlists = playlistsNow();
    const int tabCount =
        static_cast<int>(playlists.size()) + static_cast<int>(wavePresets_.size()) + 1;
    const std::string tab = "Вы собрали · " + std::to_string(tabCount);
    const float tabFont = 14.5f;
    const float tabH = 38.f;
    const float tabW = r.textWidth(tab, tabFont, true) + 30.f;
    const float tabY = top + titleSize * 1.28f + 14.f;
    const Rect tabRect{x, tabY, tabW, tabH};
    r.addShape(1, tabRect, tabH * 0.5f, rgba(0x202024), rgba(0x1c1c20), 1.f, rgba(0xffffff, 0.05f));
    r.addText(1, tabRect.cx(), tabRect.cy() - 0.53f * tabFont, tab, tabFont, rgba(0xf2efec), 1, 1.f,
              r.hasBoldUi());

    // Compact switch between the card grid and a list view.
    const float switchFont = 13.f;
    const float segW = std::max(r.textWidth("Плитки", switchFont, r.hasBoldUi()),
                                r.textWidth("Список", switchFont, r.hasBoldUi())) + 34.f;
    const Rect switchRect{x + contentW - segW * 2.f, tabY, segW * 2.f, tabH};
    r.addShape(1, switchRect, tabH * 0.5f, rgba(0x161619), rgba(0x111113), 1.f,
               rgba(0xffffff, 0.07f));
    auto drawViewSegment = [&](float segX, const char* label, int rid, bool active) {
        const float h = hoverAmt(rid);
        if (active) {
            r.addShape(1, Rect{segX + 3.f, switchRect.y + 3.f, segW - 6.f, switchRect.h - 6.f},
                       (switchRect.h - 6.f) * 0.5f,
                       mixc(rgba(0x303035), rgba(0x39393f), h),
                       mixc(rgba(0x26262b), rgba(0x303035), h), 1.f, rgba(0xffffff, 0.06f));
        }
        const Col tc = active ? rgba(0xf4f1ee) : mixc(rgba(0x989491), rgba(0xe4e0db), h);
        r.addText(1, segX + segW * 0.5f,
                  switchRect.y + switchRect.h * 0.5f - 0.53f * switchFont, label, switchFont, tc,
                  1, 1.f, r.hasBoldUi());
        addRegion(rid, Rect{segX, switchRect.y, segW, switchRect.h}, CUR_HAND);
    };
    drawViewSegment(switchRect.x, "Плитки", RID_COLLECTION_VIEW_GRID, !collectionListView_);
    drawViewSegment(switchRect.x + segW, "Список", RID_COLLECTION_VIEW_LIST, collectionListView_);

    auto drawListView = [&](float viewAlpha) {
        r.setGlobalAlpha(viewAlpha);
        const float rowH = 62.f;
        const float rowGap = 8.f;
        const float rowPitch = rowH + rowGap;
        const float listTop = tabRect.bottom() + 22.f;
        const float thumbSize = 44.f;
        const float rowTitleFont = 15.5f;
        const float rowTitleX = x + 12.f + thumbSize + 14.f;
        auto rowAt = [&](int index) {
            return Rect{x, listTop + static_cast<float>(index) * rowPitch, contentW, rowH};
        };
        auto drawRowBg = [&](const Rect& row, float h, float fade) {
            if (h <= 0.005f) return;
            const Col top =
                alpha(mixc(rgba(0x1d1d21), rgba(0x2a2a2f), h), 0.94f * fade * h);
            const Col bottom =
                alpha(mixc(rgba(0x17171a), rgba(0x232327), h), 0.94f * fade * h);
            r.addShape(1, row, 14.f, top, bottom, 1.f,
                       rgba(0xffffff, 0.055f * fade * h));
        };
        auto drawRowTitle = [&](float cy, const std::string& title, bool hovered, float fade) {
            const Col tc = mixc(rgba(0xe6e2de), rgba(0xffffff), hovered ? 1.f : 0.f);
            r.addText(1, rowTitleX, cy - 0.53f * rowTitleFont,
                      r.fitText(title, rowTitleFont, contentW - 118.f), rowTitleFont, tc, 0, fade);
        };
        auto drawRowArrow = [&](const Rect& row, float h, float fade) {
            const Col ac = mixc(rgba(0x85817e), rgba(0xffffff), h);
            const float arrowAlpha = (0.52f + 0.36f * h) * fade;
            const Rect ar{row.right() - 36.f, row.cy() - 8.f, 16.f, 16.f};
            if (!drawIcon(r, 1, ICON_ARROW_RIGHT, ar, ac, arrowAlpha)) {
                drawCentered(r, 1, ar.cx(), ar.cy(), ">", 15.f, alpha(ac, arrowAlpha));
            }
        };
        int cell = 0;
        {
            const Rect row = rowAt(cell);
            const float h = hoverAmt(RID_NEW_PLAYLIST);
            drawRowBg(row, h, 1.f);
            const Rect thumb{row.x + 12.f, row.cy() - thumbSize * 0.5f, thumbSize, thumbSize};
            const Col bg = mixc(rgba(0x232327), rgba(0x303035), h);
            const Col plus = mixc(rgba(0x8d8d92), rgba(0xd7d3d0), h);
            r.addShape(1, thumb, 11.f, bg, bg, 1.f, rgba(0xffffff, 0.07f + 0.03f * h));
            r.addBox(1, Rect{thumb.cx() - 8.f, thumb.cy() - 1.f, 16.f, 2.f}, plus, 1.f);
            r.addBox(1, Rect{thumb.cx() - 1.f, thumb.cy() - 8.f, 2.f, 16.f}, plus, 1.f);
            drawRowTitle(row.cy(), "Добавить", h > 0.02f, 1.f);
            drawRowArrow(row, h, 1.f);
            addRegion(RID_NEW_PLAYLIST, row, CUR_HAND);
            ++cell;
        }
        {
            const Rect row = rowAt(cell);
            const float h = hoverAmt(RID_OPEN_LIKED);
            drawRowBg(row, h, 1.f);
            const Rect thumb{row.x + 12.f, row.cy() - thumbSize * 0.5f, thumbSize, thumbSize};
            if (r.hasCoverImage(likedSlot())) {
                r.addImage(1, thumb, likedSlot(), 10.f, 1.f, 1.f);
            } else {
                r.artCover(1, thumb, ART_HEART, likedPalette(), now_, 10.f, 1.f, 1.f, 0.7f);
            }
            drawRowTitle(row.cy(), "Мне нравится", h > 0.02f, 1.f);
            drawRowArrow(row, h, 1.f);
            addRegion(RID_OPEN_LIKED, row, CUR_HAND);
            ++cell;
        }
        for (int i = 0; i < static_cast<int>(playlists.size()); ++i) {
            const Rect row = rowAt(cell);
            const int rid = RID_OPEN_PLAYLIST_BASE + i;
            const float removal = playlistRemovalProgress(playlistKey(playlists[i]));
            const float eased = removal * removal * (3.f - 2.f * removal);
            const float fade = 1.f - eased;
            const float h = removal > 0.f ? 0.f : hoverAmt(rid);
            if (accountLibraryLoaded_) ensurePlaylistCover(i);
            const bool coverReady =
                accountLibraryLoaded_
                    ? (i < static_cast<int>(playlistCoverLoaded_.size()) && playlistCoverLoaded_[i])
                    : r.hasCoverImage(kPlaylistCoverBase + i);
            const float shrink = 2.f * eased;
            const Rect shown{row.x + shrink, row.y + shrink * 0.5f, row.w - 2.f * shrink,
                             row.h - shrink};
            drawRowBg(shown, h, fade);
            const Rect thumb{row.x + 12.f, row.cy() - thumbSize * 0.5f, thumbSize, thumbSize};
            if (coverReady) {
                r.addImage(1, thumb, kPlaylistCoverBase + i, 10.f, 1.f, fade);
            } else {
                r.artCover(1, thumb, ART_BARS,
                           Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8),
                                   rgba(0x101024)},
                           now_, 10.f, 1.f, fade, static_cast<float>(i) * 0.5f);
            }
            drawRowTitle(row.cy(), playlists[i].title, h > 0.02f, fade);
            drawRowArrow(row, h, fade);
            if (removal <= 0.f) addRegion(rid, row, CUR_HAND);
            ++cell;
        }
        for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
            const Rect row = rowAt(cell);
            const int rid = RID_OPEN_WAVE_PRESET_BASE + i;
            const float removal = waveRemovalProgress(wavePresets_[i].id);
            const float eased = removal * removal * (3.f - 2.f * removal);
            const float fade = 1.f - eased;
            const float h = removal > 0.f ? 0.f : hoverAmt(rid);
            drawRowBg(row, h, fade);
            const float diameter = thumbSize * (1.f - 0.08f * eased);
            const float inset = (thumbSize - diameter) * 0.5f;
            drawWavePresetOrb(r, 1,
                              Rect{row.x + 12.f + inset, row.cy() - thumbSize * 0.5f + inset,
                                   diameter, diameter},
                              wavePresets_[i].color, fade);
            drawRowTitle(row.cy(), wavePresets_[i].title, h > 0.02f, fade);
            drawRowArrow(row, h, fade);
            if (removal <= 0.f) addRegion(rid, row, CUR_HAND);
            ++cell;
        }
        maxScroll_ = std::max(0.f, listTop + scrollY() + static_cast<float>(cell) * rowPitch -
                                       rowGap - static_cast<float>(height_) + 92.f);
        scrollTarget_ = clampf(scrollTarget_, 0.f, maxScroll_);
        if (scroll_ > maxScroll_ + 1.f) scroll_ = maxScroll_;
        r.setGlobalAlpha(1.f);
    };

    auto drawGridView = [&](float viewAlpha) {
        r.setGlobalAlpha(viewAlpha);
    const float gap = 24.f;
    int cols = static_cast<int>((contentW + gap) / 204.f);
    cols = std::max(3, std::min(7, cols));
    const float cardW = (contentW - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
    const float titleGap = 10.f;
    const float titleSizeCard = 15.5f;
    const float rowH = cardW + titleGap + titleSizeCard * 1.35f + 18.f;
    const float gridTop = tabRect.bottom() + 26.f;

    auto drawTileTitle = [&](float tx, float ty, const std::string& title, bool hovered,
                             float opacity = 1.f) {
        const Col col = hovered ? rgba(0xffffff) : rgba(0xe6e2de);
        r.addText(1, tx, ty, r.fitText(title, titleSizeCard, cardW), titleSizeCard, col, 0, opacity);
    };
    auto drawAddTile = [&](const Rect& cover) {
        const float h = std::max(hoverAmt(RID_NEW_PLAYLIST), 0.f);
        const Col bg = mixc(rgba(0x18181b), rgba(0x222225), h);
        r.addShape(1, cover, 12.f, bg, bg, 1.f, rgba(0xffffff, 0.07f + 0.04f * h));
        const Col plus = mixc(rgba(0x8d8d92), rgba(0xbdbdc2), h);
        r.addBox(1, Rect{cover.cx() - 12.f, cover.cy() - 1.f, 24.f, 2.f}, plus, 1.f);
        r.addBox(1, Rect{cover.cx() - 1.f, cover.cy() - 12.f, 2.f, 24.f}, plus, 1.f);
        addRegion(RID_NEW_PLAYLIST, cover, CUR_HAND);
    };

    int cell = 0;
    // First tile: create playlist (same as the Yandex Music collection page).
    {
        const int col = cell % cols;
        const int row = cell / cols;
        const float tx = x + static_cast<float>(col) * (cardW + gap);
        const float ty = gridTop + static_cast<float>(row) * rowH;
        const Rect cover{tx, ty, cardW, cardW};
        drawAddTile(cover);
        drawTileTitle(tx, cover.bottom() + titleGap, "Добавить",
                      hoverAmt(RID_NEW_PLAYLIST) > 0.f);
        ++cell;
    }
    // Collection of liked songs goes right after "Add".
    {
        const int col = cell % cols;
        const int row = cell / cols;
        const float tx = x + static_cast<float>(col) * (cardW + gap);
        const float ty = gridTop + static_cast<float>(row) * rowH;
        const Rect cover{tx, ty, cardW, cardW};
        const float h = hoverAmt(RID_OPEN_LIKED);
        if (r.hasCoverImage(likedSlot())) {
            r.addImage(1, cover, likedSlot(), 12.f, 1.f, 1.f);
        } else {
            r.artCover(1, cover, ART_HEART, likedPalette(), now_, 12.f, 1.f, 1.f, 0.7f);
        }
        if (h > 0.02f) r.addShape(1, cover, 12.f, rgba(0x000000, 0.08f * h), rgba(0x000000, 0.08f * h));
        drawTileTitle(tx, cover.bottom() + titleGap, "Мне нравится", h > 0.02f);
        addRegion(RID_OPEN_LIKED, cover, CUR_HAND);
        ++cell;
    }
    for (int i = 0; i < static_cast<int>(playlists.size()); ++i) {
        const int col = cell % cols;
        const int row = cell / cols;
        const float tx = x + static_cast<float>(col) * (cardW + gap);
        const float ty = gridTop + static_cast<float>(row) * rowH;
        const Rect cover{tx, ty, cardW, cardW};
        const int rid = RID_OPEN_PLAYLIST_BASE + i;
        const float removal = playlistRemovalProgress(playlistKey(playlists[i]));
        const float eased = removal * removal * (3.f - 2.f * removal);
        const float fade = 1.f - eased;
        const float h = removal > 0.f ? 0.f : hoverAmt(rid);
        if (accountLibraryLoaded_) ensurePlaylistCover(i);
        const bool coverReady =
            accountLibraryLoaded_
                ? (i < static_cast<int>(playlistCoverLoaded_.size()) && playlistCoverLoaded_[i])
                : r.hasCoverImage(kPlaylistCoverBase + i);
        const float shrink = cardW * 0.03f * eased;
        const Rect shownCover{tx + shrink, ty + shrink, cardW - 2.f * shrink, cardW - 2.f * shrink};
        if (coverReady) {
            r.addImage(1, shownCover, kPlaylistCoverBase + i, 12.f, 1.f, fade);
        } else {
            r.artCover(1, shownCover, ART_BARS,
                       Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8), rgba(0x101024)},
                       now_, 12.f, 1.f, fade, static_cast<float>(i) * 0.5f);
        }
        if (h > 0.02f) r.addShape(1, cover, 12.f, rgba(0x000000, 0.08f * h), rgba(0x000000, 0.08f * h));
        drawTileTitle(tx, cover.bottom() + titleGap, playlists[i].title, h > 0.02f, fade);
        if (removal <= 0.f) addRegion(rid, cover, CUR_HAND);
        ++cell;
    }
    for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
        const int col = cell % cols;
        const int row = cell / cols;
        const float tx = x + static_cast<float>(col) * (cardW + gap);
        const float ty = gridTop + static_cast<float>(row) * rowH;
        const int rid = RID_OPEN_WAVE_PRESET_BASE + i;
        const float removal = waveRemovalProgress(wavePresets_[i].id);
        const float eased = removal * removal * (3.f - 2.f * removal);
        const float fade = 1.f - eased;
        const float h = removal > 0.f ? 0.f : hoverAmt(rid);
        const float diameter = cardW * (1.f + 0.018f * h) * (1.f - 0.06f * eased);
        const float inset = (cardW - diameter) * 0.5f;
        drawWavePresetOrb(r, 1, Rect{tx + inset, ty + inset, diameter, diameter},
                          wavePresets_[i].color, fade);
        drawTileTitle(tx, ty + cardW + titleGap, wavePresets_[i].title, h > 0.02f, fade);
        if (removal <= 0.f) addRegion(rid, Rect{tx, ty, cardW, cardW}, CUR_HAND);
        ++cell;
    }
    const int rows = (cell + cols - 1) / cols;
    maxScroll_ = std::max(0.f, gridTop + scrollY() + static_cast<float>(rows) * rowH -
                                    static_cast<float>(height_) + 92.f);
    scrollTarget_ = clampf(scrollTarget_, 0.f, maxScroll_);
    if (scroll_ > maxScroll_ + 1.f) scroll_ = maxScroll_;
    r.setGlobalAlpha(1.f);
    };

    const bool transitioning =
        collectionViewAnim_ < 0.999f && collectionViewPrevList_ != collectionListView_;
    if (transitioning) {
        const float v = clampf(collectionViewAnim_, 0.f, 1.f);
        const float fade = v * v * (3.f - 2.f * v);
        const bool previousSuppressed = regionsSuppressed_;
        regionsSuppressed_ = true;
        if (collectionViewPrevList_) drawListView(1.f - fade);
        else drawGridView(1.f - fade);
        regionsSuppressed_ = previousSuppressed;
        if (collectionListView_) drawListView(fade);
        else drawGridView(fade);
    } else if (collectionListView_) {
        drawListView(1.f);
    } else {
        drawGridView(1.f);
    }
}

void App::drawLiked(Renderer& r) {
    const float sw = sidebarW();
    const float mainX = sw;
    const float mainW = static_cast<float>(width_) - mainX;
    r.addShape(0, Rect{mainX, 0.f, mainW, static_cast<float>(height_)}, 0.f, rgba(0x151318),
               rgba(0x08080a));
    const float pad = pagePad();
    const float x = mainX + pad;
    const float contentW = mainW - 2.f * pad;
    const float top = 66.f - scrollY();
    const float coverSize = clampf(std::min(contentW * 0.23f, static_cast<float>(height_) * 0.25f),
                                   132.f, 212.f);
    const Rect coverRect{x, top, coverSize, coverSize};
    r.addBox(1, Rect{coverRect.x - 1.f, coverRect.y + 13.f, coverRect.w + 2.f, coverRect.h},
             rgba(0x000000, 0.4f), 18.f);
    if (r.hasCoverImage(likedSlot())) {
        r.addImage(1, coverRect, likedSlot(), 12.f, 1.f, 1.f);
    } else {
        r.artCover(1, coverRect, ART_HEART, likedPalette(), now_, 12.f, 1.f, 1.f, 0.6f);
    }

    const float infoX = x + coverSize + 26.f;
    const float infoW = contentW - coverSize - 26.f;
    r.addText(1, infoX, top + 2.f, "Плейлист", 13.f, rgba(0x9d9997));
    const float titleSize = std::min(clampf(static_cast<float>(height_) * 0.058f, 36.f, 58.f),
                                     infoW < 380.f ? 40.f : 60.f);
    const float titleY = top + 20.f;
    drawPageTitle(r, 1, infoX, titleY, "Мне нравится", titleSize, infoW);
    const float titleBlock = titleSize * 1.28f;
    if (!accountName_.empty()) {
        r.addText(1, infoX, titleY + titleBlock + 3.f, accountName_, 13.5f, rgba(0xa7a3a0));
    }

    const float actionsY = std::max(top + coverSize - 46.f, titleY + titleBlock + 32.f);
    const float lfs = 14.5f;
    const float listenW = 38.f + 24.f + r.textWidth("Слушать", lfs);
    const float listenH = 44.f;
    const Rect listenRect{infoX, actionsY, listenW, listenH};
    const bool likedQueue = queueContext_ == 2;
    const bool playingThis = likedQueue && playing_;
    const float lh = hoverAmt(RID_LISTEN);
    Col lbase1 = rgba(0xffef2b);
    Col lbase2 = rgba(0xf4d600);
    if (pressedId_ == RID_LISTEN) {
        lbase1 = brighten(lbase1, 0.92f);
        lbase2 = brighten(lbase2, 0.92f);
    }
    r.addShape(1, listenRect, listenH * 0.5f, mixc(lbase1, rgba(0xffff6a), lh),
               mixc(lbase2, rgba(0xffe73e), lh));
    const Col ink = rgba(0x0b0b0c);
    if (playingThis && audioState_ == AUDIO_LOADING) {
        static const char spin[] = {'|', '/', '-', '\\'};
        char s[2] = {spin[static_cast<int>(now_ * 11.0) & 3], 0};
        drawCentered(r, 1, listenRect.x + 26.f, listenRect.cy(), s, 19.f, ink);
    } else {
        if (!drawIcon(r, 1, playingThis ? ICON_PAUSE_PLAIN : ICON_PLAY_PLAIN,
                      Rect{listenRect.x + 18.f, listenRect.cy() - 8.f, 16.f, 16.f}, ink)) {
            drawCentered(r, 1, listenRect.x + 26.f, listenRect.cy(), playingThis ? "||" : ">",
                         playingThis ? 16.f : 20.f, ink);
        }
    }
    r.addText(1, listenRect.x + 48.f, listenRect.cy() - 0.53f * lfs, playingThis ? "Пауза" : "Слушать",
              lfs, ink);
    addRegion(RID_LISTEN, listenRect, CUR_HAND);

    const float btnD = 42.f;
    float bx = listenRect.right() + 10.f;
    const Rect shufRect{bx, actionsY + 1.f, btnD, btnD};
    bx += btnD + 9.f;
    const Rect moreRect{bx, actionsY + 1.f, btnD, btnD};
    bx += btnD + 9.f;
    const Rect dlRect{bx, actionsY + 1.f, btnD, btnD};
    likedMoreRect_ = moreRect;

    drawRoundButton(r, 1, shufRect, RID_LIKED_SHUFFLE, shuffle_, pressedId_ == RID_LIKED_SHUFFLE);
    {
        const Col sc = shuffle_ ? rgba(0xffe500)
                                : mixHover(rgba(0xe5e1dc), rgba(0xffffff), RID_LIKED_SHUFFLE);
        if (!drawIcon(r, 1, ICON_SHUFFLE,
                      Rect{shufRect.cx() - 9.f, shufRect.cy() - 9.f, 18.f, 18.f}, sc)) {
            drawCentered(r, 1, shufRect.cx(), shufRect.cy(), shuffle_ ? "~>" : "~/>", 13.5f, sc);
        }
    }
    addRegion(RID_LIKED_SHUFFLE, shufRect, CUR_HAND);

    drawRoundButton(r, 1, moreRect, RID_LIKED_MORE, likedMenuOpen_, pressedId_ == RID_LIKED_MORE);
    {
        const Col mc = mixHover(rgba(0xe8e4df), rgba(0xffffff), RID_LIKED_MORE);
        if (!drawIcon(r, 1, ICON_MORE,
                      Rect{moreRect.cx() - 10.f, moreRect.cy() - 10.f, 20.f, 20.f}, mc)) {
            drawCentered(r, 1, moreRect.cx(), moreRect.cy(), "···", 19.f, mc);
        }
    }
    addRegion(RID_LIKED_MORE, moreRect, CUR_HAND);

    drawRoundButton(r, 1, dlRect, RID_LIKED_DOWNLOAD, false, pressedId_ == RID_LIKED_DOWNLOAD);
    const Col dic = mixHover(rgba(0xe8e4df), rgba(0xffffff), RID_LIKED_DOWNLOAD);
    if (!drawIcon(r, 1, ICON_DOWNLOAD,
                  Rect{dlRect.cx() - 9.f, dlRect.cy() - 9.f, 18.f, 18.f}, dic)) {
        drawCentered(r, 1, dlRect.cx(), dlRect.cy() - 2.f, "v", 15.f, dic);
        r.addBox(1, Rect{dlRect.cx() - 6.f, dlRect.cy() + 8.f, 12.f, 1.6f}, dic, 0.8f);
    }
    addRegion(RID_LIKED_DOWNLOAD, dlRect, CUR_HAND);

    const float searchY = top + coverSize + 22.f;
    const Rect searchRect{x, searchY, contentW, 46.f};
    const float sh = hoverAmt(RID_SEARCH);
    const Col sBorder = searchFocused_ ? rgba(0xffe500, 0.95f)
                                       : mixc(rgba(0xffffff, 0.16f), rgba(0xffffff, 0.30f), sh);
    r.addShape(1, searchRect, 23.f, rgba(0x17171a), rgba(0x111113), searchFocused_ ? 1.6f : 1.1f,
               sBorder);
    drawSearchIcon(r, 1, searchRect.x + 24.f, searchRect.cy(),
                   searchFocused_ ? rgba(0xffe500) : rgba(0xb4b1ad));
    const float qx = searchRect.x + 48.f;
    const float qfs = 14.f;
    const float qy = searchRect.cy() - 0.53f * qfs;
    const float qmax = searchRect.w - 78.f;
    if (query_.empty()) {
        r.addText(1, qx, qy, "Поиск трека", qfs, rgba(0x8d8b89));
    } else {
        const std::string fit = r.fitText(query_, qfs, std::max(40.f, qmax - 10.f));
        r.addText(1, qx, qy, fit, qfs, rgba(0xf2eef0));
        if (searchFocused_ && std::fmod(now_, 1.1) < 0.55) {
            const float cw = r.textWidth(fit, qfs);
            r.addText(1, qx + cw + 2.f, qy - 1.f, "|", qfs, rgba(0xffe500));
        }
    }
    if (query_.empty() && searchFocused_ && std::fmod(now_, 1.1) < 0.55) {
        r.addText(1, qx, qy - 1.f, "|", qfs, rgba(0xffe500));
    }
    addRegion(RID_SEARCH, searchRect, CUR_IBEAM);

    const auto filters = likedFilterNamesNow();
    float fy = searchY + 46.f + 16.f;
    float fx = x;
    const float fh = 38.f;
    const float fgap = 8.f;
    for (int i = 0; i < static_cast<int>(filters.size()); ++i) {
        const float w = r.textWidth(filters[i], 13.f) + 28.f;
        if (fx + w > x + contentW + 0.5f && fx > x) {
            fx = x;
            fy += fh + fgap;
        }
        const Rect chip{fx, fy, w, fh};
        const bool act = filter_ == i;
        const int cid = RID_FILTER_BASE + i;
        const float ch = hoverAmt(cid);
        const Col bg = act ? rgba(0x121214) : mixHover(rgba(0x242427), rgba(0x303034), cid);
        const Col bo = act ? rgba(0xffe500) : rgba(0x000000, 0.f);
        r.addShape(1, chip, fh * 0.5f, bg, bg, act ? 1.9f : 0.f, bo);
        drawCentered(r, 1, chip.cx(), chip.cy(), filters[i], 13.f,
                     act ? rgba(0xffffff) : mixc(rgba(0xf0edf0), rgba(0xffffff), ch));
        addRegion(cid, chip, CUR_HAND);
        fx += w + fgap;
    }
    const float rowsTop = fy + fh + 22.f;
    const float contentRowsTop = rowsTop + scrollY();
    lastListTop_ = contentRowsTop;
    const auto ids = visibleLikedIds();
    if (ids.empty()) {
        const float ey = rowsTop + 36.f;
        drawCentered(r, 1, x + contentW * 0.5f, ey + 36.f, "Ничего не нашлось", 20.f,
                     rgba(0xf4f0eb));
        drawCentered(r, 1, x + contentW * 0.5f, ey + 64.f,
                     "Измените запрос или сбросьте фильтр", 12.5f, rgba(0x8d8a88));
        const float bw = 206.f;
        const Rect reset{x + contentW * 0.5f - bw * 0.5f, ey + 86.f, bw, 42.f};
        r.addShape(1, reset, 21.f, mixHover(rgba(0x242427), rgba(0x343438), RID_RESET_LIKED),
                   mixHover(rgba(0x1c1c1f), rgba(0x2a2a2e), RID_RESET_LIKED), 1.f,
                   rgba(0xffffff, 0.12f));
        drawCentered(r, 1, reset.cx(), reset.cy(), "Сбросить фильтры", 13.f, rgba(0xf1edf0));
        addRegion(RID_RESET_LIKED, reset, CUR_HAND);
        maxScroll_ = std::max(0.f, ey + scrollY() + 86.f + 42.f + 50.f -
                                       static_cast<float>(height_) + 106.f);
    } else {
        const float rowH = 58.f;
        for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
            const float ry = rowsTop + static_cast<float>(i) * rowH;
            if (ry + rowH < -4.f) continue;
            if (ry > static_cast<float>(height_) + 4.f) break;
            drawTrackRow(r, 1, ids[i], Rect{x, ry, contentW, 56.f}, false);
        }
        maxScroll_ = std::max(0.f, contentRowsTop + static_cast<float>(ids.size()) * rowH + 36.f -
                                       static_cast<float>(height_) + 106.f);
    }
    scrollTarget_ = clampf(scrollTarget_, 0.f, maxScroll_);
    if (scroll_ > maxScroll_ + 1.f) scroll_ = maxScroll_;

    // Sticky back to the collection, matching the playlist page.
    {
        const float bh = hoverAmt(RID_LIKED_BACK);
        const Rect backRect{x, 29.f, 30.f, 30.f};
        r.addShape(2, backRect, 15.f, mixc(rgba(0x232327), rgba(0x343439), bh),
                   mixc(rgba(0x1b1b1f), rgba(0x2a2a2f), bh), 1.f, rgba(0xffffff, 0.06f));
        if (!drawIcon(r, 2, ICON_ARROW_LEFT,
                      Rect{backRect.cx() - 8.f, backRect.cy() - 8.f, 16.f, 16.f},
                      mixc(rgba(0xd7d3d0), rgba(0xffffff), bh))) {
            drawCentered(r, 2, backRect.cx(), backRect.cy() - 1.f, "<", 19.f,
                         mixc(rgba(0xd7d3d0), rgba(0xffffff), bh));
        }
        if (scroll_ < 6.f) {
            r.addText(2, backRect.right() + 11.f, 37.f, "Коллекция", 13.f,
                      mixc(rgba(0x9d9a98), rgba(0xffffff), bh));
        }
        addRegion(RID_LIKED_BACK, Rect{backRect.x, backRect.y - 3.f,
                                       backRect.w + 12.f + r.textWidth("Коллекция", 13.f),
                                       backRect.h + 6.f},
                  CUR_HAND);
    }
}

void App::drawPlaylist(Renderer& r) {
    const auto& playlists = playlistsNow();
    if (selectedPlaylist_ < 0 || selectedPlaylist_ >= static_cast<int>(playlists.size())) return;
    const Playlist& pl = playlists[selectedPlaylist_];
    const float sw = sidebarW();
    const float mainX = sw;
    const float mainW = static_cast<float>(width_) - mainX;
    r.addShape(0, Rect{mainX, 0.f, mainW, static_cast<float>(height_)}, 0.f, rgba(0x141316),
               rgba(0x08080a));
    const float pad = pagePad();
    const float x = mainX + pad;
    const float contentW = mainW - 2.f * pad;
    const float top = 28.f - scrollY();

    const float coverTop = top + 44.f;
    const float coverSize = clampf(std::min(contentW * 0.23f, static_cast<float>(height_) * 0.21f),
                                   124.f, 192.f);
    const Rect coverRect{x, coverTop, coverSize, coverSize};
    r.addBox(1, Rect{coverRect.x - 1.f, coverRect.y + 13.f, coverRect.w + 2.f, coverRect.h},
             rgba(0x000000, 0.4f), 18.f);
    if (accountLibraryLoaded_) ensurePlaylistCover(selectedPlaylist_);
    const bool coverReady =
        accountLibraryLoaded_
            ? (selectedPlaylist_ < static_cast<int>(playlistCoverLoaded_.size()) &&
               playlistCoverLoaded_[selectedPlaylist_])
            : r.hasCoverImage(kPlaylistCoverBase + selectedPlaylist_);
    if (coverReady) {
        r.addImage(1, coverRect, kPlaylistCoverBase + selectedPlaylist_, 12.f, 1.f, 1.f);
    } else {
        r.artCover(1, coverRect, ART_BARS,
                   Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8), rgba(0x101024)}, now_,
                   12.f, 1.f, 1.f, static_cast<float>(selectedPlaylist_) * 0.5f);
    }
    const float infoX = x + coverSize + 26.f;
    const float infoW = contentW - coverSize - 26.f;
    r.addText(1, infoX, coverTop + 2.f, "Плейлист", 13.f, rgba(0x9d9997));
    const float titleSize = std::min(clampf(static_cast<float>(height_) * 0.058f, 36.f, 56.f),
                                     infoW < 360.f ? 36.f : 60.f);
    const float titleY = coverTop + 22.f;
    drawPageTitle(r, 1, infoX, titleY, pl.title, titleSize, infoW);
    const float titleBlock = titleSize * 1.28f;
    const int shownCount = pl.tracks.empty() && pl.trackCount > 0
                               ? pl.trackCount
                               : static_cast<int>(pl.tracks.size());
    r.addText(1, infoX, titleY + titleBlock + 3.f, countLabel(shownCount), 13.5f,
              rgba(0xa7a3a0));

    const float actionsY = std::max(coverTop + coverSize - 48.f, titleY + titleBlock + 34.f);
    const bool sameQueue = queueContext_ == 3 && queue_ == pl.tracks;
    const bool playingThis = sameQueue && playing_;
    const float lfs = 14.5f;
    const std::string listenLabel = playingThis ? "Пауза" : "Слушать";
    const float listenW = 38.f + 24.f + r.textWidth("Слушать", lfs);
    const float listenH = 44.f;
    const Rect listenRect{infoX, actionsY, listenW, listenH};
    const float lh = hoverAmt(RID_PLAYLIST_LISTEN);
    r.addShape(1, listenRect, listenH * 0.5f,
               mixc(rgba(0xffef2b), rgba(0xffff6a), lh),
               mixc(rgba(0xf4d600), rgba(0xffe73e), lh));
    const Col ink = rgba(0x0b0b0c);
    if (playingThis && audioState_ == AUDIO_LOADING) {
        static const char spin[] = {'|', '/', '-', '\\'};
        char s[2] = {spin[static_cast<int>(now_ * 11.0) & 3], 0};
        drawCentered(r, 1, listenRect.x + 26.f, listenRect.cy(), s, 19.f, ink);
    } else if (!drawIcon(r, 1, playingThis ? ICON_PAUSE_PLAIN : ICON_PLAY_PLAIN,
                         Rect{listenRect.x + 18.f, listenRect.cy() - 8.f, 16.f, 16.f}, ink)) {
        drawCentered(r, 1, listenRect.x + 26.f, listenRect.cy(), playingThis ? "||" : ">", 18.f,
                     ink);
    }
    r.addText(1, listenRect.x + 48.f, listenRect.cy() - 0.53f * lfs, listenLabel, lfs, ink);
    addRegion(RID_PLAYLIST_LISTEN, listenRect, CUR_HAND);

    const Rect shufRect{listenRect.right() + 10.f, actionsY + 1.f, 42.f, 42.f};
    drawRoundButton(r, 1, shufRect, RID_PLAYLIST_SHUFFLE, shuffle_, pressedId_ == RID_PLAYLIST_SHUFFLE);
    {
        const Col sc = shuffle_ ? rgba(0xffe500)
                                : mixHover(rgba(0xe5e1dc), rgba(0xffffff), RID_PLAYLIST_SHUFFLE);
        if (!drawIcon(r, 1, ICON_SHUFFLE,
                      Rect{shufRect.cx() - 9.f, shufRect.cy() - 9.f, 18.f, 18.f}, sc)) {
            drawCentered(r, 1, shufRect.cx(), shufRect.cy(), shuffle_ ? "~>" : "~/>", 13.5f, sc);
        }
    }
    addRegion(RID_PLAYLIST_SHUFFLE, shufRect, CUR_HAND);

    if (accountLibraryLoaded_ && selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
        accountPlaylists_[selectedPlaylist_].kind > 0) {
        const Rect menuRect{shufRect.right() + 10.f, actionsY + 1.f, 42.f, 42.f};
        drawRoundButton(r, 1, menuRect, RID_PLAYLIST_MENU, playlistMenuPage_ >= 0,
                        pressedId_ == RID_PLAYLIST_MENU);
        const Col mc = mixHover(rgba(0xe5e1dc), rgba(0xffffff), RID_PLAYLIST_MENU);
        if (!drawIcon(r, 1, ICON_MORE,
                      Rect{menuRect.cx() - 9.f, menuRect.cy() - 9.f, 18.f, 18.f}, mc)) {
            drawCentered(r, 1, menuRect.cx(), menuRect.cy(), "...", 14.f, mc);
        }
        addRegion(RID_PLAYLIST_MENU, menuRect, CUR_HAND);
    }

    const float rowsTop = coverTop + coverSize + 26.f;
    const float contentRowsTop = rowsTop + scrollY();
    lastListTop_ = contentRowsTop;
    const float rowH = 58.f;
    const int n = static_cast<int>(pl.tracks.size());
    if (n == 0) {
        const bool loading =
            playlistLoading_ && playlistLoadingIndex_ == selectedPlaylist_;
        drawCentered(r, 1, x + contentW * 0.5f, rowsTop + 44.f,
                     loading ? "Загружаю плейлист…" : "Нет доступных треков", 15.f,
                     rgba(0x8d8a88));
    } else {
        const bool reorderable =
            accountLibraryLoaded_ && selectedPlaylist_ >= 0 &&
            selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
            accountPlaylists_[selectedPlaylist_].kind > 0 &&
            !accountPlaylists_[selectedPlaylist_].liked && !playlistReorderBusy_ &&
            !(playlistLoading_ && playlistLoadingIndex_ == selectedPlaylist_);
        const bool dragAnimated = trackDragActive_ && trackDragPlaylist_ == selectedPlaylist_ &&
                                  static_cast<int>(trackDragRowKeys_.size()) == n;
        const float ease = 1.f - std::exp(-static_cast<float>(dt_) * 13.f);
        for (int i = 0; i < n; ++i) {
            const float targetY = rowsTop + static_cast<float>(i) * rowH;
            float ry = targetY;
            if (dragAnimated) {
                const int key = trackDragRowKeys_[i];
                auto it = trackDragRowY_.find(key);
                if (it == trackDragRowY_.end()) {
                    trackDragRowY_[key] = targetY;
                } else {
                    it->second += (targetY - it->second) * ease;
                    ry = it->second;
                }
            }
            if (ry + rowH < -4.f) continue;
            if (ry > static_cast<float>(height_) + 4.f) {
                if (!dragAnimated) break;
                continue;
            }
            const bool dragging = dragAnimated && i == trackDragCurrent_;
            drawTrackRow(r, 1, pl.tracks[i], Rect{x, ry, contentW, 56.f}, false,
                         reorderable ? i : -1, dragging);
        }
    }
    maxScroll_ = std::max(0.f, contentRowsTop + static_cast<float>(n) * rowH + 36.f -
                                   static_cast<float>(height_) + 106.f);
    scrollTarget_ = clampf(scrollTarget_, 0.f, maxScroll_);
    if (scroll_ > maxScroll_ + 1.f) scroll_ = maxScroll_;

    // Minimal sticky back button: stays reachable after the header scrolls away.
    {
        const float bh = hoverAmt(RID_PLAYLIST_BACK);
        const Rect backRect{x, 29.f, 30.f, 30.f};
        r.addShape(2, backRect, 15.f, mixc(rgba(0x232327), rgba(0x343439), bh),
                   mixc(rgba(0x1b1b1f), rgba(0x2a2a2f), bh), 1.f, rgba(0xffffff, 0.06f));
        if (!drawIcon(r, 2, ICON_ARROW_LEFT,
                      Rect{backRect.cx() - 8.f, backRect.cy() - 8.f, 16.f, 16.f},
                      mixc(rgba(0xd7d3d0), rgba(0xffffff), bh))) {
            drawCentered(r, 2, backRect.cx(), backRect.cy() - 1.f, "<", 19.f,
                         mixc(rgba(0xd7d3d0), rgba(0xffffff), bh));
        }
        const bool showLabel = scroll_ < 6.f;
        if (showLabel) {
            r.addText(2, backRect.right() + 11.f, 37.f, "Коллекция", 13.f,
                      mixc(rgba(0x9d9a98), rgba(0xffffff), bh));
        }
        addRegion(RID_PLAYLIST_BACK,
                  Rect{backRect.x, backRect.y - 3.f,
                       backRect.w + 12.f + (showLabel ? r.textWidth("Коллекция", 13.f) : 0.f),
                       backRect.h + 6.f},
                  CUR_HAND);
    }
}

void App::drawMiniPlayer(Renderer& r) {
    const float sw = sidebarW();
    const float h = 74.f;
    const float y = static_cast<float>(height_) - h;
    const float bw = static_cast<float>(width_) - sw;
    const Rect bar{sw, y, bw, h};
    r.addShape(3, Rect{bar.x, bar.y, bar.w, bar.h + 18.f}, 0.f, rgba(0x121214, 0.975f),
               rgba(0x0d0d10, 0.985f));
    r.addBox(3, Rect{bar.x, bar.y, bar.w, 1.2f}, rgba(0xffffff, 0.08f));
    addRegion(0, bar, CUR_ARROW);

    const float x0 = bar.x + 20.f;
    const Rect cov{x0, bar.y + 14.f, 46.f, 46.f};
    miniCoverRect_ = cov;
    ensureCover(current_);
    const float coverAlpha = 1.f - expandedAnim_;
    if (r.hasCoverImage(current_)) r.addImage(3, cov, current_, 9.f, 1.f, coverAlpha);
    else r.artCover(3, cov, track(current_).art, track(current_).pal, now_, 9.f, 1.f, coverAlpha, 0.5f);
    addRegion(RID_MINI_COVER, cov, CUR_HAND);
    const float textW = clampf((bar.w - 400.f) * 0.34f, 150.f, 280.f);
    const float tx = cov.right() + 12.f;
    r.addText(3, tx, bar.y + 15.f, r.fitText(fullTitle(track(current_)), 14.f, textW), 14.f,
              rgba(0xf2eef0));
    r.addText(3, tx, bar.y + 37.f, r.fitText(track(current_).artist, 11.2f, textW), 11.2f,
              rgba(0x8b8888));

    auto smallHover = [&](const Rect& rr, int id) {
        const float hh = hoverAmt(id);
        if (hh > 0.01f) r.addBox(3, expanded(rr, 2.f), rgba(0xffffff, 0.06f * hh), rr.w * 0.5f + 2.f);
        return hh;
    };
    const float cy = bar.cy();
    const Rect moreR{tx + textW + 6.f, cy - 17.f, 34.f, 34.f};
    const float hm = smallHover(moreR, RID_MINI_MORE);
    {
        const Col mc = mixc(rgba(0xc5c1bd), rgba(0xffffff), hm);
        if (!drawIcon(r, 3, ICON_MORE,
                      Rect{moreR.cx() - 9.f, cy - 9.f, 18.f, 18.f}, mc)) {
            drawCentered(r, 3, moreR.cx(), cy, "...", 14.f, mc);
        }
    }
    addRegion(RID_MINI_MORE, moreR, CUR_HAND);

    const float ctrlCX = tx + textW + 78.f;
    const Rect prevR{ctrlCX - 17.f, cy - 17.f, 34.f, 34.f};
    const Rect playR{ctrlCX + 52.f - 19.f, cy - 19.f, 38.f, 38.f};
    const Rect nextR{ctrlCX + 104.f - 17.f, cy - 17.f, 34.f, 34.f};
    drawRoundButton(r, 3, prevR, RID_MINI_PREV, false, pressedId_ == RID_MINI_PREV);
    const float hp = hoverAmt(RID_MINI_PREV);
    {
        const Col pc = mixc(rgba(0xc5c1bd), rgba(0xffffff), hp);
        if (!drawIcon(r, 3, ICON_PREV, Rect{prevR.cx() - 9.f, cy - 9.f, 18.f, 18.f}, pc)) {
            drawCentered(r, 3, prevR.cx(), cy, "|<", 15.f, pc);
        }
    }
    addRegion(RID_MINI_PREV, prevR, CUR_HAND);
    drawPlayButton(r, 3, playR, RID_MINI_PLAY, false, 1.08f);
    addRegion(RID_MINI_PLAY, playR, CUR_HAND);
    drawRoundButton(r, 3, nextR, RID_MINI_NEXT, false, pressedId_ == RID_MINI_NEXT);
    const float hn = hoverAmt(RID_MINI_NEXT);
    {
        const Col nc = mixc(rgba(0xc5c1bd), rgba(0xffffff), hn);
        if (!drawIcon(r, 3, ICON_NEXT, Rect{nextR.cx() - 9.f, cy - 9.f, 18.f, 18.f}, nc)) {
            drawCentered(r, 3, nextR.cx(), cy, ">|", 15.f, nc);
        }
    }
    addRegion(RID_MINI_NEXT, nextR, CUR_HAND);

    const float seekStart = nextR.right() + 22.f;
    const float seekEnd = std::max(seekStart + 100.f, bar.right() - 66.f);
    const Rect sk{seekStart, bar.y + 32.f, seekEnd - seekStart, 4.f};
    const double dur = currentDuration();
    const double prog = std::clamp(shownProgress(), 0.0, dur);
    const float ratio = dur > 0.0 ? static_cast<float>(prog / dur) : 0.f;
    r.addBox(3, sk, rgba(0xffffff, 0.15f), 2.f);
    if (ratio > 0.0002f) {
        r.addFill(3, sk, 2.f, ratio, rgba(0xd4d5d8, 0.86f), rgba(0xd4d5d8, 0.86f));
    }
    const float thumb = drag_ == DRAG_SEEK_MINI ? 5.5f : 4.f;
    const float thumbX = sk.x + thumb + (sk.w - 2.f * thumb) * ratio;
    r.addBox(3, Rect{thumbX - thumb, sk.y + 2.f - thumb, thumb * 2.f, thumb * 2.f},
             rgba(0xf0f0f2), thumb);
    miniSeekRect_ = Rect{sk.x - 4.f, bar.y + 22.f, sk.w + 8.f, 22.f};
    addRegion(RID_MINI_SEEK, miniSeekRect_, CUR_HAND);
    r.addText(3, sk.x, bar.y + 43.f, formatTime(static_cast<int>(std::floor(prog))), 9.5f,
              rgba(0x7e7b7e));
    r.addText(3, sk.right(), bar.y + 43.f, formatTime(static_cast<int>(std::lround(dur))), 9.5f,
              rgba(0x7e7b7e), 2);

    const Rect likeR{bar.right() - 46.f, cy - 17.f, 34.f, 34.f};
    const float hl = smallHover(likeR, RID_MINI_LIKE);
    (void)hl;
    {
        const Col lc = liked_[current_] ? rgba(0xff628f)
                                        : mixc(rgba(0xc5c1bd), rgba(0xffffff), hl);
        if (!drawIcon(r, 3, liked_[current_] ? ICON_LIKED : ICON_LIKE,
                      Rect{likeR.cx() - 8.5f, cy - 8.5f, 17.f, 17.f}, lc)) {
            drawLikeIcon(r, 3, likeR.cx(), cy, 6.9f, current_);
        }
    }
    addRegion(RID_MINI_LIKE, likeR, CUR_HAND);
}

void App::drawExpandedPlayer(Renderer& r) {
    const float t = clampf(expandedAnim_, 0.f, 1.f);
    const float anim = t * t * (3.f - 2.f * t);
    if (anim <= 0.003f) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const int layer = 5;
    const int controlLayer = 6;
    r.setGlobalAlpha(anim);
    addRegion(RID_EXPANDED_BLOCK, Rect{0.f, 0.f, W, H}, CUR_ARROW);

    ensureCover(current_);
    if (current_ != expandedCoverShownTrack_) {
        expandedCoverFadeFrom_ = expandedCoverShownTrack_;
        expandedCoverShownTrack_ = current_;
        expandedCoverSwapAt_ = now_;
    }
    const bool hasPrevious = expandedCoverFadeFrom_ >= 0 &&
                             expandedCoverFadeFrom_ < trackCount() &&
                             expandedCoverFadeFrom_ != current_;
    const float revealT =
        clampf(static_cast<float>((now_ - expandedCoverSwapAt_) / 0.38), 0.f, 1.f);
    const float reveal = 0.025f + 0.975f * revealT * revealT * (3.f - 2.f * revealT);
    const float fadeT =
        clampf(static_cast<float>((now_ - expandedCoverSwapAt_) / 0.28), 0.f, 1.f);
    const float fade = fadeT * fadeT * (3.f - 2.f * fadeT);
    const float accentT = hasPrevious ? (coverAnimationEnabled_ ? revealT : fadeT) : 1.f;
    const float accentEase = accentT * accentT * (3.f - 2.f * accentT);
    auto accentFor = [&](int index) {
        ensureCover(index);
        Col c = r.hasCoverImage(index) ? r.coverAverageColor(index) : Col{};
        if (c.r + c.g + c.b < 0.02f) c = wavePaletteFor(index).mid;
        return c;
    };
    Col accent = accentFor(current_);
    if (hasPrevious) accent = mixc(accentFor(expandedCoverFadeFrom_), accent, accentEase);
    const float mx = std::max({accent.r, accent.g, accent.b});
    const float mn = std::min({accent.r, accent.g, accent.b});
    const float delta = mx - mn;
    float hue = 0.f;
    if (delta > 0.0001f) {
        if (mx == accent.r) hue = 60.f * std::fmod((accent.g - accent.b) / delta, 6.f);
        else if (mx == accent.g) hue = 60.f * ((accent.b - accent.r) / delta + 2.f);
        else hue = 60.f * ((accent.r - accent.g) / delta + 4.f);
        if (hue < 0.f) hue += 360.f;
    }
    const float sat = mx > 0.0001f ? delta / mx : 0.f;
    const Col bgTop = hsvColor(hue, clampf(sat * 1.3f + 0.03f, 0.f, 0.58f),
                               clampf(0.22f + 0.10f * mx, 0.22f, 0.33f));
    const Col bgBottom = hsvColor(hue, clampf(sat * 1.15f + 0.02f, 0.f, 0.52f),
                                  clampf(0.10f + 0.06f * mx, 0.10f, 0.17f));
    r.addShape(layer, Rect{0.f, 0.f, W, H}, 0.f, bgTop, bgBottom);

    const float coverSize =
        clampf(std::min(W * 0.34f, H * 0.50f), 200.f, 440.f);
    const float coverX = (W - coverSize) * 0.5f;
    const float coverY = std::max(70.f, H * 0.19f);
    const Rect cover{coverX, coverY, coverSize, coverSize};
    expandedCoverRect_ = cover;
    Rect source = expandedFromRect_;
    if (source.w <= 1.f || source.h <= 1.f) source = cover;
    const Rect drawnCover{lerpf(source.x, cover.x, anim), lerpf(source.y, cover.y, anim),
                          lerpf(source.w, cover.w, anim), lerpf(source.h, cover.h, anim)};
    const float coverRadius = lerpf(9.f, 14.f, anim);
    if (coverAnimationEnabled_) {
        if (r.hasCoverImage(current_)) {
            r.addImage(layer, drawnCover, current_, coverRadius, reveal, 1.f);
        } else {
            r.artCover(layer, drawnCover, track(current_).art, track(current_).pal, now_,
                       coverRadius, reveal, 1.f, 0.8f);
        }
    } else {
        if (hasPrevious && fade < 0.999f) {
            const int previous = expandedCoverFadeFrom_;
            const Track& prev = track(previous);
            ensureCover(previous);
            if (r.hasCoverImage(previous)) {
                r.addImage(layer, drawnCover, previous, coverRadius, 1.f, 1.f - fade);
            } else {
                r.artCover(layer, drawnCover, prev.art, prev.pal, now_, coverRadius, 1.f,
                           1.f - fade, 0.8f);
            }
        }
        const float currentAlpha = hasPrevious ? fade : 1.f;
        if (r.hasCoverImage(current_)) {
            r.addImage(layer, drawnCover, current_, coverRadius, 1.f, currentAlpha);
        } else {
            r.artCover(layer, drawnCover, track(current_).art, track(current_).pal, now_,
                       coverRadius, 1.f, currentAlpha, 0.8f);
        }
    }

    const float titleY = cover.bottom() + 26.f;
    const float titleSize = 18.f;
    const std::string title = r.fitText(fullTitle(track(current_)), titleSize, W * 0.72f);
    drawCentered(r, layer, W * 0.5f, titleY + titleSize * 0.54f, title, titleSize,
                 rgba(0xf8f5f1), 1.f);
    const float artistSize = 13.2f;
    const std::string artist =
        r.fitText(track(current_).artist, artistSize, W * 0.72f);
    drawCentered(r, layer, W * 0.5f, titleY + 28.f, artist, artistSize, rgba(0xd3cfca), 0.76f);

    const double dur = currentDuration();
    const double prog = std::clamp(shownProgress(), 0.0, dur);
    const float ratio = dur > 0.0 ? static_cast<float>(prog / dur) : 0.f;
    const Rect sk{cover.x, cover.bottom() + 92.f, cover.w, 4.f};
    expandedSeekRect_ = Rect{sk.x, sk.y - 10.f, sk.w, sk.h + 20.f};
    r.addBox(layer, sk, rgba(0xffffff, 0.18f), 2.f);
    if (ratio > 0.0002f) {
        r.addFill(layer, sk, 2.f, ratio, rgba(0xffffff, 0.94f), rgba(0xffffff, 0.78f));
    }
    const float knobX = sk.x + sk.w * ratio;
    r.addBox(layer, Rect{knobX - 4.5f, sk.cy() - 4.5f, 9.f, 9.f}, rgba(0xffffff, 0.96f), 4.5f);
    if (expandedOpen_) {
        addRegion(RID_EXPANDED_SEEK, expandedSeekRect_, CUR_HAND);
    }
    const float timeY = sk.y + sk.h + 9.f;
    r.addText(layer, sk.x, timeY, formatTime(static_cast<int>(std::floor(prog))), 10.5f,
              rgba(0xbdb9b5, 0.78f));
    r.addText(layer, sk.right(), timeY, formatTime(static_cast<int>(std::lround(dur))), 10.5f,
              rgba(0xbdb9b5, 0.78f), 2);

    const Rect closeRect{W - 42.f - 46.f, clampf(H * 0.065f, 24.f, 58.f), 46.f, 46.f};
    drawRoundButton(r, layer, closeRect, RID_EXPANDED_CLOSE, false,
                    pressedId_ == RID_EXPANDED_CLOSE);
    {
        const float h = hoverAmt(RID_EXPANDED_CLOSE);
        const Col cc = mixc(rgba(0xe6e2dd), rgba(0xffffff), h);
        if (!drawIcon(r, layer, ICON_CHEVRON_DOWN,
                      Rect{closeRect.cx() - 10.f, closeRect.cy() - 10.f, 20.f, 20.f}, cc)) {
            drawCentered(r, layer, closeRect.cx(), closeRect.cy(), "v", 16.f, cc);
        }
    }
    if (expandedOpen_) addRegion(RID_EXPANDED_CLOSE, closeRect, CUR_HAND);

    const float controls = easeOutCubic(clampf(expandedControlsAnim_, 0.f, 1.f));
    if (expandedOpen_ && controls > 0.02f) {
        r.addShape(controlLayer, cover, 14.f, rgba(0x000000, 0.34f * controls),
                   rgba(0x000000, 0.50f * controls));
        auto glass = [&](const Rect& rr, int rid) {
            const float h = hoverAmt(rid);
            Col top = mixc(rgba(0x1d1d21), rgba(0x3b3b42), h);
            Col bot = mixc(rgba(0x0d0d10), rgba(0x25252a), h);
            top.a = controls;
            bot.a = controls;
            if (pressedId_ == rid) {
                top = brighten(top, 0.85f);
                bot = brighten(bot, 0.85f);
            }
            r.addShape(controlLayer, rr, rr.w * 0.5f, top, bot, 1.f,
                       rgba(0xffffff, (0.10f + 0.12f * h) * controls));
            addRegion(rid, rr, CUR_HAND);
        };

        const float ui = 46.f;
        const float playD = 64.f;
        const float rowCY = cover.cy();
        const float gap = 14.f;
        const Rect moreR{cover.x + 22.f, cover.bottom() - 22.f - ui, ui, ui};
        const Rect likeR{cover.right() - 22.f - ui, cover.bottom() - 22.f - ui, ui, ui};
        const Rect playR{cover.cx() - playD * 0.5f, rowCY - playD * 0.5f, playD, playD};
        const Rect prevR{playR.x - gap - ui, rowCY - ui * 0.5f, ui, ui};
        const Rect nextR{playR.right() + gap, rowCY - ui * 0.5f, ui, ui};
        const Rect repeatR{nextR.right() + gap, rowCY - ui * 0.5f, ui, ui};

        glass(moreR, RID_EXPANDED_MORE);
        {
            const float h = hoverAmt(RID_EXPANDED_MORE);
            const Col ic = mixc(rgba(0xe7e3de), rgba(0xffffff), h);
            if (!drawIcon(r, controlLayer, ICON_MORE,
                          Rect{moreR.cx() - 10.f, moreR.cy() - 10.f, 20.f, 20.f}, ic, controls)) {
                drawCentered(r, controlLayer, moreR.cx(), moreR.cy(), "...", 15.f, ic, controls);
            }
        }
        glass(likeR, RID_EXPANDED_LIKE);
        {
            const float h = hoverAmt(RID_EXPANDED_LIKE);
            const bool liked = liked_[current_] != 0;
            const Col ic =
                mixc(liked ? rgba(0xff628f) : rgba(0xe7e3de), rgba(0xffffff), h);
            if (!drawIcon(r, controlLayer, liked ? ICON_LIKED : ICON_LIKE,
                          Rect{likeR.cx() - 10.f, likeR.cy() - 10.f, 20.f, 20.f}, ic, controls)) {
                drawHeart(r, controlLayer, likeR.cx(), likeR.cy(), 8.5f, liked, ic, controls);
            }
        }

        glass(prevR, RID_EXPANDED_PREV);
        {
            const float h = hoverAmt(RID_EXPANDED_PREV);
            const Col ic = mixc(rgba(0xe7e3de), rgba(0xffffff), h);
            if (!drawIcon(r, controlLayer, ICON_PREV,
                          Rect{prevR.cx() - 10.f, prevR.cy() - 10.f, 20.f, 20.f}, ic, controls)) {
                drawCentered(r, controlLayer, prevR.cx(), prevR.cy(), "|<", 15.f, ic, controls);
            }
        }
        glass(nextR, RID_EXPANDED_NEXT);
        {
            const float h = hoverAmt(RID_EXPANDED_NEXT);
            const Col ic = mixc(rgba(0xe7e3de), rgba(0xffffff), h);
            if (!drawIcon(r, controlLayer, ICON_NEXT,
                          Rect{nextR.cx() - 10.f, nextR.cy() - 10.f, 20.f, 20.f}, ic, controls)) {
                drawCentered(r, controlLayer, nextR.cx(), nextR.cy(), ">|", 15.f, ic, controls);
            }
        }
        glass(repeatR, RID_EXPANDED_REPEAT);
        {
            const float h = hoverAmt(RID_EXPANDED_REPEAT);
            const Col base = repeatTrack_ ? rgba(0xffe500) : rgba(0xe7e3de);
            const Col ic = mixc(base, rgba(0xffffff), h * 0.6f);
            if (!drawIcon(r, controlLayer, ICON_REPEAT,
                          Rect{repeatR.cx() - 10.f, repeatR.cy() - 10.f, 20.f, 20.f}, ic, controls)) {
                drawCentered(r, controlLayer, repeatR.cx(), repeatR.cy(), "R", 14.5f, ic, controls);
            }
        }
        {
            const float h = hoverAmt(RID_EXPANDED_PLAY);
            const Col top = alpha(mixc(rgba(0xffef2b), rgba(0xffff6a), h), controls);
            const Col bot = alpha(mixc(rgba(0xf4d600), rgba(0xffe73e), h), controls);
            r.addShape(controlLayer, playR, playR.w * 0.5f, top, bot);
            addRegion(RID_EXPANDED_PLAY, playR, CUR_HAND);
            const Col ink = rgba(0x0b0b0c);
            if (playing_ && audioState_ == AUDIO_LOADING) {
                static const char spin[] = {'|', '/', '-', '\\'};
                char s[2] = {spin[static_cast<int>(now_ * 11.0) & 3], 0};
                drawCentered(r, controlLayer, playR.cx(), playR.cy(), s, 24.f, ink, controls);
            } else if (!drawIcon(r, controlLayer, playing_ ? ICON_PAUSE_PLAIN : ICON_PLAY_PLAIN,
                                 Rect{playR.cx() - 13.f, playR.cy() - 13.f, 26.f, 26.f}, ink, controls)) {
                drawCentered(r, controlLayer, playR.cx(), playR.cy(), playing_ ? "||" : ">", 24.f,
                             ink, controls);
            }
        }
    }
    r.setGlobalAlpha(1.f);
}

bool App::updateButtonVisible() const {
    if (updatePhase_ != UPDATE_AVAILABLE && updatePhase_ != UPDATE_DOWNLOADING &&
        updatePhase_ != UPDATE_INSTALLING) {
        return false;
    }
    if (introActive_ || authOverlay_ || settingsOpen_ || settingsAnim_ > 0.004f ||
        addDialogMode_ != 0 || trackMenuIndex_ >= 0 || newPlaylistOpen_ ||
        playlistMenuPage_ >= 0 || waveRenameOpen_ || contextMenuKind_ != 0 || volumeOpen_ ||
        likedMenuOpen_ || expandedOpen_ || expandedAnim_ > 0.004f) {
        return false;
    }
    return true;
}

void App::drawUpdateButton(Renderer& r) {
    if (!updateButtonVisible()) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float bh = 42.f;
    const float bw = std::min(142.f, std::max(92.f, W - sidebarW() - 36.f));
    const float bottom = screen_ == SCR_WAVE ? H - 24.f : H - 74.f - 16.f;
    const Rect rect{W - 24.f - bw, bottom - bh, bw, bh};
    const bool busy = updatePhase_ != UPDATE_AVAILABLE;
    const float hover = busy ? 0.f : hoverAmt(RID_UPDATE_BUTTON);
    const float press = pressedId_ == RID_UPDATE_BUTTON ? 0.86f : 1.f;
    r.addShape(2, Rect{rect.x + 1.f, rect.y + 5.f, rect.w, rect.h}, bh * 0.5f,
               rgba(0x000000, 0.34f), rgba(0x000000, 0.34f));
    Col top = busy ? rgba(0x2a2a2f) : brighten(mixc(rgba(0xffef2b), rgba(0xffff72), hover), press);
    Col bottomCol =
        busy ? rgba(0x1e1e22) : brighten(mixc(rgba(0xf4d600), rgba(0xffe73e), hover), press);
    r.addShape(2, rect, bh * 0.5f, top, bottomCol, 1.f,
               busy ? rgba(0xffffff, 0.12f) : rgba(0xffffff, 0.32f));
    const std::string label = updatePhase_ == UPDATE_AVAILABLE
                                  ? "Обновить"
                                  : updatePhase_ == UPDATE_DOWNLOADING ? "Загрузка…"
                                                                        : "Перезапуск…";
    const Col ink = busy ? rgba(0xf1eef0) : rgba(0x0b0b0c);
    drawCentered(r, 2, rect.cx(), rect.cy(), r.fitText(label, 13.8f, rect.w - 24.f), 13.8f, ink);
    addRegion(RID_UPDATE_BUTTON, rect, busy ? CUR_ARROW : CUR_HAND);
}

void App::drawVolumePopover(Renderer& r) {
    if (screen_ != SCR_WAVE || volumeAnim_ <= 0.004f) return;
    const float anim = easeOutCubic(clampf(volumeAnim_, 0.f, 1.f));
    if (volumeOpen_) {
        addRegion(RID_VOL_DISMISS,
                  Rect{0.f, 0.f, static_cast<float>(width_), static_cast<float>(height_)}, CUR_ARROW);
    }
    const float popW = 44.f;
    const float popH = 164.f;
    const float px = clampf(volumeButtonRect_.cx() - popW * 0.5f, sidebarW() + 12.f,
                            static_cast<float>(width_) - popW - 12.f);
    const bool below = volumeButtonRect_.y - 12.f - popH < 12.f;
    float py = below ? volumeButtonRect_.bottom() + 12.f : volumeButtonRect_.y - 12.f - popH;
    py += (below ? -1.f : 1.f) * (1.f - anim) * 8.f;
    const Rect pop{px, py, popW, popH};
    r.addBox(4, Rect{pop.x + 2.f, pop.y + 5.f, pop.w, pop.h}, rgba(0x000000, 0.35f * anim), 22.f);
    r.addShape(4, pop, popW * 0.5f, rgba(0x1e1e22, 0.98f * anim), rgba(0x121214, 0.98f * anim),
               1.3f, rgba(0xffffff, 0.30f * anim));
    if (volumeOpen_) addRegion(0, pop, CUR_ARROW);
    const Rect track{pop.x + pop.w * 0.5f - 2.f, pop.y + 18.f, 4.f, pop.h - 36.f};
    r.addBox(4, track, rgba(0xffffff, 0.20f * anim), 2.f);
    const float fillH = track.h * clampf(volume_, 0.f, 1.f);
    if (fillH > 1.f) {
        r.addBox(4, Rect{track.x, track.y + track.h - fillH, track.w, fillH},
                 rgba(0xf4f2ef, 0.96f * anim), 2.f);
        const float knob = 9.f;
        r.addBox(4, Rect{track.x + track.w * 0.5f - knob * 0.5f,
                         track.y + track.h - fillH - knob * 0.5f, knob, knob},
                 rgba(0xf4f2ef, 0.98f * anim), knob * 0.5f);
    }
    volumeSliderRect_ = track;
    if (volumeOpen_) {
        addRegion(RID_VOL_SLIDER, Rect{pop.x + 4.f, pop.y + 6.f, pop.w - 8.f, pop.h - 12.f},
                  CUR_HAND);
    }
}

void App::drawLikedMenu(Renderer& r) {
    if (!likedMenuOpen_ || screen_ != SCR_LIKED) return;
    addRegion(RID_MENU_DISMISS, Rect{0.f, 0.f, static_cast<float>(width_), static_cast<float>(height_)},
              CUR_ARROW);
    const float mw = 252.f;
    const float itemH = 42.f;
    const float pad = 6.f;
    const float mh = itemH * 3.f + pad * 2.f;
    const float mx = clampf(likedMoreRect_.cx() - mw * 0.5f, sidebarW() + 12.f,
                            static_cast<float>(width_) - mw - 12.f);
    float my = likedMoreRect_.bottom() + 8.f;
    if (my + mh > static_cast<float>(height_) - 82.f) my = likedMoreRect_.y - mh - 8.f;
    if (my < 8.f) my = 8.f;
    const Rect menu{mx, my, mw, mh};
    r.addBox(4, Rect{menu.x + 2.f, menu.y + 5.f, menu.w, menu.h}, rgba(0x000000, 0.36f), 14.f);
    r.addShape(4, menu, 14.f, rgba(0x232326), rgba(0x1a1a1d), 1.f, rgba(0xffffff, 0.10f));
    addRegion(0, menu, CUR_ARROW);
    const char* labels[3] = {"Слушать с начала", "Перемешать плейлист", "Скачать список"};
    const int ids[3] = {RID_MENU_RESTART, RID_MENU_SHUFFLE, RID_MENU_DOWNLOAD};
    for (int i = 0; i < 3; ++i) {
        const Rect ir{menu.x + pad, menu.y + pad + static_cast<float>(i) * itemH, menu.w - pad * 2.f,
                      itemH};
        const float h = hoverAmt(ids[i]);
        if (h > 0.01f) r.addBox(4, ir, rgba(0xffffff, 0.08f * h), 9.f);
        r.addText(4, ir.x + 12.f, ir.cy() - 0.53f * 13.2f, labels[i], 13.2f, rgba(0xf0edf0));
        addRegion(ids[i], ir, CUR_HAND);
    }
}

void App::drawSettings(Renderer& r) {
    if (settingsMode_ == 1) {
        drawGeneralSettings(r);
        return;
    }
    const float a = settingsAnim_;
    if (a <= 0.004f) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float ease = easeOutCubic(a);
    const float pw = std::min(430.f, W - 40.f);
    const float panelX = W - pw * ease;

    // Register the backdrop first; panel background is registered after it and blocks the click.
    addRegion(RID_SETTINGS_BACKDROP, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    r.addBox(6, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.68f * ease));
    r.addShape(6, Rect{panelX, -4.f, pw + 4.f, H + 8.f}, 0.f, rgba(0x18181b), rgba(0x111113));
    r.addBox(6, Rect{panelX, 0.f, 1.3f, H}, rgba(0xffffff, 0.10f));
    addRegion(0, Rect{panelX, 0.f, pw, H}, CUR_ARROW);

    const float titleSize = 22.5f;
    const float hx = panelX + 24.f;
    const float hy = 24.f;
    const float buttonsSpace = 86.f;
    r.addText(6, hx, hy, r.fitText("Настроить волну", titleSize, pw - 48.f - buttonsSpace),
              titleSize, rgba(0xf5f1ec));
    const float btnY = hy + 12.f;
    const float closeX = panelX + pw - 24.f - 34.f;
    const Rect closeR{closeX, btnY, 34.f, 34.f};
    const Rect refR{closeX - 8.f - 34.f, btnY, 34.f, 34.f};
    drawRoundButton(r, 6, refR, RID_SETTINGS_REFRESH, false, pressedId_ == RID_SETTINGS_REFRESH);
    std::string spin = "(o)";
    if (now_ - refreshAt_ < 0.64) {
        static const char s[] = {'-', '/', 'o', '\\'};
        spin = std::string("(") + s[static_cast<int>(now_ * 16.0) & 3] + ")";
    }
    {
        const Col rc = mixHover(rgba(0xd8d4cf), rgba(0xffffff), RID_SETTINGS_REFRESH);
        if (now_ - refreshAt_ >= 0.64 &&
            drawIcon(r, 6, ICON_RESET,
                     Rect{refR.cx() - 10.f, refR.cy() - 10.f, 20.f, 20.f}, rc)) {
            // official reset icon
        } else {
            drawCentered(r, 6, refR.cx(), refR.cy(), spin, 13.5f, rc);
        }
    }
    addRegion(RID_SETTINGS_REFRESH, refR, CUR_HAND);
    drawRoundButton(r, 6, closeR, RID_SETTINGS_CLOSE, false, pressedId_ == RID_SETTINGS_CLOSE);
    {
        const Col cc = mixHover(rgba(0xe4e0db), rgba(0xffffff), RID_SETTINGS_CLOSE);
        if (!drawIcon(r, 6, ICON_CLOSE,
                      Rect{closeR.cx() - 8.f, closeR.cy() - 8.f, 16.f, 16.f}, cc)) {
            drawCentered(r, 6, closeR.cx(), closeR.cy(), "x", 16.5f, cc);
        }
    }
    addRegion(RID_SETTINGS_CLOSE, closeR, CUR_HAND);

    const auto& groups = waveGroups();
    const float bx = panelX + 24.f;
    const float bw = pw - 48.f;
    int active[4] = {prefs_.act, prefs_.chr, prefs_.mood, prefs_.lang};
    float y = 84.f;

    for (int g = 0; g < 4 && g < static_cast<int>(groups.size()); ++g) {
        r.addText(6, bx, y, groups[g].title, 12.2f, rgba(0x9a9795));
        y += 24.f;
        const auto& opts = groups[g].options;
        if (g == 0 || g == 3) {
            const float chipH = 38.f;
            float cx = bx;
            for (int oi = 0; oi < static_cast<int>(opts.size()); ++oi) {
                const float w = r.textWidth(opts[oi], 13.f) + 26.f;
                if (cx + w > bx + bw + 0.5f && cx > bx) {
                    cx = bx;
                    y += chipH + 8.f;
                }
                const Rect chip{cx, y, w, chipH};
                const int rid = RID_PREF_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                const float press = pressedId_ == rid ? 1.f : 0.f;
                Col bg = isActive ? mixc(rgba(0x2e2b1f), rgba(0x3a3520), hov)
                                  : mixc(rgba(0x262629), rgba(0x35353a), hov);
                if (press > 0.f) bg = brighten(bg, 0.86f);
                r.addShape(6, chip, chipH * 0.5f, bg, bg, isActive ? 1.7f : 0.f, rgba(0xffe500));
                drawCentered(r, 6, chip.cx(), chip.cy(), opts[oi], 13.f,
                             isActive ? rgba(0xfff09a) : rgba(0xf1eef0));
                addRegion(rid, chip, CUR_HAND);
                cx += w + 8.f;
            }
            y += chipH + 16.f;
        } else if (g == 1) {
            const float tileH = 88.f;
            const float tgap = 8.f;
            const float tileW = (bw - tgap * 2.f) / 3.f;
            const float ty = y;
            for (int oi = 0; oi < static_cast<int>(opts.size()) && oi < 3; ++oi) {
                const Rect tile{bx + static_cast<float>(oi) * (tileW + tgap), ty, tileW, tileH};
                const int rid = RID_PREF_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                Col bg = isActive ? mixc(rgba(0x2c291f), rgba(0x39341f), hov)
                                  : mixc(rgba(0x242427), rgba(0x303034), hov);
                r.addShape(6, tile, 15.f, bg, bg, isActive ? 1.8f : 0.f, rgba(0xffe500));
                if (oi == 0 &&
                    drawIcon(r, 6, ICON_LIKED,
                             Rect{tile.cx() - 16.f, ty + 15.f, 32.f, 32.f}, rgba(0xff5f6c))) {
                } else if (oi == 1 &&
                           drawIcon(r, 6, ICON_NAV_VIBE,
                                    Rect{tile.cx() - 16.f, ty + 15.f, 32.f, 32.f},
                                    rgba(0xffd84a))) {
                } else if (oi == 2 &&
                           drawIcon(r, 6, ICON_LIGHTNING,
                                    Rect{tile.cx() - 15.f, ty + 16.f, 30.f, 30.f},
                                    rgba(0x66e37e))) {
                } else if (oi == 0) {
                    drawMultiline(r, 6, tile.cx(), ty + 31.f,
                                  {" .##.##.", " #..#..#", " #.....#", " .#...#.", " ..#.#..",
                                   " ...#..."},
                                  7.4f, 6.8f, rgba(0xff5f6c), isActive ? 1.f : 0.94f);
                } else if (oi == 1) {
                    drawMultiline(r, 6, tile.cx(), ty + 31.f,
                                  {"  \\ | /", " -- * --", "  / | \\"}, 10.5f, 9.2f,
                                  rgba(0xffd84a), isActive ? 1.f : 0.94f);
                } else {
                    drawMultiline(r, 6, tile.cx(), ty + 31.f,
                                  {"  /|", " / |", "/  |", "\\  |", " \\ |", "  \\|"}, 7.6f, 6.9f,
                                  rgba(0x66e37e), isActive ? 1.f : 0.94f);
                }
                drawCentered(r, 6, tile.cx(), ty + 68.f, opts[oi], 12.5f,
                             isActive ? rgba(0xfff09a) : rgba(0xf0edf0));
                addRegion(rid, tile, CUR_HAND);
            }
            y = ty + tileH + 16.f;
        } else {
            const float orb = 46.f;
            const float cellW = bw / 4.f;
            const float orbY = y + 8.f;
            for (int oi = 0; oi < static_cast<int>(opts.size()) && oi < 4; ++oi) {
                const float ccx = bx + cellW * (static_cast<float>(oi) + 0.5f);
                const int rid = RID_PREF_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                const float ro = orb * 0.5f + 4.5f;
                if (isActive || hov > 0.02f) {
                    r.addBox(6, Rect{ccx - ro, orbY + orb * 0.5f - ro, ro * 2.f, ro * 2.f},
                             isActive ? rgba(0xffe500) : rgba(0xffffff, 0.22f * hov), ro);
                    r.addBox(6, Rect{ccx - ro + 2.3f, orbY + orb * 0.5f - ro + 2.3f, (ro - 2.3f) * 2.f,
                                     (ro - 2.3f) * 2.f},
                             rgba(0x18181b), ro - 2.3f);
                }
                drawMoodOrb(r, 6, Rect{ccx - orb * 0.5f, orbY, orb, orb}, oi, 1.f);
                drawCentered(r, 6, ccx, orbY + orb + 14.f, opts[oi], 12.f,
                             isActive ? rgba(0xfff09a) : rgba(0xf0edf0));
                addRegion(rid, Rect{bx + cellW * static_cast<float>(oi), orbY - 4.f, cellW, orb + 36.f},
                          CUR_HAND);
            }
            y = orbY + orb + 34.f;
        }
    }
}

void App::drawToast(Renderer& r) {
    if (toast_.empty() || now_ > toastUntil_ + 0.05) return;
    const float tin = clampf(static_cast<float>((now_ - toastAt_) / 0.15), 0.f, 1.f);
    const float tout = clampf(static_cast<float>((toastUntil_ - now_) / 0.3), 0.f, 1.f);
    const float a = std::min(tin, tout);
    const float fs = 12.2f;
    const std::string text = r.fitText(toast_, fs, static_cast<float>(width_) - 100.f);
    const float tw = r.textWidth(text, fs) + 34.f;
    const float sw = sidebarW();
    const float cy = 38.f;
    const Rect t{sw + (static_cast<float>(width_) - sw - tw) * 0.5f, cy - 18.f, tw, 36.f};
    r.addBox(9, Rect{t.x + 2.f, t.y + 4.f, t.w, t.h}, rgba(0x000000, 0.35f * a), 14.f);
    r.addShape(9, t, 13.f, rgba(0x252529, 0.97f * a), rgba(0x1c1c20, 0.97f * a), 1.f,
               rgba(0xffffff, 0.12f * a));
    drawCentered(r, 9, t.cx(), t.cy(), text, fs, rgba(0xf2eff0, a));
}

void App::drawGeneralSettings(Renderer& r) {
    const float a = settingsAnim_;
    if (a <= 0.004f) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float ease = easeOutCubic(a);
    const float pw = std::min(430.f, W - 40.f);
    const float panelX = W - pw * ease;
    addRegion(RID_SETTINGS_BACKDROP, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    r.addBox(6, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.68f * ease));
    r.addShape(6, Rect{panelX, -4.f, pw + 4.f, H + 8.f}, 0.f, rgba(0x18181b), rgba(0x111113));
    r.addBox(6, Rect{panelX, 0.f, 1.3f, H}, rgba(0xffffff, 0.10f));
    addRegion(0, Rect{panelX, 0.f, pw, H}, CUR_ARROW);

    const float bx = panelX + 24.f;
    const float bw = pw - 48.f;
    r.addText(6, bx, 24.f, "Настройки", 22.5f, rgba(0xf5f1ec));
    const float closeX = panelX + pw - 24.f - 34.f;
    const Rect closeR{closeX, 24.f + 12.f, 34.f, 34.f};
    drawRoundButton(r, 6, closeR, RID_SETTINGS_CLOSE, false, pressedId_ == RID_SETTINGS_CLOSE);
    {
        const Col cc = mixHover(rgba(0xe4e0db), rgba(0xffffff), RID_SETTINGS_CLOSE);
        if (!drawIcon(r, 6, ICON_CLOSE, Rect{closeR.cx() - 8.f, closeR.cy() - 8.f, 16.f, 16.f}, cc)) {
            drawCentered(r, 6, closeR.cx(), closeR.cy(), "x", 16.5f, cc);
        }
    }
    addRegion(RID_SETTINGS_CLOSE, closeR, CUR_HAND);

        float y = 92.f;
        r.addText(6, bx, y, "ВНЕШНИЙ ВИД", 11.5f, rgba(0x8f8b88));
        y += 24.f;
        {
            const Rect row{bx, y, bw, 64.f};
            const float h = hoverAmt(RID_SETTINGS_BRIGHTNESS);
            r.addShape(6, row, 12.f, mixc(rgba(0x222226), rgba(0x303035), h),
                       mixc(rgba(0x1c1c20), rgba(0x28282c), h), 1.f, rgba(0xffffff, 0.07f));
            r.addText(6, bx + 16.f, y + 13.f, "Яркость", 14.f, rgba(0xf1edf0));
            const std::string value = std::to_string(appBrightness_) + "%";
            const float valueW = r.textWidth(value, 13.f);
            r.addText(6, row.right() - 16.f - valueW, y + 14.f, value, 13.f, rgba(0xf1edf0));
            const Rect track{bx + 16.f, y + 42.f, bw - 32.f, 6.f};
            r.addBox(6, track, rgba(0xffffff, 0.16f), 3.f);
            const float frac = clampf(static_cast<float>(appBrightness_) / 100.f, 0.f, 1.f);
            const float fillW = track.w * frac;
            if (fillW > 0.5f) {
                r.addBox(6, Rect{track.x, track.y, fillW, track.h}, rgba(0xffe500), 3.f);
            }
            const float knob = 12.f;
            const float kx = clampf(track.x + fillW, track.x, track.right()) - knob * 0.5f;
            r.addBox(6, Rect{kx, track.y + track.h * 0.5f - knob * 0.5f, knob, knob},
                     rgba(0xf4f2ef), knob * 0.5f);
            settingsBrightnessRect_ = track;
            addRegion(RID_SETTINGS_BRIGHTNESS,
                      Rect{track.x - 8.f, y + 29.f, track.w + 16.f, 30.f}, CUR_HAND);
            y += 72.f;
        }
        auto toggleRow = [&](const std::string& label, bool value, int rid) {
        const Rect row{bx, y, bw, 48.f};
        const float h = hoverAmt(rid);
        r.addShape(6, row, 12.f, mixc(rgba(0x222226), rgba(0x303035), h),
                   mixc(rgba(0x1c1c20), rgba(0x28282c), h), 1.f, rgba(0xffffff, 0.07f));
        r.addText(6, bx + 16.f, y + 14.f, label, 14.f, rgba(0xf1edf0));
        const Col sc = value ? rgba(0xffe500) : rgba(0x85817f);
        const float sw = r.textWidth(value ? "Вкл" : "Выкл", 13.f);
        r.addText(6, row.right() - 16.f - sw, y + 15.f, value ? "Вкл" : "Выкл", 13.f, sc);
        addRegion(rid, row, CUR_HAND);
        y += 56.f;
    };
    toggleRow("Анимация появления", !disableIntroAnimation_, RID_SETTINGS_INTRO);
    toggleRow("Анимация появления обложки", coverAnimationEnabled_, RID_SETTINGS_COVER_ANIM);
    toggleRow("Вибрация волны", waveVibrationEnabled_, RID_SETTINGS_VIBRATION);

    y += 10.f;
    r.addText(6, bx, y, "ЦВЕТ ВОЛНЫ", 11.5f, rgba(0x8f8b88));
    y += 24.f;
    auto hueSwatch = [](float h) {
        float hh0 = std::fmod(h, 360.f);
        if (hh0 < 0.f) hh0 += 360.f;
        const float hh = hh0 / 60.f;
        const float c = 0.60f;
        const float x = c * (1.f - std::fabs(std::fmod(hh, 2.f) - 1.f));
        float rr = 0.f, gg = 0.f, bb = 0.f;
        if (hh < 1.f) rr = c, gg = x;
        else if (hh < 2.f) rr = x, gg = c;
        else if (hh < 3.f) gg = c, bb = x;
        else if (hh < 4.f) gg = x, bb = c;
        else if (hh < 5.f) rr = x, bb = c;
        else rr = c, bb = x;
        const float m = 0.58f - 0.5f * c;
        return Col{rr + m, gg + m, bb + m, 1.f};
    };
    static const float swatchHues[8] = {52.f, 18.f, 330.f, 292.f, 258.f, 220.f, 188.f, 148.f};
    static const char* swatchNames[8] = {"Жёлтый", "Оранжевый", "Розовый", "Фиолетовый",
                                         "Синий", "Голубой", "Бирюзовый", "Зелёный"};
    {
        const Rect autoR{bx, y, 50.f, 30.f};
        const bool active = waveFixedHue_ < 0.f;
        r.addShape(6, autoR, 15.f, active ? rgba(0x2e2b1f) : rgba(0x232327),
                   active ? rgba(0x2e2b1f) : rgba(0x1b1b1f), active ? 1.7f : 0.f, rgba(0xffe500));
        drawCentered(r, 6, autoR.cx(), autoR.cy(), "Авто", 12.f,
                     active ? rgba(0xfff09a) : rgba(0xe6e2de));
        addRegion(RID_SETTINGS_SWATCH_BASE, expanded(autoR, 4.f), CUR_HAND);
        for (int i = 0; i < 8; ++i) {
            const Rect sw{bx + 60.f + static_cast<float>(i) * 38.f, y + 2.f, 26.f, 26.f};
            const bool on = waveFixedHue_ >= 0.f && std::fabs(waveFixedHue_ - swatchHues[i]) < 1.f;
            const Col c = hueSwatch(swatchHues[i]);
            r.addShape(6, sw, 13.f, c, c, on ? 2.4f : 0.f, rgba(0xffffff));
            if (on) r.addOutline(6, expanded(sw, 4.f), 17.f, rgba(0xffe500), 1.4f);
            addRegion(RID_SETTINGS_SWATCH_BASE + 1 + i, expanded(sw, 5.f), CUR_HAND);
        }
    }
    y += 40.f;
    {
        std::string colorLabel = "Авто — по hue трека и аккаунта";
        if (waveFixedHue_ >= 0.f) {
            colorLabel = "Фиксированный цвет";
            for (int i = 0; i < 8; ++i) {
                if (std::fabs(waveFixedHue_ - swatchHues[i]) < 1.f) colorLabel = swatchNames[i];
            }
        }
        r.addText(6, bx, y, colorLabel, 12.f, rgba(0x9d9997));
    }
    y += 42.f;
    r.addText(6, bx, y, "АККАУНТ", 11.5f, rgba(0x8f8b88));
    y += 24.f;
    if (!accountName_.empty()) {
        r.addText(6, bx, y, r.fitText(accountName_, 12.5f, bw), 12.5f, rgba(0xaaa5a1));
        y += 24.f;
    }
    auto wideButton = [&](const std::string& label, int rid, bool primary) {
        const Rect b{bx, y, bw, 42.f};
        const float h = hoverAmt(rid);
        if (primary) {
            r.addShape(6, b, 21.f, mixc(rgba(0xffef2b), rgba(0xffff6a), h),
                       mixc(rgba(0xf4d600), rgba(0xffe73e), h));
            drawCentered(r, 6, b.cx(), b.cy(), label, 13.5f, rgba(0x0b0b0c));
        } else {
            r.addShape(6, b, 21.f, mixc(rgba(0x242427), rgba(0x343438), h),
                       mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h), 1.f, rgba(0xffffff, 0.10f));
            drawCentered(r, 6, b.cx(), b.cy(), label, 13.5f, rgba(0xf1edf0));
        }
        addRegion(rid, b, CUR_HAND);
        y += 50.f;
    };
    wideButton("Настроить волну", RID_SETTINGS_WAVE_OPTS, false);
    wideButton("Сменить токен", RID_SETTINGS_CHANGE_TOKEN, true);
    wideButton("Обновить библиотеку", RID_SETTINGS_REFRESH_LIBRARY, false);
    r.addText(6, bx, y + 4.f, "Новые лайки и плейлисты подтягиваются из аккаунта.", 11.5f,
              rgba(0x7f7b79));

    y += 30.f;
    r.addText(6, bx, y, "ОБНОВЛЕНИЯ", 11.5f, rgba(0x8f8b88));
    y += 20.f;
    if (updatePhase_ == UPDATE_AVAILABLE) {
        r.addText(6, bx, y, r.fitText("Доступно обновление " + updateTag_, 12.f, bw), 12.f,
                  rgba(0xffe500));
        y += 20.f;
    } else if (updatePhase_ == UPDATE_IDLE && !updateStatus_.empty()) {
        r.addText(6, bx, y, r.fitText(updateStatus_, 12.f, bw), 12.f, rgba(0x9d9997));
        y += 20.f;
    }
    {
        const Rect updateRect{bx, y, bw, 40.f};
        const bool available = updatePhase_ == UPDATE_AVAILABLE;
        const bool checking = updatePhase_ == UPDATE_CHECKING;
        const bool busy = updatePhase_ == UPDATE_DOWNLOADING ||
                          updatePhase_ == UPDATE_INSTALLING;
        const int rid = available ? RID_UPDATE_BUTTON : RID_SETTINGS_CHECK_UPDATES;
        const float h = (available || (!checking && !busy)) ? hoverAmt(rid) : 0.f;
        std::string label = "Проверить обновления";
        if (available) label = "Обновить";
        else if (checking) label = "Проверяю обновления…";
        else if (updatePhase_ == UPDATE_DOWNLOADING) label = "Загрузка обновления…";
        else if (updatePhase_ == UPDATE_INSTALLING) label = "Перезапуск…";
        if (available) {
            r.addShape(6, updateRect, 20.f, mixc(rgba(0xffef2b), rgba(0xffff6a), h),
                       mixc(rgba(0xf4d600), rgba(0xffe73e), h));
            drawCentered(r, 6, updateRect.cx(), updateRect.cy(), label, 13.5f, rgba(0x0b0b0c));
            addRegion(RID_UPDATE_BUTTON, updateRect, CUR_HAND);
        } else if (checking || busy) {
            r.addShape(6, updateRect, 20.f, rgba(0x232327), rgba(0x1c1c1f), 1.f,
                       rgba(0xffffff, 0.08f));
            drawCentered(r, 6, updateRect.cx(), updateRect.cy(), label, 13.5f, rgba(0x9d9997));
        } else {
            r.addShape(6, updateRect, 20.f, mixc(rgba(0x242427), rgba(0x343438), h),
                       mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h), 1.f, rgba(0xffffff, 0.10f));
            drawCentered(r, 6, updateRect.cx(), updateRect.cy(), label, 13.5f, rgba(0xf1edf0));
            addRegion(RID_SETTINGS_CHECK_UPDATES, updateRect, CUR_HAND);
        }
    }
    r.addText(6, bx, H - 32.f, "Версия " + appVersion_, 11.5f, rgba(0x7f7b79));
}

void App::drawAuth(Renderer& r) {
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    addRegion(RID_AUTH_BLOCK, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    const float ease = easeOutCubic(clampf(authAnim_, 0.f, 1.f));
    if (ease <= 0.003f) return;
    r.setGlobalAlpha(ease);
    r.addBox(8, Rect{0.f, 0.f, W, H}, rgba(0x050506, 0.84f));
    const float pw = std::min(640.f, W - 40.f);
    const float ph = std::min(520.f, H - 40.f);
    const float x = (W - pw) * 0.5f;
    const float y = (H - ph) * 0.5f + (1.f - ease) * 16.f;
    const bool previousSuppressed = regionsSuppressed_;
    if (authClosing_) regionsSuppressed_ = true;
    r.addShape(8, Rect{x + 2.f, y + 8.f, pw, ph}, 24.f, rgba(0x000000, 0.42f),
               rgba(0x000000, 0.42f));
    r.addShape(8, Rect{x, y, pw, ph}, 24.f, rgba(0x1b1b1e), rgba(0x111114), 1.2f,
               rgba(0xffffff, 0.10f));
    drawPageTitle(r, 8, x + 38.f, y + 30.f, "Вход в Яндекс Музыку", 27.f, pw - 76.f);
    const float tx = x + 38.f;
    const float tw = pw - 76.f;
    r.addText(8, tx, y + 88.f,
              r.fitText("Войдите по коду в браузере или вставьте OAuth-токен.", 14.f, tw),
              14.f, rgba(0xe9e5e0));
    r.addText(8, tx, y + 112.f,
              r.fitText("Токен хранится только на этом ПК в зашифрованном Windows DPAPI виде.", 12.5f,
                        tw),
              12.5f, rgba(0x9d9997));
    r.addText(8, tx, y + 136.f,
              r.fitText("Можно импортировать вход уже установленной Яндекс Музыки.", 12.5f, tw),
              12.5f, rgba(0x9d9997));
    if (authDeviceActive_) {
        r.addText(8, tx, y + 166.f,
                  r.fitText("Введите код на открывшейся странице Яндекс ID:", 12.5f, tw), 12.5f,
                  rgba(0x9d9997));
        const float copyW = 132.f;
        const float copyH = 36.f;
        const Rect copyRect{tx + tw - copyW, y + 184.f, copyW, copyH};
        drawPageTitle(r, 8, tx, y + 184.f, authUserCode_, 26.f,
                      std::max(80.f, tw - copyW - 12.f));
        const float ch = hoverAmt(RID_AUTH_COPY_CODE);
        const bool copied = now_ - authCopiedAt_ < 1.6;
        r.addShape(8, copyRect, copyH * 0.5f, mixc(rgba(0x27272b), rgba(0x36363b), ch),
                   mixc(rgba(0x1f1f23), rgba(0x2c2c31), ch), 1.f,
                   copied ? rgba(0xffe500, 0.85f) : rgba(0xffffff, 0.10f));
        drawCentered(r, 8, copyRect.cx(), copyRect.cy(), copied ? "Скопировано" : "Скопировать",
                     12.5f, copied ? rgba(0xffe500) : rgba(0xf1edf0));
        addRegion(RID_AUTH_COPY_CODE, copyRect, CUR_HAND);
        r.addText(8, tx, y + 220.f, r.fitText(authVerifyUrl_, 11.5f, tw), 11.5f,
                  rgba(0x9d9997));
    } else if (authBusy_) {
        r.addText(8, tx, y + 174.f, "Проверяю…", 13.f, rgba(0xffe500));
    } else if (!authError_.empty()) {
        r.addText(8, tx, y + 174.f, r.fitText(authError_, 13.f, tw), 13.f, rgba(0xff8b7e));
    }
    float by = y + 252.f;
    const float bh = 46.f;
    {
        const Rect b{tx, by, tw, bh};
        const float h = hoverAmt(RID_AUTH_CODE);
        r.addShape(8, b, bh * 0.5f, mixc(rgba(0xffef2b), rgba(0xffff6a), h),
                   mixc(rgba(0xf4d600), rgba(0xffe73e), h));
        drawCentered(r, 8, b.cx(), b.cy(),
                     authDeviceActive_ ? "Получить новый код" : "Войти по коду", 15.f,
                     rgba(0x0b0b0c));
        addRegion(RID_AUTH_CODE, b, CUR_HAND);
        by += bh + 8.f;
    }
    {
        const Rect b{tx, by, tw, bh};
        const float h = hoverAmt(RID_AUTH_PASTE);
        r.addShape(8, b, bh * 0.5f, mixc(rgba(0x27272b), rgba(0x36363b), h),
                   mixc(rgba(0x1f1f23), rgba(0x2c2c31), h), 1.f, rgba(0xffffff, 0.09f));
        drawCentered(r, 8, b.cx(), b.cy(), "Вставить токен из буфера", 14.5f, rgba(0xf1edf0));
        addRegion(RID_AUTH_PASTE, b, CUR_HAND);
        by += bh + 8.f;
    }
    if (hasInstalledSession_) {
        const Rect b{tx, by, tw, bh};
        const float h = hoverAmt(RID_AUTH_IMPORT);
        r.addShape(8, b, bh * 0.5f, mixc(rgba(0x27272b), rgba(0x36363b), h),
                   mixc(rgba(0x1f1f23), rgba(0x2c2c31), h), 1.f, rgba(0xffffff, 0.09f));
        drawCentered(r, 8, b.cx(), b.cy(), "Импортировать вход из Яндекс Музыки", 14.5f,
                     rgba(0xf1edf0));
        addRegion(RID_AUTH_IMPORT, b, CUR_HAND);
        by += bh + 8.f;
    }
    if (hasAccount()) {
        const Rect b{tx, by + 4.f, tw, 36.f};
        const float h = hoverAmt(RID_AUTH_CANCEL);
        drawCentered(r, 8, b.cx(), b.cy(), "Отмена — остаться в текущем аккаунте", 12.5f,
                     mixc(rgba(0x989491), rgba(0xffffff), h));
        addRegion(RID_AUTH_CANCEL, b, CUR_HAND);
    }
    regionsSuppressed_ = previousSuppressed;
    r.setGlobalAlpha(1.f);
}

void App::drawIntro(Renderer& r) {
    if (!introActive_) return;
    const double elapsed = introStartedAt_ >= 0.0 ? now_ - introStartedAt_ : 0.0;
    const float p = clampf(static_cast<float>(elapsed / 1.90), 0.f, 1.f);
    const float fadeOut = clampf((1.f - p) / 0.22f, 0.f, 1.f);
    const float auraIntro = clampf(p / 0.82f, 0.f, 1.f);
    const float auraIn = clampf(p / 0.10f, 0.f, 1.f);
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    r.addBox(9, Rect{0.f, 0.f, W, H}, rgba(0x050506, fadeOut));
    r.artAura(9, Rect{0.f, 0.f, W, H}, static_cast<float>(elapsed * 0.85),
              0.95f * fadeOut * auraIn, 0.f, 0.f, 0.f, auraPal_, 1.f, now_, 0.f, auraIntro);
    const float wordIn = clampf((p - 0.26f) / 0.22f, 0.f, 1.f);
    const float wordEase = 1.f - std::pow(1.f - wordIn, 3.f);
    const float wordAlpha = fadeOut * wordIn;
    if (wordAlpha > 0.002f) {
        if (r.hasCoverImage(ICON_BRAND_LARGE)) {
            const float ww = std::min(W * 0.52f, 600.f) * (0.86f + 0.14f * wordEase);
            const float wh = ww * (160.f / 600.f);
            r.addImage(9, Rect{(W - ww) * 0.5f, (H - wh) * 0.5f + 10.f * (1.f - wordEase), ww, wh},
                       ICON_BRAND_LARGE, 0.f, 1.f, wordAlpha);
        } else {
            const float fs = std::min(W * 0.105f, 150.f);
            r.addText(9, W * 0.5f, H * 0.5f - 0.53f * fs + 10.f * (1.f - wordEase), "ymaui", fs,
                      rgba(0xffe500), 1, wordAlpha, true);
        }
    }
    addRegion(RID_AUTH_BLOCK, Rect{0.f, 0.f, W, H}, CUR_ARROW);
}


void App::drawWaveSearch(Renderer& r) {
    const bool closing = waveQuery_.empty();
    const float searchFade = easeOutCubic(clampf(searchAnim_, 0.f, 1.f));
    if (searchFade <= 0.004f) return;
    if (closing && searchDismissQuery_.empty()) return;
    const float mainX = sidebarW();
    const float mainW = static_cast<float>(width_) - mainX;
    const float pad = pagePad();
    const float bw = std::min(760.f, mainW - 2.f * pad);
    const float bx = mainX + pad;
    const float py = 22.f - (1.f - searchFade) * 16.f;
    const std::vector<int> ids = closing ? searchDismissIds_ : waveSearchResults();
    const int n = static_cast<int>(ids.size());
    const int maxRows = 8;
    const int maxScroll = std::max(0, n - maxRows);
    waveSearchScroll_ = std::clamp(waveSearchScroll_, 0, maxScroll);
    const float rowH = 54.f;
    const int shown = std::min(maxRows, std::max(0, n - waveSearchScroll_));
    const float ph = n == 0 ? 62.f : static_cast<float>(shown) * rowH + 16.f;
    r.setGlobalAlpha(searchFade);
    r.addShape(3, Rect{bx, py, bw, ph}, 16.f, rgba(0x151518, 0.97f), rgba(0x101013, 0.97f), 1.1f,
               rgba(0xffffff, 0.08f));
    addRegion(RID_TRACK_MENU_BLOCK, Rect{bx, py, bw, ph}, CUR_ARROW);
    const bool pending =
        !closing && !likeToken_.empty() &&
        (waveSearchLoading_ || waveSearchFor_ != waveQuery_);
    const bool failed =
        !closing && !pending && waveSearchFailed_ && waveSearchFor_ == waveQuery_;
    if (n == 0) {
        const char* msg = pending ? "Ищу по Яндекс Музыке…"
                          : failed ? "Не удалось выполнить поиск"
                                   : "Ничего не найдено";
        r.addText(3, bx + 20.f, py + 21.f, msg, 14.f,
                  pending ? rgba(0xffe500, 0.85f) : rgba(0x989491));
        r.setGlobalAlpha(1.f);
        return;
    }
    regionsSuppressed_ = closing;
    for (int j = 0; j < shown; ++j) {
        const int trackIndex = ids[waveSearchScroll_ + j];
        drawTrackRow(r, 3, trackIndex, Rect{bx + 8.f, py + 8.f + static_cast<float>(j) * rowH,
                                           bw - 16.f, 52.f},
                     false);
    }
    regionsSuppressed_ = false;
    if (pending) {
        const char* msg = "Ищу по Яндекс Музыке…";
        r.addText(3, bx + bw - 14.f - r.textWidth(msg, 10.5f), py - 16.f, msg, 10.5f,
                  rgba(0xffe500, 0.80f));
    } else if (failed) {
        const char* msg = "Поиск в Яндекс Музыке недоступен";
        r.addText(3, bx + bw - 14.f - r.textWidth(msg, 10.5f), py - 16.f, msg, 10.5f,
                  rgba(0xff9d8e, 0.85f));
    } else if (n > maxRows) {
        const std::string more = countLabel(n);
        r.addText(3, bx + bw - 14.f - r.textWidth(more, 10.5f), py - 16.f, more, 10.5f,
                  rgba(0x807c79));
    }
    r.setGlobalAlpha(1.f);
}

void App::drawAddDialog(Renderer& r) {
    if (addDialogMode_ == 0) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float anim = easeOutCubic(clampf(addDialogAnim_, 0.f, 1.f));
    if (anim <= 0.003f) return;
    const int layer = 6;
    r.addBox(layer, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.66f * anim));
    addRegion(RID_ADD_CLOSE, Rect{0.f, 0.f, W, H}, CUR_ARROW);

    if (addDialogMode_ == 1) {
        const float pw = std::min(430.f, W - 40.f);
        const float ph = 286.f;
        const float px = (W - pw) * 0.5f;
        const float py = (H - ph) * 0.5f + (addDialogClosing_ ? 0.f : (1.f - anim) * 14.f);
        r.addShape(layer, Rect{px + 2.f, py + 9.f, pw, ph}, 22.f, rgba(0x000000, 0.38f * anim),
                   rgba(0x000000, 0.38f * anim));
        r.addShape(layer, Rect{px, py, pw, ph}, 22.f, rgba(0x1b1b1e, anim),
                   rgba(0x111114, anim), 1.2f, rgba(0xffffff, 0.10f * anim));
        addRegion(RID_ADD_BLOCK, Rect{px, py, pw, ph}, CUR_ARROW);
        r.addText(layer, px + 28.f, py + 26.f, "Добавить", 24.f, rgba(0xffffff), 0, anim);
        r.addText(layer, px + 28.f, py + 62.f, "Что создать?", 12.5f, rgba(0x9d9997), 0, anim);
        auto option = [&](float y, const std::string& title, const std::string& sub, int rid) {
            const Rect row{px + 24.f, y, pw - 48.f, 76.f};
            const float h = hoverAmt(rid);
            Col top = mixc(rgba(0x242428), rgba(0x333338), h);
            Col bot = mixc(rgba(0x1c1c20), rgba(0x2a2a2f), h);
            top.a = anim;
            bot.a = anim;
            r.addShape(layer, row, 18.f, top, bot, 1.f, rgba(0xffffff, 0.08f * anim));
            r.addText(layer, row.x + 20.f, y + 16.f, title, 17.f, rgba(0xffffff), 0, anim);
            r.addText(layer, row.x + 20.f, y + 44.f, sub, 12.f, rgba(0x999592), 0, anim);
            const Rect orbRect{row.right() - 54.f, row.cy() - 15.f, 30.f, 30.f};
            if (rid == RID_ADD_WAVE) {
                const float oh = hoverAmt(RID_ADD_COLOR);
                if (oh > 0.01f) {
                    r.addOutline(layer, expanded(orbRect, 2.5f), 17.5f,
                                 rgba(0xffffff, 0.28f * oh * anim), 1.2f);
                }
                drawWavePresetOrb(r, layer, orbRect, waveDraftColor_, 0.95f * anim);
            }
            addRegion(rid, row, CUR_HAND);
            if (rid == RID_ADD_WAVE) {
                addRegion(RID_ADD_COLOR, expanded(orbRect, 4.f), CUR_HAND);
            }
        };
        option(py + 94.f, "Плейлист", "Новый плейлист в Яндекс Музыке", RID_ADD_PLAYLIST);
        option(py + 180.f, "Волна", "Заготовка с настройками Моей волны", RID_ADD_WAVE);
        const Rect closeR{px + pw - 46.f, py + 18.f, 30.f, 30.f};
        const float ch = hoverAmt(RID_ADD_X);
        if (ch > 0.01f) {
            r.addShape(layer, closeR, 15.f, rgba(0xffffff, 0.09f * ch * anim),
                       rgba(0xffffff, 0.04f * ch * anim));
        }
        const Col cc = mixc(rgba(0x9c9895), rgba(0xffffff), ch);
        if (!drawIcon(r, layer, ICON_CLOSE,
                      Rect{closeR.cx() - 7.f, closeR.cy() - 7.f, 14.f, 14.f}, cc, anim)) {
            drawCentered(r, layer, closeR.cx(), closeR.cy(), "x", 15.f, cc, anim);
        }
        addRegion(RID_ADD_X, closeR, CUR_HAND);
        return;
    }

    const auto& groups = waveGroups();
    const float pw = std::min(680.f, W - 40.f);
    const float bw = pw - 48.f;
    const float chipH = 38.f;
    const float chipGap = 8.f;
    const float tileH = 90.f;
    const float tileGap = 12.f;
    const float orb = 54.f;
    const float groupGap = 16.f;
    float groupsH = 0.f;
    for (int g = 0; g < 4 && g < static_cast<int>(groups.size()); ++g) {
        groupsH += 22.f;
        if (g == 1) groupsH += tileH;
        else if (g == 2) groupsH += 4.f + orb + 22.f;
        else groupsH += chipH;
        groupsH += groupGap;
    }
    const float ph = 96.f + groupsH + 4.f + 46.f + 24.f;
    const float px = (W - pw) * 0.5f;
    const float py = (H - ph) * 0.5f + (addDialogClosing_ ? 0.f : (1.f - anim) * 14.f);
    r.addShape(layer, Rect{px + 2.f, py + 9.f, pw, ph}, 22.f, rgba(0x000000, 0.38f * anim),
               rgba(0x000000, 0.38f * anim));
    r.addShape(layer, Rect{px, py, pw, ph}, 22.f, rgba(0x1b1b1e, anim),
               rgba(0x111114, anim), 1.2f, rgba(0xffffff, 0.10f * anim));
    addRegion(RID_ADD_BLOCK, Rect{px, py, pw, ph}, CUR_ARROW);
    r.addText(layer, px + 24.f, py + 24.f, "Новая волна", 24.f, rgba(0xffffff), 0, anim);
    r.addText(layer, px + 24.f, py + 62.f, "Выберите настройки и нажмите «Готово»", 12.5f,
              rgba(0x9d9997), 0, anim);
    {
        const Rect colorOrb{px + pw - 92.f, py + 24.f, 28.f, 28.f};
        const float oh = hoverAmt(RID_ADD_COLOR);
        if (oh > 0.01f) {
            r.addOutline(layer, expanded(colorOrb, 2.5f), 16.5f,
                         rgba(0xffffff, 0.28f * oh * anim), 1.2f);
        }
        drawWavePresetOrb(r, layer, colorOrb, waveDraftColor_, 0.95f * anim);
        r.addText(layer, colorOrb.x - 8.f - r.textWidth("Цвет", 11.f), py + 31.f, "Цвет", 11.f,
                  rgba(0x8f8b88), 0, anim);
        addRegion(RID_ADD_COLOR, expanded(colorOrb, 4.f), CUR_HAND);
    }

    const float bx = px + 24.f;
    const float centerX = px + pw * 0.5f;
    float y = py + 96.f;
    int active[4] = {waveDraft_.act, waveDraft_.chr, waveDraft_.mood, waveDraft_.lang};
    for (int g = 0; g < 4 && g < static_cast<int>(groups.size()); ++g) {
        r.addText(layer, centerX, y, groups[g].title, 12.2f, rgba(0x9a9795), 1, anim);
        y += 22.f;
        const auto& opts = groups[g].options;
        if (g == 0 || g == 3) {
            float total = 0.f;
            for (int oi = 0; oi < static_cast<int>(opts.size()); ++oi) {
                total += r.textWidth(opts[oi], 13.f) + 26.f;
                if (oi + 1 < static_cast<int>(opts.size())) total += chipGap;
            }
            float cx = centerX - total * 0.5f;
            for (int oi = 0; oi < static_cast<int>(opts.size()); ++oi) {
                const float w = r.textWidth(opts[oi], 13.f) + 26.f;
                const Rect chip{cx, y, w, chipH};
                const int rid = RID_WAVE_OPTION_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                const float press = pressedId_ == rid ? 1.f : 0.f;
                Col bg = isActive ? mixc(rgba(0x2e2b1f), rgba(0x3a3520), hov)
                                  : mixc(rgba(0x262629), rgba(0x35353a), hov);
                if (press > 0.f) bg = brighten(bg, 0.86f);
                bg.a = anim;
                r.addShape(layer, chip, chipH * 0.5f, bg, bg, isActive ? 1.7f : 0.f,
                           rgba(0xffe500, anim));
                drawCentered(r, layer, chip.cx(), chip.cy(), opts[oi], 13.f,
                             isActive ? rgba(0xfff09a) : rgba(0xf1eef0), anim);
                addRegion(rid, chip, CUR_HAND);
                cx += w + chipGap;
            }
            y += chipH + groupGap;
        } else if (g == 1) {
            const int count = std::min(3, static_cast<int>(opts.size()));
            const float tileW = std::min(176.f, (bw - 2.f * tileGap) / 3.f);
            const float total = static_cast<float>(count) * tileW +
                                static_cast<float>(std::max(0, count - 1)) * tileGap;
            float tx = centerX - total * 0.5f;
            for (int oi = 0; oi < count; ++oi) {
                const Rect tile{tx, y, tileW, tileH};
                const int rid = RID_WAVE_OPTION_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                const float press = pressedId_ == rid ? 1.f : 0.f;
                Col bg = isActive ? mixc(rgba(0x2c291f), rgba(0x39341f), hov)
                                  : mixc(rgba(0x242427), rgba(0x303034), hov);
                if (press > 0.f) bg = brighten(bg, 0.9f);
                bg.a = anim;
                r.addShape(layer, tile, 16.f, bg, bg, isActive ? 1.8f : 0.f,
                           rgba(0xffe500, anim));
                const Col iconCol =
                    oi == 0 ? rgba(0xff5f6c) : (oi == 1 ? rgba(0xffd84a) : rgba(0x66e37e));
                const Rect iconRect{tile.cx() - 16.f, tile.y + 14.f, 32.f, 32.f};
                bool iconDrawn = false;
                if (oi == 0) iconDrawn = drawIcon(r, layer, ICON_LIKED, iconRect, iconCol, anim);
                else if (oi == 1) iconDrawn = drawIcon(r, layer, ICON_NAV_VIBE, iconRect, iconCol, anim);
                else if (oi == 2) iconDrawn = drawIcon(r, layer, ICON_LIGHTNING, iconRect, iconCol, anim);
                if (!iconDrawn) {
                    if (oi == 0) {
                        drawHeart(r, layer, tile.cx(), tile.y + 30.f, 7.4f, true, iconCol, anim);
                    } else if (oi == 1) {
                        drawCentered(r, layer, tile.cx(), tile.y + 30.f, "*", 28.f, iconCol, anim);
                    } else {
                        drawCentered(r, layer, tile.cx(), tile.y + 30.f, "/", 28.f, iconCol, anim);
                    }
                }
                drawCentered(r, layer, tile.cx(), tile.y + 70.f, opts[oi], 12.5f,
                             isActive ? rgba(0xfff09a) : rgba(0xf0edf0), anim);
                addRegion(rid, tile, CUR_HAND);
                tx += tileW + tileGap;
            }
            y += tileH + groupGap;
        } else if (g == 2) {
            const int count = std::min(4, static_cast<int>(opts.size()));
            const float cellW = std::min(126.f, bw / 4.f);
            const float total = static_cast<float>(count) * cellW;
            const float startX = centerX - total * 0.5f;
            const float orbTop = y + 4.f;
            for (int oi = 0; oi < count; ++oi) {
                const float ccx = startX + cellW * (static_cast<float>(oi) + 0.5f);
                const int rid = RID_WAVE_OPTION_BASE + g * 8 + oi;
                const bool isActive = active[g] == oi;
                const float hov = hoverAmt(rid);
                const float ro = orb * 0.5f + 5.f;
                if (isActive || hov > 0.02f) {
                    r.addBox(layer, Rect{ccx - ro, orbTop + orb * 0.5f - ro, ro * 2.f, ro * 2.f},
                             isActive ? rgba(0xffe500, anim)
                                      : rgba(0xffffff, 0.22f * hov * anim),
                             ro);
                    r.addBox(layer, Rect{ccx - ro + 2.5f, orbTop + orb * 0.5f - ro + 2.5f,
                                         (ro - 2.5f) * 2.f, (ro - 2.5f) * 2.f},
                             rgba(0x18181b, anim), ro - 2.5f);
                }
                drawMoodOrb(r, layer, Rect{ccx - orb * 0.5f, orbTop, orb, orb}, oi, anim);
                drawCentered(r, layer, ccx, orbTop + orb + 16.f, opts[oi], 12.f,
                             isActive ? rgba(0xfff09a) : rgba(0xf0edf0), anim);
                addRegion(rid, Rect{startX + cellW * static_cast<float>(oi), orbTop - 6.f, cellW,
                                    orb + 40.f},
                          CUR_HAND);
            }
            y = orbTop + orb + 22.f + groupGap;
        } else {
            y += chipH + groupGap;
        }
    }

    const float btnY = y + 4.f;
    const float bwHalf = (bw - 10.f) * 0.5f;
    const Rect back{bx, btnY, bwHalf, 46.f};
    const Rect done{bx + bwHalf + 10.f, btnY, bwHalf, 46.f};
    {
        const float h = hoverAmt(RID_ADD_BACK);
        Col t = mixc(rgba(0x242427), rgba(0x343438), h);
        Col b = mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h);
        t.a = anim;
        b.a = anim;
        r.addShape(layer, back, 23.f, t, b, 1.f, rgba(0xffffff, 0.10f * anim));
        drawCentered(r, layer, back.cx(), back.cy(), "Назад", 14.f, rgba(0xf1edf0), anim);
        addRegion(RID_ADD_BACK, back, CUR_HAND);
    }
    {
        const float h = hoverAmt(RID_ADD_DONE);
        Col t = mixc(rgba(0xffef2b), rgba(0xffff6a), h);
        Col b = mixc(rgba(0xf4d600), rgba(0xffe73e), h);
        t.a = anim;
        b.a = anim;
        r.addShape(layer, done, 23.f, t, b);
        drawCentered(r, layer, done.cx(), done.cy(), "Готово", 14.f, rgba(0x0b0b0c, anim));
        addRegion(RID_ADD_DONE, done, CUR_HAND);
    }

    const Rect closeR{px + pw - 46.f, py + 18.f, 30.f, 30.f};
    const float ch = hoverAmt(RID_ADD_X);
    if (ch > 0.01f) {
        r.addShape(layer, closeR, 15.f, rgba(0xffffff, 0.09f * ch * anim),
                   rgba(0xffffff, 0.04f * ch * anim));
    }
    const Col cc = mixc(rgba(0x9c9895), rgba(0xffffff), ch);
    if (!drawIcon(r, layer, ICON_CLOSE,
                  Rect{closeR.cx() - 7.f, closeR.cy() - 7.f, 14.f, 14.f}, cc, anim)) {
        drawCentered(r, layer, closeR.cx(), closeR.cy(), "x", 15.f, cc, anim);
    }
    addRegion(RID_ADD_X, closeR, CUR_HAND);
}

void App::drawContextMenu(Renderer& r) {
    if (contextMenuKind_ == 0) return;
    struct Item {
        int rid = 0;
        std::string label;
        bool danger = false;
    };
    std::vector<Item> items;
    const int playlistIndex =
        contextMenuKind_ == 1 ? accountPlaylistIndexForKey(contextMenuPlaylistKey_) : -1;
    int waveIndex = -1;
    if (contextMenuKind_ == 2) {
        for (int i = 0; i < static_cast<int>(wavePresets_.size()); ++i) {
            if (wavePresets_[i].id == contextMenuWaveId_) {
                waveIndex = i;
                break;
            }
        }
    }
    if (contextMenuKind_ == 1 && playlistIndex >= 0) {
        const Playlist& pl = accountPlaylists_[playlistIndex];
        if (pl.liked) {
            items.push_back({RID_CONTEXT_DELETE, "Убрать лайк", false});
        } else {
            items.push_back({RID_CONTEXT_DELETE, "Удалить плейлист", true});
            items.push_back({RID_CONTEXT_RENAME, "Переименовать", false});
        }
        const std::string pinKey = playlistKey(pl);
        items.push_back({RID_CONTEXT_PIN, isPlaylistPinned(pinKey) ? "Открепить" : "Закрепить", false});
    } else if (contextMenuKind_ == 2 && waveIndex >= 0) {
        const WavePreset& preset = wavePresets_[waveIndex];
        items.push_back({RID_CONTEXT_DELETE, "Удалить волну", true});
        items.push_back({RID_CONTEXT_RENAME, "Переименовать", false});
        items.push_back({RID_CONTEXT_PIN, preset.pinned ? "Открепить" : "Закрепить", false});
    } else if (contextMenuKind_ == 3) {
        items.push_back({RID_CONTEXT_PIN, likedPinned_ ? "Открепить" : "Закрепить", false});
    } else {
        return;
    }
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float anim = easeOutCubic(clampf(contextMenuAnim_, 0.f, 1.f));
    if (anim <= 0.003f) return;
    const int layer = 7;
    r.addBox(layer, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.38f * anim));
    addRegion(RID_CONTEXT_CLOSE, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    const float mw = 252.f;
    const float rowH = 44.f;
    const float pad = 8.f;
    const float mh = static_cast<float>(items.size()) * rowH + pad * 2.f;
    float mx = clampf(contextMenuX_, 8.f, std::max(8.f, W - mw - 8.f));
    float my = contextMenuY_;
    if (my + mh > H - 8.f) my = contextMenuY_ - mh;
    my = clampf(my, 8.f, std::max(8.f, H - mh - 8.f));
    if (contextMenuOpen_) my += (1.f - anim) * 8.f;
    r.addShape(layer, Rect{mx + 2.f, my + 7.f, mw, mh}, 16.f, rgba(0x000000, 0.40f * anim),
               rgba(0x000000, 0.40f * anim));
    r.addShape(layer, Rect{mx, my, mw, mh}, 16.f, rgba(0x1c1c20, anim),
               rgba(0x111114, anim), 1.1f, rgba(0xffffff, 0.10f * anim));
    addRegion(RID_CONTEXT_BLOCK, Rect{mx, my, mw, mh}, CUR_ARROW);
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const Item& item = items[i];
        const Rect row{mx + 6.f, my + pad + static_cast<float>(i) * rowH, mw - 12.f, rowH};
        const float hov = hoverAmt(item.rid);
        if (hov > 0.01f) {
            r.addShape(layer, row, 10.f, rgba(0xffffff, 0.065f * hov * anim),
                       rgba(0xffffff, 0.035f * hov * anim));
        }
        const Col base = item.danger ? rgba(0xffb0a4) : rgba(0xf1edf0);
        const Col col = mixc(base, rgba(0xffffff), hov);
        r.addText(layer, row.x + 12.f, row.y + 13.f, item.label, 13.5f, col, 0, anim);
        addRegion(item.rid, row, CUR_HAND);
    }
}

void App::drawWaveRename(Renderer& r) {
    if (!waveRenameOpen_) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float anim = easeOutCubic(clampf(waveRenameAnim_, 0.f, 1.f));
    if (anim <= 0.003f) return;
    const int layer = 7;
    r.addBox(layer, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.68f * anim));
    addRegion(RID_WAVE_RENAME_CLOSE, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    const float pw = std::min(440.f, W - 40.f);
    const float ph = 320.f;
    const float px = (W - pw) * 0.5f;
    const float py = (H - ph) * 0.5f + (waveRenameClosing_ ? 0.f : (1.f - anim) * 16.f);
    r.addShape(layer, Rect{px + 2.f, py + 8.f, pw, ph}, 22.f, rgba(0x000000, 0.38f * anim),
               rgba(0x000000, 0.38f * anim));
    r.addShape(layer, Rect{px, py, pw, ph}, 22.f, rgba(0x1b1b1e, anim),
               rgba(0x111114, anim), 1.2f, rgba(0xffffff, 0.10f * anim));
    addRegion(RID_WAVE_RENAME_BLOCK, Rect{px, py, pw, ph}, CUR_ARROW);
    const float bx = px + 24.f;
    const float bw = pw - 48.f;
    r.addText(layer, bx, py + 18.f, "Переименовать волну", 18.f, rgba(0xffffff), 0, anim);
    r.addText(layer, bx, py + 48.f,
              r.fitText("Новое название волны", 12.f, bw), 12.f, rgba(0x989491), 0, anim);
    const Rect field{bx, py + 88.f, bw, 48.f};
    const float fh = hoverAmt(RID_WAVE_RENAME_NAME);
    Col fieldTop = rgba(0x111114, anim);
    Col fieldBot = rgba(0x0d0d10, anim);
    Col fieldBorder = mixc(rgba(0x4a4a4e), rgba(0xffe500), 0.35f + 0.45f * fh);
    fieldBorder.a *= anim;
    r.addShape(layer, field, 12.f, fieldTop, fieldBot, 1.3f, fieldBorder);
    const bool empty = waveRenameText_.empty();
    const std::string shown = r.fitText(waveRenameText_, 15.f, bw - 48.f);
    r.addText(layer, bx + 14.f, py + 102.f, empty ? "Название волны" : shown, 15.f,
              empty ? rgba(0x7f7b79) : rgba(0xf2eff0), 0, anim);
    if (std::fmod(now_, 1.1) < 0.55) {
        const float cx = bx + 14.f + (empty ? 0.f : r.textWidth(shown, 15.f)) + 2.f;
        r.addBox(layer, Rect{cx, py + 100.f, 1.5f, 20.f}, rgba(0xffe500, anim));
    }
    addRegion(RID_WAVE_RENAME_NAME, field, CUR_IBEAM);

    const float bw2 = (bw - 10.f) * 0.5f;
    const Rect save{bx, py + 206.f, bw2, 44.f};
    const Rect back{bx + bw2 + 10.f, py + 206.f, bw2, 44.f};
    {
        const float h = hoverAmt(RID_WAVE_RENAME_SAVE);
        Col top = mixc(rgba(0xffef2b), rgba(0xffff6a), h);
        Col bot = mixc(rgba(0xf4d600), rgba(0xffe73e), h);
        top.a = anim;
        bot.a = anim;
        r.addShape(layer, save, 22.f, top, bot);
        drawCentered(r, layer, save.cx(), save.cy(), "Сохранить", 13.5f, rgba(0x0b0b0c), anim);
        addRegion(RID_WAVE_RENAME_SAVE, save, CUR_HAND);
    }
    {
        const float h = hoverAmt(RID_WAVE_RENAME_BACK);
        Col top = mixc(rgba(0x242427), rgba(0x343438), h);
        Col bot = mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h);
        top.a = anim;
        bot.a = anim;
        r.addShape(layer, back, 22.f, top, bot, 1.f, rgba(0xffffff, 0.10f * anim));
        drawCentered(r, layer, back.cx(), back.cy(), "Назад", 13.5f, rgba(0xf1edf0), anim);
        addRegion(RID_WAVE_RENAME_BACK, back, CUR_HAND);
    }
}

void App::drawTrackMenu(Renderer& r) {
    if (!newPlaylistOpen_ && (trackMenuIndex_ < 0 || trackMenuIndex_ >= trackCount())) return;
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const int menuPage = newPlaylistOpen_ ? 2 : trackMenuPage_;
    const float anim = easeOutCubic(trackMenuAnim_);
    const bool canRemoveFromPlaylist =
        screen_ == SCR_PLAYLIST && selectedPlaylist_ >= 0 &&
        selectedPlaylist_ < static_cast<int>(accountPlaylists_.size()) &&
        accountPlaylists_[selectedPlaylist_].kind > 0 &&
        !accountPlaylists_[selectedPlaylist_].liked;
    r.addBox(7, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.68f * anim));
    addRegion(RID_TRACK_MENU_CLOSE, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    r.setGlobalAlpha(anim);
    const float pw = std::min(440.f, W - 40.f);
    const float ph = menuPage == 1 ? 600.f
                     : menuPage == 2 ? 320.f
                                     : (canRemoveFromPlaylist ? 421.f : 379.f);
    const float px = (W - pw) * 0.5f;
    const float py = (H - ph) * 0.5f + (trackMenuClosing_ ? 0.f : (1.f - anim) * 16.f);
    r.addShape(7, Rect{px + 2.f, py + 8.f, pw, ph}, 22.f, rgba(0x000000, 0.38f),
               rgba(0x000000, 0.38f));
    r.addShape(7, Rect{px, py, pw, ph}, 22.f, rgba(0x1b1b1e), rgba(0x111114), 1.2f,
               rgba(0xffffff, 0.10f));
    addRegion(RID_TRACK_MENU_BLOCK, Rect{px, py, pw, ph}, CUR_ARROW);
    const float bx = px + 24.f;
    const float bw = pw - 48.f;

    auto actionRow = [&](float& yy, const std::string& label, const std::string& sub, int rid) {
        const Rect row{bx, yy, bw, 46.f};
        const float h = hoverAmt(rid);
        if (h > 0.01f) {
            r.addShape(7, row, 11.f, rgba(0xffffff, 0.055f * h), rgba(0xffffff, 0.03f * h));
        }
        r.addText(7, bx + 12.f, yy + (sub.empty() ? 13.f : 7.f), label, 14.f,
                  mixc(rgba(0xf1edf0), rgba(0xffffff), h));
        if (!sub.empty()) r.addText(7, bx + 12.f, yy + 25.f, sub, 10.8f, rgba(0x8e8a87));
        addRegion(rid, row, CUR_HAND);
        yy += 49.f;
    };

    if (menuPage == 0) {
        const Track& t = track(trackMenuIndex_);
        r.addText(7, bx, py + 18.f, "ТРЕК", 10.5f, rgba(0x8e8a88));
        r.addText(7, bx, py + 36.f, r.fitText(fullTitle(t), 17.f, bw), 17.f, rgba(0xffffff));
        r.addText(7, bx, py + 62.f, r.fitText(t.artist, 12.f, bw), 12.f, rgba(0x989491));
        float y = py + 94.f;
        actionRow(y, "Добавить в плейлист", "В один из ваших плейлистов", RID_TRACK_MENU_ADD_PLAYLIST);
        actionRow(y, "Моя волна по треку", "Новые рекомендации от этого трека", RID_TRACK_MENU_WAVE);
        actionRow(y, isTrackPinned(t.yandexId) ? "Открепить" : "Закрепить",
                  "Показывать в боковом меню", RID_TRACK_MENU_PIN);
        const bool disliked = dislikedYandexIds_.count(t.yandexId) != 0;
        actionRow(y, disliked ? "Убрать «не нравится»" : "Не нравится",
                  "Реже показывать похожее в рекомендациях", RID_TRACK_MENU_DISLIKE);
        if (canRemoveFromPlaylist) {
            actionRow(y, "Удалить из плейлиста", "Убрать трек из этого плейлиста",
                      RID_TRACK_MENU_REMOVE_PLAYLIST);
        }
        r.addText(7, bx + 12.f, y + 9.f, "Закрыть", 12.f, rgba(0x8e8a88));
        addRegion(RID_TRACK_MENU_CLOSE, Rect{bx, y, bw, 32.f}, CUR_HAND);
    } else if (menuPage == 1) {
        const Track& t = track(trackMenuIndex_);
        r.addText(7, bx, py + 18.f, "Добавить в плейлист", 18.f, rgba(0xffffff));
        r.addText(7, bx, py + 46.f, r.fitText(fullTitle(t), 12.f, bw), 12.f, rgba(0x989491));
        float y = py + 78.f;
        {
            const Rect row{bx, y, bw, 44.f};
            const float h = hoverAmt(RID_TRACK_MENU_CREATE);
            r.addShape(7, row, 11.f, rgba(0xffe500, 0.10f + 0.08f * h),
                       rgba(0xffe500, 0.06f + 0.05f * h));
            r.addText(7, bx + 12.f, y + 13.f, "+  Создать новый плейлист", 13.5f,
                      rgba(0xffe500));
            addRegion(RID_TRACK_MENU_CREATE, row, CUR_HAND);
            y += 48.f;
        }
        int n = 0;
        while (n < static_cast<int>(accountPlaylists_.size()) &&
               !accountPlaylists_[n].liked) {
            ++n;
        }
        const int maxScroll = std::max(0, n - 8);
        trackMenuScroll_ = std::clamp(trackMenuScroll_, 0, maxScroll);
        if (n == 0) {
            r.addText(7, bx + 12.f, y + 14.f, "Плейлистов пока нет", 12.5f, rgba(0x8d8a88));
        }
        for (int i = trackMenuScroll_; i < n && i < trackMenuScroll_ + 8; ++i) {
            const Playlist& pl = accountPlaylists_[i];
            const Rect row{bx, y, bw, 44.f};
            const int rid = RID_TRACK_MENU_PLAYLIST_BASE + i;
            const float h = hoverAmt(rid);
            if (h > 0.01f) r.addShape(7, row, 10.f, rgba(0xffffff, 0.055f * h),
                                      rgba(0xffffff, 0.03f * h));
            ensurePlaylistCover(i);
            const Rect thumb{bx + 10.f, y + 6.f, 32.f, 32.f};
            if (i < static_cast<int>(playlistCoverLoaded_.size()) && playlistCoverLoaded_[i] &&
                r.hasCoverImage(kPlaylistCoverBase + i)) {
                r.addImage(7, thumb, kPlaylistCoverBase + i, 9.f, 1.f, 1.f);
            } else {
                r.artCover(7, thumb, ART_BARS,
                           Palette{rgba(0x8fffe6), rgba(0x2fb6d8), rgba(0x5148d8),
                                   rgba(0x101024)},
                           now_, 9.f, 1.f, 1.f, static_cast<float>(i) * 0.5f);
            }
            const int cnt = pl.tracks.empty() && pl.trackCount > 0
                                ? pl.trackCount
                                : static_cast<int>(pl.tracks.size());
            const std::string cs = std::to_string(cnt);
            const float countW = r.textWidth(cs, 11.f);
            r.addText(7, bx + 52.f, y + 14.f,
                      r.fitText(pl.title, 13.2f, std::max(80.f, bw - 52.f - countW - 24.f)), 13.2f,
                      rgba(0xf1edf0));
            r.addText(7, bx + bw - 12.f - countW, y + 14.f, cs, 11.f, rgba(0x858280));
            addRegion(rid, row, CUR_HAND);
            y += 45.f;
        }
        r.addText(7, bx + 12.f, py + ph - 38.f, "Назад", 12.5f, rgba(0x989491));
        addRegion(RID_TRACK_MENU_BACK, Rect{bx, py + ph - 52.f, bw, 40.f}, CUR_HAND);
    } else {
        r.addText(7, bx, py + 18.f, "Новый плейлист", 18.f, rgba(0xffffff));
        const Rect field{bx, py + 88.f, bw, 48.f};
        const float fh = hoverAmt(RID_TRACK_MENU_NAME);
        r.addShape(7, field, 12.f, rgba(0x111114), rgba(0x0d0d10), 1.3f,
                   mixc(rgba(0x4a4a4e), rgba(0xffe500), fh));
        const bool empty = playlistName_.empty();
        r.addText(7, bx + 14.f, py + 102.f,
                  empty ? "Название плейлиста" : r.fitText(playlistName_, 14.f, bw - 44.f), 14.f,
                  empty ? rgba(0x7f7b79) : rgba(0xf2eff0));
        if (std::fmod(now_, 1.1) < 0.55) {
            const std::string shown = r.fitText(playlistName_, 14.f, bw - 44.f);
            const float cx = bx + 14.f + r.textWidth(shown, 14.f) + 2.f;
            r.addBox(7, Rect{cx, py + 101.f, 1.5f, 20.f}, rgba(0xffe500));
        }
        addRegion(RID_TRACK_MENU_NAME, field, CUR_IBEAM);
        const float bw2 = (bw - 10.f) * 0.5f;
        const Rect create{bx, py + 206.f, bw2, 44.f};
        const Rect back{bx + bw2 + 10.f, py + 206.f, bw2, 44.f};
        {
            const float h = hoverAmt(RID_TRACK_MENU_SUBMIT);
            r.addShape(7, create, 22.f, mixc(rgba(0xffef2b), rgba(0xffff6a), h),
                       mixc(rgba(0xf4d600), rgba(0xffe73e), h));
            drawCentered(r, 7, create.cx(), create.cy(), "Создать", 13.5f, rgba(0x0b0b0c));
            addRegion(RID_TRACK_MENU_SUBMIT, create, CUR_HAND);
        }
        {
            const float h = hoverAmt(RID_TRACK_MENU_BACK);
            r.addShape(7, back, 22.f, mixc(rgba(0x242427), rgba(0x343438), h),
                       mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h), 1.f, rgba(0xffffff, 0.10f));
            drawCentered(r, 7, back.cx(), back.cy(), "Назад", 13.5f, rgba(0xf1edf0));
            addRegion(RID_TRACK_MENU_BACK, back, CUR_HAND);
        }
    }
    r.setGlobalAlpha(1.f);
}

void App::drawPlaylistMenu(Renderer& r) {
    if (playlistMenuPage_ < 0 || playlistMenuIndex_ < 0 ||
        playlistMenuIndex_ >= static_cast<int>(accountPlaylists_.size())) {
        return;
    }
    const Playlist& pl = accountPlaylists_[playlistMenuIndex_];
    const float W = static_cast<float>(width_);
    const float H = static_cast<float>(height_);
    const float anim = easeOutCubic(playlistMenuAnim_);
    r.addBox(7, Rect{0.f, 0.f, W, H}, rgba(0x020203, 0.68f * anim));
    addRegion(RID_PLAYLIST_MENU_CLOSE, Rect{0.f, 0.f, W, H}, CUR_ARROW);
    r.setGlobalAlpha(anim);
    const float pw = std::min(440.f, W - 40.f);
    const float ph = playlistMenuPage_ == 0
                         ? (pl.liked ? 171.f : 268.f)
                         : (playlistMenuPage_ == 1 ? 320.f : 286.f);
    const float px = (W - pw) * 0.5f;
    const float py = (H - ph) * 0.5f + (playlistMenuClosing_ ? 0.f : (1.f - anim) * 16.f);
    r.addShape(7, Rect{px + 2.f, py + 8.f, pw, ph}, 22.f, rgba(0x000000, 0.38f),
               rgba(0x000000, 0.38f));
    r.addShape(7, Rect{px, py, pw, ph}, 22.f, rgba(0x1b1b1e), rgba(0x111114), 1.2f,
               rgba(0xffffff, 0.10f));
    addRegion(RID_PLAYLIST_MENU_BLOCK, Rect{px, py, pw, ph}, CUR_ARROW);
    const float bx = px + 24.f;
    const float bw = pw - 48.f;

    if (playlistMenuPage_ == 0) {
        r.addText(7, bx, py + 18.f, "ПЛЕЙЛИСТ", 10.5f, rgba(0x8e8a88));
        r.addText(7, bx, py + 36.f, r.fitText(pl.title, 17.f, bw), 17.f, rgba(0xffffff));
        float y = py + 78.f;
        auto actionRow = [&](const std::string& label, int rid) {
            const Rect row{bx, y, bw, 46.f};
            const float h = hoverAmt(rid);
            if (h > 0.01f) {
                r.addShape(7, row, 11.f, rgba(0xffffff, 0.055f * h),
                           rgba(0xffffff, 0.03f * h));
            }
            r.addText(7, bx + 12.f, y + 14.f, label, 14.f,
                      mixc(rgba(0xf1edf0), rgba(0xffffff), h));
            addRegion(rid, row, CUR_HAND);
            y += 49.f;
        };
        if (pl.liked) {
            actionRow("Убрать лайк", RID_PLAYLIST_MENU_DELETE);
        } else {
            actionRow("Переименовать", RID_PLAYLIST_MENU_RENAME);
            actionRow("Удалить плейлист", RID_PLAYLIST_MENU_DELETE);
        }
        r.addText(7, bx + 12.f, y + 9.f, "Закрыть", 12.f, rgba(0x8e8a88));
        addRegion(RID_PLAYLIST_MENU_CLOSE, Rect{bx, y, bw, 32.f}, CUR_HAND);
    } else if (playlistMenuPage_ == 1) {
        r.addText(7, bx, py + 18.f, "Переименовать плейлист", 18.f, rgba(0xffffff));
        r.addText(7, bx, py + 46.f, r.fitText(pl.title, 12.f, bw), 12.f, rgba(0x989491));
        const Rect field{bx, py + 88.f, bw, 48.f};
        const float fh = hoverAmt(RID_PLAYLIST_MENU_NAME);
        r.addShape(7, field, 12.f, rgba(0x111114), rgba(0x0d0d10), 1.3f,
                   mixc(rgba(0x4a4a4e), rgba(0xffe500), fh));
        const bool empty = playlistRename_.empty();
        r.addText(7, bx + 14.f, py + 102.f,
                  empty ? "Название плейлиста" : r.fitText(playlistRename_, 14.f, bw - 44.f), 14.f,
                  empty ? rgba(0x7f7b79) : rgba(0xf2eff0));
        if (std::fmod(now_, 1.1) < 0.55) {
            const std::string shown = r.fitText(playlistRename_, 14.f, bw - 44.f);
            const float cx = bx + 14.f + r.textWidth(shown, 14.f) + 2.f;
            r.addBox(7, Rect{cx, py + 101.f, 1.5f, 20.f}, rgba(0xffe500));
        }
        addRegion(RID_PLAYLIST_MENU_NAME, field, CUR_IBEAM);
        const float bw2 = (bw - 10.f) * 0.5f;
        const Rect save{bx, py + 206.f, bw2, 44.f};
        const Rect back{bx + bw2 + 10.f, py + 206.f, bw2, 44.f};
        {
            const float h = hoverAmt(RID_PLAYLIST_MENU_SUBMIT);
            r.addShape(7, save, 22.f, mixc(rgba(0xffef2b), rgba(0xffff6a), h),
                       mixc(rgba(0xf4d600), rgba(0xffe73e), h));
            drawCentered(r, 7, save.cx(), save.cy(), "Сохранить", 13.5f, rgba(0x0b0b0c));
            addRegion(RID_PLAYLIST_MENU_SUBMIT, save, CUR_HAND);
        }
        {
            const float h = hoverAmt(RID_PLAYLIST_MENU_BACK);
            r.addShape(7, back, 22.f, mixc(rgba(0x242427), rgba(0x343438), h),
                       mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h), 1.f, rgba(0xffffff, 0.10f));
            drawCentered(r, 7, back.cx(), back.cy(), "Назад", 13.5f, rgba(0xf1edf0));
            addRegion(RID_PLAYLIST_MENU_BACK, back, CUR_HAND);
        }
    } else {
        const std::string header = pl.liked ? "Убрать лайк?" : "Удалить плейлист?";
        const std::string action = pl.liked ? "Убрать" : "Удалить";
        const std::string note =
            pl.liked ? "Плейлист останется в Яндекс Музыке, но исчезнет из коллекции."
                     : "Трек и плейлист будут удалены из Яндекс Музыки.";
        r.addText(7, bx, py + 20.f, header, 19.f, rgba(0xffffff));
        r.addText(7, bx, py + 58.f, "Плейлист", 11.5f, rgba(0x9d9997));
        r.addText(7, bx, py + 78.f, r.fitText(pl.title, 16.f, bw), 16.f, rgba(0xf2eff0));
        r.addText(7, bx, py + 112.f, r.fitText(note, 12.f, bw), 12.f, rgba(0x9d9997));
        const float bw2 = (bw - 10.f) * 0.5f;
        const Rect del{bx, py + 206.f, bw2, 44.f};
        const Rect back{bx + bw2 + 10.f, py + 206.f, bw2, 44.f};
        {
            const float h = hoverAmt(RID_PLAYLIST_MENU_CONFIRM);
            r.addShape(7, del, 22.f, mixc(rgba(0x4a2428), rgba(0x6a2f36), h),
                       mixc(rgba(0x3a1b1f), rgba(0x55262c), h), 1.f, rgba(0xff9d8e, 0.35f));
            drawCentered(r, 7, del.cx(), del.cy(), action, 13.5f, rgba(0xffb4a8));
            addRegion(RID_PLAYLIST_MENU_CONFIRM, del, CUR_HAND);
        }
        {
            const float h = hoverAmt(RID_PLAYLIST_MENU_BACK);
            r.addShape(7, back, 22.f, mixc(rgba(0x242427), rgba(0x343438), h),
                       mixc(rgba(0x1c1c1f), rgba(0x2a2a2e), h), 1.f, rgba(0xffffff, 0.10f));
            drawCentered(r, 7, back.cx(), back.cy(), "Отмена", 13.5f, rgba(0xf1edf0));
            addRegion(RID_PLAYLIST_MENU_BACK, back, CUR_HAND);
        }
    }
    r.setGlobalAlpha(1.f);
}

void App::draw(Renderer& r) {
    if (!renderer_) return;
    width_ = r.width();
    height_ = r.height();
    updateHover();
    regions_.clear();
    r.begin(now_);
    drawSidebarBg(r);
    switch (screen_) {
        case SCR_WAVE:
            r.setGlobalAlpha(pageIntro());
            drawWave(r);
            r.setGlobalAlpha(1.f);
            break;
        case SCR_COLLECTION: drawCollection(r); break;
        case SCR_LIKED: drawLiked(r); break;
        case SCR_PLAYLIST: drawPlaylist(r); break;
    }
    if (screen_ != SCR_WAVE) {
        const float intro = pageIntro();
        if (intro < 0.999f) {
            const float sw = sidebarW();
            r.addBox(2, Rect{sw, 0.f, static_cast<float>(width_) - sw, static_cast<float>(height_)},
                     rgba(0x050507, 0.42f * (1.f - intro)));
        }
    }
    drawSidebarContent(r, 2);
    if (expandedAnim_ <= 0.004f) drawSidebarPins(r);
    drawWaveSearch(r);
    if (screen_ != SCR_WAVE) drawMiniPlayer(r);
    drawUpdateButton(r);
        if (screen_ == SCR_WAVE && volumeAnim_ > 0.004f) drawVolumePopover(r);
    if (expandedAnim_ > 0.004f) drawExpandedPlayer(r);
    if (screen_ == SCR_LIKED && likedMenuOpen_) drawLikedMenu(r);
    if (settingsAnim_ > 0.004f) drawSettings(r);
    if (addDialogMode_ != 0) drawAddDialog(r);
    if (trackMenuIndex_ >= 0 || newPlaylistOpen_) drawTrackMenu(r);
    if (playlistMenuPage_ >= 0) drawPlaylistMenu(r);
    if (waveRenameOpen_) drawWaveRename(r);
    if (contextMenuKind_ != 0) drawContextMenu(r);
        if (authOverlay_) drawAuth(r);
        drawToast(r);
        if (introActive_) drawIntro(r);
        // 0% now gives the visibility that the previous scale had at 5%.
        const float minBrightness = 0.03f + 0.97f * 0.05f;
        const float brightness =
            minBrightness + (1.f - minBrightness) * (static_cast<float>(appBrightness_) / 100.f);
        if (brightness < 0.9999f) {
            r.setGlobalAlpha(1.f);
            r.addBox(10, Rect{0.f, 0.f, static_cast<float>(width_), static_cast<float>(height_)},
                     rgba(0x000000, 1.f - brightness));
        }
        r.end();
    updateHover();
}
