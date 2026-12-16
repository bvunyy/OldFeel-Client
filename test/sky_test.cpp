// sky_test layout <cubemap dir>...            : seam error of every up/down orientation (finds the face layout)
// sky_test fix <in dir> <out dir> <shift> [topRot bottomRot] : writes re-projected cubemap_0..5.png
#include <cstdio>
#include <cstdlib>
#include <string>
#include "../client/skyfix.h"

static bool loadCube(const fs::path& dir, Cubemap& c) {
    for (int i = 0; i < 6; i++)
        if (!loadImage(dir / (L"cubemap_" + std::to_wstring(i) + L".png"), c.face[i])) return false;
    return true;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 1;
    std::wstring mode = argv[1];
    if (mode == L"layout") {
        for (int a = 2; a < argc; a++) {
            Cubemap c;
            if (!loadCube(argv[a], c)) { wprintf(L"load failed: %s\n", argv[a]); continue; }
            double best = 1e9; int bt = 0, bb = 0;
            double def = seamError(c, FaceLayout{ 0, 0 });
            for (int t = 0; t < 8; t++)
                for (int b = 0; b < 8; b++) {
                    double e = seamError(c, FaceLayout{ t, b });
                    if (e < best) { best = e; bt = t; bb = b; }
                }
            wprintf(L"%-70.70s %dpx  default %.1f  best top=%d bottom=%d %.1f\n", argv[a], c.face[0].w, def, bt, bb, best);
        }
        return 0;
    }
    if (mode == L"calib") {
        // Measuring sky: horizontal lines on the 4 side faces where an undistorted cube would put the
        // number shown (shift x100). Facing straight ahead (pitch 0) the crosshair sits on the line
        // whose number is the renderer's shift.
        static const char* DIG[11] = { "111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
                                       "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111",
                                       "000000111000000" };   // 0-9, '-'
        const int N = 2048;
        Cubemap c;
        for (int f = 0; f < 6; f++) {
            Image& im = c.face[f];
            im.w = im.h = N;
            im.px.assign((size_t)N * N, f < 4 ? 0xFF3A2A1Au : 0xFF201010u);   // dark blue (ABGR)
        }
        auto put = [&](Image& im, int x, int y, uint32_t col) { if (x >= 0 && y >= 0 && x < N && y < N) im.px[(size_t)y * N + x] = col; };
        auto text = [&](Image& im, int x, int y, const std::string& s, uint32_t col, int sc) {
            for (char ch : s) {
                int d = ch == '-' ? 10 : ch - '0';
                for (int r = 0; r < 5; r++) for (int q = 0; q < 3; q++)
                    if (DIG[d][r * 3 + q] == '1')
                        for (int yy = 0; yy < sc; yy++) for (int xx = 0; xx < sc; xx++) put(im, x + q * sc + xx, y + r * sc + yy, col);
                x += 4 * sc;
            }
        };
        for (int f = 0; f < 4; f++) {
            Image& im = c.face[f];
            for (int k = -50; k <= 50; k++) {              // shift k/100: line at local b = -k/100
                int y = (int)((1.0 + k / 100.0) * 0.5 * N);
                bool major = k % 5 == 0;
                uint32_t col = k == 0 ? 0xFF00FFFFu : major ? 0xFFFFFFFFu : 0xFF00A5FFu;   // yellow 0, white every 5, orange
                for (int x = 0; x < N; x++)
                    for (int t = 0; t < (major ? 5 : 2); t++)
                        if (major || (x % 128) < 80) put(im, x, y - t / 2 + (t & 1), col);
                if (major) {
                    std::string s = std::to_string(k);
                    int sc = 7;
                    for (int lx : { 40, N / 2 - 50, N - 160 }) text(im, lx, y - 42, s, col, sc);
                }
            }
        }
        fs::create_directories(argv[2]);
        for (int i = 0; i < 6; i++) savePng(fs::path(argv[2]) / (L"cubemap_" + std::to_wstring(i) + L".png"), c.face[i]);
        wprintf(L"written\n");
        return 0;
    }
    if (mode == L"fix" && argc >= 5) {
        Cubemap c;
        if (!loadCube(argv[2], c)) { wprintf(L"load failed\n"); return 1; }
        FaceLayout L{ argc > 5 ? _wtoi(argv[5]) : 0, argc > 6 ? _wtoi(argv[6]) : 0 };
        Cubemap o = reprojectSky(c, _wtof(argv[4]), L);
        fs::create_directories(argv[3]);
        for (int i = 0; i < 6; i++) savePng(fs::path(argv[3]) / (L"cubemap_" + std::to_wstring(i) + L".png"), o.face[i]);
        wprintf(L"written\n");
        return 0;
    }
    return 1;
}
