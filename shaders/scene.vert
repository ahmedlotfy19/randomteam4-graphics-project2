#version 330 core
// Vertex shader for the 3D world: places every vertex of a model on the screen.

layout(location = 0) in vec3 aPos;      // vertex position in the model
layout(location = 1) in vec3 aNormal;   // surface direction at the vertex
layout(location = 2) in vec2 aUV;       // texture coordinate

uniform mat4 uModel;   // model -> world   (where the object is placed)
uniform mat4 uView;    // world -> camera  (where the camera is)
uniform mat4 uProj;    // camera -> screen (perspective)

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;

void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    vWorldPos = worldPos.xyz;

    // Normals need a special matrix so they stay correct when an object is stretched unevenly.
    vNormal = mat3(transpose(inverse(uModel))) * aNormal;

    vUV = aUV;
    gl_Position = uProj * uView * worldPos;
}
