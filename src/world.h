// Scene description types: objects, interactions, lights and the two rooms
#pragma once
#include "model.h"
#include <string>
#include <vector>
#include <map>

enum AnimType { ANIM_NONE, ANIM_TRANSLATE, ANIM_ROTATE, ANIM_SCALE, ANIM_COLOR };
enum IdleAnim { IDLE_NONE, IDLE_SWING, IDLE_SPIN, IDLE_DRIFT, IDLE_RATTLE };   // horror-mode motion
enum Collider { COL_NONE, COL_BOX, COL_CIRCLE };

struct Interaction {
    AnimType type = ANIM_NONE;
    std::string action;          // shown in the prompt, e.g. "Open the bay hatch"
    vec3 axis{0, 1, 0};          // translate direction or rotation axis (model space)
    float amount = 0;            // metres (translate), deg/s (rotate), extra scale (scale)
    float symmetry = 360;        // rotate: the model looks identical every N degrees
    vec3 color{1, 0.2f, 0.1f};   // colour target
    float range = 3;             // must be closer than this (metres) ...
    float angle = 35;            // ... and looking within this many degrees of the object
    float camYaw = 0, camPitch = 15, camZoom = 1;   // focus camera, relative to the object's front
    const char* sound = "click";
};

struct SceneObject {
    std::string label;
    Model* model = nullptr;
    vec3 pos;
    float yaw = 0;               // degrees, 0 = model front (+Z) faces world +Z
    float scale = 1;
    Collider collider = COL_BOX;
    float circleRadius = 0;
    Interaction inter;
    IdleAnim idle = IDLE_NONE;
    float idleAmount = 0, idleSpeed = 1;

    // runtime state
    mat4 world;
    float strength = 0;          // 0..1 animation envelope while interacting
    float spin = 0;              // accumulated rotation (degrees)
    float settleFrom = 0, settleTo = 0;
    float animTime = 0;
    float idlePhase = 0;         // accumulated horror-mode time
    vec3 tint{1, 1, 1};
    float boxMinX = 0, boxMaxX = 0, boxMinZ = 0, boxMaxZ = 0;
    bool interactive() const { return inter.type != ANIM_NONE; }
};

struct LightRig {
    int pointObject = -1, spotObject = -1;          // fixtures the lights are attached to
    vec3 pointLocal, spotLocal, spotLocalDir{0, -1, 0};
    float spotInner = 18, spotOuter = 28;           // degrees
    vec3 dirDirection{0, -1, 0};
    vec3 dirPalette[4], pointPalette[4], spotPalette[4];
    std::string dirNames[4], pointNames[4], spotNames[4];
};

struct Scene {
    std::string name;
    Model* shell = nullptr;
    float minX, maxX, minZ, maxZ, height;
    std::vector<SceneObject> objects;
    LightRig lights;
    vec3 ambient{0.05f, 0.055f, 0.07f};
    vec3 fogColor{0.01f, 0.012f, 0.02f};
    float fogDensity = 0.03f;
    bool sideFromEast = true;    // which wall the SIDE view camera looks through
    vec3 startPos; float startYaw = 0;
    // player state is remembered per scene so switching back resumes where you were
    vec3 playerPos; float playerYaw = 0, playerPitch = 0;
};

// Loads (or returns the already-loaded) model assets/models/<name>.obj
Model* getModel(const std::string& name);
void buildScenes(std::vector<Scene>& scenes);
