#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2 renderSize;
uniform float bloomIntensity;
uniform float bloomRadius;

void main()
{
    vec4 baseColor = texture(texture0, fragTexCoord);
    vec2 texel = 1.0 / renderSize;
    vec3 bloomSum = vec3(0.0);
    float totalWeight = 0.0;

    // 12-tap multi-radius circular sampling across 4 expanding rings
    const int SAMPLES = 12;
    const float radii[4] = float[4](2.5, 7.0, 15.0, 26.0);
    const float weights[4] = float[4](1.0, 0.75, 0.45, 0.25);
    const float PI = 3.14159265359;

    for (int r = 0; r < 4; ++r) {
        for (int i = 0; i < SAMPLES; ++i) {
            float angle = float(i) * (2.0 * PI / float(SAMPLES));
            vec2 offset = vec2(cos(angle), sin(angle)) * texel * radii[r] * bloomRadius;
            vec2 sampleCoord = fragTexCoord + offset;

            // Prevent texture repeat wrap from leaking bloom to the opposite side of the screen
            if (sampleCoord.x >= 0.0 && sampleCoord.x <= 1.0 && sampleCoord.y >= 0.0 && sampleCoord.y <= 1.0) {
                vec4 sampleCol = texture(texture0, sampleCoord);
                float emissive = sampleCol.a;
                bloomSum += sampleCol.rgb * emissive * weights[r];
            }
            totalWeight += weights[r];
        }
    }

    vec3 bloom = (totalWeight > 0.0) ? (bloomSum / totalWeight) * bloomIntensity : vec3(0.0);
    finalColor = vec4(baseColor.rgb + bloom, 1.0);
}
