#pragma once

#include <glad/glad.h>
#include <string>
#include <vector>
#include <glm/glm.hpp>

struct SubMeshRange {
    int materialId = -1;
    size_t indexOffset = 0;
    size_t indexCount = 0;
};

struct MaterialGL {
    std::string name;
    GLuint diffuseTex = 0;
    bool usesAlpha = false;
};

struct MeshGL_Model {
    GLuint VAO = 0;
    GLuint VBO = 0;
    GLuint EBO = 0;
    size_t indexCount = 0;
    std::vector<SubMeshRange> submeshes;
    std::vector<MaterialGL> materials;
};

bool LoadOBJWithMaterials(const std::string& objPath, MeshGL_Model& outMesh, const std::string& workingFolderFallback = "");
GLuint LoadTexture2D(const std::string& path, bool& outHasAlpha);
// RGB colour + greyscale mask -> RGBA
GLuint LoadTexture2DWithAlphaMask(const std::string& colorPath, const std::string& maskPath);
