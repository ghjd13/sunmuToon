
#version 330 core

in vec3 Normal;
in vec3 WorldPos;
in vec2 TexCoord;
in vec2 EyeCoord;
uniform mat4 headFrame;
uniform vec4 neckAnchor;
uniform vec4 style;
uniform int role, hasStyleMask;
uniform sampler2D styleMask;
uniform float styleWeight, sparkle;

out vec4 FragColor;

// 기존 텍스처 및 머터리얼
uniform sampler2D baseTexture;
uniform int hasTexture;
uniform vec4 baseColorFactor;
uniform sampler2D normalMapTexture;
uniform int hasNormalMap;
uniform float normalScale;

// MToon 그림자 텍스처
uniform sampler2D shadeTexture;
uniform int hasShadeTexture;

// 새 MToon 파라미터
uniform int hasMToon;
uniform int legacyMToon, hasEmissionMap;
uniform sampler2D emissionMap;
uniform vec4 emissionColor;
uniform vec4 mtoonShadeColor;
uniform float mtoonShadingShift;
uniform float mtoonShadingToony;
uniform mat4 view;
uniform int outlinePass, hasMatcap, hasRimMask, previewMatcap;
uniform sampler2D matcapMap, rimMask;
uniform vec4 matcapColor, rimColor, outlineColor;
uniform float rimPower, rimLift, rimLighting, outlineLighting;

uniform int alphaMode;       // 0: OPAQUE, 1: MASK, 2: BLEND
uniform float alphaCutoff;   // MASK 기준값

// 월드 공간에서 표면을 향해 비추는 방향광
uniform vec4 lightDirection;
uniform vec4 lightTint;
uniform vec4 ambientLight;
uniform vec4 grade; // exposure multiplier, contrast, saturation, highlight range
uniform float shadowStrength, rimGain, matcapGain;


vec3 srgbToLinear(vec3 color)
{
    color = clamp(color, 0.0, 1.0);

    vec3 low = color / 12.92;

    vec3 high = pow(
        (color + 0.055) / 1.055,
        vec3(2.4)
    );

    return mix(
        low,
        high,
        step(vec3(0.04045), color)
    );
}

vec3 linearToSrgb(vec3 color)
{
    color = clamp(color, 0.0, 1.0);

    vec3 low = color * 12.92;

    vec3 high =
        1.055 * pow(color, vec3(1.0 / 2.4))
        - 0.055;

    return mix(
        low,
        high,
        step(vec3(0.0031308), color)
    );
}


vec3 gradeLinear(vec3 rgb)
{
    rgb *= grade.x;
    if (grade.y != 1.0)
        rgb = 0.18 * pow(max(rgb, vec3(0.0)) / 0.18, vec3(grade.y));
    if (grade.z != 1.0)
        rgb = mix(vec3(dot(rgb, vec3(0.2126, 0.7152, 0.0722))), rgb, grade.z);

    // Roll off the peak channel and scale RGB together to preserve hue.
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    float knee = 1.0 - grade.w;
    if (grade.w > 0.0 && peak > knee) {
        float mapped = 1.0 - grade.w * exp((knee - peak) / grade.w);
        rgb *= mapped / peak;
    }
    return rgb;
}

vec3 getShadedNormal()
{
    vec3 N = normalize(Normal);

    if (hasNormalMap == 0)
        return N;

    // 노멀맵은 선형 데이터:
    // sRGB 변환을 하지 않습니다.
    vec3 mapNormal =
        texture(normalMapTexture, TexCoord).rgb
        * 2.0 - 1.0;

    mapNormal.xy *= normalScale;

    // 화면에서 변화하는 월드 좌표와 UV
    vec3 dpdx = dFdx(WorldPos);
    vec3 dpdy = dFdy(WorldPos);

    vec2 duvdx = dFdx(TexCoord);
    vec2 duvdy = dFdy(TexCoord);

    float det =
        duvdx.x * duvdy.y -
        duvdx.y * duvdy.x;

    // UV가 퇴화된 영역은 원래 법선 사용
    if (abs(det) < 0.00000001)
        return N;

    // 접선 및 종법선 계산
    vec3 T =
        (dpdx * duvdy.y -
         dpdy * duvdx.y) / det;

    vec3 referenceB =
        (dpdy * duvdx.x -
         dpdx * duvdy.x) / det;

    // 법선과 직교하도록 보정
    T -= N * dot(N, T);

    if (dot(T, T) < 0.000000000001)
        return N;

    T = normalize(T);

    vec3 B = cross(N, T);

    // 반전된 UV에서도 방향 유지
    if (dot(B, referenceB) < 0.0)
        B = -B;

    // 접선 공간의 노멀을 월드 공간으로 변환
    mat3 TBN = mat3(T, B, N);

    return normalize(
        TBN * normalize(mapNormal)
    );
}


void main()
{
    // 1. 기본 텍스처
    vec4 texColor = vec4(1.0);

    if (hasTexture != 0)
    {
        texColor = texture(baseTexture, TexCoord);
    }

    vec4 baseColor = vec4(
        srgbToLinear(texColor.rgb) * baseColorFactor.rgb,
        texColor.a * baseColorFactor.a
    );

    // MASK: 지정된 기준보다 투명하면 픽셀 제거
    if (alphaMode == 1 && baseColor.a < alphaCutoff)
    {
        discard;
    }

    // BLEND: 완전히 투명한 픽셀만 제거
    if (alphaMode == 2 && baseColor.a <= 0.001)
    {
        discard;
    }

    // 2. 기본 방향광
    vec3 N = getShadedNormal();
    vec3 L = normalize(lightDirection.xyz);

    float NdotL = dot(N, L);
    vec3 forward = normalize(headFrame[2].xyz);
    vec3 headUp = normalize(headFrame[1].xyz);
    float faceWeight = role == 1 ? style.x * styleWeight : 0.0;
    if (faceWeight > 0.0) {
        vec3 soft = normalize(mix(N, forward, .42 * faceWeight));
        NdotL = dot(soft,L);
    }

    vec3 finalColor;

    if (hasMToon != 0)
    {
        // ===== VRM 1.0 MToon 기본 명암 =====

        // 명암 경계 위치 조정
        float shading =
            NdotL + mtoonShadingShift;

        // Toony 1.0 = 매우 날카로운 경계
        // Toony 0.0 = 넓고 부드러운 경계
        float toony = clamp(
            mtoonShadingToony,
            0.0,
            1.0
        );

        float lower = -1.0 + toony;
        float upper =  1.0 - toony;

        float lighting;

        if (legacyMToon != 0)
        {
            // Legacy shift sets the start of the transition rather than its center.
            float start = clamp(mtoonShadingShift, -1.0, 1.0);
            float span = (1.0 - start) * (1.0 - toony);
            lighting = clamp((NdotL - start) / max(span, 0.00001), 0.0, 1.0);
        }
        else if (upper - lower < 0.0001)
        {
            // 폭이 0에 가까운 경계
            lighting = step(0.0, shading);
        }
        else
        {
            // MToon의 linearstep 방식
            lighting = clamp(
                (shading - lower) /
                (upper - lower),
                0.0,
                1.0
            );
        }

        
        if (faceWeight > 0.0 && hasStyleMask != 0) {
            float side = dot(normalize(headFrame[0].xyz), L);
            float sdf = mix(texture(styleMask,vec2(1.0-TexCoord.x,TexCoord.y)).r,
                            texture(styleMask,TexCoord).r,smoothstep(-.04,.04,side));
            float angle = acos(clamp(dot(forward,L),-1.0,1.0))/3.141593;
            lighting = mix(lighting,smoothstep(angle-.035,angle+.035,sdf),faceWeight);
        }

        // 기본값은 흰색: 텍스처가 없으면 계수만 적용
        vec3 shadeTexColor = vec3(1.0);

        if (hasShadeTexture != 0)
        {
            // 현재 Texture.cpp는 GL_RGBA8을 사용하므로
            // 셰이더에서 sRGB -> Linear 변환
            shadeTexColor = srgbToLinear(
                texture(shadeTexture, TexCoord).rgb
            );
        }

        // 공식 MToon 그림자색 계산
        vec3 shadeColor =
            shadeTexColor * mtoonShadeColor.rgb;
        if (role == 1 || role == 2) {
            float amount = role == 1 ? faceWeight : style.y * styleWeight;
            shadeColor *= mix(vec3(1),vec3(.94,.72,.76),amount);
            lighting = mix(lighting,smoothstep(-.26,.40,NdotL + mtoonShadingShift),
                           hasStyleMask != 0 && role == 1 ? 0.0 : .35*amount);
        }
        if (role == 5) lighting = mix(lighting,1.0,.52*styleWeight);


        finalColor = mix(
            shadeColor,
            baseColor.rgb,
            lighting
        );
    }
    else
    {
        // ===== 기존 툰 셰이더 유지 =====

        float shadeThreshold = 0.05;
        float shadeSoftness = 0.04;

        float lighting = smoothstep(
            shadeThreshold - shadeSoftness,
            shadeThreshold + shadeSoftness,
            NdotL
        );

        vec3 shadeColor =
            baseColor.rgb *
            vec3(0.65, 0.70, 0.80);

        finalColor = mix(
            shadeColor,
            baseColor.rgb,
            lighting
        );
    }

    finalColor = mix(baseColor.rgb, finalColor, shadowStrength) * lightTint.rgb;
    finalColor += baseColor.rgb * ambientLight.rgb;
    if (role == 2 && neckAnchor.w > .0001) {
        vec3 middle = mix(neckAnchor.xyz,headFrame[3].xyz,.55);
        float neck = 1.0-smoothstep(.6,1.85,length(WorldPos-middle)/neckAnchor.w);
        finalColor *= 1.0-vec3(.20,.37,.32)*neck*style.y*styleWeight*max(0.0,L.y);
    }
    if (hasMToon != 0 && outlinePass != 0)
    {
        finalColor = outlineColor.rgb * mix(vec3(1.0), finalColor, outlineLighting);
    }
    else if (hasMToon != 0)
    {
        vec3 V = normalize(-(view * vec4(WorldPos, 1.0)).xyz);
        vec3 n = mat3(view) * N;
        float edge = clamp(1.0 - abs(dot(n, V)) + rimLift, 0.0, 1.0);
        vec3 rim = rimGain * rimColor.rgb * pow(edge, max(rimPower, 0.0001));
        vec3 capture = vec3(0.0);
        if (previewMatcap != 0 || hasMatcap != 0)
        {
            // Orient the capture toward the eye even off the camera axis.
            vec3 right = normalize(cross(vec3(0, 1, 0), V));
            vec3 up = cross(V, right);
            vec2 uv = 0.5 + 0.5 * vec2(dot(n, right), -dot(n, up));
            if (previewMatcap != 0)
            {
                // Soft studio highlights for models with a blank capture.
                vec2 key = (uv - vec2(0.34, 0.24)) * vec2(5.0, 10.0);
                vec2 fill = (uv - vec2(0.82, 0.48)) * vec2(14.0, 4.0);
                capture = matcapGain * (vec3(0.65, 0.56, 0.48) * exp(-dot(key, key))
                     + vec3(0.16, 0.26, 0.45) * exp(-dot(fill, fill)));
            }
            else
            {
                vec2 border = 0.5 / vec2(textureSize(matcapMap, 0));
                capture = matcapGain * matcapColor.rgb * srgbToLinear(
                    texture(matcapMap, clamp(uv, border, 1.0 - border)).rgb);
            }
        }
        if (legacyMToon != 0)
        {
            vec3 emission = emissionColor.rgb;
            if (hasEmissionMap != 0)
                emission *= srgbToLinear(texture(emissionMap, TexCoord).rgb);
            finalColor += capture + emission;
        }
        else
            rim += capture;
        if (hasRimMask != 0)
            rim *= srgbToLinear(texture(rimMask, TexCoord).rgb);
        finalColor += rim * mix(vec3(1.0), finalColor, rimLighting);
        if (role == 3 && style.z > 0.0) {
            vec3 H = normalize(L + transpose(mat3(view))*V + vec3(0,1e-5,0));
            float band = dot(N-H,headUp);
            float shine = exp(-95.0*band*band)*smoothstep(.36,.94,dot(H,N));
            float mask = hasStyleMask != 0 ? texture(styleMask,TexCoord).r : 1.0;
            finalColor += (.12 + .34*baseColor.rgb)*lightTint.rgb*shine*mask*style.z*styleWeight;
        }
        if (role == 4) {
            float top = smoothstep(.28,.94,EyeCoord.y);
            float edge = smoothstep(.30,.52,length(EyeCoord-.5));
            finalColor *= 1.0-style.w*styleWeight*(.53*top+.32*edge);
            vec2 p = EyeCoord - vec2(.35,.68);
            float glint = 1.0-smoothstep(.052,.095,length(p));
            finalColor += vec3(glint * sparkle * styleWeight);
        }
    }

    // BLEND만 원래 알파값 사용
    float outputAlpha =
        (alphaMode == 2) ? baseColor.a : 1.0;

    FragColor = vec4(
        linearToSrgb(gradeLinear(finalColor)),
        outputAlpha
    );
}
