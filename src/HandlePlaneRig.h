#pragma once

#include "OVR_Math.h"

#include <algorithm>
#include <cmath>

struct HandlePlaneRig {
    OVR::Vector3f masterLocal = OVR::Vector3f(0, 0, -0.038f);
    OVR::Vector3f sizeLocal = OVR::Vector3f(0, 0, 0.038f);
    OVR::Vector3f slaveFromSize = OVR::Vector3f(0.038f, 0, -0.038f);
    bool masterTouched = false;
    bool sizeTouched = false;
    bool slaveTouched = false;
    bool fitted = false;

    // A surface pulled off the palm already has well-defined master and size
    // points (its two opposite edges), so the slave alone can tilt it.
    static HandlePlaneRig FromPalm(float radius) {
        HandlePlaneRig rig;
        rig.masterLocal = OVR::Vector3f(0, 0, -radius);
        rig.sizeLocal = OVR::Vector3f(0, 0, radius);
        rig.slaveFromSize = OVR::Vector3f(radius, 0, -radius);
        rig.masterTouched = true;
        rig.sizeTouched = true;
        return rig;
    }

    OVR::Vector3f SlaveLocal() const { return sizeLocal + slaveFromSize; }
    int Count() const { return int(masterTouched) + int(sizeTouched) + int(slaveTouched); }

    void SetSizeFromTip(const OVR::Posef& master, const OVR::Vector3f& tip) {
        sizeLocal = OVR::Matrix4f(master).Inverted().Transform(tip);
        sizeTouched = true;
    }

    void SetSlaveFromTip(const OVR::Posef& master, const OVR::Vector3f& tip) {
        slaveFromSize = OVR::Matrix4f(master).Inverted().Transform(tip) - sizeLocal;
        slaveTouched = true;
    }

    void Fit(const OVR::Posef& master, OVR::Posef& surface, float& halfSize) {
        using namespace OVR;
        const Matrix4f root(master);
        const Vector3f a = root.Transform(masterLocal);
        const Vector3f b = root.Transform(sizeLocal);
        const Vector3f c = root.Transform(SlaveLocal());
        const Vector3f ab = b - a;
        const float span = ab.Length();
        if (span < 0.010f) return;
        // Master and size define the two opposite edge points and the fixed
        // in-plane forward axis. The slave may tilt the normal around this
        // axis, but cannot introduce rotation about the surface normal.
        const Vector3f forward = (a - b) / span;
        const Vector3f oldNormal = surface.Rotation.Rotate(Vector3f(0, 1, 0));
        Vector3f normal = oldNormal;
        normal -= forward * normal.Dot(forward);
        if (normal.LengthSq() < 1e-4f)
            normal = Vector3f(0, 1, 0) - forward * forward.y;
        if (normal.LengthSq() < 1e-4f)
            normal = Vector3f(1, 0, 0) - forward * forward.x;
        normal = normal.Normalized();
        fitted = false;
        if (Count() == 3) {
            Vector3f threePointNormal = ab.Cross(c - a);
            const float area = threePointNormal.Length();
            if (area > 0.0005f &&
                area > ab.Length() * (c - a).Length() * 0.15f) {
                threePointNormal /= area;
                if (threePointNormal.Dot(normal) < 0) threePointNormal = -threePointNormal;
                normal = threePointNormal;
                fitted = true;
            }
        }
        halfSize = span * 0.5f;
        surface = Posef(Quatf::LookRotation(forward, normal), (a + b) * 0.5f);
    }

    // Keep the slave on the surface's outline, like master and size. Any
    // in-plane point off the master-size axis spans the same plane, so this
    // changes only where the slave is drawn and picked, never the fit.
    void SnapSlaveToOutline(const OVR::Posef& master, const OVR::Posef& surface,
                            float halfSize, bool square) {
        using namespace OVR;
        if (halfSize <= 0.0f) return;
        const Matrix4f root(master);
        const Matrix4f surfaceMatrix(surface);
        Vector3f local = surfaceMatrix.Inverted().Transform(root.Transform(SlaveLocal()));
        float dx = local.x, dz = local.z;
        const float length = std::hypot(dx, dz);
        if (length < 1e-4f) {
            dx = 1.0f;
            dz = 0.0f;
        } else {
            dx /= length;
            dz /= length;
        }
        const float scale = square ? halfSize / std::max(std::fabs(dx), std::fabs(dz))
                                   : halfSize;
        local = Vector3f(dx * scale, 0.0f, dz * scale);
        slaveFromSize = root.Inverted().Transform(surfaceMatrix.Transform(local)) - sizeLocal;
    }
};
