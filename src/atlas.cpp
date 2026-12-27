#include "atlas.h"

#include <cstring>
#include <vector>

#pragma comment(lib, "gdi32.lib")

namespace {

const uint32_t kExtra[] = {
    0x2014, 0x2013, 0x00AB, 0x00BB, 0x2026, 0x00B7, 0x2022,
    0x2019, 0x201C, 0x201D, 0x2116, 0x00A9, 0x00B0,
};

std::vector<uint32_t> glyphOrder() {
    std::vector<uint32_t> out;
    for (uint32_t cp = 32; cp <= 126; ++cp) out.push_back(cp);
    for (uint32_t cp = 0x410; cp <= 0x44F; ++cp) out.push_back(cp);
    out.push_back(0x401);
    out.push_back(0x451);
    for (uint32_t cp : kExtra) out.push_back(cp);
    return out;
}

std::vector<uint32_t> uiGlyphOrder() {
    std::vector<uint32_t> out;
    for (uint32_t cp = 32; cp <= 126; ++cp) out.push_back(cp);
    for (uint32_t cp = 0x400; cp <= 0x45F; ++cp) out.push_back(cp);
    for (uint32_t cp : kExtra) out.push_back(cp);
    return out;
}

}  // namespace

int GlyphAtlas::glyph(uint32_t cp, bool bold) const {
    if (bold && hasBold) {
        auto it = boldIndex.find(cp);
        if (it != boldIndex.end()) return it->second;
    }
    auto it = index.find(cp);
    return it == index.end() ? -1 : it->second;
}

float GlyphAtlas::advanceFor(uint32_t cp, float size, bool bold) const {
    if (!proportional) return advance(size);
    if (bold && hasBold) {
        auto bit = advanceBoldByCp.find(cp);
        if (bit != advanceBoldByCp.end()) return bit->second * size;
    }
    auto it = advanceByCp.find(cp);
    if (it == advanceByCp.end()) return advanceRatio * size;
    return it->second * size;
}

void GlyphAtlas::release() {
    if (srv) srv->Release();
    if (texture) texture->Release();
    srv = nullptr;
    texture = nullptr;
}

bool GlyphAtlas::build(ID3D11Device* device, int weight) {
    release();
    index.clear();
    const int W = cols * cellW;
    const int H = rows * cellH;
    const auto order = glyphOrder();
    if (static_cast<int>(order.size()) > cols * rows) return false;

    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = nullptr;
    if (bmp) oldBmp = SelectObject(dc, bmp);
    HFONT font = CreateFontW(-static_cast<int>(em), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Consolas");
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;

    const bool ok = bmp && bits && font;
    if (ok) {
        PatBlt(dc, 0, 0, W, H, BLACKNESS);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);

        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        SIZE sample{};
        GetTextExtentPoint32W(dc, L"M", 1, &sample);
        advanceRatio = static_cast<float>(sample.cx) / em;

        for (size_t i = 0; i < order.size(); ++i) {
            const uint32_t cp = order[i];
            index[cp] = static_cast<int>(i);
            if (cp == ' ') continue;
            wchar_t ch[2] = {static_cast<wchar_t>(cp), 0};
            SIZE sz{};
            GetTextExtentPoint32W(dc, ch, 1, &sz);
            const int col = static_cast<int>(i) % cols;
            const int row = static_cast<int>(i) / cols;
            const int x = col * cellW + (cellW - sz.cx) / 2;
            const int y = row * cellH + static_cast<int>(baseline) - tm.tmAscent;
            TextOutW(dc, x, y, ch, 1);
        }
        GdiFlush();

        std::vector<uint8_t> alpha(static_cast<size_t>(W) * H);
        const auto* px = static_cast<const uint8_t*>(bits);
        for (size_t i = 0; i < alpha.size(); ++i) {
            const uint8_t b = px[i * 4 + 0];
            const uint8_t g = px[i * 4 + 1];
            const uint8_t r = px[i * 4 + 2];
            alpha[i] = std::max({r, g, b});
        }

        D3D11_TEXTURE2D_DESC td{};
        td.Width = W;
        td.Height = H;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = alpha.data();
        init.SysMemPitch = W;
        HRESULT hr = device->CreateTexture2D(&td, &init, &texture);
        if (FAILED(hr)) {
            release();
            return false;
        }
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
        sd.Format = DXGI_FORMAT_R8_UNORM;
        sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        sd.Texture2D.MipLevels = 1;
        hr = device->CreateShaderResourceView(texture, &sd, &srv);
        if (FAILED(hr)) {
            release();
            return false;
        }
    }

    if (oldFont) SelectObject(dc, oldFont);
    if (font) DeleteObject(font);
    if (oldBmp) SelectObject(dc, oldBmp);
    if (bmp) DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok && srv != nullptr;
}

bool GlyphAtlas::buildUi(ID3D11Device* device, const std::wstring& fontPath,
                         const std::wstring& boldFontPath, const wchar_t* face) {
    release();
    index.clear();
    advanceByCp.clear();
    boldIndex.clear();
    advanceBoldByCp.clear();
    hasBold = false;
    proportional = false;
    cols = 16;
    const int baseRows = 13;
    const bool wantBold = !boldFontPath.empty();
    rows = wantBold ? baseRows * 2 : baseRows;
    cellW = 96;
    cellH = 86;
    em = 64.f;
    baseline = 66.f;
    const int W = cols * cellW;
    const int H = rows * cellH;
    const auto order = uiGlyphOrder();
    if (static_cast<int>(order.size()) > cols * rows) return false;
    if (AddFontResourceExW(fontPath.c_str(), FR_PRIVATE, nullptr) == 0) return false;

    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = nullptr;
    if (bmp) oldBmp = SelectObject(dc, bmp);
    HFONT font = CreateFontW(-static_cast<int>(em), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
    const bool ok = bmp && bits && font;
    if (ok) {
        PatBlt(dc, 0, 0, W, H, BLACKNESS);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        SIZE sample{};
        GetTextExtentPoint32W(dc, L"0", 1, &sample);
        advanceRatio = static_cast<float>(sample.cx) / em;

        for (size_t i = 0; i < order.size(); ++i) {
            const uint32_t cp = order[i];
            index[cp] = static_cast<int>(i);
            wchar_t ch[2] = {static_cast<wchar_t>(cp), 0};
            SIZE sz{};
            GetTextExtentPoint32W(dc, ch, 1, &sz);
            advanceByCp[cp] = static_cast<float>(sz.cx) / em;
            if (cp == ' ') continue;
            const int col = static_cast<int>(i) % cols;
            const int row = static_cast<int>(i) / cols;
            const int x = col * cellW + 4;
            const int y = row * cellH + static_cast<int>(baseline) - tm.tmAscent;
            TextOutW(dc, x, y, ch, 1);
        }
        if (wantBold && AddFontResourceExW(boldFontPath.c_str(), FR_PRIVATE, nullptr) != 0) {
            HFONT boldFont = CreateFontW(-static_cast<int>(em), 0, 0, 0, FW_BOLD, FALSE, FALSE,
                                         FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                         DEFAULT_PITCH | FF_DONTCARE, face);
            if (boldFont) {
                HGDIOBJ prevFont = SelectObject(dc, boldFont);
                TEXTMETRICW btm{};
                GetTextMetricsW(dc, &btm);
                const int offset = baseRows * cols;
                for (size_t i = 0; i < order.size(); ++i) {
                    const uint32_t cp = order[i];
                    const int cell = offset + static_cast<int>(i);
                    boldIndex[cp] = cell;
                    wchar_t ch[2] = {static_cast<wchar_t>(cp), 0};
                    SIZE sz{};
                    GetTextExtentPoint32W(dc, ch, 1, &sz);
                    advanceBoldByCp[cp] = static_cast<float>(sz.cx) / em;
                    if (cp == ' ') continue;
                    const int col = cell % cols;
                    const int row = cell / cols;
                    const int x = col * cellW + 4;
                    const int y = row * cellH + static_cast<int>(baseline) - btm.tmAscent;
                    TextOutW(dc, x, y, ch, 1);
                }
                hasBold = true;
                SelectObject(dc, prevFont);
                DeleteObject(boldFont);
            }
        }
        GdiFlush();

        std::vector<uint8_t> alpha(static_cast<size_t>(W) * H);
        const auto* px = static_cast<const uint8_t*>(bits);
        for (size_t i = 0; i < alpha.size(); ++i) {
            alpha[i] = std::max({px[i * 4 + 0], px[i * 4 + 1], px[i * 4 + 2]});
        }
        D3D11_TEXTURE2D_DESC td{};
        td.Width = W;
        td.Height = H;
        td.MipLevels = 0;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        HRESULT hr = device->CreateTexture2D(&td, nullptr, &texture);
        if (SUCCEEDED(hr)) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.Format = DXGI_FORMAT_R8_UNORM;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            sd.Texture2D.MipLevels = static_cast<UINT>(-1);
            hr = device->CreateShaderResourceView(texture, &sd, &srv);
            if (SUCCEEDED(hr) && srv) {
                ID3D11DeviceContext* context = nullptr;
                device->GetImmediateContext(&context);
                if (context) {
                    context->UpdateSubresource(texture, 0, nullptr, alpha.data(), W, 0);
                    context->GenerateMips(srv);
                    context->Release();
                }
            }
        }
        if (FAILED(hr) || !srv) {
            release();
            proportional = false;
        } else {
            proportional = true;
        }
    }
    if (oldFont) SelectObject(dc, oldFont);
    if (font) DeleteObject(font);
    if (oldBmp) SelectObject(dc, oldBmp);
    if (bmp) DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return ok && srv != nullptr;
}
