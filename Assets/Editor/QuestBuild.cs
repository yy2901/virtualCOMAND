using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

public static class QuestBuild
{
    const string Scene = "Assets/Scenes/DialInputLab.unity";
    const string Apk = "Builds/VirtualCOMAND.apk";

    [MenuItem("Virtual COMAND/Build Quest APK")]
    public static void Build()
    {
        if (!File.Exists(Scene))
            throw new FileNotFoundException("Dial input scene is missing", Scene);

        Directory.CreateDirectory("Builds");
        var report = BuildPipeline.BuildPlayer(new BuildPlayerOptions
        {
            scenes = new[] { Scene },
            locationPathName = Apk,
            target = BuildTarget.Android,
            options = BuildOptions.Development | BuildOptions.AllowDebugging
        });
        if (report.summary.result != BuildResult.Succeeded)
            throw new BuildFailedException("Quest build failed: " + report.summary.result);
        Debug.Log("Quest APK: " + Path.GetFullPath(Apk));
    }
}
