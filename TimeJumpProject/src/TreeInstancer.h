#pragma once

#include <glad/glad.h>
#include <vector>
#include <glm/glm.hpp>
#include "ModelLoader.h"

class Terrain;

// Places trees on the heightmap and draws them with GPU instancing.
class TreeInstancer {
public:
    TreeInstancer();
    ~TreeInstancer();

    void GenerateInstances(int count,
        float minX, float maxX,
        float minZ, float maxZ,
        const Terrain& terrain,
        float minScale = 0.8f, float maxScale = 1.4f);

    void UploadInstancesToGPU(const MeshGL_Model& mesh);
    void BindInstanceAttribs(const MeshGL_Model& mesh); // same placements on another mesh
    void DrawInstanced(const MeshGL_Model& mesh, int instanceCount);

    int InstanceCount() const { return (int)mats.size(); }
    void Clear() { mats.clear(); }

private:
    std::vector<glm::mat4> mats;
    GLuint instanceVBO = 0;
};
