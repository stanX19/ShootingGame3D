#version 330

in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;
in mat4 instanceTransform;

uniform mat4 mvp;
uniform vec3 lightPosition;

out vec3 fragNormal;
out vec3 fragPosition;
out vec3 fragLocalPos;
out vec3 fragLightDir;
out vec2 fragTexCoord;
out vec4 fragColor;

void main() {
    vec4 worldPos = instanceTransform * vec4(vertexPosition, 1.0);
    fragPosition = worldPos.xyz;
    fragLocalPos = vertexPosition;
    
    mat3 modelMat3 = mat3(instanceTransform);
    mat3 normalMat = (abs(determinant(modelMat3)) > 1e-6) ? transpose(inverse(modelMat3)) : modelMat3;
    fragNormal = normalMat * vertexNormal;
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    
    gl_Position = mvp * instanceTransform * vec4(vertexPosition, 1.0);
    fragLightDir = lightPosition - worldPos.xyz;
}
