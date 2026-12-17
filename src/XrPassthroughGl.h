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
#pragma once

#if defined(ANDROID)
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#else
#include "Render/GlWrapperWin32.h"
#endif // defined(ANDROID)

#include "OVR_Math.h"
#include <vector>
#include <cstdint>

#ifndef NUM_EYES
#define NUM_EYES 2
#endif

// Head-locked panel: the 0.64 x 0.34 debug quad scaled by these factors, 1.2 m ahead.
constexpr float kPanelScale = 1.25f;
constexpr float kPanelScaleY = 2.05f * kPanelScale;
// Width follows the 640 x 400 panel texture aspect so the UI and web page are not stretched.
constexpr float kPanelScaleX = kPanelScaleY * (640.0f / 400.0f) * (0.34f / 0.64f);
constexpr float kPanelDistance = 1.2f;
// Disabled diagnostics, kept for development: the status text panel and the
// 15-cell input demo grid shown before the music panel has content.
constexpr bool kShowDebugPanel = false;
constexpr bool kShowDemoGrid = false;
// Web page fills panel rows 48..400 of 400 (below the tab bar), full width.
constexpr float kWebScaleY = kPanelScaleY * 352.0f / 400.0f;
constexpr float kWebOffsetY = -(24.0f / 400.0f) * 0.34f * kPanelScaleY;
constexpr float kWebWorldWidth = 0.64f * kPanelScaleX;
constexpr float kWebWorldHeight = 0.34f * kWebScaleY;

struct Geometry {
    void Clear();
    void CreateAxes();
    void CreateStage();
    void CreateBox();
    void CreateCylinder();
    void CreateHandleKnob();
    void CreateWheelQuad();
    void CreateHandMesh(const std::vector<uint16_t>& indices, size_t vertexCount);
    void UpdateHandMesh(const std::vector<OVR::Vector3f>& positions,
                        const std::vector<OVR::Vector3f>& normals);
    void Destroy();
    void CreateVAO();
    void DestroyVAO();
    static constexpr int MAX_VERTEX_ATTRIB_POINTERS = 3;
    struct VertexAttribPointer {
        GLint Index;
        GLint Size;
        GLenum Type;
        GLboolean Normalized;
        GLsizei Stride;
        const GLvoid* Pointer;
    };
    GLuint VertexBuffer;
    GLuint IndexBuffer;
    GLuint VertexArrayObject;
    int VertexCount;
    int IndexCount;
    VertexAttribPointer VertexAttribs[MAX_VERTEX_ATTRIB_POINTERS];
};

struct Program {
    static constexpr int MAX_PROGRAM_UNIFORMS = 8;
    static constexpr int MAX_PROGRAM_TEXTURES = 8;

    void Clear();
    bool Create(const char* vertexSource, const char* fragmentSource);
    void Destroy();
    GLuint Program;
    GLuint VertexShader;
    GLuint FragmentShader;
    // These will be -1 if not used by the program.
    GLint UniformLocation[MAX_PROGRAM_UNIFORMS]; // ProgramUniforms[].name
    GLint UniformBinding[MAX_PROGRAM_UNIFORMS]; // ProgramUniforms[].name
    GLint Textures[MAX_PROGRAM_TEXTURES]; // Texture%i
};

struct Framebuffer {
    void Clear();
    bool Create(
        const GLenum colorFormat,
        const int width,
        const int height,
        const int multisamples,
        const int swapChainLength,
        GLuint* colorTextures);
    void Destroy();
    void Bind(int element);
    void Unbind();
    void Resolve();
    int Width;
    int Height;
    int Multisamples;
    int SwapChainLength;
    struct Element {
        GLuint ColorTexture;
        GLuint DepthTexture;
        GLuint FrameBufferObject;
    };
    Element* Elements;
};

struct TrackedController {
    void Clear();
    bool Active;
    OVR::Posef Pose;
};

struct Scene {
    void Clear();
    void Create();
    void Destroy();
    bool IsCreated();
    void SetClearColor(const float* c);
    void SetDebugText(const char* text);
    void SetUiFocus(int focus);
    void SetUiMode(int mode);
    void SetMenuState(bool open);
    void SetUiSelection(int selected, int clicks);
    void CreateHandMesh(const std::vector<uint16_t>& indices, size_t vertexCount);
    void UpdateHandMesh(const std::vector<OVR::Vector3f>& positions,
                        const std::vector<OVR::Vector3f>& normals, bool visible);
    void CreateVAOs();
    void DestroyVAOs();
    bool CreatedScene;
    bool CreatedVAOs;
    GLuint SceneMatrices;
    Program StageProgram;
    Geometry Stage;
    Program AxesProgram;
    Geometry Axes;
    Program BoxProgram;
    Program DialProgram;
    Program HandleProgram;
    Program HandShadedProgram;
    Geometry Box;
    Geometry Cylinder;
    Geometry HandleKnob;
    Geometry HandMesh;
    bool HandVisible;
    Program CircleProgram;
    Program DebugProgram;
    Program WebProgram;
    Geometry DebugQuad;
    Geometry WheelQuad;
    GLuint DebugTexture;
    GLuint UiTexture;
    GLuint WebTexture;
    float WebTextureTransform[16];
    bool WebActive;
    bool WebReady;
    // Web page is an OpenXR quad layer under the projection layer; GL only cuts a hole.
    bool WebLayer;
    // Music panel drawn by Android's hardware canvas into a SurfaceTexture (no CPU readback).
    GLuint PanelTexture;
    float PanelTextureTransform[16];
    bool PanelReady;
    GLuint MenuTexture;
    GLuint WheelTexture;
    GLuint TouchpadTexture;
    GLuint ResetTexture;
    std::vector<uint8_t> MusicPixels;
    char DebugText[256];
    bool DebugDirty;
    bool UiDirty;
    bool MenuDirty;
    int UiFocus;
    int UiMode;
    bool MenuOpen;
    int UiSelected;
    int UiClicks;
    OVR::Posef DebugPose;
    OVR::Posef UiPose;
    OVR::Posef MenuPose;
    float ClearColor[4];
    TrackedController trackedController[4]; // left aim, left grip, right aim, right grip
    TrackedController dial;
    float DialRadius;
    float SurfaceHalfWidth;
    float SurfaceHalfLength;
    bool HandleDragging;
    bool HandleVisible;
    bool ThirdHandleVisible;
    bool ThirdHandleDragging;
    bool ResizeHandleVisible;
    bool ResizeHandleDragging;
    OVR::Vector3f HandleOffset;
    OVR::Vector3f ThirdHandleOffset;
    OVR::Vector3f ResizeHandleOffset;
    OVR::Posef HandlePose;
    bool ResetVisible;
    OVR::Posef ResetPose;
    float ResetHalfWidth;
    float ResetHalfLength;
};

struct AppRenderer {
    void Clear();
    void Create(
        GLenum format,
        int width,
        int height,
        int numMultiSamples,
        int swapChainLength,
        GLuint* colorTextures);
    void Destroy();

    struct FrameIn {
        int SwapChainIndex;
        OVR::Matrix4f View[NUM_EYES];
        OVR::Matrix4f Proj[NUM_EYES];
        bool HasStage;
        OVR::Posef StagePose;
        OVR::Vector3f StageScale;
    };

    void RenderFrame(FrameIn frameIn);

    Framebuffer framebuffer;
    Scene scene;
};
