// =====================================================================================
//  DERELICT STATION  -  DMET 502 Computer Graphics, Project 2 (3D World Navigation)
//  Modern OpenGL 3.3 core profile, Win32 window, no third-party libraries.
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

std::string g_assetDir;            // ".../assets/"  (used by scenes.cpp)
static std::string g_shaderDir;    // ".../shaders/"

// ------------------------------------------------------------------ constants
static const float FOV_DEG = 60.0f;
static const float PLAYER_RADIUS = 0.35f;
static const float WALK_SPEED = 3.2f;       // metres / second
static const float TURN_SPEED = 1.9f;       // radians / second
static const float PITCH_SPEED = 1.3f;
static const float EYE_HEIGHT = 1.62f;
static const float T_FOCUS_IN = 0.9f, T_ACTIVE = 3.2f, T_FOCUS_OUT = 1.0f;

// ------------------------------------------------------------------ input
static bool g_keyDown[256], g_keyPressed[256];
static bool g_clicked = false;
static float g_clickX = 0, g_clickY = 0;
static int g_width = 1600, g_height = 900;
static bool g_running = true;

// ------------------------------------------------------------------ game state
enum ViewMode { VIEW_PLAYER, VIEW_TOP, VIEW_FRONT, VIEW_SIDE };
enum InteractState { I_IDLE, I_FOCUS_IN, I_ACTIVE, I_FOCUS_OUT };
struct Cam { vec3 pos, target, up{0, 1, 0}; };
struct Lights { vec3 dirDir, dirCol, ptPos, ptCol, spotPos, spotDir, spotCol, ambient, panel; };

static std::vector<Scene> g_scenes;
static int g_cur = 0;
static ViewMode g_view = VIEW_PLAYER;
static bool g_thirdPerson = false;
static int g_dirPreset = 0, g_pointPreset = 0, g_spotPreset = 0;
static bool g_horror = false;
static float g_horrorF = 0;                 // smoothed 0..1
static InteractState g_istate = I_IDLE;
static float g_itime = 0;
static int g_iobj = -1;
static Cam g_camFrom;
static std::string g_message;
static float g_messageTime = 0;
static float g_fade = 0;
static float g_stepTimer = 0, g_bumpCooldown = 0, g_walkPhase = 0;
static float g_time = 0;
static Shader g_shader;
static Hud g_hud;
static Model* g_playerModel = nullptr;

static Scene& S() { return g_scenes[g_cur]; }
static vec3 flatForward(float yaw) { return vec3(std::sin(yaw), 0, -std::cos(yaw)); }
static vec3 flatRight(float yaw) { return vec3(std::cos(yaw), 0, std::sin(yaw)); }
static float hash1(float x) { float v = std::sin(x * 12.9898f) * 43758.5453f; return v - std::floor(v); }
static void message(const std::string& m) { g_message = m; g_messageTime = 2.5f; }

// ------------------------------------------------------------------ object transforms
static mat4 baseMatrix(const SceneObject& o) {
    return translate(o.pos) * rotateY(radians(o.yaw)) * scale(vec3(o.scale));
}
static vec3 worldCenter(const SceneObject& o) { return transformPoint(baseMatrix(o), o.model->center()); }

static mat4 objectMatrix(const SceneObject& o) {
    const Model* m = o.model;
    vec3 c = m->center();
    mat4 anim;
    switch (o.inter.type) {
    case ANIM_TRANSLATE:
        anim = translate(o.inter.axis * (o.inter.amount * smoothstepf(o.strength)));
        break;
    case ANIM_ROTATE: {
        float a = radians(o.spin);
        mat4 r = o.inter.axis.z > 0.5f ? rotateZ(a) : (o.inter.axis.x > 0.5f ? rotateX(a) : rotateY(a));
        anim = translate(c) * r * translate(-c);
        break;
    }
    case ANIM_SCALE: {
        float s = 1.0f + o.inter.amount * o.strength * (0.55f + 0.45f * std::sin(o.animTime * 7.0f));
        anim = translate(c) * scale(vec3(s)) * translate(-c);
        break;
    }
    default: break;
    }
    // passive horror motion (objects move on their own, no interaction needed)
    mat4 idle;
    float k = g_horrorF, t = o.idlePhase * o.idleSpeed;
    if (k > 0.001f) {
        switch (o.idle) {
        case IDLE_SWING: {
            vec3 pivot(c.x, m->bmax.y, c.z);
            float ax = radians(o.idleAmount) * k * std::sin(t * 2.1f);
            float az = radians(o.idleAmount * 0.6f) * k * std::sin(t * 1.37f + 1.0f);
            idle = translate(pivot) * rotateX(ax) * rotateZ(az) * translate(-pivot);
            break;
        }
        case IDLE_SPIN:
            idle = translate(vec3(c.x, 0, c.z)) * rotateY(radians(o.idleAmount * t + 25.0f * std::sin(t * 1.3f)) * k) * translate(vec3(-c.x, 0, -c.z));
            break;
        case IDLE_DRIFT:
            idle = translate(vec3(std::sin(t) * o.idleAmount, 0, std::sin(t * 0.7f) * o.idleAmount * 0.4f) * k) *
                   translate(vec3(c.x, 0, c.z)) * rotateY(std::sin(t * 0.9f) * 0.25f * k) * translate(vec3(-c.x, 0, -c.z));
            break;
        case IDLE_RATTLE: {
            float a = o.idleAmount * k * (0.4f + 0.6f * std::fabs(std::sin(t * 0.8f)));
            idle = translate(vec3(std::sin(t * 37.0f), std::fabs(std::sin(t * 23.0f)), std::sin(t * 29.0f + 1.0f)) * a);
            break;
        }
        default: break;
        }
    }
    return baseMatrix(o) * idle * anim;
}

static void computeColliders(Scene& s) {
    for (auto& o : s.objects) {
        if (o.collider != COL_BOX) continue;
        mat4 b = baseMatrix(o);
        vec3 mn(1e9f), mx(-1e9f);
        for (int i = 0; i < 8; i++) {
            vec3 p((i & 1) ? o.model->bmax.x : o.model->bmin.x, (i & 2) ? o.model->bmax.y : o.model->bmin.y, (i & 4) ? o.model->bmax.z : o.model->bmin.z);
            vec3 w = transformPoint(b, p);
            mn = vec3(std::fmin(mn.x, w.x), 0, std::fmin(mn.z, w.z));
            mx = vec3(std::fmax(mx.x, w.x), 0, std::fmax(mx.z, w.z));
        }
        o.boxMinX = mn.x + 0.05f; o.boxMaxX = mx.x - 0.05f; o.boxMinZ = mn.z + 0.05f; o.boxMaxZ = mx.z - 0.05f;
    }
}

// pushes the player out of props and keeps them inside the room. returns true on contact
static bool resolveCollisions(Scene& s, vec3& p) {
    bool hit = false;
    for (auto& o : s.objects) {
        if (o.collider == COL_BOX) {
            float cx = clampf(p.x, o.boxMinX, o.boxMaxX), cz = clampf(p.z, o.boxMinZ, o.boxMaxZ);
            float dx = p.x - cx, dz = p.z - cz, d = std::sqrt(dx * dx + dz * dz);
            if (d < PLAYER_RADIUS) {
                hit = true;
                if (d > 1e-4f) { p.x = cx + dx / d * PLAYER_RADIUS; p.z = cz + dz / d * PLAYER_RADIUS; }
                else {   // centre is inside the box: leave through the closest side
                    float l = p.x - o.boxMinX, r = o.boxMaxX - p.x, b = p.z - o.boxMinZ, f = o.boxMaxZ - p.z;
                    float mn = std::fmin(std::fmin(l, r), std::fmin(b, f));
                    if (mn == l) p.x = o.boxMinX - PLAYER_RADIUS; else if (mn == r) p.x = o.boxMaxX + PLAYER_RADIUS;
                    else if (mn == b) p.z = o.boxMinZ - PLAYER_RADIUS; else p.z = o.boxMaxZ + PLAYER_RADIUS;
                }
            }
        } else if (o.collider == COL_CIRCLE) {
            float dx = p.x - o.pos.x, dz = p.z - o.pos.z, d = std::sqrt(dx * dx + dz * dz), r = o.circleRadius + PLAYER_RADIUS;
            if (d < r && d > 1e-4f) { hit = true; p.x = o.pos.x + dx / d * r; p.z = o.pos.z + dz / d * r; }
        }
    }
    // scene boundaries (left / right / forward / backward)
    vec3 before = p;
    p.x = clampf(p.x, s.minX + PLAYER_RADIUS + 0.05f, s.maxX - PLAYER_RADIUS - 0.05f);
    p.z = clampf(p.z, s.minZ + PLAYER_RADIUS + 0.05f, s.maxZ - PLAYER_RADIUS - 0.05f);
    if (before.x != p.x || before.z != p.z) hit = true;
    return hit;
}

// ------------------------------------------------------------------ cameras
static Cam playerCam() {
    Scene& s = S();
    vec3 p = s.playerPos;
    float yaw = s.playerYaw, pitch = s.playerPitch;
    vec3 look(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
    float bob = std::sin(g_walkPhase * 2.0f) * 0.035f;
    Cam c;
    if (!g_thirdPerson) {   // first person: the camera is the astronaut's eyes
        c.pos = p + vec3(0, EYE_HEIGHT + bob, 0);
        c.target = c.pos + look;
    } else {                // third person: over the right shoulder, upper body visible
        vec3 f = flatForward(yaw), r = flatRight(yaw);
        c.pos = p + vec3(0, 2.05f, 0) - f * 2.6f + r * 0.6f;
        c.pos.x = clampf(c.pos.x, s.minX + 0.2f, s.maxX - 0.2f);
        c.pos.z = clampf(c.pos.z, s.minZ + 0.2f, s.maxZ - 0.2f);
        c.pos.y = std::fmin(c.pos.y, s.height - 0.2f);
        c.target = p + vec3(0, 1.45f, 0) + r * 0.6f + look * 4.0f;
    }
    return c;
}

// top / front / side views that frame the whole room
static Cam overviewCam(ViewMode v, float aspect) {
    Scene& s = S();
    float cx = (s.minX + s.maxX) * 0.5f, cz = (s.minZ + s.maxZ) * 0.5f;
    float hx = (s.maxX - s.minX) * 0.5f, hz = (s.maxZ - s.minZ) * 0.5f, H = s.height;
    float ty = std::tan(radians(FOV_DEG) * 0.5f), tx = ty * aspect;
    Cam c;
    if (v == VIEW_TOP) {
        float d = std::fmax(hx / tx, hz / ty) * 1.05f + H;
        c.pos = vec3(cx, d, cz); c.target = vec3(cx, 0, cz); c.up = vec3(0, 0, -1);
    } else if (v == VIEW_FRONT) {
        float d = std::fmax(hx / tx, H * 0.5f / ty) * 1.1f;
        c.pos = vec3(cx, H * 1.35f, s.maxZ + d); c.target = vec3(cx, H * 0.1f, cz);
    } else {   // side view from the wall that has no door corridor behind it
        float d = std::fmax(hz / tx, H * 0.5f / ty) * 1.1f;
        c.pos = s.sideFromEast ? vec3(s.maxX + d, H * 1.35f, cz) : vec3(s.minX - d, H * 1.35f, cz);
        c.target = vec3(cx, H * 0.1f, cz);
    }
    return c;
}

static Cam normalCam(float aspect) { return g_view == VIEW_PLAYER ? playerCam() : overviewCam(g_view, aspect); }

// predefined camera for each interactive object: distance + viewing angle around its front
static Cam focusCam(const SceneObject& o) {
    Scene& s = S();
    vec3 c = worldCenter(o);
    float dist = o.model->radius() * o.scale / std::tan(radians(FOV_DEG) * 0.5f) * o.inter.camZoom * 0.95f;
    float a = radians(o.yaw + o.inter.camYaw), p = radians(o.inter.camPitch);
    vec3 dir(std::sin(a) * std::cos(p), std::sin(p), std::cos(a) * std::cos(p));
    Cam cam;
    cam.pos = c + dir * dist;
    cam.pos.x = clampf(cam.pos.x, s.minX + 0.3f, s.maxX - 0.3f);
    cam.pos.z = clampf(cam.pos.z, s.minZ + 0.3f, s.maxZ - 0.3f);
    cam.pos.y = clampf(cam.pos.y, 0.3f, s.height - 0.2f);
    cam.target = c;
    return cam;
}

static Cam blendCam(const Cam& a, const Cam& b, float t) {
    t = smoothstepf(t);
    Cam c; c.pos = mix(a.pos, b.pos, t); c.target = mix(a.target, b.target, t); c.up = normalize(mix(a.up, b.up, t));
    if (length(c.up) < 0.1f) c.up = vec3(0, 1, 0);
    return c;
}

static Cam currentCam(float aspect) {
    Cam cam;
    if (g_istate == I_IDLE) cam = normalCam(aspect);
    else {
        const SceneObject& o = S().objects[g_iobj];
        Cam f = focusCam(o);
        if (g_istate == I_FOCUS_IN) cam = blendCam(g_camFrom, f, g_itime / T_FOCUS_IN);
        else if (g_istate == I_ACTIVE) cam = f;
        else cam = blendCam(f, normalCam(aspect), g_itime / T_FOCUS_OUT);
    }
    // horror: camera shake, random jolts and a slow sickly roll
    float h = g_horrorF, t = g_time;
    if (h > 0.001f) {
        vec3 shake = vec3(std::sin(t * 23.0f) * 0.6f + std::sin(t * 41.0f + 1.0f) * 0.4f,
                          std::sin(t * 29.0f + 2.0f) * 0.5f + std::sin(t * 17.0f) * 0.3f,
                          std::sin(t * 19.0f + 4.0f) * 0.6f + std::sin(t * 37.0f) * 0.3f) * (0.03f * h);
        float jolt = std::pow(std::fmax(0.0f, std::sin(t * 0.9f)), 40.0f) * 0.12f * h;
        shake += vec3(std::sin(t * 60.0f), std::cos(t * 53.0f), std::sin(t * 47.0f)) * jolt;
        cam.pos += shake;
        cam.target += shake * 0.4f;
        vec3 right = normalize(cross(cam.target - cam.pos, cam.up));
        cam.up = normalize(cam.up + right * (std::sin(t * 1.7f) * 0.05f * h));
    }
    return cam;
}

// ------------------------------------------------------------------ interactions
static int findInteractionTarget(bool& outOfAngle) {
    Scene& s = S();
    outOfAngle = false;
    vec3 f = flatForward(s.playerYaw);
    int best = -1; float bestD = 1e9f;
    for (size_t i = 0; i < s.objects.size(); i++) {
        const SceneObject& o = s.objects[i];
        if (!o.interactive()) continue;
        vec3 d = worldCenter(o) - s.playerPos; d.y = 0;
        float dist = length(d);
        if (dist > o.inter.range) continue;
        float ang = dist < 1e-3f ? 0 : std::acos(clampf(dot(d * (1.0f / dist), f), -1, 1)) * 180.0f / PI;
        if (ang > o.inter.angle) { outOfAngle = true; continue; }
        if (dist < bestD) { bestD = dist; best = (int)i; }
    }
    return best;
}

static void resetObject(SceneObject& o) { o.strength = 0; o.spin = 0; o.animTime = 0; o.tint = vec3(1, 1, 1); }

static void cancelInteraction() {
    if (g_istate != I_IDLE && g_iobj >= 0) resetObject(S().objects[g_iobj]);
    g_istate = I_IDLE; g_iobj = -1;
}

static void updateInteraction(float dt) {
    if (g_istate == I_IDLE) return;
    SceneObject& o = S().objects[g_iobj];
    g_itime += dt;
    o.animTime += dt;
    if (g_istate == I_FOCUS_IN) {
        o.strength = smoothstepf(g_itime / T_FOCUS_IN);
        if (g_itime >= T_FOCUS_IN) { g_istate = I_ACTIVE; g_itime = 0; }
    } else if (g_istate == I_ACTIVE) {
        o.strength = 1;
        if (g_itime >= T_ACTIVE) {
            g_istate = I_FOCUS_OUT; g_itime = 0;
            // rotation glides to a pose identical to the start (multiple of the model's symmetry)
            float sym = o.inter.symmetry;
            o.settleFrom = o.spin;
            o.settleTo = std::ceil((o.spin + o.inter.amount * T_FOCUS_OUT * 0.5f) / sym) * sym;
        }
    } else {
        float k = clampf(g_itime / T_FOCUS_OUT, 0, 1);
        o.strength = 1.0f - smoothstepf(k);
        if (o.inter.type == ANIM_ROTATE) o.spin = lerpf(o.settleFrom, o.settleTo, 1.0f - (1.0f - k) * (1.0f - k));
        if (g_itime >= T_FOCUS_OUT) {   // back to normal navigation, object back to its initial state
            resetObject(o);
            g_istate = I_IDLE; g_iobj = -1;
            return;
        }
    }
    if (o.inter.type == ANIM_ROTATE && g_istate != I_FOCUS_OUT) o.spin += o.inter.amount * o.strength * dt;
    if (o.inter.type == ANIM_COLOR) {
        float blink = std::fmod(o.animTime * 2.5f, 1.0f) < 0.5f ? 1.0f : 0.55f;
        o.tint = mix(vec3(1, 1, 1), o.inter.color * blink, o.strength);
    }
}

static void tryInteract(float aspect) {
    if (g_istate != I_IDLE) return;
    bool outOfAngle = false;
    int t = findInteractionTarget(outOfAngle);
    if (t < 0) {   // outside every object's distance/angle: nothing happens
        message(outOfAngle ? "Face the object to interact with it" : "Nothing in range - move closer to an object");
        return;
    }
    g_camFrom = normalCam(aspect);
    g_iobj = t; g_istate = I_FOCUS_IN; g_itime = 0;
    g_messageTime = 0;
    SceneObject& o = S().objects[t];
    resetObject(o);
    Audio::play(o.inter.sound);
}

// ------------------------------------------------------------------ lights
static Lights computeLights(Scene& s) {
    LightRig& R = s.lights;
    float t = g_time, h = g_horrorF;
    Lights L;
    L.dirDir = R.dirDirection;
    L.dirCol = mix(R.dirPalette[g_dirPreset], R.dirPalette[g_dirPreset] * vec3(0.55f, 0.2f, 0.2f), h);

    // point light: rotating-beacon pulse; horror makes it stutter and crawl around
    float pulse = 0.35f + 0.65f * std::pow(0.5f + 0.5f * std::sin(t * 4.0f), 2.0f);
    float f = hash1(std::floor(t * 14.0f));
    float stutter = f > 0.32f ? 0.25f + 0.75f * hash1(std::floor(t * 14.0f) + 7.0f) : 0.02f;
    L.ptCol = R.pointPalette[g_pointPreset] * lerpf(pulse, stutter, h);
    L.ptPos = transformPoint(s.objects[R.pointObject].world, R.pointLocal) +
              vec3(std::sin(t * 0.7f) * 1.3f, std::sin(t * 1.3f) * 0.5f - 0.4f, std::cos(t * 0.9f) * 1.3f) * h;

    // spotlight: follows its (possibly swinging) fixture; horror makes it sweep and dim
    const mat4& sw = s.objects[R.spotObject].world;
    L.spotPos = transformPoint(sw, R.spotLocal);
    vec3 sd = normalize(transformDir(sw, R.spotLocalDir));
    sd = normalize(sd + vec3(std::sin(t * 0.8f) * 0.45f, 0, std::sin(t * 1.1f + 1.0f) * 0.45f) * h);
    L.spotDir = sd;
    float sflick = 0.96f + 0.04f * std::sin(t * 50.0f);
    float hflick = hash1(std::floor(t * 9.0f) + 3.0f) > 0.25f ? 0.55f : 0.08f;
    L.spotCol = R.spotPalette[g_spotPreset] * sflick * lerpf(1.0f, hflick, h);

    L.ambient = s.ambient * (1.0f - 0.55f * h);
    // ceiling panels: an occasional dip normally, violent flicker in horror mode
    float pn = hash1(std::floor(t * 6.0f) + 11.0f) > 0.97f ? 0.4f : 1.0f;
    float ph = hash1(std::floor(t * 16.0f) + 5.0f) > 0.45f ? 0.25f : 0.02f;
    float panel = lerpf(pn, ph, h);
    L.panel = vec3(panel, panel * (1.0f - 0.4f * h), panel * (1.0f - 0.45f * h));
    return L;
}

// ------------------------------------------------------------------ rendering
static Lights g_lights;
static float maxComp(vec3 v) { return std::fmax(v.x, std::fmax(v.y, v.z)); }

static void drawModel(const Model* m, const mat4& M, vec3 tint) {
    g_shader.set("uModel", M);
    g_shader.set("uTint", tint);
    glBindVertexArray(m->vao);
    Scene& s = S();
    for (const SubMesh& part : m->parts) {
        const Material& mat = m->materials[part.material];
        vec3 emit(1, 1, 1);
        if (mat.kind == EMIT_CEILING_PANEL) emit = g_lights.panel;
        else if (mat.kind == EMIT_POINT_LAMP) emit = g_lights.ptCol * (1.6f / std::fmax(1.0f, maxComp(s.lights.pointPalette[0])));
        else if (mat.kind == EMIT_SPOT_LAMP) emit = g_lights.spotCol * (1.6f / std::fmax(1.0f, maxComp(s.lights.spotPalette[0])));
        g_shader.set("uKd", mat.Kd);
        g_shader.set("uKs", mat.Ks);
        g_shader.set("uKe", mat.kind == EMIT_STATIC ? mat.Ke : vec3(1, 1, 1) * std::fmax(maxComp(mat.Ke), 1.0f));
        g_shader.set("uNs", std::fmax(mat.Ns, 1.0f));
        g_shader.set("uEmitScale", emit);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mat.texture);
        glDrawElements(GL_TRIANGLES, part.indexCount, GL_UNSIGNED_INT, (void*)(size_t)(part.firstIndex * sizeof(uint32_t)));
    }
}

static void renderWorld(const Cam& cam, float aspect) {
    Scene& s = S();
    for (auto& o : s.objects) o.world = objectMatrix(o);
    g_lights = computeLights(s);

    vec3 fog = s.fogColor * (1.0f - 0.4f * g_horrorF) + vec3(0.03f, 0.0f, 0.0f) * g_horrorF;
    glClearColor(fog.x, fog.y, fog.z, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    g_shader.use();
    g_shader.set("uProj", perspective(radians(FOV_DEG), aspect, 0.05f, 250.0f));
    g_shader.set("uView", lookAt(cam.pos, cam.target, cam.up));
    g_shader.set("uViewPos", cam.pos);
    g_shader.set("uTex", 0);
    g_shader.set("uAmbient", g_lights.ambient);
    g_shader.set("uDirDir", g_lights.dirDir);
    g_shader.set("uDirColor", g_lights.dirCol);
    g_shader.set("uPointPos", g_lights.ptPos);
    g_shader.set("uPointColor", g_lights.ptCol);
    g_shader.set("uSpotPos", g_lights.spotPos);
    g_shader.set("uSpotDir", g_lights.spotDir);
    g_shader.set("uSpotColor", g_lights.spotCol);
    g_shader.set("uSpotCos", std::cos(radians(s.lights.spotInner)), std::cos(radians(s.lights.spotOuter)));
    g_shader.set("uFogColor", fog);
    bool overview = g_view != VIEW_PLAYER && g_istate == I_IDLE;
    g_shader.set("uFogDensity", s.fogDensity * (overview ? 0.35f : 1.0f) * (1.0f + 1.6f * g_horrorF));
    g_shader.set("uHorror", g_horrorF);
    g_shader.set("uTime", g_time);
    g_shader.set("uResolution", (float)g_width, (float)g_height);

    drawModel(s.shell, mat4(), vec3(1, 1, 1));
    for (auto& o : s.objects) drawModel(o.model, o.world, o.tint);

    // the astronaut is drawn whenever the camera is not inside the helmet; while the camera is
    // focused on an object it is hidden if it would block the view of that object
    bool showPlayer = g_thirdPerson || g_view != VIEW_PLAYER || g_istate != I_IDLE;
    if (g_istate != I_IDLE) {
        vec3 toTarget = cam.target - cam.pos;
        float targetDist = length(toTarget);
        for (float hgt : {0.3f, 0.9f, 1.6f}) {
            vec3 toPlayer = s.playerPos + vec3(0, hgt, 0) - cam.pos;
            float d = length(toPlayer);
            bool inFront = d < targetDist && dot(toPlayer, toTarget) > std::cos(radians(38)) * d * targetDist;
            if (inFront || d < 0.8f) showPlayer = false;
        }
    }
    if (showPlayer) {
        float bob = std::fabs(std::sin(g_walkPhase)) * 0.04f;
        mat4 pm = translate(s.playerPos + vec3(0, bob, 0)) * rotateY(PI - s.playerYaw);
        drawModel(g_playerModel, pm, vec3(1, 1, 1));
    }
}

// ------------------------------------------------------------------ HUD
static float ui() { return clampf(g_height / 900.0f, 0.6f, 2.5f); }

static void buttonRects(Rect out[4]) {
    float k = ui(), w = 168 * k, h = 58 * k, gap = 10 * k;
    float x = g_width - 16 * k - 4 * w - 3 * gap, y = 16 * k;
    for (int i = 0; i < 4; i++) out[i] = {x + i * (w + gap), y, w, h};
}

static void drawHud() {
    Scene& s = S();
    float k = ui();
    g_hud.begin(g_width, g_height);
    vec3 cyan(0.45f, 0.95f, 1.0f), white(0.92f, 0.94f, 0.96f), gray(0.6f, 0.65f, 0.7f), red(1.0f, 0.25f, 0.2f);

    // scene + status panel
    g_hud.rect({16 * k, 16 * k, 640 * k, 112 * k}, vec3(0.0f, 0.02f, 0.04f), 0.55f);
    g_hud.frame({16 * k, 16 * k, 640 * k, 112 * k}, cyan, 0.35f, 2);
    char buf[256];
    snprintf(buf, sizeof buf, "SCENE %d/2  %s", g_cur + 1, s.name.c_str());
    g_hud.text(30 * k, 26 * k, buf, 28 * k, cyan);
    const char* viewName = g_view == VIEW_TOP ? "TOP VIEW" : g_view == VIEW_FRONT ? "FRONT VIEW" : g_view == VIEW_SIDE ? "SIDE VIEW"
                         : (g_thirdPerson ? "THIRD PERSON" : "FIRST PERSON");
    snprintf(buf, sizeof buf, "CAMERA: %s", viewName);
    g_hud.text(30 * k, 62 * k, buf, 19 * k, white);
    snprintf(buf, sizeof buf, "LIGHTS  DIR:%s  POINT:%s  SPOT:%s", s.lights.dirNames[g_dirPreset].c_str(),
             s.lights.pointNames[g_pointPreset].c_str(), s.lights.spotNames[g_spotPreset].c_str());
    g_hud.text(30 * k, 90 * k, buf, 17 * k, gray);

    // the four view buttons (keyboard or mouse)
    Rect b[4]; buttonRects(b);
    const char* labels[4] = {"TOP", "FRONT", "SIDE", "PERSPECTIVE"};
    const char* keys[4] = {"[T]", "[F]", "[G]", "[P]"};
    bool active[4] = {g_view == VIEW_TOP, g_view == VIEW_FRONT, g_view == VIEW_SIDE, g_view == VIEW_PLAYER};
    for (int i = 0; i < 4; i++) {
        g_hud.rect(b[i], active[i] ? vec3(0.05f, 0.35f, 0.45f) : vec3(0.02f, 0.04f, 0.07f), active[i] ? 0.85f : 0.65f);
        g_hud.frame(b[i], active[i] ? cyan : gray, 0.9f, active[i] ? 3.0f : 1.5f);
        float tw = g_hud.textWidth(labels[i], 20 * k);
        g_hud.text(b[i].x + (b[i].w - tw) * 0.5f, b[i].y + 7 * k, labels[i], 20 * k, white);
        std::string sub = keys[i];
        if (i == 3) sub += g_thirdPerson ? " 3RD" : " 1ST";
        float sw = g_hud.textWidth(sub, 16 * k);
        g_hud.text(b[i].x + (b[i].w - sw) * 0.5f, b[i].y + 33 * k, sub, 16 * k, active[i] ? cyan : gray);
    }

    // horror indicator
    if (g_horror) {
        float a = 0.6f + 0.4f * std::sin(g_time * 5.0f);
        std::string hs = "!! HORROR MODE !!";
        g_hud.text(g_width - 16 * k - g_hud.textWidth(hs, 24 * k), 86 * k, hs, 24 * k, red, a);
    }

    // crosshair (first person)
    if (g_view == VIEW_PLAYER && !g_thirdPerson && g_istate == I_IDLE) {
        float cx = g_width * 0.5f, cy = g_height * 0.5f;
        g_hud.rect({cx - 1.5f * k, cy - 8 * k, 3 * k, 16 * k}, white, 0.6f);
        g_hud.rect({cx - 8 * k, cy - 1.5f * k, 16 * k, 3 * k}, white, 0.6f);
    }

    // interaction prompt / progress
    if (g_istate == I_IDLE) {
        bool ooa; int t = findInteractionTarget(ooa);
        if (t >= 0) {
            const SceneObject& o = s.objects[t];
            std::string p = "[E] " + o.inter.action;
            float tw = g_hud.textWidth(p, 26 * k);
            float x = (g_width - tw) * 0.5f, y = g_height * 0.68f;
            g_hud.rect({x - 18 * k, y - 10 * k, tw + 36 * k, 76 * k}, vec3(0, 0.03f, 0.05f), 0.6f);
            g_hud.frame({x - 18 * k, y - 10 * k, tw + 36 * k, 76 * k}, cyan, 0.7f, 2);
            g_hud.text(x, y, p, 26 * k, cyan);
            std::string l = o.label;
            g_hud.text((g_width - g_hud.textWidth(l, 17 * k)) * 0.5f, y + 36 * k, l, 17 * k, gray);
        }
    } else {
        const SceneObject& o = s.objects[g_iobj];
        float total = T_FOCUS_IN + T_ACTIVE + T_FOCUS_OUT;
        float done = g_istate == I_FOCUS_IN ? g_itime : g_istate == I_ACTIVE ? T_FOCUS_IN + g_itime : T_FOCUS_IN + T_ACTIVE + g_itime;
        float w = 420 * k, x = (g_width - w) * 0.5f, y = g_height - 120 * k;
        g_hud.text((g_width - g_hud.textWidth(o.label, 22 * k)) * 0.5f, y - 34 * k, o.label, 22 * k, white);
        g_hud.rect({x, y, w, 10 * k}, vec3(0.1f, 0.1f, 0.12f), 0.8f);
        g_hud.rect({x, y, w * clampf(done / total, 0, 1), 10 * k}, cyan, 0.9f);
    }

    if (g_messageTime > 0) {
        float a = clampf(g_messageTime, 0, 1);
        float tw = g_hud.textWidth(g_message, 21 * k);
        g_hud.text((g_width - tw) * 0.5f, g_height * 0.6f, g_message, 21 * k, vec3(1.0f, 0.85f, 0.4f), a);
    }

    // controls
    const char* help[] = {"W/S move   A/D strafe   ARROWS look   E interact",
                          "1 / 2 / TAB switch scene    H horror mode",
                          "Z / X / C cycle directional / point / spot light    ESC quit"};
    for (int i = 0; i < 3; i++) g_hud.text(18 * k, g_height - (86 - i * 26) * k, help[i], 16 * k, gray, 0.85f);

    if (g_fade > 0) g_hud.rect({0, 0, (float)g_width, (float)g_height}, vec3(0, 0, 0), clampf(g_fade, 0, 1));
    g_hud.end();
}

// ------------------------------------------------------------------ update
static void switchScene(int idx) {
    if (idx == g_cur) return;
    cancelInteraction();
    g_cur = idx;
    g_fade = 1.0f;
    Audio::play("scene");
    message(std::string("Entering: ") + S().name);
}

static void setView(ViewMode v) {
    g_view = (g_view == v) ? VIEW_PLAYER : v;   // pressing the same button again returns to navigation
    Audio::play("click");
}

static void update(float dt) {
    float aspect = (float)g_width / (float)std::max(g_height, 1);
    Scene& s = S();
    g_time += dt;
    g_messageTime -= dt;
    g_fade = std::fmax(0.0f, g_fade - dt * 2.0f);
    g_bumpCooldown -= dt;

    // ---- discrete keys
    if (g_keyPressed[VK_ESCAPE]) g_running = false;
    if (g_keyPressed['1']) switchScene(0);
    if (g_keyPressed['2']) switchScene(1);
    if (g_keyPressed[VK_TAB]) switchScene((g_cur + 1) % (int)g_scenes.size());
    if (g_keyPressed['T']) setView(VIEW_TOP);
    if (g_keyPressed['F']) setView(VIEW_FRONT);
    if (g_keyPressed['G']) setView(VIEW_SIDE);
    if (g_keyPressed['P']) {
        if (g_view != VIEW_PLAYER) g_view = VIEW_PLAYER; else g_thirdPerson = !g_thirdPerson;
        Audio::play("click");
    }
    if (g_clicked) {
        Rect b[4]; buttonRects(b);
        if (b[0].contains(g_clickX, g_clickY)) setView(VIEW_TOP);
        else if (b[1].contains(g_clickX, g_clickY)) setView(VIEW_FRONT);
        else if (b[2].contains(g_clickX, g_clickY)) setView(VIEW_SIDE);
        else if (b[3].contains(g_clickX, g_clickY)) {
            if (g_view != VIEW_PLAYER) g_view = VIEW_PLAYER; else g_thirdPerson = !g_thirdPerson;
            Audio::play("click");
        }
    }
    if (g_keyPressed['H']) {
        g_horror = !g_horror;
        if (g_horror) { Audio::play("horror_sting"); Audio::loop("horror_loop", 900); message("Something is wrong with the station..."); }
        else { Audio::stop("horror_loop"); message("Systems stabilised"); }
    }
    if (g_keyPressed['Z']) { g_dirPreset = (g_dirPreset + 1) % 4; Audio::play("light"); message("Directional light: " + s.lights.dirNames[g_dirPreset]); }
    if (g_keyPressed['X']) { g_pointPreset = (g_pointPreset + 1) % 4; Audio::play("light"); message("Point light: " + s.lights.pointNames[g_pointPreset]); }
    if (g_keyPressed['C']) { g_spotPreset = (g_spotPreset + 1) % 4; Audio::play("light"); message("Spotlight: " + s.lights.spotNames[g_spotPreset]); }
    if (g_keyPressed['E']) tryInteract(aspect);

    g_horrorF = clampf(g_horrorF + (g_horror ? dt : -dt) / 1.5f, 0, 1);
    for (auto& o : S().objects) o.idlePhase += dt * (0.3f + 0.7f * g_horrorF);

    // ---- continuous movement (time based), disabled while the camera is focused on an object
    Scene& sc = S();
    if (g_istate == I_IDLE) {
        if (g_keyDown[VK_LEFT]) sc.playerYaw -= TURN_SPEED * dt;
        if (g_keyDown[VK_RIGHT]) sc.playerYaw += TURN_SPEED * dt;
        if (g_keyDown[VK_UP]) sc.playerPitch += PITCH_SPEED * dt;
        if (g_keyDown[VK_DOWN]) sc.playerPitch -= PITCH_SPEED * dt;
        sc.playerPitch = clampf(sc.playerPitch, -1.2f, 1.2f);

        vec3 f = flatForward(sc.playerYaw), r = flatRight(sc.playerYaw);
        vec3 move = f * (float)((g_keyDown['W'] ? 1 : 0) - (g_keyDown['S'] ? 1 : 0)) + r * (float)((g_keyDown['D'] ? 1 : 0) - (g_keyDown['A'] ? 1 : 0));
        if (length(move) > 0.01f) {
            sc.playerPos += normalize(move) * (WALK_SPEED * dt);
            g_walkPhase += dt * 9.0f;
            g_stepTimer -= dt;
            if (g_stepTimer <= 0) { Audio::play("footstep"); g_stepTimer = 0.42f; }
            if (resolveCollisions(sc, sc.playerPos) && g_bumpCooldown <= 0) { Audio::play("bump"); g_bumpCooldown = 0.7f; }
        } else {
            g_stepTimer = 0.1f;
            g_walkPhase = 0;
        }
    }
    updateInteraction(dt);
}

// ------------------------------------------------------------------ window
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE: g_running = false; return 0;
    case WM_SIZE: g_width = std::max(1, (int)LOWORD(lp)); g_height = std::max(1, (int)HIWORD(lp)); return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wp < 256) { if (!(lp & (1 << 30))) g_keyPressed[wp] = true; g_keyDown[wp] = true; }
        if (msg == WM_SYSKEYDOWN) break;
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wp < 256) g_keyDown[wp] = false;
        if (msg == WM_SYSKEYUP) break;
        return 0;
    case WM_KILLFOCUS: memset(g_keyDown, 0, sizeof g_keyDown); return 0;
    case WM_LBUTTONDOWN: g_clicked = true; g_clickX = (float)GET_X_LPARAM(lp); g_clickY = (float)GET_Y_LPARAM(lp); return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static bool dirExists(const std::string& p) { DWORD a = GetFileAttributesA(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

// assets/ and shaders/ live in the project folder; search upwards from the exe so it runs from bin/ or Visual Studio
static bool findDataRoot(std::string& root) {
    char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir = exe; dir = dir.substr(0, dir.find_last_of("\\/") + 1);
    char cwd[MAX_PATH]; GetCurrentDirectoryA(MAX_PATH, cwd);
    std::string candidates[] = {std::string(cwd) + "\\", dir, dir + "..\\", dir + "..\\..\\", dir + "..\\..\\..\\"};
    for (auto& c : candidates)
        if (dirExists(c + "assets") && dirExists(c + "shaders")) { root = c; return true; }
    return false;
}

// ------------------------------------------------------------------ autotest (--autotest <dir>)
// Drives the game through a scripted tour, saves screenshots and a pass/fail report. Used for verification.
static HDC g_dc;
static void renderFrame() {
    float aspect = (float)g_width / (float)g_height;
    glViewport(0, 0, g_width, g_height);
    renderWorld(currentCam(aspect), aspect);
    drawHud();
}
static void saveShot(const std::string& path) {
    renderFrame();
    glFinish();
    int w = g_width, h = g_height, row = (w * 3 + 3) & ~3;
    std::vector<uint8_t> px((size_t)row * h);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, w, h, GL_BGR, GL_UNSIGNED_BYTE, px.data());
    SwapBuffers(g_dc);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    uint8_t hd[54] = {'B', 'M'};
    uint32_t v;
    v = 54 + (uint32_t)px.size(); memcpy(hd + 2, &v, 4); v = 54; memcpy(hd + 10, &v, 4); v = 40; memcpy(hd + 14, &v, 4);
    memcpy(hd + 18, &w, 4); memcpy(hd + 22, &h, 4); hd[26] = 1; hd[28] = 24;
    fwrite(hd, 1, 54, f); fwrite(px.data(), 1, px.size(), f); fclose(f);
}
static void simulate(float seconds) {
    const float dt = 1.0f / 60.0f;
    for (float t = 0; t < seconds; t += dt) {
        MSG msg; while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        update(dt);
        memset(g_keyPressed, 0, sizeof g_keyPressed);
    }
}
static void pressKey(int k) { g_keyPressed[k] = true; g_keyDown[k] = true; simulate(1.0f / 60.0f); g_keyDown[k] = false; }

static void runAutotest(const std::string& dir) {
    CreateDirectoryA(dir.c_str(), nullptr);
    FILE* rep = fopen((dir + "\\report.txt").c_str(), "w");
    if (!rep) return;
    int pass = 0, fail = 0;
    auto check = [&](bool ok, const std::string& what) { fprintf(rep, "[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str()); ok ? pass++ : fail++; };
    for (int sc = 0; sc < (int)g_scenes.size(); sc++) {
        std::string p = dir + "\\s" + std::to_string(sc + 1) + "_";
        switchScene(sc); simulate(0.8f);
        Scene& s = S();
        s.playerPos = s.startPos; s.playerYaw = s.startYaw; s.playerPitch = 0;
        g_view = VIEW_PLAYER; g_thirdPerson = false; simulate(0.2f); saveShot(p + "first_person.bmp");
        pressKey('P'); simulate(0.2f); saveShot(p + "third_person.bmp");
        check(g_thirdPerson, s.name + ": P toggles third person");
        pressKey('T'); simulate(0.1f); saveShot(p + "view_top.bmp"); check(g_view == VIEW_TOP, s.name + ": T = top view");
        pressKey('F'); simulate(0.1f); saveShot(p + "view_front.bmp"); check(g_view == VIEW_FRONT, s.name + ": F = front view");
        pressKey('G'); simulate(0.1f); saveShot(p + "view_side.bmp"); check(g_view == VIEW_SIDE, s.name + ": G = side view");
        // movement works in an overview view and is time based
        vec3 before = s.playerPos;
        g_keyDown['W'] = true; simulate(0.5f); g_keyDown['W'] = false;
        float moved = length(s.playerPos - before);
        check(moved > 1.3f && moved < 1.9f, s.name + ": W moves ~1.6 m in 0.5 s while in side view (moved " + std::to_string(moved) + ")");
        pressKey('P'); check(g_view == VIEW_PLAYER, s.name + ": P returns to normal navigation");
        g_thirdPerson = false;
        // boundaries
        s.playerPos = vec3(s.minX + 1, 0, 0); s.playerYaw = -PI / 2;
        g_keyDown['W'] = true; simulate(2.0f); g_keyDown['W'] = false;
        check(s.playerPos.x >= s.minX + PLAYER_RADIUS, s.name + ": west boundary stops the player");
        // E far from everything does nothing
        s.playerPos = s.startPos; s.playerYaw = s.startYaw + PI;
        pressKey('E'); check(g_istate == I_IDLE, s.name + ": E out of range does nothing");
        // every interactive object
        int n = 0;
        for (size_t i = 0; i < s.objects.size(); i++) {
            SceneObject& o = s.objects[i];
            if (!o.interactive()) continue;
            float th = radians(o.yaw);
            vec3 front(std::sin(th), 0, std::cos(th));
            vec3 c = worldCenter(o);
            // facing away: must not trigger
            s.playerPos = vec3(c.x, 0, c.z) + front * (o.inter.range * 0.6f);
            resolveCollisions(s, s.playerPos);
            s.playerYaw = -th + PI; s.playerPitch = 0;
            pressKey('E'); check(g_istate == I_IDLE, o.label + ": not triggered when looking away");
            s.playerYaw = -th;
            vec3 d = c - s.playerPos; d.y = 0;
            s.playerYaw = std::atan2(d.x, -d.z);
            bool ooa; int tgt = findInteractionTarget(ooa);
            pressKey('E');
            check(g_istate != I_IDLE && g_iobj == (int)i, o.label + ": triggered in range and facing it (target=" + std::to_string(tgt) + ")");
            simulate(T_FOCUS_IN + 1.2f);
            saveShot(p + "interact_" + std::to_string(++n) + ".bmp");
            simulate(T_ACTIVE + T_FOCUS_OUT + 0.3f);
            check(g_istate == I_IDLE && o.strength == 0 && o.spin == 0 && o.tint.x == 1, o.label + ": resets after the interaction");
        }
        // horror
        s.playerPos = s.startPos; s.playerYaw = s.startYaw; s.playerPitch = 0.1f;
        pressKey('H'); simulate(2.0f); saveShot(p + "horror.bmp");
        g_thirdPerson = true; simulate(0.3f); saveShot(p + "horror_third.bmp"); g_thirdPerson = false;
        pressKey('H'); simulate(1.8f);
        check(g_horrorF == 0, s.name + ": horror toggles off");
    }
    fprintf(rep, "\n%d passed, %d failed\n", pass, fail);
    fclose(rep);
}

static void fatal(const std::string& msg) { MessageBoxA(nullptr, msg.c_str(), "Derelict Station", MB_ICONERROR); ExitProcess(1); }

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR cmdLine, int) {
    SetProcessDPIAware();
    std::string root;
    if (!findDataRoot(root)) fatal("Could not find the 'assets' and 'shaders' folders.\nRun the game from the project folder.");
    g_assetDir = root + "assets\\";
    g_shaderDir = root + "shaders\\";

    WNDCLASSA wc = {};
    wc.style = CS_OWNDC | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.lpszClassName = "DerelictStation";
    RegisterClassA(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    RECT r = {0, 0, std::min(1600, sw - 80), std::min(900, sh - 120)};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    HWND hwnd = CreateWindowA("DerelictStation", "Derelict Station  -  DMET 502 Project 2", WS_OVERLAPPEDWINDOW,
                              (sw - ww) / 2, (sh - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
    HDC dc; HGLRC rc; char err[512];
    if (!createGLContext(hwnd, dc, rc, err, sizeof err)) fatal(err);
    RECT cr; GetClientRect(hwnd, &cr); g_width = cr.right; g_height = cr.bottom;

    std::string e;
    if (!g_shader.load(g_shaderDir + "scene.vert", g_shaderDir + "scene.frag", e)) fatal("Shader error:\n" + e);
    if (!g_hud.init(g_shaderDir, e)) fatal("HUD shader error:\n" + e);

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_MULTISAMPLE);

    g_playerModel = getModel("astronaut");
    buildScenes(g_scenes);
    for (auto& s : g_scenes) computeColliders(s);
    Audio::init(g_assetDir + "sounds\\");
    Audio::loop("ambient", 550);

    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    g_dc = dc;
    std::string args = cmdLine ? cmdLine : "";
    while (!args.empty() && (args.back() == ' ' || args.back() == '"')) args.pop_back();
    if (args.rfind("--autotest", 0) == 0) {
        std::string dir = args.size() > 11 ? args.substr(11) : "autotest";
        try { runAutotest(dir); }
        catch (const std::exception& ex) {
            FILE* f = fopen((dir + "\\exception.txt").c_str(), "w");
            if (f) { fprintf(f, "%s\n", ex.what()); fclose(f); }
        }
        g_running = false;
    }
    message(std::string("Entering: ") + S().name);

    LARGE_INTEGER freq, last, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    while (g_running) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        QueryPerformanceCounter(&now);
        float dt = (float)((now.QuadPart - last.QuadPart) / (double)freq.QuadPart);
        last = now;
        dt = clampf(dt, 0.0f, 0.1f);

        update(dt);
        memset(g_keyPressed, 0, sizeof g_keyPressed);
        g_clicked = false;

        float aspect = (float)g_width / (float)g_height;
        glViewport(0, 0, g_width, g_height);
        renderWorld(currentCam(aspect), aspect);
        drawHud();
        SwapBuffers(dc);
    }
    Audio::shutdown();
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(rc);
    DestroyWindow(hwnd);
    return 0;
}
