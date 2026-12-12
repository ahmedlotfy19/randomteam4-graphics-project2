#version 330 core
// Fragment shader for the 3D world: works out the colour of every pixel.
// Lighting model: Blinn-Phong, with three lights (directional, point and spot), plus fog
// and the horror-mode colour effects.

in vec3 vWorldPos;   // position of this pixel in the world
in vec3 vNormal;     // surface direction
in vec2 vUV;         // texture coordinate
out vec4 fragColor;

// ---- material
uniform sampler2D uTex;
uniform vec3 uKd;          // diffuse colour
uniform vec3 uKs;          // specular (shine) colour
uniform vec3 uKe;          // glow colour
uniform float uNs;         // shininess: higher = smaller, sharper highlight
uniform vec3 uTint;        // per-object colour change (used by interactions)
uniform vec3 uEmitScale;   // per-material glow multiplier (lamps glow in their light's colour)

// ---- lights
uniform vec3 uViewPos;     // camera position
uniform vec3 uAmbient;
uniform vec3 uDirDir;      // the direction the directional light travels in
uniform vec3 uDirColor;
uniform vec3 uPointPos;
uniform vec3 uPointColor;
uniform vec3 uSpotPos;
uniform vec3 uSpotDir;
uniform vec3 uSpotColor;
uniform vec2 uSpotCos;     // x = cos(inner cone angle), y = cos(outer cone angle)

// ---- fog and horror
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uHorror;     // 0 = normal, 1 = full horror
uniform float uTime;
uniform vec2 uResolution;

// Light from one light source (Blinn-Phong).
//   toLight   = direction from the surface to the light (length 1)
//   normal    = surface direction (length 1)
//   toCamera  = direction from the surface to the camera (length 1)
vec3 lightUp(vec3 toLight, vec3 normal, vec3 toCamera, vec3 lightColor, vec3 surfaceColor) {
    // diffuse: brightest when the surface faces the light
    float diffuse = max(dot(normal, toLight), 0.0);

    // specular: the shiny highlight. "halfway" is the direction halfway between the light and the camera.
    vec3 halfway = normalize(toLight + toCamera);
    float specular = 0.0;
    if (diffuse > 0.0) specular = pow(max(dot(normal, halfway), 0.0), uNs);

    return lightColor * (diffuse * surfaceColor + specular * uKs);
}

void main() {
    // textures are stored in sRGB; raising to the power 2.2 turns them into linear colours for lighting
    vec3 texColor = pow(texture(uTex, vUV).rgb, vec3(2.2));
    vec3 surfaceColor = texColor * uKd * uTint;

    vec3 normal = normalize(vNormal);
    if (!gl_FrontFacing) normal = -normal;   // looking at the back of a face
    vec3 toCamera = normalize(uViewPos - vWorldPos);

    vec3 color = uAmbient * surfaceColor;

    // 1) directional light (starlight): same direction everywhere
    color += lightUp(normalize(-uDirDir), normal, toCamera, uDirColor, surfaceColor);

    // 2) point light (beacon / siren): gets weaker with distance
    vec3 toPoint = uPointPos - vWorldPos;
    float pointDistance = length(toPoint);
    float pointFalloff = 1.0 / (1.0 + 0.22 * pointDistance + 0.12 * pointDistance * pointDistance);
    color += lightUp(toPoint / pointDistance, normal, toCamera, uPointColor * pointFalloff, surfaceColor);

    // 3) spotlight (lamp / floodlight): only lights a cone, with a soft edge
    vec3 toSpot = uSpotPos - vWorldPos;
    float spotDistance = length(toSpot);
    vec3 toSpotDir = toSpot / spotDistance;
    float cosAngle = dot(-toSpotDir, normalize(uSpotDir));   // how close to the centre of the cone
    // 1 inside the inner cone, 0 outside the outer cone, a smooth blend in between
    float insideCone = clamp((cosAngle - uSpotCos.y) / max(uSpotCos.x - uSpotCos.y, 1e-4), 0.0, 1.0);
    float spotFalloff = 1.0 / (1.0 + 0.07 * spotDistance + 0.017 * spotDistance * spotDistance);
    color += lightUp(toSpotDir, normal, toCamera, uSpotColor * insideCone * spotFalloff, surfaceColor);

    // glowing parts (screens, lamps, energy cores)
    color += uKe * texColor * uTint * uEmitScale;

    // fog: the further away, the more the colour fades into the fog colour
    float cameraDistance = length(uViewPos - vWorldPos);
    float fogAmount = 1.0 - exp(-pow(cameraDistance * uFogDensity, 2.0));
    color = mix(color, uFogColor, clamp(fogAmount, 0.0, 1.0));

    // ---- horror effects
    // vignette: darker towards the edges of the screen (stronger in horror mode)
    vec2 fromCenter = gl_FragCoord.xy / uResolution - 0.5;
    float vignette = clamp(1.0 - dot(fromCenter, fromCenter) * (0.55 + 1.9 * uHorror), 0.0, 1.0);
    color *= vignette;

    // drain the colour towards a sick red
    float gray = dot(color, vec3(0.3, 0.59, 0.11));
    color = mix(color, vec3(gray * 1.35, gray * 0.55, gray * 0.5), uHorror * 0.5);

    // film grain: a random-looking value per pixel that changes 24 times a second
    vec2 noiseInput = floor(gl_FragCoord.xy) + floor(uTime * 24.0) * vec2(37.0, 17.0);
    float grain = fract(52.9829189 * fract(dot(noiseInput, vec2(0.06711056, 0.00583715)))) - 0.5;
    color += grain * 0.035 * uHorror;

    // tone mapping: squeeze very bright values into the 0..1 range the screen can show
    color = vec3(1.0) - exp(-color * 1.25);

    // back from linear to sRGB for the screen
    fragColor = vec4(pow(max(color, 0.0), vec3(1.0 / 2.2)), 1.0);
}
