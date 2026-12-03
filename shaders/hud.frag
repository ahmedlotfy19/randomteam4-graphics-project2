#version 330 core
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uFont;
out vec4 fragColor;
void main() {
    float a = vUV.x < -0.5 ? 1.0 : texture(uFont, vUV).r;   // u = -1 marks a solid rectangle
    fragColor = vec4(vColor.rgb, vColor.a * a);
}
