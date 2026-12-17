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

Filename  : XrPassthrough.cpp
Content   : This sample uses the Android NativeActivity class.
Created   :
Authors   :

*************************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h> // for memset
#include <math.h>
#include <time.h>

#include <vector>
#include <algorithm>

#if defined(ANDROID)
#include <unistd.h>
#include <pthread.h>
#include <sys/prctl.h> // for prctl( PR_SET_NAME )
#include <android/log.h>
#include <android/native_window_jni.h> // for native window JNI
#include <android_native_app_glue.h>
#else
#include <thread>
#endif // defined(ANDROID)

#include <assert.h>

#include "XrPassthrough.h"
#include "XrPassthroughInput.h"
#include "XrPassthroughGl.h"
#include "NativeDialInput.h"
#include "NativeHandMesh.h"
#include "ClickwheelInput.h"
#include "TouchpadInput.h"
#include "SurfaceMode.h"
#include "MusicNavigation.h"

using namespace OVR;


#if !defined(EGL_OPENGL_ES3_BIT_KHR)
#define EGL_OPENGL_ES3_BIT_KHR 0x0040
#endif

#define OVR_LOG_TAG "XrPassthrough"

#if !defined(XR_USE_GRAPHICS_API_OPENGL_ES) && !defined(XR_USE_GRAPHICS_API_OPENGL)
#error A graphics backend must be defined!
#elif defined(XR_USE_GRAPHICS_API_OPENGL_ES) && defined(XR_USE_GRAPHICS_API_OPENGL)
#error Only one graphics backend shall be defined!
#endif

#if defined(ANDROID)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, OVR_LOG_TAG, __VA_ARGS__)
#define ALOGV(...) __android_log_print(ANDROID_LOG_VERBOSE, OVR_LOG_TAG, __VA_ARGS__)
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

static const int CPU_LEVEL = 2;
static const int GPU_LEVEL = 3;
static const int NUM_MULTI_SAMPLES = 4;

/*
================================================================================

OpenXR Utility Functions

================================================================================
*/

XrInstance instance;
void OXR_CheckErrors(XrResult result, const char* function, bool failOnError) {
    if (XR_FAILED(result)) {
        char errorBuffer[XR_MAX_RESULT_STRING_SIZE];
        xrResultToString(instance, result, errorBuffer);
        if (failOnError) {
            ALOGE("OpenXR error: %s: %s\n", function, errorBuffer);
        } else {
            ALOGV("OpenXR error: %s: %s\n", function, errorBuffer);
        }
    }
}

#define DECL_PFN(pfn) PFN_##pfn pfn = nullptr
#define INIT_PFN(pfn) OXR(xrGetInstanceProcAddr(instance, #pfn, (PFN_xrVoidFunction*)(&pfn)))

// FB_passthrough sample begin
DECL_PFN(xrCreatePassthroughFB);
DECL_PFN(xrDestroyPassthroughFB);
DECL_PFN(xrPassthroughStartFB);
DECL_PFN(xrPassthroughPauseFB);
DECL_PFN(xrCreatePassthroughLayerFB);
DECL_PFN(xrDestroyPassthroughLayerFB);
DECL_PFN(xrPassthroughLayerSetStyleFB);
DECL_PFN(xrPassthroughLayerPauseFB);
DECL_PFN(xrPassthroughLayerResumeFB);
DECL_PFN(xrCreateTriangleMeshFB);
DECL_PFN(xrDestroyTriangleMeshFB);
DECL_PFN(xrTriangleMeshGetVertexBufferFB);
DECL_PFN(xrTriangleMeshGetIndexBufferFB);
DECL_PFN(xrTriangleMeshBeginUpdateFB);
DECL_PFN(xrTriangleMeshEndUpdateFB);
DECL_PFN(xrCreateGeometryInstanceFB);
DECL_PFN(xrDestroyGeometryInstanceFB);
DECL_PFN(xrGeometryInstanceSetTransformFB);
DECL_PFN(xrCreateHandTrackerEXT);
DECL_PFN(xrDestroyHandTrackerEXT);
DECL_PFN(xrLocateHandJointsEXT);
// FB_passthrough sample end

/*
================================================================================

Egl Utility Functions

================================================================================
*/

#if defined(XR_USE_GRAPHICS_API_OPENGL_ES)
static const char* EglErrorString(const EGLint error) {
    switch (error) {
        case EGL_SUCCESS:
            return "EGL_SUCCESS";
        case EGL_NOT_INITIALIZED:
            return "EGL_NOT_INITIALIZED";
        case EGL_BAD_ACCESS:
            return "EGL_BAD_ACCESS";
        case EGL_BAD_ALLOC:
            return "EGL_BAD_ALLOC";
        case EGL_BAD_ATTRIBUTE:
            return "EGL_BAD_ATTRIBUTE";
        case EGL_BAD_CONTEXT:
            return "EGL_BAD_CONTEXT";
        case EGL_BAD_CONFIG:
            return "EGL_BAD_CONFIG";
        case EGL_BAD_CURRENT_SURFACE:
            return "EGL_BAD_CURRENT_SURFACE";
        case EGL_BAD_DISPLAY:
            return "EGL_BAD_DISPLAY";
        case EGL_BAD_SURFACE:
            return "EGL_BAD_SURFACE";
        case EGL_BAD_MATCH:
            return "EGL_BAD_MATCH";
        case EGL_BAD_PARAMETER:
            return "EGL_BAD_PARAMETER";
        case EGL_BAD_NATIVE_PIXMAP:
            return "EGL_BAD_NATIVE_PIXMAP";
        case EGL_BAD_NATIVE_WINDOW:
            return "EGL_BAD_NATIVE_WINDOW";
        case EGL_CONTEXT_LOST:
            return "EGL_CONTEXT_LOST";
        default:
            return "unknown";
    }
}

void Egl::Clear() {
    MajorVersion = 0;
    MinorVersion = 0;
    Display = 0;
    Config = 0;
    TinySurface = EGL_NO_SURFACE;
    MainSurface = EGL_NO_SURFACE;
    Context = EGL_NO_CONTEXT;
}

void Egl::CreateContext(const Egl* shareEgl) {
    if (Display != 0) {
        return;
    }

    Display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    ALOGV("        eglInitialize( Display, &MajorVersion, &MinorVersion )");
    eglInitialize(Display, &MajorVersion, &MinorVersion);
    // Do NOT use eglChooseConfig, because the Android EGL code pushes in multisample
    // flags in eglChooseConfig if the user has selected the "force 4x MSAA" option in
    // settings, and that is completely wasted for our warp target.
    const int MAX_CONFIGS = 1024;
    EGLConfig configs[MAX_CONFIGS];
    EGLint numConfigs = 0;
    if (eglGetConfigs(Display, configs, MAX_CONFIGS, &numConfigs) == EGL_FALSE) {
        ALOGE("        eglGetConfigs() failed: %s", EglErrorString(eglGetError()));
        return;
    }
    const EGLint configAttribs[] = {
        EGL_RED_SIZE,
        8,
        EGL_GREEN_SIZE,
        8,
        EGL_BLUE_SIZE,
        8,
        EGL_ALPHA_SIZE,
        8, // need alpha for the multi-pass timewarp compositor
        EGL_DEPTH_SIZE,
        0,
        EGL_STENCIL_SIZE,
        0,
        EGL_SAMPLES,
        0,
        EGL_NONE};
    Config = 0;
    for (int i = 0; i < numConfigs; i++) {
        EGLint value = 0;

        eglGetConfigAttrib(Display, configs[i], EGL_RENDERABLE_TYPE, &value);
        if ((value & EGL_OPENGL_ES3_BIT_KHR) != EGL_OPENGL_ES3_BIT_KHR) {
            continue;
        }

        // The pbuffer config also needs to be compatible with normal window rendering
        // so it can share textures with the window context.
        eglGetConfigAttrib(Display, configs[i], EGL_SURFACE_TYPE, &value);
        if ((value & (EGL_WINDOW_BIT | EGL_PBUFFER_BIT)) != (EGL_WINDOW_BIT | EGL_PBUFFER_BIT)) {
            continue;
        }

        int j = 0;
        for (; configAttribs[j] != EGL_NONE; j += 2) {
            eglGetConfigAttrib(Display, configs[i], configAttribs[j], &value);
            if (value != configAttribs[j + 1]) {
                break;
            }
        }
        if (configAttribs[j] == EGL_NONE) {
            Config = configs[i];
            break;
        }
    }
    if (Config == 0) {
        ALOGE("        eglChooseConfig() failed: %s", EglErrorString(eglGetError()));
        return;
    }
    EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ALOGV("        Context = eglCreateContext( Display, Config, EGL_NO_CONTEXT, contextAttribs )");
    Context = eglCreateContext(
        Display,
        Config,
        (shareEgl != nullptr) ? shareEgl->Context : EGL_NO_CONTEXT,
        contextAttribs);
    if (Context == EGL_NO_CONTEXT) {
        ALOGE("        eglCreateContext() failed: %s", EglErrorString(eglGetError()));
        return;
    }
    const EGLint surfaceAttribs[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    ALOGV("        TinySurface = eglCreatePbufferSurface( Display, Config, surfaceAttribs )");
    TinySurface = eglCreatePbufferSurface(Display, Config, surfaceAttribs);
    if (TinySurface == EGL_NO_SURFACE) {
        ALOGE("        eglCreatePbufferSurface() failed: %s", EglErrorString(eglGetError()));
        eglDestroyContext(Display, Context);
        Context = EGL_NO_CONTEXT;
        return;
    }
    ALOGV("        eglMakeCurrent( Display, TinySurface, TinySurface, Context )");
    if (eglMakeCurrent(Display, TinySurface, TinySurface, Context) == EGL_FALSE) {
        ALOGE("        eglMakeCurrent() failed: %s", EglErrorString(eglGetError()));
        eglDestroySurface(Display, TinySurface);
        eglDestroyContext(Display, Context);
        Context = EGL_NO_CONTEXT;
        return;
    }
}

void Egl::DestroyContext() {
    if (Display != 0) {
        ALOGE("        eglMakeCurrent( Display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT )");
        if (eglMakeCurrent(Display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT) == EGL_FALSE) {
            ALOGE("        eglMakeCurrent() failed: %s", EglErrorString(eglGetError()));
        }
    }
    if (Context != EGL_NO_CONTEXT) {
        ALOGE("        eglDestroyContext( Display, Context )");
        if (eglDestroyContext(Display, Context) == EGL_FALSE) {
            ALOGE("        eglDestroyContext() failed: %s", EglErrorString(eglGetError()));
        }
        Context = EGL_NO_CONTEXT;
    }
    if (TinySurface != EGL_NO_SURFACE) {
        ALOGE("        eglDestroySurface( Display, TinySurface )");
        if (eglDestroySurface(Display, TinySurface) == EGL_FALSE) {
            ALOGE("        eglDestroySurface() failed: %s", EglErrorString(eglGetError()));
        }
        TinySurface = EGL_NO_SURFACE;
    }
    if (Display != 0) {
        ALOGE("        eglTerminate( Display )");
        if (eglTerminate(Display) == EGL_FALSE) {
            ALOGE("        eglTerminate() failed: %s", EglErrorString(eglGetError()));
        }
        Display = 0;
    }
}

#elif defined(XR_USE_GRAPHICS_API_OPENGL)

#if defined(WIN32)
// Favor the high performance NVIDIA or AMD GPUs
extern "C" {
// http://developer.download.nvidia.com/devzone/devcenter/gamegraphics/files/OptimusRenderingPolicies.pdf
__declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
// https://gpuopen.com/learn/amdpowerxpressrequesthighperformance/
__declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 0x00000001;
}
#endif //  defined(WIN32)

void Egl::Clear() {
    hDC = 0;
    hGLRC = 0;
}

void Egl::CreateContext(const Egl*) {
    ovrGl_CreateContext_Windows(&hDC, &hGLRC);
}

void Egl::DestroyContext() {
    ovrGl_DestroyContext_Windows();
}

#endif

void App::Clear() {
#if defined(XR_USE_PLATFORM_ANDROID)
    Resumed = false;
#endif // defined(XR_USE_PLATFORM_ANDROID)
    ShouldExit = false;
    Focused = false;
    Instance = XR_NULL_HANDLE;
    Session = XR_NULL_HANDLE;
    ViewportConfig = {};
    for (int i = 0; i < NUM_EYES; i++) {
        ViewConfigurationView[i] = {};
    }
    SystemId = XR_NULL_SYSTEM_ID;
    HeadSpace = XR_NULL_HANDLE;
    LocalSpace = XR_NULL_HANDLE;
    StageSpace = XR_NULL_HANDLE;
    SessionActive = false;
    SwapInterval = 1;
    for (int i = 0; i < MaxLayerCount; i++) {
        Layers[i] = {};
    }
    LayerCount = 0;
    CpuLevel = 2;
    GpuLevel = 2;
    MainThreadTid = 0;
    RenderThreadTid = 0;
    TouchPadDownLastFrame = false;

    egl.Clear();
    appRenderer.Clear();
}

void App::HandleSessionStateChanges(XrSessionState state) {
    if (state == XR_SESSION_STATE_READY) {
        if (SessionActive) return;

        XrSessionBeginInfo sessionBeginInfo = {XR_TYPE_SESSION_BEGIN_INFO};
        sessionBeginInfo.primaryViewConfigurationType = ViewportConfig.viewConfigurationType;

        XrResult result;
        OXR(result = xrBeginSession(Session, &sessionBeginInfo));

        SessionActive = (result == XR_SUCCESS);

#if defined(XR_USE_PLATFORM_ANDROID)
        // Set session state once we have entered VR mode and have a valid session object.
        if (SessionActive) {
            XrPerfSettingsLevelEXT cpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT;
            switch (CpuLevel) {
                case 0:
                    cpuPerfLevel = XR_PERF_SETTINGS_LEVEL_POWER_SAVINGS_EXT;
                    break;
                case 1:
                    cpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_LOW_EXT;
                    break;
                case 2:
                    cpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT;
                    break;
                case 3:
                    cpuPerfLevel = XR_PERF_SETTINGS_LEVEL_BOOST_EXT;
                    break;
                default:
                    ALOGE("Invalid CPU level %d", CpuLevel);
                    break;
            }

            XrPerfSettingsLevelEXT gpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT;
            switch (GpuLevel) {
                case 0:
                    gpuPerfLevel = XR_PERF_SETTINGS_LEVEL_POWER_SAVINGS_EXT;
                    break;
                case 1:
                    gpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_LOW_EXT;
                    break;
                case 2:
                    gpuPerfLevel = XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT;
                    break;
                case 3:
                    gpuPerfLevel = XR_PERF_SETTINGS_LEVEL_BOOST_EXT;
                    break;
                default:
                    ALOGE("Invalid GPU level %d", GpuLevel);
                    break;
            }

            PFN_xrPerfSettingsSetPerformanceLevelEXT pfnPerfSettingsSetPerformanceLevelEXT = NULL;
            OXR(xrGetInstanceProcAddr(
                Instance,
                "xrPerfSettingsSetPerformanceLevelEXT",
                (PFN_xrVoidFunction*)(&pfnPerfSettingsSetPerformanceLevelEXT)));

            OXR(pfnPerfSettingsSetPerformanceLevelEXT(
                Session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, cpuPerfLevel));
            OXR(pfnPerfSettingsSetPerformanceLevelEXT(
                Session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, gpuPerfLevel));

            PFN_xrSetAndroidApplicationThreadKHR pfnSetAndroidApplicationThreadKHR = NULL;
            OXR(xrGetInstanceProcAddr(
                Instance,
                "xrSetAndroidApplicationThreadKHR",
                (PFN_xrVoidFunction*)(&pfnSetAndroidApplicationThreadKHR)));

            OXR(pfnSetAndroidApplicationThreadKHR(
                Session, XR_ANDROID_THREAD_TYPE_APPLICATION_MAIN_KHR, MainThreadTid));
            OXR(pfnSetAndroidApplicationThreadKHR(
                Session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, RenderThreadTid));
        }
#endif // defined(XR_USE_PLATFORM_ANDROID)
    } else if (state == XR_SESSION_STATE_STOPPING) {
        // The runtime may stop a session before Android delivers APP_CMD_PAUSE.
        if (SessionActive) {
            OXR(xrEndSession(Session));
            SessionActive = false;
        }
    }
}

void App::HandleXrEvents() {
    XrEventDataBuffer eventDataBuffer = {};

    // Poll for events
    for (;;) {
        XrEventDataBaseHeader* baseEventHeader = (XrEventDataBaseHeader*)(&eventDataBuffer);
        baseEventHeader->type = XR_TYPE_EVENT_DATA_BUFFER;
        baseEventHeader->next = NULL;
        XrResult r;
        OXR(r = xrPollEvent(Instance, &eventDataBuffer));
        if (r != XR_SUCCESS) {
            break;
        }


        switch (baseEventHeader->type) {
            case XR_TYPE_EVENT_DATA_EVENTS_LOST:
                ALOGV("xrPollEvent: received XR_TYPE_EVENT_DATA_EVENTS_LOST event");
                break;
            case XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING:
                ALOGV("xrPollEvent: received XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING event");
                break;
            case XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED:
                ALOGV("xrPollEvent: received XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED event");
                break;
            case XR_TYPE_EVENT_DATA_PERF_SETTINGS_EXT: {
#if defined(XR_USE_PLATFORM_ANDROID)
                const XrEventDataPerfSettingsEXT* perf_settings_event =
                    (XrEventDataPerfSettingsEXT*)(baseEventHeader);
                ALOGV(
                    "xrPollEvent: received XR_TYPE_EVENT_DATA_PERF_SETTINGS_EXT event: type %d subdomain %d : level %d -> level %d",
                    perf_settings_event->type,
                    perf_settings_event->subDomain,
                    perf_settings_event->fromLevel,
                    perf_settings_event->toLevel);
#endif // defined(XR_USE_PLATFORM_ANDROID)
            } break;
            case XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING:
                ALOGV(
                    "xrPollEvent: received XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING event");
                break;
            case XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: {
                const XrEventDataSessionStateChanged* session_state_changed_event =
                    (XrEventDataSessionStateChanged*)(baseEventHeader);
                ALOGV(
                    "xrPollEvent: received XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED: %d for session %p at time %f",
                    session_state_changed_event->state,
                    (void*)session_state_changed_event->session,
                    FromXrTime(session_state_changed_event->time));

                switch (session_state_changed_event->state) {
                    case XR_SESSION_STATE_FOCUSED:
                        Focused = true;
                        break;
                    case XR_SESSION_STATE_VISIBLE:
                        Focused = false;
                        break;
                    case XR_SESSION_STATE_READY:
                    case XR_SESSION_STATE_STOPPING:
                        HandleSessionStateChanges(session_state_changed_event->state);
                        break;
                    case XR_SESSION_STATE_EXITING:
                        ShouldExit = true;
                        break;
                    default:
                        break;
                }
            } break;
            default:
                ALOGV("xrPollEvent: Unknown event");
                break;
        }
    }
}

#if defined(XR_USE_PLATFORM_ANDROID)
/*
================================================================================

Native Activity

================================================================================
*/

/**
 * Process the next main command.
 */
static void app_handle_cmd(struct android_app* androidApp, int32_t cmd) {
    App& app = *(App*)androidApp->userData;

    switch (cmd) {
        // There is no APP_CMD_CREATE. The ANativeActivity creates the
        // application thread from onCreate(). The application thread
        // then calls android_main().
        case APP_CMD_START: {
            ALOGV("onStart()");
            ALOGV("    APP_CMD_START");
            break;
        }
        case APP_CMD_RESUME: {
            ALOGV("onResume()");
            ALOGV("    APP_CMD_RESUME");
            app.Resumed = true;
            break;
        }
        case APP_CMD_PAUSE: {
            ALOGV("onPause()");
            ALOGV("    APP_CMD_PAUSE");
            app.Resumed = false;
            break;
        }
        case APP_CMD_STOP: {
            ALOGV("onStop()");
            ALOGV("    APP_CMD_STOP");
            break;
        }
        case APP_CMD_DESTROY: {
            ALOGV("onDestroy()");
            ALOGV("    APP_CMD_DESTROY");
            app.Clear();
            break;
        }
        case APP_CMD_INIT_WINDOW: {
            ALOGV("surfaceCreated()");
            ALOGV("    APP_CMD_INIT_WINDOW");
            break;
        }
        case APP_CMD_TERM_WINDOW: {
            ALOGV("surfaceDestroyed()");
            ALOGV("    APP_CMD_TERM_WINDOW");
            break;
        }
    }
}
#endif // defined(XR_USE_PLATFORM_ANDROID)

void UpdateStageBounds(App& app) {
    XrExtent2Df stageBounds = {};

    XrResult result;
    OXR(result = xrGetReferenceSpaceBoundsRect(
            app.Session, XR_REFERENCE_SPACE_TYPE_STAGE, &stageBounds));
    if (result != XR_SUCCESS) {
        ALOGV("Stage bounds query failed: using small defaults");
        stageBounds.width = 1.0f;
        stageBounds.height = 1.0f;
    }

    app.StageBounds = Vector3f(stageBounds.width * 0.5f, 1.0f, stageBounds.height * 0.5f);
}

/**
 * This is the main entry point of a native application that is using
 * android_native_app_glue.  It runs in its own thread, with its own
 * event loop for receiving input events and doing other things.
 */
#if defined(XR_USE_PLATFORM_ANDROID)
void android_main(struct android_app* androidApp) {
#else
int main() {
#endif
#if defined(XR_USE_PLATFORM_ANDROID)
    ALOGV("----------------------------------------------------------------");
    ALOGV("android_app_entry()");
    ALOGV("    android_main()");

    JNIEnv* Env;
    (*androidApp->activity->vm).AttachCurrentThread(&Env, nullptr);
    jclass activityClass = Env->GetObjectClass(androidApp->activity->clazz);
    const jmethodID playFocusSound =
        Env->GetMethodID(activityClass, "playFocusSound", "()V");
    const jmethodID playClickSound =
        Env->GetMethodID(activityClass, "playClickSound", "()V");
    const jmethodID playSwipeSound =
        Env->GetMethodID(activityClass, "playSwipeSound", "()V");
    const jmethodID renderMusicPanel =
        Env->GetMethodID(activityClass, "renderMusicPanel", "(IIIIIIIIIIII)[I");
    const jmethodID setAppleMusicTabActive =
        Env->GetMethodID(activityClass, "setAppleMusicTabActive", "(Z)V");
    const jmethodID navigateAppleMusic =
        Env->GetMethodID(activityClass, "navigateAppleMusic", "(III)V");
    const jmethodID isMusicKitConfigured =
        Env->GetMethodID(activityClass, "isMusicKitConfigured", "()Z");
    const jmethodID navigateMusicKit =
        Env->GetMethodID(activityClass, "navigateMusicKit", "(III)V");
    const jmethodID consumeMusicKitBrowserRequest =
        Env->GetMethodID(activityClass, "consumeMusicKitBrowserRequest", "()Z");
    const jmethodID attachAppleMusicTexture =
        Env->GetMethodID(activityClass, "attachAppleMusicTexture", "(I)V");
    const jmethodID attachAppleMusicSurface =
        Env->GetMethodID(activityClass, "attachAppleMusicSurface", "(Landroid/view/Surface;)V");
    const jmethodID updateAppleMusicTexture =
        Env->GetMethodID(activityClass, "updateAppleMusicTexture", "()[F");
    const jmethodID consumeAppleMusicTabRequest =
        Env->GetMethodID(activityClass, "consumeAppleMusicTabRequest", "()I");
    const jmethodID attachMusicPanelTexture =
        Env->GetMethodID(activityClass, "attachMusicPanelTexture", "(I)V");
    const jmethodID updateMusicPanelTexture =
        Env->GetMethodID(activityClass, "updateMusicPanelTexture", "()[F");
    const jmethodID syncMusicPlayback =
        Env->GetMethodID(activityClass, "syncMusicPlayback", "(IIII)V");
    const jmethodID getMusicPosition =
        Env->GetMethodID(activityClass, "getMusicPositionPermille", "()I");
    const jmethodID isMusicPanelAnimating =
        Env->GetMethodID(activityClass, "isMusicPanelAnimating", "()Z");
    Env->DeleteLocalRef(activityClass);

    // Note that AttachCurrentThread will reset the thread name.
    prctl(PR_SET_NAME, (long)"OVR::Main", 0, 0, 0);
#endif // defined(XR_USE_PLATFORM_ANDROID)

    App app;
    app.Clear();

#if defined(XR_USE_PLATFORM_ANDROID)
    PFN_xrInitializeLoaderKHR xrInitializeLoaderKHR;
    xrGetInstanceProcAddr(
        XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&xrInitializeLoaderKHR);
    if (xrInitializeLoaderKHR != NULL) {
        XrLoaderInitInfoAndroidKHR loaderInitializeInfoAndroid = {
            XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        loaderInitializeInfoAndroid.applicationVM = androidApp->activity->vm;
        loaderInitializeInfoAndroid.applicationContext = androidApp->activity->clazz;
        xrInitializeLoaderKHR((XrLoaderInitInfoBaseHeaderKHR*)&loaderInitializeInfoAndroid);
    }
#endif // defined(XR_USE_PLATFORM_ANDROID)

    // Log available layers.
    {
        XrResult result;

        PFN_xrEnumerateApiLayerProperties xrEnumerateApiLayerProperties;
        OXR(result = xrGetInstanceProcAddr(
                XR_NULL_HANDLE,
                "xrEnumerateApiLayerProperties",
                (PFN_xrVoidFunction*)&xrEnumerateApiLayerProperties));
        if (result != XR_SUCCESS) {
            ALOGE("Failed to get xrEnumerateApiLayerProperties function pointer.");
            exit(1);
        }

        uint32_t layerCount = 0;
        OXR(xrEnumerateApiLayerProperties(0, &layerCount, NULL));
        std::vector<XrApiLayerProperties> layerProperties(
            layerCount, {XR_TYPE_API_LAYER_PROPERTIES});
        OXR(xrEnumerateApiLayerProperties(layerCount, &layerCount, layerProperties.data()));

        for (const auto& layer : layerProperties) {
            ALOGV("Found layer %s", layer.layerName);
        }
    }

    // Check that the extensions required are present.
    const char* const requiredExtensionNames[] = {
#if defined(XR_USE_GRAPHICS_API_OPENGL_ES)
        XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
#elif defined(XR_USE_GRAPHICS_API_OPENGL)
        XR_KHR_OPENGL_ENABLE_EXTENSION_NAME,
#endif
#if defined(XR_USE_PLATFORM_ANDROID)
        XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME,
        XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME,
#endif // defined(XR_USE_PLATFORM_ANDROID)
        XR_FB_PASSTHROUGH_EXTENSION_NAME,
        XR_FB_TRIANGLE_MESH_EXTENSION_NAME,
        XR_EXT_HAND_TRACKING_EXTENSION_NAME};
    const uint32_t numRequiredExtensions =
        sizeof(requiredExtensionNames) / sizeof(requiredExtensionNames[0]);
    std::vector<const char*> enabledExtensions(
        requiredExtensionNames, requiredExtensionNames + numRequiredExtensions);
    bool supportsHandMesh = false;
    bool hasHandInteraction = false;
    bool hasMicrogestures = false;
    bool supportsSurfaceSwapchain = false;

    // Check the list of required extensions against what is supported by the runtime.
    {
        uint32_t numOutputExtensions = 0;
        OXR(xrEnumerateInstanceExtensionProperties(nullptr, 0, &numOutputExtensions, nullptr));
        ALOGV("xrEnumerateInstanceExtensionProperties found %u extension(s).", numOutputExtensions);

        auto extensionProperties =
            std::vector<XrExtensionProperties>(numOutputExtensions, {XR_TYPE_EXTENSION_PROPERTIES});

        OXR(xrEnumerateInstanceExtensionProperties(
            NULL, numOutputExtensions, &numOutputExtensions, extensionProperties.data()));
        for (uint32_t i = 0; i < numOutputExtensions; i++) {
            ALOGV("Extension #%d = '%s'.", i, extensionProperties[i].extensionName);
            if (!strcmp(XR_FB_HAND_TRACKING_MESH_EXTENSION_NAME,
                        extensionProperties[i].extensionName)) supportsHandMesh = true;
            if (!strcmp(XR_EXT_HAND_INTERACTION_EXTENSION_NAME,
                        extensionProperties[i].extensionName)) hasHandInteraction = true;
            if (!strcmp(XR_META_HAND_TRACKING_MICROGESTURES_EXTENSION_NAME,
                        extensionProperties[i].extensionName)) hasMicrogestures = true;
#if defined(XR_USE_PLATFORM_ANDROID)
            if (!strcmp(XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME,
                        extensionProperties[i].extensionName)) supportsSurfaceSwapchain = true;
#endif
        }

        for (uint32_t i = 0; i < numRequiredExtensions; i++) {
            bool found = false;
            for (uint32_t j = 0; j < numOutputExtensions; j++) {
                if (!strcmp(requiredExtensionNames[i], extensionProperties[j].extensionName)) {
                    ALOGV("Found required extension %s", requiredExtensionNames[i]);
                    found = true;
                    break;
                }
            }
            if (!found) {
                ALOGE("Failed to find required extension %s", requiredExtensionNames[i]);
                exit(1);
            }
        }
    }
    if (supportsHandMesh) enabledExtensions.push_back(XR_FB_HAND_TRACKING_MESH_EXTENSION_NAME);
#if defined(XR_USE_PLATFORM_ANDROID)
    if (supportsSurfaceSwapchain)
        enabledExtensions.push_back(XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME);
#endif
    const bool supportsMicrogestures = hasHandInteraction && hasMicrogestures;
    if (supportsMicrogestures) {
        enabledExtensions.push_back(XR_EXT_HAND_INTERACTION_EXTENSION_NAME);
        enabledExtensions.push_back(XR_META_HAND_TRACKING_MICROGESTURES_EXTENSION_NAME);
    }
    ALOGE("Microgestures extension=%d hand interaction=%d",
          hasMicrogestures, hasHandInteraction);

    // Create the OpenXR instance.
    XrApplicationInfo appInfo = {};
    strcpy(appInfo.applicationName, "Virtual COMAND Native");
    appInfo.applicationVersion = 0;
    strcpy(appInfo.engineName, "Oculus Mobile Sample");
    appInfo.engineVersion = 0;
    appInfo.apiVersion = XR_API_VERSION_1_0;

    XrInstanceCreateInfo instanceCreateInfo = {XR_TYPE_INSTANCE_CREATE_INFO};
    instanceCreateInfo.createFlags = 0;
    instanceCreateInfo.applicationInfo = appInfo;
    instanceCreateInfo.enabledApiLayerCount = 0;
    instanceCreateInfo.enabledApiLayerNames = NULL;
    instanceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    instanceCreateInfo.enabledExtensionNames = enabledExtensions.data();

    XrResult initResult;
    OXR(initResult = xrCreateInstance(&instanceCreateInfo, &app.Instance));
    if (initResult != XR_SUCCESS) {
        ALOGE("Failed to create XR app.Instance: %d.", initResult);
        exit(1);
    }
    // Set the global used in macros
    instance = app.Instance;

    XrInstanceProperties instanceInfo = {XR_TYPE_INSTANCE_PROPERTIES};
    OXR(xrGetInstanceProperties(app.Instance, &instanceInfo));
    ALOGV(
        "Runtime %s: Version : %u.%u.%u",
        instanceInfo.runtimeName,
        XR_VERSION_MAJOR(instanceInfo.runtimeVersion),
        XR_VERSION_MINOR(instanceInfo.runtimeVersion),
        XR_VERSION_PATCH(instanceInfo.runtimeVersion));

    XrSystemGetInfo systemGetInfo = {XR_TYPE_SYSTEM_GET_INFO};
    systemGetInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;

    XrSystemId systemId;
    OXR(initResult = xrGetSystem(app.Instance, &systemGetInfo, &systemId));
    if (initResult != XR_SUCCESS) {
        if (initResult == XR_ERROR_FORM_FACTOR_UNAVAILABLE) {
            ALOGE(
                "Failed to get system; the specified form factor is not available. Is your headset connected?");
        } else {
            ALOGE("xrGetSystem failed, error %d", initResult);
        }
        exit(1);
    }

    XrSystemProperties systemProperties = {XR_TYPE_SYSTEM_PROPERTIES};
    OXR(xrGetSystemProperties(app.Instance, systemId, &systemProperties));

    ALOGV(
        "System Properties: Name=%s VendorId=%x",
        systemProperties.systemName,
        systemProperties.vendorId);
    ALOGV(
        "System Graphics Properties: MaxWidth=%d MaxHeight=%d MaxLayers=%d",
        systemProperties.graphicsProperties.maxSwapchainImageWidth,
        systemProperties.graphicsProperties.maxSwapchainImageHeight,
        systemProperties.graphicsProperties.maxLayerCount);
    ALOGV(
        "System Tracking Properties: OrientationTracking=%s PositionTracking=%s",
        systemProperties.trackingProperties.orientationTracking ? "True" : "False",
        systemProperties.trackingProperties.positionTracking ? "True" : "False");

    assert(MaxLayerCount <= systemProperties.graphicsProperties.maxLayerCount);

    // Get the graphics requirements.
#if defined(XR_USE_GRAPHICS_API_OPENGL_ES)
    PFN_xrGetOpenGLESGraphicsRequirementsKHR pfnGetOpenGLESGraphicsRequirementsKHR = NULL;
    OXR(xrGetInstanceProcAddr(
        app.Instance,
        "xrGetOpenGLESGraphicsRequirementsKHR",
        (PFN_xrVoidFunction*)(&pfnGetOpenGLESGraphicsRequirementsKHR)));

    XrGraphicsRequirementsOpenGLESKHR graphicsRequirements = {
        XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    OXR(pfnGetOpenGLESGraphicsRequirementsKHR(app.Instance, systemId, &graphicsRequirements));
#elif defined(XR_USE_GRAPHICS_API_OPENGL)
    PFN_xrGetOpenGLGraphicsRequirementsKHR pfnGetOpenGLGraphicsRequirementsKHR = NULL;
    OXR(xrGetInstanceProcAddr(
        app.Instance,
        "xrGetOpenGLGraphicsRequirementsKHR",
        (PFN_xrVoidFunction*)(&pfnGetOpenGLGraphicsRequirementsKHR)));

    XrGraphicsRequirementsOpenGLKHR graphicsRequirements = {
        XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_KHR};
    OXR(pfnGetOpenGLGraphicsRequirementsKHR(app.Instance, systemId, &graphicsRequirements));
#endif

    // Create the EGL Context
    app.egl.CreateContext(nullptr);

    // Check the graphics requirements.
    int eglMajor = 0;
    int eglMinor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &eglMajor);
    glGetIntegerv(GL_MINOR_VERSION, &eglMinor);
    const XrVersion eglVersion = XR_MAKE_VERSION(eglMajor, eglMinor, 0);
    if (eglVersion < graphicsRequirements.minApiVersionSupported ||
        eglVersion > graphicsRequirements.maxApiVersionSupported) {
        ALOGE("GLES version %d.%d not supported", eglMajor, eglMinor);
        exit(0);
    }

    app.CpuLevel = CPU_LEVEL;
    app.GpuLevel = GPU_LEVEL;
#if defined(ANDROID)
    app.MainThreadTid = gettid();
#else
    app.MainThreadTid = (int)std::hash<std::thread::id>{}(std::this_thread::get_id());
#endif

    app.SystemId = systemId;

    // FB_passthrough sample begin
    INIT_PFN(xrCreatePassthroughFB);
    INIT_PFN(xrDestroyPassthroughFB);
    INIT_PFN(xrPassthroughStartFB);
    INIT_PFN(xrPassthroughPauseFB);
    INIT_PFN(xrCreatePassthroughLayerFB);
    INIT_PFN(xrDestroyPassthroughLayerFB);
    INIT_PFN(xrPassthroughLayerSetStyleFB);
    INIT_PFN(xrPassthroughLayerPauseFB);
    INIT_PFN(xrPassthroughLayerResumeFB);
    INIT_PFN(xrCreateTriangleMeshFB);
    INIT_PFN(xrDestroyTriangleMeshFB);
    INIT_PFN(xrTriangleMeshGetVertexBufferFB);
    INIT_PFN(xrTriangleMeshGetIndexBufferFB);
    INIT_PFN(xrTriangleMeshBeginUpdateFB);
    INIT_PFN(xrTriangleMeshEndUpdateFB);
    INIT_PFN(xrCreateGeometryInstanceFB);
    INIT_PFN(xrDestroyGeometryInstanceFB);
    INIT_PFN(xrGeometryInstanceSetTransformFB);
    INIT_PFN(xrCreateHandTrackerEXT);
    INIT_PFN(xrDestroyHandTrackerEXT);
    INIT_PFN(xrLocateHandJointsEXT);
    PFN_xrGetHandMeshFB getHandMesh = nullptr;
    if (supportsHandMesh) {
        OXR(xrGetInstanceProcAddr(app.Instance, "xrGetHandMeshFB",
            reinterpret_cast<PFN_xrVoidFunction*>(&getHandMesh)));
    }
    // FB_passthrough sample end

    // Create the OpenXR Session.
#if defined(XR_USE_GRAPHICS_API_OPENGL_ES)
    XrGraphicsBindingOpenGLESAndroidKHR graphicsBinding = {
        XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    graphicsBinding.display = app.egl.Display;
    graphicsBinding.config = app.egl.Config;
    graphicsBinding.context = app.egl.Context;
#elif defined(XR_USE_GRAPHICS_API_OPENGL)
    XrGraphicsBindingOpenGLWin32KHR graphicsBinding = {XR_TYPE_GRAPHICS_BINDING_OPENGL_WIN32_KHR};
    graphicsBinding.hDC = app.egl.hDC;
    graphicsBinding.hGLRC = app.egl.hGLRC;
#endif

    XrSessionCreateInfo sessionCreateInfo = {XR_TYPE_SESSION_CREATE_INFO};
    sessionCreateInfo.next = &graphicsBinding;
    sessionCreateInfo.createFlags = 0;
    sessionCreateInfo.systemId = app.SystemId;

    OXR(initResult = xrCreateSession(app.Instance, &sessionCreateInfo, &app.Session));
    if (initResult != XR_SUCCESS) {
        ALOGE("Failed to create XR session: %d.", initResult);
        exit(1);
    }
    XrHandTrackerEXT rightHandTracker = XR_NULL_HANDLE;
    XrHandTrackerCreateInfoEXT handCreateInfo{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
    handCreateInfo.hand = XR_HAND_RIGHT_EXT;
    handCreateInfo.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
    OXR(xrCreateHandTrackerEXT(app.Session, &handCreateInfo, &rightHandTracker));
    XrHandTrackerEXT leftHandTracker = XR_NULL_HANDLE;
    handCreateInfo.hand = XR_HAND_LEFT_EXT;
    OXR(xrCreateHandTrackerEXT(app.Session, &handCreateInfo, &leftHandTracker));
    NativeDialInput dialInput;
    NativeHandMesh handMesh;
    ClickwheelInput clickwheel;
    TouchpadInput touchpad;
    OVR::Posef handlePoses[2] = {OVR::Posef::Identity(), OVR::Posef::Identity()};
    OVR::Posef surfacePoses[2] = {OVR::Posef::Identity(), OVR::Posef::Identity()};
    // Wheel/Pad start on the left palm; dragging the palm handle detaches
    // them into space until the palm RESET button is pressed.
    bool detached[2]{};
    bool resetArmed = true;
    PalmSurface leftPalmSurface;
    HandleManipulator handleManipulator;
    PlanePointHandle thirdHandle;
    SurfaceResizer surfaceResizer;
    HandlePlaneRig handleRigs[2];
    float handleSizes[2] = {0.038f, 0.038f};
    int uiFocus = 7;
    MusicNavigation music;
    int activePanelTab = 0; // Library / Web browser.
    constexpr int kLastPanelTab = 1;
    bool musicKitConfigured = false;
    int topTabFocus = -1;   // -1: content, 0: Library, 1: Web.
    int sidebarFocus = -1;  // -1: content, 0..2: sections, 3: Now Playing.
    bool webTextureAttached = false;
    // Must match AppleMusicBrowser.WIDTH/HEIGHT.
    constexpr int32_t kWebWidth = 1920, kWebHeight = 1056;
    XrSwapchain webSwapchain = XR_NULL_HANDLE;
    bool panelTextureAttached = false;
    SurfaceMode mode = SurfaceMode::OriginalDial;
    bool menuOpen = false;
    XrTime menuLastActivity = 0;
    bool leftPinchHeld = true;
    XrTime leftPinchReleasedSince = 0;
    int uiSelected = -1;
    int uiClicks = 0;
    int microgestureCount = 0;
    const char* lastMicrogesture = "NONE";
    if (supportsHandMesh && !handMesh.Load(rightHandTracker, getHandMesh)) {
        ALOGE("Failed to load runtime hand mesh; hand joint input remains available");
    }

    // App only supports the primary stereo view config.
    const XrViewConfigurationType supportedViewConfigType =
        XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;

    // Enumerate the viewport configurations.
    uint32_t viewportConfigTypeCount = 0;
    OXR(xrEnumerateViewConfigurations(
        app.Instance, app.SystemId, 0, &viewportConfigTypeCount, NULL));

    auto viewportConfigurationTypes = new XrViewConfigurationType[viewportConfigTypeCount];

    OXR(xrEnumerateViewConfigurations(
        app.Instance,
        app.SystemId,
        viewportConfigTypeCount,
        &viewportConfigTypeCount,
        viewportConfigurationTypes));

    ALOGV("Available Viewport Configuration Types: %d", viewportConfigTypeCount);

    for (uint32_t i = 0; i < viewportConfigTypeCount; i++) {
        const XrViewConfigurationType viewportConfigType = viewportConfigurationTypes[i];

        ALOGV(
            "Viewport configuration type %d : %s",
            viewportConfigType,
            viewportConfigType == supportedViewConfigType ? "Selected" : "");

        XrViewConfigurationProperties viewportConfig = {XR_TYPE_VIEW_CONFIGURATION_PROPERTIES};
        OXR(xrGetViewConfigurationProperties(
            app.Instance, app.SystemId, viewportConfigType, &viewportConfig));
        ALOGV(
            "FovMutable=%s ConfigurationType %d",
            viewportConfig.fovMutable ? "true" : "false",
            viewportConfig.viewConfigurationType);

        uint32_t viewCount;
        OXR(xrEnumerateViewConfigurationViews(
            app.Instance, app.SystemId, viewportConfigType, 0, &viewCount, NULL));

        if (viewCount > 0) {
            auto elements = new XrViewConfigurationView[viewCount];

            for (uint32_t e = 0; e < viewCount; e++) {
                elements[e].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
                elements[e].next = NULL;
            }

            OXR(xrEnumerateViewConfigurationViews(
                app.Instance, app.SystemId, viewportConfigType, viewCount, &viewCount, elements));

            // Log the view config info for each view type for debugging purposes.
            for (uint32_t e = 0; e < viewCount; e++) {
                const XrViewConfigurationView* element = &elements[e];
                (void)element;

                ALOGV(
                    "Viewport [%d]: Recommended Width=%d Height=%d SampleCount=%d",
                    e,
                    element->recommendedImageRectWidth,
                    element->recommendedImageRectHeight,
                    element->recommendedSwapchainSampleCount);

                ALOGV(
                    "Viewport [%d]: Max Width=%d Height=%d SampleCount=%d",
                    e,
                    element->maxImageRectWidth,
                    element->maxImageRectHeight,
                    element->maxSwapchainSampleCount);
            }

            // Cache the view config properties for the selected config type.
            if (viewportConfigType == supportedViewConfigType) {
                assert(viewCount == NUM_EYES);
                for (uint32_t e = 0; e < viewCount; e++) {
                    app.ViewConfigurationView[e] = elements[e];
                }
            }

            delete[] elements;
        } else {
            ALOGE("Empty viewport configuration type: %d", viewCount);
        }
    }

    delete[] viewportConfigurationTypes;

    // Get the viewport configuration info for the chosen viewport configuration type.
    app.ViewportConfig.type = XR_TYPE_VIEW_CONFIGURATION_PROPERTIES;

    OXR(xrGetViewConfigurationProperties(
        app.Instance, app.SystemId, supportedViewConfigType, &app.ViewportConfig));

    bool stageSupported = false;

    uint32_t numOutputSpaces = 0;
    OXR(xrEnumerateReferenceSpaces(app.Session, 0, &numOutputSpaces, NULL));

    auto referenceSpaces = new XrReferenceSpaceType[numOutputSpaces];

    OXR(xrEnumerateReferenceSpaces(
        app.Session, numOutputSpaces, &numOutputSpaces, referenceSpaces));

    for (uint32_t i = 0; i < numOutputSpaces; i++) {
        if (referenceSpaces[i] == XR_REFERENCE_SPACE_TYPE_STAGE) {
            stageSupported = true;
            break;
        }
    }

    delete[] referenceSpaces;

    // Create a space to the first path
    XrReferenceSpaceCreateInfo spaceCreateInfo = {XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    spaceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    spaceCreateInfo.poseInReferenceSpace.orientation.w = 1.0f;
    OXR(xrCreateReferenceSpace(app.Session, &spaceCreateInfo, &app.HeadSpace));

    spaceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    OXR(xrCreateReferenceSpace(app.Session, &spaceCreateInfo, &app.LocalSpace));

    if (stageSupported) {
        spaceCreateInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
        spaceCreateInfo.poseInReferenceSpace.position.y = 0.0f;
        OXR(xrCreateReferenceSpace(app.Session, &spaceCreateInfo, &app.StageSpace));
        ALOGV("Created stage space");
    }

    XrView projections[NUM_EYES];
    for (int eye = 0; eye < NUM_EYES; eye++) {
        projections[eye] = XrView{XR_TYPE_VIEW};
    }

    GLenum format = GL_SRGB8_ALPHA8;
    int width = app.ViewConfigurationView[0].recommendedImageRectWidth;
    int height = app.ViewConfigurationView[0].recommendedImageRectHeight;

    XrSwapchainCreateInfo swapChainCreateInfo = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
    swapChainCreateInfo.usageFlags =
        XR_SWAPCHAIN_USAGE_SAMPLED_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    swapChainCreateInfo.format = format;
    swapChainCreateInfo.sampleCount = 1;
    swapChainCreateInfo.width = width;
    swapChainCreateInfo.height = height;
    swapChainCreateInfo.faceCount = 1;
    swapChainCreateInfo.arraySize = 2;
    swapChainCreateInfo.mipCount = 1;

    // Create the swapchain.
    OXR(xrCreateSwapchain(app.Session, &swapChainCreateInfo, &app.ColorSwapChain));
    OXR(xrEnumerateSwapchainImages(app.ColorSwapChain, 0, &app.SwapChainLength, nullptr));
#if defined(XR_USE_GRAPHICS_API_OPENGL_ES)
    auto images = new XrSwapchainImageOpenGLESKHR[app.SwapChainLength];
    // Populate the swapchain image array.
    for (uint32_t i = 0; i < app.SwapChainLength; i++) {
        images[i] = {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR};
    }
#elif defined(XR_USE_GRAPHICS_API_OPENGL)
    auto images = new XrSwapchainImageOpenGLKHR[app.SwapChainLength];
    // Populate the swapchain image array.
    for (uint32_t i = 0; i < app.SwapChainLength; i++) {
        images[i] = {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_KHR};
    }
#endif

    OXR(xrEnumerateSwapchainImages(
        app.ColorSwapChain,
        app.SwapChainLength,
        &app.SwapChainLength,
        (XrSwapchainImageBaseHeader*)images));

    auto colorTextures = new GLuint[app.SwapChainLength];
    for (uint32_t i = 0; i < app.SwapChainLength; i++) {
        colorTextures[i] = GLuint(images[i].image);
    }

    app.appRenderer.Create(
        format, width, height, NUM_MULTI_SAMPLES, app.SwapChainLength, colorTextures);

    delete[] images;
    delete[] colorTextures;

    AppInput_init(app, supportsMicrogestures);

    // FB_passthrough sample begin
    // Create passthrough objects
    XrPassthroughFB passthrough = XR_NULL_HANDLE;
    XrPassthroughLayerFB passthroughLayer = XR_NULL_HANDLE;
    XrPassthroughLayerFB reconPassthroughLayer = XR_NULL_HANDLE;
    XrPassthroughLayerFB geomPassthroughLayer = XR_NULL_HANDLE;
    XrGeometryInstanceFB geomInstance = XR_NULL_HANDLE;
    {
        XrPassthroughCreateInfoFB ptci = {XR_TYPE_PASSTHROUGH_CREATE_INFO_FB};
        XrResult result;
        OXR(result = xrCreatePassthroughFB(app.Session, &ptci, &passthrough));

        if (XR_SUCCEEDED(result)) {
            XrPassthroughLayerCreateInfoFB plci = {XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB};
            plci.passthrough = passthrough;
            plci.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
            OXR(xrCreatePassthroughLayerFB(app.Session, &plci, &reconPassthroughLayer));
        }

        if (XR_SUCCEEDED(result)) {
            XrPassthroughLayerCreateInfoFB plci = {XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB};
            plci.passthrough = passthrough;
            plci.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_PROJECTED_FB;
            OXR(xrCreatePassthroughLayerFB(app.Session, &plci, &geomPassthroughLayer));

            const XrVector3f verts[] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
            const uint32_t indexes[] = {0, 1, 2, 2, 1, 3};
            XrTriangleMeshCreateInfoFB tmci = {XR_TYPE_TRIANGLE_MESH_CREATE_INFO_FB};
            tmci.vertexCount = 4;
            tmci.vertexBuffer = &verts[0];
            tmci.triangleCount = 2;
            tmci.indexBuffer = &indexes[0];

            XrTriangleMeshFB mesh = XR_NULL_HANDLE;
            OXR(xrCreateTriangleMeshFB(app.Session, &tmci, &mesh));

            XrGeometryInstanceCreateInfoFB gici = {XR_TYPE_GEOMETRY_INSTANCE_CREATE_INFO_FB};
            gici.layer = geomPassthroughLayer;
            gici.mesh = mesh;
            gici.baseSpace = app.LocalSpace;
            gici.pose.orientation.w = 1.0f;
            gici.scale = {1.0f, 1.0f, 1.0f};
            OXR(xrCreateGeometryInstanceFB(app.Session, &gici, &geomInstance));
        }
    }
    // FB_passthrough sample end

#if defined(XR_USE_PLATFORM_ANDROID)
    androidApp->userData = &app;
    androidApp->onAppCmd = app_handle_cmd;
#endif // defined(XR_USE_PLATFORM_ANDROID)

    bool stageBoundsDirty = true;

    int frameCount = -1;
    int framesCyclePaused = 0;
    bool cyclePaused = false;

    constexpr int framesPerMode = 400;

    enum Mode {
        Mode_Passthrough_Basic = 0,
        Mode_Passthrough_DynamicRamp = 1,
        Mode_Passthrough_GreenRampYellowEdges = 2,
        Mode_Passthrough_Masked = 3,
        Mode_Passthrough_ProjQuad = 4,
        Mode_Passthrough_Stopped = 5,
        Mode_NumModes = 6
    };

    float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Mode prevMode = Mode_Passthrough_Stopped;

#if defined(XR_USE_PLATFORM_ANDROID)
    while (androidApp->destroyRequested == 0)
#else
    while (true)
#endif
    {
        frameCount++;

#if defined(XR_USE_PLATFORM_ANDROID)
        // Read all pending events.
        for (;;) {
            int events;
            struct android_poll_source* source;
            // If the timeout is zero, returns immediately without blocking.
            // If the timeout is negative, waits indefinitely until an event appears.
            const int timeoutMilliseconds = (app.Resumed == false && app.SessionActive == false &&
                                             androidApp->destroyRequested == 0)
                ? -1
                : 0;
            if (ALooper_pollOnce(timeoutMilliseconds, NULL, &events, (void**)&source) < 0) {
                break;
            }

            // Process this event.
            if (source != NULL) {
                source->process(androidApp, source);
            }
        }
#elif defined(XR_USE_PLATFORM_WIN32)
        MSG msg;
        while (::PeekMessage(&msg, NULL, 0, 0, PM_REMOVE) > 0) {
            if (msg.message == WM_QUIT) {
                app.ShouldExit = true;
            } else {
                ::TranslateMessage(&msg);
                ::DispatchMessage(&msg);
            }
        }
#endif // defined(XR_USE_PLATFORM_ANDROID)

        app.HandleXrEvents();

        if (app.ShouldExit) {
            break;
        }

        if (app.SessionActive == false) {
            thirdHandle.Reset();
            frameCount = -1;
            framesCyclePaused = 0;
            continue;
        }

        AppInput_syncActions(app);

        if (cyclePaused) {
            clearColor[0] = 0.3f;
            framesCyclePaused++;
        } else {
            clearColor[0] = 0.035f;
        }
        app.appRenderer.scene.SetClearColor(clearColor);

        // Create the scene if not yet created.
        // The scene is created here to be able to show a loading icon.
        if (!app.appRenderer.scene.IsCreated()) {
            // Create the scene.
            app.appRenderer.scene.Create();
#if defined(XR_USE_PLATFORM_ANDROID)
            if (supportsSurfaceSwapchain && attachAppleMusicSurface && !webTextureAttached) {
                PFN_xrCreateSwapchainAndroidSurfaceKHR createSurfaceSwapchain = nullptr;
                OXR(xrGetInstanceProcAddr(app.Instance, "xrCreateSwapchainAndroidSurfaceKHR",
                    (PFN_xrVoidFunction*)(&createSurfaceSwapchain)));
                XrSwapchainCreateInfo info = {XR_TYPE_SWAPCHAIN_CREATE_INFO};
                info.usageFlags = XR_SWAPCHAIN_USAGE_SAMPLED_BIT |
                                  XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
                info.sampleCount = 1;
                info.width = kWebWidth;
                info.height = kWebHeight;
                info.faceCount = 1;
                info.arraySize = 1;
                info.mipCount = 1;
                jobject webSurface = nullptr;
                if (createSurfaceSwapchain && XR_SUCCEEDED(createSurfaceSwapchain(
                        app.Session, &info, &webSwapchain, &webSurface)) && webSurface) {
                    Env->CallVoidMethod(androidApp->activity->clazz,
                        attachAppleMusicSurface, webSurface);
                    if (Env->ExceptionCheck()) {
                        Env->ExceptionDescribe(); Env->ExceptionClear();
                        OXR(xrDestroySwapchain(webSwapchain));
                        webSwapchain = XR_NULL_HANDLE;
                    } else webTextureAttached = true;
                } else webSwapchain = XR_NULL_HANDLE;
                app.appRenderer.scene.WebLayer = webSwapchain != XR_NULL_HANDLE;
            }
            if (!webTextureAttached && attachAppleMusicTexture &&
                app.appRenderer.scene.WebTexture != 0) {
                Env->CallVoidMethod(androidApp->activity->clazz,
                    attachAppleMusicTexture, static_cast<jint>(app.appRenderer.scene.WebTexture));
                webTextureAttached = !Env->ExceptionCheck();
                if (Env->ExceptionCheck()) { Env->ExceptionDescribe(); Env->ExceptionClear(); }
            }
            if (attachMusicPanelTexture && app.appRenderer.scene.PanelTexture != 0) {
                Env->CallVoidMethod(androidApp->activity->clazz, attachMusicPanelTexture,
                    static_cast<jint>(app.appRenderer.scene.PanelTexture));
                panelTextureAttached = !Env->ExceptionCheck();
                if (Env->ExceptionCheck()) { Env->ExceptionDescribe(); Env->ExceptionClear(); }
            }
#endif
            if (handMesh.loaded) {
                app.appRenderer.scene.CreateHandMesh(handMesh.indices, handMesh.positions.size());
            }
        }

        if (stageBoundsDirty) {
            UpdateStageBounds(app);
            stageBoundsDirty = false;
        }

        // NOTE: OpenXR does not use the concept of frame indices. Instead,
        // XrWaitFrame returns the predicted display time.
        XrFrameWaitInfo waitFrameInfo = {XR_TYPE_FRAME_WAIT_INFO};

        XrFrameState frameState = {XR_TYPE_FRAME_STATE};

        OXR(xrWaitFrame(app.Session, &waitFrameInfo, &frameState));

        // Get the HMD pose, predicted for the middle of the time period during which
        // the new eye images will be displayed. The number of frames predicted ahead
        // depends on the pipeline depth of the engine and the synthesis rate.
        // The better the prediction, the less black will be pulled in at the edges.
        XrFrameBeginInfo beginFrameDesc = {XR_TYPE_FRAME_BEGIN_INFO};
        OXR(xrBeginFrame(app.Session, &beginFrameDesc));

        XrSpaceLocation headLocation{XR_TYPE_SPACE_LOCATION};
        OXR(xrLocateSpace(app.HeadSpace, app.LocalSpace,
                          frameState.predictedDisplayTime, &headLocation));
        const XrPosef xfLocalFromHead = headLocation.pose;
        const OVR::Posef headPose = OvrFromXr(headLocation.pose);
        // 3DoF-fixed panels: they follow head position but keep the local space's
        // orientation (forward after the last recenter), so turning the head looks around them.
        app.appRenderer.scene.UiPose = OVR::Posef(OVR::Quatf::Identity(),
            headPose.Translation + OVR::Vector3f(0, 0, -kPanelDistance));
        app.appRenderer.scene.DebugPose = OVR::Posef(OVR::Quatf::Identity(),
            headPose.Translation + OVR::Vector3f(0, 0.55f, -1.2f));

        XrHandJointLocationEXT leftJoints[XR_HAND_JOINT_COUNT_EXT]{};
        XrHandJointLocationsEXT leftHand{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
        leftHand.jointCount = XR_HAND_JOINT_COUNT_EXT;
        leftHand.jointLocations = leftJoints;
        if (leftHandTracker != XR_NULL_HANDLE) {
            XrHandJointsLocateInfoEXT locate{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
            locate.baseSpace = app.LocalSpace;
            locate.time = frameState.predictedDisplayTime;
            if (XR_FAILED(xrLocateHandJointsEXT(leftHandTracker, &locate, &leftHand)))
                leftHand.isActive = XR_FALSE;
        }
        leftPalmSurface.Update(leftHand, headPose.Translation);
        const bool leftPalmFacing = LeftPalmFacesHead(
            leftHand, headPose.Translation,
            headPose.Rotation.Rotate(OVR::Vector3f(0, 0, -1)));
        if (menuOpen && (!leftPalmFacing ||
            frameState.predictedDisplayTime - menuLastActivity > 1000000000LL)) {
            menuOpen = false;
            ALOGE("Hand mode menu auto-hide");
            handleManipulator.Reset();
            thirdHandle.Reset();
            surfaceResizer.Reset();
            clickwheel.Reset();
            touchpad.Reset();
        }
        constexpr XrHandJointEXT leftThumbId = XR_HAND_JOINT_THUMB_TIP_EXT;
        constexpr XrHandJointEXT leftIndexId = XR_HAND_JOINT_INDEX_TIP_EXT;
        const bool leftPinchValid = leftHand.isActive &&
            (leftJoints[leftThumbId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
            (leftJoints[leftIndexId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
        if (leftPalmFacing && leftPinchValid) {
            const OVR::Vector3f thumb = OvrFromXr(leftJoints[leftThumbId].pose.position);
            const OVR::Vector3f index = OvrFromXr(leftJoints[leftIndexId].pose.position);
            const float distance = (thumb - index).Length();
            if (distance > 0.040f) {
                if (!leftPinchReleasedSince)
                    leftPinchReleasedSince = frameState.predictedDisplayTime;
                if (frameState.predictedDisplayTime - leftPinchReleasedSince > 120000000LL)
                    leftPinchHeld = false;
            } else if (distance < 0.022f) {
                leftPinchReleasedSince = 0;
            } else {
                leftPinchReleasedSince = 0;
            }
            if (!leftPinchHeld && distance < 0.022f) {
                leftPinchHeld = true;
                if (menuOpen) {
                    mode = static_cast<SurfaceMode>(
                        (static_cast<int>(mode) + 1) % kSurfaceModeCount);
                    ALOGE("Mode selected %d", static_cast<int>(mode));
                } else {
                    menuOpen = true;
                    ALOGE("Hand mode menu open");
                }
                menuLastActivity = frameState.predictedDisplayTime;
                handleManipulator.Reset();
                thirdHandle.Reset();
                surfaceResizer.Reset();
                clickwheel.Reset();
                touchpad.Reset();
            }
        } else if (!leftPinchValid || !leftPalmFacing) {
            leftPinchHeld = true;
            leftPinchReleasedSince = 0;
        }
        if (menuOpen) {
            constexpr float menuHalfHeight = 0.0595f;
            const OVR::Vector3f palmNormal = leftPalmSurface.pose.Rotation.Rotate(
                OVR::Vector3f(0, 1, 0));
            const OVR::Vector3f menuCenter = leftPalmSurface.pose.Translation +
                OVR::Vector3f(0, 1, 0) *
                    (leftPalmSurface.halfLength + menuHalfHeight + 0.025f) +
                palmNormal * 0.020f;
            const OVR::Vector3f toHead = headPose.Translation - menuCenter;
            app.appRenderer.scene.MenuPose = OVR::Posef(
                OVR::Quatf::LookRotation(-toHead.Normalized(), OVR::Vector3f(0, 1, 0)),
                menuCenter);
        }

        const int family = mode == SurfaceMode::Wheel ? 0 :
            mode == SurfaceMode::Pad ? 1 : -1;

        XrHandJointLocationEXT rightJoints[XR_HAND_JOINT_COUNT_EXT]{};
        XrHandJointLocationsEXT rightHand{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
        rightHand.jointCount = XR_HAND_JOINT_COUNT_EXT;
        rightHand.jointLocations = rightJoints;
        if (rightHandTracker != XR_NULL_HANDLE) {
            XrHandJointsLocateInfoEXT locate{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
            locate.baseSpace = app.LocalSpace;
            locate.time = frameState.predictedDisplayTime;
            if (XR_FAILED(xrLocateHandJointsEXT(rightHandTracker, &locate, &rightHand)))
                rightHand.isActive = XR_FALSE;
        }

        const bool palmAttached = family >= 0 && !detached[family];
        const float palmRadius = std::min(leftPalmSurface.halfWidth,
                                           leftPalmSurface.halfLength);
        const float palmSurfaceRadius = std::min(palmRadius * 1.40f, 0.075f);
        OVR::Posef palmControlPose = leftPalmSurface.pose;
        palmControlPose.Translation += palmControlPose.Rotation.Rotate(
            OVR::Vector3f(0, 0.005f, 0));
        const OVR::Vector3f palmHandleLocal(0, 0, -palmSurfaceRadius);
        HandlePlaneRig* rig = family >= 0 ? &handleRigs[family] : nullptr;
        const bool wasMoving = handleManipulator.dragging;
        const bool wasSizing = surfaceResizer.dragging;
        const bool wasThird = thirdHandle.dragging;
        if (!menuOpen && palmAttached && leftPalmSurface.tracked) {
            // Pinching the palm handle detaches the surface at its current
            // pose and size; the drag continues through the space rig below.
            OVR::Posef root = palmControlPose;
            if (handleManipulator.Update(rightHand, root, palmHandleLocal)) {
                detached[family] = true;
                handlePoses[family] = surfacePoses[family] = root;
                handleSizes[family] = palmSurfaceRadius;
                *rig = HandlePlaneRig::FromPalm(palmSurfaceRadius);
                clickwheel.Reset();
                touchpad.Reset();
                ALOGE("Surface %d detached from left palm", family);
            }
        } else if (!menuOpen && family >= 0 && detached[family]) {
            const OVR::Vector3f handleOffset = rig->masterLocal;
            if (handleManipulator.dragging) {
                handleManipulator.Update(rightHand, handlePoses[family], handleOffset);
            } else if (thirdHandle.dragging) {
                thirdHandle.Update(rightHand, handlePoses[family], rig->SlaveLocal());
            } else if (surfaceResizer.dragging) {
                surfaceResizer.Update(rightHand, handlePoses[family],
                                      rig->sizeLocal);
            } else if (surfaceResizer.Update(
                    rightHand, handlePoses[family],
                    rig->sizeLocal)) {
            } else if (thirdHandle.Update(
                    rightHand, handlePoses[family], rig->SlaveLocal())) {
            } else {
                handleManipulator.Update(rightHand, handlePoses[family], handleOffset);
            }
            if (wasMoving && !handleManipulator.dragging) {
                rig->masterTouched = true;
            }
            if (surfaceResizer.dragging || wasSizing) {
                rig->SetSizeFromTip(handlePoses[family], surfaceResizer.tip);
            }
            if (thirdHandle.dragging || wasThird) {
                rig->SetSlaveFromTip(handlePoses[family], thirdHandle.tip);
            }
            const bool releasedHandle =
                (wasMoving && !handleManipulator.dragging) ||
                (wasSizing && !surfaceResizer.dragging) ||
                (wasThird && !thirdHandle.dragging);
            rig->Fit(handlePoses[family], surfacePoses[family], handleSizes[family]);
            rig->SnapSlaveToOutline(handlePoses[family], surfacePoses[family],
                                    handleSizes[family], mode == SurfaceMode::Pad);
            if (releasedHandle && rig->fitted)
                ALOGE("Three-point surface fitted for handle %d", family);
            else if (releasedHandle && rig->Count() == 3 && !rig->fitted)
                ALOGE("Three-point fit rejected: points too close or collinear");
        } else {
            handleManipulator.Reset();
            thirdHandle.Reset();
            surfaceResizer.Reset();
        }

        // RESET button on the left palm returns a detached surface to the hand.
        // In Dial 5 it hides the placed dial so a flat hand can place it again.
        constexpr float resetHalfWidth = 0.022f, resetHalfLength = 0.011f;
        const bool dialResetVisible = mode == SurfaceMode::OriginalDial && !menuOpen &&
            dialInput.placed && leftPalmSurface.tracked;
        const bool resetVisible = dialResetVisible ||
            (!menuOpen && family >= 0 && detached[family] &&
            leftPalmSurface.tracked && !handleManipulator.dragging &&
            !thirdHandle.dragging && !surfaceResizer.dragging);
        OVR::Posef resetPose = leftPalmSurface.pose;
        resetPose.Translation += resetPose.Rotation.Rotate(OVR::Vector3f(0, 0.004f, 0));
        {
            constexpr XrHandJointEXT tipId = XR_HAND_JOINT_INDEX_TIP_EXT;
            bool pressed = false, away = true;
            if (leftPalmSurface.tracked && rightHand.isActive &&
                (rightJoints[tipId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
                const OVR::Vector3f local = OVR::Matrix4f(resetPose).Inverted().Transform(
                    OvrFromXr(rightJoints[tipId].pose.position));
                const float tipRadius = std::clamp(rightJoints[tipId].radius, 0.003f, 0.015f);
                const bool over = std::fabs(local.x) <= resetHalfWidth + 0.004f &&
                    std::fabs(local.z) <= resetHalfLength + 0.004f;
                pressed = resetVisible && over && local.y <= tipRadius + 0.008f && local.y >= -0.040f;
                away = !over || local.y > tipRadius + 0.020f;
            }
            if (pressed && resetArmed && dialResetVisible) {
                resetArmed = false;
                dialInput.RequestPlacement();
                ++uiClicks;
                ALOGE("Dial 5 reset: waiting for a new flat-hand placement");
            } else if (pressed && resetArmed) {
                detached[family] = false;
                resetArmed = false;
                clickwheel.Reset();
                touchpad.Reset();
                ++uiClicks;
                ALOGE("Surface %d reset to left palm", family);
            } else if (away) {
                resetArmed = true;
            }
        }

        const bool attached = family >= 0 && !detached[family];
        const float activeRadius = family < 0 ? palmRadius :
            attached ? palmSurfaceRadius : handleSizes[family];
        const bool controlAvailable = family >= 0 &&
            (attached ? leftPalmSurface.tracked : true);
        const OVR::Posef controlPose = family < 0 ? OVR::Posef::Identity() :
            attached ? palmControlPose : surfacePoses[family];
        // After RESET, wait for the finger to lift so it cannot also tap the
        // surface that just returned under it.
        const bool canInteract = !menuOpen && controlAvailable && resetArmed &&
            !handleManipulator.dragging && !thirdHandle.dragging &&
            !surfaceResizer.dragging;
        const int planePoints = rig ? rig->Count() : 0;
        const char* planeStatus = attached ? "PALM" :
            rig && rig->fitted ? "FITTED" : "WAIT";

        const int focusBeforeInput = uiFocus;
        const int clicksBeforeInput = uiClicks;
        const int musicAlbumBefore = music.activeAlbum;
        const int musicTrackBefore = music.selectedTrack;
        const int musicProgressBefore = music.progress;
        const bool musicPlayingBefore = music.playing;
        bool musicFocusChanged = false;
        bool musicSectionChanged = false;
        bool musicUiChanged = false;
#if defined(XR_USE_PLATFORM_ANDROID)
        if (!musicKitConfigured && isMusicKitConfigured &&
            Env->CallBooleanMethod(androidApp->activity->clazz, isMusicKitConfigured)) {
            musicKitConfigured = true;
            musicUiChanged = true;
        }
        if (activePanelTab == 0 && consumeMusicKitBrowserRequest &&
            Env->CallBooleanMethod(androidApp->activity->clazz, consumeMusicKitBrowserRequest) &&
            kLastPanelTab >= 1) {
            activePanelTab = 1;
            if (setAppleMusicTabActive) Env->CallVoidMethod(
                androidApp->activity->clazz, setAppleMusicTabActive, JNI_TRUE);
            musicUiChanged = true;
        }
        if (consumeAppleMusicTabRequest) {
            const int requested = Env->CallIntMethod(
                androidApp->activity->clazz, consumeAppleMusicTabRequest);
            if (requested >= 0 && requested <= kLastPanelTab && requested != activePanelTab) {
                activePanelTab = requested;
                topTabFocus = requested == 0 ? 0 : -1;
                if (setAppleMusicTabActive) Env->CallVoidMethod(
                    androidApp->activity->clazz, setAppleMusicTabActive,
                    requested == 1 ? JNI_TRUE : JNI_FALSE);
                musicUiChanged = true;
            }
        }
#endif
        auto musicDpad = [&](int horizontal, int vertical) {
            if (topTabFocus >= 0) {
                const int before = topTabFocus;
                if (horizontal) topTabFocus = std::clamp(topTabFocus + horizontal, 0, kLastPanelTab);
                if (vertical > 0) { topTabFocus = -1; sidebarFocus = 0; }
                return before != topTabFocus || sidebarFocus == 0;
            }
            if (sidebarFocus >= 0) {
                const int before = sidebarFocus;
                if (vertical) sidebarFocus = std::clamp(sidebarFocus + vertical, 0, 3);
                if (horizontal > 0) {
                    const int target = sidebarFocus;
                    sidebarFocus = -1;
                    music.OpenSection(target);
                    return true;
                }
                if (horizontal < 0) {
                    sidebarFocus = -1; topTabFocus = 0; return true;
                }
                return before != sidebarFocus;
            }
            if (music.section == 3) {
                if (vertical < 0) { sidebarFocus = 2; return true; }
                return horizontal ? music.SkipTrack(horizontal) : false;
            }
            if (horizontal < 0 && music.focus == 0) {
                sidebarFocus = music.section; return true;
            }
            if (music.section != 3 && music.OnTracks() && vertical)
                return music.MoveFocus(vertical);
            if (music.section != 3 && music.level == 0 && horizontal)
                return music.MoveFocus(horizontal);
            if (vertical < 0) { topTabFocus = 0; return true; }
            if (vertical > 0) return music.OpenSection(3);
            return false;
        };
        auto musicTabOrder = [&](int steps) {
            bool changed = false;
            const int direction = steps > 0 ? 1 : -1;
            for (int i = 0; i < std::abs(steps); ++i) {
                if (topTabFocus >= 0) {
                    if (direction > 0 && topTabFocus == kLastPanelTab) {
                        topTabFocus = -1; sidebarFocus = 0;
                    }
                    else topTabFocus = std::clamp(topTabFocus + direction, 0, kLastPanelTab);
                    changed = true;
                } else if (sidebarFocus >= 0) {
                    if (direction < 0 && sidebarFocus == 0) {
                        sidebarFocus = -1; topTabFocus = kLastPanelTab;
                    } else if (direction > 0 && sidebarFocus == 3) {
                        sidebarFocus = -1;
                    } else sidebarFocus = std::clamp(sidebarFocus + direction, 0, 3);
                    changed = true;
                } else if (music.section == 3) {
                    changed |= music.MoveFocus(direction);
                } else if (direction < 0 && music.focus == 0) {
                    sidebarFocus = 3;
                    changed = true;
                } else changed |= music.MoveFocus(direction);
            }
            return changed;
        };
        auto selectPanel = [&]() {
            if (activePanelTab == 1) {
#if defined(XR_USE_PLATFORM_ANDROID)
                if (navigateAppleMusic) Env->CallVoidMethod(
                    androidApp->activity->clazz, navigateAppleMusic, 2, 0, 0);
#endif
                return true;
            }
            if (musicKitConfigured) {
#if defined(XR_USE_PLATFORM_ANDROID)
                if (navigateMusicKit) Env->CallVoidMethod(
                    androidApp->activity->clazz, navigateMusicKit, 2, 0, 0);
#endif
                return true;
            }
            if (topTabFocus >= 0) {
                if (topTabFocus != activePanelTab) {
                    activePanelTab = topTabFocus;
                    topTabFocus = -1;
#if defined(XR_USE_PLATFORM_ANDROID)
                    if (setAppleMusicTabActive) Env->CallVoidMethod(
                        androidApp->activity->clazz, setAppleMusicTabActive,
                        activePanelTab == 1 ? JNI_TRUE : JNI_FALSE);
#endif
                } else topTabFocus = -1;
                return true;
            }
            if (sidebarFocus >= 0) {
                const int target = sidebarFocus;
                sidebarFocus = -1;
                music.OpenSection(target);
                return true;
            }
            return music.Select();
        };
        // Shared by Wheel and Dial 5: turn steps walk the linear focus order,
        // multi-finger swipes jump between regions and a tap selects.
        auto wheelNavigate = [&](int scrollSteps, int horizontalSteps,
                                 int verticalSteps, bool tapped) {
            if (activePanelTab == 1) {
#if defined(XR_USE_PLATFORM_ANDROID)
                if (navigateAppleMusic && scrollSteps)
                    Env->CallVoidMethod(androidApp->activity->clazz,
                        navigateAppleMusic, 0, scrollSteps, 0);
                if (navigateAppleMusic && (horizontalSteps || verticalSteps))
                    Env->CallVoidMethod(androidApp->activity->clazz,
                        navigateAppleMusic, 1, horizontalSteps, -verticalSteps);
#endif
                musicFocusChanged |= scrollSteps != 0;
                musicSectionChanged |= horizontalSteps != 0 || verticalSteps != 0;
            } else if (musicKitConfigured) {
#if defined(XR_USE_PLATFORM_ANDROID)
                if (navigateMusicKit && scrollSteps)
                    Env->CallVoidMethod(androidApp->activity->clazz,
                        navigateMusicKit, 0, scrollSteps, 0);
                if (navigateMusicKit && (horizontalSteps || verticalSteps))
                    Env->CallVoidMethod(androidApp->activity->clazz,
                        navigateMusicKit, 3, horizontalSteps, -verticalSteps);
#endif
                musicFocusChanged |= scrollSteps != 0;
                musicSectionChanged |= horizontalSteps != 0 || verticalSteps != 0;
            } else {
                if (scrollSteps)
                    musicFocusChanged |= musicTabOrder(scrollSteps);
                if (horizontalSteps || verticalSteps)
                    musicSectionChanged |= musicDpad(horizontalSteps, -verticalSteps);
            }
            if (tapped && selectPanel()) {
                uiSelected = music.focus;
                ++uiClicks;
                if (activePanelTab == 0 && !musicKitConfigured || topTabFocus >= 0)
                    musicUiChanged = true;
            }
        };
        if (mode == SurfaceMode::OriginalDial) {
            dialInput.Update(rightHand, frameState.predictedDisplayTime);
            if (!menuOpen)
                wheelNavigate(dialInput.scrollSteps, dialInput.slideHorizontalSteps,
                              dialInput.slideVerticalSteps, dialInput.pressed);
        }
        if (mode == SurfaceMode::Wheel) {
            if (canInteract) {
                clickwheel.Update(rightHand, controlPose,
                                  frameState.predictedDisplayTime, activeRadius,
                                  attached);
                wheelNavigate(clickwheel.scrollSteps, clickwheel.horizontalSteps,
                              clickwheel.verticalSteps, clickwheel.tapped);
            } else clickwheel.Reset();
        } else if (mode == SurfaceMode::Pad) {
            if (canInteract) {
                touchpad.Update(rightHand, controlPose,
                                frameState.predictedDisplayTime, activeRadius,
                                  attached);
                if (activePanelTab == 1) {
#if defined(XR_USE_PLATFORM_ANDROID)
                    if (navigateAppleMusic &&
                        (touchpad.horizontalSteps || touchpad.verticalSteps))
                        Env->CallVoidMethod(androidApp->activity->clazz,
                            navigateAppleMusic, 1, touchpad.horizontalSteps,
                            -touchpad.verticalSteps);
                    if (navigateAppleMusic &&
                        (touchpad.swipeHorizontalSteps || touchpad.swipeVerticalSteps))
                        Env->CallVoidMethod(androidApp->activity->clazz,
                            navigateAppleMusic, 1, touchpad.swipeHorizontalSteps,
                            -touchpad.swipeVerticalSteps);
#endif
                    musicFocusChanged |= touchpad.horizontalSteps != 0 ||
                        touchpad.verticalSteps != 0;
                    musicSectionChanged |= touchpad.swipeHorizontalSteps != 0 ||
                        touchpad.swipeVerticalSteps != 0;
                } else if (musicKitConfigured) {
#if defined(XR_USE_PLATFORM_ANDROID)
                    if (navigateMusicKit &&
                        (touchpad.horizontalSteps || touchpad.verticalSteps))
                        Env->CallVoidMethod(androidApp->activity->clazz,
                            navigateMusicKit, 1, touchpad.horizontalSteps,
                            -touchpad.verticalSteps);
                    if (navigateMusicKit &&
                        (touchpad.swipeHorizontalSteps || touchpad.swipeVerticalSteps))
                        Env->CallVoidMethod(androidApp->activity->clazz,
                            navigateMusicKit, 3, touchpad.swipeHorizontalSteps,
                            -touchpad.swipeVerticalSteps);
#endif
                    musicFocusChanged |= touchpad.horizontalSteps != 0 ||
                        touchpad.verticalSteps != 0;
                    musicSectionChanged |= touchpad.swipeHorizontalSteps != 0 ||
                        touchpad.swipeVerticalSteps != 0;
                } else {
                    if (touchpad.horizontalSteps || touchpad.verticalSteps) {
                        if (music.section == 3 && topTabFocus < 0 && sidebarFocus < 0)
                            musicFocusChanged |= music.MoveFocus(
                                touchpad.horizontalSteps - touchpad.verticalSteps);
                        else musicFocusChanged |= musicDpad(
                            touchpad.horizontalSteps, -touchpad.verticalSteps);
                    }
                    if (touchpad.swipeHorizontalSteps || touchpad.swipeVerticalSteps)
                        musicSectionChanged |= musicDpad(
                            touchpad.swipeHorizontalSteps,
                            -touchpad.swipeVerticalSteps);
                }
                if (touchpad.tapped && selectPanel()) {
                    uiSelected = music.focus;
                    ++uiClicks;
                    if (activePanelTab == 0 && !musicKitConfigured || topTabFocus >= 0)
                        musicUiChanged = true;
                }
            } else touchpad.Reset();
        }
        if (activePanelTab == 0 && !musicKitConfigured)
            musicUiChanged |= musicFocusChanged || musicSectionChanged;
#if defined(XR_USE_PLATFORM_ANDROID)
        if (getMusicPosition && music.playing &&
            MusicNavigation::HasAudio(music.activeAlbum, music.selectedTrack) &&
            musicProgressBefore == music.progress) {
            const int current = Env->CallIntMethod(androidApp->activity->clazz, getMusicPosition);
            if (current >= 0 && current != music.progress) {
                music.progress = current;
                if (activePanelTab == 0) musicUiChanged = true;
            }
        }
        if (syncMusicPlayback &&
            (music.activeAlbum != musicAlbumBefore ||
             music.selectedTrack != musicTrackBefore ||
             music.playing != musicPlayingBefore ||
             music.progress != musicProgressBefore && musicFocusChanged)) {
            Env->CallVoidMethod(androidApp->activity->clazz, syncMusicPlayback,
                music.activeAlbum, music.selectedTrack, music.playing ? 1 : 0,
                music.progress);
        }
#endif
        const bool musicMode = mode == SurfaceMode::OriginalDial ||
            mode == SurfaceMode::Wheel || mode == SurfaceMode::Pad;
        if (musicMode)
            uiFocus = topTabFocus >= 0 ? topTabFocus :
                sidebarFocus >= 0 ? sidebarFocus : music.focus;
        if (mode == SurfaceMode::MetaDpad && !menuOpen && supportsMicrogestures) {
            const Microgesture gesture = AppInput_microgesture();
            const int col = uiFocus % 5, row = uiFocus / 5;
            if (activePanelTab == 1 && gesture != Microgesture::None) {
#if defined(XR_USE_PLATFORM_ANDROID)
                // Web: directions pick the nearest element (or tab pill); tap activates it.
                const int dx = gesture == Microgesture::Left ? -1 :
                    gesture == Microgesture::Right ? 1 : 0;
                const int dy = gesture == Microgesture::Forward ? -1 :
                    gesture == Microgesture::Backward ? 1 : 0;
                if (navigateAppleMusic) Env->CallVoidMethod(androidApp->activity->clazz,
                    navigateAppleMusic, gesture == Microgesture::Tap ? 2 : 1, dx, dy);
                if (gesture == Microgesture::Tap) ++uiClicks; else musicFocusChanged = true;
#endif
                lastMicrogesture = gesture == Microgesture::Tap ? "TAP" :
                    gesture == Microgesture::Left ? "LEFT" : gesture == Microgesture::Right ? "RIGHT" :
                    gesture == Microgesture::Forward ? "UP" : "DOWN";
            } else if (activePanelTab == 0 && musicKitConfigured && gesture != Microgesture::None) {
#if defined(XR_USE_PLATFORM_ANDROID)
                // MusicKit Library: directions move focus (transport buttons in Now Playing).
                const int dx = gesture == Microgesture::Left ? -1 :
                    gesture == Microgesture::Right ? 1 : 0;
                const int dy = gesture == Microgesture::Forward ? -1 :
                    gesture == Microgesture::Backward ? 1 : 0;
                if (gesture == Microgesture::Tap) {
                    if (navigateMusicKit) Env->CallVoidMethod(
                        androidApp->activity->clazz, navigateMusicKit, 5, 0, 0);
                    ++uiClicks;
                } else if (navigateMusicKit) {
                    Env->CallVoidMethod(androidApp->activity->clazz, navigateMusicKit, 4, dx, dy);
                    if (dy) musicSectionChanged = true; else musicFocusChanged = true;
                }
#endif
                lastMicrogesture = gesture == Microgesture::Tap ? "TAP" :
                    gesture == Microgesture::Left ? "LEFT" : gesture == Microgesture::Right ? "RIGHT" :
                    gesture == Microgesture::Forward ? "UP" : "DOWN";
            } else switch (gesture) {
                case Microgesture::Left: uiFocus = row * 5 + std::max(0, col - 1); lastMicrogesture = "LEFT"; break;
                case Microgesture::Right: uiFocus = row * 5 + std::min(4, col + 1); lastMicrogesture = "RIGHT"; break;
                case Microgesture::Forward: uiFocus = std::max(0, row - 1) * 5 + col; lastMicrogesture = "UP"; break;
                case Microgesture::Backward: uiFocus = std::min(2, row + 1) * 5 + col; lastMicrogesture = "DOWN"; break;
                case Microgesture::Tap: uiSelected = uiFocus; ++uiClicks; lastMicrogesture = "TAP"; break;
                default: break;
            }
            if (gesture != Microgesture::None) ++microgestureCount;
        }
#if defined(XR_USE_PLATFORM_ANDROID)
        if (musicSectionChanged || musicFocusChanged ||
            (!musicMode && uiFocus != focusBeforeInput)) {
            const jmethodID sound = musicSectionChanged ? playSwipeSound : playFocusSound;
            if (sound) Env->CallVoidMethod(androidApp->activity->clazz, sound);
        }
        if (uiClicks != clicksBeforeInput && playClickSound)
            Env->CallVoidMethod(androidApp->activity->clazz, playClickSound);
#endif
        XrHandJointLocationsEXT meshHand = rightHand;
        if (mode == SurfaceMode::OriginalDial && dialInput.visualAdjusted)
            meshHand.jointLocations = dialInput.visualJoints;
        handMesh.Update(meshHand);
        app.appRenderer.scene.UpdateHandMesh(
            handMesh.positions, handMesh.normals, handMesh.visible);
        app.appRenderer.scene.SetUiFocus(uiFocus);
        app.appRenderer.scene.SetUiMode(static_cast<int>(mode));
        if (activePanelTab == 0 && !musicKitConfigured)
            app.appRenderer.scene.SetUiSelection(uiSelected, uiClicks);
        if (musicUiChanged) app.appRenderer.scene.UiDirty = true;
#if defined(XR_USE_PLATFORM_ANDROID)
        const bool animatingPanel = isMusicPanelAnimating &&
            Env->CallBooleanMethod(androidApp->activity->clazz, isMusicPanelAnimating);
        if ((app.appRenderer.scene.UiDirty || animatingPanel) && renderMusicPanel) {
            auto pixels = static_cast<jintArray>(Env->CallObjectMethod(
                androidApp->activity->clazz, renderMusicPanel,
                activePanelTab, activePanelTab == 0 ? topTabFocus : -1,
                activePanelTab == 0 ? sidebarFocus : -1,
                music.section, music.level, music.focus, music.artist,
                music.activeAlbum, music.selectedTrack, music.playing ? 1 : 0,
                music.progress,
                static_cast<int>(mode)));
            constexpr int panelPixels = 1280 * 800;
            if (pixels && Env->GetArrayLength(pixels) == panelPixels) {
                std::vector<jint> argb(panelPixels);
                Env->GetIntArrayRegion(pixels, 0, panelPixels, argb.data());
                auto& rgba = app.appRenderer.scene.MusicPixels;
                rgba.resize(panelPixels * 4);
                for (int i = 0; i < panelPixels; ++i) {
                    rgba[i * 4 + 0] = static_cast<uint8_t>((argb[i] >> 16) & 0xff);
                    rgba[i * 4 + 1] = static_cast<uint8_t>((argb[i] >> 8) & 0xff);
                    rgba[i * 4 + 2] = static_cast<uint8_t>(argb[i] & 0xff);
                    rgba[i * 4 + 3] = static_cast<uint8_t>((argb[i] >> 24) & 0xff);
                }
            }
            if (pixels) Env->DeleteLocalRef(pixels);
            // GPU path posts to the panel SurfaceTexture; only the CPU fallback needs an upload.
            app.appRenderer.scene.UiDirty = !panelTextureAttached;
            if (Env->ExceptionCheck()) {
                Env->ExceptionDescribe();
                Env->ExceptionClear();
            }
        }
#endif
        app.appRenderer.scene.SetMenuState(menuOpen);
        app.appRenderer.scene.dial.Active = mode == SurfaceMode::OriginalDial ?
            dialInput.placed : controlAvailable;
        app.appRenderer.scene.dial.Pose = mode == SurfaceMode::OriginalDial ?
            dialInput.bodyPose : controlPose;
        app.appRenderer.scene.DialRadius = mode == SurfaceMode::OriginalDial ?
            dialInput.radius : activeRadius;
        app.appRenderer.scene.SurfaceHalfWidth = activeRadius;
        app.appRenderer.scene.SurfaceHalfLength = activeRadius;
        // Attached surfaces show only the small detach handle on the palm.
        app.appRenderer.scene.HandleVisible = family >= 0 && !menuOpen;
        app.appRenderer.scene.HandleDragging = handleManipulator.dragging;
        app.appRenderer.scene.ThirdHandleVisible = family >= 0 && !attached;
        app.appRenderer.scene.ThirdHandleDragging = thirdHandle.dragging;
        app.appRenderer.scene.ResizeHandleVisible = family >= 0 && !attached;
        app.appRenderer.scene.ResizeHandleDragging = surfaceResizer.dragging;
        // Draw all three boxes in the fitted surface frame while preserving
        // their world-space contact points in the master/size/slave hierarchy.
        app.appRenderer.scene.HandlePose = controlPose;
        app.appRenderer.scene.HandleOffset = palmHandleLocal;
        app.appRenderer.scene.ResetVisible = resetVisible;
        app.appRenderer.scene.ResetPose = resetPose;
        app.appRenderer.scene.ResetHalfWidth = resetHalfWidth;
        app.appRenderer.scene.ResetHalfLength = resetHalfLength;
        if (rig && !attached) {
            const OVR::Matrix4f root(handlePoses[family]);
            const OVR::Matrix4f surfaceInverse = OVR::Matrix4f(controlPose).Inverted();
            app.appRenderer.scene.HandleOffset = surfaceInverse.Transform(
                root.Transform(rig->masterLocal));
            app.appRenderer.scene.ResizeHandleOffset = surfaceInverse.Transform(
                root.Transform(rig->sizeLocal));
            app.appRenderer.scene.ThirdHandleOffset = surfaceInverse.Transform(
                root.Transform(rig->SlaveLocal()));
        }

        char debugText[256];
        if (mode == SurfaceMode::OriginalDial) {
            snprintf(debugText, sizeof(debugText),
                "DIAL 5\nHAND %s  TIPS %d/5\nSTRAIGHT %d/5  MESH %s\nFLAT %s  ERR %.1fMM\nHOLD %d%% / 1 SEC  DIAL %s\nCONTACT %d  %s\nTURN %.0fDEG  STEPS %d\nPRESS %.1fMM  SLIDE %.1fMM\nPRESSES %d  SLIDES %d\nAREA %d  ITEM %02d",
                dialInput.tracked ? "TRACKED" : "WAITING", dialInput.tipCount,
                dialInput.straightFingers,
                handMesh.visible ? "VISIBLE" : handMesh.loaded ? "WAITING" : "UNAVAILABLE",
                dialInput.flatHand ? "YES" : "NO", dialInput.planeErrorMm,
                int(dialInput.holdProgress * 100), dialInput.placed ? "PLACED" : "WAITING",
                dialInput.contacts, dialInput.collisionLive ? "LIVE" : "CLEAR HAND",
                dialInput.rotationDegrees, dialInput.rotationSteps,
                dialInput.pressMm, dialInput.slideMm,
                dialInput.presses, dialInput.slides, music.section + 1, music.focus + 1);
        } else if (mode == SurfaceMode::Wheel) {
            snprintf(debugText, sizeof(debugText),
                "WHEEL / %s\nSURFACE %s\nMOVE %s  THIRD %s\nPLANE %d/3 %s  SIZE %.0fCM\nRESIZE %s  INDEX %s\nTURN %+d  SWIPE H %+d V %+d\nTAPS %d  AREA %d  ITEM %02d",
                attached ? "LEFT PALM" : "SPACE",
                controlAvailable ? "READY" : "WAITING",
                handleManipulator.dragging ? "DRAGGING" : "READY",
                thirdHandle.dragging ? "DRAGGING" : "READY",
                planePoints, planeStatus, activeRadius * 200.0f,
                surfaceResizer.dragging ? "YES" : "NO",
                clickwheel.contact ? "TOUCH" : "AWAY",
                clickwheel.scrollSteps, clickwheel.horizontalSteps,
                clickwheel.verticalSteps, clickwheel.clicks,
                music.section + 1, music.focus + 1);
        } else if (mode == SurfaceMode::Pad) {
            snprintf(debugText, sizeof(debugText),
                "PAD / %s\nSURFACE %s\nMOVE %s  THIRD %s\nPLANE %d/3 %s  SIZE %.0fCM\nRESIZE %s  INDEX %s\nMOVE H %+d V %+d  SWIPE H %+d V %+d\nTAPS %d  AREA %d  ITEM %02d",
                attached ? "LEFT PALM" : "SPACE",
                controlAvailable ? "READY" : "WAITING",
                handleManipulator.dragging ? "DRAGGING" : "READY",
                thirdHandle.dragging ? "DRAGGING" : "READY",
                planePoints, planeStatus, activeRadius * 200.0f,
                surfaceResizer.dragging ? "YES" : "NO",
                touchpad.contact ? "TOUCH" : "AWAY",
                touchpad.horizontalSteps, touchpad.verticalSteps,
                touchpad.swipeHorizontalSteps, touchpad.swipeVerticalSteps,
                touchpad.taps, music.section + 1, music.focus + 1);
        } else {
            snprintf(debugText, sizeof(debugText),
                "VIRTUAL COMAND / META DPAD\nMICROGESTURE %s\nRIGHT HAND ONLY\nTHUMB ON INDEX SIDE\nSWIPE L/R/U/D: FOCUS\nTHUMB TAP: SELECT\nLAST %s  COUNT %d\nFOCUS %02d  SELECT %02d",
                supportsMicrogestures ? "READY" : "UNAVAILABLE",
                lastMicrogesture, microgestureCount, uiFocus + 1,
                uiSelected + 1);
        }
        app.appRenderer.scene.SetDebugText(debugText);

        XrViewState viewState = {XR_TYPE_VIEW_STATE};

        XrViewLocateInfo projectionInfo = {XR_TYPE_VIEW_LOCATE_INFO};
        projectionInfo.viewConfigurationType = app.ViewportConfig.viewConfigurationType;
        projectionInfo.displayTime = frameState.predictedDisplayTime;
        projectionInfo.space = app.HeadSpace;

        uint32_t projectionCapacityInput = NUM_EYES;
        uint32_t projectionCountOutput = projectionCapacityInput;

        OXR(xrLocateViews(
            app.Session,
            &projectionInfo,
            &viewState,
            projectionCapacityInput,
            &projectionCountOutput,
            projections));

        const Mode mode = Mode_Passthrough_Basic;

        if (mode != prevMode) {
            // Unset any sticky state from the previous mode
            switch (prevMode) {
                case Mode_Passthrough_Basic:
                    OXR(xrPassthroughLayerPauseFB(passthroughLayer));
                    break;
                case Mode_Passthrough_DynamicRamp:
                    OXR(xrPassthroughLayerPauseFB(passthroughLayer));
                    break;
                case Mode_Passthrough_GreenRampYellowEdges:
                    OXR(xrPassthroughLayerPauseFB(passthroughLayer));
                    break;
                case Mode_Passthrough_Masked:
                    OXR(xrPassthroughLayerPauseFB(passthroughLayer));
                    clearColor[3] = 0.2f;
                    break;
                case Mode_Passthrough_ProjQuad:
                    OXR(xrPassthroughLayerPauseFB(passthroughLayer));
                    break;
                case Mode_Passthrough_Stopped:
                    OXR(xrPassthroughStartFB(passthrough));
                    break;
                default:
                    break;
            }
            XrPassthroughStyleFB style{XR_TYPE_PASSTHROUGH_STYLE_FB};
            switch (mode) {
                case Mode_Passthrough_Basic:
                    passthroughLayer = reconPassthroughLayer;
                    OXR(xrPassthroughLayerResumeFB(passthroughLayer));
                    style.textureOpacityFactor = 1.0f;
                    style.edgeColor = {0.0f, 0.0f, 0.0f, 0.0f};
                    OXR(xrPassthroughLayerSetStyleFB(passthroughLayer, &style));
                    break;
                case Mode_Passthrough_DynamicRamp:
                    passthroughLayer = reconPassthroughLayer;
                    OXR(xrPassthroughLayerResumeFB(passthroughLayer));
                    style.textureOpacityFactor = 0.5f;
                    style.edgeColor = {0.0f, 0.0f, 0.0f, 0.0f};
                    OXR(xrPassthroughLayerSetStyleFB(passthroughLayer, &style));
                    break;
                case Mode_Passthrough_GreenRampYellowEdges: {
                    passthroughLayer = reconPassthroughLayer;
                    OXR(xrPassthroughLayerResumeFB(passthroughLayer));
                    // Create a color map which maps each input value to a green ramp
                    XrPassthroughColorMapMonoToRgbaFB colorMap = {
                        XR_TYPE_PASSTHROUGH_COLOR_MAP_MONO_TO_RGBA_FB};
                    for (int i = 0; i < XR_PASSTHROUGH_COLOR_MAP_MONO_SIZE_FB; ++i) {
                        float colorValue = i / 255.0f;
                        colorMap.textureColorMap[i] = {0.0f, colorValue, 0.0f, 1.0f};
                    }
                    style.textureOpacityFactor = 0.5f;
                    style.edgeColor = {1.0f, 1.0f, 0.0f, 0.5f};
                    style.next = &colorMap;
                    OXR(xrPassthroughLayerSetStyleFB(passthroughLayer, &style));
                } break;
                case Mode_Passthrough_Masked:
                    passthroughLayer = reconPassthroughLayer;
                    OXR(xrPassthroughLayerResumeFB(passthroughLayer));
                    clearColor[3] = 1.0f;
                    style.textureOpacityFactor = 0.5f;
                    style.edgeColor = {0.0f, 0.0f, 0.0f, 0.0f};
                    OXR(xrPassthroughLayerSetStyleFB(passthroughLayer, &style));
                    break;
                case Mode_Passthrough_ProjQuad:
                    passthroughLayer = geomPassthroughLayer;
                    OXR(xrPassthroughLayerResumeFB(passthroughLayer));
                    break;
                case Mode_Passthrough_Stopped:
                    OXR(xrPassthroughPauseFB(passthrough));
                    break;
                default:
                    break;
            }
            prevMode = mode;
        }
        // per frame style adjustments for DynamicRamp
        if (mode == Mode_Passthrough_DynamicRamp) {
            const float frac =
                ((frameCount - framesCyclePaused) % framesPerMode) / (framesPerMode - 1.0f);
            // phase shifting color map
            XrPassthroughColorMapMonoToRgbaFB colorMap = {
                XR_TYPE_PASSTHROUGH_COLOR_MAP_MONO_TO_RGBA_FB};
            for (int i = 0; i < XR_PASSTHROUGH_COLOR_MAP_MONO_SIZE_FB; ++i) {
                float v = i / 64.0f;
                v -= floor(v) - 0.5f;
                v = fabsf(v);
                v = v * v;
                int idx = (i + int(4 * frac * XR_PASSTHROUGH_COLOR_MAP_MONO_SIZE_FB)) %
                    XR_PASSTHROUGH_COLOR_MAP_MONO_SIZE_FB;
                colorMap.textureColorMap[idx] = {v, v, v, 1.0f};
            }
            XrPassthroughStyleFB style{XR_TYPE_PASSTHROUGH_STYLE_FB};
            style.textureOpacityFactor = 0.5f;
            style.edgeColor = {0.0f, 0.0f, 0.0f, 0.0f};
            style.next = &colorMap;
            OXR(xrPassthroughLayerSetStyleFB(passthroughLayer, &style));
        }
        // FB_passthrough sample end

        AppRenderer::FrameIn frameIn;
        uint32_t chainIndex = 0;
        XrSwapchainImageAcquireInfo acquireInfo = {XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO, NULL};
        OXR(xrAcquireSwapchainImage(app.ColorSwapChain, &acquireInfo, &chainIndex));
        frameIn.SwapChainIndex = int(chainIndex);

        XrPosef xfLocalFromEye[NUM_EYES];

        for (int eye = 0; eye < NUM_EYES; eye++) {
            XrPosef xfHeadFromEye = projections[eye].pose;
            XrPosef_Multiply(&xfLocalFromEye[eye], &xfLocalFromHead, &xfHeadFromEye);

            XrPosef xfEyeFromLocal;
            XrPosef_Invert(&xfEyeFromLocal, &xfLocalFromEye[eye]);

            XrMatrix4x4f viewMat{};
            XrMatrix4x4f_CreateFromRigidTransform(&viewMat, &xfEyeFromLocal);

            const XrFovf fov = projections[eye].fov;
            XrMatrix4x4f projMat;
            XrMatrix4x4f_CreateProjectionFov(&projMat, GRAPHICS_OPENGL_ES, fov, 0.1f, 0.0f);

            frameIn.View[eye] = OvrFromXr(viewMat);
            frameIn.Proj[eye] = OvrFromXr(projMat);
        }

        frameIn.HasStage = false; // omit the sample's floor plane

        XrSwapchainImageWaitInfo waitInfo = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        waitInfo.timeout = 1000000000; /* timeout in nanoseconds */
        XrResult res = xrWaitSwapchainImage(app.ColorSwapChain, &waitInfo);
        int retry = 0;
        while (res == XR_TIMEOUT_EXPIRED) {
            res = xrWaitSwapchainImage(app.ColorSwapChain, &waitInfo);
            retry++;
            ALOGV(
                " Retry xrWaitSwapchainImage %d times due to XR_TIMEOUT_EXPIRED (duration %f seconds)",
                retry,
                waitInfo.timeout * (1E-9));
        }

#if defined(XR_USE_PLATFORM_ANDROID)
        app.appRenderer.scene.WebActive = activePanelTab == 1;
        if (panelTextureAttached && updateMusicPanelTexture) {
            auto matrix = static_cast<jfloatArray>(Env->CallObjectMethod(
                androidApp->activity->clazz, updateMusicPanelTexture));
            if (matrix && Env->GetArrayLength(matrix) == 16) {
                Env->GetFloatArrayRegion(matrix, 0, 16,
                    app.appRenderer.scene.PanelTextureTransform);
                app.appRenderer.scene.PanelReady = true;
            }
            if (matrix) Env->DeleteLocalRef(matrix);
            if (Env->ExceptionCheck()) { Env->ExceptionDescribe(); Env->ExceptionClear(); }
        }
        if (webTextureAttached && activePanelTab == 1 && updateAppleMusicTexture) {
            auto matrix = static_cast<jfloatArray>(Env->CallObjectMethod(
                androidApp->activity->clazz, updateAppleMusicTexture));
            if (matrix && Env->GetArrayLength(matrix) == 16) {
                Env->GetFloatArrayRegion(matrix, 0, 16,
                    app.appRenderer.scene.WebTextureTransform);
                app.appRenderer.scene.WebReady = true;
            }
            if (matrix) Env->DeleteLocalRef(matrix);
            if (Env->ExceptionCheck()) { Env->ExceptionDescribe(); Env->ExceptionClear(); }
        }
#endif
        app.appRenderer.RenderFrame(frameIn);

        XrSwapchainImageReleaseInfo releaseInfo = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO, NULL};
        OXR(xrReleaseSwapchainImage(app.ColorSwapChain, &releaseInfo));

        // Set-up the compositor layers for this frame.
        // NOTE: Multiple independent layers are allowed, but they need to be added
        // in a depth consistent order.

        XrCompositionLayerProjectionView proj_views[2] = {};

        app.LayerCount = 0;
        memset(app.Layers, 0, sizeof(CompositionLayerUnion) * MaxLayerCount);

        if (passthroughLayer != XR_NULL_HANDLE) {
            XrCompositionLayerPassthroughFB passthroughLayerInfo = {
                XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB};
            passthroughLayerInfo.layerHandle = passthroughLayer;
            passthroughLayerInfo.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            passthroughLayerInfo.space = XR_NULL_HANDLE;
            app.Layers[app.LayerCount++].Passthrough = passthroughLayerInfo;
        }

#if defined(XR_USE_PLATFORM_ANDROID)
        if (webSwapchain != XR_NULL_HANDLE && app.appRenderer.scene.WebActive &&
            app.appRenderer.scene.WebReady) {
            // Same pose as the GL panel; the projection layer leaves a hole over it.
            const OVR::Posef& ui = app.appRenderer.scene.UiPose;
            const OVR::Vector3f webCenter =
                ui.Translation + ui.Rotation.Rotate(OVR::Vector3f(0.0f, kWebOffsetY, 0.004f));
            XrCompositionLayerQuad webLayer = {XR_TYPE_COMPOSITION_LAYER_QUAD};
            webLayer.space = app.LocalSpace;
            // The page's rounded corners are transparent (premultiplied) pixels.
            webLayer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
            webLayer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
            webLayer.subImage.swapchain = webSwapchain;
            webLayer.subImage.imageRect.extent = {kWebWidth, kWebHeight};
            webLayer.pose.orientation = {ui.Rotation.x, ui.Rotation.y, ui.Rotation.z, ui.Rotation.w};
            webLayer.pose.position = {webCenter.x, webCenter.y, webCenter.z};
            webLayer.size = {kWebWorldWidth, kWebWorldHeight};
            app.Layers[app.LayerCount++].Quad = webLayer;
        }
#endif
        XrCompositionLayerProjection proj_layer = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        proj_layer.layerFlags = XR_COMPOSITION_LAYER_CORRECT_CHROMATIC_ABERRATION_BIT |
                                XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        proj_layer.space = app.LocalSpace;
        proj_layer.viewCount = NUM_EYES;
        proj_layer.views = proj_views;

        for (int eye = 0; eye < NUM_EYES; eye++) {
            XrCompositionLayerProjectionView& proj_view = proj_views[eye];
            proj_view = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
            proj_view.pose = xfLocalFromEye[eye];
            proj_view.fov = projections[eye].fov;

            proj_view.subImage.swapchain = app.ColorSwapChain;
            proj_view.subImage.imageRect.offset.x = 0;
            proj_view.subImage.imageRect.offset.y = 0;
            proj_view.subImage.imageRect.extent.width = width;
            proj_view.subImage.imageRect.extent.height = height;
            proj_view.subImage.imageArrayIndex = eye;
        }

        app.Layers[app.LayerCount++].Projection = proj_layer;

        // Compose the layers for this frame.
        const XrCompositionLayerBaseHeader* layers[MaxLayerCount] = {};
        for (int i = 0; i < app.LayerCount; i++) {
            layers[i] = (const XrCompositionLayerBaseHeader*)&app.Layers[i];
        }

        XrFrameEndInfo endFrameInfo = {XR_TYPE_FRAME_END_INFO};
        endFrameInfo.displayTime = frameState.predictedDisplayTime;
        endFrameInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        endFrameInfo.layerCount = app.LayerCount;
        endFrameInfo.layers = layers;

        OXR(xrEndFrame(app.Session, &endFrameInfo));
    }

    app.appRenderer.Destroy();

    AppInput_shutdown();

    OXR(xrDestroySwapchain(app.ColorSwapChain));
    if (webSwapchain != XR_NULL_HANDLE) OXR(xrDestroySwapchain(webSwapchain));
    OXR(xrDestroySpace(app.HeadSpace));
    OXR(xrDestroySpace(app.LocalSpace));
    // StageSpace is optional.
    if (app.StageSpace != XR_NULL_HANDLE) {
        OXR(xrDestroySpace(app.StageSpace));
    }
    if (rightHandTracker != XR_NULL_HANDLE) OXR(xrDestroyHandTrackerEXT(rightHandTracker));
    if (leftHandTracker != XR_NULL_HANDLE) OXR(xrDestroyHandTrackerEXT(leftHandTracker));
    OXR(xrDestroySession(app.Session));

    app.egl.DestroyContext();

    OXR(xrDestroyInstance(app.Instance));

#if defined(XR_USE_PLATFORM_ANDROID)
    (*androidApp->activity->vm).DetachCurrentThread();
#endif // defined(XR_USE_PLATFORM_ANDROID)
}
