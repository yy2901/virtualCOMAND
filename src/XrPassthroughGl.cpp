/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 * All rights reserved.
 *
 * Licensed under the Oculus SDK License Agreement (the "License");
 * you may not use the Oculus SDK except in compliance with the License,
 * which is provided at the time of installation or download, or which
 * otherwise accompanies this software in either electronic or hard copy form.
 *
 * You may obtain a copy of the License at
 * https://developer.oculus.com/licenses/oculussdk/
 *
 * Unless required by applicable law or agreed to in writing, the Oculus SDK
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
/************************************************************************************

Filename	:	XrPassthroughGl.cpp
Content		:	This sample is derived from MagicCarpetXr.
                When used in room scale mode, it draws a "carpet" under the
                user to indicate where it is safe to walk around.
Created		:	November, 2018
Authors		:	Cass Everitt

Copyright	:	Copyright (c) Facebook Technologies, LLC and its affiliates. All rights reserved.

*************************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>

#if defined(ANDROID)
#include <unistd.h>
#include <pthread.h>
#include <sys/prctl.h> // for prctl( PR_SET_NAME )
#include <android/log.h>
#include <android/native_window_jni.h> // for native window JNI
#include <android/input.h>
#endif // defined(ANDROID)

#include <atomic>
#include <thread>

#if defined(ANDROID)
#include <sys/system_properties.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#endif // defined(ANDROID)

#include "XrPassthroughGl.h"
#include "font8x8_basic.h"

using namespace OVR;

// EXT_texture_border_clamp
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER 0x812D
#endif

#ifndef GL_TEXTURE_BORDER_COLOR
#define GL_TEXTURE_BORDER_COLOR 0x1004
#endif

#ifndef GL_FRAMEBUFFER_SRGB_EXT
#define GL_FRAMEBUFFER_SRGB_EXT 0x8DB9
#endif

#if !defined(GL_EXT_multisampled_render_to_texture)
typedef void(GL_APIENTRY* PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC)(
    GLenum target,
    GLsizei samples,
    GLenum internalformat,
    GLsizei width,
    GLsizei height);
typedef void(GL_APIENTRY* PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC)(
    GLenum target,
    GLenum attachment,
    GLenum textarget,
    GLuint texture,
    GLint level,
    GLsizei samples);
#endif

#if !defined(GL_OVR_multiview)
typedef void(GL_APIENTRY* PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)(
    GLenum target,
    GLenum attachment,
    GLuint texture,
    GLint level,
    GLint baseViewIndex,
    GLsizei numViews);
#endif

#if !defined(GL_OVR_multiview_multisampled_render_to_texture)
typedef void(GL_APIENTRY* PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC)(
    GLenum target,
    GLenum attachment,
    GLuint texture,
    GLint level,
    GLsizei samples,
    GLint baseViewIndex,
    GLsizei numViews);
#endif

#define DEBUG 1
#define OVR_LOG_TAG "XrPassthroughGl"

#if defined(ANDROID)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, OVR_LOG_TAG, __VA_ARGS__)
#if DEBUG
#define ALOGV(...) __android_log_print(ANDROID_LOG_VERBOSE, OVR_LOG_TAG, __VA_ARGS__)
#else
#define ALOGV(...)
#endif
#else
#define ALOGE(...)       \
    printf("ERROR: ");   \
    printf(__VA_ARGS__); \
    printf("\n")
#define ALOGV(...)       \
    printf("VERBOSE: "); \
    printf(__VA_ARGS__); \
    printf("\n")
#endif

/*
================================================================================

OpenGL-ES Utility Functions

================================================================================
*/

namespace {
struct OpenGLExtensions_t {
    bool multi_view; // GL_OVR_multiview, GL_OVR_multiview2
    bool EXT_texture_border_clamp; // GL_EXT_texture_border_clamp, GL_OES_texture_border_clamp
    bool EXT_sRGB_write_control;
};

OpenGLExtensions_t glExtensions;
} // namespace

static void EglInitExtensions() {
    glExtensions = {};
    const char* allExtensions = (const char*)glGetString(GL_EXTENSIONS);
    if (allExtensions != nullptr) {
        glExtensions.multi_view = strstr(allExtensions, "GL_OVR_multiview2") &&
            strstr(allExtensions, "GL_OVR_multiview_multisampled_render_to_texture");

        glExtensions.EXT_texture_border_clamp =
            strstr(allExtensions, "GL_EXT_texture_border_clamp") ||
            strstr(allExtensions, "GL_OES_texture_border_clamp");
        glExtensions.EXT_sRGB_write_control = strstr(allExtensions, "GL_EXT_sRGB_write_control");
    }
}

static const char* GlFrameBufferStatusString(GLenum status) {
    switch (status) {
        case GL_FRAMEBUFFER_UNDEFINED:
            return "GL_FRAMEBUFFER_UNDEFINED";
        case GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:
            return "GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT";
        case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
            return "GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT";
        case GL_FRAMEBUFFER_UNSUPPORTED:
            return "GL_FRAMEBUFFER_UNSUPPORTED";
        case GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE:
            return "GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE";
        default:
            return "unknown";
    }
}

#ifdef CHECK_GL_ERRORS

static const char* GlErrorString(GLenum error) {
    switch (error) {
        case GL_NO_ERROR:
            return "GL_NO_ERROR";
        case GL_INVALID_ENUM:
            return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE:
            return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION:
            return "GL_INVALID_OPERATION";
        case GL_INVALID_FRAMEBUFFER_OPERATION:
            return "GL_INVALID_FRAMEBUFFER_OPERATION";
        case GL_OUT_OF_MEMORY:
            return "GL_OUT_OF_MEMORY";
        default:
            return "unknown";
    }
}

static void GLCheckErrors(int line) {
    for (int i = 0; i < 10; i++) {
        const GLenum error = glGetError();
        if (error == GL_NO_ERROR) {
            break;
        }
        ALOGE("GL error on line %d: %s", line, GlErrorString(error));
    }
}

#define GL(func) \
    func;        \
    GLCheckErrors(__LINE__);

#else // CHECK_GL_ERRORS

#define GL(func) func;

#endif // CHECK_GL_ERRORS

/*
================================================================================

Geometry

================================================================================
*/

enum VertexAttributeLocation {
    VERTEX_ATTRIBUTE_LOCATION_POSITION,
    VERTEX_ATTRIBUTE_LOCATION_COLOR,
    VERTEX_ATTRIBUTE_LOCATION_UV,
    VERTEX_ATTRIBUTE_LOCATION_TRANSFORM,
    VERTEX_ATTRIBUTE_LOCATION_NORMAL
};

struct VertexAttribute {
    enum VertexAttributeLocation location;
    const char* name;
};

static VertexAttribute ProgramVertexAttributes[] = {
    {VERTEX_ATTRIBUTE_LOCATION_POSITION, "vertexPosition"},
    {VERTEX_ATTRIBUTE_LOCATION_COLOR, "vertexColor"},
    {VERTEX_ATTRIBUTE_LOCATION_UV, "vertexUv"},
    {VERTEX_ATTRIBUTE_LOCATION_TRANSFORM, "vertexTransform"},
    {VERTEX_ATTRIBUTE_LOCATION_NORMAL, "vertexNormal"}};

void Geometry::Clear() {
    VertexBuffer = 0;
    IndexBuffer = 0;
    VertexArrayObject = 0;
    VertexCount = 0;
    IndexCount = 0;
    for (int i = 0; i < MAX_VERTEX_ATTRIB_POINTERS; i++) {
        memset(&VertexAttribs[i], 0, sizeof(VertexAttribs[i]));
        VertexAttribs[i].Index = -1;
    }
}

void Geometry::CreateBox() {
    struct CubeVertices {
        float positions[8][4];
        unsigned char colors[8][4];
    };

    const CubeVertices cubeVertices = {
        // positions
        {{-1.0f, -1.0f, -1.0f, 1.0f},
         {1.0f, -1.0f, -1.0f, 1.0f},
         {-1.0f, 1.0f, -1.0f, 1.0f},
         {1.0f, 1.0f, -1.0f, 1.0f},

         {-1.0f, -1.0f, 1.0f, 1.0f},
         {1.0f, -1.0f, 1.0f, 1.0f},
         {-1.0f, 1.0f, 1.0f, 1.0f},
         {1.0f, 1.0f, 1.0f, 1.0f}},
        // colors
        {
            {255, 0, 0, 255},
            {250, 255, 0, 255},
            {250, 0, 255, 255},
            {255, 255, 0, 255},
            {255, 0, 0, 255},
            {250, 255, 0, 255},
            {250, 0, 255, 255},
            {255, 255, 0, 255},
        },
    };

    //     6------7
    //    /|     /|
    //   2-+----3 |
    //   | |    | |
    //   | 4----+-5
    //   |/     |/
    //   0------1

    const unsigned short cubeIndices[36] = {0, 1, 3, 0, 3, 2,

                                            5, 4, 6, 5, 6, 7,

                                            4, 0, 2, 4, 2, 6,

                                            1, 5, 7, 1, 7, 3,

                                            4, 5, 1, 4, 1, 0,

                                            2, 3, 7, 2, 7, 6};

    VertexCount = 8;
    IndexCount = 36;

    VertexAttribs[0].Index = VERTEX_ATTRIBUTE_LOCATION_POSITION;
    VertexAttribs[0].Size = 4;
    VertexAttribs[0].Type = GL_FLOAT;
    VertexAttribs[0].Normalized = false;
    VertexAttribs[0].Stride = sizeof(cubeVertices.positions[0]);
    VertexAttribs[0].Pointer = (const GLvoid*)offsetof(CubeVertices, positions);

    VertexAttribs[1].Index = VERTEX_ATTRIBUTE_LOCATION_COLOR;
    VertexAttribs[1].Size = 4;
    VertexAttribs[1].Type = GL_UNSIGNED_BYTE;
    VertexAttribs[1].Normalized = true;
    VertexAttribs[1].Stride = sizeof(cubeVertices.colors[0]);
    VertexAttribs[1].Pointer = (const GLvoid*)offsetof(CubeVertices, colors);

    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVertices), &cubeVertices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));

    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cubeIndices), cubeIndices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::CreateCylinder() {
    struct Vertex {
        float position[3];
        float normal[3];
        unsigned char color[4];
    };
    constexpr int segments = 64;
    constexpr int bevelSteps = 10;
    constexpr float tau = 6.28318530718f;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    vertices.reserve(2 + segments * (bevelSteps + 1));
    indices.reserve(segments * (bevelSteps * 6 + 6));
    const unsigned char silver[4] = {175, 185, 195, 255};
    vertices.push_back({{0, 1, 0}, {0, 1, 0}, {silver[0], silver[1], silver[2], silver[3]}});
    vertices.push_back({{0, -1, 0}, {0, -1, 0}, {silver[0], silver[1], silver[2], silver[3]}});
    // A half-circle profile makes the whole outer edge a smooth rounded bevel.
    for (int step = 0; step <= bevelSteps; ++step) {
        const float theta = 3.14159265359f * step / bevelSteps;
        const float edgeRadius = 0.86f + 0.14f * std::sin(theta);
        const float y = std::cos(theta);
        for (int i = 0; i < segments; ++i) {
            const float angle = tau * i / segments;
            const float x = std::cos(angle), z = std::sin(angle);
            vertices.push_back({{edgeRadius * x, y, edgeRadius * z},
                {std::sin(theta) * x / 0.14f, std::cos(theta),
                 std::sin(theta) * z / 0.14f},
                {silver[0], silver[1], silver[2], silver[3]}});
        }
    }
    for (int i = 0; i < segments; ++i) {
        const uint16_t a = static_cast<uint16_t>(2 + i);
        const uint16_t b = static_cast<uint16_t>(2 + (i + 1) % segments);
        const uint16_t bottomA = static_cast<uint16_t>(2 + bevelSteps * segments + i);
        const uint16_t bottomB = static_cast<uint16_t>(2 + bevelSteps * segments + (i + 1) % segments);
        indices.insert(indices.end(), {0, a, b, 1, bottomB, bottomA});
        for (int step = 0; step < bevelSteps; ++step) {
            const uint16_t upperA = static_cast<uint16_t>(2 + step * segments + i);
            const uint16_t upperB = static_cast<uint16_t>(2 + step * segments + (i + 1) % segments);
            const uint16_t lowerA = static_cast<uint16_t>(upperA + segments);
            const uint16_t lowerB = static_cast<uint16_t>(upperB + segments);
            indices.insert(indices.end(), {upperA, lowerA, upperB,
                upperB, lowerA, lowerB});
        }
    }
    VertexCount = static_cast<int>(vertices.size());
    IndexCount = static_cast<int>(indices.size());
    VertexAttribs[0] = {VERTEX_ATTRIBUTE_LOCATION_POSITION, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (void*)offsetof(Vertex, position)};
    VertexAttribs[1] = {VERTEX_ATTRIBUTE_LOCATION_COLOR, 4, GL_UNSIGNED_BYTE, GL_TRUE,
        sizeof(Vertex), (void*)offsetof(Vertex, color)};
    VertexAttribs[2] = {VERTEX_ATTRIBUTE_LOCATION_NORMAL, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (void*)offsetof(Vertex, normal)};
    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW));
    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t), indices.data(), GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::CreateHandleKnob() {
    struct Vertex {
        float position[3];
        float normal[3];
        unsigned char color[4];
    };
    struct ProfilePoint {
        float r, y, nr, ny;
    };
    // Unit lathe profile (radius 1, height 1): flat base, rounded foot bevel,
    // straight grip, and a shallow dome cap. Normals are in unit space; the
    // shader's inverse-transpose keeps them right under non-uniform scaling.
    constexpr float halfPi = 1.57079632679f;
    constexpr float footRadius = 0.18f, footHeight = 0.10f, capStart = 0.74f;
    std::vector<ProfilePoint> profile;
    profile.push_back({0.0f, 0.0f, 0.0f, -1.0f});
    for (int i = 0; i <= 6; ++i) {
        const float t = -halfPi + halfPi * i / 6;
        profile.push_back({1.0f - footRadius + footRadius * std::cos(t),
            footHeight + footHeight * std::sin(t),
            std::cos(t) / footRadius, std::sin(t) / footHeight});
    }
    profile.push_back({1.0f, capStart, 1.0f, 0.0f});
    for (int i = 0; i <= 12; ++i) {
        const float t = halfPi * i / 12;
        profile.push_back({std::cos(t), capStart + (1.0f - capStart) * std::sin(t),
            std::cos(t), std::sin(t) / (1.0f - capStart)});
    }
    constexpr int segments = 48;
    constexpr float tau = 6.28318530718f;
    const unsigned char white[4] = {242, 243, 245, 255};
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    vertices.reserve(profile.size() * segments);
    for (const ProfilePoint& p : profile) {
        const float length = std::hypot(p.nr, p.ny);
        for (int i = 0; i < segments; ++i) {
            const float angle = tau * i / segments;
            const float x = std::cos(angle), z = std::sin(angle);
            vertices.push_back({{p.r * x, p.y, p.r * z},
                {p.nr / length * x, p.ny / length, p.nr / length * z},
                {white[0], white[1], white[2], white[3]}});
        }
    }
    for (size_t ring = 0; ring + 1 < profile.size(); ++ring) {
        for (int i = 0; i < segments; ++i) {
            const uint16_t a = static_cast<uint16_t>(ring * segments + i);
            const uint16_t b = static_cast<uint16_t>(ring * segments + (i + 1) % segments);
            const uint16_t c = static_cast<uint16_t>(a + segments);
            const uint16_t d = static_cast<uint16_t>(b + segments);
            indices.insert(indices.end(), {a, c, b, b, c, d});
        }
    }
    VertexCount = static_cast<int>(vertices.size());
    IndexCount = static_cast<int>(indices.size());
    VertexAttribs[0] = {VERTEX_ATTRIBUTE_LOCATION_POSITION, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (void*)offsetof(Vertex, position)};
    VertexAttribs[1] = {VERTEX_ATTRIBUTE_LOCATION_COLOR, 4, GL_UNSIGNED_BYTE, GL_TRUE,
        sizeof(Vertex), (void*)offsetof(Vertex, color)};
    VertexAttribs[2] = {VERTEX_ATTRIBUTE_LOCATION_NORMAL, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex), (void*)offsetof(Vertex, normal)};
    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW));
    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t), indices.data(), GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::CreateWheelQuad() {
    struct Vertex { float position[3]; float uv[2]; };
    const Vertex vertices[4] = {
        {{-1, 0, 1}, {0, 0}}, {{1, 0, 1}, {1, 0}},
        {{-1, 0, -1}, {0, 1}}, {{1, 0, -1}, {1, 1}}};
    const uint16_t indices[6] = {0, 2, 1, 1, 2, 3};
    VertexCount = 4;
    IndexCount = 6;
    VertexAttribs[0] = {VERTEX_ATTRIBUTE_LOCATION_POSITION, 3, GL_FLOAT,
        GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position)};
    VertexAttribs[1] = {VERTEX_ATTRIBUTE_LOCATION_UV, 2, GL_FLOAT,
        GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv)};
    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW));
    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

struct HandVertex {
    float position[3];
    float normal[3];
    unsigned char color[4];
};

void Geometry::CreateHandMesh(const std::vector<uint16_t>& indices, size_t vertexCount) {
    VertexCount = static_cast<int>(vertexCount);
    IndexCount = static_cast<int>(indices.size());
    VertexAttribs[0] = {VERTEX_ATTRIBUTE_LOCATION_POSITION, 3, GL_FLOAT, GL_FALSE,
        sizeof(HandVertex), (void*)offsetof(HandVertex, position)};
    VertexAttribs[1] = {VERTEX_ATTRIBUTE_LOCATION_COLOR, 4, GL_UNSIGNED_BYTE, GL_TRUE,
        sizeof(HandVertex), (void*)offsetof(HandVertex, color)};
    VertexAttribs[2] = {VERTEX_ATTRIBUTE_LOCATION_NORMAL, 3, GL_FLOAT, GL_FALSE,
        sizeof(HandVertex), (void*)offsetof(HandVertex, normal)};
    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(HandVertex), nullptr, GL_DYNAMIC_DRAW));
    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint16_t),
        indices.data(), GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::UpdateHandMesh(const std::vector<OVR::Vector3f>& positions,
                              const std::vector<OVR::Vector3f>& normals) {
    if (positions.size() != static_cast<size_t>(VertexCount) ||
        normals.size() != positions.size()) return;
    std::vector<HandVertex> vertices(positions.size());
    for (size_t i = 0; i < positions.size(); ++i) {
        vertices[i] = {{positions[i].x, positions[i].y, positions[i].z},
            {normals[i].x, normals[i].y, normals[i].z}, {255, 255, 255, 255}};
    }
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferSubData(GL_ARRAY_BUFFER, 0, vertices.size() * sizeof(HandVertex), vertices.data()));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
}

void Geometry::CreateAxes() {
    struct AxesVertices {
        float positions[6][3];
        unsigned char colors[6][4];
    };

    static const AxesVertices axesVertices = {
        // positions
        {{0, 0, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 0, 1}},
        // colors
        {{255, 0, 0, 255},
         {255, 0, 0, 255},
         {0, 255, 0, 255},
         {0, 255, 0, 255},
         {0, 0, 255, 255},
         {0, 0, 255, 255}},
    };

    static const unsigned short axesIndices[6] = {
        0,
        1, // x axis - red
        2,
        3, // y axis - green
        4,
        5 // z axis - blue
    };

    VertexCount = 6;
    IndexCount = 6;

    VertexAttribs[0].Index = VERTEX_ATTRIBUTE_LOCATION_POSITION;
    VertexAttribs[0].Size = 3;
    VertexAttribs[0].Type = GL_FLOAT;
    VertexAttribs[0].Normalized = false;
    VertexAttribs[0].Stride = sizeof(axesVertices.positions[0]);
    VertexAttribs[0].Pointer = (const GLvoid*)offsetof(AxesVertices, positions);

    VertexAttribs[1].Index = VERTEX_ATTRIBUTE_LOCATION_COLOR;
    VertexAttribs[1].Size = 4;
    VertexAttribs[1].Type = GL_UNSIGNED_BYTE;
    VertexAttribs[1].Normalized = true;
    VertexAttribs[1].Stride = sizeof(axesVertices.colors[0]);
    VertexAttribs[1].Pointer = (const GLvoid*)offsetof(AxesVertices, colors);

    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, sizeof(axesVertices), &axesVertices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));

    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(axesIndices), axesIndices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::CreateStage() {
    static const float stageVertices[12] = {
        -1.0f, -1.0f, 0.0f, 1.0f, -1.0f, 0.0f, -1.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f};

    static const unsigned short stageIndices[6] = {0, 1, 2, 2, 1, 3};

    VertexCount = 4;
    IndexCount = 6;

    VertexAttribs[0].Index = VERTEX_ATTRIBUTE_LOCATION_POSITION;
    VertexAttribs[0].Size = 3;
    VertexAttribs[0].Type = GL_FLOAT;
    VertexAttribs[0].Normalized = false;
    VertexAttribs[0].Stride = 3 * sizeof(float);
    VertexAttribs[0].Pointer = (const GLvoid*)0;

    GL(glGenBuffers(1, &VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, sizeof(stageVertices), stageVertices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));

    GL(glGenBuffers(1, &IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(stageIndices), stageIndices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
}

void Geometry::Destroy() {
    GL(glDeleteBuffers(1, &IndexBuffer));
    GL(glDeleteBuffers(1, &VertexBuffer));

    Clear();
}

void Geometry::CreateVAO() {
    GL(glGenVertexArrays(1, &VertexArrayObject));
    GL(glBindVertexArray(VertexArrayObject));

    GL(glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer));

    for (int i = 0; i < MAX_VERTEX_ATTRIB_POINTERS; i++) {
        if (VertexAttribs[i].Index != -1) {
            GL(glEnableVertexAttribArray(VertexAttribs[i].Index));
            GL(glVertexAttribPointer(
                VertexAttribs[i].Index,
                VertexAttribs[i].Size,
                VertexAttribs[i].Type,
                VertexAttribs[i].Normalized,
                VertexAttribs[i].Stride,
                VertexAttribs[i].Pointer));
        }
    }

    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer));

    GL(glBindVertexArray(0));
}

void Geometry::DestroyVAO() {
    GL(glDeleteVertexArrays(1, &VertexArrayObject));
}

/*
================================================================================

Program

================================================================================
*/

struct Uniform {
    enum Index {
        MODEL_MATRIX,
        VIEW_ID,
        SCENE_MATRICES,
    };
    enum Type {
        VECTOR4,
        MATRIX4X4,
        INTEGER,
        BUFFER,
    };

    Index index;
    Type type;
    const char* name;
};

static Uniform ProgramUniforms[] = {
    {Uniform::Index::MODEL_MATRIX, Uniform::Type::MATRIX4X4, "ModelMatrix"},
    {Uniform::Index::VIEW_ID, Uniform::Type::INTEGER, "ViewID"},
    {Uniform::Index::SCENE_MATRICES, Uniform::Type::BUFFER, "SceneMatrices"},
};

void Program::Clear() {
    Program = 0;
    VertexShader = 0;
    FragmentShader = 0;
    memset(UniformLocation, 0, sizeof(UniformLocation));
    memset(UniformBinding, 0, sizeof(UniformBinding));
    memset(Textures, 0, sizeof(Textures));
}

static const char* programVersion = "#version 300 es\n";

bool Program::Create(const char* vertexSource, const char* fragmentSource) {
    GLint r;

    GL(VertexShader = glCreateShader(GL_VERTEX_SHADER));

    const char* vertexSources[3] = {programVersion, "", vertexSource};
    GL(glShaderSource(VertexShader, 3, vertexSources, 0));
    GL(glCompileShader(VertexShader));
    GL(glGetShaderiv(VertexShader, GL_COMPILE_STATUS, &r));
    if (r == GL_FALSE) {
        GLchar msg[4096];
        GL(glGetShaderInfoLog(VertexShader, sizeof(msg), 0, msg));
        ALOGE("%s\n%s\n", vertexSource, msg);
        return false;
    }

    const char* fragmentSources[2] = {programVersion, fragmentSource};
    GL(FragmentShader = glCreateShader(GL_FRAGMENT_SHADER));
    GL(glShaderSource(FragmentShader, 2, fragmentSources, 0));
    GL(glCompileShader(FragmentShader));
    GL(glGetShaderiv(FragmentShader, GL_COMPILE_STATUS, &r));
    if (r == GL_FALSE) {
        GLchar msg[4096];
        GL(glGetShaderInfoLog(FragmentShader, sizeof(msg), 0, msg));
        ALOGE("%s\n%s\n", fragmentSource, msg);
        return false;
    }

    GL(Program = glCreateProgram());
    GL(glAttachShader(Program, VertexShader));
    GL(glAttachShader(Program, FragmentShader));

    // Bind the vertex attribute locations.
    for (size_t i = 0; i < sizeof(ProgramVertexAttributes) / sizeof(ProgramVertexAttributes[0]);
         i++) {
        GL(glBindAttribLocation(
            Program, ProgramVertexAttributes[i].location, ProgramVertexAttributes[i].name));
    }

    GL(glLinkProgram(Program));
    GL(glGetProgramiv(Program, GL_LINK_STATUS, &r));
    if (r == GL_FALSE) {
        GLchar msg[4096];
        GL(glGetProgramInfoLog(Program, sizeof(msg), 0, msg));
        ALOGE("Linking program failed: %s\n", msg);
        return false;
    }

    int numBufferBindings = 0;

    memset(UniformLocation, -1, sizeof(UniformLocation));
    for (size_t i = 0; i < sizeof(ProgramUniforms) / sizeof(ProgramUniforms[0]); i++) {
        const int uniformIndex = ProgramUniforms[i].index;
        if (ProgramUniforms[i].type == Uniform::Type::BUFFER) {
            GL(UniformLocation[uniformIndex] =
                   glGetUniformBlockIndex(Program, ProgramUniforms[i].name));
            UniformBinding[uniformIndex] = numBufferBindings++;
            GL(glUniformBlockBinding(
                Program, UniformLocation[uniformIndex], UniformBinding[uniformIndex]));
        } else {
            GL(UniformLocation[uniformIndex] =
                   glGetUniformLocation(Program, ProgramUniforms[i].name));
            UniformBinding[uniformIndex] = UniformLocation[uniformIndex];
        }
    }

    GL(glUseProgram(Program));

    // Get the texture locations.
    for (int i = 0; i < MAX_PROGRAM_TEXTURES; i++) {
        char name[32];
        sprintf(name, "Texture%i", i);
        Textures[i] = glGetUniformLocation(Program, name);
        if (Textures[i] != -1) {
            GL(glUniform1i(Textures[i], i));
        }
    }

    GL(glUseProgram(0));

    return true;
}

void Program::Destroy() {
    if (Program != 0) {
        GL(glDeleteProgram(Program));
        Program = 0;
    }
    if (VertexShader != 0) {
        GL(glDeleteShader(VertexShader));
        VertexShader = 0;
    }
    if (FragmentShader != 0) {
        GL(glDeleteShader(FragmentShader));
        FragmentShader = 0;
    }
}

static const char VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices\n"
    "{\n"
    "   uniform mat4 ViewMatrix[NUM_VIEWS];\n"
    "   uniform mat4 ProjectionMatrix[NUM_VIEWS];\n"
    "} sm;\n"
    "out vec4 fragmentColor;\n"
    "void main()\n"
    "{\n"
    "   gl_Position = sm.ProjectionMatrix[VIEW_ID] * ( sm.ViewMatrix[VIEW_ID] * ( ModelMatrix * ( vec4( vertexPosition, 1.0 ) ) ) );\n"
    "   fragmentColor = vertexColor;\n"
    "}\n";

static const char FRAGMENT_SHADER[] =
    "in lowp vec4 fragmentColor;\n"
    "out lowp vec4 outColor;\n"
    "void main()\n"
    "{\n"
    "   outColor = fragmentColor;\n"
    "}\n";

static const char HAND_SHADED_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec3 vertexNormal;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices { mat4 ViewMatrix[NUM_VIEWS]; mat4 ProjectionMatrix[NUM_VIEWS]; } sm;\n"
    "out vec3 viewPosition;\n"
    "out vec3 viewNormal;\n"
    "void main() {\n"
    "  vec4 eye = sm.ViewMatrix[VIEW_ID] * ModelMatrix * vec4(vertexPosition, 1.0);\n"
    "  viewPosition = eye.xyz;\n"
    "  viewNormal = mat3(sm.ViewMatrix[VIEW_ID] * ModelMatrix) * vertexNormal;\n"
    "  gl_Position = sm.ProjectionMatrix[VIEW_ID] * eye;\n"
    "}\n";

static const char HAND_SHADED_FRAGMENT_SHADER[] =
    "precision highp float;\n"
    "in vec3 viewPosition;\n"
    "in vec3 viewNormal;\n"
    "out vec4 outColor;\n"
    "void main() {\n"
    "  vec3 n = normalize(viewNormal);\n"
    "  vec3 v = normalize(-viewPosition);\n"
    "  if (dot(n, v) < 0.0) n = -n;\n"
    "  float diffuse = max(dot(n, normalize(vec3(0.3, 0.7, 0.65))), 0.0);\n"
    "  float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);\n"
    "  vec3 base = vec3(0.92);\n"
    "  vec3 color = base * (0.45 + 0.55 * diffuse) + vec3(0.25) * rim;\n"
    "  outColor = vec4(color, 1.0);\n"
    "}\n";

static const char HANDLE_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec3 vertexNormal;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices { mat4 ViewMatrix[NUM_VIEWS]; mat4 ProjectionMatrix[NUM_VIEWS]; } sm;\n"
    "out vec3 eyePosition;\n"
    "out vec3 eyeNormal;\n"
    "out vec3 localPosition;\n"
    "void main() {\n"
    "  mat4 viewModel = sm.ViewMatrix[VIEW_ID] * ModelMatrix;\n"
    "  vec4 eye = viewModel * vec4(vertexPosition, 1.0);\n"
    "  eyePosition = eye.xyz;\n"
    "  eyeNormal = transpose(inverse(mat3(viewModel))) * vertexNormal;\n"
    "  localPosition = vertexPosition;\n"
    "  gl_Position = sm.ProjectionMatrix[VIEW_ID] * eye;\n"
    "}\n";

// White satin knob matching DIAL 5: knurled grip, a fine groove under a
// concentric-brushed dome cap.
static const char HANDLE_FRAGMENT_SHADER[] =
    "precision highp float;\n"
    "in vec3 eyePosition;\n"
    "in vec3 eyeNormal;\n"
    "in vec3 localPosition;\n"
    "out vec4 outColor;\n"
    "float hash(float n) { return fract(sin(n * 12.9898) * 43758.5453); }\n"
    "void main() {\n"
    "  vec3 N = normalize(eyeNormal);\n"
    "  vec3 V = normalize(-eyePosition);\n"
    "  vec3 L = normalize(vec3(0.35, 0.85, 0.40));\n"
    "  float y = localPosition.y;\n"
    "  float r = length(localPosition.xz);\n"
    "  float angle = atan(localPosition.z, localPosition.x);\n"
    "  float cap = smoothstep(0.76, 0.80, y);\n"
    "  float grip = smoothstep(0.16, 0.20, y) * (1.0 - smoothstep(0.64, 0.68, y));\n"
    "  float ridge = abs(fract(angle * 3.8197) - 0.5) * 2.0;\n"
    "  float knurl = mix(1.0, 0.88 + 0.12 * smoothstep(0.25, 0.75, ridge), grip);\n"
    "  float groove = smoothstep(0.018, 0.0, abs(y - 0.71)) * 0.16;\n"
    "  float rings = 0.955 + 0.045 * hash(floor(r * 40.0));\n"
    "  float pattern = mix(knurl - groove, rings, cap);\n"
    "  vec3 base = vec3(0.95, 0.955, 0.96) * pattern;\n"
    "  float diffuse = 0.58 + 0.42 * max(dot(N, L), 0.0);\n"
    "  vec3 H = normalize(L + V);\n"
    "  float sheen = pow(max(dot(N, H), 0.0), mix(18.0, 60.0, cap)) * mix(0.18, 0.32, cap);\n"
    "  float rim = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0) * 0.10;\n"
    "  outColor = vec4(base * diffuse + vec3(sheen + rim), 0.98);\n"
    "}\n";

static const char DIAL_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec3 vertexNormal;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices { mat4 ViewMatrix[NUM_VIEWS]; mat4 ProjectionMatrix[NUM_VIEWS]; } sm;\n"
    "out vec3 eyePosition;\n"
    "out vec3 eyeNormal;\n"
    "out vec3 localPosition;\n"
    "out vec3 localNormal;\n"
    "void main() {\n"
    "  mat4 viewModel = sm.ViewMatrix[VIEW_ID] * ModelMatrix;\n"
    "  vec4 eye = viewModel * vec4(vertexPosition, 1.0);\n"
    "  eyePosition = eye.xyz;\n"
    "  eyeNormal = transpose(inverse(mat3(viewModel))) * vertexNormal;\n"
    "  localPosition = vertexPosition;\n"
    "  localNormal = vertexNormal;\n"
    "  gl_Position = sm.ProjectionMatrix[VIEW_ID] * eye;\n"
    "}\n";

// White satin dial: fine concentric brushing on the cap, knurled grip on the edge.
static const char DIAL_FRAGMENT_SHADER[] =
    "precision highp float;\n"
    "in vec3 eyePosition;\n"
    "in vec3 eyeNormal;\n"
    "in vec3 localPosition;\n"
    "in vec3 localNormal;\n"
    "out vec4 outColor;\n"
    "float hash(float n) { return fract(sin(n * 12.9898) * 43758.5453); }\n"
    "void main() {\n"
    "  vec3 N = normalize(eyeNormal);\n"
    "  vec3 V = normalize(-eyePosition);\n"
    "  vec3 L = normalize(vec3(0.35, 0.85, 0.40));\n"
    "  float r = length(localPosition.xz);\n"
    "  float angle = atan(localPosition.z, localPosition.x);\n"
    "  float cap = smoothstep(0.55, 0.9, abs(normalize(localNormal).y));\n"
    "  float rings = 0.955 + 0.045 * hash(floor(r * 260.0));\n"
    "  float groove = smoothstep(0.012, 0.0, abs(r - 0.62)) * 0.10;\n"
    "  float ridge = abs(fract(angle * 9.5493) - 0.5) * 2.0;\n"
    "  float knurl = 0.86 + 0.14 * smoothstep(0.25, 0.75, ridge);\n"
    "  float pattern = mix(knurl, rings - groove, cap);\n"
    "  vec3 base = vec3(0.95, 0.955, 0.96) * pattern;\n"
    "  float diffuse = 0.58 + 0.42 * max(dot(N, L), 0.0);\n"
    "  vec3 H = normalize(L + V);\n"
    "  float sheen = pow(max(dot(N, H), 0.0), mix(18.0, 60.0, cap)) * mix(0.18, 0.32, cap);\n"
    "  float rim = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0) * 0.10;\n"
    "  outColor = vec4(base * diffuse + vec3(sheen + rim), 0.98);\n"
    "}\n";

static const char DEBUG_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexUv;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices { mat4 ViewMatrix[NUM_VIEWS]; mat4 ProjectionMatrix[NUM_VIEWS]; } sm;\n"
    "out vec2 uv;\n"
    "void main() { uv = vertexUv; gl_Position = sm.ProjectionMatrix[VIEW_ID] * sm.ViewMatrix[VIEW_ID] * ModelMatrix * vec4(vertexPosition, 1.0); }\n";

static const char DEBUG_FRAGMENT_SHADER[] =
    "precision mediump float;\n"
    "in vec2 uv;\n"
    "uniform sampler2D Texture0;\n"
    "out vec4 outColor;\n"
    "void main() { outColor = texture(Texture0, uv); }\n";

#if defined(ANDROID)
static const char WEB_FRAGMENT_SHADER[] =
    "#extension GL_OES_EGL_image_external_essl3 : require\n"
    "precision mediump float;\n"
    "in vec2 uv;\n"
    "uniform samplerExternalOES Texture0;\n"
    "uniform mat4 WebTexMatrix;\n"
    "out vec4 outColor;\n"
    "void main() { vec2 st = (WebTexMatrix * vec4(uv.x, 1.0 - uv.y, 0.0, 1.0)).xy;"
    " outColor = texture(Texture0, st); }\n";
#endif

static const char STAGE_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices\n"
    "{\n"
    "	uniform mat4 ViewMatrix[NUM_VIEWS];\n"
    "	uniform mat4 ProjectionMatrix[NUM_VIEWS];\n"
    "} sm;\n"
    "void main()\n"
    "{\n"
    "	gl_Position = sm.ProjectionMatrix[VIEW_ID] * ( sm.ViewMatrix[VIEW_ID] * ( ModelMatrix * ( vec4( vertexPosition, 1.0 ) ) ) );\n"
    "}\n";

static const char STAGE_FRAGMENT_SHADER[] =
    "out lowp vec4 outColor;\n"
    "void main()\n"
    "{\n"
    "	outColor = vec4( 0.5, 0.5, 1.0, 0.5 );\n"
    "}\n";

static const char CIRCLE_VERTEX_SHADER[] =
    "#define NUM_VIEWS 2\n"
    "#define VIEW_ID gl_ViewID_OVR\n"
    "#extension GL_OVR_multiview2 : require\n"
    "layout(num_views=NUM_VIEWS) in;\n"
    "in vec3 vertexPosition;\n"
    "in vec4 vertexColor;\n"
    "uniform mat4 ModelMatrix;\n"
    "uniform SceneMatrices\n"
    "{\n"
    "   uniform mat4 ViewMatrix[NUM_VIEWS];\n"
    "   uniform mat4 ProjectionMatrix[NUM_VIEWS];\n"
    "} sm;\n"
    "out highp vec3 fragPosEye;\n"
    "out highp vec3 circleCenter;\n"
    "void main()\n"
    "{\n"
    "   gl_Position = sm.ProjectionMatrix[VIEW_ID] * ( sm.ViewMatrix[VIEW_ID] * ( ModelMatrix * ( vec4( vertexPosition, 1.0 ) ) ) );\n"
    "   fragPosEye = (sm.ViewMatrix[VIEW_ID] * ( ModelMatrix * ( vec4( vertexPosition, 1.0 ) ) ) ).xyz;\n"
    "   circleCenter = (sm.ViewMatrix[VIEW_ID] * ( ModelMatrix * ( vec4( 0.0, 0.0, 0.0, 1.0 ) ) ) ).xyz;\n"
    "}\n";

static const char CIRCLE_FRAGMENT_SHADER[] =
    "in highp vec3 fragPosEye;\n"
    "in highp vec3 circleCenter;\n"
    "out highp vec4 outColor;\n"
    "void main()\n"
    "{\n"
    "   highp vec3 dir = fragPosEye / length(fragPosEye);\n"
    "   highp float a = dot(dir, dir);\n"
    "   highp float b = 2.0 * dot(dir, -circleCenter);\n"
    "   highp float r = 0.2;\n"
    "   highp float c = dot(circleCenter, circleCenter) - r * r;\n"
    "   highp float discr = b * b - 4.0 * a * c;\n"
    "   if (discr < 0.0) { discard; }\n"
    "   highp float t = (-b - sqrt(discr)) / (2.0 * a);\n"
    "   highp vec3 n = (t * dir) - circleCenter;\n"
    "   n = n / length(n);\n"
    "   highp float ndote = dot(n, -dir);\n"
    "   highp float alpha = 0.5 + 0.5 * smoothstep(0.35, 0.5, 1.0 - ndote);\n"
    "   outColor = vec4(1.0, 0.0, 0.0, alpha);\n"
    "}\n";

/*
================================================================================

Framebuffer

================================================================================
*/

void Framebuffer::Clear() {
    Width = 0;
    Height = 0;
    Multisamples = 0;
    SwapChainLength = 0;
    Elements = nullptr;
}

static void* GlGetExtensionProc(const char* functionName) {
#if defined(ANDROID)
    return (void*)eglGetProcAddress(functionName);
#elif defined(WIN32)
    return (void*)wglGetProcAddress(functionName);
#else
    static_assert(false);
#endif
}

bool Framebuffer::Create(
    const GLenum colorFormat,
    const int width,
    const int height,
    const int multisamples,
    const int swapChainLength,
    GLuint* colorTextures) {
    PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC glFramebufferTextureMultiviewOVR =
        (PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)GlGetExtensionProc(
            "glFramebufferTextureMultiviewOVR");
    PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC glFramebufferTextureMultisampleMultiviewOVR =
        (PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC)GlGetExtensionProc(
            "glFramebufferTextureMultisampleMultiviewOVR");

    Width = width;
    Height = height;
    Multisamples = multisamples;
    SwapChainLength = swapChainLength;

    Elements = new Element[SwapChainLength];

    for (int i = 0; i < SwapChainLength; i++) {
        Element& el = Elements[i];
        // Create the color buffer texture.
        el.ColorTexture = colorTextures[i];
        GLenum colorTextureTarget = GL_TEXTURE_2D_ARRAY;
        GL(glBindTexture(colorTextureTarget, el.ColorTexture));
        GL(glTexParameteri(colorTextureTarget, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER));
        GL(glTexParameteri(colorTextureTarget, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER));
        GLfloat borderColor[] = {0.0f, 0.0f, 0.0f, 0.0f};
        GL(glTexParameterfv(colorTextureTarget, GL_TEXTURE_BORDER_COLOR, borderColor));
        GL(glTexParameteri(colorTextureTarget, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL(glTexParameteri(colorTextureTarget, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        GL(glBindTexture(colorTextureTarget, 0));

        // Create the depth buffer texture.
        GL(glGenTextures(1, &el.DepthTexture));
        GL(glBindTexture(GL_TEXTURE_2D_ARRAY, el.DepthTexture));
        GL(glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT24, width, height, 2));
        GL(glBindTexture(GL_TEXTURE_2D_ARRAY, 0));

        // Create the frame buffer.
        GL(glGenFramebuffers(1, &el.FrameBufferObject));
        GL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, el.FrameBufferObject));
        if (multisamples > 1 && (glFramebufferTextureMultisampleMultiviewOVR != nullptr)) {
            GL(glFramebufferTextureMultisampleMultiviewOVR(
                GL_DRAW_FRAMEBUFFER,
                GL_DEPTH_ATTACHMENT,
                el.DepthTexture,
                0 /* level */,
                multisamples /* samples */,
                0 /* baseViewIndex */,
                2 /* numViews */));
            GL(glFramebufferTextureMultisampleMultiviewOVR(
                GL_DRAW_FRAMEBUFFER,
                GL_COLOR_ATTACHMENT0,
                el.ColorTexture,
                0 /* level */,
                multisamples /* samples */,
                0 /* baseViewIndex */,
                2 /* numViews */));
        } else if (glFramebufferTextureMultiviewOVR != nullptr) {
            GL(glFramebufferTextureMultiviewOVR(
                GL_DRAW_FRAMEBUFFER,
                GL_DEPTH_ATTACHMENT,
                el.DepthTexture,
                0 /* level */,
                0 /* baseViewIndex */,
                2 /* numViews */));
            GL(glFramebufferTextureMultiviewOVR(
                GL_DRAW_FRAMEBUFFER,
                GL_COLOR_ATTACHMENT0,
                el.ColorTexture,
                0 /* level */,
                0 /* baseViewIndex */,
                2 /* numViews */));
        }

        GL(GLenum renderFramebufferStatus = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER));
        GL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0));
        if (renderFramebufferStatus != GL_FRAMEBUFFER_COMPLETE) {
            ALOGE(
                "Incomplete frame buffer object: %s",
                GlFrameBufferStatusString(renderFramebufferStatus));
            return false;
        }
    }

    return true;
}

void Framebuffer::Destroy() {
    for (int i = 0; i < SwapChainLength; i++) {
        Element& el = Elements[i];
        GL(glDeleteFramebuffers(1, &el.FrameBufferObject));
        GL(glDeleteTextures(1, &el.DepthTexture));
    }
    delete[] Elements;
    Clear();
}

void Framebuffer::Bind(int element) {
    GL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, Elements[element].FrameBufferObject));
}

void Framebuffer::Unbind() {
    GL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0));
}

void Framebuffer::Resolve() {
    // Discard the depth buffer, so the tiler won't need to write it back out to memory.
    const GLenum depthAttachment[1] = {GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_DRAW_FRAMEBUFFER, 1, depthAttachment);

    // We now let the resolve happen implicitly.
}

/*
================================================================================

TrackedController

================================================================================
*/

void TrackedController::Clear() {
    Active = false;
    Pose = OVR::Posef::Identity();
}

/*
================================================================================

Scene

================================================================================
*/

void Scene::SetClearColor(const float* c) {
    for (int i = 0; i < 4; i++) {
        ClearColor[i] = c[i];
    }
}

void Scene::Clear() {
    CreatedScene = false;
    CreatedVAOs = false;
    SceneMatrices = 0;

    StageProgram.Clear();
    Stage.Clear();
    AxesProgram.Clear();
    Axes.Clear();
    BoxProgram.Clear();
    DialProgram.Clear();
    HandleProgram.Clear();
    HandShadedProgram.Clear();
    Box.Clear();
    Cylinder.Clear();
    HandleKnob.Clear();
    HandMesh.Clear();
    HandVisible = false;
    CircleProgram.Clear();
    DebugProgram.Clear();
    WebProgram.Clear();
    DebugQuad.Clear();
    WheelQuad.Clear();
    DebugTexture = 0;
    UiTexture = 0;
    WebTexture = 0;
    WebActive = false;
    WebLayer = false;
    WebReady = false;
    std::fill(std::begin(WebTextureTransform), std::end(WebTextureTransform), 0.0f);
    WebTextureTransform[0] = WebTextureTransform[5] =
        WebTextureTransform[10] = WebTextureTransform[15] = 1.0f;
    PanelTexture = 0;
    PanelReady = false;
    std::copy(std::begin(WebTextureTransform), std::end(WebTextureTransform),
              std::begin(PanelTextureTransform));
    MenuTexture = 0;
    WheelTexture = 0;
    TouchpadTexture = 0;
    ResetTexture = 0;
    MusicPixels.clear();
    DebugText[0] = 0;
    DebugDirty = true;
    UiDirty = true;
    MenuDirty = true;
    UiFocus = 7;
    UiMode = 0;
    MenuOpen = false;
    UiSelected = -1;
    UiClicks = 0;
    DebugPose = OVR::Posef::Identity();
    UiPose = OVR::Posef::Identity();
    MenuPose = OVR::Posef::Identity();
    dial.Clear();
    DialRadius = 0.055f;
    SurfaceHalfWidth = 0.038f;
    SurfaceHalfLength = 0.040f;
    HandleDragging = false;
    HandleVisible = false;
    ThirdHandleVisible = false;
    ThirdHandleDragging = false;
    ResizeHandleVisible = false;
    ResizeHandleDragging = false;
    HandleOffset = OVR::Vector3f(0);
    ThirdHandleOffset = OVR::Vector3f(0);
    ResizeHandleOffset = OVR::Vector3f(0);
    HandlePose = OVR::Posef::Identity();
    ResetVisible = false;
    ResetPose = OVR::Posef::Identity();
    ResetHalfWidth = 0.022f;
    ResetHalfLength = 0.011f;
}

void Scene::SetDebugText(const char* text) {
    if (std::strncmp(DebugText, text, sizeof(DebugText)) == 0) return;
    std::strncpy(DebugText, text, sizeof(DebugText) - 1);
    DebugText[sizeof(DebugText) - 1] = 0;
    DebugDirty = true;
}

void Scene::SetUiFocus(int focus) {
    if (UiFocus == focus) return;
    UiFocus = focus;
    UiDirty = true;
}

void Scene::SetUiMode(int mode) {
    if (UiMode == mode) return;
    UiMode = mode;
    UiDirty = true;
    MenuDirty = true;
}

void Scene::SetMenuState(bool open) {
    if (MenuOpen == open) return;
    MenuOpen = open;
    MenuDirty = true;
}

void Scene::SetUiSelection(int selected, int clicks) {
    if (UiSelected == selected && UiClicks == clicks) return;
    UiSelected = selected;
    UiClicks = clicks;
    UiDirty = true;
}

void Scene::CreateHandMesh(const std::vector<uint16_t>& indices, size_t vertexCount) {
    if (HandMesh.VertexBuffer != 0 || indices.empty() || vertexCount == 0) return;
    HandMesh.CreateHandMesh(indices, vertexCount);
    HandMesh.CreateVAO();
}

void Scene::UpdateHandMesh(const std::vector<OVR::Vector3f>& positions,
                           const std::vector<OVR::Vector3f>& normals, bool visible) {
    HandVisible = visible && HandMesh.VertexBuffer != 0;
    if (HandVisible) HandMesh.UpdateHandMesh(positions, normals);
}

bool Scene::IsCreated() {
    return CreatedScene;
}

void Scene::CreateVAOs() {
    if (!CreatedVAOs) {
        // Stage
        Stage.CreateVAO();

        // Axes
        Axes.CreateVAO();

        // Box
        Box.CreateVAO();
        Cylinder.CreateVAO();
        HandleKnob.CreateVAO();
        DebugQuad.CreateVAO();
        WheelQuad.CreateVAO();

        CreatedVAOs = true;
    }
}

void Scene::DestroyVAOs() {
    if (CreatedVAOs) {
        Stage.DestroyVAO();
        Axes.DestroyVAO();
        Box.DestroyVAO();
        Cylinder.DestroyVAO();
        HandleKnob.DestroyVAO();
        if (HandMesh.VertexArrayObject != 0) HandMesh.DestroyVAO();
        DebugQuad.DestroyVAO();
        WheelQuad.DestroyVAO();

        CreatedVAOs = false;
    }
}

void Scene::Create() {
    dial.Clear();
    // Setup the scene matrices.
    GL(glGenBuffers(1, &SceneMatrices));
    GL(glBindBuffer(GL_UNIFORM_BUFFER, SceneMatrices));
    GL(glBufferData(
        GL_UNIFORM_BUFFER,
        2 * sizeof(Matrix4f) /* 2 view matrices */ +
            2 * sizeof(Matrix4f) /* 2 projection matrices */,
        nullptr,
        GL_STATIC_DRAW));
    GL(glBindBuffer(GL_UNIFORM_BUFFER, 0));

    // Stage
    if (!StageProgram.Create(STAGE_VERTEX_SHADER, STAGE_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile stage program");
    }
    Stage.CreateStage();

    // Axes
    if (!AxesProgram.Create(VERTEX_SHADER, FRAGMENT_SHADER)) {
        ALOGE("Failed to compile axes program");
    }
    Axes.CreateAxes();

    // Box
    if (!BoxProgram.Create(VERTEX_SHADER, FRAGMENT_SHADER)) {
        ALOGE("Failed to compile box program");
    }
    if (!DialProgram.Create(DIAL_VERTEX_SHADER, DIAL_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile dial material program");
    }
    if (!HandleProgram.Create(HANDLE_VERTEX_SHADER, HANDLE_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile handle material program");
    }
    if (!HandShadedProgram.Create(HAND_SHADED_VERTEX_SHADER, HAND_SHADED_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile hand outline program");
    }
    Box.CreateBox();
    Cylinder.CreateCylinder();
    HandleKnob.CreateHandleKnob();
    WheelQuad.CreateWheelQuad();

    // Circle
    if (!CircleProgram.Create(CIRCLE_VERTEX_SHADER, CIRCLE_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile circle program");
    }
    if (!DebugProgram.Create(DEBUG_VERTEX_SHADER, DEBUG_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile debug panel program");
    }
#if defined(ANDROID)
    if (!WebProgram.Create(DEBUG_VERTEX_SHADER, WEB_FRAGMENT_SHADER)) {
        ALOGE("Failed to compile external WebView texture program");
    }
#endif
    struct DebugVertex { float position[3]; float uv[2]; };
    const DebugVertex vertices[4] = {
        {{-0.32f, 0.17f, 0}, {0, 0}}, {{0.32f, 0.17f, 0}, {1, 0}},
        {{-0.32f, -0.17f, 0}, {0, 1}}, {{0.32f, -0.17f, 0}, {1, 1}}};
    const uint16_t indices[6] = {0, 2, 1, 1, 2, 3};
    DebugQuad.VertexCount = 4;
    DebugQuad.IndexCount = 6;
    DebugQuad.VertexAttribs[0] = {VERTEX_ATTRIBUTE_LOCATION_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)offsetof(DebugVertex, position)};
    DebugQuad.VertexAttribs[1] = {VERTEX_ATTRIBUTE_LOCATION_UV, 2, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)offsetof(DebugVertex, uv)};
    GL(glGenBuffers(1, &DebugQuad.VertexBuffer));
    GL(glBindBuffer(GL_ARRAY_BUFFER, DebugQuad.VertexBuffer));
    GL(glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW));
    GL(glGenBuffers(1, &DebugQuad.IndexBuffer));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, DebugQuad.IndexBuffer));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW));
    GL(glBindBuffer(GL_ARRAY_BUFFER, 0));
    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
    GL(glGenTextures(1, &DebugTexture));
    GL(glBindTexture(GL_TEXTURE_2D, DebugTexture));
    GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 512, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
#if defined(ANDROID)
    for (GLuint* texture : {&WebTexture, &PanelTexture}) {
        GL(glGenTextures(1, texture));
        GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, *texture));
        GL(glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL(glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        GL(glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
        GL(glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    }
    GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0));
#endif
    GL(glGenTextures(1, &MenuTexture));
    GL(glBindTexture(GL_TEXTURE_2D, MenuTexture));
    GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 640, 400, 0, GL_RGBA,
                    GL_UNSIGNED_BYTE, nullptr));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    GL(glGenTextures(1, &UiTexture));
    GL(glBindTexture(GL_TEXTURE_2D, UiTexture));
    GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1280, 800, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    std::vector<uint8_t> wheelPixels(256 * 256 * 4, 0);
    auto wheelPixel = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        if (x < 0 || x >= 256 || y < 0 || y >= 256) return;
        const int i = (y * 256 + x) * 4;
        wheelPixels[i] = r; wheelPixels[i + 1] = g;
        wheelPixels[i + 2] = b; wheelPixels[i + 3] = a;
    };
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            const float dx = (x - 127.5f) / 127.5f;
            const float dz = (127.5f - y) / 127.5f;
            const float r = std::hypot(dx, dz);
            if (r > 1.0f) continue;
            const bool border = r > 0.975f;
            const bool innerGuide = std::fabs(r - 0.47f) < 0.010f;
            wheelPixel(x, y,
                border ? 116 : innerGuide ? 56 : 22,
                border ? 238 : innerGuide ? 143 : 52,
                border ? 221 : innerGuide ? 150 : 65, 240);
        }
    }
    GL(glGenTextures(1, &WheelTexture));
    GL(glBindTexture(GL_TEXTURE_2D, WheelTexture));
    GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0,
                    GL_RGBA, GL_UNSIGNED_BYTE, wheelPixels.data()));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    std::vector<uint8_t> padPixels(256 * 256 * 4, 0);
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            const int edge = std::min({x, y, 255 - x, 255 - y});
            const bool rim = edge < 5;
            const bool guide = std::abs(x - 128) < 2 || std::abs(y - 128) < 2;
            const int i = (y * 256 + x) * 4;
            padPixels[i] = rim ? 100 : guide ? 54 : 21;
            padPixels[i + 1] = rim ? 225 : guide ? 130 : 48;
            padPixels[i + 2] = rim ? 219 : guide ? 148 : 65;
            padPixels[i + 3] = rim ? 250 : guide ? 205 : 238;
        }
    }
    GL(glGenTextures(1, &TouchpadTexture));
    GL(glBindTexture(GL_TEXTURE_2D, TouchpadTexture));
    GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0,
                    GL_RGBA, GL_UNSIGNED_BYTE, padPixels.data()));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    {
        // 2:1 "RESET" button. Rows are flipped because quad v=0 lies at local +z,
        // the near (bottom) edge of the palm surface.
        constexpr int w = 128, h = 64;
        std::vector<uint8_t> resetPixels(w * h * 4, 0);
        auto put = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
            if (x < 0 || x >= w || y < 0 || y >= h) return;
            const int i = ((h - 1 - y) * w + x) * 4;
            resetPixels[i] = r; resetPixels[i + 1] = g;
            resetPixels[i + 2] = b; resetPixels[i + 3] = a;
        };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const int edge = std::min({x, y, w - 1 - x, h - 1 - y});
                if (edge < 4) put(x, y, 246, 160, 92, 250);
                else put(x, y, 58, 28, 18, 235);
            }
        const char* text = "RESET";
        constexpr int scale = 3, textWidth = 5 * 8 * scale;
        const int left = (w - textWidth) / 2, top = (h - 8 * scale) / 2;
        for (int c = 0; text[c]; ++c)
            for (int gy = 0; gy < 8; ++gy)
                for (int gx = 0; gx < 8; ++gx)
                    if (font8x8_basic[int(text[c])][gy] & (1 << gx))
                        for (int sy = 0; sy < scale; ++sy)
                            for (int sx = 0; sx < scale; ++sx)
                                put(left + (c * 8 + gx) * scale + sx,
                                    top + gy * scale + sy, 255, 236, 214, 255);
        GL(glGenTextures(1, &ResetTexture));
        GL(glBindTexture(GL_TEXTURE_2D, ResetTexture));
        GL(glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
                        GL_RGBA, GL_UNSIGNED_BYTE, resetPixels.data()));
        GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
        GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
        GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
        GL(glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
        GL(glBindTexture(GL_TEXTURE_2D, 0));
    }
    DebugDirty = true;
    UiDirty = true;

    CreatedScene = true;

    CreateVAOs();
    float c[] = {0.035f, 0.04f, 0.06f, 1.0f};
    SetClearColor(c);
}

void Scene::Destroy() {
    DestroyVAOs();

    GL(glDeleteBuffers(1, &SceneMatrices));
    StageProgram.Destroy();
    Stage.Destroy();
    AxesProgram.Destroy();
    Axes.Destroy();
    BoxProgram.Destroy();
    DialProgram.Destroy();
    HandleProgram.Destroy();
    HandShadedProgram.Destroy();
    Box.Destroy();
    Cylinder.Destroy();
    HandleKnob.Destroy();
    if (HandMesh.VertexBuffer != 0) HandMesh.Destroy();
    CircleProgram.Destroy();
    DebugProgram.Destroy();
    WebProgram.Destroy();
    DebugQuad.Destroy();
    WheelQuad.Destroy();
    GL(glDeleteTextures(1, &DebugTexture));
    GL(glDeleteTextures(1, &UiTexture));
    GL(glDeleteTextures(1, &WebTexture));
    if (PanelTexture) GL(glDeleteTextures(1, &PanelTexture));
    GL(glDeleteTextures(1, &MenuTexture));
    GL(glDeleteTextures(1, &WheelTexture));
    GL(glDeleteTextures(1, &TouchpadTexture));
    GL(glDeleteTextures(1, &ResetTexture));
    CreatedScene = false;
}

/*
================================================================================

AppRenderer

================================================================================
*/

void AppRenderer::Clear() {
    framebuffer.Clear();
    scene.Clear();
}

void AppRenderer::Create(
    GLenum format,
    int width,
    int height,
    int numMultiSamples,
    int swapChainLength,
    GLuint* colorTextures) {
    EglInitExtensions();
    framebuffer.Create(format, width, height, numMultiSamples, swapChainLength, colorTextures);
    if (glExtensions.EXT_sRGB_write_control) {
        // This app was originally written with the presumption that
        // its swapchains and compositor front buffer were RGB.
        // In order to have the colors the same now that its compositing
        // to an sRGB front buffer, we have to write to an sRGB swapchain
        // but with the linear->sRGB conversion disabled on write.
        GL(glDisable(GL_FRAMEBUFFER_SRGB_EXT));
    }
}

void AppRenderer::Destroy() {
    framebuffer.Destroy();
}

static void UploadDebugTexture(Scene& scene) {
    if (!scene.DebugDirty) return;
    constexpr int width = 512, height = 256;
    std::vector<uint8_t> pixels(width * height * 4);
    auto pixel = [&](int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        if (x < 0 || x >= width || y < 0 || y >= height) return;
        const int i = (y * width + x) * 4;
        pixels[i] = r; pixels[i + 1] = g; pixels[i + 2] = b; pixels[i + 3] = a;
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const bool edge = x < 4 || x >= width - 4 || y < 4 || y >= height - 4;
            pixel(x, y, edge ? 76 : 13, edge ? 231 : 31, edge ? 184 : 43, edge ? 255 : 225);
        }
    }
    int col = 0, row = 0;
    for (const unsigned char* p = (const unsigned char*)scene.DebugText; *p; ++p) {
        if (*p == '\n') { ++row; col = 0; continue; }
        if (row >= 9 || col >= 30) { ++col; continue; }
        const unsigned char ch = *p < 128 ? *p : '?';
        for (int gy = 0; gy < 8; ++gy) {
            for (int gx = 0; gx < 8; ++gx) {
                if (!(font8x8_basic[ch][gy] & (1 << gx))) continue;
                const int px = 14 + col * 16 + gx * 2;
                const int py = 14 + row * 24 + gy * 2;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx)
                        pixel(px + dx, py + dy, row == 0 ? 76 : 232,
                              row == 0 ? 231 : 247, row == 0 ? 184 : 252, 255);
            }
        }
        ++col;
    }
    GL(glBindTexture(GL_TEXTURE_2D, scene.DebugTexture));
    GL(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data()));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    scene.DebugDirty = false;
}

static void UploadUiTexture(Scene& scene, bool menu) {
    if (menu ? !scene.MenuDirty : !scene.UiDirty) return;
    constexpr int width = 640, height = 400;
    constexpr int musicWidth = 1280, musicHeight = 800;
    if (!menu && scene.MusicPixels.size() == musicWidth * musicHeight * 4) {
        GL(glBindTexture(GL_TEXTURE_2D, scene.UiTexture));
        GL(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, musicWidth, musicHeight,
                           GL_RGBA, GL_UNSIGNED_BYTE, scene.MusicPixels.data()));
        GL(glBindTexture(GL_TEXTURE_2D, 0));
        scene.UiDirty = false;
        return;
    }
    std::vector<uint8_t> pixels(width * height * 4, 0);
    auto rect = [&](int left, int top, int right, int bottom,
                    uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        for (int y = std::max(0, top); y < std::min(height, bottom); ++y) {
            for (int x = std::max(0, left); x < std::min(width, right); ++x) {
                const int i = (y * width + x) * 4;
                pixels[i] = r; pixels[i + 1] = g;
                pixels[i + 2] = b; pixels[i + 3] = a;
            }
        }
    };
    auto label = [&](int x, int y, const char* text, int scale,
                     uint8_t r, uint8_t g, uint8_t b) {
        for (const unsigned char* p = (const unsigned char*)text; *p; ++p, x += 9 * scale) {
            if (*p >= 128) continue;
            for (int gy = 0; gy < 8; ++gy) {
                for (int gx = 0; gx < 8; ++gx) {
                    if (font8x8_basic[*p][gy] & (1 << gx))
                        rect(x + gx * scale, y + gy * scale,
                             x + (gx + 1) * scale, y + (gy + 1) * scale,
                             r, g, b, 255);
                }
            }
        }
    };
    if (!menu && !kShowDemoGrid) { scene.UiDirty = false; return; }
    if (!menu) {
        rect(0, 0, width, height, 9, 20, 30, 240);
        rect(0, 0, width, 4, 69, 222, 207, 255);
        label(34, 17, "VIRTUAL COMAND", 2, 224, 245, 246);
    }
    static const char* modes[] = {
        "DIAL 5", "WHEEL", "PAD", "META DPAD"};
    constexpr int modeCount = sizeof(modes) / sizeof(modes[0]);
    if (menu) {
        static const char* menuLabels[] = {
            "DIAL 5", "WHEEL", "PAD", "META"};
        static_assert(sizeof(menuLabels) / sizeof(menuLabels[0]) == modeCount);
        for (int mode = 0; mode < modeCount; ++mode) {
            const int col = mode % 2, row = mode / 2;
            const int x = col ? 330 : 30, y = 12 + row * 192;
            const bool selected = scene.UiMode == mode;
            rect(x, y, x + 280, y + 176,
                 selected ? 57 : 22,
                 selected ? 168 : 51,
                 selected ? 167 : 68, 255);
            rect(x + 4, y + 4, x + 276, y + 172, 13, 35, 48, 255);
            label(x + 20, y + 80, menuLabels[mode], 2,
                  selected ? 255 : 196, selected ? 255 : 220, 233);
        }
        GL(glBindTexture(GL_TEXTURE_2D, scene.MenuTexture));
        GL(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height,
                           GL_RGBA, GL_UNSIGNED_BYTE, pixels.data()));
        GL(glBindTexture(GL_TEXTURE_2D, 0));
        scene.MenuDirty = false;
        return;
    }
    label(332, 20, modes[std::clamp(scene.UiMode, 0, modeCount - 1)], 1, 94, 228, 210);
    char focusText[32];
    std::snprintf(focusText, sizeof(focusText), "FOCUS %02d / 15", scene.UiFocus + 1);
    label(34, 51, focusText, 2, 94, 228, 210);
    if (scene.UiClicks > 0) {
        char selectedText[48];
        std::snprintf(selectedText, sizeof(selectedText), "SELECT %02d  CLICKS %d",
                      scene.UiSelected + 1, scene.UiClicks);
        label(355, 54, selectedText, 1, 246, 217, 125);
    }
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 5; ++col) {
            const int index = row * 5 + col;
            const int x = 34 + col * 115, y = 96 + row * 92;
            const bool focused = index == scene.UiFocus;
            const bool selected = index == scene.UiSelected;
            rect(x, y, x + 108, y + 82,
                 focused ? 82 : selected ? 230 : 35,
                 focused ? 235 : selected ? 181 : 63,
                 focused ? 218 : selected ? 91 : 79, 255);
            rect(x + 4, y + 4, x + 104, y + 78,
                 focused ? 18 : 16, focused ? 74 : 35,
                 focused ? 76 : 48, 255);
            char number[8];
            std::snprintf(number, sizeof(number), "%02d", index + 1);
            label(x + 35, y + 28, number, 2,
                  focused ? 255 : 170, focused ? 255 : 193,
                  focused ? 255 : 207);
        }
    }
    label(34, 379, scene.UiMode == 0
          ? "DIAL 5 / LEFT PALM: MODES"
          : scene.UiMode <= 2 ? "INDEX INPUT / LEFT PALM: MODES"
                              : "META THUMB SWIPE / LEFT PALM: MODES",
          1, 155, 183, 195);
    GL(glBindTexture(GL_TEXTURE_2D, scene.UiTexture));
    GL(glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height,
                       GL_RGBA, GL_UNSIGNED_BYTE, pixels.data()));
    GL(glBindTexture(GL_TEXTURE_2D, 0));
    scene.UiDirty = false;
}

void AppRenderer::RenderFrame(AppRenderer::FrameIn frameIn) {
    if (kShowDebugPanel) UploadDebugTexture(scene);
    if (!scene.PanelReady) UploadUiTexture(scene, false);
    UploadUiTexture(scene, true);
    // Update the scene matrices.
    GL(glBindBuffer(GL_UNIFORM_BUFFER, scene.SceneMatrices));
    GL(Matrix4f* sceneMatrices = (Matrix4f*)glMapBufferRange(
           GL_UNIFORM_BUFFER,
           0,
           4 * sizeof(Matrix4f) /* 2 view + 2 proj matrices */,
           GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT));

    if (sceneMatrices != nullptr) {
        memcpy((char*)sceneMatrices, &frameIn.View, 4 * sizeof(Matrix4f));
    }

    GL(glUnmapBuffer(GL_UNIFORM_BUFFER));
    GL(glBindBuffer(GL_UNIFORM_BUFFER, 0));

    // Render the eye images.
    framebuffer.Bind(frameIn.SwapChainIndex);

    GL(glEnable(GL_SCISSOR_TEST));
    GL(glDepthMask(GL_TRUE));
    GL(glEnable(GL_DEPTH_TEST));
    GL(glDepthFunc(GL_LEQUAL));
    GL(glEnable(GL_CULL_FACE));
    GL(glCullFace(GL_BACK));
    GL(glDisable(GL_BLEND));
    GL(glViewport(0, 0, framebuffer.Width, framebuffer.Height));
    GL(glScissor(0, 0, framebuffer.Width, framebuffer.Height));
    GL(glClearColor(
        scene.ClearColor[0], scene.ClearColor[1], scene.ClearColor[2], scene.ClearColor[3]));
    GL(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

    // Meta sample tracking axes are omitted from the dial prototype.
    // Panel and web hole first: they ignore depth, so everything else draws over them.
    {
#if defined(ANDROID)
        const bool gpuPanel = scene.PanelReady && scene.WebProgram.Program != 0;
#else
        const bool gpuPanel = false;
#endif
        const bool cpuPanel = !scene.MusicPixels.empty() || kShowDemoGrid;
        if (gpuPanel || cpuPanel) {
        auto& prg = gpuPanel ? scene.WebProgram : scene.DebugProgram;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(scene.DebugQuad.VertexArrayObject));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        Matrix4f model = Matrix4f(scene.UiPose) *
            Matrix4f::Scaling(kPanelScaleX, kPanelScaleY, 1.0f);
        GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
            1, GL_TRUE, &model.M[0][0]));
        GL(glActiveTexture(GL_TEXTURE0));
#if defined(ANDROID)
        if (gpuPanel) {
            GL(glUniformMatrix4fv(glGetUniformLocation(prg.Program, "WebTexMatrix"),
                1, GL_FALSE, scene.PanelTextureTransform));
            GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, scene.PanelTexture));
        } else
#endif
        GL(glBindTexture(GL_TEXTURE_2D, scene.UiTexture));
        GL(glDisable(GL_DEPTH_TEST));
        GL(glEnable(GL_BLEND));
        GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        GL(glDrawElements(GL_TRIANGLES, scene.DebugQuad.IndexCount, GL_UNSIGNED_SHORT, nullptr));
#if defined(ANDROID)
        if (gpuPanel) GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0));
#endif
        GL(glBindTexture(GL_TEXTURE_2D, 0));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
        }
    }
#if defined(ANDROID)
    if (scene.WebActive && scene.WebReady && scene.WebProgram.Program != 0) {
        auto& prg = scene.WebProgram;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(scene.DebugQuad.VertexArrayObject));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        OVR::Posef webPose = scene.UiPose;
        webPose.Translation += webPose.Rotation.Rotate(
            OVR::Vector3f(0.0f, kWebOffsetY, 0.004f));
        const Matrix4f model = Matrix4f(webPose) *
            Matrix4f::Scaling(kPanelScaleX, kWebScaleY, 1.0f);
        GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
            1, GL_TRUE, &model.M[0][0]));
        const GLint texMatrix = glGetUniformLocation(prg.Program, "WebTexMatrix");
        GL(glUniformMatrix4fv(texMatrix, 1, GL_FALSE, scene.WebTextureTransform));
        GL(glActiveTexture(GL_TEXTURE0));
        GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, scene.WebTexture));
        GL(glDisable(GL_DEPTH_TEST));
        if (scene.WebLayer) {
            // Write transparent black so the underlying web quad layer shows through.
            GL(glEnable(GL_BLEND));
            GL(glBlendFunc(GL_ZERO, GL_ZERO));
        } else GL(glDisable(GL_BLEND));
        GL(glDrawElements(GL_TRIANGLES, scene.DebugQuad.IndexCount,
            GL_UNSIGNED_SHORT, nullptr));
        GL(glDisable(GL_BLEND));
        GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }
#endif
    // Shaded right-hand mesh, drawn over the panel and the web hole. It writes depth,
    // so surfaces drawn next stay visible in front of it.
    if (scene.HandVisible) {
        auto& prg = scene.HandShadedProgram;
        GL(glUseProgram(prg.Program));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        const Matrix4f model = Matrix4f::Identity();
        GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
            1, GL_TRUE, &model.M[0][0]));
        GL(glDepthMask(GL_TRUE));
        GL(glEnable(GL_DEPTH_TEST));
        GL(glDepthFunc(GL_LEQUAL));
        GL(glDisable(GL_CULL_FACE));
        GL(glDisable(GL_BLEND));
        GL(glBindVertexArray(scene.HandMesh.VertexArrayObject));
        GL(glDrawElements(GL_TRIANGLES, scene.HandMesh.IndexCount, GL_UNSIGNED_SHORT, nullptr));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }

    if (frameIn.HasStage) {
        // stage axes
        GL(glUseProgram(scene.AxesProgram.Program));
        GL(glBindBufferBase(
            GL_UNIFORM_BUFFER,
            scene.AxesProgram.UniformBinding[Uniform::Index::SCENE_MATRICES],
            scene.SceneMatrices));
        if (scene.AxesProgram.UniformLocation[Uniform::Index::VIEW_ID] >=
            0) // NOTE: will not be present when multiview path is enabled.
        {
            GL(glUniform1i(scene.AxesProgram.UniformLocation[Uniform::Index::VIEW_ID], 0));
        }
        if (scene.AxesProgram.UniformLocation[Uniform::Index::MODEL_MATRIX] >= 0) {
            const Matrix4f scale = Matrix4f::Scaling(0.5, 0.5, 0.5);
            const Matrix4f stagePoseMat = Matrix4f(frameIn.StagePose);
            const Matrix4f m1 = stagePoseMat * scale;
            GL(glUniformMatrix4fv(
                scene.AxesProgram.UniformLocation[Uniform::Index::MODEL_MATRIX],
                1,
                GL_TRUE,
                &m1.M[0][0]));
        }
        GL(glBindVertexArray(scene.Axes.VertexArrayObject));
        GL(glDrawElements(GL_LINES, scene.Axes.IndexCount, GL_UNSIGNED_SHORT, nullptr));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }

    {
        // Controllers
        auto& prg = scene.DialProgram;
        auto& geo = scene.Cylinder;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(geo.VertexArrayObject));
        GL(glBindBufferBase(
            GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES],
            scene.SceneMatrices));
        if (prg.UniformLocation[Uniform::Index::VIEW_ID] >=
            0) // NOTE: will not be present when multiview path is enabled.
        {
            GL(glUniform1i(prg.UniformLocation[Uniform::Index::VIEW_ID], 0));
        }
        GL(glDepthMask(GL_TRUE));
        GL(glEnable(GL_DEPTH_TEST));
        GL(glDepthFunc(GL_LEQUAL));
        GL(glDisable(GL_CULL_FACE));
        GL(glEnable(GL_BLEND));
        GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        if (scene.dial.Active && scene.UiMode == 0) {
            Matrix4f model = Matrix4f(scene.dial.Pose) *
                Matrix4f::Scaling(scene.DialRadius, 0.008f, scene.DialRadius);
            glUniformMatrix4fv(
                prg.UniformLocation[Uniform::Index::MODEL_MATRIX], 1, GL_TRUE, &model.M[0][0]);
            GL(glDrawElements(GL_TRIANGLES, geo.IndexCount, GL_UNSIGNED_SHORT, NULL));
        }
        auto& handleGeo = scene.HandleKnob;
        auto& handlePrg = scene.HandleProgram;
        GL(glUseProgram(handlePrg.Program));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            handlePrg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        GL(glBindVertexArray(handleGeo.VertexArrayObject));
        // Knobs grow slightly while pinched so the active handle is obvious.
        auto drawKnob = [&](const OVR::Vector3f& offset, float radius, float height,
                            bool dragging) {
            const float grow = dragging ? 1.15f : 1.0f;
            const Matrix4f model = Matrix4f(scene.HandlePose) *
                Matrix4f::Translation(offset) *
                Matrix4f::Scaling(radius * grow, height * grow, radius * grow);
            GL(glUniformMatrix4fv(handlePrg.UniformLocation[Uniform::Index::MODEL_MATRIX],
                1, GL_TRUE, &model.M[0][0]));
            GL(glDrawElements(GL_TRIANGLES, handleGeo.IndexCount, GL_UNSIGNED_SHORT, NULL));
        };
        if (scene.dial.Active && scene.HandleVisible)
            drawKnob(scene.HandleOffset, 0.0055f, 0.016f, scene.HandleDragging);
        if (scene.dial.Active && scene.ThirdHandleVisible)
            drawKnob(scene.ThirdHandleOffset, 0.0047f, 0.014f, scene.ThirdHandleDragging);
        if (scene.dial.Active && scene.ResizeHandleVisible)
            drawKnob(scene.ResizeHandleOffset, 0.0047f, 0.014f, scene.ResizeHandleDragging);
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }
    {
        if (scene.UiMode >= 1 && scene.UiMode <= 2 && scene.dial.Active) {
            auto& prg = scene.DebugProgram;
            GL(glUseProgram(prg.Program));
            GL(glBindVertexArray(scene.WheelQuad.VertexArrayObject));
            GL(glBindBufferBase(GL_UNIFORM_BUFFER,
                prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
            const Matrix4f model = Matrix4f(scene.dial.Pose) *
                Matrix4f::Scaling(scene.SurfaceHalfWidth, 1.0f,
                                  scene.SurfaceHalfLength);
            GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
                1, GL_TRUE, &model.M[0][0]));
            GL(glActiveTexture(GL_TEXTURE0));
            GL(glBindTexture(GL_TEXTURE_2D,
                scene.UiMode == 1 ? scene.WheelTexture : scene.TouchpadTexture));
            GL(glDepthMask(GL_FALSE));
            GL(glEnable(GL_DEPTH_TEST));
            GL(glEnable(GL_BLEND));
            GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
            GL(glDrawElements(GL_TRIANGLES, scene.WheelQuad.IndexCount,
                              GL_UNSIGNED_SHORT, nullptr));
            GL(glDepthMask(GL_TRUE));
            GL(glBindTexture(GL_TEXTURE_2D, 0));
            GL(glBindVertexArray(0));
            GL(glUseProgram(0));
        }        if (scene.ResetVisible) {
            auto& prg = scene.DebugProgram;
            GL(glUseProgram(prg.Program));
            GL(glBindVertexArray(scene.WheelQuad.VertexArrayObject));
            GL(glBindBufferBase(GL_UNIFORM_BUFFER,
                prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
            const Matrix4f model = Matrix4f(scene.ResetPose) *
                Matrix4f::Scaling(scene.ResetHalfWidth, 1.0f, scene.ResetHalfLength);
            GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
                1, GL_TRUE, &model.M[0][0]));
            GL(glActiveTexture(GL_TEXTURE0));
            GL(glBindTexture(GL_TEXTURE_2D, scene.ResetTexture));
            GL(glDepthMask(GL_FALSE));
            GL(glEnable(GL_DEPTH_TEST));
            GL(glEnable(GL_BLEND));
            GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
            GL(glDrawElements(GL_TRIANGLES, scene.WheelQuad.IndexCount,
                              GL_UNSIGNED_SHORT, nullptr));
            GL(glDepthMask(GL_TRUE));
            GL(glBindTexture(GL_TEXTURE_2D, 0));
            GL(glBindVertexArray(0));
            GL(glUseProgram(0));
        }
    }
    if (scene.MenuOpen) {
        auto& prg = scene.DebugProgram;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(scene.DebugQuad.VertexArrayObject));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        const Matrix4f model = Matrix4f(scene.MenuPose) *
            Matrix4f::Scaling(0.21875f, 0.35f, 1.0f);
        GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
            1, GL_TRUE, &model.M[0][0]));
        GL(glActiveTexture(GL_TEXTURE0));
        GL(glBindTexture(GL_TEXTURE_2D, scene.MenuTexture));
        GL(glDepthMask(GL_FALSE));
        GL(glEnable(GL_DEPTH_TEST));
        GL(glDepthFunc(GL_LEQUAL));
        GL(glEnable(GL_BLEND));
        GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        GL(glDrawElements(GL_TRIANGLES, scene.DebugQuad.IndexCount,
                          GL_UNSIGNED_SHORT, nullptr));
        GL(glDepthMask(GL_TRUE));
        GL(glBindTexture(GL_TEXTURE_2D, 0));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }
    if (kShowDebugPanel) {
        auto& prg = scene.DebugProgram;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(scene.DebugQuad.VertexArrayObject));
        GL(glBindBufferBase(GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES], scene.SceneMatrices));
        Matrix4f model(scene.DebugPose);
        GL(glUniformMatrix4fv(prg.UniformLocation[Uniform::Index::MODEL_MATRIX],
            1, GL_TRUE, &model.M[0][0]));
        GL(glActiveTexture(GL_TEXTURE0));
        GL(glBindTexture(GL_TEXTURE_2D, scene.DebugTexture));
        GL(glDisable(GL_DEPTH_TEST));
        GL(glEnable(GL_BLEND));
        GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        GL(glDrawElements(GL_TRIANGLES, scene.DebugQuad.IndexCount, GL_UNSIGNED_SHORT, nullptr));
        GL(glBindTexture(GL_TEXTURE_2D, 0));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }
    if (scene.ClearColor[3] == 1.0) {
        // Controller alpha circles
        auto& prg = scene.CircleProgram;
        auto& geo = scene.Box;
        GL(glUseProgram(prg.Program));
        GL(glBindVertexArray(geo.VertexArrayObject));
        GL(glBindBufferBase(
            GL_UNIFORM_BUFFER,
            prg.UniformBinding[Uniform::Index::SCENE_MATRICES],
            scene.SceneMatrices));
        if (prg.UniformLocation[Uniform::Index::VIEW_ID] >=
            0) // NOTE: will not be present when multiview path is enabled.
        {
            GL(glUniform1i(prg.UniformLocation[Uniform::Index::VIEW_ID], 0));
        }
        GL(glDisable(GL_DEPTH_TEST));
        GL(glEnable(GL_CULL_FACE));
        GL(glEnable(GL_BLEND));
        GL(glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE));
        GL(glBlendEquation(GL_MIN));
        GL(glBlendFunc(GL_ONE, GL_ONE));
        for (int i = 1; i < 4; i += 2) {
            if (scene.trackedController[i].Active == false) {
                continue;
            }
            Matrix4f pose(scene.trackedController[i].Pose);
            Matrix4f scale;
            scale = Matrix4f::Scaling(0.2f, 0.2f, 0.2f);
            Matrix4f model = pose * scale;
            glUniformMatrix4fv(
                prg.UniformLocation[Uniform::Index::MODEL_MATRIX], 1, GL_TRUE, &model.M[0][0]);
            GL(glDrawElements(GL_TRIANGLES, geo.IndexCount, GL_UNSIGNED_SHORT, NULL));
        }
        GL(glBlendEquation(GL_FUNC_ADD));
        GL(glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }

    if (frameIn.HasStage) {
        // Stage
        GL(glUseProgram(scene.StageProgram.Program));
        GL(glBindBufferBase(
            GL_UNIFORM_BUFFER,
            scene.StageProgram.UniformBinding[Uniform::Index::SCENE_MATRICES],
            scene.SceneMatrices));
        if (scene.StageProgram.UniformLocation[Uniform::Index::VIEW_ID] >=
            0) // NOTE: will not be present when multiview path is enabled.
        {
            GL(glUniform1i(scene.StageProgram.UniformLocation[Uniform::Index::VIEW_ID], 0));
        }
        if (scene.StageProgram.UniformLocation[Uniform::Index::MODEL_MATRIX] >= 0) {
            const Matrix4f rotateVtoH = Matrix4f::RotationX(-M_PI / 2.0f);
            const Matrix4f stageScaleMat = Matrix4f::Scaling(frameIn.StageScale);
            const Matrix4f stagePoseMat = Matrix4f(frameIn.StagePose);
            const Matrix4f m2 = stagePoseMat * stageScaleMat * rotateVtoH;
            GL(glUniformMatrix4fv(
                scene.StageProgram.UniformLocation[Uniform::Index::MODEL_MATRIX],
                1,
                GL_TRUE,
                &m2.M[0][0]));
        }
        GL(glEnable(GL_DEPTH_TEST));
        GL(glDepthMask(GL_FALSE));
        GL(glEnable(GL_DEPTH_TEST));
        GL(glDepthFunc(GL_LEQUAL));
        GL(glDisable(GL_CULL_FACE));
        GL(glEnable(GL_BLEND));
        GL(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
        GL(glBindVertexArray(scene.Stage.VertexArrayObject));
        GL(glDrawElements(GL_TRIANGLES, scene.Stage.IndexCount, GL_UNSIGNED_SHORT, nullptr));
        GL(glDepthMask(GL_TRUE));
        GL(glDisable(GL_BLEND));
        GL(glBindVertexArray(0));
        GL(glUseProgram(0));
    }

    framebuffer.Resolve();
    framebuffer.Unbind();
}
