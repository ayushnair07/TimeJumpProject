// One-shot tool: bake a 16x16 glyph atlas PNG from a TTF.
// Usage: gen_font_atlas [path-to-ttf]

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <filesystem>

int main(int argc, char** argv) {
    std::string FONT_PATH = "C:\\Windows\\Fonts\\arial.ttf";
    if (argc >= 2) FONT_PATH = argv[1];

    std::filesystem::create_directories("resources/fonts");
    const char* outPath = "resources/fonts/atlas.png";

    const int atlasW = 256;
    const int atlasH = 256;
    const int cols = 16;
    const int rows = 16;
    const int cellW = atlasW / cols;
    const int cellH = atlasH / rows;
    const float fontPixelHeight = 14.0f;

    std::ifstream ifs(FONT_PATH, std::ios::binary);
    if (!ifs) {
        std::cerr << "Failed to open font at: " << FONT_PATH << "\n";
        std::cerr << "Usage: gen_font_atlas [path-to-ttf]\n";
        return 1;
    }
    std::vector<unsigned char> fontBuffer((std::istreambuf_iterator<char>(ifs)),
                                          std::istreambuf_iterator<char>());
    ifs.close();

    std::vector<unsigned char> image(atlasW * atlasH * 4, 0);

    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, fontBuffer.data(), 0)) {
        std::cerr << "stbtt_InitFont failed\n";
        return 2;
    }

    for (int ch = 0; ch < cols * rows; ++ch) {
        int cx = ch % cols;
        int cy = ch / cols;

        int w = 0, h = 0, xoff = 0, yoff = 0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(
            &info, 0.0f, fontPixelHeight, ch, &w, &h, &xoff, &yoff);
        if (!bmp) continue;

        int startX = cx * cellW + (cellW - w) / 2;
        int startY = cy * cellH + (cellH - h) / 2;
        if (startX < 0) startX = 0;
        if (startY < 0) startY = 0;

        for (int yy = 0; yy < h; ++yy) {
            for (int xx = 0; xx < w; ++xx) {
                int sx = startX + xx;
                int sy = startY + yy;
                if (sx < 0 || sx >= atlasW || sy < 0 || sy >= atlasH) continue;
                size_t idx = (size_t)(sy * atlasW + sx) * 4;
                unsigned char a = bmp[yy * w + xx];
                image[idx + 0] = 255;
                image[idx + 1] = 255;
                image[idx + 2] = 255;
                image[idx + 3] = a;
            }
        }
        stbtt_FreeBitmap(bmp, nullptr);
    }

    if (!stbi_write_png(outPath, atlasW, atlasH, 4, image.data(), atlasW * 4)) {
        std::cerr << "Failed to write atlas PNG\n";
        return 3;
    }

    std::cout << "Atlas written to: " << outPath << "\n";
    std::cout << "Font used: " << FONT_PATH << "\n";
    return 0;
}
