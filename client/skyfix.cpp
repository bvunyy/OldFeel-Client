#include "skyfix.h"
#include <windows.h>
#include <wincodec.h>
#include <cmath>
#include <algorithm>
#include <cstring>

#pragma comment(lib, "windowscodecs.lib")

// ---------------- image IO (WIC) ----------------

static IWICImagingFactory* wic() {
    static IWICImagingFactory* f = nullptr;
    if (!f) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    }
    return f;
}

bool loadImage(const fs::path& p, Image& out) {
    IWICImagingFactory* f = wic();
    if (!f) return false;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = false;
    if (SUCCEEDED(f->CreateDecoderFromFilename(p.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(f->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0;
        conv->GetSize(&w, &h);
        out.w = (int)w; out.h = (int)h;
        out.px.assign((size_t)w * h, 0);
        ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, w * h * 4, reinterpret_cast<BYTE*>(out.px.data())));
    }
    if (conv) conv->Release();
    if (frame) frame->Release();
    if (dec) dec->Release();
    return ok;
}

bool savePng(const fs::path& p, const Image& img) {
    IWICImagingFactory* f = wic();
    if (!f) return false;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = false;
    if (SUCCEEDED(f->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(p.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
        SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
        SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(img.w, img.h))) {
        WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppRGBA;
        frame->SetPixelFormat(&fmt);
        if (fmt == GUID_WICPixelFormat32bppRGBA) {
            ok = SUCCEEDED(frame->WritePixels(img.h, img.w * 4, img.w * img.h * 4,
                                              reinterpret_cast<BYTE*>(const_cast<uint32_t*>(img.px.data())))) &&
                 SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
        } else {   // encoder wants another layout (e.g. BGRA): swap R and B
            std::vector<uint32_t> bgra(img.px);
            for (auto& c : bgra) c = (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) | ((c >> 16) & 0xFFu);
            ok = SUCCEEDED(frame->WritePixels(img.h, img.w * 4, img.w * img.h * 4, reinterpret_cast<BYTE*>(bgra.data()))) &&
                 SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
        }
    }
    if (frame) frame->Release();
    if (enc) enc->Release();
    if (stream) stream->Release();
    return ok;
}

// ---------------- cube geometry ----------------
// a = 2u-1 (right), b = 1-2v (up) in a face's own texel frame.

static void toLocal(int f, const FaceLayout& L, double& a, double& b) {   // texel frame -> face base frame
    if (f < 4) return;
    int t = f == 4 ? L.topRot : L.bottomRot;
    if (t & 4) a = -a;
    for (int i = 0; i < (t & 3); i++) { double na = -b, nb = a; a = na; b = nb; }
}

static void fromLocal(int f, const FaceLayout& L, double& a, double& b) {   // inverse of toLocal
    if (f < 4) return;
    int t = f == 4 ? L.topRot : L.bottomRot;
    for (int i = 0; i < (t & 3); i++) { double na = b, nb = -a; a = na; b = nb; }
    if (t & 4) a = -a;
}

void faceDir(int f, double u, double v, const FaceLayout& L, double d[3]) {
    double a = 2 * u - 1, b = 1 - 2 * v;
    toLocal(f, L, a, b);
    switch (f) {
    case 0: d[0] = a;  d[1] = b;  d[2] = -1; break;
    case 1: d[0] = 1;  d[1] = b;  d[2] = a;  break;
    case 2: d[0] = -a; d[1] = b;  d[2] = 1;  break;
    case 3: d[0] = -1; d[1] = b;  d[2] = -a; break;
    case 4: d[0] = a;  d[1] = 1;  d[2] = b;  break;   // bottom edge of the image joins the front face
    default: d[0] = a; d[1] = -1; d[2] = -b; break;   // top edge of the image joins the front face
    }
}

static int dirToFace(const double d[3], const FaceLayout& L, double& u, double& v) {
    double ax = std::fabs(d[0]), ay = std::fabs(d[1]), az = std::fabs(d[2]);
    int f; double a, b;
    if (az >= ax && az >= ay) {
        if (d[2] < 0) { f = 0; a = d[0] / az;  b = d[1] / az; }
        else          { f = 2; a = -d[0] / az; b = d[1] / az; }
    } else if (ax >= ay) {
        if (d[0] > 0) { f = 1; a = d[2] / ax;  b = d[1] / ax; }
        else          { f = 3; a = -d[2] / ax; b = d[1] / ax; }
    } else {
        if (d[1] > 0) { f = 4; a = d[0] / ay; b = d[2] / ay; }
        else          { f = 5; a = d[0] / ay; b = -d[2] / ay; }
    }
    fromLocal(f, L, a, b);
    u = (a + 1) * 0.5; v = (1 - b) * 0.5;
    return f;
}

static uint32_t texel(const Image& im, int x, int y) {
    x = x < 0 ? 0 : x >= im.w ? im.w - 1 : x;
    y = y < 0 ? 0 : y >= im.h ? im.h - 1 : y;
    return im.px[(size_t)y * im.w + x];
}

static uint32_t bilinear(const Image& im, double u, double v) {
    if (im.w == 0) return 0;
    double x = u * im.w - 0.5, y = v * im.h - 0.5;
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    double fx = x - x0, fy = y - y0;
    uint32_t c[4] = { texel(im, x0, y0), texel(im, x0 + 1, y0), texel(im, x0, y0 + 1), texel(im, x0 + 1, y0 + 1) };
    double w[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
    uint32_t out = 0;
    for (int ch = 0; ch < 4; ch++) {
        double s = 0;
        for (int k = 0; k < 4; k++) s += w[k] * ((c[k] >> (ch * 8)) & 0xFF);
        int iv = (int)(s + 0.5);
        out |= (uint32_t)(iv > 255 ? 255 : iv) << (ch * 8);
    }
    return out;
}

uint32_t sampleCube(const Cubemap& c, const double d[3], const FaceLayout& L) {
    double u, v;
    int f = dirToFace(d, L, u, v);
    return bilinear(c.face[f], u, v);
}

Cubemap reprojectSky(const Cubemap& in, double shift, const FaceLayout& L, int size) {
    Cubemap out;
    for (int f = 0; f < 6; f++) {
        int n = size ? size : in.face[f].w;
        Image& o = out.face[f];
        o.w = o.h = n;
        o.px.assign((size_t)n * n, 0);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
                double acc[4] = { 0, 0, 0, 0 };
                for (int s = 0; s < 4; s++) {   // 2x2 supersampling
                    double d[3];
                    faceDir(f, (x + 0.25 + 0.5 * (s & 1)) / n, (y + 0.25 + 0.5 * (s >> 1)) / n, L, d);
                    d[1] += shift;   // the renderer shows this texel in direction d + shift
                    uint32_t c = sampleCube(in, d, L);
                    for (int ch = 0; ch < 4; ch++) acc[ch] += (c >> (ch * 8)) & 0xFF;
                }
                uint32_t c = 0;
                for (int ch = 0; ch < 4; ch++) c |= (uint32_t)(acc[ch] / 4 + 0.5) << (ch * 8);
                o.px[(size_t)y * n + x] = c;
            }
    }
    return out;
}

double seamError(const Cubemap& c, const FaceLayout& L) {
    double err = 0; int count = 0;
    for (int f = 0; f < 6; f++) {
        const Image& im = c.face[f];
        if (!im.w) continue;
        for (int e = 0; e < 4; e++)
            for (int i = 0; i < 32; i++) {
                double t = (i + 0.5) / 32, eps = 0.5 / im.w;
                double u = e == 0 ? eps : e == 1 ? 1 - eps : t, v = e == 2 ? eps : e == 3 ? 1 - eps : t;
                double uo = e == 0 ? -eps : e == 1 ? 1 + eps : t, vo = e == 2 ? -eps : e == 3 ? 1 + eps : t;
                uint32_t here = bilinear(im, u, v);
                double d[3];
                faceDir(f, uo, vo, L, d);
                double su, sv;
                int g = dirToFace(d, L, su, sv);
                uint32_t there = bilinear(c.face[g], su, sv);
                for (int ch = 0; ch < 3; ch++) err += std::abs((int)((here >> (ch * 8)) & 0xFF) - (int)((there >> (ch * 8)) & 0xFF));
                count++;
            }
    }
    return count ? err / count : 0;
}

// ---------------- four-sky sheets ----------------

static void quarterStats(const Image& im, int qx, int qy, double& mean, double& sd) {
    int hw = im.w / 2, hh = im.h / 2;
    double s = 0, s2 = 0; int n = 0;
    for (int y = qy * hh + hh / 8; y < (qy + 1) * hh - hh / 8; y += 4)
        for (int x = qx * hw + hw / 8; x < (qx + 1) * hw - hw / 8; x += 4) {
            uint32_t c = im.px[(size_t)y * im.w + x];
            double l = 0.299 * (c & 0xFF) + 0.587 * ((c >> 8) & 0xFF) + 0.114 * ((c >> 16) & 0xFF);
            s += l; s2 += l * l; n++;
        }
    mean = n ? s / n : 0;
    sd = n ? std::sqrt(std::max(0.0, s2 / n - mean * mean)) : 0;
}

bool isFourSkySheet(const Cubemap& c) {
    for (const Image& im : c.face) {
        if (im.w < 64 || im.w != im.h) return false;
        double dayM, daySd, nightM, nightSd, blankM, blankSd;
        quarterStats(im, 0, 0, dayM, daySd);
        quarterStats(im, 1, 0, nightM, nightSd);
        quarterStats(im, 1, 1, blankM, blankSd);
        if (!(blankM > 225 && blankSd < 12)) return false;   // unused quarter: flat white
        if (!(dayM > nightM + 20)) return false;             // day brighter than night
    }
    return true;
}

void takeDaySky(Cubemap& c) {
    for (Image& im : c.face) {
        int hw = im.w / 2, hh = im.h / 2;
        // the old shader sampled uv * 0.499: stay a hair inside the quarter so no night / sunset bleeds in
        int w = hw - 2, h = hh - 2;
        Image q; q.w = w; q.h = h; q.px.resize((size_t)w * h);
        for (int y = 0; y < h; y++)
            std::memcpy(&q.px[(size_t)y * w], &im.px[(size_t)y * im.w], (size_t)w * 4);
        im = std::move(q);
    }
}
