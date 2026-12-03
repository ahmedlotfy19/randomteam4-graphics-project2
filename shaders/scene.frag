#version 330 core
// Blinn-Phong lighting with three light types: directional, point and spot.
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 fragColor;

// material
uniform sampler2D uTex;
uniform vec3 uKd;
uniform vec3 uKs;
uniform vec3 uKe;
uniform float uNs;
uniform vec3 uTint;        // per-object colour change (interaction)
uniform vec3 uEmitScale;   // per-material emission multiplier (lamps follow their light)

// lights
uniform vec3 uViewPos;
uniform vec3 uAmbient;
uniform vec3 uDirDir;      // direction the light travels
uniform vec3 uDirColor;
uniform vec3 uPointPos;
uniform vec3 uPointColor;
uniform vec3 uSpotPos;
uniform vec3 uSpotDir;
uniform vec3 uSpotColor;
uniform vec2 uSpotCos;     // cos(inner), cos(outer)

// atmosphere / horror
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uHorror;     // 0..1
uniform float uTime;
uniform vec2 uResolution;

vec3 shade(vec3 L, vec3 N, vec3 V, vec3 lightColor, vec3 albedo) {
    float diff = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float spec = diff > 0.0 ? pow(max(dot(N, H), 0.0), uNs) : 0.0;
    return lightColor * (diff * albedo + spec * uKs);
}

void main() {
    vec3 tex = pow(texture(uTex, vUV).rgb, vec3(2.2));        // sRGB -> linear
    vec3 albedo = tex * uKd * uTint;
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(uViewPos - vWorldPos);

    vec3 color = uAmbient * albedo;

    // 1) directional light (starlight)
    color += shade(normalize(-uDirDir), N, V, uDirColor, albedo);

    // 2) point light (emergency beacon) with distance attenuation
    vec3 Lp = uPointPos - vWorldPos;
    float dp = length(Lp);
    float attP = 1.0 / (1.0 + 0.22 * dp + 0.12 * dp * dp);
    color += shade(Lp / dp, N, V, uPointColor * attP, albedo);

    // 3) spotlight (flood lamp) with a soft cone edge
    vec3 Ls = uSpotPos - vWorldPos;
    float ds = length(Ls);
    vec3 Lsn = Ls / ds;
    float theta = dot(-Lsn, normalize(uSpotDir));
    float cone = clamp((theta - uSpotCos.y) / max(uSpotCos.x - uSpotCos.y, 1e-4), 0.0, 1.0);
    float attS = 1.0 / (1.0 + 0.07 * ds + 0.017 * ds * ds);
    color += shade(Lsn, N, V, uSpotColor * cone * attS, albedo);

    // self-illumination (screens, lamps, energy)
    color += uKe * tex * uTint * uEmitScale;

    // fog
    float dist = length(uViewPos - vWorldPos);
    float fog = 1.0 - exp(-pow(dist * uFogDensity, 2.0));
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));

    // horror grading: desaturate towards a sick red, heavier vignette, film grain
    vec2 sp = gl_FragCoord.xy / uResolution - 0.5;
    float vignette = clamp(1.0 - dot(sp, sp) * (0.55 + 1.9 * uHorror), 0.0, 1.0);
    color *= vignette;
    float gray = dot(color, vec3(0.3, 0.59, 0.11));
    color = mix(color, vec3(gray * 1.35, gray * 0.55, gray * 0.5), uHorror * 0.5);
    vec2 q = floor(gl_FragCoord.xy) + floor(uTime * 24.0) * vec2(37.0, 17.0);
    float grain = fract(52.9829189 * fract(dot(q, vec2(0.06711056, 0.00583715)))) - 0.5;   // interleaved gradient noise
    color += grain * 0.035 * uHorror;

    color = vec3(1.0) - exp(-color * 1.25);                    // exposure tone mapping
    fragColor = vec4(pow(max(color, 0.0), vec3(1.0 / 2.2)), 1.0);
}
