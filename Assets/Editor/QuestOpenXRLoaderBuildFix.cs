using System.IO;
using UnityEditor;
using UnityEditor.Android;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;

/// <summary>
/// OpenXR 1.19 can include its test-only Mock Runtime loader in Android builds.
/// Its library has the same name as the real Khronos loader, so Gradle may
/// package the mock one and Quest XR initialization then fails.
/// </summary>
public sealed class QuestOpenXRLoaderBuildFix : IPreprocessBuildWithReport, IPostGenerateGradleAndroidProject
{
    // Run after OpenXRChooseRuntimeLibraries (callbackOrder 0).
    public int callbackOrder => 1;

    public void OnPostGenerateGradleAndroidProject(string unityLibraryPath)
    {
        // Unity may retain this file in its incremental Gradle project even when
        // the plugin importer is excluded. Remove that stale copy as well.
        var mockCopy = Path.Combine(unityLibraryPath,
            "src/main/jniLibs/arm64-v8a/libopenxr_loader.so");
        if (File.Exists(mockCopy))
        {
            File.Delete(mockCopy);
            UnityEngine.Debug.Log("Removed stale Mock Runtime loader from generated Gradle project.");
        }
    }

    public void OnPreprocessBuild(BuildReport report)
    {
        if (report.summary.platform != BuildTarget.Android)
            return;

        const string mockLoaderPath =
            "Packages/com.unity.xr.openxr/Runtime/MockRuntime/android/arm64/libopenxr_loader.so";
        var mockLoader = AssetImporter.GetAtPath(mockLoaderPath) as PluginImporter;
        if (mockLoader == null)
            throw new BuildFailedException("OpenXR Mock Runtime loader importer was not found.");

        mockLoader.SetIncludeInBuildDelegate(_ => false);
        UnityEngine.Debug.Log("Excluded OpenXR Mock Runtime loader from Quest build.");
    }
}
