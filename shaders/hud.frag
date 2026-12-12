#version 330 core
// Fragment shader for the HUD (2D rectangles and text).
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uFont;
out vec4 fragColor;

void main() {
    // u = -1 means "solid rectangle"; otherwise read how much of the letter covers this pixel
    float coverage;
    if (vUV.x < -0.5) coverage = 1.0;
    else coverage = texture(uFont, vUV).r;

    fragColor = vec4(vColor.rgb, vColor.a * coverage);
}
