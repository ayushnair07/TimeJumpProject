#include "EnvSphere.h"
#include <cmath>
#include <vector>
#include <glm/gtc/constants.hpp>

MeshGL CreateUVSphere(int latSegments, int longSegments, float radius) {
    MeshGL mesh;
    std::vector<float> verts;
    std::vector<unsigned int> inds;

    for (int y = 0; y <= latSegments; ++y) {
        float v = (float)y / (float)latSegments;
        float theta = v * glm::pi<float>();
        float sinTheta = sin(theta);
        float cosTheta = cos(theta);

        for (int x = 0; x <= longSegments; ++x) {
            float u = (float)x / (float)longSegments;
            float phi = u * glm::two_pi<float>();
            float px = radius * sinTheta * cos(phi);
            float py = radius * cosTheta;
            float pz = radius * sinTheta * sin(phi);
            glm::vec3 n = glm::normalize(glm::vec3(px, py, pz));

            verts.push_back(px); verts.push_back(py); verts.push_back(pz);
            verts.push_back(n.x); verts.push_back(n.y); verts.push_back(n.z);
        }
    }

    for (int y = 0; y < latSegments; ++y) {
        for (int x = 0; x < longSegments; ++x) {
            int a = y * (longSegments + 1) + x;
            int b = a + longSegments + 1;
            inds.push_back(a); inds.push_back(b); inds.push_back(a + 1);
            inds.push_back(a + 1); inds.push_back(b); inds.push_back(b + 1);
        }
    }

    glGenVertexArrays(1, &mesh.VAO);
    glGenBuffers(1, &mesh.VBO);
    glGenBuffers(1, &mesh.EBO);
    glBindVertexArray(mesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, inds.size() * sizeof(unsigned int), inds.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);

    mesh.indexCount = (GLsizei)inds.size();
    return mesh;
}

MeshGL CreateScreenQuad() {
    MeshGL mesh;
    float quadVertices[] = {
        -1.0f,  1.0f,  0.0f, 1.0f,
        -1.0f, -1.0f,  0.0f, 0.0f,
         1.0f, -1.0f,  1.0f, 0.0f,
         1.0f,  1.0f,  1.0f, 1.0f
    };
    unsigned int quadIndices[] = { 0, 1, 2, 0, 2, 3 };

    glGenVertexArrays(1, &mesh.VAO);
    glGenBuffers(1, &mesh.VBO);
    glGenBuffers(1, &mesh.EBO);
    glBindVertexArray(mesh.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, mesh.VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mesh.EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(quadIndices), quadIndices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);
    mesh.indexCount = 6;
    return mesh;
}

void DestroyMesh(MeshGL& m) {
    if (m.EBO) { glDeleteBuffers(1, &m.EBO); m.EBO = 0; }
    if (m.VBO) { glDeleteBuffers(1, &m.VBO); m.VBO = 0; }
    if (m.VAO) { glDeleteVertexArrays(1, &m.VAO); m.VAO = 0; }
    m.indexCount = 0;
}
