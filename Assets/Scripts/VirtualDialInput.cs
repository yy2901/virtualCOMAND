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
        public Transform dial;
        public Renderer dialRenderer;

        [Header("Detection thresholds, meters / degrees")]
        [Range(0.01f, 0.10f)] public float pressTravel = 0.045f;
        [Range(0.01f, 0.15f)] public float tiltTravel = 0.065f;
        [Range(5f, 45f)] public float rotationStepDegrees = 18f;
        [Range(0.06f, 0.14f)] public float gripDistance = 0.105f;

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
        Material dialMaterial;

        void Start()
        {
            if (dialRenderer != null)
                dialMaterial = dialRenderer.material;
            if (dial != null)
                dial.gameObject.SetActive(false);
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
                if (dial != null) dial.gameObject.SetActive(false);
                return;
            }

            XRHand hand = hands.rightHand;
            bool havePalm = hand.GetJoint(XRHandJointID.Palm).TryGetPose(out Pose palm);
            bool haveIndex = hand.GetJoint(XRHandJointID.IndexMetacarpal).TryGetPose(out Pose index);
            bool haveLittle = hand.GetJoint(XRHandJointID.LittleMetacarpal).TryGetPose(out Pose little);
            bool haveIndexTip = hand.GetJoint(XRHandJointID.IndexTip).TryGetPose(out Pose indexTip);
            bool haveMiddleTip = hand.GetJoint(XRHandJointID.MiddleTip).TryGetPose(out Pose middleTip);
            HandTracked = havePalm && haveIndex && haveLittle && haveIndexTip && haveMiddleTip;
            if (!HandTracked)
            {
                Release();
                dial.gameObject.SetActive(false);
                return;
            }

            Transform origin = trackingOrigin != null ? trackingOrigin : transform;
            PalmPosition = origin.TransformPoint(palm.position);
            dial.gameObject.SetActive(true);
            Vector3 target = PalmPosition + Vector3.down * 0.075f;
            float follow = 1f - Mathf.Exp(-18f * Time.deltaTime);
            dial.position = Vector3.Lerp(dial.position, target, follow);
            dial.rotation = Quaternion.identity;

            // A curled index and middle finger indicate that the imaginary knob is held.
            bool gripping = Vector3.Distance(indexTip.position, palm.position) < gripDistance &&
                            Vector3.Distance(middleTip.position, palm.position) < gripDistance * 1.1f;
            Vector3 knuckleAxis = origin.TransformDirection(index.position - little.position);
            Vector3 heading = Vector3.ProjectOnPlane(knuckleAxis, Vector3.up).normalized;
            if (!gripping || heading.sqrMagnitude < 0.1f)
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

            Vector3 displacement = PalmPosition - contactPosition;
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

            float angle = Vector3.SignedAngle(contactHeading, heading, Vector3.up);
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
            if (dialMaterial != null)
                dialMaterial.color = Pressing ? new Color(1f, 0.45f, 0.18f)
                    : Touching ? new Color(0.25f, 0.95f, 0.76f)
                    : new Color(0.24f, 0.35f, 0.48f);
        }
    }
}
