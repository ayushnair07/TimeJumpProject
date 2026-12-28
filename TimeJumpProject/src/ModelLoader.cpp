#include "ModelLoader.h"
#include "tiny_obj_loader.h"
#include "stb_image.h"

#include <iostream>
#include <filesystem>
#include <cmath>
#include <vector>

static std::string GetFolder(const std::string& path) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) return p.parent_path().string() + "/";
    return "./";
}

GLuint LoadTexture2D(const std::string& path, bool& outHasAlpha) {
    outHasAlpha = false;
    if (path.empty()) return 0;

    stbi_set_flip_vertically_on_load(true);
    int w = 0, h = 0, comp = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 0);
    if (!data) {
        std::cerr << "LoadTexture2D: failed to load " << path << "\n";
        return 0;
    }

    GLenum fmt = (comp == 3) ? GL_RGB : GL_RGBA;
    outHasAlpha = (comp == 4);
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    stbi_image_free(data);
    return tex;
}

// Merge a colour map with a greyscale opacity mask into one RGBA texture.
GLuint LoadTexture2DWithAlphaMask(const std::string& colorPath, const std::string& maskPath) {
    stbi_set_flip_vertically_on_load(true);
    int cw = 0, ch = 0, cc = 0;
    unsigned char* color = stbi_load(colorPath.c_str(), &cw, &ch, &cc, 3);
    if (!color) {
        std::cerr << "LoadTexture2DWithAlphaMask: failed colour " << colorPath << "\n";
        return 0;
    }

    int mw = 0, mh = 0, mc = 0;
    unsigned char* mask = stbi_load(maskPath.c_str(), &mw, &mh, &mc, 1);
    if (!mask) {
        std::cerr << "LoadTexture2DWithAlphaMask: failed mask " << maskPath << "\n";
        stbi_image_free(color);
        return 0;
    }
    if (cw != mw || ch != mh) {
        std::cerr << "LoadTexture2DWithAlphaMask: size mismatch\n";
        stbi_image_free(color);
        stbi_image_free(mask);
        return 0;
    }

    std::vector<unsigned char> rgba((size_t)cw * ch * 4);
    for (int i = 0; i < cw * ch; ++i) {
        rgba[i * 4 + 0] = color[i * 3 + 0];
        rgba[i * 4 + 1] = color[i * 3 + 1];
        rgba[i * 4 + 2] = color[i * 3 + 2];
        rgba[i * 4 + 3] = mask[i];
    }
    stbi_image_free(color);
    stbi_image_free(mask);

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cw, ch, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

bool LoadOBJWithMaterials(const std::string& path, MeshGL_Model& outModel, const std::string& workingFolderFallback) {
    tinyobj::attrib_t attrib;
    std::vector<tinyobj::shape_t> shapes;
    std::vector<tinyobj::material_t> materials;
    std::string warn, err;

    std::string folder = GetFolder(path);
    if (folder.empty() && !workingFolderFallback.empty()) folder = workingFolderFallback;

    bool ok = tinyobj::LoadObj(&attrib, &shapes, &materials, &err, path.c_str(), folder.c_str(), true);
    if (!warn.empty()) std::cout << "tinyobj warn: " << warn << "\n";
    if (!err.empty()) std::cerr << "tinyobj err: " << err << "\n";
    if (!ok) return false;

    struct V { float px, py, pz, nx, ny, nz, u, v; };
    std::vector<V> vertices;
    std::vector<unsigned int> indices;
    std::vector<SubMeshRange> submeshes;

    for (const auto& shape : shapes) {
        size_t faceOffset = 0;
        for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f) {
            int fv = shape.mesh.num_face_vertices[f];
            int matId = (f < shape.mesh.material_ids.size()) ? shape.mesh.material_ids[f] : -1;

            if (submeshes.empty() || submeshes.back().materialId != matId) {
                SubMeshRange r;
                r.materialId = matId;
                r.indexOffset = indices.size();
                r.indexCount = 0;
                submeshes.push_back(r);
            }

            for (int v = 0; v < fv; ++v) {
                tinyobj::index_t idx = shape.mesh.indices[faceOffset + v];
                V vert{};
                if (idx.vertex_index >= 0) {
                    vert.px = attrib.vertices[3 * idx.vertex_index + 0];
                    vert.py = attrib.vertices[3 * idx.vertex_index + 1];
                    vert.pz = attrib.vertices[3 * idx.vertex_index + 2];
                }
                if (idx.normal_index >= 0) {
                    vert.nx = attrib.normals[3 * idx.normal_index + 0];
                    vert.ny = attrib.normals[3 * idx.normal_index + 1];
                    vert.nz = attrib.normals[3 * idx.normal_index + 2];
                }
                if (idx.texcoord_index >= 0) {
                    vert.u = attrib.texcoords[2 * idx.texcoord_index + 0];
                    vert.v = attrib.texcoords[2 * idx.texcoord_index + 1];
                }
                indices.push_back((unsigned int)vertices.size());
                vertices.push_back(vert);
                submeshes.back().indexCount++;
            }
            faceOffset += fv;
        }
    }

    glGenVertexArrays(1, &outModel.VAO);
    glGenBuffers(1, &outModel.VBO);
    glGenBuffers(1, &outModel.EBO);
    glBindVertexArray(outModel.VAO);
    glBindBuffer(GL_ARRAY_BUFFER, outModel.VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(V), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, outModel.EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, px));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, nx));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, u));
    glBindVertexArray(0);

    outModel.indexCount = indices.size();
    outModel.submeshes = std::move(submeshes);

    // some meshes ship with no normals — invent flat ones
    bool anyNormal = false;
    for (const auto& v : vertices) {
        if (v.nx || v.ny || v.nz) { anyNormal = true; break; }
    }
    if (!anyNormal) {
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            V& a = vertices[indices[i]];
            V& b = vertices[indices[i + 1]];
            V& c = vertices[indices[i + 2]];
            float e1x = b.px - a.px, e1y = b.py - a.py, e1z = b.pz - a.pz;
            float e2x = c.px - a.px, e2y = c.py - a.py, e2z = c.pz - a.pz;
            float nx = e1y * e2z - e1z * e2y;
            float ny = e1z * e2x - e1x * e2z;
            float nz = e1x * e2y - e1y * e2x;
            float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 1e-8f) { nx /= len; ny /= len; nz /= len; }
            a.nx = b.nx = c.nx = nx;
            a.ny = b.ny = c.ny = ny;
            a.nz = b.nz = c.nz = nz;
        }
        glBindBuffer(GL_ARRAY_BUFFER, outModel.VBO);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(V), vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    outModel.materials.resize(materials.size());
    for (size_t i = 0; i < materials.size(); ++i) {
        outModel.materials[i].name = materials[i].name;
        std::string diff = materials[i].diffuse_texname;
        if (diff.empty()) continue;

        std::filesystem::path diffPath(diff);
        std::string full = folder + diff;
        std::string local = folder + diffPath.filename().string();
        bool hasAlpha = false;
        outModel.materials[i].diffuseTex = LoadTexture2D(full, hasAlpha);
        if (!outModel.materials[i].diffuseTex && local != full) {
            outModel.materials[i].diffuseTex = LoadTexture2D(local, hasAlpha);
        }
        outModel.materials[i].usesAlpha = hasAlpha;
        if (!outModel.materials[i].diffuseTex) {
            std::cerr << "Warning: failed to load texture " << full << "\n";
        }
    }

    if (outModel.materials.empty()) {
        outModel.materials.push_back(MaterialGL{ "default", 0, false });
    }
    return true;
}
