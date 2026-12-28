#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Terrain {
public:
    Terrain();
    ~Terrain();

    // Heightmap + albedo texture -> GPU mesh
    bool Load(const std::string& heightmapPath, const std::string& texturePath,
        float heightScale = 20.0f, float size = 100.0f);

    void Draw();
    float GetHeightAt(float worldX, float worldZ) const;

    glm::mat4 model = glm::mat4(1.0f);
    void SetTexture(GLuint tex) { textureID = tex; }
    GLuint GetTexture() const { return textureID; }

private:
    bool BuildFromImage(unsigned char* data, int w, int h, int channels,
        float heightScale, float size);
    void ComputeNormals();

    unsigned int VAO = 0, VBO = 0, EBO = 0;
    unsigned int textureID = 0;
    int width = 0, height = 0;
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<glm::vec2> uvs;
    std::vector<unsigned int> indices;

    int hmWidth = 0;
    int hmHeight = 0;
    std::vector<float> hmData; // 0..1 heights, row-major
    float worldScaleY = 25.0f;
    float worldSizeX = 200.0f;
    float worldSizeZ = 200.0f;
};
