#include "TreeInstancer.h"
#include "Terrain.h"

#include <random>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

TreeInstancer::TreeInstancer() : instanceVBO(0) {}

TreeInstancer::~TreeInstancer() {
    if (instanceVBO) {
        glDeleteBuffers(1, &instanceVBO);
        instanceVBO = 0;
    }
}

void TreeInstancer::GenerateInstances(int count,
    float minX, float maxX,
    float minZ, float maxZ,
    const Terrain& terrain,
    float minScale, float maxScale)
{
    mats.clear();
    std::mt19937 rng(42); // fixed seed so trees don't jump around each run
    std::uniform_real_distribution<float> distX(minX, maxX);
    std::uniform_real_distribution<float> distZ(minZ, maxZ);
    std::uniform_real_distribution<float> distScale(minScale, maxScale);
    std::uniform_real_distribution<float> distRot(0.0f, glm::two_pi<float>());

    for (int i = 0; i < count; ++i) {
        float x = distX(rng);
        float z = distZ(rng);
        float y = terrain.GetHeightAt(x, z);
        if (!std::isfinite(y)) continue;

        glm::mat4 M(1.0f);
        M = glm::translate(M, glm::vec3(x, y, z));
        M = glm::rotate(M, distRot(rng), glm::vec3(0, 1, 0));
        M = glm::scale(M, glm::vec3(distScale(rng)));
        mats.push_back(M);
    }
}

void TreeInstancer::BindInstanceAttribs(const MeshGL_Model& mesh) {
    if (instanceVBO == 0 || mesh.VAO == 0) return;
    glBindVertexArray(mesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);

    std::size_t vec4Size = sizeof(glm::vec4);
    for (int i = 0; i < 4; i++) {
        glEnableVertexAttribArray(3 + i);
        glVertexAttribPointer(3 + i, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4), (void*)(i * vec4Size));
        glVertexAttribDivisor(3 + i, 1);
    }
    glBindVertexArray(0);
}

void TreeInstancer::UploadInstancesToGPU(const MeshGL_Model& mesh) {
    if (instanceVBO == 0) glGenBuffers(1, &instanceVBO);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
    glBufferData(GL_ARRAY_BUFFER, mats.size() * sizeof(glm::mat4), mats.data(), GL_STATIC_DRAW);
    BindInstanceAttribs(mesh);
}

void TreeInstancer::DrawInstanced(const MeshGL_Model& mesh, int instanceCount) {
    if (instanceCount <= 0 || mesh.VAO == 0 || mesh.indexCount == 0) return;

    glBindVertexArray(mesh.VAO);

    if (mesh.submeshes.empty()) {
        glActiveTexture(GL_TEXTURE0);
        GLuint tex = mesh.materials.empty() ? 0 : mesh.materials[0].diffuseTex;
        glBindTexture(GL_TEXTURE_2D, tex);
        glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)mesh.indexCount, GL_UNSIGNED_INT, 0, instanceCount);
    } else {
        for (const auto& sm : mesh.submeshes) {
            if (sm.indexCount == 0) continue;
            GLuint tex = 0;
            if (sm.materialId >= 0 && sm.materialId < (int)mesh.materials.size()) {
                tex = mesh.materials[sm.materialId].diffuseTex;
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex);
            glDrawElementsInstanced(
                GL_TRIANGLES,
                (GLsizei)sm.indexCount,
                GL_UNSIGNED_INT,
                (void*)(sm.indexOffset * sizeof(unsigned int)),
                instanceCount);
        }
    }

    glBindVertexArray(0);
}
