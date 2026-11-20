using System.Collections.Generic;
using UnityEngine;
using UnityEngine.XR.Hands;

namespace VirtualComand
{
    /// <summary>Draws every tracked joint and its parent bone for both hands.</summary>
    public sealed class HandJointsVisual : MonoBehaviour
    {
        public Transform trackingOrigin;

        XRHandSubsystem hands;
        readonly List<XRHandSubsystem> availableHands = new List<XRHandSubsystem>();
        HandVisual left;
        HandVisual right;

        void Start()
        {
            left = new HandVisual("Left", transform, new Color(0.32f, 0.73f, 1f));
            right = new HandVisual("Right", transform, new Color(1f, 0.75f, 0.35f));
        }

        void Update()
        {
            if (hands == null || !hands.running)
            {
                availableHands.Clear();
                SubsystemManager.GetSubsystems(availableHands);
                hands = availableHands.Find(candidate => candidate.running);
            }

            Transform origin = trackingOrigin != null ? trackingOrigin : transform;
            if (hands == null || !hands.running)
            {
                left.Hide();
                right.Hide();
                return;
            }
            left.Update(hands.leftHand, origin);
            right.Update(hands.rightHand, origin);
        }

        sealed class HandVisual
        {
            readonly GameObject[] joints;
            readonly GameObject[] bones;
            readonly Vector3[] positions;
            readonly bool[] valid;

            public HandVisual(string name, Transform parent, Color color)
            {
                int count = (int)XRHandJointID.EndMarker - (int)XRHandJointID.Wrist;
                joints = new GameObject[count];
                bones = new GameObject[count];
                positions = new Vector3[count];
                valid = new bool[count];
                var root = new GameObject(name + " Hand Joints").transform;
                root.SetParent(parent, false);
                var material = new Material(Shader.Find("Unlit/Color"));
                material.color = color;
                for (int i = 0; i < count; i++)
                {
                    var id = (XRHandJointID)((int)XRHandJointID.Wrist + i);
                    joints[i] = GameObject.CreatePrimitive(PrimitiveType.Sphere);
                    joints[i].name = id.ToString();
                    joints[i].transform.SetParent(root, false);
                    joints[i].GetComponent<Renderer>().sharedMaterial = material;
                    Object.Destroy(joints[i].GetComponent<Collider>());
                    joints[i].SetActive(false);
                    if (id == XRHandJointID.Wrist) continue;
                    bones[i] = GameObject.CreatePrimitive(PrimitiveType.Cylinder);
                    bones[i].name = id + " Bone";
                    bones[i].transform.SetParent(root, false);
                    bones[i].GetComponent<Renderer>().sharedMaterial = material;
                    Object.Destroy(bones[i].GetComponent<Collider>());
                    bones[i].SetActive(false);
                }
            }

            public void Hide()
            {
                for (int i = 0; i < joints.Length; i++)
                {
                    joints[i].SetActive(false);
                    if (bones[i] != null) bones[i].SetActive(false);
                }
            }

            public void Update(XRHand hand, Transform origin)
            {
                if (!hand.isTracked) { Hide(); return; }
                for (int i = 0; i < joints.Length; i++)
                {
                    var id = (XRHandJointID)((int)XRHandJointID.Wrist + i);
                    var joint = hand.GetJoint(id);
                    valid[i] = joint.TryGetPose(out Pose pose);
                    joints[i].SetActive(valid[i]);
                    if (!valid[i]) continue;
                    positions[i] = origin.TransformPoint(pose.position);
                    joints[i].transform.position = positions[i];
                    float radius = joint.TryGetRadius(out float reported) ? Mathf.Clamp(reported, 0.005f, 0.016f) : 0.008f;
                    joints[i].transform.localScale = Vector3.one * radius * 2f;
                }
                for (int i = 0; i < bones.Length; i++)
                {
                    if (bones[i] == null) continue;
                    var id = (XRHandJointID)((int)XRHandJointID.Wrist + i);
                    int parent = (int)ParentOf(id) - (int)XRHandJointID.Wrist;
                    bool show = valid[i] && valid[parent];
                    bones[i].SetActive(show);
                    if (!show) continue;
                    Vector3 span = positions[i] - positions[parent];
                    bones[i].transform.position = (positions[i] + positions[parent]) * 0.5f;
                    bones[i].transform.rotation = Quaternion.FromToRotation(Vector3.up, span);
                    bones[i].transform.localScale = new Vector3(0.007f, span.magnitude * 0.5f, 0.007f);
                }
            }

            static XRHandJointID ParentOf(XRHandJointID id)
            {
                if (id == XRHandJointID.Palm) return XRHandJointID.Wrist;
                if (id == XRHandJointID.ThumbMetacarpal || id == XRHandJointID.IndexMetacarpal ||
                    id == XRHandJointID.MiddleMetacarpal || id == XRHandJointID.RingMetacarpal ||
                    id == XRHandJointID.LittleMetacarpal) return XRHandJointID.Palm;
                return id - 1;
            }
        }
    }
}
