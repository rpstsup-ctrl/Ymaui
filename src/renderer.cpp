#include "renderer.h"

#include "shaders.h"
#include "stb_image.h"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <iterator>
#include <vector>

namespace {

struct alignas(16) FrameCB {
    float view[4];
};

struct alignas(16) ArtCB {
    float rect[4];
    float p0[4];
    float p1[4];
    float p2[4];
    float pal0[4];
    float pal1[4];
    float pal2[4];
    float pal3[4];
    float view[4];
};

void copyColor(float* dst, Col c) {
    dst[0] = c.r;
    dst[1] = c.g;
    dst[2] = c.b;
    dst[3] = c.a;
}

std::wstring widenUtf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string artSource(const char* ps) {
    return std::string(kArtCommon) + ps;
}

}  // namespace

Renderer::Renderer() = default;
Renderer::~Renderer() { shutdown(); }

bool Renderer::compile(const char* source, const char* entry, const char* target, ID3DBlob** blob) {
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry, target,
                            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob, &errors);
    if (FAILED(hr)) {
        if (errors) {
            error_ = std::string("Shader compile error (") + entry + "): " +
                     static_cast<const char*>(errors->GetBufferPointer());
            errors->Release();
        } else {
            error_ = std::string("Shader compile failed: ") + entry;
        }
        std::fprintf(stderr, "%s\n", error_.c_str());
        return false;
    }
    if (errors) errors->Release();
    return true;
}

bool Renderer::makeVertexShader(const char* source, const char* entry,
                                const D3D11_INPUT_ELEMENT_DESC* desc, UINT count,
                                ID3D11VertexShader** vs, ID3D11InputLayout** layout) {
    ID3DBlob* blob = nullptr;
    if (!compile(source, entry, "vs_5_0", &blob)) return false;
    HRESULT hr = device_->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, vs);
    if (SUCCEEDED(hr) && layout && desc) {
        hr = device_->CreateInputLayout(desc, count, blob->GetBufferPointer(), blob->GetBufferSize(), layout);
    }
    blob->Release();
    if (FAILED(hr)) error_ = "CreateVertexShader failed";
    return SUCCEEDED(hr);
}

bool Renderer::makePixelShader(const char* source, const char* entry, ID3D11PixelShader** ps) {
    ID3DBlob* blob = nullptr;
    if (!compile(source, entry, "ps_5_0", &blob)) return false;
    HRESULT hr = device_->CreatePixelShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, ps);
    blob->Release();
    if (FAILED(hr)) error_ = "CreatePixelShader failed";
    return SUCCEEDED(hr);
}

bool Renderer::createPipelines() {
    D3D11_INPUT_ELEMENT_DESC sd[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, x)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, lx)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, hx)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, radius)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 3, DXGI_FORMAT_R32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, border)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, c1)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, c2)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(ShapeVertex, cb)), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (!makeVertexShader(kShapeVS, "main", sd, static_cast<UINT>(sizeof(sd) / sizeof(sd[0])), &vsShape_, &layoutShape_))
        return false;
    if (!makePixelShader(kShapePS, "main", &psShape_)) return false;

    D3D11_INPUT_ELEMENT_DESC gd[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, static_cast<UINT>(offsetof(GlyphVertex, x)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, static_cast<UINT>(offsetof(GlyphVertex, u)), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(GlyphVertex, c)), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (!makeVertexShader(kGlyphVS, "main", gd, static_cast<UINT>(sizeof(gd) / sizeof(gd[0])), &vsGlyph_, &layoutGlyph_))
        return false;
    if (!makePixelShader(kGlyphPS, "main", &psGlyph_)) return false;

    std::string artVS = kArtVS;
    if (!makeVertexShader(artVS.c_str(), "main", nullptr, 0, &vsArt_, nullptr)) return false;
    std::string aura = artSource(kAuraPS);
    std::string title = artSource(kTitlePS);
    std::string cover = std::string(kArtCommon) + kCoverPS;
    std::string image = std::string(kArtCommon) + kImagePS;
    std::string fill = std::string(kArtCommon) + kFillPS;
    if (!makePixelShader(aura.c_str(), "main", &psAura_)) return false;
    if (!makePixelShader(title.c_str(), "main", &psTitle_)) return false;
    if (!makePixelShader(cover.c_str(), "main", &psCover_)) return false;
    if (!makePixelShader(image.c_str(), "main", &psImage_)) return false;
    if (!makePixelShader(fill.c_str(), "main", &psFill_)) return false;
    if (!makePixelShader(kBackdropDownPS, "main", &psBlurDown_)) return false;
    if (!makePixelShader(kBackdropBlurPS, "main", &psBlur_)) return false;
    if (!makePixelShader(kBackdropUpPS, "main", &psBackdropUp_)) return false;
    if (!makePixelShader(kBackdropTintPS, "main", &psBackdrop_)) return false;
    return true;
}

bool Renderer::createBuffers() {
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = sizeof(FrameCB);
    cb.Usage = D3D11_USAGE_DYNAMIC;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&cb, nullptr, &frameCB_))) return false;
    cb.ByteWidth = (sizeof(ArtCB) + 15) & ~15u;
    if (FAILED(device_->CreateBuffer(&cb, nullptr, &artCB_))) return false;

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samp.MinLOD = 0.f;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device_->CreateSamplerState(&samp, &sampler_))) return false;

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device_->CreateBlendState(&bd, &blendPremul_))) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = FALSE;
    rd.MultisampleEnable = FALSE;
    rd.AntialiasedLineEnable = FALSE;
    if (FAILED(device_->CreateRasterizerState(&rd, &raster_))) return false;
    rd.ScissorEnable = TRUE;
    if (FAILED(device_->CreateRasterizerState(&rd, &rasterClip_))) return false;

    // 1x1 transparent placeholder for the title mask before the first draw.
    uint8_t zero = 0;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = 1;
    td.Height = 1;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = &zero;
    init.SysMemPitch = 1;
    if (FAILED(device_->CreateTexture2D(&td, &init, &dummyTex_))) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = DXGI_FORMAT_R8_UNORM;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    if (FAILED(device_->CreateShaderResourceView(dummyTex_, &sv, &dummySrv_))) return false;
    return true;
}

bool Renderer::createDeviceAndSwap(HWND hwnd, int width, int height) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = static_cast<UINT>(std::max(1, width));
    sd.BufferDesc.Height = static_cast<UINT>(std::max(1, height));
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                  D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    auto releaseSwap = [&]() {
        if (swap_) swap_->Release();
        if (device_) device_->Release();
        if (context_) context_->Release();
        swap_ = nullptr;
        device_ = nullptr;
        context_ = nullptr;
    };
    auto tryCreate = [&](UINT usage) {
        sd.BufferUsage = usage;
        D3D_FEATURE_LEVEL got{};
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
            static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &sd, &swap_, &device_, &got,
            &context_);
        if (FAILED(hr)) {
            releaseSwap();
            got = D3D_FEATURE_LEVEL_10_0;
            hr = D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels,
                static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &sd, &swap_, &device_, &got,
                &context_);
            if (FAILED(hr)) releaseSwap();
        }
        return hr;
    };
    // Sampling the backbuffer directly avoids a full-resolution copy for the
    // backdrop blur. Some drivers do not expose an SRV for a swap-chain
    // buffer; in that case fall back to a render target without that usage and
    // a private copy in createTargets.
    HRESULT hr = tryCreate(DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT);
    if (FAILED(hr)) hr = tryCreate(DXGI_USAGE_RENDER_TARGET_OUTPUT);
    if (FAILED(hr)) {
        error_ = "D3D11CreateDeviceAndSwapChain failed";
        return false;
    }
    return true;
}

bool Renderer::createTargets() {
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = swap_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back));
    if (FAILED(hr) || !back) return false;
    D3D11_TEXTURE2D_DESC backDesc{};
    back->GetDesc(&backDesc);
    hr = device_->CreateRenderTargetView(back, nullptr, &rtv_);
    ID3D11ShaderResourceView* backSrv = nullptr;
    if (SUCCEEDED(hr)) {
        if (FAILED(device_->CreateShaderResourceView(back, nullptr, &backSrv))) backSrv = nullptr;
    }
    back->Release();
    if (FAILED(hr)) return false;
    backbufferSrv_ = backSrv;
    backdropOk_ = false;
    backdropDirect_ = backbufferSrv_ != nullptr;
    if (!backdropDirect_) {
        D3D11_TEXTURE2D_DESC copyDesc = backDesc;
        copyDesc.Usage = D3D11_USAGE_DEFAULT;
        copyDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        copyDesc.CPUAccessFlags = 0;
        copyDesc.MiscFlags = 0;
        copyDesc.MipLevels = 1;
        copyDesc.ArraySize = 1;
        if (SUCCEEDED(device_->CreateTexture2D(&copyDesc, nullptr, &backdropCopyTex_))) {
            if (FAILED(device_->CreateShaderResourceView(backdropCopyTex_, nullptr,
                                                          &backdropCopySrv_))) {
                backdropCopySrv_ = nullptr;
            }
        }
    }
    backdropW_ = (backDesc.Width + 3u) / 4u;
    backdropH_ = (backDesc.Height + 3u) / 4u;
    backdropHalfW_ = (backDesc.Width + 1u) / 2u;
    backdropHalfH_ = (backDesc.Height + 1u) / 2u;
    if (backdropW_ < 1) backdropW_ = 1;
    if (backdropH_ < 1) backdropH_ = 1;
    if (backdropHalfW_ < 1) backdropHalfW_ = 1;
    if (backdropHalfH_ < 1) backdropHalfH_ = 1;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = backdropW_;
    desc.Height = backdropH_;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = backDesc.Format;
    desc.SampleDesc = backDesc.SampleDesc;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* textures[2] = {nullptr, nullptr};
    ID3D11RenderTargetView* rtvs[2] = {nullptr, nullptr};
    ID3D11ShaderResourceView* srvs[2] = {nullptr, nullptr};
    bool ok = true;
    for (int i = 0; i < 2 && ok; ++i) {
        ok = SUCCEEDED(device_->CreateTexture2D(&desc, nullptr, &textures[i])) &&
             SUCCEEDED(device_->CreateRenderTargetView(textures[i], nullptr, &rtvs[i])) &&
             SUCCEEDED(device_->CreateShaderResourceView(textures[i], nullptr, &srvs[i]));
    }
    D3D11_TEXTURE2D_DESC halfDesc = desc;
    halfDesc.Width = backdropHalfW_;
    halfDesc.Height = backdropHalfH_;
    ID3D11Texture2D* halfTex = nullptr;
    ID3D11RenderTargetView* halfRtv = nullptr;
    ID3D11ShaderResourceView* halfSrv = nullptr;
    const bool halfOk =
        SUCCEEDED(device_->CreateTexture2D(&halfDesc, nullptr, &halfTex)) &&
        SUCCEEDED(device_->CreateRenderTargetView(halfTex, nullptr, &halfRtv)) &&
        SUCCEEDED(device_->CreateShaderResourceView(halfTex, nullptr, &halfSrv));
    if (ok && halfOk && (backdropDirect_ || backdropCopySrv_)) {
        backdropTexA_ = textures[0];
        backdropTexB_ = textures[1];
        backdropTexC_ = halfTex;
        backdropRtvA_ = rtvs[0];
        backdropRtvB_ = rtvs[1];
        backdropRtvC_ = halfRtv;
        backdropSrvA_ = srvs[0];
        backdropSrvB_ = srvs[1];
        backdropSrvC_ = halfSrv;
        backdropOk_ = true;
    } else {
        for (int i = 0; i < 2; ++i) {
            if (srvs[i]) srvs[i]->Release();
            if (rtvs[i]) rtvs[i]->Release();
            if (textures[i]) textures[i]->Release();
        }
        if (halfSrv) halfSrv->Release();
        if (halfRtv) halfRtv->Release();
        if (halfTex) halfTex->Release();
    }
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[blur] direct=%d size=%ux%u\n", backdropDirect_ ? 1 : 0, backdropW_,
                 backdropH_);
#endif
    return true;
}

void Renderer::releaseTargets() {
    auto rel = [](auto*& p) {
        if (p) p->Release();
        p = nullptr;
    };
    rel(rtv_);
    rel(backbufferSrv_);
    rel(backdropCopySrv_);
    rel(backdropCopyTex_);
    rel(backdropSrvA_);
    rel(backdropSrvB_);
    rel(backdropSrvC_);
    rel(backdropRtvA_);
    rel(backdropRtvB_);
    rel(backdropRtvC_);
    rel(backdropTexA_);
    rel(backdropTexB_);
    rel(backdropTexC_);
    backdropOk_ = false;
    backdropDirect_ = false;
    backdropW_ = 1;
    backdropH_ = 1;
    backdropHalfW_ = 1;
    backdropHalfH_ = 1;
}

bool Renderer::init(HWND hwnd, int width, int height, const std::string& assetDir) {
    hwnd_ = hwnd;
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    assetDir_ = assetDir;
    if (!assetDir_.empty() && assetDir_.back() != '/' && assetDir_.back() != '\\') assetDir_.push_back('/');
    for (auto& layer : layers_) {
        layer.shapes.reserve(256);
        layer.glyphs.reserve(512);
        layer.arts.reserve(8);
    }
    shapeBatch_.reserve(4096);
    glyphBatch_.reserve(16384);
    error_.clear();
    if (!createResources()) {
        releaseResources();
        return false;
    }
    suspended_ = false;
    return true;
}

bool Renderer::createResources() {
    if (!createDeviceAndSwap(hwnd_, width_, height_)) return false;
    if (!createTargets()) return false;
    // Proportional UI typeface (Yandex Music's YS Text); the fixed-grid Consolas
    // atlas is kept only for the shader-rendered ASCII art.
    AddFontResourceExW(widenUtf8(assetDir_ + "assets/fonts/YSMusic-HeadlineBold.ttf").c_str(), FR_PRIVATE,
                       nullptr);
    if (!atlas_.buildUi(device_, widenUtf8(assetDir_ + "assets/fonts/YSText-Medium.ttf"),
                        widenUtf8(assetDir_ + "assets/fonts/YSText-Bold.ttf"), L"YS Text")) {
        if (!atlas_.build(device_, FW_BOLD)) {
            error_ = "Could not create the glyph atlas";
            return false;
        }
    }
    if (!artAtlas_.build(device_, FW_BOLD)) {
        error_ = "Could not create the glyph atlas";
        return false;
    }
    if (!createPipelines()) return false;
    if (!createBuffers()) return false;
    return true;
}

void Renderer::suspend() {
    if (suspended_) return;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[renderer] suspend\n");
#endif
    releaseResources();
    suspended_ = true;
}

bool Renderer::resume() {
    if (!suspended_) return true;
    if (!hwnd_) {
        error_ = "Renderer was not initialized";
        return false;
    }
    // The window may have been resized while it was hidden; a minimized window
    // reports an empty client rect, so keep the last known size in that case.
    RECT rc{};
    if (GetClientRect(hwnd_, &rc) && rc.right > 0 && rc.bottom > 0) {
        width_ = std::max(1, static_cast<int>(rc.right));
        height_ = std::max(1, static_cast<int>(rc.bottom));
    }
    error_.clear();
    if (!createResources()) {
        releaseResources();
#ifdef YMAUI_CONSOLE
        std::fprintf(stderr, "[renderer] resume failed: %s\n", error_.c_str());
#endif
        return false;
    }
    suspended_ = false;
#ifdef YMAUI_CONSOLE
    std::fprintf(stderr, "[renderer] resumed %dx%d\n", width_, height_);
#endif
    return true;
}

bool Renderer::resize(int width, int height) {
    width = std::max(1, width);
    height = std::max(1, height);
    if (!swap_ || !context_ || !rtv_) {
        width_ = width;
        height_ = height;
        return false;
    }
    if (width == width_ && height == height_) return rtv_ != nullptr;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    releaseTargets();
    HRESULT hr = swap_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) return false;
    if (!createTargets()) return false;
    width_ = width;
    height_ = height;
    return true;
}

void Renderer::shutdown() {
    releaseResources();
    suspended_ = true;
}

void Renderer::releaseResources() {
    if (context_) {
        context_->ClearState();
        context_->Flush();
    }
    releaseTargets();
    atlas_.release();
    artAtlas_.release();
    auto rel = [](auto*& p) {
        if (p) p->Release();
        p = nullptr;
    };
    rel(titleTex_);
    rel(titleSrv_);
    rel(dummySrv_);
    rel(dummyTex_);
    rel(shapeVB_);
    rel(glyphVB_);
    rel(frameCB_);
    rel(artCB_);
    rel(sampler_);
    rel(rasterClip_);
    rel(raster_);
    rel(blendPremul_);
    rel(psImage_);
    rel(psBlurDown_);
    rel(psBlur_);
    rel(psBackdropUp_);
    rel(psBackdrop_);
    rel(psFill_);
    rel(psCover_);
    rel(psTitle_);
    rel(psAura_);
    rel(vsArt_);
    rel(layoutGlyph_);
    rel(layoutShape_);
    rel(psGlyph_);
    rel(vsGlyph_);
    rel(psShape_);
    rel(vsShape_);
    for (auto*& s : coverSrv_) rel(s);
    coverLru_.clear();
    evictedCoverSlots_.clear();
    rel(swap_);
    rel(context_);
    rel(device_);
    titleMaskW_ = 0;
    titleMaskH_ = 0;
    shapeCap_ = 0;
    glyphCap_ = 0;
    for (auto& layer : layers_) {
        layer.shapes.clear();
        layer.glyphs.clear();
        layer.arts.clear();
    }
    for (auto& reqs : backdropReqs_) reqs.clear();
    shapeBatch_.clear();
    glyphBatch_.clear();
    for (bool& on : layerClipOn_) on = false;
}

void Renderer::begin(double time) {
    frameTime_ = time;
    globalAlpha_ = 1.f;
    for (bool& on : layerClipOn_) on = false;
    for (auto& layer : layers_) {
        layer.shapes.clear();
        layer.glyphs.clear();
        layer.arts.clear();
    }
    for (auto& reqs : backdropReqs_) reqs.clear();
}

void Renderer::setGlobalAlpha(float alpha) {
    globalAlpha_ = std::clamp(alpha, 0.f, 1.f);
}

void Renderer::setClip(int layer, Rect rect) {
    if (layer < 0 || layer >= kLayers) return;
    layerClip_[layer] = rect;
    layerClipOn_[layer] = true;
}

void Renderer::emitShape(int layer, Rect r, float radius, Col top, Col bottom, float border, Col bc) {
    if (layer < 0 || layer >= kLayers) return;
    auto& out = layers_[layer].shapes;
    const float hx = r.w * 0.5f;
    const float hy = r.h * 0.5f;
    // Give the antialiasing room outside the nominal bounds; otherwise the
    // outer half of the edge coverage is cut off at the quad boundary.
    const float pad = 2.f;
    radius = clampf(radius, 0.f, std::min(hx, hy));
    border = clampf(border, 0.f, std::min(hx, hy));
    const float cx = r.x + hx;
    const float cy = r.y + hy;
    const float lx[4] = {-hx, hx, -hx, hx};
    const float ly[4] = {-hy, -hy, hy, hy};
    const int order[6] = {0, 1, 2, 2, 1, 3};
    for (int k : order) {
        ShapeVertex v{};
        v.lx = lx[k] < 0.f ? lx[k] - pad : lx[k] + pad;
        v.ly = ly[k] < 0.f ? ly[k] - pad : ly[k] + pad;
        v.x = cx + v.lx;
        v.y = cy + v.ly;
        v.hx = hx;
        v.hy = hy;
        v.radius = radius;
        v.border = border;
        Col c1 = top;
        Col c2 = bottom;
        Col cb = bc;
        c1.a *= globalAlpha_;
        c2.a *= globalAlpha_;
        cb.a *= globalAlpha_;
        copyColor(v.c1, c1);
        copyColor(v.c2, c2);
        copyColor(v.cb, cb);
        out.push_back(v);
    }
}

void Renderer::addShape(int layer, Rect r, float radius, Col top, Col bottom, float border, Col borderCol) {
    emitShape(layer, r, radius, top, bottom, border, borderCol);
}

void Renderer::addBox(int layer, Rect r, Col color, float radius) {
    emitShape(layer, r, radius, color, color, 0.f, Col{0.f, 0.f, 0.f, 0.f});
}

void Renderer::addOutline(int layer, Rect r, float radius, Col color, float thickness) {
    emitShape(layer, r, radius, Col{0.f, 0.f, 0.f, 0.f}, Col{0.f, 0.f, 0.f, 0.f}, thickness, color);
}

float Renderer::textWidth(const std::string& text, float size, bool bold) const {
    if (text.empty()) return 0.f;
    if (!atlas_.proportional) return static_cast<float>(utf8Count(text)) * atlas_.advance(size);
    float total = 0.f;
    size_t i = 0;
    while (i < text.size()) {
        total += atlas_.advanceFor(nextCodepoint(text, i), size, bold);
    }
    return total;
}

std::string Renderer::fitText(const std::string& text, float size, float maxWidth, bool bold) const {
    if (maxWidth <= 0.f) return {};
    if (atlas_.proportional) {
        if (textWidth(text, size, bold) <= maxWidth) return text;
        const float budget = maxWidth - atlas_.advanceFor(0x2026, size, bold);
        if (budget <= 0.f) return "…";
        std::string out;
        size_t i = 0;
        float used = 0.f;
        while (i < text.size()) {
            const size_t start = i;
            const float adv = atlas_.advanceFor(nextCodepoint(text, i), size, bold);
            if (used + adv > budget) break;
            out.append(text, start, i - start);
            used += adv;
        }
        out += "…";
        return out;
    }
    const float adv = atlas_.advance(size);
    if (adv <= 0.f) return text;
    const size_t n = utf8Count(text);
    if (static_cast<float>(n) * adv <= maxWidth) return text;
    const size_t keep = static_cast<size_t>(std::floor(maxWidth / adv));
    if (keep <= 1) return "…";
    std::string out;
    size_t i = 0;
    size_t taken = 0;
    while (i < text.size() && taken + 1 < keep) {
        const size_t before = i;
        nextCodepoint(text, i);
        out.append(text, before, i - before);
        ++taken;
    }
    out += "…";
    return out;
}

void Renderer::addText(int layer, float x, float yTop, const std::string& text, float size, Col color,
                       int align, float alpha, bool bold) {
    if (layer < 0 || layer >= kLayers || text.empty() || size <= 0.f) return;
    auto& out = layers_[layer].glyphs;
    Col c = color;
    c.a *= alpha * globalAlpha_;
    const float scale = size / atlas_.em;
    const float quadW = atlas_.cellW * scale;
    const float quadH = atlas_.cellH * scale;
    const float baselineY = yTop + 0.80f * size;
    const float top = baselineY - atlas_.baseline * scale;
    const float texW = static_cast<float>(atlas_.cols * atlas_.cellW);
    const float texH = static_cast<float>(atlas_.rows * atlas_.cellH);
    const float inset = 0.25f;
    const float total = atlas_.proportional
                            ? textWidth(text, size, bold)
                            : static_cast<float>(utf8Count(text)) * atlas_.advance(size);
    float pen = x - (align == 1 ? total * 0.5f : (align == 2 ? total : 0.f));
    size_t i = 0;
    while (i < text.size()) {
        const uint32_t cp = nextCodepoint(text, i);
        const float adv = atlas_.advanceFor(cp, size, bold);
        if (cp != ' ') {
            const int gi = atlas_.glyph(cp, bold);
            if (gi >= 0) {
                const int col = gi % atlas_.cols;
                const int row = gi / atlas_.cols;
                const float u0 = (col * atlas_.cellW + inset) / texW;
                const float u1 = ((col + 1) * atlas_.cellW - inset) / texW;
                const float v0 = (row * atlas_.cellH + inset) / texH;
                const float v1 = ((row + 1) * atlas_.cellH - inset) / texH;
                const float l = atlas_.proportional ? pen : pen + adv * 0.5f - quadW * 0.5f;
                const float r = l + quadW;
                const float b = top + quadH;
                const float px[4] = {l, r, l, r};
                const float py[4] = {top, top, b, b};
                const float uu[4] = {u0, u1, u0, u1};
                const float vv[4] = {v0, v0, v1, v1};
                const int order[6] = {0, 1, 2, 2, 1, 3};
                for (int k : order) {
                    GlyphVertex v{};
                    v.x = px[k];
                    v.y = py[k];
                    v.u = uu[k];
                    v.v = vv[k];
                    v.c[0] = c.r;
                    v.c[1] = c.g;
                    v.c[2] = c.b;
                    v.c[3] = c.a;
                    out.push_back(v);
                }
            }
        }
        pen += adv;
    }
}

void Renderer::addTextClipped(int layer, float x, float yTop, float maxWidth, const std::string& text,
                              float size, Col color, int align, float alpha) {
    const std::string fitted = fitText(text, size, maxWidth);
    float xx = x;
    if (align == 1) {
        // When clipped/centred, use the measured width of the fitted string directly.
        xx = x - textWidth(fitted, size) * 0.5f;
        addText(layer, xx, yTop, fitted, size, color, 0, alpha);
    } else if (align == 2) {
        xx = x - textWidth(fitted, size);
        addText(layer, xx, yTop, fitted, size, color, 0, alpha);
    } else {
        addText(layer, x, yTop, fitted, size, color, 0, alpha);
    }
}

void Renderer::artAura(int layer, Rect rect, double time, float alpha, float pulse, float pointerX,
                       float pointerY, const Palette& pal, float activity, float wallTime,
                       float beat, float intro) {
    if (layer < 0 || layer >= kLayers) return;
    alpha *= globalAlpha_;
    ArtDraw back;
    back.shader = 0;
    back.rect = rect;
    back.time = static_cast<float>(std::fmod(time * 0.82, 3600.0));
    back.alpha = alpha * 0.92f;
    back.pass = 0.f;
    back.pointerX = pointerX;
    back.pointerY = pointerY;
    back.cellScale = 1.f;
    back.pal = pal;
    back.activity = activity;
    back.beat = beat;
    back.seed = static_cast<float>(std::fmod(wallTime, 3600.0));
    back.auraIntro = intro;
    ArtDraw front = back;
    front.time = static_cast<float>(std::fmod(time, 3600.0));
    front.alpha = alpha;
    front.pulse = pulse;
    front.pass = 1.f;
    layers_[layer].arts.push_back(back);
    layers_[layer].arts.push_back(front);
}

void Renderer::artTitle(int layer, Rect rect, double time, float alpha, float pulse,
                        const Palette& pal, float activity) {
    if (layer < 0 || layer >= kLayers) return;
    alpha *= globalAlpha_;
    ArtDraw a;
    a.shader = 1;
    a.rect = rect;
    a.time = static_cast<float>(std::fmod(time, 3600.0));
    a.alpha = alpha;
    a.pulse = pulse;
    a.activity = activity;
    a.pal = pal;
    layers_[layer].arts.push_back(a);
}

void Renderer::artCover(int layer, Rect rect, int kind, const Palette& pal, double time, float radius,
                        float reveal, float alpha, float seed) {
    if (layer < 0 || layer >= kLayers) return;
    alpha *= globalAlpha_;
    ArtDraw a;
    a.shader = 2;
    a.kind = kind;
    a.rect = rect;
    a.pal = pal;
    a.time = static_cast<float>(std::fmod(time, 3600.0));
    a.reveal = reveal;
    a.alpha = alpha;
    a.radius = radius;
    a.seed = seed;
    layers_[layer].arts.push_back(a);
}

void Renderer::artOrb(int layer, Rect rect, int moodIndex, double time, float alpha) {
    artCover(layer, rect, ART_ORB, moodPalette(moodIndex), time, 0.f, 1.f, alpha,
             static_cast<float>(moodIndex) * 3.17f);
}

bool Renderer::hasCoverImage(int slot) const {
    return slot >= 0 && slot < kCoverSlots && coverSrv_[slot] != nullptr;
}

Col Renderer::coverAverageColor(int slot) const {
    if (slot < 0 || slot >= kCoverSlots) return Col{};
    return coverAverage_[slot];
}

bool Renderer::popEvictedCoverSlot(int& slot) {
    if (evictedCoverSlots_.empty()) return false;
    slot = evictedCoverSlots_.back();
    evictedCoverSlots_.pop_back();
    return true;
}

void Renderer::touchCoverSlot(int slot) {
    if (slot < 0 || slot >= kTrackCoverSlots || !coverSrv_[slot]) return;
    const auto it = std::find(coverLru_.begin(), coverLru_.end(), slot);
    if (it != coverLru_.end()) coverLru_.erase(it);
    coverLru_.push_back(slot);
}

bool Renderer::loadCoverImage(int slot, const std::string& path, int maxDim) {
    if (slot < 0 || slot >= kCoverSlots || !device_ || !context_) return false;
    int w = 0, h = 0, comp = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        return false;
    }
    std::vector<unsigned char> scaled;
    int tw = w;
    int th = h;
    if (maxDim > 0 && (w > maxDim || h > maxDim)) {
        const float scale = static_cast<float>(maxDim) / static_cast<float>(std::max(w, h));
        tw = std::max(1, static_cast<int>(std::lround(w * scale)));
        th = std::max(1, static_cast<int>(std::lround(h * scale)));
        scaled.resize(static_cast<size_t>(tw) * static_cast<size_t>(th) * 4);
        for (int y = 0; y < th; ++y) {
            const float sy = (static_cast<float>(y) + 0.5f) * static_cast<float>(h) /
                                 static_cast<float>(th) -
                             0.5f;
            int y0 = static_cast<int>(std::floor(sy));
            float wy = sy - static_cast<float>(y0);
            if (y0 < 0) {
                y0 = 0;
                wy = 0.f;
            }
            const int y1 = std::min(y0 + 1, h - 1);
            for (int x = 0; x < tw; ++x) {
                const float sx = (static_cast<float>(x) + 0.5f) * static_cast<float>(w) /
                                     static_cast<float>(tw) -
                                 0.5f;
                int x0 = static_cast<int>(std::floor(sx));
                float wx = sx - static_cast<float>(x0);
                if (x0 < 0) {
                    x0 = 0;
                    wx = 0.f;
                }
                const int x1 = std::min(x0 + 1, w - 1);
                const size_t i00 =
                    (static_cast<size_t>(y0) * w + static_cast<size_t>(x0)) * 4;
                const size_t i10 =
                    (static_cast<size_t>(y0) * w + static_cast<size_t>(x1)) * 4;
                const size_t i01 =
                    (static_cast<size_t>(y1) * w + static_cast<size_t>(x0)) * 4;
                const size_t i11 =
                    (static_cast<size_t>(y1) * w + static_cast<size_t>(x1)) * 4;
                const size_t out = (static_cast<size_t>(y) * tw + static_cast<size_t>(x)) * 4;
                for (int c = 0; c < 4; ++c) {
                    const float top =
                        pixels[i00 + c] + (pixels[i10 + c] - pixels[i00 + c]) * wx;
                    const float bottom =
                        pixels[i01 + c] + (pixels[i11 + c] - pixels[i01 + c]) * wx;
                    scaled[out + c] = static_cast<unsigned char>(
                        std::clamp(top + (bottom - top) * wy, 0.f, 255.f) + 0.5f);
                }
            }
        }
    }
    const unsigned char* upload = scaled.empty() ? pixels : scaled.data();
    {
        double sr = 0.0, sg = 0.0, sb = 0.0, sw = 0.0;
        const int step = std::max(1, std::min(tw, th) / 32);
        for (int y = 0; y < th; y += step) {
            for (int x = 0; x < tw; x += step) {
                const unsigned char* px = upload + (static_cast<size_t>(y) * tw + x) * 4;
                const double a = px[3] / 255.0;
                sr += px[0] * a;
                sg += px[1] * a;
                sb += px[2] * a;
                sw += a;
            }
        }
        if (sw > 0.0) {
            coverAverage_[slot] =
                Col{static_cast<float>(sr / sw / 255.0), static_cast<float>(sg / sw / 255.0),
                    static_cast<float>(sb / sw / 255.0), 1.f};
        }
    }
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(tw);
    td.Height = static_cast<UINT>(th);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = device_->CreateTexture2D(&td, nullptr, &tex);
    if (FAILED(hr) || !tex) {
        std::fprintf(stderr, "cover texture create failed 0x%08lx for %s\n",
                     static_cast<unsigned long>(hr), path.c_str());
        stbi_image_free(pixels);
        return false;
    }
    context_->UpdateSubresource(tex, 0, nullptr, upload, static_cast<UINT>(tw * 4), 0);
    stbi_image_free(pixels);
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MostDetailedMip = 0;
    sv.Texture2D.MipLevels = 1;
    ID3D11ShaderResourceView* srv = nullptr;
    hr = device_->CreateShaderResourceView(tex, &sv, &srv);
    tex->Release();
    if (FAILED(hr) || !srv) return false;
    if (coverSrv_[slot]) coverSrv_[slot]->Release();
    coverSrv_[slot] = srv;
    if (slot < kTrackCoverSlots) {
        touchCoverSlot(slot);
        while (static_cast<int>(coverLru_.size()) > kCoverCacheLimit) {
            const int victim = coverLru_.front();
            coverLru_.erase(coverLru_.begin());
            if (coverSrv_[victim]) {
                coverSrv_[victim]->Release();
                coverSrv_[victim] = nullptr;
                evictedCoverSlots_.push_back(victim);
            }
        }
    }
    return true;
}

void Renderer::addImage(int layer, Rect rect, int slot, float radius, float reveal, float alpha) {
    if (layer < 0 || layer >= kLayers || !hasCoverImage(slot)) return;
    touchCoverSlot(slot);
    alpha *= globalAlpha_;
    ArtDraw a;
    a.shader = 3;
    a.rect = rect;
    a.radius = radius;
    a.reveal = reveal;
    a.alpha = alpha;
    a.imageSlot = slot;
    layers_[layer].arts.push_back(a);
}

void Renderer::addFill(int layer, Rect rect, float radius, float fraction, Col top, Col bottom,
                       float alpha) {
    if (layer < 0 || layer >= kLayers) return;
    alpha *= globalAlpha_;
    ArtDraw a;
    a.shader = 4;
    a.rect = rect;
    a.radius = radius;
    a.reveal = fraction;
    a.alpha = alpha;
    a.pal.hi = top;
    a.pal.mid = bottom;
    layers_[layer].arts.push_back(a);
}

void Renderer::addIcon(int layer, Rect rect, int slot, Col tint, float alpha) {
    if (layer < 0 || layer >= kLayers || !hasCoverImage(slot)) return;
    alpha *= globalAlpha_;
    ArtDraw a;
    a.shader = 3;
    a.rect = rect;
    a.reveal = 1.f;
    a.alpha = alpha;
    a.pass = 1.f;
    a.imageSlot = slot;
    a.pal.hi = tint;
    layers_[layer].arts.push_back(a);
}

void Renderer::addBackdropBlur(int layer, Rect rect, float radius, float alpha) {
    if (layer < 0 || layer >= kLayers) return;
    alpha *= globalAlpha_;
    if (alpha <= 0.001f || rect.w <= 0.f || rect.h <= 0.f) return;
    backdropReqs_[layer].push_back({rect, radius, alpha});
}

void Renderer::drawArt(const ArtDraw& a) {
    ArtCB cb{};
    cb.rect[0] = a.rect.x;
    cb.rect[1] = a.rect.y;
    cb.rect[2] = a.rect.w;
    cb.rect[3] = a.rect.h;
    cb.p0[0] = a.time;
    cb.p0[1] = a.reveal;
    cb.p0[2] = a.alpha;
    cb.p0[3] = a.pulse;
    cb.p1[0] = a.pass;
    cb.p1[1] = a.activity;
    cb.p1[2] = a.shader == 0 ? a.beat : static_cast<float>(a.kind);
    cb.p1[3] = a.radius;
    cb.p2[0] = a.pointerX;
    cb.p2[1] = a.pointerY;
    cb.p2[2] = a.cellScale;
    cb.p2[3] = a.seed;
    copyColor(cb.pal0, a.pal.hi);
    copyColor(cb.pal1, a.pal.mid);
    copyColor(cb.pal2, a.pal.lo);
    copyColor(cb.pal3, a.pal.bg);
    cb.view[0] = static_cast<float>(width_);
    cb.view[1] = static_cast<float>(height_);
    cb.view[2] = a.shader == 0 ? a.auraIntro : 1.f;
    cb.view[3] = 1.f;
    if (a.shader == 3) {
        cb.p0[0] = a.alpha;
        cb.p0[1] = a.reveal;
        cb.p0[2] = a.radius;
        cb.p0[3] = 0.f;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context_->Map(artCB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        context_->Unmap(artCB_, 0);
    } else {
        return;
    }
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context_->VSSetShader(vsArt_, nullptr, 0);
    ID3D11PixelShader* ps = psCover_;
    if (a.shader == 0) ps = psAura_;
    else if (a.shader == 1) ps = psTitle_;
    else if (a.shader == 3) ps = psImage_;
    else if (a.shader == 4) ps = psFill_;
    context_->PSSetShader(ps, nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, &artCB_);
    context_->PSSetConstantBuffers(0, 1, &artCB_);
    ID3D11ShaderResourceView* img = (a.shader == 3 && a.imageSlot >= 0 && a.imageSlot < kCoverSlots &&
                                     coverSrv_[a.imageSlot])
                                        ? coverSrv_[a.imageSlot]
                                        : dummySrv_;
    ID3D11ShaderResourceView* views[3] = {artAtlas_.srv, titleSrv_ ? titleSrv_ : dummySrv_, img};
    context_->PSSetShaderResources(0, 3, views);
    context_->Draw(4, 0);
}

void Renderer::applyBackdrop(int layer) {
    auto& requests = backdropReqs_[layer];
    if (requests.empty()) return;
    if (!backdropOk_ || !psBlurDown_ || !psBlur_ || !psBackdrop_) {
        requests.clear();
        return;
    }
    ID3D11Texture2D* back = nullptr;
    HRESULT hr = swap_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&back));
    if (FAILED(hr) || !back) {
        requests.clear();
        return;
    }
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView* nulls[3] = {nullptr, nullptr, nullptr};
    context_->PSSetShaderResources(0, 3, nulls);
    ID3D11ShaderResourceView* source = nullptr;
    if (backdropDirect_) {
        source = backbufferSrv_;
    } else {
        context_->CopyResource(backdropCopyTex_, back);
        source = backdropCopySrv_;
    }
    back->Release();
    if (!source) {
        requests.clear();
        return;
    }

    context_->RSSetState(raster_);
    context_->OMSetBlendState(blendPremul_, nullptr, 0xffffffff);
    context_->PSSetSamplers(0, 1, &sampler_);
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context_->VSSetShader(vsArt_, nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, &artCB_);
    context_->PSSetConstantBuffers(0, 1, &artCB_);

    // All off-screen passes render a full-target quad. The blur chain is a
    // quarter-resolution Gaussian; the first pass downsamples with a 4x4 tent,
    // then horizontal and vertical passes filter the small texture densely.
    auto drawPass = [&](ID3D11RenderTargetView* target, ID3D11ShaderResourceView* src,
                        UINT vw, UINT vh, ID3D11PixelShader* ps, float p0x, float p0y) {
        ID3D11ShaderResourceView* nullView = nullptr;
        context_->PSSetShaderResources(0, 1, &nullView);
        D3D11_VIEWPORT vp{};
        vp.Width = static_cast<float>(vw);
        vp.Height = static_cast<float>(vh);
        vp.MaxDepth = 1.f;
        context_->RSSetViewports(1, &vp);
        context_->OMSetRenderTargets(1, &target, nullptr);
        ArtCB cb{};
        cb.rect[2] = static_cast<float>(vw);
        cb.rect[3] = static_cast<float>(vh);
        cb.p0[0] = p0x;
        cb.p0[1] = p0y;
        cb.view[0] = static_cast<float>(vw);
        cb.view[1] = static_cast<float>(vh);
        cb.view[2] = 1.f;
        cb.view[3] = 1.f;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(artCB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        context_->Unmap(artCB_, 0);
        context_->PSSetShader(ps, nullptr, 0);
        context_->PSSetShaderResources(0, 1, &src);
        context_->Draw(4, 0);
    };

    drawPass(backdropRtvA_, source, backdropW_, backdropH_, psBlurDown_,
             1.f / static_cast<float>(width_), 1.f / static_cast<float>(height_));
    constexpr float kTap = 1.f;
    drawPass(backdropRtvB_, backdropSrvA_, backdropW_, backdropH_, psBlur_, kTap, 0.f);
    drawPass(backdropRtvA_, backdropSrvB_, backdropW_, backdropH_, psBlur_, 0.f, kTap);
    drawPass(backdropRtvC_, backdropSrvA_, backdropHalfW_, backdropHalfH_, psBackdropUp_, 0.f,
             0.f);

    // Composite the quarter-resolution result back onto the window through the
    // rounded panel mask. Hardware bilinear filtering performs the upsample.
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    ID3D11ShaderResourceView* nullView = nullptr;
    context_->PSSetShaderResources(0, 1, &nullView);
    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(width_);
    vp.Height = static_cast<float>(height_);
    vp.MaxDepth = 1.f;
    context_->RSSetViewports(1, &vp);
    ID3D11RenderTargetView* target = rtv_;
    context_->OMSetRenderTargets(1, &target, nullptr);
    context_->PSSetShader(psBackdrop_, nullptr, 0);
    for (const auto& req : requests) {
        ArtCB cb{};
        cb.rect[0] = req.rect.x;
        cb.rect[1] = req.rect.y;
        cb.rect[2] = req.rect.w;
        cb.rect[3] = req.rect.h;
        cb.p0[0] = req.alpha;
        cb.p0[1] = req.radius;
        cb.view[0] = static_cast<float>(width_);
        cb.view[1] = static_cast<float>(height_);
        cb.view[2] = 1.f;
        cb.view[3] = 1.f;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context_->Map(artCB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) continue;
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        context_->Unmap(artCB_, 0);
        context_->PSSetShaderResources(0, 1, &backdropSrvC_);
        context_->Draw(4, 0);
    }
    context_->PSSetShaderResources(0, 1, &nullView);
    requests.clear();
}

bool Renderer::ensureDynamic(ID3D11Buffer** buffer, size_t& capacityBytes, size_t neededBytes) {
    if (*buffer && capacityBytes >= neededBytes) return true;
    size_t newCap = std::max(neededBytes + neededBytes / 2, static_cast<size_t>(1 << 18));
    newCap = (newCap + 255) & ~static_cast<size_t>(255);
    if (*buffer) (*buffer)->Release();
    *buffer = nullptr;
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = static_cast<UINT>(newCap);
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&bd, nullptr, buffer))) return false;
    capacityBytes = newCap;
    return true;
}

bool Renderer::buildTitleMaskTexture(int w, int h) {
    w = std::clamp(w, 16, 1800);
    h = std::clamp(h, 16, 400);
    if (!device_) return false;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = nullptr;
    if (bmp) oldBmp = SelectObject(dc, bmp);
    HFONT baseFont = CreateFontW(-100, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"YS Music Headline Bold");
    HGDIOBJ oldFont = baseFont ? SelectObject(dc, baseFont) : nullptr;
    if (!bmp || !bits || !baseFont) {
        if (oldFont) SelectObject(dc, oldFont);
        if (baseFont) DeleteObject(baseFont);
        if (oldBmp) SelectObject(dc, oldBmp);
        if (bmp) DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return false;
    }
    const wchar_t* word = L"Моя волна";
    SIZE base{};
    GetTextExtentPoint32W(dc, word, static_cast<int>(wcslen(word)), &base);
    const float byW = (w * 0.97f) / (static_cast<float>(base.cx) / 100.f);
    const float byH = (h * 1.28f) / (static_cast<float>(base.cy) / 100.f);
    const int fontPx = std::max(8, static_cast<int>(std::min(byW, byH)));
    if (oldFont) SelectObject(dc, oldFont);
    DeleteObject(baseFont);
    HFONT font = CreateFontW(-fontPx, 0, 0, 0, FW_HEAVY, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"YS Music Headline Bold");
    oldFont = font ? SelectObject(dc, font) : nullptr;
    if (!font) {
        if (oldBmp) SelectObject(dc, oldBmp);
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        return false;
    }
    PatBlt(dc, 0, 0, w, h, BLACKNESS);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SIZE sz{};
    GetTextExtentPoint32W(dc, word, static_cast<int>(wcslen(word)), &sz);
    TextOutW(dc, (w - sz.cx) / 2, (h - sz.cy) / 2, word, static_cast<int>(wcslen(word)));
    GdiFlush();

    std::vector<uint8_t> alpha(static_cast<size_t>(w) * h);
    const auto* px = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < alpha.size(); ++i) {
        alpha[i] = std::max({px[i * 4 + 0], px[i * 4 + 1], px[i * 4 + 2]});
    }

    SelectObject(dc, oldFont);
    DeleteObject(font);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);

    ID3D11Texture2D* tex = nullptr;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(w);
    td.Height = static_cast<UINT>(h);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = alpha.data();
    init.SysMemPitch = static_cast<UINT>(w);
    if (FAILED(device_->CreateTexture2D(&td, &init, &tex))) return false;
    ID3D11ShaderResourceView* srv = nullptr;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = DXGI_FORMAT_R8_UNORM;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    if (FAILED(device_->CreateShaderResourceView(tex, &sv, &srv))) {
        tex->Release();
        return false;
    }
    if (titleSrv_) titleSrv_->Release();
    if (titleTex_) titleTex_->Release();
    titleTex_ = tex;
    titleSrv_ = srv;
    titleMaskW_ = w;
    titleMaskH_ = h;
    return true;
}

void Renderer::updateTitleMask(int w, int h) {
    w = std::clamp(w, 16, 1800);
    h = std::clamp(h, 16, 400);
    if (w == titleMaskW_ && h == titleMaskH_ && titleSrv_) return;
    buildTitleMaskTexture(w, h);
}

bool Renderer::end() {
    if (!context_ || !rtv_ || !swap_) return false;
    shapeBatch_.clear();
    glyphBatch_.clear();
    for (int l = 0; l < kLayers; ++l) {
        shapeStart_[l] = shapeBatch_.size();
        shapeCount_[l] = layers_[l].shapes.size();
        shapeBatch_.insert(shapeBatch_.end(), layers_[l].shapes.begin(), layers_[l].shapes.end());
        glyphStart_[l] = glyphBatch_.size();
        glyphCount_[l] = layers_[l].glyphs.size();
        glyphBatch_.insert(glyphBatch_.end(), layers_[l].glyphs.begin(), layers_[l].glyphs.end());
    }
    if (!shapeBatch_.empty() &&
        !ensureDynamic(&shapeVB_, shapeCap_, shapeBatch_.size() * sizeof(ShapeVertex)))
        return false;
    if (!glyphBatch_.empty() &&
        !ensureDynamic(&glyphVB_, glyphCap_, glyphBatch_.size() * sizeof(GlyphVertex)))
        return false;

    if (!shapeBatch_.empty()) {
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(context_->Map(shapeVB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            std::memcpy(m.pData, shapeBatch_.data(), shapeBatch_.size() * sizeof(ShapeVertex));
            context_->Unmap(shapeVB_, 0);
        }
    }
    if (!glyphBatch_.empty()) {
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(context_->Map(glyphVB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            std::memcpy(m.pData, glyphBatch_.data(), glyphBatch_.size() * sizeof(GlyphVertex));
            context_->Unmap(glyphVB_, 0);
        }
    }
    FrameCB fcb{};
    fcb.view[0] = static_cast<float>(width_);
    fcb.view[1] = static_cast<float>(height_);
    fcb.view[2] = 1.f;
    fcb.view[3] = 1.f;
    D3D11_MAPPED_SUBRESOURCE fm{};
    if (SUCCEEDED(context_->Map(frameCB_, 0, D3D11_MAP_WRITE_DISCARD, 0, &fm))) {
        std::memcpy(fm.pData, &fcb, sizeof(fcb));
        context_->Unmap(frameCB_, 0);
    }

    ID3D11RenderTargetView* rtvs[1] = {rtv_};
    context_->OMSetRenderTargets(1, rtvs, nullptr);
    const float clear[4] = {0.0196f, 0.0196f, 0.0235f, 1.f};
    context_->ClearRenderTargetView(rtv_, clear);
    D3D11_VIEWPORT vp{};
    vp.Width = static_cast<float>(width_);
    vp.Height = static_cast<float>(height_);
    vp.MaxDepth = 1.f;
    context_->RSSetViewports(1, &vp);
    context_->RSSetState(raster_);
    context_->OMSetBlendState(blendPremul_, nullptr, 0xffffffff);
    context_->OMSetDepthStencilState(nullptr, 0);
    context_->PSSetSamplers(0, 1, &sampler_);

    UINT strideS = sizeof(ShapeVertex), offsetS = 0;
    UINT strideG = sizeof(GlyphVertex), offsetG = 0;
    for (int l = 0; l < kLayers; ++l) {
        if (!backdropReqs_[l].empty()) applyBackdrop(l);
        if (layerClipOn_[l]) {
            D3D11_RECT sc;
            sc.left = std::clamp(static_cast<int>(std::floor(layerClip_[l].x)), 0, width_);
            sc.top = std::clamp(static_cast<int>(std::floor(layerClip_[l].y)), 0, height_);
            sc.right = std::clamp(static_cast<int>(std::ceil(layerClip_[l].x + layerClip_[l].w)),
                                  0, width_);
            sc.bottom = std::clamp(static_cast<int>(std::ceil(layerClip_[l].y + layerClip_[l].h)),
                                   0, height_);
            context_->RSSetState(rasterClip_);
            context_->RSSetScissorRects(1, &sc);
        } else {
            context_->RSSetState(raster_);
        }
        if (shapeCount_[l] > 0) {
            context_->IASetInputLayout(layoutShape_);
            context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context_->VSSetShader(vsShape_, nullptr, 0);
            context_->PSSetShader(psShape_, nullptr, 0);
            context_->VSSetConstantBuffers(0, 1, &frameCB_);
            context_->PSSetConstantBuffers(0, 1, &frameCB_);
            context_->IASetVertexBuffers(0, 1, &shapeVB_, &strideS, &offsetS);
            context_->Draw(static_cast<UINT>(shapeCount_[l]), static_cast<UINT>(shapeStart_[l]));
        }
        for (const auto& art : layers_[l].arts) drawArt(art);
        if (glyphCount_[l] > 0) {
            context_->IASetInputLayout(layoutGlyph_);
            context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context_->VSSetShader(vsGlyph_, nullptr, 0);
            context_->PSSetShader(psGlyph_, nullptr, 0);
            context_->VSSetConstantBuffers(0, 1, &frameCB_);
            context_->PSSetConstantBuffers(0, 1, &frameCB_);
            context_->IASetVertexBuffers(0, 1, &glyphVB_, &strideG, &offsetG);
            ID3D11ShaderResourceView* view = atlas_.srv;
            context_->PSSetShaderResources(0, 1, &view);
            context_->Draw(static_cast<UINT>(glyphCount_[l]), static_cast<UINT>(glyphStart_[l]));
        }
    }
    HRESULT hr = swap_->Present(1, 0);
    if (FAILED(hr)) {
        error_ = "Present failed";
        return false;
    }
    return true;
}
