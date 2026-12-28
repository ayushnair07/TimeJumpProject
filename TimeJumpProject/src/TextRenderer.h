#pragma once
#include <string>
#include <glm/glm.hpp>

// Simple bitmap-font HUD renderer (atlas grid).
class TextRenderer {
public:
    TextRenderer();
    ~TextRenderer();

    bool Init(int screenW, int screenH);
    bool LoadFont(const std::string& atlasPath, int cols = 16, int rows = 16);
    void RenderText(const std::string& text, float x, float y, float scale, glm::vec3 color);
    void Resize(int screenW, int screenH);
    bool IsReady() const;

private:
    unsigned int VAO = 0, VBO = 0;
    unsigned int fontTex = 0;
    unsigned int shaderID = 0;
    int scrW = 800, scrH = 600;
    int cols = 16, rows = 16;
    bool inited = false;

    unsigned int CompileShader(const char* vsSrc, const char* fsSrc);
};
