// =====================================================================================
//  DERELICT STATION  -  DMET 502 Computer Graphics, Project 2 (3D World Navigation)
//  Modern OpenGL 3.3 core profile, Win32 window, no third-party libraries.
//
//  This file holds the game itself:
//    1. settings and game state
//    2. object animation (model matrices)
//    3. collisions
//    4. cameras
//    5. interactions with objects (press E)
//    6. lights
//    7. drawing the 3D world
//    8. drawing the HUD (2D overlay)
//    9. updating the game every frame (keyboard / mouse)
//   10. the window, the self-test and WinMain
// =====================================================================================
#include "gl_loader.h"
#include "mathlib.h"
#include "shader.h"
#include "model.h"
#include "hud.h"
#include "audio.h"
#include "world.h"
#include <windowsx.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <algorithm>

std::string g_assetDir;            // ".../assets/"  (also used by scenes.cpp)
static std::string shaderDir;      // ".../shaders/"

// =====================================================================================
//  1. SETTINGS AND GAME STATE
// =====================================================================================

static const float FIELD_OF_VIEW = 60.0f;   // degrees
static const float PLAYER_RADIUS = 0.35f;   // metres, used for collisions
static const float WALK_SPEED = 3.2f;       // metres per second
static const float TURN_SPEED = 1.9f;       // radians per second (left / right)
static const float LOOK_UP_SPEED = 1.3f;    // radians per second (up / down)
static const float EYE_HEIGHT = 1.62f;      // metres above the floor
static const int LIGHT_PRESET_COUNT = 4;    // each light has 4 colour presets (the last one is OFF)

// How long each part of an interaction lasts (seconds)
static const float TIME_FLY_TO_OBJECT = 0.9f;    // camera flies to the object
static const float TIME_ANIMATING = 3.2f;        // the object plays its animation
static const float TIME_FLY_BACK = 1.0f;         // camera flies back to the player

// ---- keyboard and mouse
static bool keyIsDown[256];          // true while the key is held
static bool keyWasPressed[256];      // true only on the frame the key went down
static bool mouseClicked = false;
static float mouseClickX = 0, mouseClickY = 0;

// ---- window
static int windowWidth = 1600, windowHeight = 900;
static bool gameIsRunning = true;

// ---- camera views and interaction phases
enum ViewMode { VIEW_PLAYER, VIEW_TOP, VIEW_FRONT, VIEW_SIDE };
enum InteractionPhase { PHASE_NONE, PHASE_FLY_TO_OBJECT, PHASE_ANIMATING, PHASE_FLY_BACK };

struct Camera {
    vec3 position;
    vec3 target;          // the point the camera looks at
    vec3 up{0, 1, 0};
};

// Everything the shader needs to know about the lights for this frame
struct LightValues {
    vec3 sunDirection, sunColor;          // directional light
    vec3 pointPosition, pointColor;       // point light
    vec3 spotPosition, spotDirection, spotColor;
    vec3 ambient;
    vec3 ceilingPanelBrightness;
};

// ---- game state
static std::vector<Scene> scenes;
static int currentSceneIndex = 0;
static ViewMode viewMode = VIEW_PLAYER;
static bool thirdPerson = false;

static int sunPreset = 0, pointPreset = 0, spotPreset = 0;   // which colour each light uses

static bool horrorOn = false;
static float horrorAmount = 0;      // goes smoothly from 0 (off) to 1 (fully on)

static InteractionPhase interactionPhase = PHASE_NONE;
static float interactionTimer = 0;  // seconds spent in the current phase
static int interactingObject = -1;  // index of the object we are interacting with
static Camera cameraBeforeInteraction;

static std::string messageText;     // short message shown in the middle of the screen
static float messageTimeLeft = 0;
static float fadeToBlack = 0;       // 1 = black screen, used when switching scenes

static float footstepTimer = 0;
static float bumpSoundCooldown = 0;
static float walkCycle = 0;         // drives the head bob while walking
static float gameTime = 0;          // seconds since the game started

static Shader sceneShader;
static Hud hud;
static Model* astronautModel = nullptr;
static LightValues lights;          // the lights of the current frame

// ---- small helpers
static Scene& currentScene() {
    return scenes[currentSceneIndex];
}

// Direction the player faces on the floor (ignores looking up / down).
static vec3 forwardOnFloor(float yaw) {
    return vec3(std::sin(yaw), 0, -std::cos(yaw));
}

// Direction to the player's right on the floor.
static vec3 rightOnFloor(float yaw) {
    return vec3(std::cos(yaw), 0, std::sin(yaw));
}

// Returns a "random looking" number between 0 and 1. The same seed always gives the same
// number, which lets lights flicker in a repeatable way without storing anything.
static float pseudoRandom(float seed) {
    float value = std::sin(seed * 12.9898f) * 43758.5453f;
    return value - std::floor(value);   // keep only the part after the decimal point
}

static float largestComponent(vec3 v) {
    return std::max(v.x, std::max(v.y, v.z));
}

static void showMessage(const std::string& text) {
    messageText = text;
    messageTimeLeft = 2.5f;
}

// =====================================================================================
//  2. OBJECT ANIMATION (MODEL MATRICES)
// =====================================================================================

// Rotates (or scales) around a point instead of around the origin:
// move the point to the origin, apply the change, then move it back.
static mat4 aroundPoint(vec3 pivot, const mat4& change) {
    return translate(pivot) * change * translate(-pivot);
}

// Where the object sits in the room: translation x rotation x scale.
static mat4 placementMatrix(const SceneObject& object) {
    return translate(object.pos) * rotateY(radians(object.yaw)) * scale(vec3(object.scale));
}

// The centre of the object in world coordinates.
static vec3 worldCenter(const SceneObject& object) {
    return transformPoint(placementMatrix(object), object.model->center());
}

// The animation that plays when the player interacts with the object.
static mat4 interactionAnimation(const SceneObject& object) {
    vec3 center = object.model->center();
    const Interaction& inter = object.inter;

    if (inter.type == ANIM_TRANSLATE) {
        float distance = inter.amount * smoothstepf(object.strength);
        return translate(inter.axis * distance);
    }
    if (inter.type == ANIM_ROTATE) {
        float angle = radians(object.spin);
        mat4 rotation;
        if (inter.axis.z > 0.5f) rotation = rotateZ(angle);
        else if (inter.axis.x > 0.5f) rotation = rotateX(angle);
        else rotation = rotateY(angle);
        return aroundPoint(center, rotation);
    }
    if (inter.type == ANIM_SCALE) {
        float pulse = 0.55f + 0.45f * std::sin(object.animTime * 7.0f);
        float size = 1.0f + inter.amount * object.strength * pulse;
        return aroundPoint(center, scale(vec3(size)));
    }
    return mat4();   // no animation
}

// Movement that objects do by themselves while horror mode is on.
static mat4 horrorAnimation(const SceneObject& object) {
    float strength = horrorAmount;
    if (strength <= 0.001f) return mat4();   // horror is off: no movement

    vec3 center = object.model->center();
    vec3 centerOnFloor(center.x, 0, center.z);
    float t = object.idlePhase * object.idleSpeed;
    float amount = object.idleAmount;

    if (object.idle == IDLE_SWING) {
        // swings like a pendulum from its top
        vec3 hangPoint(center.x, object.model->bmax.y, center.z);
        float swingX = radians(amount) * strength * std::sin(t * 2.1f);
        float swingZ = radians(amount * 0.6f) * strength * std::sin(t * 1.37f + 1.0f);
        return aroundPoint(hangPoint, rotateX(swingX) * rotateZ(swingZ));
    }
    if (object.idle == IDLE_SPIN) {
        // turns around on the spot
        float angle = radians(amount * t + 25.0f * std::sin(t * 1.3f)) * strength;
        return aroundPoint(centerOnFloor, rotateY(angle));
    }
    if (object.idle == IDLE_DRIFT) {
        // slides around the floor and wobbles a little
        vec3 slide(std::sin(t) * amount, 0, std::sin(t * 0.7f) * amount * 0.4f);
        float wobble = std::sin(t * 0.9f) * 0.25f * strength;
        return translate(slide * strength) * aroundPoint(centerOnFloor, rotateY(wobble));
    }
    if (object.idle == IDLE_RATTLE) {
        // shakes quickly in small random-looking steps
        float shakeSize = amount * strength * (0.4f + 0.6f * std::fabs(std::sin(t * 0.8f)));
        vec3 shake(std::sin(t * 37.0f), std::fabs(std::sin(t * 23.0f)), std::sin(t * 29.0f + 1.0f));
        return translate(shake * shakeSize);
    }
    return mat4();
}

// The final model matrix used to draw the object.
static mat4 objectMatrix(const SceneObject& object) {
    return placementMatrix(object) * horrorAnimation(object) * interactionAnimation(object);
}

// =====================================================================================
//  3. COLLISIONS
// =====================================================================================

// Works out the floor rectangle that each solid object covers (done once at start-up).
static void computeColliders(Scene& scene) {
    for (SceneObject& object : scene.objects) {
        if (object.collider != COL_BOX) continue;

        mat4 placement = placementMatrix(object);
        vec3 lo = object.model->bmin;
        vec3 hi = object.model->bmax;

        // the 8 corners of the model's bounding box
        vec3 corners[8] = {
            vec3(lo.x, lo.y, lo.z), vec3(hi.x, lo.y, lo.z), vec3(lo.x, hi.y, lo.z), vec3(hi.x, hi.y, lo.z),
            vec3(lo.x, lo.y, hi.z), vec3(hi.x, lo.y, hi.z), vec3(lo.x, hi.y, hi.z), vec3(hi.x, hi.y, hi.z),
        };

        float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
        for (vec3 corner : corners) {
            vec3 world = transformPoint(placement, corner);
            minX = std::min(minX, world.x);
            maxX = std::max(maxX, world.x);
            minZ = std::min(minZ, world.z);
            maxZ = std::max(maxZ, world.z);
        }

        // shrink the box a little so the player can get close to objects
        object.boxMinX = minX + 0.05f;
        object.boxMaxX = maxX - 0.05f;
        object.boxMinZ = minZ + 0.05f;
        object.boxMaxZ = maxZ - 0.05f;
    }
}

// Pushes the player out of a box-shaped object. Returns true if they were touching it.
static bool pushOutOfBox(const SceneObject& box, vec3& player) {
    // closest point of the box to the player
    float closestX = clampf(player.x, box.boxMinX, box.boxMaxX);
    float closestZ = clampf(player.z, box.boxMinZ, box.boxMaxZ);
    float dx = player.x - closestX;
    float dz = player.z - closestZ;
    float distance = std::sqrt(dx * dx + dz * dz);

    if (distance >= PLAYER_RADIUS) return false;   // not touching

    if (distance > 1e-4f) {
        // push the player straight away from the closest point
        player.x = closestX + dx / distance * PLAYER_RADIUS;
        player.z = closestZ + dz / distance * PLAYER_RADIUS;
        return true;
    }

    // the player's centre is inside the box: leave through the nearest side
    float toLeft = player.x - box.boxMinX;
    float toRight = box.boxMaxX - player.x;
    float toBack = player.z - box.boxMinZ;
    float toFront = box.boxMaxZ - player.z;
    float nearest = std::min(std::min(toLeft, toRight), std::min(toBack, toFront));

    if (nearest == toLeft) player.x = box.boxMinX - PLAYER_RADIUS;
    else if (nearest == toRight) player.x = box.boxMaxX + PLAYER_RADIUS;
    else if (nearest == toBack) player.z = box.boxMinZ - PLAYER_RADIUS;
    else player.z = box.boxMaxZ + PLAYER_RADIUS;
    return true;
}

// Pushes the player out of a round object. Returns true if they were touching it.
static bool pushOutOfCircle(const SceneObject& circle, vec3& player) {
    float dx = player.x - circle.pos.x;
    float dz = player.z - circle.pos.z;
    float distance = std::sqrt(dx * dx + dz * dz);
    float minDistance = circle.circleRadius + PLAYER_RADIUS;

    if (distance >= minDistance || distance <= 1e-4f) return false;

    player.x = circle.pos.x + dx / distance * minDistance;
    player.z = circle.pos.z + dz / distance * minDistance;
    return true;
}

// Keeps the player out of objects and inside the room. Returns true if anything was hit.
static bool resolveCollisions(Scene& scene, vec3& player) {
    bool hitSomething = false;

    for (const SceneObject& object : scene.objects) {
        if (object.collider == COL_BOX && pushOutOfBox(object, player)) hitSomething = true;
        if (object.collider == COL_CIRCLE && pushOutOfCircle(object, player)) hitSomething = true;
    }

    // the room walls (left / right / front / back)
    float margin = PLAYER_RADIUS + 0.05f;
    vec3 before = player;
    player.x = clampf(player.x, scene.minX + margin, scene.maxX - margin);
    player.z = clampf(player.z, scene.minZ + margin, scene.maxZ - margin);
    if (player.x != before.x || player.z != before.z) hitSomething = true;

    return hitSomething;
}

// =====================================================================================
//  4. CAMERAS
// =====================================================================================

// First person (through the eyes) or third person (over the right shoulder).
static Camera playerCamera() {
    Scene& scene = currentScene();
    vec3 feet = scene.playerPos;
    float yaw = scene.playerYaw;
    float pitch = scene.playerPitch;

    // direction the player is looking, including up / down
    vec3 lookDirection(std::sin(yaw) * std::cos(pitch),
                       std::sin(pitch),
                       -std::cos(yaw) * std::cos(pitch));

    Camera camera;
    if (!thirdPerson) {
        float headBob = std::sin(walkCycle * 2.0f) * 0.035f;
        camera.position = feet + vec3(0, EYE_HEIGHT + headBob, 0);
        camera.target = camera.position + lookDirection;
        return camera;
    }

    vec3 forward = forwardOnFloor(yaw);
    vec3 right = rightOnFloor(yaw);
    camera.position = feet + vec3(0, 2.05f, 0) - forward * 2.6f + right * 0.6f;

    // keep the camera inside the room
    camera.position.x = clampf(camera.position.x, scene.minX + 0.2f, scene.maxX - 0.2f);
    camera.position.z = clampf(camera.position.z, scene.minZ + 0.2f, scene.maxZ - 0.2f);
    camera.position.y = std::min(camera.position.y, scene.height - 0.2f);

    camera.target = feet + vec3(0, 1.45f, 0) + right * 0.6f + lookDirection * 4.0f;
    return camera;
}

// Top / front / side views. The camera is placed far enough back to see the whole room.
static Camera overviewCamera(ViewMode view, float aspect) {
    Scene& scene = currentScene();
    float centerX = (scene.minX + scene.maxX) * 0.5f;
    float centerZ = (scene.minZ + scene.maxZ) * 0.5f;
    float halfWidth = (scene.maxX - scene.minX) * 0.5f;    // along X
    float halfDepth = (scene.maxZ - scene.minZ) * 0.5f;    // along Z
    float roomHeight = scene.height;

    // how much the view widens per metre of distance, vertically and horizontally
    float spreadY = std::tan(radians(FIELD_OF_VIEW) * 0.5f);
    float spreadX = spreadY * aspect;

    Camera camera;
    if (view == VIEW_TOP) {
        float distance = std::max(halfWidth / spreadX, halfDepth / spreadY) * 1.05f + roomHeight;
        camera.position = vec3(centerX, distance, centerZ);
        camera.target = vec3(centerX, 0, centerZ);
        camera.up = vec3(0, 0, -1);   // looking straight down, so "up" on screen is -Z
    } else if (view == VIEW_FRONT) {
        float distance = std::max(halfWidth / spreadX, roomHeight * 0.5f / spreadY) * 1.1f;
        camera.position = vec3(centerX, roomHeight * 1.35f, scene.maxZ + distance);
        camera.target = vec3(centerX, roomHeight * 0.1f, centerZ);
    } else {
        // side view, from the wall that has no door corridor behind it
        float distance = std::max(halfDepth / spreadX, roomHeight * 0.5f / spreadY) * 1.1f;
        if (scene.sideFromEast) camera.position = vec3(scene.maxX + distance, roomHeight * 1.35f, centerZ);
        else camera.position = vec3(scene.minX - distance, roomHeight * 1.35f, centerZ);
        camera.target = vec3(centerX, roomHeight * 0.1f, centerZ);
    }
    return camera;
}

// The camera used when no interaction is happening.
static Camera normalCamera(float aspect) {
    if (viewMode == VIEW_PLAYER) return playerCamera();
    return overviewCamera(viewMode, aspect);
}

// The fixed camera position used to show off an interactive object.
static Camera objectCloseUpCamera(const SceneObject& object) {
    Scene& scene = currentScene();
    vec3 center = worldCenter(object);

    // far enough back for the whole object to fit on screen
    float objectSize = object.model->radius() * object.scale;
    float distance = objectSize / std::tan(radians(FIELD_OF_VIEW) * 0.5f) * object.inter.camZoom * 0.95f;

    float yaw = radians(object.yaw + object.inter.camYaw);
    float pitch = radians(object.inter.camPitch);
    vec3 direction(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));

    Camera camera;
    camera.position = center + direction * distance;
    camera.position.x = clampf(camera.position.x, scene.minX + 0.3f, scene.maxX - 0.3f);
    camera.position.z = clampf(camera.position.z, scene.minZ + 0.3f, scene.maxZ - 0.3f);
    camera.position.y = clampf(camera.position.y, 0.3f, scene.height - 0.2f);
    camera.target = center;
    return camera;
}

// Smoothly moves between two cameras: t = 0 gives 'from', t = 1 gives 'to'.
static Camera blendCameras(const Camera& from, const Camera& to, float t) {
    t = smoothstepf(t);
    Camera camera;
    camera.position = mix(from.position, to.position, t);
    camera.target = mix(from.target, to.target, t);
    camera.up = normalize(mix(from.up, to.up, t));
    if (length(camera.up) < 0.1f) camera.up = vec3(0, 1, 0);
    return camera;
}

// Horror mode: camera shake, sudden jolts and a slow sickening roll.
static void addHorrorShake(Camera& camera) {
    float strength = horrorAmount;
    if (strength <= 0.001f) return;
    float t = gameTime;

    // constant shaking made of a few sine waves mixed together
    vec3 shake(std::sin(t * 23.0f) * 0.6f + std::sin(t * 41.0f + 1.0f) * 0.4f,
               std::sin(t * 29.0f + 2.0f) * 0.5f + std::sin(t * 17.0f) * 0.3f,
               std::sin(t * 19.0f + 4.0f) * 0.6f + std::sin(t * 37.0f) * 0.3f);
    shake = shake * (0.03f * strength);

    // a sudden jolt about every 7 seconds: sin() is raised to a high power,
    // so it stays near 0 most of the time and only spikes at its peak
    float wave = std::max(0.0f, std::sin(t * 0.9f));
    float jolt = std::pow(wave, 40.0f) * 0.12f * strength;
    shake += vec3(std::sin(t * 60.0f), std::cos(t * 53.0f), std::sin(t * 47.0f)) * jolt;

    camera.position += shake;
    camera.target += shake * 0.4f;

    // slow roll: tilt the "up" direction a little to the side
    vec3 right = normalize(cross(camera.target - camera.position, camera.up));
    camera.up = normalize(camera.up + right * (std::sin(t * 1.7f) * 0.05f * strength));
}

// The camera actually used to draw this frame.
static Camera currentCamera(float aspect) {
    Camera camera;

    if (interactionPhase == PHASE_NONE) {
        camera = normalCamera(aspect);
    } else {
        const SceneObject& object = currentScene().objects[interactingObject];
        Camera closeUp = objectCloseUpCamera(object);

        if (interactionPhase == PHASE_FLY_TO_OBJECT)
            camera = blendCameras(cameraBeforeInteraction, closeUp, interactionTimer / TIME_FLY_TO_OBJECT);
        else if (interactionPhase == PHASE_ANIMATING)
            camera = closeUp;
        else
            camera = blendCameras(closeUp, normalCamera(aspect), interactionTimer / TIME_FLY_BACK);
    }

    addHorrorShake(camera);
    return camera;
}

// =====================================================================================
//  5. INTERACTIONS (PRESS E)
// =====================================================================================

// Finds the closest interactive object that is in range and in front of the player.
// Returns its index, or -1 if there is none. 'facingAway' is set when an object was
// close enough but the player was not looking at it.
static int findInteractionTarget(bool& facingAway) {
    Scene& scene = currentScene();
    facingAway = false;
    vec3 facing = forwardOnFloor(scene.playerYaw);

    int bestIndex = -1;
    float bestDistance = 1e9f;

    for (size_t i = 0; i < scene.objects.size(); i++) {
        const SceneObject& object = scene.objects[i];
        if (!object.interactive()) continue;

        vec3 toObject = worldCenter(object) - scene.playerPos;
        toObject.y = 0;
        float distance = length(toObject);
        if (distance > object.inter.range) continue;   // too far away

        // angle between where the player faces and where the object is
        float angle = 0;
        if (distance >= 1e-3f) {
            float cosAngle = clampf(dot(toObject * (1.0f / distance), facing), -1, 1);
            angle = std::acos(cosAngle) * 180.0f / PI;
        }
        if (angle > object.inter.angle) {               // not looking at it
            facingAway = true;
            continue;
        }

        if (distance < bestDistance) {
            bestDistance = distance;
            bestIndex = (int)i;
        }
    }
    return bestIndex;
}

// Puts an object back to how it was before the interaction.
static void resetObject(SceneObject& object) {
    object.strength = 0;
    object.spin = 0;
    object.animTime = 0;
    object.tint = vec3(1, 1, 1);
}

static void stopInteraction() {
    if (interactionPhase != PHASE_NONE && interactingObject >= 0)
        resetObject(currentScene().objects[interactingObject]);
    interactionPhase = PHASE_NONE;
    interactingObject = -1;
}

// Called when the animation ends and the camera starts flying back.
// A spinning object should stop at an angle where it looks exactly like it did at the start,
// so we pick the next multiple of its "symmetry" angle (e.g. every 60 degrees).
static void planSpinStop(SceneObject& object) {
    float symmetry = object.inter.symmetry;
    float extraSpin = object.inter.amount * TIME_FLY_BACK * 0.5f;
    object.settleFrom = object.spin;
    object.settleTo = std::ceil((object.spin + extraSpin) / symmetry) * symmetry;
}

static void updateInteraction(float dt) {
    if (interactionPhase == PHASE_NONE) return;

    SceneObject& object = currentScene().objects[interactingObject];
    interactionTimer += dt;
    object.animTime += dt;

    if (interactionPhase == PHASE_FLY_TO_OBJECT) {
        // the animation fades in while the camera flies over
        object.strength = smoothstepf(interactionTimer / TIME_FLY_TO_OBJECT);
        if (interactionTimer >= TIME_FLY_TO_OBJECT) {
            interactionPhase = PHASE_ANIMATING;
            interactionTimer = 0;
        }
    } else if (interactionPhase == PHASE_ANIMATING) {
        object.strength = 1;
        if (interactionTimer >= TIME_ANIMATING) {
            interactionPhase = PHASE_FLY_BACK;
            interactionTimer = 0;
            planSpinStop(object);
        }
    } else {
        // PHASE_FLY_BACK: the animation fades out while the camera returns
        float progress = clampf(interactionTimer / TIME_FLY_BACK, 0, 1);
        object.strength = 1.0f - smoothstepf(progress);

        if (object.inter.type == ANIM_ROTATE) {
            // slow down to the planned stopping angle (fast at first, gentle at the end)
            float remaining = 1.0f - progress;
            float easedProgress = 1.0f - remaining * remaining;
            object.spin = lerpf(object.settleFrom, object.settleTo, easedProgress);
        }

        if (interactionTimer >= TIME_FLY_BACK) {
            // back to normal navigation, and the object back to its starting state
            resetObject(object);
            interactionPhase = PHASE_NONE;
            interactingObject = -1;
            return;
        }
    }

    if (object.inter.type == ANIM_ROTATE && interactionPhase != PHASE_FLY_BACK) {
        object.spin += object.inter.amount * object.strength * dt;   // amount is degrees per second
    }

    if (object.inter.type == ANIM_COLOR) {
        // blink: bright for half of each cycle, dimmer for the other half
        float cycle = std::fmod(object.animTime * 2.5f, 1.0f);
        float blink = (cycle < 0.5f) ? 1.0f : 0.55f;
        object.tint = mix(vec3(1, 1, 1), object.inter.color * blink, object.strength);
    }
}

static void tryToInteract(float aspect) {
    if (interactionPhase != PHASE_NONE) return;   // already busy

    bool facingAway = false;
    int target = findInteractionTarget(facingAway);
    if (target < 0) {
        if (facingAway) showMessage("Face the object to interact with it");
        else showMessage("Nothing in range - move closer to an object");
        return;
    }

    cameraBeforeInteraction = normalCamera(aspect);
    interactingObject = target;
    interactionPhase = PHASE_FLY_TO_OBJECT;
    interactionTimer = 0;
    messageTimeLeft = 0;

    SceneObject& object = currentScene().objects[target];
    resetObject(object);
    Audio::play(object.inter.sound);
}

// =====================================================================================
//  6. LIGHTS
// =====================================================================================

// Works out the position, direction and colour of every light for this frame.
static LightValues computeLights(Scene& scene) {
    LightRig& rig = scene.lights;
    float t = gameTime;
    float horror = horrorAmount;
    LightValues result;

    // ---- directional light (starlight): turns dark red in horror mode
    vec3 sunColor = rig.dirPalette[sunPreset];
    vec3 horrorSunColor = sunColor * vec3(0.55f, 0.2f, 0.2f);
    result.sunDirection = rig.dirDirection;
    result.sunColor = mix(sunColor, horrorSunColor, horror);

    // ---- point light: pulses like a rotating beacon.
    //      In horror mode it stutters on and off and wanders around the room.
    float beaconWave = 0.5f + 0.5f * std::sin(t * 4.0f);
    float beaconPulse = 0.35f + 0.65f * beaconWave * beaconWave;

    float stepNumber = std::floor(t * 14.0f);   // changes 14 times per second
    float stutter = 0.02f;                      // nearly off ...
    if (pseudoRandom(stepNumber) > 0.32f)       // ... except most of the time
        stutter = 0.25f + 0.75f * pseudoRandom(stepNumber + 7.0f);

    result.pointColor = rig.pointPalette[pointPreset] * lerpf(beaconPulse, stutter, horror);

    vec3 lampPosition = transformPoint(scene.objects[rig.pointObject].world, rig.pointLocal);
    vec3 wander(std::sin(t * 0.7f) * 1.3f, std::sin(t * 1.3f) * 0.5f - 0.4f, std::cos(t * 0.9f) * 1.3f);
    result.pointPosition = lampPosition + wander * horror;

    // ---- spotlight: follows its fixture (which may be swinging).
    //      In horror mode it sweeps around and flickers.
    const mat4& fixture = scene.objects[rig.spotObject].world;
    result.spotPosition = transformPoint(fixture, rig.spotLocal);

    vec3 spotDirection = normalize(transformDir(fixture, rig.spotLocalDir));
    vec3 sweep(std::sin(t * 0.8f) * 0.45f, 0, std::sin(t * 1.1f + 1.0f) * 0.45f);
    result.spotDirection = normalize(spotDirection + sweep * horror);

    float normalFlicker = 0.96f + 0.04f * std::sin(t * 50.0f);
    float horrorFlicker = 0.08f;
    if (pseudoRandom(std::floor(t * 9.0f) + 3.0f) > 0.25f) horrorFlicker = 0.55f;
    result.spotColor = rig.spotPalette[spotPreset] * normalFlicker * lerpf(1.0f, horrorFlicker, horror);

    // ---- ambient light gets darker in horror mode
    result.ambient = scene.ambient * (1.0f - 0.55f * horror);

    // ---- ceiling panels: dip now and then normally, flicker wildly in horror mode
    float normalPanel = 1.0f;
    if (pseudoRandom(std::floor(t * 6.0f) + 11.0f) > 0.97f) normalPanel = 0.4f;
    float horrorPanel = 0.02f;
    if (pseudoRandom(std::floor(t * 16.0f) + 5.0f) > 0.45f) horrorPanel = 0.25f;

    float panel = lerpf(normalPanel, horrorPanel, horror);
    result.ceilingPanelBrightness = vec3(panel, panel * (1.0f - 0.4f * horror), panel * (1.0f - 0.45f * horror));
    return result;
}

// =====================================================================================
//  7. DRAWING THE 3D WORLD
// =====================================================================================

// How brightly a material glows. Lamp lenses glow in the colour of their light.
static vec3 glowFor(const Material& material) {
    Scene& scene = currentScene();

    if (material.kind == EMIT_CEILING_PANEL) {
        return lights.ceilingPanelBrightness;
    }
    if (material.kind == EMIT_POINT_LAMP) {
        float brightest = std::max(1.0f, largestComponent(scene.lights.pointPalette[0]));
        return lights.pointColor * (1.6f / brightest);
    }
    if (material.kind == EMIT_SPOT_LAMP) {
        float brightest = std::max(1.0f, largestComponent(scene.lights.spotPalette[0]));
        return lights.spotColor * (1.6f / brightest);
    }
    return vec3(1, 1, 1);
}

static void drawModel(const Model* model, const mat4& modelMatrix, vec3 tint) {
    sceneShader.set("uModel", modelMatrix);
    sceneShader.set("uTint", tint);
    glBindVertexArray(model->vao);

    // each part of the model uses one material (colour + texture)
    for (const SubMesh& part : model->parts) {
        const Material& material = model->materials[part.material];

        vec3 emission = material.Ke;
        if (material.kind != EMIT_STATIC) {
            // lamps use a white emission that is then coloured by glowFor()
            float strength = std::max(largestComponent(material.Ke), 1.0f);
            emission = vec3(1, 1, 1) * strength;
        }

        sceneShader.set("uKd", material.Kd);
        sceneShader.set("uKs", material.Ks);
        sceneShader.set("uKe", emission);
        sceneShader.set("uNs", std::max(material.Ns, 1.0f));
        sceneShader.set("uEmitScale", glowFor(material));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, material.texture);

        size_t byteOffset = part.firstIndex * sizeof(uint32_t);
        glDrawElements(GL_TRIANGLES, part.indexCount, GL_UNSIGNED_INT, (void*)byteOffset);
    }
}

// Sends all the per-frame values (camera, lights, fog, horror) to the shader.
static void sendFrameUniforms(const Camera& camera, float aspect, vec3 fogColor) {
    Scene& scene = currentScene();

    sceneShader.use();
    sceneShader.set("uProj", perspective(radians(FIELD_OF_VIEW), aspect, 0.05f, 250.0f));
    sceneShader.set("uView", lookAt(camera.position, camera.target, camera.up));
    sceneShader.set("uViewPos", camera.position);
    sceneShader.set("uTex", 0);

    sceneShader.set("uAmbient", lights.ambient);
    sceneShader.set("uDirDir", lights.sunDirection);
    sceneShader.set("uDirColor", lights.sunColor);
    sceneShader.set("uPointPos", lights.pointPosition);
    sceneShader.set("uPointColor", lights.pointColor);
    sceneShader.set("uSpotPos", lights.spotPosition);
    sceneShader.set("uSpotDir", lights.spotDirection);
    sceneShader.set("uSpotColor", lights.spotColor);
    sceneShader.set("uSpotCos", std::cos(radians(scene.lights.spotInner)), std::cos(radians(scene.lights.spotOuter)));

    // less fog in the overview cameras so the whole room is visible, more in horror mode
    bool isOverview = (viewMode != VIEW_PLAYER && interactionPhase == PHASE_NONE);
    float fogDensity = scene.fogDensity;
    if (isOverview) fogDensity *= 0.35f;
    fogDensity *= 1.0f + 1.6f * horrorAmount;

    sceneShader.set("uFogColor", fogColor);
    sceneShader.set("uFogDensity", fogDensity);
    sceneShader.set("uHorror", horrorAmount);
    sceneShader.set("uTime", gameTime);
    sceneShader.set("uResolution", (float)windowWidth, (float)windowHeight);
}

// Should the astronaut be drawn? Not in first person (the camera is inside the helmet),
// and not when they would block the view of the object we are looking at.
static bool shouldDrawAstronaut(const Camera& camera) {
    if (interactionPhase == PHASE_NONE) {
        return thirdPerson || viewMode != VIEW_PLAYER;
    }

    Scene& scene = currentScene();
    vec3 toTarget = camera.target - camera.position;
    float targetDistance = length(toTarget);
    float heights[3] = {0.3f, 0.9f, 1.6f};   // check the feet, the middle and the head

    for (float height : heights) {
        vec3 toPlayer = scene.playerPos + vec3(0, height, 0) - camera.position;
        float playerDistance = length(toPlayer);

        // is this part of the player between the camera and the object, inside a 38 degree cone?
        bool closerThanTarget = playerDistance < targetDistance;
        bool insideCone = dot(toPlayer, toTarget) > std::cos(radians(38)) * playerDistance * targetDistance;
        bool tooCloseToCamera = playerDistance < 0.8f;

        if ((closerThanTarget && insideCone) || tooCloseToCamera) return false;
    }
    return true;
}

static void renderWorld(const Camera& camera, float aspect) {
    Scene& scene = currentScene();

    for (SceneObject& object : scene.objects) object.world = objectMatrix(object);
    lights = computeLights(scene);

    // the background is the fog colour (darker and redder in horror mode)
    vec3 fogColor = scene.fogColor * (1.0f - 0.4f * horrorAmount) + vec3(0.03f, 0.0f, 0.0f) * horrorAmount;
    glClearColor(fogColor.x, fogColor.y, fogColor.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    sendFrameUniforms(camera, aspect, fogColor);

    drawModel(scene.shell, mat4(), vec3(1, 1, 1));   // the room itself
    for (SceneObject& object : scene.objects) {
        drawModel(object.model, object.world, object.tint);
    }

    if (shouldDrawAstronaut(camera)) {
        float bob = std::fabs(std::sin(walkCycle)) * 0.04f;
        mat4 astronautMatrix = translate(scene.playerPos + vec3(0, bob, 0)) * rotateY(PI - scene.playerYaw);
        drawModel(astronautModel, astronautMatrix, vec3(1, 1, 1));
    }
}

// =====================================================================================
//  8. DRAWING THE HUD (2D OVERLAY)
// =====================================================================================

static const vec3 COLOR_CYAN(0.45f, 0.95f, 1.0f);
static const vec3 COLOR_WHITE(0.92f, 0.94f, 0.96f);
static const vec3 COLOR_GRAY(0.6f, 0.65f, 0.7f);
static const vec3 COLOR_RED(1.0f, 0.25f, 0.2f);

// The HUD was designed for a 900 pixel tall window; this scales it to the real size.
static float uiScale() {
    return clampf(windowHeight / 900.0f, 0.6f, 2.5f);
}

// Screen rectangles of the 4 view buttons (top right corner).
static void getButtonRects(Rect buttons[4]) {
    float k = uiScale();
    float width = 168 * k, height = 58 * k, gap = 10 * k;
    float x = windowWidth - 16 * k - 4 * width - 3 * gap;
    float y = 16 * k;
    for (int i = 0; i < 4; i++) {
        buttons[i] = {x + i * (width + gap), y, width, height};
    }
}

static const char* cameraName() {
    if (viewMode == VIEW_TOP) return "TOP VIEW";
    if (viewMode == VIEW_FRONT) return "FRONT VIEW";
    if (viewMode == VIEW_SIDE) return "SIDE VIEW";
    if (thirdPerson) return "THIRD PERSON";
    return "FIRST PERSON";
}

// Draws text centred horizontally on the screen.
static void drawCenteredText(const std::string& text, float y, float size, vec3 color, float alpha = 1.0f) {
    float x = (windowWidth - hud.textWidth(text, size)) * 0.5f;
    hud.text(x, y, text, size, color, alpha);
}

// Top-left panel: scene name, camera mode and light settings.
static void drawStatusPanel() {
    Scene& scene = currentScene();
    float k = uiScale();
    Rect panel = {16 * k, 16 * k, 640 * k, 112 * k};
    hud.rect(panel, vec3(0.0f, 0.02f, 0.04f), 0.55f);
    hud.frame(panel, COLOR_CYAN, 0.35f, 2);

    std::string title = "SCENE " + std::to_string(currentSceneIndex + 1) + "/2  " + scene.name;
    hud.text(30 * k, 26 * k, title, 28 * k, COLOR_CYAN);

    std::string camera = std::string("CAMERA: ") + cameraName();
    hud.text(30 * k, 62 * k, camera, 19 * k, COLOR_WHITE);

    std::string lightInfo = "LIGHTS  DIR:" + scene.lights.dirNames[sunPreset] +
                            "  POINT:" + scene.lights.pointNames[pointPreset] +
                            "  SPOT:" + scene.lights.spotNames[spotPreset];
    hud.text(30 * k, 90 * k, lightInfo, 17 * k, COLOR_GRAY);
}

// The four view buttons (they can be clicked or used with the keyboard).
static void drawViewButtons() {
    float k = uiScale();
    Rect buttons[4];
    getButtonRects(buttons);

    const char* labels[4] = {"TOP", "FRONT", "SIDE", "PERSPECTIVE"};
    const char* keys[4] = {"[T]", "[F]", "[G]", "[P]"};
    bool selected[4] = {viewMode == VIEW_TOP, viewMode == VIEW_FRONT, viewMode == VIEW_SIDE, viewMode == VIEW_PLAYER};

    for (int i = 0; i < 4; i++) {
        Rect b = buttons[i];

        vec3 background = selected[i] ? vec3(0.05f, 0.35f, 0.45f) : vec3(0.02f, 0.04f, 0.07f);
        float backgroundAlpha = selected[i] ? 0.85f : 0.65f;
        vec3 accent = selected[i] ? COLOR_CYAN : COLOR_GRAY;
        float borderThickness = selected[i] ? 3.0f : 1.5f;

        hud.rect(b, background, backgroundAlpha);
        hud.frame(b, accent, 0.9f, borderThickness);

        float labelWidth = hud.textWidth(labels[i], 20 * k);
        hud.text(b.x + (b.w - labelWidth) * 0.5f, b.y + 7 * k, labels[i], 20 * k, COLOR_WHITE);

        std::string keyHint = keys[i];
        if (i == 3) keyHint += thirdPerson ? " 3RD" : " 1ST";
        float hintWidth = hud.textWidth(keyHint, 16 * k);
        hud.text(b.x + (b.w - hintWidth) * 0.5f, b.y + 33 * k, keyHint, 16 * k, accent);
    }
}

static void drawHorrorWarning() {
    if (!horrorOn) return;
    float k = uiScale();
    float pulse = 0.6f + 0.4f * std::sin(gameTime * 5.0f);
    std::string text = "!! HORROR MODE !!";
    float x = windowWidth - 16 * k - hud.textWidth(text, 24 * k);
    hud.text(x, 86 * k, text, 24 * k, COLOR_RED, pulse);
}

static void drawCrosshair() {
    bool firstPerson = (viewMode == VIEW_PLAYER && !thirdPerson && interactionPhase == PHASE_NONE);
    if (!firstPerson) return;

    float k = uiScale();
    float cx = windowWidth * 0.5f, cy = windowHeight * 0.5f;
    hud.rect({cx - 1.5f * k, cy - 8 * k, 3 * k, 16 * k}, COLOR_WHITE, 0.6f);   // vertical bar
    hud.rect({cx - 8 * k, cy - 1.5f * k, 16 * k, 3 * k}, COLOR_WHITE, 0.6f);   // horizontal bar
}

// "[E] Open the bay hatch" when an object can be used.
static void drawInteractionPrompt() {
    bool facingAway;
    int target = findInteractionTarget(facingAway);
    if (target < 0) return;

    float k = uiScale();
    const SceneObject& object = currentScene().objects[target];
    std::string prompt = "[E] " + object.inter.action;
    float textWidth = hud.textWidth(prompt, 26 * k);
    float x = (windowWidth - textWidth) * 0.5f;
    float y = windowHeight * 0.68f;

    Rect box = {x - 18 * k, y - 10 * k, textWidth + 36 * k, 76 * k};
    hud.rect(box, vec3(0, 0.03f, 0.05f), 0.6f);
    hud.frame(box, COLOR_CYAN, 0.7f, 2);
    hud.text(x, y, prompt, 26 * k, COLOR_CYAN);
    drawCenteredText(object.label, y + 36 * k, 17 * k, COLOR_GRAY);
}

// Seconds since the current interaction started (used for the progress bar).
static float interactionTimePassed() {
    if (interactionPhase == PHASE_FLY_TO_OBJECT) return interactionTimer;
    if (interactionPhase == PHASE_ANIMATING) return TIME_FLY_TO_OBJECT + interactionTimer;
    return TIME_FLY_TO_OBJECT + TIME_ANIMATING + interactionTimer;
}

static void drawInteractionProgress() {
    float k = uiScale();
    const SceneObject& object = currentScene().objects[interactingObject];
    float totalTime = TIME_FLY_TO_OBJECT + TIME_ANIMATING + TIME_FLY_BACK;
    float fraction = clampf(interactionTimePassed() / totalTime, 0, 1);

    float barWidth = 420 * k;
    float x = (windowWidth - barWidth) * 0.5f;
    float y = windowHeight - 120 * k;

    drawCenteredText(object.label, y - 34 * k, 22 * k, COLOR_WHITE);
    hud.rect({x, y, barWidth, 10 * k}, vec3(0.1f, 0.1f, 0.12f), 0.8f);   // empty bar
    hud.rect({x, y, barWidth * fraction, 10 * k}, COLOR_CYAN, 0.9f);      // filled part
}

static void drawMessage() {
    if (messageTimeLeft <= 0) return;
    float k = uiScale();
    float alpha = clampf(messageTimeLeft, 0, 1);   // fades out during the last second
    drawCenteredText(messageText, windowHeight * 0.6f, 21 * k, vec3(1.0f, 0.85f, 0.4f), alpha);
}

static void drawControlsHelp() {
    float k = uiScale();
    const char* lines[3] = {
        "W/S move   A/D strafe   ARROWS look   E interact",
        "1 / 2 / TAB switch scene    H horror mode",
        "Z / X / C cycle directional / point / spot light    ESC quit",
    };
    for (int i = 0; i < 3; i++) {
        float y = windowHeight - (86 - i * 26) * k;
        hud.text(18 * k, y, lines[i], 16 * k, COLOR_GRAY, 0.85f);
    }
}

static void drawHud() {
    hud.begin(windowWidth, windowHeight);

    drawStatusPanel();
    drawViewButtons();
    drawHorrorWarning();
    drawCrosshair();

    if (interactionPhase == PHASE_NONE) drawInteractionPrompt();
    else drawInteractionProgress();

    drawMessage();
    drawControlsHelp();

    // black fade after switching scenes
    if (fadeToBlack > 0) {
        hud.rect({0, 0, (float)windowWidth, (float)windowHeight}, vec3(0, 0, 0), clampf(fadeToBlack, 0, 1));
    }
    hud.end();
}

// =====================================================================================
//  9. UPDATING THE GAME EVERY FRAME
// =====================================================================================

static void switchScene(int index) {
    if (index == currentSceneIndex) return;
    stopInteraction();
    currentSceneIndex = index;
    fadeToBlack = 1.0f;
    Audio::play("scene");
    showMessage("Entering: " + currentScene().name);
}

// Pressing a view button switches to that view; pressing it again goes back to the player.
static void toggleView(ViewMode view) {
    if (viewMode == view) viewMode = VIEW_PLAYER;
    else viewMode = view;
    Audio::play("click");
}

// The PERSPECTIVE button: leaves Top/Front/Side, or switches between 1st and 3rd person.
static void pressPerspectiveButton() {
    if (viewMode != VIEW_PLAYER) viewMode = VIEW_PLAYER;
    else thirdPerson = !thirdPerson;
    Audio::play("click");
}

static void toggleHorror() {
    horrorOn = !horrorOn;
    if (horrorOn) {
        Audio::play("horror_sting");
        Audio::loop("horror_loop", 900);
        showMessage("Something is wrong with the station...");
    } else {
        Audio::stop("horror_loop");
        showMessage("Systems stabilised");
    }
}

// Moves a light to its next colour preset (wraps around after the last one).
static void nextLightPreset(int& preset, const std::string names[], const std::string& lightName) {
    preset = preset + 1;
    if (preset >= LIGHT_PRESET_COUNT) preset = 0;
    Audio::play("light");
    showMessage(lightName + ": " + names[preset]);
}

// The four view buttons, used with the keyboard (T F G P) or by clicking them.
static void handleViewButtons() {
    if (keyWasPressed['T']) toggleView(VIEW_TOP);
    if (keyWasPressed['F']) toggleView(VIEW_FRONT);
    if (keyWasPressed['G']) toggleView(VIEW_SIDE);
    if (keyWasPressed['P']) pressPerspectiveButton();

    if (!mouseClicked) return;
    Rect buttons[4];
    getButtonRects(buttons);
    if (buttons[0].contains(mouseClickX, mouseClickY)) toggleView(VIEW_TOP);
    else if (buttons[1].contains(mouseClickX, mouseClickY)) toggleView(VIEW_FRONT);
    else if (buttons[2].contains(mouseClickX, mouseClickY)) toggleView(VIEW_SIDE);
    else if (buttons[3].contains(mouseClickX, mouseClickY)) pressPerspectiveButton();
}

// Keys (and clicks) that do something once when pressed.
static void handleKeyPresses(float aspect) {
    if (keyWasPressed[VK_ESCAPE]) gameIsRunning = false;

    if (keyWasPressed['1']) switchScene(0);
    if (keyWasPressed['2']) switchScene(1);
    if (keyWasPressed[VK_TAB]) switchScene((currentSceneIndex + 1) % (int)scenes.size());

    handleViewButtons();

    if (keyWasPressed['H']) toggleHorror();

    LightRig& rig = currentScene().lights;
    if (keyWasPressed['Z']) nextLightPreset(sunPreset, rig.dirNames, "Directional light");
    if (keyWasPressed['X']) nextLightPreset(pointPreset, rig.pointNames, "Point light");
    if (keyWasPressed['C']) nextLightPreset(spotPreset, rig.spotNames, "Spotlight");

    if (keyWasPressed['E']) tryToInteract(aspect);
}

// Turning and walking. Uses dt so the speed is the same at any frame rate.
static void movePlayer(float dt) {
    Scene& scene = currentScene();

    // turn and look up / down with the arrow keys
    if (keyIsDown[VK_LEFT]) scene.playerYaw -= TURN_SPEED * dt;
    if (keyIsDown[VK_RIGHT]) scene.playerYaw += TURN_SPEED * dt;
    if (keyIsDown[VK_UP]) scene.playerPitch += LOOK_UP_SPEED * dt;
    if (keyIsDown[VK_DOWN]) scene.playerPitch -= LOOK_UP_SPEED * dt;
    scene.playerPitch = clampf(scene.playerPitch, -1.2f, 1.2f);

    // walk with W A S D
    vec3 forward = forwardOnFloor(scene.playerYaw);
    vec3 right = rightOnFloor(scene.playerYaw);
    vec3 move(0, 0, 0);
    if (keyIsDown['W']) move += forward;
    if (keyIsDown['S']) move -= forward;
    if (keyIsDown['D']) move += right;
    if (keyIsDown['A']) move -= right;

    if (length(move) <= 0.01f) {
        // standing still
        footstepTimer = 0.1f;
        walkCycle = 0;
        return;
    }

    scene.playerPos += normalize(move) * (WALK_SPEED * dt);
    walkCycle += dt * 9.0f;

    footstepTimer -= dt;
    if (footstepTimer <= 0) {
        Audio::play("footstep");
        footstepTimer = 0.42f;
    }

    bool bumped = resolveCollisions(scene, scene.playerPos);
    if (bumped && bumpSoundCooldown <= 0) {
        Audio::play("bump");
        bumpSoundCooldown = 0.7f;
    }
}

static void update(float dt) {
    float aspect = (float)windowWidth / (float)std::max(windowHeight, 1);

    gameTime += dt;
    messageTimeLeft -= dt;
    fadeToBlack = std::max(0.0f, fadeToBlack - dt * 2.0f);
    bumpSoundCooldown -= dt;

    handleKeyPresses(aspect);

    // horror fades in / out over 1.5 seconds
    if (horrorOn) horrorAmount += dt / 1.5f;
    else horrorAmount -= dt / 1.5f;
    horrorAmount = clampf(horrorAmount, 0, 1);

    // objects move faster in horror mode
    for (SceneObject& object : currentScene().objects) {
        object.idlePhase += dt * (0.3f + 0.7f * horrorAmount);
    }

    // the player cannot move while the camera is showing an object
    if (interactionPhase == PHASE_NONE) movePlayer(dt);

    updateInteraction(dt);
}

// =====================================================================================
//  10. WINDOW, SELF-TEST AND WINMAIN
// =====================================================================================

// Windows calls this function for every window event (keys, mouse, resize, close...).
static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CLOSE:
        gameIsRunning = false;
        return 0;

    case WM_SIZE:
        windowWidth = std::max(1, (int)LOWORD(lParam));
        windowHeight = std::max(1, (int)HIWORD(lParam));
        return 0;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wParam < 256) {
            // bit 30 of lParam is set when Windows repeats a key that is held down;
            // we only want to count the first press
            bool isAutoRepeat = (lParam & (1 << 30)) != 0;
            if (!isAutoRepeat) keyWasPressed[wParam] = true;
            keyIsDown[wParam] = true;
        }
        if (msg == WM_SYSKEYDOWN) break;   // let Windows handle Alt+F4 etc.
        return 0;

    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wParam < 256) keyIsDown[wParam] = false;
        if (msg == WM_SYSKEYUP) break;
        return 0;

    case WM_KILLFOCUS:
        // the window lost focus: forget all held keys so the player stops walking
        for (int i = 0; i < 256; i++) keyIsDown[i] = false;
        return 0;

    case WM_LBUTTONDOWN:
        mouseClicked = true;
        mouseClickX = (float)GET_X_LPARAM(lParam);
        mouseClickY = (float)GET_Y_LPARAM(lParam);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static bool folderExists(const std::string& path) {
    DWORD attributes = GetFileAttributesA(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return false;
    return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// assets/ and shaders/ live in the project folder. We look in the current folder and in the
// folders above the .exe, so the game runs both from bin/ and from Visual Studio.
static bool findDataFolder(std::string& result) {
    char exePath[MAX_PATH];
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string exeFolder = exePath;
    exeFolder = exeFolder.substr(0, exeFolder.find_last_of("\\/") + 1);

    char currentFolder[MAX_PATH];
    GetCurrentDirectoryA(MAX_PATH, currentFolder);

    std::vector<std::string> candidates = {
        std::string(currentFolder) + "\\",
        exeFolder,
        exeFolder + "..\\",
        exeFolder + "..\\..\\",
        exeFolder + "..\\..\\..\\",
    };
    for (const std::string& folder : candidates) {
        if (folderExists(folder + "assets") && folderExists(folder + "shaders")) {
            result = folder;
            return true;
        }
    }
    return false;
}

static void clearKeyPresses() {
    for (int i = 0; i < 256; i++) keyWasPressed[i] = false;
}

// Handles all waiting window events.
static void processWindowMessages() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static HDC deviceContext;

static void renderFrame() {
    float aspect = (float)windowWidth / (float)windowHeight;
    glViewport(0, 0, windowWidth, windowHeight);
    renderWorld(currentCamera(aspect), aspect);
    drawHud();
}

// ------------------------------------------------------------------ self-test (--autotest <folder>)
// Plays a scripted tour of the game, saves screenshots and writes a PASS/FAIL report.

// Writes a 4-byte number into a byte array (little-endian, as BMP files use).
static void putUint32(uint8_t* bytes, uint32_t value) {
    bytes[0] = (uint8_t)(value & 0xFF);
    bytes[1] = (uint8_t)((value >> 8) & 0xFF);
    bytes[2] = (uint8_t)((value >> 16) & 0xFF);
    bytes[3] = (uint8_t)((value >> 24) & 0xFF);
}

// Draws one frame and saves it as a 24-bit .bmp image.
static void saveScreenshot(const std::string& path) {
    renderFrame();
    glFinish();

    int width = windowWidth, height = windowHeight;

    // each row of a BMP must be a multiple of 4 bytes long
    int rowBytes = width * 3;
    while (rowBytes % 4 != 0) rowBytes++;

    std::vector<uint8_t> pixels((size_t)rowBytes * height);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
    SwapBuffers(deviceContext);

    FILE* file = fopen(path.c_str(), "wb");
    if (!file) return;

    // the 54-byte BMP header
    uint8_t header[54] = {0};
    header[0] = 'B';
    header[1] = 'M';
    putUint32(header + 2, 54 + (uint32_t)pixels.size());   // file size
    putUint32(header + 10, 54);                            // where the pixels start
    putUint32(header + 14, 40);                            // size of the info part
    putUint32(header + 18, (uint32_t)width);
    putUint32(header + 22, (uint32_t)height);
    header[26] = 1;                                        // planes
    header[28] = 24;                                       // bits per pixel

    fwrite(header, 1, 54, file);
    fwrite(pixels.data(), 1, pixels.size(), file);
    fclose(file);
}

// Runs the game for some seconds at a steady 60 frames per second (without drawing).
static void simulate(float seconds) {
    const float dt = 1.0f / 60.0f;
    for (float t = 0; t < seconds; t += dt) {
        processWindowMessages();
        update(dt);
        clearKeyPresses();
    }
}

static void pressKey(int key) {
    keyWasPressed[key] = true;
    keyIsDown[key] = true;
    simulate(1.0f / 60.0f);
    keyIsDown[key] = false;
}

static void holdKey(int key, float seconds) {
    keyIsDown[key] = true;
    simulate(seconds);
    keyIsDown[key] = false;
}

struct TestReport {
    FILE* file = nullptr;
    int passed = 0;
    int failed = 0;

    void check(bool ok, const std::string& description) {
        fprintf(file, "[%s] %s\n", ok ? "PASS" : "FAIL", description.c_str());
        if (ok) passed++;
        else failed++;
    }
};

static void testInteractiveObject(TestReport& report, Scene& scene, int index, const std::string& shotPath) {
    SceneObject& object = scene.objects[index];
    float objectYaw = radians(object.yaw);
    vec3 objectFront(std::sin(objectYaw), 0, std::cos(objectYaw));
    vec3 center = worldCenter(object);

    // stand in front of the object, but facing away: E must not do anything
    scene.playerPos = vec3(center.x, 0, center.z) + objectFront * (object.inter.range * 0.6f);
    resolveCollisions(scene, scene.playerPos);
    scene.playerYaw = -objectYaw + PI;
    scene.playerPitch = 0;
    pressKey('E');
    report.check(interactionPhase == PHASE_NONE, object.label + ": not triggered when looking away");

    // now face the object: E must start the interaction
    vec3 toObject = center - scene.playerPos;
    toObject.y = 0;
    scene.playerYaw = std::atan2(toObject.x, -toObject.z);
    bool facingAway;
    int target = findInteractionTarget(facingAway);
    pressKey('E');
    report.check(interactionPhase != PHASE_NONE && interactingObject == index,
                 object.label + ": triggered in range and facing it (target=" + std::to_string(target) + ")");

    simulate(TIME_FLY_TO_OBJECT + 1.2f);
    saveScreenshot(shotPath);

    // after the interaction everything must be back to normal
    simulate(TIME_ANIMATING + TIME_FLY_BACK + 0.3f);
    bool isReset = interactionPhase == PHASE_NONE && object.strength == 0 && object.spin == 0 && object.tint.x == 1;
    report.check(isReset, object.label + ": resets after the interaction");
}

static void testScene(TestReport& report, int sceneIndex, const std::string& folder) {
    std::string prefix = folder + "\\s" + std::to_string(sceneIndex + 1) + "_";

    switchScene(sceneIndex);
    simulate(0.8f);
    Scene& scene = currentScene();
    scene.playerPos = scene.startPos;
    scene.playerYaw = scene.startYaw;
    scene.playerPitch = 0;

    // camera views
    viewMode = VIEW_PLAYER;
    thirdPerson = false;
    simulate(0.2f);
    saveScreenshot(prefix + "first_person.bmp");

    pressKey('P'); simulate(0.2f); saveScreenshot(prefix + "third_person.bmp");
    report.check(thirdPerson, scene.name + ": P toggles third person");
    pressKey('T'); simulate(0.1f); saveScreenshot(prefix + "view_top.bmp");
    report.check(viewMode == VIEW_TOP, scene.name + ": T = top view");
    pressKey('F'); simulate(0.1f); saveScreenshot(prefix + "view_front.bmp");
    report.check(viewMode == VIEW_FRONT, scene.name + ": F = front view");
    pressKey('G'); simulate(0.1f); saveScreenshot(prefix + "view_side.bmp");
    report.check(viewMode == VIEW_SIDE, scene.name + ": G = side view");

    // movement works in an overview view and is time based
    vec3 before = scene.playerPos;
    holdKey('W', 0.5f);
    float moved = length(scene.playerPos - before);
    report.check(moved > 1.3f && moved < 1.9f,
                 scene.name + ": W moves ~1.6 m in 0.5 s while in side view (moved " + std::to_string(moved) + ")");

    pressKey('P');
    report.check(viewMode == VIEW_PLAYER, scene.name + ": P returns to normal navigation");
    thirdPerson = false;

    // walls stop the player
    scene.playerPos = vec3(scene.minX + 1, 0, 0);
    scene.playerYaw = -PI / 2;
    holdKey('W', 2.0f);
    report.check(scene.playerPos.x >= scene.minX + PLAYER_RADIUS, scene.name + ": west boundary stops the player");

    // E far away from everything does nothing
    scene.playerPos = scene.startPos;
    scene.playerYaw = scene.startYaw + PI;
    pressKey('E');
    report.check(interactionPhase == PHASE_NONE, scene.name + ": E out of range does nothing");

    // every interactive object
    int shotNumber = 0;
    for (size_t i = 0; i < scene.objects.size(); i++) {
        if (!scene.objects[i].interactive()) continue;
        shotNumber++;
        testInteractiveObject(report, scene, (int)i, prefix + "interact_" + std::to_string(shotNumber) + ".bmp");
    }

    // horror mode
    scene.playerPos = scene.startPos;
    scene.playerYaw = scene.startYaw;
    scene.playerPitch = 0.1f;
    pressKey('H'); simulate(2.0f); saveScreenshot(prefix + "horror.bmp");
    thirdPerson = true; simulate(0.3f); saveScreenshot(prefix + "horror_third.bmp"); thirdPerson = false;
    pressKey('H'); simulate(1.8f);
    report.check(horrorAmount == 0, scene.name + ": horror toggles off");
}

static void runAutotest(const std::string& folder) {
    CreateDirectoryA(folder.c_str(), nullptr);

    TestReport report;
    report.file = fopen((folder + "\\report.txt").c_str(), "w");
    if (!report.file) return;

    for (int i = 0; i < (int)scenes.size(); i++) {
        testScene(report, i, folder);
    }

    fprintf(report.file, "\n%d passed, %d failed\n", report.passed, report.failed);
    fclose(report.file);
}

// ------------------------------------------------------------------ start-up

static void showErrorAndQuit(const std::string& message) {
    MessageBoxA(nullptr, message.c_str(), "Derelict Station", MB_ICONERROR);
    ExitProcess(1);
}

// Creates the game window in the middle of the screen.
static HWND createMainWindow(HINSTANCE instance) {
    WNDCLASSA windowClass = {};
    windowClass.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    windowClass.lpszClassName = "DerelictStation";
    RegisterClassA(&windowClass);

    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);

    // the drawing area is 1600x900 (or smaller on small screens); AdjustWindowRect adds the borders
    RECT area = {0, 0, std::min(1600, screenWidth - 80), std::min(900, screenHeight - 120)};
    AdjustWindowRect(&area, WS_OVERLAPPEDWINDOW, FALSE);
    int width = area.right - area.left;
    int height = area.bottom - area.top;

    return CreateWindowA("DerelictStation", "Derelict Station  -  DMET 502 Project 2", WS_OVERLAPPEDWINDOW,
                         (screenWidth - width) / 2, (screenHeight - height) / 2, width, height,
                         nullptr, nullptr, instance, nullptr);
}

// Loads the shaders, models, scenes and sounds.
static void loadGame() {
    std::string error;
    if (!sceneShader.load(shaderDir + "scene.vert", shaderDir + "scene.frag", error))
        showErrorAndQuit("Shader error:\n" + error);
    if (!hud.init(shaderDir, error))
        showErrorAndQuit("HUD shader error:\n" + error);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_MULTISAMPLE);

    astronautModel = getModel("astronaut");
    buildScenes(scenes);
    for (Scene& scene : scenes) computeColliders(scene);

    Audio::init(g_assetDir + "sounds\\");
    Audio::loop("ambient", 550);
}

// Checks the command line for "--autotest <folder>" and runs the self-test if found.
static void runAutotestIfAsked(const char* commandLine) {
    std::string args = commandLine ? commandLine : "";
    while (!args.empty() && (args.back() == ' ' || args.back() == '"')) args.pop_back();

    const std::string flag = "--autotest";
    if (args.compare(0, flag.size(), flag) != 0) return;   // does not start with --autotest

    std::string folder = "autotest";
    if (args.size() > flag.size() + 1) folder = args.substr(flag.size() + 1);

    try {
        runAutotest(folder);
    } catch (const std::exception& ex) {
        FILE* file = fopen((folder + "\\exception.txt").c_str(), "w");
        if (file) {
            fprintf(file, "%s\n", ex.what());
            fclose(file);
        }
    }
    gameIsRunning = false;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR commandLine, int) {
    SetProcessDPIAware();

    std::string root;
    if (!findDataFolder(root))
        showErrorAndQuit("Could not find the 'assets' and 'shaders' folders.\nRun the game from the project folder.");
    g_assetDir = root + "assets\\";
    shaderDir = root + "shaders\\";

    HWND window = createMainWindow(instance);
    HGLRC glContext;
    char error[512];
    if (!createGLContext(window, deviceContext, glContext, error, sizeof error)) showErrorAndQuit(error);

    RECT clientArea;
    GetClientRect(window, &clientArea);
    windowWidth = clientArea.right;
    windowHeight = clientArea.bottom;

    loadGame();

    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    runAutotestIfAsked(commandLine);
    showMessage("Entering: " + currentScene().name);

    // ---- the game loop: handle input, update, draw, repeat
    LARGE_INTEGER ticksPerSecond, lastTicks, nowTicks;
    QueryPerformanceFrequency(&ticksPerSecond);
    QueryPerformanceCounter(&lastTicks);

    while (gameIsRunning) {
        processWindowMessages();

        // dt = seconds since the last frame (capped so a long pause does not teleport the player)
        QueryPerformanceCounter(&nowTicks);
        float dt = (float)((nowTicks.QuadPart - lastTicks.QuadPart) / (double)ticksPerSecond.QuadPart);
        lastTicks = nowTicks;
        dt = clampf(dt, 0.0f, 0.1f);

        update(dt);
        clearKeyPresses();
        mouseClicked = false;

        renderFrame();
        SwapBuffers(deviceContext);
    }

    Audio::shutdown();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(glContext);
    DestroyWindow(window);
    return 0;
}
