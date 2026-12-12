// The two rooms of the derelict station. Every object is a separate OBJ model placed with its
// own model matrix (translation + rotation + scale). No model is used twice.
#include "world.h"

extern std::string g_assetDir;   // set in main.cpp

// Loads assets/models/<name>.obj. Each model is loaded only once; later calls reuse it.
Model* getModel(const std::string& name) {
    static std::map<std::string, Model*> models;
    if (models.count(name)) return models[name];

    Model* m = new Model();
    m->name = name;
    std::string err;
    if (!loadOBJ(g_assetDir + "models/" + name + ".obj", *m, err)) {
        MessageBoxA(nullptr, err.c_str(), "Model load error", MB_ICONERROR);
        ExitProcess(1);
    }
    models[name] = m;
    return m;
}

// Adds an object to the scene and returns it so its settings can be changed.
//   label  = name shown on screen       model = file name in assets/models
//   pos    = position in the room       yaw   = rotation around the vertical axis (degrees)
//   col    = how the player collides with it (box, circle or not at all)
static SceneObject& add(Scene& s, const char* label, const char* model, vec3 pos, float yaw, Collider col = COL_BOX) {
    SceneObject o;
    o.label = label;
    o.model = getModel(model);
    o.pos = pos;
    o.yaw = yaw;
    o.collider = col;
    s.objects.push_back(o);
    return s.objects.back();
}

// Fills in the names of the 4 colour presets of one light.
static void setNames(std::string names[4], const char* a, const char* b, const char* c, const char* d) {
    names[0] = a;
    names[1] = b;
    names[2] = c;
    names[3] = d;
}

// Fills in the 4 colour presets of one light.
static void setColors(vec3 colors[4], vec3 a, vec3 b, vec3 c, vec3 d) {
    colors[0] = a;
    colors[1] = b;
    colors[2] = c;
    colors[3] = d;
}

// Finds an object by its label and returns its position in the list (-1 if not found).
static int indexOf(Scene& s, const char* label) {
    for (size_t i = 0; i < s.objects.size(); i++) {
        if (s.objects[i].label == label) return (int)i;
    }
    return -1;
}

static const vec3 OFF(0, 0, 0);   // the last preset of every light switches it off

// ------------------------------------------------------------------ Room 1 : Research & Cryo Bay
static Scene buildCryoBay() {
    Scene s;
    s.name = "RESEARCH & CRYO BAY";
    s.shell = getModel("cryo_bay_room");
    s.minX = -10; s.maxX = 10; s.minZ = -8; s.maxZ = 8; s.height = 4.5f;
    s.startPos = vec3(0, 0, 5.5f); s.startYaw = 0;
    s.ambient = vec3(0.045f, 0.05f, 0.065f);
    s.fogColor = vec3(0.008f, 0.012f, 0.02f);
    s.fogDensity = 0.028f;
    s.sideFromEast = false;   // the hatch corridor is behind the east wall

    {   // INTERACTIVE 1 - scale pulse
        auto& o = add(s, "Cryo Pod", "cryo_pod", vec3(-6.5f, 0, -5.6f), 35);
        o.inter.type = ANIM_SCALE; o.inter.action = "Wake the specimen pod";
        o.inter.amount = 0.18f; o.inter.range = 3.4f; o.inter.angle = 40;
        o.inter.camYaw = 10; o.inter.camPitch = 8; o.inter.camZoom = 0.95f; o.inter.sound = "interact_pulse";
    }
    {   // INTERACTIVE 2 - colour change
        auto& o = add(s, "Lab Console", "lab_console", vec3(4.5f, 0, -6.6f), 0);
        o.inter.type = ANIM_COLOR; o.inter.action = "Run the containment diagnostic";
        o.inter.color = vec3(1.0f, 0.18f, 0.1f); o.inter.range = 2.8f; o.inter.angle = 35;
        o.inter.camYaw = -12; o.inter.camPitch = 22; o.inter.camZoom = 0.9f; o.inter.sound = "interact_alarm";
    }
    {   // INTERACTIVE 3 - rotation
        auto& o = add(s, "Centrifuge", "centrifuge", vec3(0.6f, 0.93f, -1.6f), 0, COL_NONE);
        o.inter.type = ANIM_ROTATE; o.inter.action = "Spin up the sample centrifuge";
        o.inter.axis = vec3(0, 1, 0); o.inter.amount = 900; o.inter.symmetry = 60;
        o.inter.range = 2.6f; o.inter.angle = 35;
        o.inter.camYaw = 0; o.inter.camPitch = 38; o.inter.camZoom = 1.25f; o.inter.sound = "interact_spin";
    }
    {   // INTERACTIVE 4 - translation
        auto& o = add(s, "Bay Hatch", "bay_hatch", vec3(9.82f, 0, 0), -90, COL_NONE);
        o.inter.type = ANIM_TRANSLATE; o.inter.action = "Open the bay hatch";
        o.inter.axis = vec3(1, 0, 0); o.inter.amount = 2.05f; o.inter.range = 3.4f; o.inter.angle = 40;
        o.inter.camYaw = -25; o.inter.camPitch = 6; o.inter.camZoom = 1.05f; o.inter.sound = "interact_slide";
    }
    add(s, "Research Table", "research_table", vec3(0, 0, -1.5f), 0);
    add(s, "Server Rack", "server_rack", vec3(-9.45f, 0, 2.0f), 90);
    {
        auto& o = add(s, "Lab Chair", "lab_chair", vec3(4.2f, 0, -5.1f), 195);
        o.idle = IDLE_SPIN; o.idleAmount = 40; o.idleSpeed = 1;
    }
    add(s, "Wall Terminal", "wall_terminal", vec3(-9.93f, 1.5f, -2.5f), 90, COL_NONE);
    {
        auto& o = add(s, "Supply Crates", "supply_crates", vec3(7.6f, 0, 6.2f), -15);
        o.idle = IDLE_RATTLE; o.idleAmount = 0.02f; o.idleSpeed = 1;
    }
    {
        auto& o = add(s, "Overhead Lamp", "overhead_lamp", vec3(0, 4.5f, -1.5f), 0, COL_NONE);
        o.idle = IDLE_SWING; o.idleAmount = 22; o.idleSpeed = 0.9f;
    }
    add(s, "Emergency Beacon", "emergency_beacon", vec3(-6.5f, 3.7f, -7.94f), 0, COL_NONE);
    {
        auto& o = add(s, "Hanging Cables", "hanging_cables", vec3(6.0f, 4.5f, 1.5f), 20, COL_NONE);
        o.idle = IDLE_SWING; o.idleAmount = 14; o.idleSpeed = 0.6f;
    }

    LightRig& L = s.lights;

    // directional light: starlight through the north window
    L.dirDirection = normalize(vec3(0.25f, -0.55f, 0.8f));
    setColors(L.dirPalette, vec3(0.32f, 0.4f, 0.62f), vec3(0.65f, 0.65f, 0.6f), vec3(0.12f, 0.1f, 0.25f), OFF);
    setNames(L.dirNames, "COLD STARLIGHT", "BRIGHT", "DIM VIOLET", "OFF");

    // point light: inside the emergency beacon
    L.pointObject = indexOf(s, "Emergency Beacon");
    L.pointLocal = vec3(0, -0.05f, 0.75f);
    setColors(L.pointPalette, vec3(3.2f, 0.35f, 0.2f), vec3(3.0f, 1.6f, 0.3f), vec3(0.4f, 2.0f, 3.2f), OFF);
    setNames(L.pointNames, "RED", "AMBER", "CYAN", "OFF");

    // spotlight: shines straight down from the overhead lamp
    L.spotObject = indexOf(s, "Overhead Lamp");
    L.spotLocal = vec3(0, -1.15f, 0);
    L.spotLocalDir = vec3(0, -1, 0);
    L.spotInner = 24;
    L.spotOuter = 36;
    setColors(L.spotPalette, vec3(4.2f, 4.0f, 3.6f), vec3(2.2f, 3.4f, 4.4f), vec3(4.4f, 2.6f, 1.2f), OFF);
    setNames(L.spotNames, "WHITE", "ICE BLUE", "WARM", "OFF");
    return s;
}

// ------------------------------------------------------------------ Room 2 : Engine & Reactor Core
static Scene buildReactorRoom() {
    Scene s;
    s.name = "ENGINE & REACTOR CORE";
    s.shell = getModel("reactor_room");
    s.minX = -11; s.maxX = 11; s.minZ = -11; s.maxZ = 11; s.height = 7;
    s.startPos = vec3(0, 0, 8.5f); s.startYaw = 0;
    s.ambient = vec3(0.05f, 0.045f, 0.045f);
    s.fogColor = vec3(0.015f, 0.01f, 0.01f);
    s.fogDensity = 0.026f;

    {
        auto& o = add(s, "Reactor Core", "reactor_core", vec3(0, 0, -2), 0, COL_CIRCLE);
        o.circleRadius = 3.45f;
    }
    add(s, "Safety Railing", "safety_railing", vec3(0, 0, -2), 0, COL_NONE);
    {   // INTERACTIVE 1 - scale pulse
        auto& o = add(s, "Energy Core", "energy_core", vec3(-6.5f, 0, -6.5f), 45);
        o.inter.type = ANIM_SCALE; o.inter.action = "Overcharge the energy core";
        o.inter.amount = 0.22f; o.inter.range = 3.2f; o.inter.angle = 40;
        o.inter.camYaw = 0; o.inter.camPitch = 12; o.inter.camZoom = 1.0f; o.inter.sound = "interact_pulse";
    }
    {   // INTERACTIVE 2 - rotation
        auto& o = add(s, "Turbine", "turbine_rotor", vec3(6.5f, 1.75f, -7.5f), -30, COL_NONE);
        o.inter.type = ANIM_ROTATE; o.inter.action = "Start the coolant turbine";
        o.inter.axis = vec3(0, 0, 1); o.inter.amount = 720; o.inter.symmetry = 60;
        o.inter.range = 4.2f; o.inter.angle = 35;
        o.inter.camYaw = 15; o.inter.camPitch = 5; o.inter.camZoom = 0.95f; o.inter.sound = "interact_spin";
    }
    add(s, "Turbine Housing", "turbine_housing", vec3(6.5f, 0, -7.5f), -30);
    {   // INTERACTIVE 3 - translation
        auto& o = add(s, "Blast Door", "blast_door", vec3(-10.85f, 0, 3.0f), 90, COL_NONE);
        o.inter.type = ANIM_TRANSLATE; o.inter.action = "Raise the blast door";
        o.inter.axis = vec3(0, 1, 0); o.inter.amount = 3.35f; o.inter.range = 3.8f; o.inter.angle = 40;
        o.inter.camYaw = 20; o.inter.camPitch = 12; o.inter.camZoom = 1.1f; o.inter.sound = "interact_slide";
    }
    {   // INTERACTIVE 4 - colour change
        auto& o = add(s, "Control Desk", "control_desk", vec3(5.0f, 0, 3.5f), 0);
        o.inter.type = ANIM_COLOR; o.inter.action = "Trigger the reactor alarm";
        o.inter.color = vec3(1.0f, 0.55f, 0.05f); o.inter.range = 2.9f; o.inter.angle = 35;
        o.inter.camYaw = 15; o.inter.camPitch = 22; o.inter.camZoom = 0.85f; o.inter.sound = "interact_alarm";
    }
    {
        auto& o = add(s, "Coolant Pipes", "coolant_pipes", vec3(10.35f, 0, -1.0f), -90);
        o.idle = IDLE_RATTLE; o.idleAmount = 0.015f; o.idleSpeed = 1;
    }
    add(s, "Power Cabinet", "power_cabinet", vec3(-5.0f, 0, 10.65f), 180);
    add(s, "Gas Tanks", "gas_tanks", vec3(-10.3f, 0, -3.0f), 90);
    add(s, "Alarm Siren", "alarm_siren", vec3(7.5f, 4.5f, -10.94f), 0, COL_NONE);
    add(s, "Floodlight", "floodlight", vec3(0, 7.0f, 7.5f), 180, COL_NONE);
    {
        auto& o = add(s, "Warning Sign", "warning_sign", vec3(-3.5f, 7.0f, 6.5f), 20, COL_NONE);
        o.idle = IDLE_SWING; o.idleAmount = 18; o.idleSpeed = 0.7f;
    }
    {
        auto& o = add(s, "Tool Cart", "tool_cart", vec3(8.4f, 0, 8.0f), -20);
        o.idle = IDLE_DRIFT; o.idleAmount = 0.6f; o.idleSpeed = 0.5f;
    }

    LightRig& L = s.lights;

    // directional light
    L.dirDirection = normalize(vec3(-0.35f, -0.85f, -0.3f));
    setColors(L.dirPalette, vec3(0.28f, 0.33f, 0.5f), vec3(0.6f, 0.58f, 0.52f), vec3(0.2f, 0.08f, 0.1f), OFF);
    setNames(L.dirNames, "COLD STARLIGHT", "BRIGHT", "BLOOD RED", "OFF");

    // point light: inside the alarm siren
    L.pointObject = indexOf(s, "Alarm Siren");
    L.pointLocal = vec3(0, 0, 0.9f);
    setColors(L.pointPalette, vec3(3.4f, 1.5f, 0.25f), vec3(3.4f, 0.3f, 0.2f), vec3(0.4f, 3.0f, 1.2f), OFF);
    setNames(L.pointNames, "AMBER", "RED", "GREEN", "OFF");

    // spotlight: the floodlight housing is tilted 23 degrees down, towards its local +Z
    float tilt = radians(23);
    L.spotObject = indexOf(s, "Floodlight");
    L.spotLocal = vec3(0, -0.7f - 0.18f * std::sin(tilt), 0.18f * std::cos(tilt));
    L.spotLocalDir = vec3(0, -std::sin(tilt), std::cos(tilt));
    L.spotInner = 11;
    L.spotOuter = 17;
    setColors(L.spotPalette, vec3(9.0f, 8.6f, 7.8f), vec3(5.0f, 7.5f, 10.0f), vec3(10.0f, 5.5f, 2.2f), OFF);
    setNames(L.spotNames, "WHITE", "ICE BLUE", "SODIUM", "OFF");
    return s;
}

void buildScenes(std::vector<Scene>& scenes) {
    scenes.push_back(buildCryoBay());
    scenes.push_back(buildReactorRoom());

    // the player starts at each room's start position
    for (Scene& s : scenes) {
        s.playerPos = s.startPos;
        s.playerYaw = s.startYaw;
        s.playerPitch = 0;
    }
}
