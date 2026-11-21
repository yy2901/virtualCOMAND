using System.Collections.Generic;
using UnityEngine;
using UnityEngine.XR.Hands;

namespace VirtualComand
{
    public sealed class VirtualDialInput : MonoBehaviour
    {
        public enum TiltDirection { None, Left, Right, Forward, Back }

        public Transform trackingOrigin;
        public Transform dial;
        public Renderer dialRenderer;

        [Header("Gesture thresholds")]
        [Range(0.01f, 0.10f)] public float pressTravel = 0.045f;
        [Range(0.01f, 0.15f)] public float tiltTravel = 0.065f;
        [Range(5f, 45f)] public float rotationStepDegrees = 18f;
        [Range(0.06f, 0.14f)] public float gripDistance = 0.105f;

        public bool HandTracked { get; private set; }
        public bool OpenPalm { get; private set; }
        public int ExtendedFingers { get; private set; }
        public bool ThumbExtended { get; private set; }
        public bool DialPlaced { get; private set; }
        public float PlacementProgress { get; private set; }
        public bool Touching { get; private set; }
        public bool Pressing { get; private set; }
        public TiltDirection Tilt { get; private set; }
        public int RotationSteps { get; private set; }
        public float RotationDegrees { get; private set; }
        public Vector3 PalmPosition { get; private set; }

        const float StableSeconds = 0.55f;
        const float StablePosition = 0.018f;
        const float StableAngle = 10f;
        const float TouchRadius = 0.16f;
        const float TouchHeight = 0.12f;

        XRHandSubsystem hands;
        readonly List<XRHandSubsystem> availableHands = new List<XRHandSubsystem>();
        Material dialMaterial;
        bool placementArmed = true;
        float stableSince = -1f;
        Vector3 stablePalm;
        Vector3 stableNormal;
        Vector3 stableForward;
        Vector3 contactPosition;
        Vector3 contactHeading;
        float lastAngle;
        float accumulatedAngle;
        int lastContactStep;

        void Start()
        {
            if (dialRenderer != null) dialMaterial = dialRenderer.material;
            if (dial != null) dial.gameObject.SetActive(false);
        }

        void Update()
        {
            if (hands == null || !hands.running)
            {
                availableHands.Clear();
                SubsystemManager.GetSubsystems(availableHands);
                hands = availableHands.Find(candidate => candidate.running);
            }

            if (dial == null || hands == null || !hands.running || !hands.rightHand.isTracked)
            {
                HandTracked = false;
                OpenPalm = false;
                ExtendedFingers = 0;
                ThumbExtended = false;
                placementArmed = true;
                stableSince = -1f;
                PlacementProgress = 0f;
                Release();
                UpdateVisuals();
                return;
            }

            XRHand hand = hands.rightHand;
            if (!PoseOf(hand, XRHandJointID.Palm, out Pose palm) ||
                !PoseOf(hand, XRHandJointID.Wrist, out Pose wrist) ||
                !PoseOf(hand, XRHandJointID.IndexMetacarpal, out Pose index) ||
                !PoseOf(hand, XRHandJointID.MiddleMetacarpal, out Pose middle) ||
                !PoseOf(hand, XRHandJointID.LittleMetacarpal, out Pose little))
            {
                HandTracked = false;
                OpenPalm = false;
                ExtendedFingers = 0;
                ThumbExtended = false;
                stableSince = -1f;
                PlacementProgress = 0f;
                Release();
                UpdateVisuals();
                return;
            }

            HandTracked = true;
            Transform origin = trackingOrigin != null ? trackingOrigin : transform;
            PalmPosition = origin.TransformPoint(palm.position);
            Vector3 normal = Vector3.Cross(index.position - little.position,
                middle.position - wrist.position).normalized;
            Vector3 forward = Vector3.ProjectOnPlane(
                origin.TransformDirection(middle.position - wrist.position),
                origin.TransformDirection(normal)).normalized;
            normal = origin.TransformDirection(normal);

            ExtendedFingers = CountExtended(hand, palm.position);
            OpenPalm = normal.sqrMagnitude > 0.5f && forward.sqrMagnitude > 0.5f &&
                       ExtendedFingers == 5;
            if (OpenPalm)
            {
                UpdatePlacement(normal, forward);
                Release();
                UpdateVisuals();
                return;
            }

            placementArmed = true;
            stableSince = -1f;
            PlacementProgress = 0f;
            if (!DialPlaced || !PoseOf(hand, XRHandJointID.IndexTip, out Pose indexTip) ||
                !PoseOf(hand, XRHandJointID.MiddleTip, out Pose middleTip))
            {
                Release();
                UpdateVisuals();
                return;
            }

            bool gripping = Vector3.Distance(indexTip.position, palm.position) < gripDistance &&
                            Vector3.Distance(middleTip.position, palm.position) < gripDistance * 1.1f;
            Vector3 offset = PalmPosition - dial.position;
            bool nearDial = Vector3.ProjectOnPlane(offset, dial.up).magnitude <= TouchRadius &&
                            Mathf.Abs(Vector3.Dot(offset, dial.up)) <= TouchHeight;
            Vector3 heading = Vector3.ProjectOnPlane(
                origin.TransformDirection(index.position - little.position), dial.up).normalized;
            if (!gripping || !nearDial || heading.sqrMagnitude < 0.1f)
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

            Vector3 movement = PalmPosition - contactPosition;
            float depth = -Vector3.Dot(movement, dial.up);
            Pressing = Pressing ? depth >= pressTravel * 0.65f : depth >= pressTravel;

            Vector2 planar = new Vector2(Vector3.Dot(movement, dial.right),
                Vector3.Dot(movement, dial.forward));
            if (planar.magnitude >= tiltTravel)
                Tilt = Mathf.Abs(planar.x) > Mathf.Abs(planar.y)
                    ? (planar.x > 0f ? TiltDirection.Right : TiltDirection.Left)
                    : (planar.y > 0f ? TiltDirection.Forward : TiltDirection.Back);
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

        void UpdatePlacement(Vector3 normal, Vector3 forward)
        {
            if (!placementArmed) return;
            bool moved = stableSince < 0f ||
                Vector3.Distance(PalmPosition, stablePalm) > StablePosition ||
                Vector3.Angle(normal, stableNormal) > StableAngle ||
                Vector3.Angle(forward, stableForward) > StableAngle;
            if (moved)
            {
                stableSince = Time.time;
                stablePalm = PalmPosition;
                stableNormal = normal;
                stableForward = forward;
            }
            PlacementProgress = Mathf.Clamp01((Time.time - stableSince) / StableSeconds);
            if (PlacementProgress < 1f) return;

            dial.SetPositionAndRotation(PalmPosition + normal * (dial.lossyScale.y + 0.01f),
                Quaternion.LookRotation(forward, normal));
            dial.gameObject.SetActive(true);
            DialPlaced = true;
            placementArmed = false;
            Debug.Log("Virtual dial placed at " + dial.position);
        }

        int CountExtended(XRHand hand, Vector3 palm)
        {
            ThumbExtended = ThumbIsOpen(hand, palm);
            int count = ThumbExtended ? 1 : 0;
            if (Extended(hand, palm, XRHandJointID.IndexProximal,
                XRHandJointID.IndexIntermediate, XRHandJointID.IndexDistal, XRHandJointID.IndexTip)) count++;
            if (Extended(hand, palm, XRHandJointID.MiddleProximal,
                XRHandJointID.MiddleIntermediate, XRHandJointID.MiddleDistal, XRHandJointID.MiddleTip)) count++;
            if (Extended(hand, palm, XRHandJointID.RingProximal,
                XRHandJointID.RingIntermediate, XRHandJointID.RingDistal, XRHandJointID.RingTip)) count++;
            if (Extended(hand, palm, XRHandJointID.LittleProximal,
                XRHandJointID.LittleIntermediate, XRHandJointID.LittleDistal, XRHandJointID.LittleTip)) count++;
            return count;
        }

        static bool ThumbIsOpen(XRHand hand, Vector3 palm)
        {
            if (!PoseOf(hand, XRHandJointID.ThumbTip, out Pose tip) ||
                !PoseOf(hand, XRHandJointID.IndexMetacarpal, out Pose index) ||
                !PoseOf(hand, XRHandJointID.LittleMetacarpal, out Pose little)) return false;
            float palmWidth = Vector3.Distance(index.position, little.position);
            return Extended(hand, palm, XRHandJointID.ThumbMetacarpal,
                       XRHandJointID.ThumbProximal, XRHandJointID.ThumbDistal,
                       XRHandJointID.ThumbTip, 0.68f, -1f) &&
                   Vector3.Distance(tip.position, palm) > palmWidth * 0.65f;
        }

        static bool Extended(XRHand hand, Vector3 palm, XRHandJointID aId,
            XRHandJointID bId, XRHandJointID cId, XRHandJointID tipId,
            float minStraightness = 0.76f, float minOutward = 0f)
        {
            if (!PoseOf(hand, aId, out Pose a) || !PoseOf(hand, bId, out Pose b) ||
                !PoseOf(hand, cId, out Pose c) || !PoseOf(hand, tipId, out Pose tip)) return false;
            float length = Vector3.Distance(a.position, b.position) +
                           Vector3.Distance(b.position, c.position) +
                           Vector3.Distance(c.position, tip.position);
            if (length < 0.01f) return false;
            Vector3 reach = tip.position - a.position;
            return reach.magnitude / length > minStraightness &&
                   Vector3.Dot(reach.normalized, (a.position - palm).normalized) > minOutward;
        }

        static bool PoseOf(XRHand hand, XRHandJointID id, out Pose pose) =>
            hand.GetJoint(id).TryGetPose(out pose);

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
