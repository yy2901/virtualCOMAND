using System.Collections.Generic;
using UnityEngine;
using UnityEngine.XR.Hands;

namespace VirtualComand
{
    public sealed class VirtualDialInput : MonoBehaviour
    {
        public enum TiltDirection { None, Left, Right, Forward, Back }

        [Header("Scene references")]
        public Transform trackingOrigin;
        public Transform headset;
        public Transform dial;
        public Transform dialTop;
        public Renderer touchIndicator;

        [Header("Detection thresholds, meters / degrees")]
        [Range(0.08f, 0.35f)] public float touchRadius = 0.20f;
        [Range(0.04f, 0.25f)] public float touchHeight = 0.14f;
        [Range(0.01f, 0.10f)] public float pressTravel = 0.045f;
        [Range(0.01f, 0.15f)] public float tiltTravel = 0.065f;
        [Range(5f, 45f)] public float rotationStepDegrees = 18f;

        public bool HandTracked { get; private set; }
        public bool Touching { get; private set; }
        public bool Pressing { get; private set; }
        public TiltDirection Tilt { get; private set; }
        public int RotationSteps { get; private set; }
        public float RotationDegrees { get; private set; }
        public Vector3 PalmPosition { get; private set; }

        XRHandSubsystem hands;
        readonly List<XRHandSubsystem> availableHands = new List<XRHandSubsystem>();
        Vector3 contactPosition;
        Vector3 contactHeading;
        float lastAngle;
        float accumulatedAngle;
        int lastContactStep;
        bool positionSet;
        Material indicatorMaterial;

        void Start()
        {
            if (headset != null && dial != null && !positionSet)
            {
                // Place once in world space. The dial stays put when the user turns their head.
                Vector3 forward = Vector3.ProjectOnPlane(headset.forward, Vector3.up).normalized;
                if (forward.sqrMagnitude < 0.1f) forward = Vector3.forward;
                Vector3 right = Vector3.Cross(Vector3.up, forward);
                dial.position = headset.position + forward * 0.62f + right * 0.28f + Vector3.down * 0.27f;
                dial.rotation = Quaternion.LookRotation(forward, Vector3.up);
                positionSet = true;
            }

            if (touchIndicator != null)
                indicatorMaterial = touchIndicator.material;
        }

        void Update()
        {
            if (hands == null || !hands.running)
            {
                availableHands.Clear();
                SubsystemManager.GetSubsystems(availableHands);
                hands = availableHands.Find(candidate => candidate.running);
            }

            if (hands == null || !hands.running || !hands.rightHand.isTracked || dial == null)
            {
                HandTracked = false;
                Release();
                UpdateVisuals();
                return;
            }

            XRHand hand = hands.rightHand;
            bool havePalm = hand.GetJoint(XRHandJointID.Palm).TryGetPose(out Pose palm);
            bool haveIndex = hand.GetJoint(XRHandJointID.IndexMetacarpal).TryGetPose(out Pose index);
            bool haveLittle = hand.GetJoint(XRHandJointID.LittleMetacarpal).TryGetPose(out Pose little);
            HandTracked = havePalm && haveIndex && haveLittle;
            if (!HandTracked)
            {
                Release();
                UpdateVisuals();
                return;
            }

            Transform origin = trackingOrigin != null ? trackingOrigin : transform;
            PalmPosition = origin.TransformPoint(palm.position);
            Vector3 knuckleAxis = origin.TransformDirection(index.position - little.position);
            Vector3 heading = Vector3.ProjectOnPlane(knuckleAxis, dial.up).normalized;
            Vector3 local = dial.InverseTransformPoint(PalmPosition);
            bool inside = new Vector2(local.x, local.z).magnitude <= touchRadius &&
                          Mathf.Abs(local.y) <= touchHeight;

            if (!inside || heading.sqrMagnitude < 0.1f)
            {
                Release();
                UpdateVisuals();
                return;
            }

            if (!Touching)
            {
                Touching = true;
                contactPosition = PalmPosition;
                contactHeading = heading;
                lastAngle = 0f;
                accumulatedAngle = 0f;
                lastContactStep = 0;
            }

            Vector3 displacement = dial.InverseTransformDirection(PalmPosition - contactPosition);
            // Downward motion is a press; a small release margin avoids flicker.
            float depth = -displacement.y;
            Pressing = Pressing ? depth >= pressTravel * 0.65f : depth >= pressTravel;

            Vector2 planar = new Vector2(displacement.x, displacement.z);
            if (planar.magnitude >= tiltTravel)
            {
                Tilt = Mathf.Abs(planar.x) > Mathf.Abs(planar.y)
                    ? (planar.x > 0 ? TiltDirection.Right : TiltDirection.Left)
                    : (planar.y > 0 ? TiltDirection.Forward : TiltDirection.Back);
            }
            else if (planar.magnitude < tiltTravel * 0.65f)
                Tilt = TiltDirection.None;

            float angle = Vector3.SignedAngle(contactHeading, heading, dial.up);
            accumulatedAngle += Mathf.DeltaAngle(lastAngle, angle);
            lastAngle = angle;
            RotationDegrees = accumulatedAngle;
            int steps = Mathf.RoundToInt(accumulatedAngle / rotationStepDegrees);
            RotationSteps += steps - lastContactStep;
            lastContactStep = steps;

            UpdateVisuals();
        }

        void Release()
        {
            Touching = false;
            Pressing = false;
            Tilt = TiltDirection.None;
            RotationDegrees = 0f;
        }

        void UpdateVisuals()
        {
            if (indicatorMaterial != null)
                indicatorMaterial.color = Pressing ? new Color(1f, 0.45f, 0.18f)
                    : Touching ? new Color(0.25f, 0.95f, 0.76f)
                    : new Color(0.35f, 0.48f, 0.7f);
            if (dialTop != null)
                dialTop.localRotation = Quaternion.Euler(0f, RotationDegrees, 0f);
        }
    }
}
