#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

out vec4 finalColor;

uniform sampler2D texture0;
uniform vec2 sourceSize;
uniform vec2 outputSize;
uniform float crtStrength;

const float PI = 3.14159265358979323846;

vec3 rgbToYiq(vec3 c) {
    return vec3(
        dot(c, vec3(0.299, 0.587, 0.114)),
        dot(c, vec3(0.596, -0.274, -0.322)),
        dot(c, vec3(0.211, -0.523, 0.312))
    );
}

vec3 yiqToRgb(vec3 c) {
    return vec3(
        c.x + 0.956 * c.y + 0.621 * c.z,
        c.x - 0.272 * c.y - 0.647 * c.z,
        c.x - 1.106 * c.y + 1.703 * c.z
    );
}

vec3 sampleClamped(vec2 uv, vec2 halfTexel) {
    return texture(texture0, clamp(uv, halfTexel, vec2(1.0) - halfTexel)).rgb;
}

void main() {
    vec2 centered = fragTexCoord * 2.0 - 1.0;
    float radius2 = dot(centered, centered);
    float curvature = 0.008 * crtStrength;
    vec2 uv = 0.5 + centered * (1.0 + curvature * radius2) * 0.5;
    vec2 safeTexel = 0.5 / max(sourceSize, vec2(1.0));

    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) {
        finalColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec2 safeSourceSize = max(sourceSize, vec2(1.0));
    vec2 halfTexel = 0.5 / safeSourceSize;
    vec2 texelX = vec2(1.0 / safeSourceSize.x, 0.0);

    vec3 centerRgb = sampleClamped(uv, halfTexel);
    vec3 leftRgb = sampleClamped(uv - texelX, halfTexel);
    vec3 rightRgb = sampleClamped(uv + texelX, halfTexel);
    vec3 centerSignal = rgbToYiq(centerRgb);
    vec3 leftSignal = rgbToYiq(leftRgb);
    vec3 rightSignal = rgbToYiq(rightRgb);

    // NTSC-style adaptive chroma bandwidth: soften colour transitions only;
    // luma and the original point-sampled pixel edges stay crisp.
    float lumaEdge = max(abs(centerSignal.x - leftSignal.x), abs(rightSignal.x - centerSignal.x));
    float chromaBleed = smoothstep(0.035, 0.28, lumaEdge) * 0.20 * crtStrength;
    vec2 softChroma = (leftSignal.yz + 2.0 * centerSignal.yz + rightSignal.yz) * 0.25;
    centerSignal.yz = mix(centerSignal.yz, softChroma, chromaBleed);
    vec3 color = yiqToRgb(centerSignal);

    // A restrained highlight halo, limited to bright signal so it does not
    // blur the scene or the pixel font globally.
    float highlight = smoothstep(0.72, 0.98, centerSignal.x);
    vec3 adjacentGlow = (leftRgb + rightRgb) * 0.5;
    color += adjacentGlow * (0.018 * highlight * crtStrength);

    // Soft beam profile per source scanline. The roll-off is broad rather
    // than a hard black stripe; it fades down naturally at 1:1 scale.
    float linePhase = fract(uv.y * safeSourceSize.y);
    float beamDistance = abs(linePhase - 0.5);
    float beam = exp(-pow(beamDistance / 0.42, 2.0));
    float verticalScale = max(outputSize.y / safeSourceSize.y, 1.0);
    float scanlineAmount = 0.12 * smoothstep(0.8, 1.5, verticalScale) * crtStrength;
    color *= 1.0 - scanlineAmount * (1.0 - beam);

    // Very fine RGB phosphor triads, tied to the 4:3 output viewport rather
    // than to the desktop bars. The low contrast avoids a coarse grille.
    float triad = mod(floor(fragTexCoord.x * max(outputSize.x, 1.0)), 3.0);
    vec3 mask = vec3(1.0 - 0.012 * crtStrength);
    if (triad < 1.0) mask.r = 1.0;
    else if (triad < 2.0) mask.g = 1.0;
    else mask.b = 1.0;
    color *= mask * (1.0 + 0.008 * crtStrength);

    // Gentle glass falloff and a very slight warm lift retain contrast.
    float vignette = 1.0 - 0.075 * smoothstep(0.25, 1.9, radius2) * crtStrength;
    color *= vignette;
    color = pow(max(color, vec3(0.0)), vec3(0.985));

    // Preserve the source alpha so a transparent UI layer composites over
    // the world layer beneath it. Opaque scenes are unaffected (a == 1).
    float a = texture(texture0, clamp(uv, safeTexel, vec2(1.0) - safeTexel)).a;
    finalColor = vec4(color, a) * fragColor;
}
