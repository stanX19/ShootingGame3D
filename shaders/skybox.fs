#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform sampler2D emissionMap;
uniform vec4 colDiffuse;
uniform vec3 emissiveColor;
uniform int hasAlbedoMap;
uniform int hasEmissionMap;

out vec4 finalColor;

void main() {
    vec3 base = (hasAlbedoMap == 1) ? texture(texture0, fragTexCoord).rgb : vec3(0.0);
    vec3 emissive = (hasEmissionMap == 1) ? texture(emissionMap, fragTexCoord).rgb * emissiveColor : vec3(0.0);
    vec3 rgb = (base * colDiffuse.rgb * fragColor.rgb) + emissive;
    if (hasAlbedoMap == 0 && hasEmissionMap == 0) {
        rgb = colDiffuse.rgb * fragColor.rgb;
    }
    finalColor = vec4(rgb * colDiffuse.a, 0.0);
}
