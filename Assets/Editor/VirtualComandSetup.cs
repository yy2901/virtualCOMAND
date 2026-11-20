using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.SceneManagement;
using UnityEditor.XR.Management;
using UnityEditor.XR.Management.Metadata;
using UnityEditor.XR.OpenXR.Features;
using UnityEngine;
using UnityEngine.InputSystem;
using UnityEngine.InputSystem.XR;
using UnityEngine.UI;
using UnityEngine.XR.Hands.OpenXR;
using UnityEngine.XR.Management;
using UnityEngine.XR.OpenXR;
using UnityEngine.XR.OpenXR.Features.MetaQuestSupport;
using VirtualComand;

public static class VirtualComandSetup
{
    const string ScenePath = "Assets/Scenes/DialInputLab.unity";

    [MenuItem("Virtual COMAND/Create Dial Input Lab")]
    public static void Create()
    {
        Directory.CreateDirectory("Assets/Scenes");
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

        var rig = new GameObject("XR Tracking Origin");
        var cameraObject = new GameObject("Main Camera");
        cameraObject.tag = "MainCamera";
        cameraObject.transform.SetParent(rig.transform);
        var camera = cameraObject.AddComponent<Camera>();
        camera.nearClipPlane = 0.03f;
        camera.farClipPlane = 30f;
        camera.clearFlags = CameraClearFlags.SolidColor;
        camera.backgroundColor = new Color(0.035f, 0.055f, 0.09f);
        camera.stereoTargetEye = StereoTargetEyeMask.Both;
        cameraObject.AddComponent<AudioListener>();
        var poseDriver = cameraObject.AddComponent<TrackedPoseDriver>();
        poseDriver.positionInput = new InputActionProperty(new InputAction("HMD position", InputActionType.Value, "<XRHMD>/centerEyePosition"));
        poseDriver.rotationInput = new InputActionProperty(new InputAction("HMD rotation", InputActionType.Value, "<XRHMD>/centerEyeRotation"));

        var lightObject = new GameObject("Soft Light");
        var light = lightObject.AddComponent<Light>();
        light.type = LightType.Directional;
        light.intensity = 1.3f;
        lightObject.transform.rotation = Quaternion.Euler(45f, -35f, 0f);
        RenderSettings.ambientLight = new Color(0.45f, 0.53f, 0.66f);

        var dialRoot = new GameObject("Virtual Dial");
        dialRoot.transform.position = new Vector3(0.28f, 1.35f, 0.62f);
        var baseObject = Primitive("Dial Base", PrimitiveType.Cylinder, dialRoot.transform,
            Vector3.zero, new Vector3(0.30f, 0.025f, 0.30f), new Color(0.11f, 0.16f, 0.24f));
        var top = new GameObject("Rotating Top");
        top.transform.SetParent(dialRoot.transform, false);
        Primitive("Grip", PrimitiveType.Cylinder, top.transform,
            new Vector3(0f, 0.025f, 0f), new Vector3(0.23f, 0.035f, 0.23f), new Color(0.24f, 0.35f, 0.48f));
        Primitive("Direction Marker", PrimitiveType.Cube, top.transform,
            new Vector3(0f, 0.048f, 0.075f), new Vector3(0.025f, 0.004f, 0.06f), new Color(0.25f, 0.95f, 0.76f));
        var ring = Primitive("Touch Indicator", PrimitiveType.Cylinder, dialRoot.transform,
            new Vector3(0f, -0.01f, 0f), new Vector3(0.36f, 0.008f, 0.36f), new Color(0.35f, 0.48f, 0.7f));
        ring.transform.SetAsFirstSibling();

        var inputObject = new GameObject("Dial Input Engine");
        var input = inputObject.AddComponent<VirtualDialInput>();
        input.trackingOrigin = rig.transform;
        input.headset = cameraObject.transform;
        input.dial = dialRoot.transform;
        input.dialTop = top.transform;
        input.touchIndicator = ring.GetComponent<Renderer>();

        var canvasObject = new GameObject("World Space Debug UI", typeof(Canvas), typeof(CanvasScaler));
        var canvas = canvasObject.GetComponent<Canvas>();
        canvas.renderMode = RenderMode.WorldSpace;
        canvas.worldCamera = camera;
        canvasObject.transform.position = new Vector3(-0.48f, 1.58f, 1.05f);
        canvasObject.transform.rotation = Quaternion.Euler(0f, 0f, 0f);
        canvasObject.transform.localScale = Vector3.one * 0.001f;
        var canvasRect = canvasObject.GetComponent<RectTransform>();
        canvasRect.sizeDelta = new Vector2(690f, 440f);

        var backdrop = new GameObject("Panel", typeof(RectTransform), typeof(Image));
        backdrop.transform.SetParent(canvasObject.transform, false);
        var backRect = backdrop.GetComponent<RectTransform>();
        backRect.anchorMin = Vector2.zero;
        backRect.anchorMax = Vector2.one;
        backRect.offsetMin = Vector2.zero;
        backRect.offsetMax = Vector2.zero;
        backdrop.GetComponent<Image>().color = new Color(0.055f, 0.09f, 0.14f, 0.93f);

        var textObject = new GameObject("Status Text", typeof(RectTransform), typeof(Text));
        textObject.transform.SetParent(backdrop.transform, false);
        var textRect = textObject.GetComponent<RectTransform>();
        textRect.anchorMin = Vector2.zero;
        textRect.anchorMax = Vector2.one;
        textRect.offsetMin = new Vector2(25f, 20f);
        textRect.offsetMax = new Vector2(-25f, -18f);
        var statusText = textObject.GetComponent<Text>();
        statusText.font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
        statusText.fontSize = 24;
        statusText.lineSpacing = 1.15f;
        statusText.alignment = TextAnchor.UpperLeft;
        statusText.color = new Color(0.85f, 0.96f, 1f);
        var panel = canvasObject.AddComponent<DialDebugPanel>();
        panel.dial = input;
        panel.statusText = statusText;

        EditorSceneManager.SaveScene(scene, ScenePath);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(ScenePath, true) };
        ConfigureProject();
        AssetDatabase.SaveAssets();
        Debug.Log("Virtual COMAND input lab created: " + ScenePath);
    }

    static GameObject Primitive(string name, PrimitiveType type, Transform parent,
        Vector3 localPosition, Vector3 localScale, Color color)
    {
        var obj = GameObject.CreatePrimitive(type);
        obj.name = name;
        obj.transform.SetParent(parent, false);
        obj.transform.localPosition = localPosition;
        obj.transform.localScale = localScale;
        Object.DestroyImmediate(obj.GetComponent<Collider>());
        var material = new Material(Shader.Find("Standard"));
        material.color = color;
        obj.GetComponent<Renderer>().sharedMaterial = material;
        return obj;
    }

    static void ConfigureProject()
    {
        PlayerSettings.companyName = "Yuhao Yang";
        PlayerSettings.productName = "Virtual COMAND";
        PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.Android, "edu.columbia.virtualcomand");
        PlayerSettings.Android.minSdkVersion = AndroidSdkVersions.AndroidApiLevel29;
        PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
        PlayerSettings.SetScriptingBackend(NamedBuildTarget.Android, ScriptingImplementation.IL2CPP);
        PlayerSettings.colorSpace = ColorSpace.Linear;

        // XR Management creates these assets when a provider is selected in Project Settings.
        if (!EditorBuildSettings.TryGetConfigObject(XRGeneralSettings.k_SettingsKey,
                out XRGeneralSettingsPerBuildTarget targetSettings) || targetSettings == null)
        {
            Directory.CreateDirectory("Assets/XR");
            targetSettings = ScriptableObject.CreateInstance<XRGeneralSettingsPerBuildTarget>();
            AssetDatabase.CreateAsset(targetSettings, "Assets/XR/XRGeneralSettingsPerBuildTarget.asset");
            EditorBuildSettings.AddConfigObject(XRGeneralSettings.k_SettingsKey, targetSettings, true);
        }
        if (!targetSettings.HasManagerSettingsForBuildTarget(BuildTargetGroup.Android))
            targetSettings.CreateDefaultManagerSettingsForBuildTarget(BuildTargetGroup.Android);
        var general = targetSettings.SettingsForBuildTarget(BuildTargetGroup.Android);
        XRPackageMetadataStore.AssignLoader(general.AssignedSettings,
            typeof(OpenXRLoader).FullName, BuildTargetGroup.Android);
        FeatureHelpers.RefreshFeatures(BuildTargetGroup.Android);
        var openxr = OpenXRSettings.GetSettingsForBuildTargetGroup(BuildTargetGroup.Android);
        if (openxr != null)
        {
            var quest = openxr.GetFeature<MetaQuestFeature>();
            var hands = openxr.GetFeature<HandTracking>();
            if (quest != null) quest.enabled = true;
            if (hands != null) hands.enabled = true;
            EditorUtility.SetDirty(openxr);
        }
    }

    public static void BuildAndroid()
    {
        if (!File.Exists(ScenePath)) Create();
        ConfigureProject();
        Directory.CreateDirectory("Builds");
        var result = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { ScenePath },
            locationPathName = "Builds/VirtualCOMAND.apk",
            target = BuildTarget.Android,
            options = BuildOptions.Development | BuildOptions.AllowDebugging
        });
        if (result.summary.result != UnityEditor.Build.Reporting.BuildResult.Succeeded)
            throw new System.Exception("Android build failed: " + result.summary.result);
    }
}
