// Hollow Knight card game scene
// Controls: 1 = top-down camera, 2 = player camera, G = play a random card, ESC = quit
#include "libs/glad_loader_docs.h"
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <vector>
#include <array>
#include <string>
#include <random>
#include <chrono>
#include <memory>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <ctime>
#include "tools/Polygon.h"
#include "tools/Mesh3D.h"
#include <learnopengl/shader_m.h>
#include <learnopengl/model.h>
#include "stb_image.h"

using namespace std;
using namespace glm;

// Resource paths, relative to the executable (CMake copies GLProject/ next to it).
// An empty or broken texture path is reported and rendered magenta.
const string CARD_FACE_PATHS[5] = {
    "./textures/ACE.jpg",
    "./textures/JACK.jpg",
    "./textures/QUEEN.jpg",
    "./textures/KING.jpg",
    "./textures/JOKER.jpg",
};
const string CARD_BACK_PATH = "./textures/Back Card.jpg";
const string POSTER_PATH = "./textures/Hollow Knight Poster.png";
const string WALLPAPER_PATH = "./textures/wall paper.jpg";
const string FLOOR_PATH = "./textures/wood floor.jpg";
const string TABLE_WOOD_PATH = "./textures/wood table.jpg";
const string DECOR_MODEL_PATH = "./models/The Knight Model.glb"; // the one imported decoration

int SCR_WIDTH = 1280;
int SCR_HEIGHT = 720;
float deltaTime = 0.0f;
float lastFrame = 0.0f;

void framebuffer_size_callback(GLFWwindow *window, int width, int height)
{
    SCR_WIDTH = width;
    SCR_HEIGHT = height;
    if (width > 0 && height > 0)
        glViewport(0, 0, width, height);
}

// Fires once per key press instead of on every frame the key is held.
struct KeyLatch
{
    int key;
    bool wasDown = false;
    bool pressed(GLFWwindow *w)
    {
        bool down = glfwGetKey(w, key) == GLFW_PRESS;
        bool edge = down && !wasDown;
        wasDown = down;
        return edge;
    }
};

GLuint makeSolidTexture(unsigned char r, unsigned char g, unsigned char b)
{
    unsigned char px[4] = {r, g, b, 255};
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

GLuint loadTexture(const string &label, const string &path, GLint wrap)
{
    if (path.empty())
    {
        cerr << "[Texture] " << label << " path is empty (showing magenta)\n";
        return makeSolidTexture(255, 0, 255);
    }
    int width, height, channels;
    unsigned char *data = stbi_load(path.c_str(), &width, &height, &channels, 0);
    if (!data)
    {
        cerr << "[Texture] " << label << " failed to load '" << path << "': " << stbi_failure_reason() << " (showing magenta)\n";
        return makeSolidTexture(255, 0, 255);
    }
    GLenum format = channels == 1 ? GL_RED : channels == 2 ? GL_RG
                                         : channels == 3   ? GL_RGB
                                                           : GL_RGBA;
    GLint internal = channels == 4 ? GL_RGBA8 : GL_RGB8;

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows of RGB images are not 4-byte aligned in general
    glTexImage2D(GL_TEXTURE_2D, 0, internal, width, height, 0, format, GL_UNSIGNED_BYTE, data);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLfloat maxAniso = 1.0f;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, std::min(8.0f, std::max(1.0f, maxAniso)));
    stbi_image_free(data);
    cout << "[Texture] " << label << " <- " << path << " (" << width << "x" << height << ", " << channels << " ch)\n";
    return tex;
}

struct Material
{
    GLuint texture;
    vec3 color; // tint, multiplied with the texture
    float shininess;
    float specular;
    vec3 emissive = vec3(0.0f);
};

bool gDepthPass = false; // true while rendering the shadow map

void applyMaterial(Shader &s, const Material &m)
{
    if (gDepthPass)
        return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m.texture);
    s.setVec3("objectColor", m.color);
    s.setFloat("material.shininess", m.shininess);
    s.setFloat("material.specularStrength", m.specular);
    s.setVec3("material.emissive", m.emissive);
}

void drawMesh(Shader &s, const Mesh3D &mesh, const mat4 &model, const Material &m)
{
    applyMaterial(s, m);
    mesh.draw(s, model);
}

// World units are metres, Y is up and the player sits on the +Z side of the table.
const float ROOM_X = 6.0f; // room spans x in [-6, 6]
const float ROOM_Z = 5.0f; // room spans z in [-5, 5]
const float ROOM_H = 4.0f;
const float TABLE_Y = 0.85f; // table top surface
const vec2 TABLE_SIZE(3.0f, 2.4f);
const float AREA_Z_OPPONENT = -0.78f;
const float AREA_Z_PLAYED = 0.00f;
const float AREA_Z_DECK = 0.78f;
const float CARD_W = 0.24f;
const float CARD_H = CARD_W * 1376.0f / 768.0f; // keeps the image aspect ratio
const float CARD_Y = TABLE_Y + 0.010f;          // just above the felt to avoid z-fighting
const float STAND_ANGLE = radians(72.0f);
const vec3 LAMP_POS(0.0f, 3.45f, 0.0f);
const vec3 POSTER_ORIGIN(-0.55f, 1.25f, -ROOM_Z); // bottom-left corner on the back wall
const float POSTER_W = 1.1f;
const float POSTER_H = POSTER_W * 1119.0f / 828.0f;
const vec3 CANDELABRA_POS(-2.1f, 0.0f, -3.7f);
const vec3 CLOCK_POS(2.3f, 0.0f, -ROOM_Z + 0.22f);
const float OPPONENT_HEIGHT = 1.6f;                          // the Knight, standing behind the opponent's edge
const float OPPONENT_FRONT_Z = -TABLE_SIZE.y * 0.5f - 0.12f; // its front never comes closer than this
// room-scale sketches on the floor beside the table, placed inside both camera views
const vec3 LAMPPOST_POS(-2.2f, 0.0f, -0.9f);
const vec3 SKETCH_TREE_POS(2.12f, 0.0f, -0.9f);

float easeInOut(float t)
{
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Card matrices are rebuilt from this state every frame and never accumulated,
// so switching cameras during an animation cannot leave a card in a wrong pose.
struct Card
{
    vec3 from = vec3(0), to = vec3(0); // bottom-edge centre of the card, which is also the stand-up pivot
    float fromYaw = 0, toYaw = 0;
    float t = 1.0f; // animation progress, 1 = arrived
    float duration = 1.0f;
    bool flying = false; // deck -> played move with arc, spin and scale pulse
};

array<Card, 5> cards;
vector<int> deckIds;
vector<int> playedIds;
mt19937 rng((unsigned)chrono::high_resolution_clock::now().time_since_epoch().count());

vec3 deckSlot(int i, int count)
{
    const float spacing = 0.32f;
    float x = (i - (count - 1) * 0.5f) * spacing;
    return vec3(x, CARD_Y, AREA_Z_DECK + CARD_H * 0.5f);
}

// 5 fixed slots filled left to right, so played cards never overlap
vec3 playedSlot(int k)
{
    const float spacing = 0.40f;
    return vec3((k - 2) * spacing, CARD_Y + 0.0005f * k, AREA_Z_PLAYED + CARD_H * 0.5f);
}

// pose without the flight effects; used as the start of a new move
void currentBase(const Card &c, vec3 &pos, float &yaw)
{
    float s = easeInOut(c.t);
    pos = mix(c.from, c.to, s);
    yaw = mix(c.fromYaw, c.toYaw, s);
}

void startMove(Card &c, vec3 target, float targetYaw, bool flying, float duration)
{
    currentBase(c, c.from, c.fromYaw);
    c.to = target;
    c.toYaw = targetYaw;
    c.t = 0.0f;
    c.duration = duration;
    c.flying = flying;
}

mat4 cardMatrix(const Card &c, float standAmount)
{
    vec3 pos;
    float yaw;
    currentBase(c, pos, yaw);
    float scaleFactor = 1.0f;
    if (c.flying && c.t < 1.0f)
    {
        float arc = sin(pi<float>() * c.t);
        pos.y += 0.35f * arc;
        yaw += two_pi<float>() * easeInOut(c.t); // one full turn, so it lands at the same angle
        scaleFactor = 1.0f + 0.15f * arc;
    }
    // T * Ry * Rx * S: the local origin is the card's bottom edge, so Rx stands it up on that edge
    mat4 M(1.0f);
    M = translate(M, pos);
    M = rotate(M, yaw, vec3(0, 1, 0));
    M = rotate(M, standAmount * STAND_ANGLE, vec3(1, 0, 0));
    M = scale(M, vec3(scaleFactor));
    return M;
}

void dealRandomCard()
{
    if (deckIds.empty())
    {
        cout << "[G] the deck is empty - nothing happens\n";
        return;
    }
    uniform_int_distribution<int> pick(0, (int)deckIds.size() - 1);
    int index = pick(rng);
    int id = deckIds[index];
    deckIds.erase(deckIds.begin() + index);
    playedIds.push_back(id);

    uniform_real_distribution<float> tilt(-0.07f, 0.07f); // slight natural yaw, too small to cause overlap
    startMove(cards[id], playedSlot((int)playedIds.size() - 1), tilt(rng), true, 1.1f);

    for (int i = 0; i < (int)deckIds.size(); i++)
        startMove(cards[deckIds[i]], deckSlot(i, (int)deckIds.size()), 0.0f, false, 0.45f);

    cout << "[G] card " << id + 1 << " played (" << deckIds.size() << " left in the deck)\n";
}

// Torn poster outline in local 2D coordinates (x in [0,W], y in [0,H]).
struct TornPoster
{
    vector<vec2> outline; // counter-clockwise silhouette
    vector<vec2> fibre;   // same outline with the torn points pushed out: the white paper edge
    vector<vec2> flap;    // torn piece folded back over the poster
    vec2 hingeA, hingeB;  // fold line of the flap
};

TornPoster buildTornPoster(float W, float H)
{
    TornPoster p;
    mt19937 g(1337); // fixed seed: the same tear on every run
    uniform_real_distribution<float> n(-1.0f, 1.0f);

    // the bottom-right corner is missing: the tear runs from the bottom edge to the right edge
    vec2 tearStart(0.42f * W, 0.0f);
    vec2 tearEnd(W, 0.40f * H);
    vec2 dir = tearEnd - tearStart;
    vec2 outward = normalize(vec2(dir.y, -dir.x));

    vector<vec2> tear;
    const int steps = 26;
    for (int i = 0; i <= steps; i++)
    {
        float t = float(i) / steps;
        vec2 q = tearStart + dir * t;
        if (i > 0 && i < steps)
        {
            float wobble = 0.03f * sin(t * 9.0f) + 0.016f * n(g);
            q += outward * wobble * W;
        }
        tear.push_back(q);
    }

    p.outline.push_back({0, 0});
    for (auto &q : tear)
        p.outline.push_back(q);
    p.outline.push_back({W, H});
    p.outline.push_back({0, H});

    p.fibre.push_back({0, 0});
    for (size_t i = 0; i < tear.size(); i++)
    {
        float extra = (i == 0 || i == tear.size() - 1) ? 0.0f : (0.010f + 0.006f * fabs(n(g))) * W;
        p.fibre.push_back(tear[i] + outward * extra);
    }
    p.fibre.push_back({W, H});
    p.fibre.push_back({0, H});

    p.hingeA = tear[9];
    p.hingeB = tear[16];
    p.flap.push_back(p.hingeA);
    for (int i = 10; i < 16; i++)
        p.flap.push_back(tear[i]);
    p.flap.push_back(p.hingeB);
    vec2 mid = (p.hingeA + p.hingeB) * 0.5f;
    p.flap.push_back(mid + outward * 0.13f * W + normalize(dir) * 0.05f * W);
    p.flap.push_back(mid + outward * 0.10f * W - normalize(dir) * 0.06f * W);
    return p;
}

// Triangle fan around the centroid, so the jagged (non-convex) outline still fills correctly.
PolygonWithTexture makeFan(const vector<vec2> &outline, float W, float H, float z, vec3 color)
{
    vec2 c(0.0f);
    for (auto &q : outline)
        c += q;
    c /= float(outline.size());
    vector<vec3> v;
    vector<vec2> uv;
    v.push_back(vec3(c, z));
    uv.push_back(c / vec2(W, H));
    for (auto &q : outline)
    {
        v.push_back(vec3(q, z));
        uv.push_back(q / vec2(W, H));
    }
    v.push_back(vec3(outline[0], z));
    uv.push_back(outline[0] / vec2(W, H));
    return PolygonWithTexture(v, uv, color);
}

PolygonWithTexture makeQuad(vec3 a, vec3 b, vec3 c, vec3 d, vec2 uvMax, vec3 color = vec3(1.0f))
{
    return PolygonWithTexture({a, b, c, d}, {{0, 0}, {uvMax.x, 0}, uvMax, {0, uvMax.y}}, color);
}

// Hand-drawn sketches: every stroke is traced twice with a little random wobble on each
// segment end, which gives the doubled, slightly broken line of a quick pen drawing.
// The vertices get an upward normal so the scene shader can light them like the table.
vector<float> sketchLines(const vector<vector<vec3>> &strokes, unsigned seed, float wobble)
{
    mt19937 g(seed);
    uniform_real_distribution<float> jitter(-wobble, wobble);
    vector<float> v;
    for (auto &stroke : strokes)
        for (int pass = 0; pass < 2; pass++)
            for (size_t i = 0; i + 1 < stroke.size(); i++)
                for (vec3 p : {stroke[i], stroke[i + 1]})
                {
                    p += vec3(jitter(g), jitter(g), jitter(g));
                    v.insert(v.end(), {p.x, p.y, p.z, 0, 1, 0, 0, 0});
                }
    return v;
}

vector<float> sketchPoints(const vector<vec3> &points)
{
    vector<float> v;
    for (auto &p : points)
        v.insert(v.end(), {p.x, p.y, p.z, 0, 1, 0, 0, 0});
    return v;
}

// closed ring around the Y axis; few points on purpose, so it stays loose and hand-made
vector<vec3> sketchRing(float r, float y, int n)
{
    vector<vec3> ring;
    for (int i = 0; i <= n; i++)
    {
        float a = two_pi<float>() * i / n;
        ring.push_back({r * cos(a), y, r * sin(a)});
    }
    return ring;
}

struct CameraPose
{
    vec3 eye, target, up;
    float fov;
};
// Looking straight down with up = (0,1,0) would make lookAt degenerate, so the top view uses
// up = (0,0,-1). Its eye sits slightly towards the opponent so the Knight's head stays in frame.
const CameraPose CAM_TOP = {vec3(0.0f, 3.30f, -0.25f), vec3(0.0f, TABLE_Y, -0.25f), vec3(0, 0, -1), 66.0f};
const CameraPose CAM_PLAYER = {vec3(0.0f, 1.62f, 2.25f), vec3(0.0f, 0.95f, -0.40f), vec3(0, 1, 0), 50.0f};

int main()
{
    if (!glfwInit())
    {
        cerr << "Failed to initialise GLFW\n";
        return -1;
    }
    glfwWindowHint(GLFW_SAMPLES, 4);
    GLFWwindow *window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "Hollow Knight Cards Game", NULL, NULL);
    if (!window)
    {
        cerr << "Failed to create the window\n";
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        cerr << "Failed to load OpenGL (glad)\n";
        return -1;
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);
    stbi_set_flip_vertically_on_load(true);

    { // GPU objects in this scope are destroyed before glfwTerminate()
        Shader sceneShader("./shaders/vs/CardGame.vs", "./shaders/fs/CardGame.fs");
        Shader depthShader("./shaders/vs/ShadowDepth.vs", "./shaders/fs/ShadowDepth.fs");

        GLuint faceTex[5];
        for (int i = 0; i < 5; i++)
            faceTex[i] = loadTexture("CARD_FACE_PATHS[" + to_string(i) + "]", CARD_FACE_PATHS[i], GL_CLAMP_TO_EDGE);
        GLuint backTex = loadTexture("CARD_BACK_PATH", CARD_BACK_PATH, GL_CLAMP_TO_EDGE);
        GLuint posterTex = loadTexture("POSTER_PATH", POSTER_PATH, GL_CLAMP_TO_EDGE);
        // mirrored repeat hides the seams of images that were not made to tile
        GLuint wallTex = loadTexture("WALLPAPER_PATH", WALLPAPER_PATH, GL_MIRRORED_REPEAT);
        GLuint floorTex = loadTexture("FLOOR_PATH", FLOOR_PATH, GL_MIRRORED_REPEAT);
        GLuint tableWoodTex = loadTexture("TABLE_WOOD_PATH", TABLE_WOOD_PATH, GL_MIRRORED_REPEAT);
        GLuint whiteTex = makeSolidTexture(255, 255, 255); // for colour-only materials

        const Material matFloor{floorTex, vec3(0.80f, 0.75f, 0.72f), 32.0f, 0.25f};
        const Material matWall{wallTex, vec3(0.74f, 0.78f, 0.88f), 8.0f, 0.05f};
        const Material matCeiling{whiteTex, vec3(0.05f, 0.05f, 0.07f), 4.0f, 0.0f};
        const Material matWood{tableWoodTex, vec3(1.35f, 0.95f, 0.70f), 48.0f, 0.45f};
        const Material matDarkWood{tableWoodTex, vec3(0.75f, 0.55f, 0.42f), 32.0f, 0.30f};
        const Material matBrass{whiteTex, vec3(0.62f, 0.47f, 0.22f), 96.0f, 0.90f};
        const Material matFeltDeck{whiteTex, vec3(0.05f, 0.17f, 0.18f), 4.0f, 0.03f};
        const Material matFeltPlay{whiteTex, vec3(0.24f, 0.045f, 0.06f), 4.0f, 0.03f};
        const Material matFeltOpp{whiteTex, vec3(0.07f, 0.07f, 0.10f), 4.0f, 0.03f};
        const Material matIron{whiteTex, vec3(0.13f, 0.12f, 0.12f), 64.0f, 0.70f};
        const Material matWax{whiteTex, vec3(0.93f, 0.88f, 0.74f), 16.0f, 0.15f, vec3(0.05f, 0.03f, 0.01f)};
        const Material matClockWood{tableWoodTex, vec3(0.95f, 0.60f, 0.45f), 64.0f, 0.55f};
        const Material matClockInside{whiteTex, vec3(0.045f, 0.035f, 0.035f), 8.0f, 0.05f};
        const Material matClockDial{whiteTex, vec3(0.80f, 0.76f, 0.64f), 32.0f, 0.30f, vec3(0.035f, 0.032f, 0.025f)};
        const Material matPaper{whiteTex, vec3(0.86f, 0.83f, 0.75f), 8.0f, 0.05f};
        const Material matShadow{whiteTex, vec3(0.015f, 0.015f, 0.02f), 2.0f, 0.0f};
        const Material matPoster{posterTex, vec3(1.0f), 24.0f, 0.12f};
        const Material matCard{whiteTex, vec3(1.0f), 32.0f, 0.35f}; // texture is bound per card
        const Material matBulb{whiteTex, vec3(1.0f), 1.0f, 0.0f, vec3(1.6f, 1.25f, 0.8f)};
        // sketch inks: mostly self-lit so the thin lines stay readable, with a little shading from the lamps
        auto inkMaterial = [&](vec3 ink, float glow)
        { return Material{whiteTex, ink * 0.35f, 1.0f, 0.0f, ink * glow}; };
        const Material inkIron = inkMaterial(vec3(0.55f, 0.65f, 0.82f), 0.50f);
        const Material inkBrass = inkMaterial(vec3(0.90f, 0.72f, 0.40f), 0.60f);
        const Material inkLumafly = inkMaterial(vec3(0.65f, 0.95f, 1.00f), 1.10f);
        const Material inkPlanter = inkMaterial(vec3(0.40f, 0.62f, 0.66f), 0.50f);
        const Material inkBark = inkMaterial(vec3(0.72f, 0.70f, 0.84f), 0.50f);
        const Material inkBlossom = inkMaterial(vec3(0.98f, 0.86f, 0.94f), 0.95f);

        // PolygonWithTexture::draw() sets objectColor from its constructor colour,
        // so every room polygon gets its tint when it is created.
        const float X = ROOM_X, Z = ROOM_Z, H = ROOM_H;
        vector<PolygonWithTexture> roomPolys;
        vector<const Material *> roomMats;
        // one floor image covers 2.4 x 1.6 m and one wallpaper image 3 x 4 m (their aspect ratios)
        roomPolys.push_back(makeQuad({-X, 0, Z}, {X, 0, Z}, {X, 0, -Z}, {-X, 0, -Z}, vec2(2 * X / 2.4f, 2 * Z / 1.6f), matFloor.color));
        roomMats.push_back(&matFloor);
        roomPolys.push_back(makeQuad({-X, 0, -Z}, {X, 0, -Z}, {X, H, -Z}, {-X, H, -Z}, vec2(2 * X / 3.0f, 1.0f), matWall.color)); // back
        roomPolys.push_back(makeQuad({X, 0, Z}, {-X, 0, Z}, {-X, H, Z}, {X, H, Z}, vec2(2 * X / 3.0f, 1.0f), matWall.color));     // front
        roomPolys.push_back(makeQuad({-X, 0, Z}, {-X, 0, -Z}, {-X, H, -Z}, {-X, H, Z}, vec2(2 * Z / 3.0f, 1.0f), matWall.color)); // left
        roomPolys.push_back(makeQuad({X, 0, -Z}, {X, 0, Z}, {X, H, Z}, {X, H, -Z}, vec2(2 * Z / 3.0f, 1.0f), matWall.color));     // right
        for (int i = 0; i < 4; i++)
            roomMats.push_back(&matWall);
        roomPolys.push_back(makeQuad({-X, H, -Z}, {X, H, -Z}, {X, H, Z}, {-X, H, Z}, vec2(1.0f), matCeiling.color));
        roomMats.push_back(&matCeiling);
        for (size_t i = 0; i < roomPolys.size(); i++)
        {
            GLuint t = roomMats[i]->texture;
            roomPolys[i].setTexture(t);
        }

        Mesh3D tableTop(Mesh3D::box({TABLE_SIZE.x, 0.08f, TABLE_SIZE.y}, 0.7f));
        Mesh3D tableLip(Mesh3D::box({TABLE_SIZE.x + 0.06f, 0.03f, TABLE_SIZE.y + 0.06f}, 0.7f));
        Mesh3D apronX(Mesh3D::box({TABLE_SIZE.x - 0.24f, 0.14f, 0.05f}, 0.7f));
        Mesh3D apronZ(Mesh3D::box({0.05f, 0.14f, TABLE_SIZE.y - 0.24f}, 0.7f));
        Mesh3D tableLeg(Mesh3D::lathe({{0, 0}, {0.065f, 0}, {0.065f, 0}, {0.065f, 0.05f}, {0.045f, 0.10f}, {0.035f, 0.28f}, {0.055f, 0.40f}, {0.035f, 0.50f}, {0.045f, 0.62f}, {0.06f, 0.66f}, {0.06f, 0.73f}, {0, 0.73f}}, 24));
        Mesh3D areaFrame(Mesh3D::box({2.36f, 0.006f, 0.68f}));
        Mesh3D areaFelt(Mesh3D::box({2.30f, 0.006f, 0.62f}));
        Mesh3D skirtX(Mesh3D::box({2 * X, 0.16f, 0.03f}, 0.8f));
        Mesh3D skirtZ(Mesh3D::box({0.03f, 0.16f, 2 * Z}, 0.8f));
        Mesh3D crownX(Mesh3D::box({2 * X, 0.10f, 0.06f}, 0.8f));
        Mesh3D crownZ(Mesh3D::box({0.06f, 0.10f, 2 * Z}, 0.8f));

        // Grandfather clock. Each static part is a mesh plus a matrix relative to the clock's
        // floor origin (front = +Z), so the whole clock is placed by CLOCK_POS alone.
        struct ClockPart
        {
            unique_ptr<Mesh3D> mesh;
            mat4 local;
            const Material *mat;
        };
        vector<ClockPart> clockParts;
        auto clockBox = [&](vec3 size, vec3 centre, const Material &m, mat4 extra = mat4(1.0f))
        {
            clockParts.push_back({make_unique<Mesh3D>(Mesh3D::box(size, 1.2f)), translate(mat4(1.0f), centre) * extra, &m});
        };
        auto clockMesh = [&](vector<float> data, mat4 local, const Material &m)
        {
            clockParts.push_back({make_unique<Mesh3D>(data), local, &m});
        };
        const mat4 faceFront = rotate(mat4(1.0f), radians(90.0f), vec3(1, 0, 0)); // Y-axis lathe -> facing +Z
        const vec3 dialCentre(0.0f, 1.69f, 0.16f);
        // feet, plinth with a raised panel, base moulding
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sz = -1; sz <= 1; sz += 2)
                clockMesh(Mesh3D::sphere(1.0f, 16, 10), translate(mat4(1), {sx * 0.26f, 0.04f, sz * 0.14f}) * scale(mat4(1), {0.05f, 0.04f, 0.05f}), matClockWood);
        clockBox({0.62f, 0.30f, 0.36f}, {0, 0.22f, 0}, matClockWood);
        clockBox({0.44f, 0.18f, 0.02f}, {0, 0.22f, 0.185f}, matClockWood);
        clockBox({0.66f, 0.04f, 0.40f}, {0, 0.39f, 0}, matClockWood);
        // trunk with a framed window onto the pendulum
        clockBox({0.44f, 0.98f, 0.02f}, {0, 0.90f, -0.13f}, matClockInside);
        clockBox({0.03f, 0.98f, 0.30f}, {-0.235f, 0.90f, 0}, matClockWood);
        clockBox({0.03f, 0.98f, 0.30f}, {0.235f, 0.90f, 0}, matClockWood);
        clockBox({0.07f, 0.98f, 0.03f}, {-0.215f, 0.90f, 0.145f}, matClockWood);
        clockBox({0.07f, 0.98f, 0.03f}, {0.215f, 0.90f, 0.145f}, matClockWood);
        clockBox({0.40f, 0.07f, 0.03f}, {0, 0.445f, 0.145f}, matClockWood);
        clockBox({0.40f, 0.07f, 0.03f}, {0, 1.355f, 0.145f}, matClockWood);
        clockBox({0.64f, 0.05f, 0.38f}, {0, 1.415f, 0}, matClockWood);
        // weights on chains
        for (int sx = -1; sx <= 1; sx += 2)
        {
            clockMesh(Mesh3D::cylinder(0.032f, 0.22f, 20), translate(mat4(1), {sx * 0.11f, 0.98f, -0.04f}), matBrass);
            clockBox({0.004f, 0.17f, 0.004f}, {sx * 0.11f, 1.285f, -0.04f}, matIron);
        }
        // hood: columns, cornice, broken pediment, finials
        clockBox({0.56f, 0.50f, 0.32f}, {0, 1.69f, 0}, matClockWood);
        for (int sx = -1; sx <= 1; sx += 2)
        {
            clockMesh(Mesh3D::cylinder(0.022f, 0.50f, 20), translate(mat4(1), {sx * 0.29f, 1.44f, 0.17f}), matBrass);
            clockBox({0.06f, 0.03f, 0.06f}, {sx * 0.29f, 1.955f, 0.17f}, matBrass);
        }
        clockBox({0.68f, 0.05f, 0.42f}, {0, 1.985f, 0}, matClockWood);
        clockBox({0.38f, 0.045f, 0.40f}, {-0.16f, 2.06f, 0}, matClockWood, rotate(mat4(1), radians(18.0f), vec3(0, 0, 1)));
        clockBox({0.38f, 0.045f, 0.40f}, {0.16f, 2.06f, 0}, matClockWood, rotate(mat4(1), radians(-18.0f), vec3(0, 0, 1)));
        const vector<vec2> finialProfile = {{0, 0}, {0.03f, 0}, {0.03f, 0.01f}, {0.018f, 0.03f}, {0.035f, 0.06f}, {0.02f, 0.09f}, {0.008f, 0.12f}, {0, 0.13f}};
        clockMesh(Mesh3D::lathe(finialProfile, 20), translate(mat4(1), {0, 2.11f, 0}), matBrass);
        clockMesh(Mesh3D::lathe(finialProfile, 20), translate(mat4(1), {-0.30f, 2.01f, 0}) * scale(mat4(1), vec3(0.8f)), matBrass);
        clockMesh(Mesh3D::lathe(finialProfile, 20), translate(mat4(1), {0.30f, 2.01f, 0}) * scale(mat4(1), vec3(0.8f)), matBrass);
        // dial: brass plate, ivory disc, bezel, chapter ring, hour markers
        clockBox({0.48f, 0.46f, 0.01f}, dialCentre + vec3(0, 0, 0.003f), matBrass);
        clockMesh(Mesh3D::cylinder(0.19f, 0.012f, 48), translate(mat4(1), dialCentre) * faceFront, matClockDial);
        clockMesh(Mesh3D::torus(0.19f, 0.012f, 48, 8), translate(mat4(1), dialCentre + vec3(0, 0, 0.014f)) * faceFront, matBrass);
        clockMesh(Mesh3D::torus(0.155f, 0.003f, 48, 6), translate(mat4(1), dialCentre + vec3(0, 0, 0.0135f)) * faceFront, matIron);
        for (int k = 0; k < 12; k++)
            clockBox({k % 3 == 0 ? 0.016f : 0.009f, 0.032f, 0.004f}, dialCentre + vec3(0, 0, 0.014f), matIron,
                     rotate(mat4(1), radians(-30.0f * k), vec3(0, 0, 1)) * translate(mat4(1), {0, 0.135f, 0}));
        // moving parts, animated every frame
        Mesh3D clockHourHand(Mesh3D::box({0.014f, 0.10f, 0.003f}));
        Mesh3D clockMinuteHand(Mesh3D::box({0.009f, 0.15f, 0.003f}));
        Mesh3D clockHandCap(Mesh3D::sphere(0.012f, 12, 8));
        Mesh3D clockPendulumRod(Mesh3D::box({0.010f, 0.80f, 0.006f}));
        Mesh3D clockPendulumBob(Mesh3D::lathe({{0, 0}, {0.075f, 0}, {0.075f, 0}, {0.075f, 0.008f}, {0.05f, 0.014f}, {0, 0.016f}}, 40));

        // wrought-iron candelabra
        Mesh3D candelaStem(Mesh3D::lathe({{0, 0}, {0.22f, 0}, {0.22f, 0}, {0.22f, 0.03f}, {0.16f, 0.06f}, {0.06f, 0.12f}, {0.035f, 0.20f}, {0.03f, 0.60f}, {0.055f, 0.65f}, {0.03f, 0.70f}, {0.028f, 1.20f}, {0.05f, 1.25f}, {0.03f, 1.30f}, {0.03f, 1.40f}, {0, 1.40f}}, 32));
        Mesh3D candelaArm(Mesh3D::torus(0.30f, 0.014f, 48, 8));
        Mesh3D candelaBar(Mesh3D::box({0.62f, 0.026f, 0.026f}));
        Mesh3D candelaCup(Mesh3D::lathe({{0, 0}, {0.015f, 0}, {0.04f, 0.03f}, {0.055f, 0.06f}, {0.055f, 0.065f}, {0, 0.065f}}, 24));
        Mesh3D candle(Mesh3D::cylinder(0.026f, 1.0f, 20)); // scaled in Y per candle
        Mesh3D flame(Mesh3D::sphere(1.0f, 16, 10));

        auto shifted = [](vector<vec3> pts, vec3 offset)
        {
            for (auto &p : pts)
                p += offset;
            return pts;
        };

        // Left sketch: a City of Tears style lamp post. Stepped base, double-stroked post with two
        // knots, an arm curling towards the table and a hanging lantern cage full of lumaflies.
        vector<vector<vec3>> postStrokes = {
            sketchRing(0.22f, 0.00f, 9), sketchRing(0.15f, 0.07f, 8), sketchRing(0.07f, 0.16f, 7), {{-0.02f, 0.16f, 0}, {-0.01f, 0.70f, 0.01f}, {-0.025f, 1.25f, 0}, {-0.015f, 1.95f, 0}}, {{0.02f, 0.16f, 0}, {0.03f, 0.70f, -0.01f}, {0.015f, 1.25f, 0}, {0.025f, 1.95f, 0}}, sketchRing(0.055f, 0.90f, 6), sketchRing(0.05f, 1.55f, 6), {{0, 1.95f, 0}, {0.12f, 2.07f, 0}, {0.28f, 2.09f, 0}, {0.42f, 2.02f, 0}, {0.45f, 1.92f, 0}}, {{0, 1.95f, 0}, {-0.08f, 2.05f, 0}, {-0.04f, 2.13f, 0}, {0.03f, 2.10f, 0}, {0.02f, 2.04f, 0}}};
        const vec3 lanternTop(0.45f, 1.86f, 0.0f);
        vector<vector<vec3>> lanternStrokes = {
            {{0.45f, 1.92f, 0}, lanternTop},
            shifted(sketchRing(0.07f, 0.00f, 7), lanternTop),
            shifted(sketchRing(0.11f, -0.14f, 8), lanternTop),
            shifted(sketchRing(0.07f, -0.28f, 7), lanternTop)};
        for (int k = 0; k < 4; k++)
        {
            float a = radians(45.0f + 90.0f * k);
            vec3 d(cos(a), 0, sin(a));
            lanternStrokes.push_back({lanternTop + d * 0.07f, lanternTop + d * 0.11f + vec3(0, -0.14f, 0),
                                      lanternTop + d * 0.07f + vec3(0, -0.28f, 0), lanternTop + vec3(0, -0.34f, 0)});
        }
        vector<vec3> lumaflies;
        {
            mt19937 g(5);
            uniform_real_distribution<float> u(-1.0f, 1.0f);
            for (int i = 0; i < 12; i++) // most inside the cage, a few drifting out
            {
                float spread = i < 8 ? 0.06f : 0.30f;
                lumaflies.push_back(lanternTop + vec3(u(g) * spread, -0.14f + u(g) * (i < 8 ? 0.08f : 0.25f), u(g) * spread));
            }
        }
        Mesh3D lampPostLines(sketchLines(postStrokes, 11, 0.010f), GL_LINES);
        Mesh3D lampLanternLines(sketchLines(lanternStrokes, 13, 0.006f), GL_LINES);
        Mesh3D lampLumaflies(sketchPoints(lumaflies), GL_POINTS);

        // Right sketch: a pale tree with curling branches in a wide planter, blossoms as points.
        vector<vector<vec3>> planterStrokes = {sketchRing(0.24f, 0.00f, 9), sketchRing(0.30f, 0.42f, 10), sketchRing(0.32f, 0.46f, 10)};
        for (int k = 0; k < 6; k++)
        {
            float a = radians(15.0f + 60.0f * k);
            vec3 d(cos(a), 0, sin(a));
            planterStrokes.push_back({d * 0.24f, d * 0.30f + vec3(0, 0.42f, 0)});
        }
        vector<vector<vec3>> treeStrokes = {
            {{-0.03f, 0.46f, 0}, {0.00f, 0.80f, 0.02f}, {-0.05f, 1.10f, 0}, {0.00f, 1.40f, 0}},
            {{0.03f, 0.46f, 0}, {0.05f, 0.80f, -0.01f}, {-0.01f, 1.10f, 0}, {0.03f, 1.40f, 0}}};
        vector<vec3> blossoms;
        {
            mt19937 g(9);
            uniform_real_distribution<float> u(-1.0f, 1.0f);
            const vec3 up(0, 1, 0);
            // height on the trunk, direction (degrees), length
            const vec3 branches[6] = {{1.00f, 20, 0.55f}, {1.12f, 140, 0.50f}, {1.25f, 260, 0.45f}, {1.32f, 80, 0.40f}, {1.18f, 320, 0.50f}, {1.40f, 200, 0.35f}};
            for (const vec3 &b : branches)
            {
                vec3 d(cos(radians(b.y)), 0, sin(radians(b.y)));
                vec3 p0(0, b.x, 0);
                vec3 p1 = p0 + d * (b.z * 0.35f) + up * (b.z * 0.35f);
                vec3 p2 = p1 + d * (b.z * 0.30f) + up * (b.z * 0.45f);
                vector<vec3> branch = {p0, p1, p2};
                // the branch ends in a tightening spiral that starts exactly at p2
                vec3 c = p2 + d * 0.07f;
                for (int i = 1; i <= 7; i++)
                {
                    float t = pi<float>() - i * 0.75f;
                    float r = 0.07f - i * 0.007f;
                    branch.push_back(c + r * (cos(t) * d + sin(t) * up));
                }
                treeStrokes.push_back(branch);
                for (int i = 0; i < 6; i++)
                    blossoms.push_back(c + vec3(u(g), u(g), u(g)) * 0.11f);
            }
        }
        Mesh3D planterLines(sketchLines(planterStrokes, 23, 0.010f), GL_LINES);
        Mesh3D treeLines(sketchLines(treeStrokes, 37, 0.008f), GL_LINES);
        Mesh3D treeBlossoms(sketchPoints(blossoms), GL_POINTS);

        Mesh3D lampShade(Mesh3D::lathe({{0.29f, 0}, {0.28f, 0.01f}, {0.17f, 0.12f}, {0.08f, 0.22f}, {0.03f, 0.27f}, {0, 0.27f}}, 40));
        Mesh3D lampCord(Mesh3D::box({0.012f, 1.0f, 0.012f}));
        Mesh3D bulb(Mesh3D::sphere(0.055f, 20, 12));
        Mesh3D pictureLamp(Mesh3D::box({0.9f, 0.05f, 0.06f}));

        // The Knight (imported model) stands behind the opponent's edge, facing the player.
        // Its bounding box gives the scale (fixed height) and keeps its front clear of the table.
        unique_ptr<Model> decorModel;
        mat4 opponentModel(1.0f);
        if (!DECOR_MODEL_PATH.empty())
        {
            decorModel = make_unique<Model>(DECOR_MODEL_PATH);
            if (decorModel->meshes.empty())
            {
                cerr << "[Model] DECOR_MODEL_PATH '" << DECOR_MODEL_PATH << "' could not be loaded\n";
                decorModel.reset();
            }
            else
            {
                vec3 lo(1e9f), hi(-1e9f);
                for (auto &m : decorModel->meshes)
                    for (auto &v : m.vertices)
                    {
                        lo = glm::min(lo, v.Position);
                        hi = glm::max(hi, v.Position);
                    }
                // the model faces +X in its own space: turning it -90 degrees about Y makes it face
                // the player (+Z), so its +X side becomes the front that is kept clear of the table
                float sc = OPPONENT_HEIGHT / std::max(hi.y - lo.y, 1e-4f);
                vec3 anchor(hi.x, lo.y, (lo.z + hi.z) * 0.5f);
                opponentModel = translate(mat4(1), vec3(0.0f, 0.0f, OPPONENT_FRONT_Z)) * scale(mat4(1), vec3(sc)) *
                                rotate(mat4(1), radians(-90.0f), vec3(0, 1, 0)) * translate(mat4(1), -anchor);
                cout << "[Model] loaded " << DECOR_MODEL_PATH << "\n";
            }
        }

        // local card: bottom edge on the X axis, the card extends towards -Z
        const float hw = CARD_W * 0.5f;
        vector<PolygonWithTexture> cardFaces;
        for (int i = 0; i < 5; i++)
        {
            cardFaces.push_back(PolygonWithTexture(
                {{-hw, 0, 0}, {hw, 0, 0}, {hw, 0, -CARD_H}, {-hw, 0, -CARD_H}},
                {{0, 0}, {1, 0}, {1, 1}, {0, 1}}));
            cardFaces.back().setTexture(faceTex[i]);
        }
        // back face sits 1.5 mm below the front, u mirrored so it reads correctly from behind
        PolygonWithTexture cardBack({{-hw, -0.0015f, 0}, {hw, -0.0015f, 0}, {hw, -0.0015f, -CARD_H}, {-hw, -0.0015f, -CARD_H}},
                                    {{1, 0}, {0, 0}, {0, 1}, {1, 1}});
        cardBack.setTexture(backTex);

        for (int i = 0; i < 5; i++)
        {
            deckIds.push_back(i);
            cards[i].from = cards[i].to = deckSlot(i, 5);
            cards[i].t = 1.0f;
        }

        TornPoster tp = buildTornPoster(POSTER_W, POSTER_H);
        vector<vec2> shadowOutline = tp.outline;
        for (auto &q : shadowOutline)
            q += vec2(0.025f, -0.035f); // drop shadow on the wall
        PolygonWithTexture posterShadow = makeFan(shadowOutline, POSTER_W, POSTER_H, 0.004f, matShadow.color);
        PolygonWithTexture posterFibre = makeFan(tp.fibre, POSTER_W, POSTER_H, 0.008f, matPaper.color);
        PolygonWithTexture posterImage = makeFan(tp.outline, POSTER_W, POSTER_H, 0.012f, vec3(1.0f));
        PolygonWithTexture posterFlap = makeFan(tp.flap, POSTER_W, POSTER_H, 0.0f, matPaper.color * 1.1f);
        posterShadow.setTexture(whiteTex);
        posterFibre.setTexture(whiteTex);
        posterImage.setTexture(posterTex);
        posterFlap.setTexture(whiteTex);
        const mat4 posterBase = translate(mat4(1.0f), POSTER_ORIGIN);
        // fold the flap around its hinge line, out of the wall and back over the poster
        vec3 hingeAxis = normalize(vec3(tp.hingeB - tp.hingeA, 0.0f));
        mat4 flapModel = posterBase * translate(mat4(1.0f), vec3(tp.hingeA, 0.016f)) * rotate(mat4(1.0f), radians(-152.0f), hingeAxis) * translate(mat4(1.0f), vec3(-tp.hingeA, 0.0f));

        // shadow map rendered from the hanging lamp
        const int SHADOW_SIZE = 4096;
        GLuint shadowFBO, shadowTex;
        glGenFramebuffers(1, &shadowFBO);
        glGenTextures(1, &shadowTex);
        glBindTexture(GL_TEXTURE_2D, shadowTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE, SHADOW_SIZE, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        float border[] = {1.0f, 1.0f, 1.0f, 1.0f}; // outside the map counts as lit
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        bool shadowsOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (!shadowsOk)
            cerr << "[Shadow] framebuffer incomplete, shadows disabled\n";
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // the lamp looks straight down; the frustum covers the whole spot cone
        const mat4 lightProjection = perspective(radians(110.0f), 1.0f, 0.3f, 8.0f);
        const mat4 lightView = lookAt(LAMP_POS, LAMP_POS + vec3(0, -1, 0), vec3(0, 0, -1));
        const mat4 lightSpaceMatrix = lightProjection * lightView;

        sceneShader.use();
        sceneShader.setInt("texture_diffuse1", 0);
        sceneShader.setInt("shadowMap", 5); // Mesh::Draw of the model binds units from 0 upwards
        sceneShader.setBool("useShadows", shadowsOk);
        sceneShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
        sceneShader.setVec2("cardImageSize", vec2(768.0f, 1376.0f));
        sceneShader.setVec2("cardInset", vec2(4.0f, 14.0f));
        sceneShader.setFloat("cardRadius", 38.0f);
        sceneShader.setBool("roundedCard", false);

        int cameraMode = 1;
        float camBlend = 0.0f;    // 0 = top view, 1 = player view
        float standAmount = 0.0f; // 0 = cards flat, 1 = cards standing
        KeyLatch key1{GLFW_KEY_1}, key2{GLFW_KEY_2}, keyKp1{GLFW_KEY_KP_1}, keyKp2{GLFW_KEY_KP_2}, keyG{GLFW_KEY_G};

        cout << "\n=== Card Game ===  1: top-down camera   2: player camera   G: play a random card   ESC: quit\n\n";

        // used by both the shadow pass and the visible pass
        auto drawScene = [&](Shader &s, float time)
        {
            if (!gDepthPass)
            {
                // the room only receives shadows, so it is skipped in the depth pass
                for (size_t i = 0; i < roomPolys.size(); i++)
                {
                    applyMaterial(s, *roomMats[i]);
                    roomPolys[i].transformation(mat4(1.0f));
                    roomPolys[i].draw(s);
                }
                drawMesh(s, skirtX, translate(mat4(1), {0, 0.08f, -Z + 0.015f}), matDarkWood);
                drawMesh(s, skirtX, translate(mat4(1), {0, 0.08f, Z - 0.015f}), matDarkWood);
                drawMesh(s, skirtZ, translate(mat4(1), {-X + 0.015f, 0.08f, 0}), matDarkWood);
                drawMesh(s, skirtZ, translate(mat4(1), {X - 0.015f, 0.08f, 0}), matDarkWood);
                drawMesh(s, crownX, translate(mat4(1), {0, H - 0.05f, -Z + 0.03f}), matDarkWood);
                drawMesh(s, crownX, translate(mat4(1), {0, H - 0.05f, Z - 0.03f}), matDarkWood);
                drawMesh(s, crownZ, translate(mat4(1), {-X + 0.03f, H - 0.05f, 0}), matDarkWood);
                drawMesh(s, crownZ, translate(mat4(1), {X - 0.03f, H - 0.05f, 0}), matDarkWood);

                applyMaterial(s, matShadow);
                posterShadow.transformation(posterBase);
                posterShadow.draw(s);
                applyMaterial(s, matPaper);
                posterFibre.transformation(posterBase);
                posterFibre.draw(s);
                applyMaterial(s, matPoster);
                posterImage.transformation(posterBase);
                posterImage.draw(s);
                applyMaterial(s, matPaper);
                posterFlap.transformation(flapModel);
                posterFlap.draw(s);
                drawMesh(s, pictureLamp, translate(mat4(1), {0, POSTER_ORIGIN.y + POSTER_H + 0.12f, -Z + 0.06f}), matBrass);

                // the lamp surrounds the light itself, so it must not cast into the shadow map
                drawMesh(s, lampShade, translate(mat4(1), LAMP_POS - vec3(0, 0.07f, 0)), matBrass);
                drawMesh(s, lampCord, translate(mat4(1), {0, (H + LAMP_POS.y + 0.2f) * 0.5f, 0}) * scale(mat4(1), {1, H - LAMP_POS.y - 0.2f, 1}), matIron);
                drawMesh(s, bulb, translate(mat4(1), LAMP_POS), matBulb);
            }

            drawMesh(s, tableTop, translate(mat4(1), {0, TABLE_Y - 0.04f, 0}), matWood);
            drawMesh(s, tableLip, translate(mat4(1), {0, TABLE_Y - 0.065f, 0}), matDarkWood);
            drawMesh(s, apronX, translate(mat4(1), {0, TABLE_Y - 0.15f, TABLE_SIZE.y * 0.5f - 0.14f}), matDarkWood);
            drawMesh(s, apronX, translate(mat4(1), {0, TABLE_Y - 0.15f, -TABLE_SIZE.y * 0.5f + 0.14f}), matDarkWood);
            drawMesh(s, apronZ, translate(mat4(1), {TABLE_SIZE.x * 0.5f - 0.14f, TABLE_Y - 0.15f, 0}), matDarkWood);
            drawMesh(s, apronZ, translate(mat4(1), {-TABLE_SIZE.x * 0.5f + 0.14f, TABLE_Y - 0.15f, 0}), matDarkWood);
            for (int sx = -1; sx <= 1; sx += 2)
                for (int sz = -1; sz <= 1; sz += 2)
                    drawMesh(s, tableLeg, translate(mat4(1), {sx * (TABLE_SIZE.x * 0.5f - 0.16f), 0, sz * (TABLE_SIZE.y * 0.5f - 0.16f)}), matDarkWood);

            // the three areas: opponent (always empty), played, deck
            const float areaZ[3] = {AREA_Z_OPPONENT, AREA_Z_PLAYED, AREA_Z_DECK};
            const Material *felts[3] = {&matFeltOpp, &matFeltPlay, &matFeltDeck};
            // for (int a = 0; a < 3; a++)
            // {
            //     drawMesh(s, areaFrame, translate(mat4(1), {0, TABLE_Y + 0.003f, areaZ[a]}), matBrass);
            //     drawMesh(s, areaFelt, translate(mat4(1), {0, TABLE_Y + 0.006f, areaZ[a]}), *felts[a]);
            // }

            if (!gDepthPass)
            {
                applyMaterial(s, matCard);
                s.setBool("roundedCard", true);
            }
            for (int i = 0; i < 5; i++)
            {
                mat4 M = cardMatrix(cards[i], standAmount);
                cardFaces[i].transformation(M);
                cardFaces[i].draw(s);
                cardBack.transformation(M);
                cardBack.draw(s);
            }
            if (!gDepthPass)
                s.setBool("roundedCard", false);

            // the sketches are thin lines: they would only add noise to the shadow map
            if (!gDepthPass)
            {
                glLineWidth(3.0f);
                glPointSize(7.0f);
                mat4 L = translate(mat4(1), LAMPPOST_POS);
                drawMesh(s, lampPostLines, L, inkIron);
                drawMesh(s, lampLanternLines, L, inkBrass);
                drawMesh(s, lampLumaflies, L * translate(mat4(1), {0, 0.015f * sin(time * 2.3f), 0}), inkLumafly);
                mat4 R = translate(mat4(1), SKETCH_TREE_POS);
                drawMesh(s, planterLines, R, inkPlanter);
                drawMesh(s, treeLines, R, inkBark);
                drawMesh(s, treeBlossoms, R, inkBlossom);
                glLineWidth(1.0f);
                glPointSize(1.0f);
            }

            {
                mat4 B = translate(mat4(1), CLOCK_POS);
                for (auto &part : clockParts)
                    drawMesh(s, *part.mesh, B * part.local, *part.mat);

                // the hands show the computer's local time; a negative angle turns clockwise seen from +Z
                time_t now = std::time(nullptr);
                tm local = *std::localtime(&now);
                float minutes = local.tm_min + local.tm_sec / 60.0f;
                float hours = (local.tm_hour % 12) + minutes / 60.0f;
                mat4 D = B * translate(mat4(1), dialCentre);
                // rotate about the dial centre, then shift each hand so it pivots at its end
                drawMesh(s, clockHourHand, D * translate(mat4(1), {0, 0, 0.019f}) * rotate(mat4(1), -two_pi<float>() * hours / 12.0f, vec3(0, 0, 1)) * translate(mat4(1), {0, 0.04f, 0}), matIron);
                drawMesh(s, clockMinuteHand, D * translate(mat4(1), {0, 0, 0.023f}) * rotate(mat4(1), -two_pi<float>() * minutes / 60.0f, vec3(0, 0, 1)) * translate(mat4(1), {0, 0.065f, 0}), matIron);
                drawMesh(s, clockHandCap, D * translate(mat4(1), {0, 0, 0.026f}), matBrass);

                // one swing per second around the pivot
                float swing = radians(6.0f) * sin(pi<float>() * time);
                mat4 P = B * translate(mat4(1), {0, 1.39f, 0.03f}) * rotate(mat4(1), swing, vec3(0, 0, 1));
                drawMesh(s, clockPendulumRod, P * translate(mat4(1), {0, -0.40f, 0}), matBrass);
                drawMesh(s, clockPendulumBob, P * translate(mat4(1), {0, -0.80f, -0.008f}) * faceFront, matBrass);
            }

            {
                mat4 B = translate(mat4(1), CANDELABRA_POS);
                drawMesh(s, candelaStem, B, matIron);
                drawMesh(s, candelaBar, B * translate(mat4(1), {0, 1.36f, 0}), matIron);
                drawMesh(s, candelaArm, B * translate(mat4(1), {0, 1.36f, 0}) * rotate(mat4(1), radians(90.0f), vec3(1, 0, 0)) * scale(mat4(1), {1.0f, 1.0f, 0.55f}), matIron);
                const vec3 cupPos[3] = {{-0.30f, 1.38f, 0}, {0.0f, 1.40f, 0}, {0.30f, 1.38f, 0}};
                const float candleLen[3] = {0.17f, 0.24f, 0.19f};
                for (int c = 0; c < 3; c++)
                {
                    drawMesh(s, candelaCup, B * translate(mat4(1), cupPos[c]), matIron);
                    vec3 base = cupPos[c] + vec3(0, 0.05f, 0);
                    drawMesh(s, candle, B * translate(mat4(1), base) * scale(mat4(1), {1, candleLen[c], 1}), matWax);
                    if (!gDepthPass)
                    {
                        float flick = 1.0f + 0.12f * sin(time * 13.0f + c * 2.1f) + 0.06f * sin(time * 31.0f + c);
                        Material matFlame{whiteTex, vec3(1.0f), 1.0f, 0.0f, vec3(1.9f, 1.15f, 0.40f) * flick};
                        drawMesh(s, flame, B * translate(mat4(1), base + vec3(0, candleLen[c] + 0.035f, 0)) * scale(mat4(1), vec3(0.016f, 0.038f * flick, 0.016f)), matFlame);
                    }
                }
            }

            if (decorModel)
            {
                if (!gDepthPass)
                {
                    s.setVec3("objectColor", vec3(1.0f));
                    s.setFloat("material.shininess", 32.0f);
                    s.setFloat("material.specularStrength", 0.5f);
                    s.setVec3("material.emissive", vec3(0.0f));
                }
                s.setMat4("model", opponentModel);
                decorModel->Draw(s);
                glActiveTexture(GL_TEXTURE0);
            }
        };

        while (!glfwWindowShouldClose(window))
        {
            float currentFrame = static_cast<float>(glfwGetTime());
            deltaTime = std::min(currentFrame - lastFrame, 0.1f); // no big jump after a window drag
            lastFrame = currentFrame;

            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
                glfwSetWindowShouldClose(window, true);
            if (key1.pressed(window) | keyKp1.pressed(window))
            {
                cameraMode = 1;
                cout << "[1] top-down camera\n";
            }
            if (key2.pressed(window) | keyKp2.pressed(window))
            {
                cameraMode = 2;
                cout << "[2] player camera\n";
            }
            if (keyG.pressed(window))
                dealRandomCard();

            float target = cameraMode == 2 ? 1.0f : 0.0f;
            float step = deltaTime / 0.8f;
            camBlend = camBlend < target ? std::min(camBlend + step, target) : std::max(camBlend - step, target);
            standAmount = standAmount < target ? std::min(standAmount + deltaTime / 0.7f, target)
                                               : std::max(standAmount - deltaTime / 0.7f, target);
            for (auto &c : cards)
                if (c.t < 1.0f)
                {
                    c.t = std::min(c.t + deltaTime / c.duration, 1.0f);
                    if (c.t >= 1.0f)
                        c.flying = false;
                }

            int fbW, fbH;
            glfwGetFramebufferSize(window, &fbW, &fbH);
            if (fbW == 0 || fbH == 0) // minimised
            {
                glfwPollEvents();
                continue;
            }

            if (shadowsOk)
            {
                gDepthPass = true;
                glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
                glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO);
                glClear(GL_DEPTH_BUFFER_BIT);
                depthShader.use();
                depthShader.setMat4("lightSpaceMatrix", lightSpaceMatrix);
                drawScene(depthShader, currentFrame);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                gDepthPass = false;
            }

            glViewport(0, 0, fbW, fbH);
            glClearColor(0.02f, 0.02f, 0.03f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            sceneShader.use();

            float cb = easeInOut(camBlend);
            vec3 eye = mix(CAM_TOP.eye, CAM_PLAYER.eye, cb);
            vec3 tgt = mix(CAM_TOP.target, CAM_PLAYER.target, cb);
            vec3 up = normalize(mix(CAM_TOP.up, CAM_PLAYER.up, cb));
            float fov = mix(CAM_TOP.fov, CAM_PLAYER.fov, cb);
            mat4 projection = perspective(radians(fov), (float)fbW / (float)fbH, 0.1f, 50.0f);
            mat4 view = lookAt(eye, tgt, up);
            sceneShader.setMat4("projection", projection);
            sceneShader.setMat4("view", view);
            sceneShader.setVec3("viewPos", eye);

            // all lights are fixed in the room, so both camera modes see the same lighting
            sceneShader.setVec3("dirLight.direction", -0.3f, -1.0f, -0.2f);
            sceneShader.setVec3("dirLight.ambient", 0.055f, 0.06f, 0.08f);
            sceneShader.setVec3("dirLight.diffuse", 0.08f, 0.09f, 0.13f);
            sceneShader.setVec3("dirLight.specular", 0.10f, 0.10f, 0.12f);
            // candelabra flames
            float flick = 1.0f + 0.10f * sin(currentFrame * 13.0f) + 0.05f * sin(currentFrame * 31.0f);
            vec3 candleColor = vec3(1.0f, 0.58f, 0.25f) * 1.3f * flick;
            sceneShader.setVec3("pointLights[0].position", CANDELABRA_POS + vec3(0, 1.72f, 0.15f));
            sceneShader.setVec3("pointLights[0].ambient", candleColor * 0.05f);
            sceneShader.setVec3("pointLights[0].diffuse", candleColor);
            sceneShader.setVec3("pointLights[0].specular", candleColor);
            sceneShader.setFloat("pointLights[0].constant", 1.0f);
            sceneShader.setFloat("pointLights[0].linear", 0.22f);
            sceneShader.setFloat("pointLights[0].quadratic", 0.20f);
            // picture light above the poster
            vec3 pictureColor(1.0f, 0.86f, 0.65f);
            sceneShader.setVec3("pointLights[1].position", vec3(0, POSTER_ORIGIN.y + POSTER_H + 0.05f, -Z + 0.45f));
            sceneShader.setVec3("pointLights[1].ambient", pictureColor * 0.02f);
            sceneShader.setVec3("pointLights[1].diffuse", pictureColor);
            sceneShader.setVec3("pointLights[1].specular", pictureColor * 0.5f);
            sceneShader.setFloat("pointLights[1].constant", 1.0f);
            sceneShader.setFloat("pointLights[1].linear", 0.35f);
            sceneShader.setFloat("pointLights[1].quadratic", 0.45f);
            // soft light behind the player, for the faces of the standing cards
            vec3 rimColor(0.62f, 0.60f, 0.62f);
            sceneShader.setVec3("pointLights[2].position", vec3(0.0f, 2.4f, 3.3f));
            sceneShader.setVec3("pointLights[2].ambient", rimColor * 0.05f);
            sceneShader.setVec3("pointLights[2].diffuse", rimColor);
            sceneShader.setVec3("pointLights[2].specular", rimColor * 0.6f);
            sceneShader.setFloat("pointLights[2].constant", 1.0f);
            sceneShader.setFloat("pointLights[2].linear", 0.14f);
            sceneShader.setFloat("pointLights[2].quadratic", 0.07f);
            // hanging lamp over the table, the shadow caster
            sceneShader.setVec3("spotLight.position", LAMP_POS);
            sceneShader.setVec3("spotLight.direction", 0.0f, -1.0f, 0.0f);
            sceneShader.setVec3("spotLight.ambient", 0.02f, 0.016f, 0.012f);
            sceneShader.setVec3("spotLight.diffuse", 1.3f, 1.08f, 0.80f);
            sceneShader.setVec3("spotLight.specular", 1.0f, 0.9f, 0.75f);
            sceneShader.setFloat("spotLight.constant", 1.0f);
            sceneShader.setFloat("spotLight.linear", 0.045f);
            sceneShader.setFloat("spotLight.quadratic", 0.0075f);
            sceneShader.setFloat("spotLight.cutOff", cos(radians(34.0f)));
            sceneShader.setFloat("spotLight.outerCutOff", cos(radians(52.0f)));

            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, shadowTex);
            glActiveTexture(GL_TEXTURE0);

            drawScene(sceneShader, currentFrame);

            glfwSwapBuffers(window);
            glfwPollEvents();
        }

        for (auto &p : roomPolys)
            p.deleteBuffers();
        for (auto &p : cardFaces)
            p.deleteBuffers();
        cardBack.deleteBuffers();
        posterShadow.deleteBuffers();
        posterFibre.deleteBuffers();
        posterImage.deleteBuffers();
        posterFlap.deleteBuffers();
        GLuint texList[] = {faceTex[0], faceTex[1], faceTex[2], faceTex[3], faceTex[4], backTex, posterTex,
                            wallTex, floorTex, tableWoodTex, whiteTex, shadowTex};
        glDeleteTextures(sizeof(texList) / sizeof(GLuint), texList);
        glDeleteFramebuffers(1, &shadowFBO);
        glDeleteProgram(sceneShader.ID);
        glDeleteProgram(depthShader.ID);
    } // Mesh3D destructors run here, while the context still exists

    glfwTerminate();
    return 0;
}
