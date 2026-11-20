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
                "TOUCHING DIAL     " + State(dial.Touching) + "\n" +
                "PRESSING          " + State(dial.Pressing) + "\n" +
                "TILT              " + dial.Tilt.ToString().ToUpperInvariant() + "\n" +
                "ROTATION          " + dial.RotationDegrees.ToString("+0;-0;0") + "°\n" +
                "ROTARY STEPS      " + dial.RotationSteps.ToString("+0;-0;0") + "\n\n" +
                "Right hand  /  move into dial to touch\n" +
                "Twist hand · shift sideways · push down";
        }

        static string State(bool active) => active ? "YES" : "NO";
    }
}
