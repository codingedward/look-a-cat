// Dev tool: writes every cat pose to a scaled BMP for checking the art.
// Build: tools\build-sheet.ps1. Usage: posesheet.exe out.bmp [color 0-3] [scale] [garden seed] [garden parts 1-7]
#define _CRT_SECURE_NO_WARNINGS
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../src/pet.h"

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "poses.bmp";
    int color = argc > 2 ? std::atoi(argv[2]) : 0;
    int scale = argc > 3 ? std::atoi(argv[3]) : 4;
    uint32_t gardenSeed = argc > 4 ? uint32_t(std::strtoul(argv[4], nullptr, 10)) : 7;
    unsigned gardenParts = argc > 5 ? unsigned(std::atoi(argv[5])) : GardenAll;
    Sprite poses;
    RenderPoseSheet(CatColor(color), poses);

    // Append a garden preview strip below the poses.
    Garden garden;
    garden.generate(poses.w, World::kStripH - 1, gardenParts, gardenSeed);
    for (int i = 0; i < 60 * 30; ++i) garden.update(1.0f / 30); // let some bugs fly in
    for (const Bug& b : garden.bugs())
        std::printf("%s at %.0f,%.0f\n", b.kind == BugKind::Bee ? "bee" : "butterfly", b.x, b.y);
    Sprite strip;
    strip.resize(poses.w, World::kStripH);
    std::vector<IRect> rects;
    garden.render(strip, rects, true);
    Sprite sheet;
    sheet.resize(poses.w, poses.h + strip.h);
    Blit(sheet, poses, 0, 0, false);
    Blit(sheet, strip, 0, poses.h, false);
    // Sheet width is a multiple of 64, so 24-bit rows need no padding.
    const int w = sheet.w * scale, h = sheet.h * scale;
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t c = g_palette[sheet.get(x / scale, y / scale)];
            uint32_t a = c >> 24;
            uint32_t bg = (((x / (4 * scale)) + (y / (4 * scale))) & 1) ? 200 : 230;
            uint8_t* p = &rgb[(size_t(h - 1 - y) * w + x) * 3];
            p[0] = uint8_t((c & 0xFF) + bg * (255 - a) / 255);
            p[1] = uint8_t(((c >> 8) & 0xFF) + bg * (255 - a) / 255);
            p[2] = uint8_t(((c >> 16) & 0xFF) + bg * (255 - a) / 255);
        }
    FILE* f = std::fopen(path, "wb");
    if (!f) return 1;
    uint8_t hdr[54] = { 'B', 'M' };
    auto put32 = [&](int off, uint32_t v) { for (int i = 0; i < 4; ++i) hdr[off + i] = uint8_t(v >> (8 * i)); };
    put32(2, 54 + uint32_t(rgb.size())); put32(10, 54); put32(14, 40); put32(18, uint32_t(w)); put32(22, uint32_t(h));
    hdr[26] = 1; hdr[28] = 24; put32(34, uint32_t(rgb.size()));
    std::fwrite(hdr, 1, 54, f);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return 0;
}
