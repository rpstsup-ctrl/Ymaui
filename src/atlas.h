#pragma once

#include "common.h"

#include <d3d11.h>

#include <string>
#include <unordered_map>

struct GlyphAtlas {
    ID3D11Texture2D* texture = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    int cols = 16;
    int rows = 11;
    int cellW = 44;
    int cellH = 64;
    float em = 44.f;
    float baseline = 50.f;
    float advanceRatio = 0.55f;
    bool proportional = false;
    bool hasBold = false;
    std::unordered_map<uint32_t, int> index;
    std::unordered_map<uint32_t, float> advanceByCp;
    std::unordered_map<uint32_t, int> boldIndex;
    std::unordered_map<uint32_t, float> advanceBoldByCp;

    bool build(ID3D11Device* device, int weight);
    bool buildUi(ID3D11Device* device, const std::wstring& fontPath, const std::wstring& boldFontPath,
                 const wchar_t* face);
    void release();
    int glyph(uint32_t cp, bool bold = false) const;
    float advance(float size) const { return advanceRatio * size; }
    float advanceFor(uint32_t cp, float size, bool bold = false) const;
};
