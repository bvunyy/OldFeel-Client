#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// Pack skies (textures/environment/overworld_cubemap/cubemap_0..5.png) are drawn by today's renderer
// with the cube shifted vertically, so skies made for Java / the old renderer sit at the wrong height
// and look stretched (MCPE-164447, "Won't Fix"). The fix re-draws the six faces so that what you see
// through the shifted cube is the original sky.

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;   // RGBA, 8 bits each, R in the low byte
};

bool loadImage(const fs::path& p, Image& out);    // PNG / TGA / anything WIC decodes
bool savePng(const fs::path& p, const Image& img);

struct Cubemap { Image face[6]; };

// Face layout (Bedrock panorama order): 0 front (-Z), 1 right (+X), 2 back (+Z), 3 left (-X), 4 up, 5 down.
// topRot / bottomRot: quarter turns applied to the up / down faces' orientation (0..3), +4 = mirrored.
struct FaceLayout { int topRot = 0, bottomRot = 0; };

// Direction (not normalised, on the unit cube) of texel (u, v) in [0,1] of face f.
void faceDir(int f, double u, double v, const FaceLayout& L, double d[3]);

// Bilinear sample of the cubemap in direction d.
uint32_t sampleCube(const Cubemap& c, const double d[3], const FaceLayout& L);

// Re-draws every face for a renderer that shows the cube shifted by `shift` (in half-cube units,
// + = up). `size` = output face size (0 = same as input).
Cubemap reprojectSky(const Cubemap& in, double shift, const FaceLayout& L, int size = 0);

// Old-engine sky packs (Luz and similar) draw four skies on each face in a 2x2 sheet: top-left
// day, top-right night, bottom-left sunset, bottom-right blank white; their shader chose one by time
// of day. True when all six faces look like that.
bool isFourSkySheet(const Cubemap& c);
// Replaces every face with its top-left (day) quarter.
void takeDaySky(Cubemap& c);

// How well the faces join at their shared edges with this layout (lower = better), for checking
// the up / down orientation against real packs.
double seamError(const Cubemap& c, const FaceLayout& L);
