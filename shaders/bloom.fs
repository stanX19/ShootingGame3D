#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2 texelSize;
uniform float bloomIntensity;
uniform float bloomRadius;

void main()
{
    vec2 d = texelSize * bloomRadius;
    vec4 sum = vec4(0.0);
    float totalW = 0.0;

    // Center tap
    vec4 c = texture(texture0, fragTexCoord);
    sum += vec4(c.rgb * c.a, 1.0) * 0.25;
    totalW += 0.25;

    // 4 cardinal taps (broad halo)
    vec4 s1 = texture(texture0, fragTexCoord + vec2( d.x, 0.0));
    vec4 s2 = texture(texture0, fragTexCoord + vec2(-d.x, 0.0));
    vec4 s3 = texture(texture0, fragTexCoord + vec2(0.0,  d.y));
    vec4 s4 = texture(texture0, fragTexCoord + vec2(0.0, -d.y));
    sum += (vec4(s1.rgb * s1.a, 1.0) + vec4(s2.rgb * s2.a, 1.0) + vec4(s3.rgb * s3.a, 1.0) + vec4(s4.rgb * s4.a, 1.0)) * 0.125;
    totalW += 0.50;

    // 4 diagonal taps (farther out for soft edge dispersion)
    vec2 d2 = d * 1.8;
    vec4 d1 = texture(texture0, fragTexCoord + vec2( d2.x,  d2.y));
    vec4 d2s = texture(texture0, fragTexCoord + vec2(-d2.x,  d2.y));
    vec4 d3 = texture(texture0, fragTexCoord + vec2( d2.x, -d2.y));
    vec4 d4 = texture(texture0, fragTexCoord + vec2(-d2.x, -d2.y));
    sum += (vec4(d1.rgb * d1.a, 1.0) + vec4(d2s.rgb * d2s.a, 1.0) + vec4(d3.rgb * d3.a, 1.0) + vec4(d4.rgb * d4.a, 1.0)) * 0.0625;
    totalW += 0.25;

    vec3 bloom = (sum.rgb / totalW) * bloomIntensity;
    finalColor = vec4(bloom, 1.0);
}
