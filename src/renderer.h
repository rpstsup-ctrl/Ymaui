#pragma once

#include "atlas.h"
#include "common.h"
#include "data.h"

#include <d3d11.h>
#include <dxgi.h>

#include <string>
#include <vector>

class Renderer {
public:
    Renderer();
    ~Renderer();

    bool init(HWND hwnd, int width, int height, const std::string& assetDir = {});
    void shutdown();
    void suspend();
    bool resume();
    bool suspended() const { return suspended_; }
    bool resize(int width, int height);
    int width() const { return width_; }
    int height() const { return height_; }
    const std::string& error() const { return error_; }
    void setGlobalAlpha(float alpha);

    void begin(double time);
    void addShape(int layer, Rect r, float radius, Col top, Col bottom, float border = 0.f,
                  Col borderCol = Col{0.f, 0.f, 0.f, 0.f});
    void addBox(int layer, Rect r, Col color, float radius = 0.f);
    void addOutline(int layer, Rect r, float radius, Col color, float thickness = 1.2f);
    float textWidth(const std::string& text, float size, bool bold = false) const;
    std::string fitText(const std::string& text, float size, float maxWidth, bool bold = false) const;
    bool hasBoldUi() const { return atlas_.hasBold; }
    std::string fitBoldText(const std::string& text, float size, float maxWidth) const {
        return fitText(text, size, maxWidth, true);
    }
    void addText(int layer, float x, float yTop, const std::string& text, float size, Col color,
                 int align = 0, float alpha = 1.f, bool bold = false);
    void addTextClipped(int layer, float x, float yTop, float maxWidth, const std::string& text,
                        float size, Col color, int align = 0, float alpha = 1.f);
    void artAura(int layer, Rect rect, double time, float alpha, float pulse, float pointerX,
                 float pointerY, const Palette& pal, float activity, float wallTime, float beat,
                 float intro = 2.f);
    void artTitle(int layer, Rect rect, double time, float alpha, float pulse, const Palette& pal,
                  float activity = 1.f);
    void artCover(int layer, Rect rect, int kind, const Palette& pal, double time, float radius,
                  float reveal = 1.f, float alpha = 1.f, float seed = 0.f);
    void artOrb(int layer, Rect rect, int moodIndex, double time, float alpha = 1.f);
    bool loadCoverImage(int slot, const std::string& path, int maxDim = 256);
    bool hasCoverImage(int slot) const;
    Col coverAverageColor(int slot) const;
    bool popEvictedCoverSlot(int& slot);
    void addImage(int layer, Rect rect, int slot, float radius, float reveal = 1.f,
                  float alpha = 1.f);
    void addFill(int layer, Rect rect, float radius, float fraction, Col top, Col bottom,
                 float alpha = 1.f);
    void addIcon(int layer, Rect rect, int slot, Col tint, float alpha = 1.f);
    void addBackdropBlur(int layer, Rect rect, float radius, float alpha = 1.f);
    void setClip(int layer, Rect rect);
    void updateTitleMask(int w, int h);
    bool end();

private:
    struct ShapeVertex {
        float x, y;
        float lx, ly;
        float hx, hy;
        float radius, border;
        float c1[4];
        float c2[4];
        float cb[4];
    };
    struct GlyphVertex {
        float x, y, u, v;
        float c[4];
    };
    struct ArtDraw {
        int shader = 0;
        int kind = 0;
        Rect rect;
        Palette pal;
        float time = 0.f;
        float reveal = 1.f;
        float alpha = 1.f;
        float pulse = 0.f;
        float activity = 1.f;
        float beat = 0.f;
        float radius = 0.f;
        float pass = 0.f;
        float pointerX = 0.f;
        float pointerY = 0.f;
        float cellScale = 1.f;
        float seed = 0.f;
        float auraIntro = 2.f;
        int imageSlot = 0;
    };
    struct Layer {
        std::vector<ShapeVertex> shapes;
        std::vector<GlyphVertex> glyphs;
        std::vector<ArtDraw> arts;
    };
    struct BackdropRequest {
        Rect rect;
        float radius = 0.f;
        float alpha = 1.f;
    };

    bool createDeviceAndSwap(HWND hwnd, int width, int height);
    bool createResources();
    void releaseResources();
    bool createTargets();
    bool createPipelines();
    bool createBuffers();
    void releaseTargets();
    bool compile(const char* source, const char* entry, const char* target, ID3DBlob** blob);
    bool makeVertexShader(const char* source, const char* entry, const D3D11_INPUT_ELEMENT_DESC* desc,
                          UINT count, ID3D11VertexShader** vs, ID3D11InputLayout** layout);
    bool makePixelShader(const char* source, const char* entry, ID3D11PixelShader** ps);
    bool ensureDynamic(ID3D11Buffer** buffer, size_t& capacity, size_t needed);
    void emitShape(int layer, Rect r, float radius, Col top, Col bottom, float border, Col bc);
    void drawArt(const ArtDraw& a);
    void applyBackdrop(int layer);
    bool buildTitleMaskTexture(int w, int h);

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool suspended_ = true;
    double frameTime_ = 0.0;
    float globalAlpha_ = 1.f;
    std::string error_;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swap_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;

    ID3D11VertexShader* vsShape_ = nullptr;
    ID3D11PixelShader* psShape_ = nullptr;
    ID3D11VertexShader* vsGlyph_ = nullptr;
    ID3D11PixelShader* psGlyph_ = nullptr;
    ID3D11VertexShader* vsArt_ = nullptr;
    ID3D11PixelShader* psAura_ = nullptr;
    ID3D11PixelShader* psTitle_ = nullptr;
    ID3D11PixelShader* psCover_ = nullptr;
    ID3D11PixelShader* psImage_ = nullptr;
    ID3D11PixelShader* psFill_ = nullptr;
    ID3D11PixelShader* psBlurDown_ = nullptr;
    ID3D11PixelShader* psBlur_ = nullptr;
    ID3D11PixelShader* psBackdropUp_ = nullptr;
    ID3D11PixelShader* psBackdrop_ = nullptr;
    ID3D11InputLayout* layoutShape_ = nullptr;
    ID3D11InputLayout* layoutGlyph_ = nullptr;

    ID3D11BlendState* blendPremul_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11RasterizerState* rasterClip_ = nullptr;
    ID3D11SamplerState* sampler_ = nullptr;
    ID3D11Buffer* frameCB_ = nullptr;
    ID3D11Buffer* artCB_ = nullptr;
    ID3D11Texture2D* titleTex_ = nullptr;
    ID3D11ShaderResourceView* titleSrv_ = nullptr;
    ID3D11Texture2D* dummyTex_ = nullptr;
    ID3D11ShaderResourceView* dummySrv_ = nullptr;
    ID3D11ShaderResourceView* backbufferSrv_ = nullptr;
    ID3D11Texture2D* backdropCopyTex_ = nullptr;
    ID3D11ShaderResourceView* backdropCopySrv_ = nullptr;
    ID3D11Texture2D* backdropTexA_ = nullptr;
    ID3D11Texture2D* backdropTexB_ = nullptr;
    ID3D11Texture2D* backdropTexC_ = nullptr;
    ID3D11RenderTargetView* backdropRtvA_ = nullptr;
    ID3D11RenderTargetView* backdropRtvB_ = nullptr;
    ID3D11RenderTargetView* backdropRtvC_ = nullptr;
    ID3D11ShaderResourceView* backdropSrvA_ = nullptr;
    ID3D11ShaderResourceView* backdropSrvB_ = nullptr;
    ID3D11ShaderResourceView* backdropSrvC_ = nullptr;
    bool backdropOk_ = false;
    bool backdropDirect_ = false;
    UINT backdropW_ = 1;
    UINT backdropH_ = 1;
    UINT backdropHalfW_ = 1;
    UINT backdropHalfH_ = 1;
    int titleMaskW_ = 0;
    int titleMaskH_ = 0;

    GlyphAtlas atlas_;
    GlyphAtlas artAtlas_;
    std::string assetDir_;

    ID3D11Buffer* shapeVB_ = nullptr;
    size_t shapeCap_ = 0;
    ID3D11Buffer* glyphVB_ = nullptr;
    size_t glyphCap_ = 0;

    static constexpr int kLayers = 11;
    static constexpr int kCoverSlots = 4096;
    static constexpr int kTrackCoverSlots = 3800;
    static constexpr int kCoverCacheLimit = 64;
    void touchCoverSlot(int slot);
    ID3D11ShaderResourceView* coverSrv_[kCoverSlots]{};
    Col coverAverage_[kCoverSlots]{};
    std::vector<int> coverLru_;
    std::vector<int> evictedCoverSlots_;
    Layer layers_[kLayers];
    std::vector<ShapeVertex> shapeBatch_;
    std::vector<GlyphVertex> glyphBatch_;
    std::vector<BackdropRequest> backdropReqs_[kLayers];
    size_t shapeStart_[kLayers]{};
    size_t shapeCount_[kLayers]{};
    size_t glyphStart_[kLayers]{};
    size_t glyphCount_[kLayers]{};
    Rect layerClip_[kLayers]{};
    bool layerClipOn_[kLayers]{};
};
