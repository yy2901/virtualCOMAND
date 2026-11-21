using UnityEngine;
using UnityEngine.UI;

namespace VirtualComand
{
    public sealed class DialDebugPanel : MonoBehaviour
    {
        public VirtualDialInput dial;
        public Text statusText;

        void Update()
        {
            if (dial == null || statusText == null) return;
            statusText.text =
                "VIRTUAL COMAND  /  INPUT LAB\n\n" +
                "HAND TRACKING     " + State(dial.HandTracked) + "\n" +
                "OPEN PALM         " + State(dial.OpenPalm) + " (" + dial.ExtendedFingers + "/5)\n" +
                "THUMB EXTENDED    " + State(dial.ThumbExtended) + "\n" +
                "DIAL PLACED       " + State(dial.DialPlaced) + "\n" +
                "HOLD STILL        " + (dial.PlacementProgress * 100f).ToString("0") + "%\n" +
                "TOUCHING DIAL     " + State(dial.Touching) + "\n" +
                "PRESSING          " + State(dial.Pressing) + "\n" +
                "TILT              " + dial.Tilt.ToString().ToUpperInvariant() + "\n" +
                "ROTATION          " + dial.RotationDegrees.ToString("+0;-0;0") + "°\n" +
                "ROTARY STEPS      " + dial.RotationSteps.ToString("+0;-0;0") + "\n" +
                "Open and hold to place · curl to grip";
        }

        static string State(bool active) => active ? "YES" : "NO";
    }
}
