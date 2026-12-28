#include <iostream>
#include <string>
#include <vector>
#include <chrono>
#include <filesystem>
#include <cmath>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "Shader.h"
#include "Terrain.h"
#include "Skybox.h"
#include "Camera.h"
#include "EnvSphere.h"
#include "ModelLoader.h"
#include "TreeInstancer.h"

int WIN_W = 1280;
int WIN_H = 720;
GLFWwindow* gWindow = nullptr;

Camera gCamera;
float lastFrameTime = 0.0f;
float globalTime = 0.0f;

// scene rendered offscreen, then post-processed
GLuint sceneFBO = 0;
GLuint sceneColorTex = 0;
GLuint sceneDepthRBO = 0;
GLuint quadVAO = 0, quadVBO = 0;
Shader postShader;

float jumpAnim = 0.0f;
float jumpTarget = 0.0f;
bool timeJumpOn = false;
bool jumpAssetsActive = false; // flipped at mid-jump (sky / sand / trees)

const int SHADOW_SIZE = 2048;
GLuint shadowFBO = 0;
GLuint shadowDepthTex = 0;
Shader shadowShader;
Shader shadowInstShader;
bool okShadowShader = false;
bool okShadowInstShader = false;

// cube map rendered from the chrome ball so it can reflect the scene
const int ENV_CUBE_SIZE = 128;
GLuint envCubemap = 0;
GLuint envCubeFBO = 0;
GLuint envCubeDepthRBO = 0;
bool envCubeReady = false;
int envCubeFrameCounter = 0;
bool envCubeForceUpdate = true;

Skybox sky;
Skybox skyDead;
GLuint sandTexture = 0;
GLuint terrainDefaultTex = 0;

Shader terrainShader, skyShader;
Terrain terrain;
bool okTerrain = false, okTerrainShader = false, okSkyShader = false;
unsigned int blackTex = 0;

MeshGL sunSphere;
Shader sunShader;
bool okSunShader = false;

MeshGL reflectiveSphere;
Shader envShader;
bool okEnvShader = false;

MeshGL_Model treeMeshLive;
MeshGL_Model treeMeshDead;
TreeInstancer treeInstancer;
GLsizei treeInstanceCount = 0;
Shader treeShader;
bool okTreeShader = false;
bool okTreeLive = false;
bool okTreeDead = false;

struct SpotState {
    glm::vec3 position = glm::vec3(0.0f, 40.0f, 0.0f);
    glm::vec3 direction = glm::vec3(0.0f, -1.0f, 0.0f);
    float innerAngleDeg = 12.0f;
    float outerAngleDeg = 18.0f;
    glm::vec3 color = glm::vec3(1.0f, 0.95f, 0.8f);
    float intensity = 6.0f;
    float constant = 1.0f;
    float linear = 0.09f;
    float quadratic = 0.032f;
    bool enabled = true;
};
static SpotState gSpot;

void framebuffer_size_callback(GLFWwindow* window, int width, int height);
void mouse_callback(GLFWwindow* window, double xpos, double ypos);
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);

static void UploadSpotToShader(Shader& shader, const std::string& name, const SpotState& st) {
    shader.SetVec3(name + ".position", st.position);
    shader.SetVec3(name + ".direction", glm::normalize(st.direction));
    shader.SetFloat(name + ".cutOff", cos(glm::radians(st.innerAngleDeg)));
    shader.SetFloat(name + ".outerCutOff", cos(glm::radians(st.outerAngleDeg)));
    shader.SetVec3(name + ".color", st.color);
    shader.SetFloat(name + ".intensity", st.intensity);
    shader.SetFloat(name + ".constant", st.constant);
    shader.SetFloat(name + ".linear", st.linear);
    shader.SetFloat(name + ".quadratic", st.quadratic);
    shader.SetInt(name + ".enabled", st.enabled ? 1 : 0);
}

// Walk up a few folders until we find the resources/ directory.
static std::string GetResourcePath(const std::string& relativePath) {
    namespace fs = std::filesystem;
    fs::path dir = fs::current_path();
    for (int i = 0; i < 6; ++i) {
        if (fs::exists(dir / "resources") && fs::is_directory(dir / "resources")) {
            return (dir / relativePath).lexically_normal().string();
        }
        if (!dir.has_parent_path()) break;
        dir = dir.parent_path();
    }
    return fs::absolute(fs::current_path() / relativePath).lexically_normal().string();
}

// Offscreen colour + depth target the main scene draws into.
static void CreatePostResources(int width, int height) {
    if (sceneColorTex) { glDeleteTextures(1, &sceneColorTex); sceneColorTex = 0; }
    if (sceneDepthRBO) { glDeleteRenderbuffers(1, &sceneDepthRBO); sceneDepthRBO = 0; }
    if (sceneFBO) { glDeleteFramebuffers(1, &sceneFBO); sceneFBO = 0; }

    glGenFramebuffers(1, &sceneFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);

    glGenTextures(1, &sceneColorTex);
    glBindTexture(GL_TEXTURE_2D, sceneColorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColorTex, 0);

    glGenRenderbuffers(1, &sceneDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sceneDepthRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "ERROR: scene FBO not complete\n";
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (quadVAO == 0) {
        float quadVerts[] = {
            -1.0f,  1.0f,  0.0f, 1.0f,
            -1.0f, -1.0f,  0.0f, 0.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
            -1.0f,  1.0f,  0.0f, 1.0f,
             1.0f, -1.0f,  1.0f, 0.0f,
             1.0f,  1.0f,  1.0f, 1.0f
        };
        glGenVertexArrays(1, &quadVAO);
        glGenBuffers(1, &quadVBO);
        glBindVertexArray(quadVAO);
        glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
        glBindVertexArray(0);
    }
}

// Depth map from the sun's point of view (used for shadows).
static void CreateShadowResources() {
    if (shadowDepthTex) { glDeleteTextures(1, &shadowDepthTex); shadowDepthTex = 0; }
    if (shadowFBO) { glDeleteFramebuffers(1, &shadowFBO); shadowFBO = 0; }

    glGenFramebuffers(1, &shadowFBO);
    glGenTextures(1, &shadowDepthTex);
    glBindTexture(GL_TEXTURE_2D, shadowDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowDepthTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "ERROR: shadow FBO not complete\n";
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static glm::mat4 ComputeLightSpaceMatrix(const glm::vec3& sunDir) {
    glm::vec3 dir = glm::normalize(sunDir);
    if (dir.y < 0.05f) dir.y = 0.05f;
    dir = glm::normalize(dir);

    glm::vec3 focus(0.0f, 10.0f, 0.0f);
    glm::vec3 lightPos = focus + dir * 280.0f;
    const float extent = 160.0f;
    glm::mat4 lightProj = glm::ortho(-extent, extent, -extent, extent, 10.0f, 500.0f);
    glm::mat4 lightView = glm::lookAt(lightPos, focus, glm::vec3(0.0f, 1.0f, 0.0f));
    return lightProj * lightView;
}

static void CreateEnvCubemapResources() {
    if (envCubemap) { glDeleteTextures(1, &envCubemap); envCubemap = 0; }
    if (envCubeDepthRBO) { glDeleteRenderbuffers(1, &envCubeDepthRBO); envCubeDepthRBO = 0; }
    if (envCubeFBO) { glDeleteFramebuffers(1, &envCubeFBO); envCubeFBO = 0; }

    glGenTextures(1, &envCubemap);
    glBindTexture(GL_TEXTURE_CUBE_MAP, envCubemap);
    for (int i = 0; i < 6; ++i) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB8,
                     ENV_CUBE_SIZE, ENV_CUBE_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &envCubeFBO);
    glGenRenderbuffers(1, &envCubeDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, envCubeDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, ENV_CUBE_SIZE, ENV_CUBE_SIZE);

    glBindFramebuffer(GL_FRAMEBUFFER, envCubeFBO);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, envCubeDepthRBO);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    envCubeReady = false;
    envCubeForceUpdate = true;
}

// Draw the world as seen from the chrome ball (no ball, no shadows — keeps it cheap).
static void DrawWorldForEnvCapture(
    const glm::mat4& view, const glm::mat4& proj, const glm::vec3& eyePos,
    const glm::vec3& sunPos, const glm::vec3& sunColor, const glm::vec3& ambient,
    float dayFactor, float treeMeshScale, const MeshGL_Model* activeTree, GLuint skyCubemap)
{
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glCullFace(GL_BACK);

    if (okTerrainShader && okTerrain) {
        terrainShader.Use();
        terrainShader.SetMat4("uView", view);
        terrainShader.SetMat4("uProj", proj);
        terrainShader.SetMat4("uModel", terrain.model);
        terrainShader.SetMat4("uLightSpace", glm::mat4(1.0f));
        SpotState spotOff = gSpot;
        spotOff.enabled = false;
        UploadSpotToShader(terrainShader, "spot", spotOff);
        terrainShader.SetVec3("lightPos", sunPos);
        terrainShader.SetVec3("viewPos", eyePos);
        terrainShader.SetVec3("lightColor", sunColor);
        terrainShader.SetVec3("ambientColor", ambient);
        terrainShader.SetFloat("uShadowStrength", 0.0f);
        terrainShader.SetFloat("uSpecularStrength", jumpAssetsActive ? 0.08f : 0.025f);
        terrainShader.SetFloat("uShininess", jumpAssetsActive ? 16.0f : 8.0f);
        terrainShader.SetInt("uTex", 0);
        terrainShader.SetInt("uShadowMap", 2);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, terrain.GetTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, shadowDepthTex ? shadowDepthTex : blackTex);
        terrain.Draw();
    }

    if (okTreeShader && treeInstanceCount > 0 && activeTree && activeTree->VAO != 0) {
        treeShader.Use();
        treeShader.SetMat4("uView", view);
        treeShader.SetMat4("uProj", proj);
        treeShader.SetMat4("uLightSpace", glm::mat4(1.0f));
        treeShader.SetVec3("lightPos", sunPos);
        treeShader.SetVec3("lightColor", sunColor);
        treeShader.SetVec3("ambientColor", ambient);
        treeShader.SetVec3("viewPos", eyePos);
        treeShader.SetFloat("uShadowStrength", 0.0f);
        treeShader.SetInt("uTex", 0);
        treeShader.SetInt("uShadowMap", 2);
        treeShader.SetFloat("uMeshScale", treeMeshScale);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, shadowDepthTex ? shadowDepthTex : blackTex);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        treeInstancer.DrawInstanced(*activeTree, treeInstanceCount);
        glDisable(GL_BLEND);
    }

    if (okSkyShader && skyCubemap) {
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        skyShader.Use();
        skyShader.SetMat4("uView", glm::mat4(glm::mat3(view)));
        skyShader.SetMat4("uProj", proj);
        skyShader.SetFloat("uDayFactor", dayFactor);
        skyShader.SetInt("skybox", 0);
        skyShader.SetInt("uStars", 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, skyCubemap);
        sky.Draw(skyShader.ID, skyCubemap);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, blackTex);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LESS);
    }
}

// Render all 6 cube faces from the ball's centre.
static void UpdateEnvCubemap(
    const glm::vec3& sunPos, const glm::vec3& sunColor, const glm::vec3& ambient,
    float dayFactor, float treeMeshScale, const MeshGL_Model* activeTree, GLuint skyCubemap)
{
    if (!envCubemap || !envCubeFBO) return;

    glm::vec3 center = glm::vec3(reflectiveSphere.model[3]);
    glm::mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, 0.5f, 600.0f);

    const glm::vec3 targets[6] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
        { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
    };
    const glm::vec3 ups[6] = {
        { 0, -1, 0 }, { 0, -1, 0 }, { 0, 0, 1 },
        { 0, 0, -1 }, { 0, -1, 0 }, { 0, -1, 0 }
    };

    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    glBindFramebuffer(GL_FRAMEBUFFER, envCubeFBO);
    glViewport(0, 0, ENV_CUBE_SIZE, ENV_CUBE_SIZE);

    for (int face = 0; face < 6; ++face) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, envCubemap, 0);
        glClearColor(0.53f, 0.80f, 0.92f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glm::mat4 view = glm::lookAt(center, center + targets[face], ups[face]);
        DrawWorldForEnvCapture(view, proj, center, sunPos, sunColor, ambient,
            dayFactor, treeMeshScale, activeTree, skyCubemap);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    envCubeReady = true;
}

static const MeshGL_Model* ActiveTreeMesh(bool& outUseDead) {
    outUseDead = jumpAssetsActive && okTreeDead;
    if (outUseDead) return &treeMeshDead;
    if (okTreeLive) return &treeMeshLive;
    if (okTreeDead) { outUseDead = true; return &treeMeshDead; }
    return nullptr;
}

static GLuint ActiveSkyCubemap() {
    return jumpAssetsActive ? skyDead.getCubemapID() : sky.getCubemapID();
}

static bool keysDown[1024] = { false };

void process_free_camera_input(float dt) {
    if (gCamera.mode != CamMode::FREE) return;
    if (keysDown[GLFW_KEY_W]) gCamera.ProcessKeyboard('W', dt);
    if (keysDown[GLFW_KEY_S]) gCamera.ProcessKeyboard('S', dt);
    if (keysDown[GLFW_KEY_A]) gCamera.ProcessKeyboard('A', dt);
    if (keysDown[GLFW_KEY_D]) gCamera.ProcessKeyboard('D', dt);
    if (keysDown[GLFW_KEY_Q]) gCamera.pos.y -= gCamera.speed * dt;
    if (keysDown[GLFW_KEY_E]) gCamera.pos.y += gCamera.speed * dt;
}

// Ease the jump amount and swap world assets once we pass halfway.
static void UpdateTimeJump(float delta) {
    jumpAnim = glm::mix(jumpAnim, jumpTarget, glm::clamp(delta * 6.0f, 0.0f, 1.0f));

    if (jumpAnim > 0.5f && !jumpAssetsActive && jumpTarget == 1.0f) {
        terrain.SetTexture(sandTexture);
        jumpAssetsActive = true;
        envCubeForceUpdate = true;
    }
    if (jumpAnim < 0.5f && jumpAssetsActive && jumpTarget == 0.0f) {
        terrain.SetTexture(terrainDefaultTex);
        jumpAssetsActive = false;
        envCubeForceUpdate = true;
    }
}

int main() {
    if (!glfwInit()) {
        std::cerr << "ERROR: GLFW init failed\n";
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    gWindow = glfwCreateWindow(WIN_W, WIN_H, "TimeJump - Terrain Demo", nullptr, nullptr);
    if (!gWindow) {
        std::cerr << "ERROR: Window creation failed\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(gWindow);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "ERROR: Failed to initialize GLAD\n";
        return -1;
    }

    glfwSetFramebufferSizeCallback(gWindow, framebuffer_size_callback);
    glfwSetCursorPosCallback(gWindow, mouse_callback);
    glfwSetKeyCallback(gWindow, key_callback);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    std::cout << "Renderer: " << glGetString(GL_RENDERER) << "\n";
    std::cout << "OpenGL: " << glGetString(GL_VERSION) << "\n";

    okTerrainShader = terrainShader.LoadFromFiles(
        GetResourcePath("resources/shaders/terrain.vert"),
        GetResourcePath("resources/shaders/terrain.frag"));
    if (!okTerrainShader) std::cerr << "ERROR: terrain shader failed\n";

    okSkyShader = skyShader.LoadFromFiles(
        GetResourcePath("resources/shaders/skybox.vert"),
        GetResourcePath("resources/shaders/skybox.frag"));
    if (!okSkyShader) std::cerr << "ERROR: sky shader failed\n";

    okEnvShader = envShader.LoadFromFiles(
        GetResourcePath("resources/shaders/env_vert.glsl"),
        GetResourcePath("resources/shaders/env_frag.glsl"));
    if (!okEnvShader) std::cerr << "ERROR: env shader failed\n";

    okTerrain = terrain.Load(
        GetResourcePath("resources/textures/heightmap.png"),
        GetResourcePath("resources/textures/grass.jpg"),
        25.0f, 400.0f);
    if (!okTerrain) std::cerr << "ERROR: terrain failed to load\n";

    // Live + dead trees share the same placements; we only draw a few.
    std::cout << "Loading trees...\n";
    okTreeLive = LoadOBJWithMaterials(
        GetResourcePath("resources/Tree/Tree_V11_Final.obj"), treeMeshLive);
    if (!okTreeLive) {
        std::cerr << "Failed to load Tree_V11_Final.obj\n";
    } else {
        // Leaf textures are JPG — bake in the alpha mask so edges cut out.
        const std::string leafMask = GetResourcePath("resources/Tree/leaves_alpha_inverted.jpg");
        for (auto& mat : treeMeshLive.materials) {
            if (mat.name.find("leaves") == std::string::npos) continue;
            GLuint rgba = LoadTexture2DWithAlphaMask(
                GetResourcePath("resources/Tree/" + mat.name + ".jpg"), leafMask);
            if (rgba) {
                if (mat.diffuseTex) glDeleteTextures(1, &mat.diffuseTex);
                mat.diffuseTex = rgba;
                mat.usesAlpha = true;
            }
        }
    }

    okTreeDead = LoadOBJWithMaterials(
        GetResourcePath("resources/Tree/DeadTree.obj"), treeMeshDead);
    if (!okTreeDead) std::cerr << "Failed to load DeadTree.obj\n";

    okTreeShader = treeShader.LoadFromFiles(
        GetResourcePath("resources/shaders/tree_inst.vert"),
        GetResourcePath("resources/shaders/tree_inst.frag"));
    if (!okTreeShader) std::cerr << "ERROR: tree shader failed\n";

    treeInstancer.GenerateInstances(6, -70.0f, 70.0f, -70.0f, 70.0f, terrain, 1.6f, 2.4f);
    if (okTreeLive) treeInstancer.UploadInstancesToGPU(treeMeshLive);
    if (okTreeDead) {
        if (okTreeLive) treeInstancer.BindInstanceAttribs(treeMeshDead);
        else treeInstancer.UploadInstancesToGPU(treeMeshDead);
    }
    treeInstanceCount = (GLsizei)treeInstancer.InstanceCount();

    std::vector<std::string> faces = {
        GetResourcePath("resources/skybox/right.png"),
        GetResourcePath("resources/skybox/left.png"),
        GetResourcePath("resources/skybox/top.png"),
        GetResourcePath("resources/skybox/bottom.png"),
        GetResourcePath("resources/skybox/front.png"),
        GetResourcePath("resources/skybox/back.png")
    };
    if (!sky.Load(faces)) std::cerr << "Warning: Skybox failed to load\n";

    terrainDefaultTex = terrain.GetTexture();
    bool dummyAlpha = false;
    sandTexture = LoadTexture2D(GetResourcePath("resources/textures/sand.jpg"), dummyAlpha);
    if (!sandTexture) std::cerr << "Warning: failed to load sand texture\n";

    std::vector<std::string> deadFaces = {
        GetResourcePath("resources/skybox_dry/right.png"),
        GetResourcePath("resources/skybox_dry/left.png"),
        GetResourcePath("resources/skybox_dry/top.png"),
        GetResourcePath("resources/skybox_dry/bottom.png"),
        GetResourcePath("resources/skybox_dry/front.png"),
        GetResourcePath("resources/skybox_dry/back.png")
    };
    if (!skyDead.Load(deadFaces)) std::cerr << "Warning: failed to load skybox_dry\n";

    okSunShader = sunShader.LoadFromFiles(
        GetResourcePath("resources/shaders/sun.vert"),
        GetResourcePath("resources/shaders/sun.frag"));
    if (!okSunShader) std::cerr << "ERROR: sun shader failed\n";

    CreatePostResources(WIN_W, WIN_H);
    CreateShadowResources();
    CreateEnvCubemapResources();
    postShader.LoadFromFiles(
        GetResourcePath("resources/shaders/post.vs"),
        GetResourcePath("resources/shaders/post.fs"));

    okShadowShader = shadowShader.LoadFromFiles(
        GetResourcePath("resources/shaders/shadow.vert"),
        GetResourcePath("resources/shaders/shadow.frag"));
    if (!okShadowShader) std::cerr << "ERROR: shadow shader failed\n";

    okShadowInstShader = shadowInstShader.LoadFromFiles(
        GetResourcePath("resources/shaders/shadow_inst.vert"),
        GetResourcePath("resources/shaders/shadow_inst.frag"));
    if (!okShadowInstShader) std::cerr << "ERROR: shadow instanced shader failed\n";

    reflectiveSphere = CreateUVSphere(48, 48, 6.0f);
    reflectiveSphere.model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 40.0f, 0.0f));
    reflectiveSphere.model = glm::scale(reflectiveSphere.model, glm::vec3(2.0f));
    sunSphere = CreateUVSphere(24, 24, 15.0f);

    gCamera.mode = CamMode::AUTO;
    gCamera.pos = glm::vec3(0.0f, 30.0f, 80.0f);

    {
        unsigned char px[3] = { 0, 0, 0 };
        glGenTextures(1, &blackTex);
        glBindTexture(GL_TEXTURE_2D, blackTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    gSpot.position = gCamera.pos + glm::vec3(0.0f, 0.5f, 0.0f);
    gSpot.direction = gCamera.front;
    gSpot.enabled = true;

    auto startTime = std::chrono::high_resolution_clock::now();
    lastFrameTime = 0.0f;

    while (!glfwWindowShouldClose(gWindow)) {
        auto now = std::chrono::high_resolution_clock::now();
        float t = std::chrono::duration<float>(now - startTime).count();
        float delta = t - lastFrameTime;
        lastFrameTime = t;
        globalTime = t;

        process_free_camera_input(delta);
        if (gCamera.mode == CamMode::AUTO) gCamera.UpdateAuto(globalTime);
        UpdateTimeJump(delta);

        float aspect = (float)WIN_W / (float)WIN_H;
        glm::mat4 view = gCamera.GetViewMatrix();
        glm::mat4 proj = gCamera.GetProjection(aspect);

        // day / night from a slow sun orbit
        const float dayLength = 180.0f;
        float cycle = fmod(globalTime / dayLength, 1.0f);
        float sunAngle = cycle * glm::two_pi<float>();
        glm::vec3 sunDir = glm::normalize(glm::vec3(cos(sunAngle), sin(sunAngle), 0.25f));
        glm::vec3 sunPos = sunDir * 500.0f;
        float dayFactor = glm::clamp((sunDir.y + 0.1f) / 1.1f, 0.0f, 1.0f);

        glm::vec3 sunColor = glm::mix(glm::vec3(0.05f, 0.08f, 0.2f), glm::vec3(1.0f, 0.95f, 0.85f), dayFactor);
        glm::vec3 sunObjectColor = glm::vec3(1.0f, 1.0f, 0.8f) * (dayFactor * 2.0f + 0.5f);
        glm::vec3 ambient = glm::mix(glm::vec3(0.06f), glm::vec3(0.25f), dayFactor);
        ambient += (1.0f - dayFactor) * glm::vec3(0.02f, 0.03f, 0.06f) * 0.8f;

        glm::mat4 lightSpace = ComputeLightSpaceMatrix(sunDir);
        float shadowStrength = glm::clamp(dayFactor * 1.15f, 0.0f, 0.85f);

        bool useDeadTrees = false;
        const MeshGL_Model* activeTree = ActiveTreeMesh(useDeadTrees);
        float treeMeshScale = useDeadTrees ? 0.825f : 1.0f;

        // 1) shadow pass
        if (shadowFBO && (okShadowShader || okShadowInstShader)) {
            glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
            glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(2.0f, 4.0f);
            glCullFace(GL_FRONT);

            if (okShadowShader && okTerrain) {
                shadowShader.Use();
                shadowShader.SetMat4("uLightSpace", lightSpace);
                shadowShader.SetMat4("uModel", terrain.model);
                terrain.Draw();
            }

            if (okShadowInstShader && activeTree && treeInstanceCount > 0) {
                shadowInstShader.Use();
                shadowInstShader.SetMat4("uLightSpace", lightSpace);
                shadowInstShader.SetFloat("uMeshScale", treeMeshScale);
                shadowInstShader.SetInt("uTex", 0);
                glCullFace(GL_BACK);
                treeInstancer.DrawInstanced(*activeTree, treeInstanceCount);
                glCullFace(GL_FRONT);
            }

            glCullFace(GL_BACK);
            glDisable(GL_POLYGON_OFFSET_FILL);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, WIN_W, WIN_H);
        }

        // 2) refresh the chrome ball's reflection (on jump, or every few frames)
        GLuint skyCubemapForEnv = ActiveSkyCubemap();
        ++envCubeFrameCounter;
        if (envCubeForceUpdate || !envCubeReady || (envCubeFrameCounter % 8) == 0) {
            UpdateEnvCubemap(sunPos, sunColor, ambient, dayFactor,
                treeMeshScale, activeTree, skyCubemapForEnv);
            envCubeForceUpdate = false;
        }

        // 3) main scene
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
        glViewport(0, 0, WIN_W, WIN_H);
        glClearColor(0.53f, 0.80f, 0.92f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);

        if (okTerrainShader && okTerrain) {
            terrainShader.Use();
            terrainShader.SetMat4("uView", view);
            terrainShader.SetMat4("uProj", proj);
            terrainShader.SetMat4("uModel", terrain.model);
            terrainShader.SetMat4("uLightSpace", lightSpace);

            gSpot.position = gCamera.pos + glm::vec3(0.0f, 0.5f, 0.0f);
            gSpot.direction = gCamera.front;
            UploadSpotToShader(terrainShader, "spot", gSpot);

            terrainShader.SetVec3("lightPos", sunPos);
            terrainShader.SetVec3("viewPos", gCamera.pos);
            terrainShader.SetVec3("lightColor", sunColor);
            terrainShader.SetVec3("ambientColor", ambient);
            terrainShader.SetFloat("uShadowStrength", shadowStrength);
            terrainShader.SetFloat("uSpecularStrength", jumpAssetsActive ? 0.08f : 0.025f);
            terrainShader.SetFloat("uShininess", jumpAssetsActive ? 16.0f : 8.0f);
            terrainShader.SetInt("uTex", 0);
            terrainShader.SetInt("uShadowMap", 2);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, terrain.GetTexture());
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, shadowDepthTex);
            terrain.Draw();
        }

        if (okTreeShader && treeInstanceCount > 0 && activeTree && activeTree->VAO != 0) {
            treeShader.Use();
            treeShader.SetMat4("uView", view);
            treeShader.SetMat4("uProj", proj);
            treeShader.SetMat4("uLightSpace", lightSpace);
            treeShader.SetVec3("lightPos", sunPos);
            treeShader.SetVec3("lightColor", sunColor);
            treeShader.SetVec3("ambientColor", ambient);
            treeShader.SetVec3("viewPos", gCamera.pos);
            treeShader.SetFloat("uShadowStrength", shadowStrength);
            treeShader.SetInt("uTex", 0);
            treeShader.SetInt("uShadowMap", 2);
            treeShader.SetFloat("uMeshScale", treeMeshScale);

            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, shadowDepthTex);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            treeInstancer.DrawInstanced(*activeTree, treeInstanceCount);
            glDisable(GL_BLEND);
        }

        GLuint cubemapToUse = ActiveSkyCubemap();

        if (okEnvShader) {
            envShader.Use();
            envShader.SetMat4("uView", view);
            envShader.SetMat4("uProj", proj);
            envShader.SetMat4("uModel", reflectiveSphere.model);
            envShader.SetVec3("viewPos", gCamera.pos);
            envShader.SetFloat("uDayFactor", glm::max(dayFactor, 0.65f));
            envShader.SetVec3("baseColor", glm::vec3(0.95f, 0.85f, 0.7f));
            envShader.SetFloat("metal", 1.0f);
            envShader.SetFloat("roughness", 0.12f);

            GLuint reflectionMap = (envCubeReady && envCubemap) ? envCubemap : cubemapToUse;
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_CUBE_MAP, reflectionMap);
            envShader.SetInt("skybox", 1);

            glBindVertexArray(reflectiveSphere.VAO);
            glDrawElements(GL_TRIANGLES, reflectiveSphere.indexCount, GL_UNSIGNED_INT, 0);
            glBindVertexArray(0);
        }

        if (okSkyShader) {
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_FALSE);
            skyShader.Use();
            skyShader.SetMat4("uView", glm::mat4(glm::mat3(view)));
            skyShader.SetMat4("uProj", proj);
            skyShader.SetFloat("uDayFactor", dayFactor);
            skyShader.SetInt("skybox", 0);
            skyShader.SetInt("uStars", 1);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapToUse);
            sky.Draw(skyShader.ID, cubemapToUse);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, blackTex);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
        }

        if (okSunShader && dayFactor > 0.0f) {
            glDisable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            sunShader.Use();
            sunShader.SetMat4("uModel", glm::translate(glm::mat4(1.0f), sunPos));
            sunShader.SetMat4("uView", view);
            sunShader.SetMat4("uProj", proj);
            sunShader.SetVec3("uSunColor", sunObjectColor);
            glBindVertexArray(sunSphere.VAO);
            glDrawElements(GL_TRIANGLES, sunSphere.indexCount, GL_UNSIGNED_INT, 0);
            glBindVertexArray(0);
            glDisable(GL_BLEND);
            glEnable(GL_DEPTH_TEST);
        }

        // 4) post FX (time-jump look)
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_DEPTH_TEST);
        postShader.Use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sceneColorTex);
        postShader.SetInt("uScene", 0);
        postShader.SetFloat("uJump", jumpAnim);
        postShader.SetFloat("uTime", globalTime);
        glBindVertexArray(quadVAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        glfwSwapBuffers(gWindow);
        glfwPollEvents();
    }

    DestroyMesh(reflectiveSphere);
    DestroyMesh(sunSphere);
    if (blackTex) glDeleteTextures(1, &blackTex);
    if (sceneColorTex) glDeleteTextures(1, &sceneColorTex);
    if (sceneDepthRBO) glDeleteRenderbuffers(1, &sceneDepthRBO);
    if (sceneFBO) glDeleteFramebuffers(1, &sceneFBO);
    if (quadVBO) glDeleteBuffers(1, &quadVBO);
    if (quadVAO) glDeleteVertexArrays(1, &quadVAO);
    if (sandTexture) glDeleteTextures(1, &sandTexture);
    if (shadowDepthTex) glDeleteTextures(1, &shadowDepthTex);
    if (shadowFBO) glDeleteFramebuffers(1, &shadowFBO);
    if (envCubemap) glDeleteTextures(1, &envCubemap);
    if (envCubeDepthRBO) glDeleteRenderbuffers(1, &envCubeDepthRBO);
    if (envCubeFBO) glDeleteFramebuffers(1, &envCubeFBO);

    glfwTerminate();
    return 0;
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    WIN_W = width;
    WIN_H = height;
    glViewport(0, 0, width, height);
    CreatePostResources(width, height);
}

void mouse_callback(GLFWwindow* window, double xpos, double ypos) {
    if (gCamera.mode != CamMode::FREE) return;

    static bool firstMouse = true;
    static double lastX = 0.0, lastY = 0.0;
    if (firstMouse) { lastX = xpos; lastY = ypos; firstMouse = false; }

    float dx = (float)(xpos - lastX);
    float dy = (float)(lastY - ypos);
    lastX = xpos;
    lastY = ypos;
    gCamera.ProcessMouseMovement(dx, dy);
}

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_F && action == GLFW_PRESS) {
        gCamera.mode = (gCamera.mode == CamMode::AUTO) ? CamMode::FREE : CamMode::AUTO;
        glfwSetInputMode(window, GLFW_CURSOR,
            gCamera.mode == CamMode::FREE ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }

    // T starts / reverses the time jump
    if (key == GLFW_KEY_T && action == GLFW_PRESS) {
        timeJumpOn = !timeJumpOn;
        jumpTarget = timeJumpOn ? 1.0f : 0.0f;
    }

    if (key >= 0 && key < 1024) {
        if (action == GLFW_PRESS) keysDown[key] = true;
        else if (action == GLFW_RELEASE) keysDown[key] = false;
    }

    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}
