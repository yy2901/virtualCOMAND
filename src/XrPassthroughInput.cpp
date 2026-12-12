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

#if defined(ANDROID)
#include <unistd.h>
#include <android/log.h>
#include <android/native_window_jni.h> // for native window JNI
#include <android_native_app_glue.h>
#endif // defined(ANDROID)

#include <assert.h>

#include <vector>

#include "XrPassthrough.h"
#include "XrPassthroughInput.h"

using namespace OVR;

#if !defined(EGL_OPENGL_ES3_BIT_KHR)
#define EGL_OPENGL_ES3_BIT_KHR 0x0040
#endif

#define LOG_TAG "XrPassthrough"

#if defined(ANDROID)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)
#define ALOGV(...) __android_log_print(ANDROID_LOG_VERBOSE, LOG_TAG, __VA_ARGS__)
#else
#include <cinttypes>
#define ALOGE(...)       \
    printf("ERROR: ");   \
    printf(__VA_ARGS__); \
    printf("\n")
#define ALOGV(...)       \
    printf("VERBOSE: "); \
    printf(__VA_ARGS__); \
    printf("\n")
#endif

namespace {

XrActionSet
CreateActionSet(XrInstance instance, int priority, const char* name, const char* localizedName) {
    XrActionSetCreateInfo asci = {XR_TYPE_ACTION_SET_CREATE_INFO};
    asci.priority = priority;
    strcpy(asci.actionSetName, name);
    strcpy(asci.localizedActionSetName, localizedName);
    XrActionSet actionSet = XR_NULL_HANDLE;
    OXR(xrCreateActionSet(instance, &asci, &actionSet));
    return actionSet;
}

XrAction CreateAction(
    XrActionSet actionSet,
    XrActionType type,
    const char* actionName,
    const char* localizedName,
    int countSubactionPaths = 0,
    XrPath* subactionPaths = nullptr) {
    ALOGV("CreateAction %s, %" PRIi32, actionName, countSubactionPaths);

    XrActionCreateInfo aci = {XR_TYPE_ACTION_CREATE_INFO};
    aci.actionType = type;
    if (countSubactionPaths > 0) {
        aci.countSubactionPaths = countSubactionPaths;
        aci.subactionPaths = subactionPaths;
    }
    strcpy(aci.actionName, actionName);
    strcpy(aci.localizedActionName, localizedName ? localizedName : actionName);
    XrAction action = XR_NULL_HANDLE;
    OXR(xrCreateAction(actionSet, &aci, &action));
    return action;
}

XrActionSuggestedBinding
ActionSuggestedBinding(App& app, XrAction action, const char* bindingString) {
    XrActionSuggestedBinding asb;
    asb.action = action;
    XrPath bindingPath;
    OXR(xrStringToPath(app.Instance, bindingString, &bindingPath));
    asb.binding = bindingPath;
    return asb;
}

XrActionStateBoolean GetActionStateBoolean(App& app, XrAction action) {
    XrActionStateGetInfo getInfo = {XR_TYPE_ACTION_STATE_GET_INFO};
    getInfo.action = action;

    XrActionStateBoolean state = {XR_TYPE_ACTION_STATE_BOOLEAN};

    OXR(xrGetActionStateBoolean(app.Session, &getInfo, &state));
    return state;
}

XrActionSet runningActionSet = XR_NULL_HANDLE;

XrAction microgestureActions[5]{};
bool microgesturesEnabled = false;
Microgesture pendingMicrogesture = Microgesture::None;
} // namespace

void AppInput_init(App& app, bool supportsMicrogestures) {
    // Actions
    runningActionSet =
        CreateActionSet(app.Instance, 1, "running_action_set", "Action Set used on main loop");
    microgesturesEnabled = supportsMicrogestures;
    if (microgesturesEnabled) {
        const char* names[] = {"micro_left", "micro_right", "micro_forward",
                               "micro_backward", "micro_tap"};
        const char* labels[] = {"Swipe Left", "Swipe Right", "Swipe Forward",
                                "Swipe Backward", "Thumb Tap"};
        for (int i = 0; i < 5; ++i)
            microgestureActions[i] = CreateAction(
                runningActionSet, XR_ACTION_TYPE_BOOLEAN_INPUT, names[i], labels[i]);
    }

    {
        if (microgesturesEnabled) {
            XrPath handProfile = XR_NULL_PATH;
            OXR(xrStringToPath(app.Instance,
                "/interaction_profiles/ext/hand_interaction_ext", &handProfile));
            const char* paths[] = {
                "/user/hand/right/input/swipe_left_meta/click",
                "/user/hand/right/input/swipe_right_meta/click",
                "/user/hand/right/input/swipe_forward_meta/click",
                "/user/hand/right/input/swipe_backward_meta/click",
                "/user/hand/right/input/tap_thumb_meta/click"};
            std::vector<XrActionSuggestedBinding> microBindings;
            for (int i = 0; i < 5; ++i)
                microBindings.push_back(ActionSuggestedBinding(
                    app, microgestureActions[i], paths[i]));
            XrInteractionProfileSuggestedBinding handSuggestions{
                XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
            handSuggestions.interactionProfile = handProfile;
            handSuggestions.suggestedBindings = microBindings.data();
            handSuggestions.countSuggestedBindings = microBindings.size();
            OXR(xrSuggestInteractionProfileBindings(app.Instance, &handSuggestions));
        }

        // Attach to session
        XrSessionActionSetsAttachInfo attachInfo = {XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attachInfo.countActionSets = 1;
        attachInfo.actionSets = &runningActionSet;
        OXR(xrAttachSessionActionSets(app.Session, &attachInfo));
    }
}

void AppInput_shutdown() {}

void AppInput_syncActions(App& app) {
    // sync action data
    XrActiveActionSet activeActionSet = {};
    activeActionSet.actionSet = runningActionSet;
    activeActionSet.subactionPath = XR_NULL_PATH;

    XrActionsSyncInfo syncInfo = {XR_TYPE_ACTIONS_SYNC_INFO};
    syncInfo.countActiveActionSets = 1;
    syncInfo.activeActionSets = &activeActionSet;
    OXR(xrSyncActions(app.Session, &syncInfo));

    // Query hand microgesture actions only.
    pendingMicrogesture = Microgesture::None;
    if (microgesturesEnabled) {
        constexpr Microgesture events[] = {
            Microgesture::Left, Microgesture::Right, Microgesture::Forward,
            Microgesture::Backward, Microgesture::Tap};
        for (int i = 0; i < 5; ++i) {
            const XrActionStateBoolean state =
                GetActionStateBoolean(app, microgestureActions[i]);
            if (state.isActive && state.changedSinceLastSync && state.currentState)
                pendingMicrogesture = events[i];
        }
    }
}

Microgesture AppInput_microgesture() { return pendingMicrogesture; }
