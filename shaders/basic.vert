
#version 330 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;

layout (location = 3) in uvec4 aJoints;
layout (location = 4) in vec4 aWeights;
layout (location = 5) in vec2 aEyeCoord;
layout (location = 6) in vec3 blinkDelta;
layout (location = 7) in vec3 mouthDelta;
layout (location = 8) in vec3 happyDelta;
layout (location = 9) in vec3 expressionDelta;
uniform vec4 faceWeights; // blink, mouth, joy, VRM 0.x overlap handling
out vec2 EyeCoord;

out vec3 Normal;
out vec2 TexCoord;
out vec3 WorldPos;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

uniform int useSkinning;
uniform int outlinePass, screenOutline, hasWidthMask;
uniform float outlineWidth;
uniform sampler2D widthMask;

// OpenGL 3.3 Uniform Buffer
layout(std140) uniform SkinMatrices
{
    mat4 jointMatrices[256];
};

void main()
{
    mat4 skinMatrix = mat4(1.0);

    if (useSkinning != 0)
    {
        float sumWeights = dot(
            aWeights,
            vec4(1.0)
        );

        if (sumWeights > 0.00001)
        {
            skinMatrix =
                aWeights.x *
                    jointMatrices[int(aJoints.x)] +
                aWeights.y *
                    jointMatrices[int(aJoints.y)] +
                aWeights.z *
                    jointMatrices[int(aJoints.z)] +
                aWeights.w *
                    jointMatrices[int(aJoints.w)];

            skinMatrix /= sumWeights;
        }
    }

    float joy = faceWeights.z;
    if (faceWeights.w > 0.0 && joy > 0.0) {
        if (dot(blinkDelta,blinkDelta) > 1e-12) joy *= 1.0-faceWeights.x;
        if (dot(mouthDelta,mouthDelta) > 1e-12) joy *= 1.0-faceWeights.y;
    }
    vec3 delta = blinkDelta * faceWeights.x + mouthDelta * faceWeights.y + happyDelta * joy;
    vec4 skinnedPosition = skinMatrix * vec4(aPos + delta + expressionDelta, 1.0);

    vec4 worldPosition =
        model * skinnedPosition;

    WorldPos = worldPosition.xyz;

    gl_Position =
        projection * view * worldPosition;

    mat3 normalMatrix =
        transpose(inverse(mat3(model)));

    Normal = normalize(
        normalMatrix *
        mat3(skinMatrix) *
        aNormal
    );

    TexCoord = aTexCoord;
    EyeCoord = aEyeCoord;
    if (outlinePass != 0)
    {
        float width = outlineWidth;
        if (hasWidthMask != 0)
            width *= textureLod(widthMask, TexCoord, 0.0).r;
        // Convert a fraction of viewport height to a world-space offset.
        if (screenOutline != 0)
            width *= 2.0 * max(gl_Position.w, 0.0) / projection[1][1];
        gl_Position = projection * view * vec4(WorldPos + Normal * width, 1.0);
    }
}
