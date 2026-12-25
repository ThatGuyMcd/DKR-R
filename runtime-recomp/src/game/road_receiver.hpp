#pragma once

// Road Shadows receiver geometry from Track Lab, shared by both US revisions.
namespace dkr::road {
/* Receiver selection and local deck frame. Units are native game coordinates. */
typedef struct {
    float x, y, z;
} V;
typedef struct {
    V n;
    float w;
} Plane;
typedef struct {
    float x, y, z, unused;
} Pt;
typedef struct {
    V centre, normal, right, back;
    float distance;
    int found;
} Foot;
static float mag(float x) {
    return x < 0 ? -x : x;
}
static float clamp(float x, float a, float b) {
    return x < a ? a : x > b ? b : x;
}
static V add(V a, V b) {
    return V{a.x + b.x, a.y + b.y, a.z + b.z};
}
static V scale(V a, float x) {
    return V{a.x * x, a.y * x, a.z * x};
}
static V mad(V a, V b, float s) {
    return add(a, scale(b, s));
}
static V cross(V a, V b) {
    return V{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static float dot(V a, V b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static V unit(V v) {
    float x = dot(v, v);
    if (!(x > .00001f && x < 9))
        return V{0, 0, 0};
    float n = .5f * (1 + x);
    for (int i = 0; i < 5; i++)
        n = .5f * (n + x / n);
    return scale(v, 1 / n);
}
static float wave(int a) {
    int q = (short)a;
    if (q > 16384)
        q = 32768 - q;
    if (q < -16384)
        q = -32768 - q;
    float t = q * .00009587379924f, k = t * t;
    return t * (1 + k * (-.16666667f + k * (.008333331f + k * (-.000198409f + k * .000002752f))));
}
static V kart_up(short yaw, short pitch, short roll) {
    float sy = wave(yaw), cy = wave(yaw + 16384), sp = wave(pitch), cp = wave(pitch + 16384), sr = wave(roll),
          cr = wave(roll + 16384);
    return unit(V{sp * sy * cr - sr * cy, cr * cp, sp * cy * cr + sr * sy});
}
static int within(const Pt* a, V p) {
    float ax = a[1].x - a->x, az = a[1].z - a->z, bx = a[2].x - a->x, bz = a[2].z - a->z;
    float dx = p.x - a->x, dz = p.z - a->z, det = ax * bz - az * bx;
    if (mag(det) < .001f)
        return 0;
    float s = (dx * bz - dz * bx) / det, t = (ax * dz - az * dx) / det;
    return s >= -.00005f && t >= -.00005f && s + t <= 1.00005f;
}
/* The three XZ points arrive before DKR merges corners. The plane, not
 * the host's current camera or a previously rendered bridge, gives height. */
static void consider(Foot* f, V origin, V up, Plane plane, const Pt* face) {
    float d = dot(plane.n, up);
    if (!(mag(d) > .32f && mag(d) < 1.02f))
        return;
    float distance = (dot(plane.n, origin) + plane.w) / d;
    if (!(distance >= .05f && distance < f->distance))
        return;
    V p = mad(origin, up, -distance);
    if (!within(face, p))
        return;
    f->distance = distance;
    f->normal = d < 0 ? scale(plane.n, -1) : plane.n;
    f->centre = p;
    f->found = 1;
}
typedef struct {
    Plane plane;
    Pt xyz[3];
} Face;
/* Keep the footprint over the same sheet of road. A distant stacked
 * surface cannot validate a corner extending over the edge of a bridge. */
static int covered(const Face* faces, int count, const Foot* f, V p) {
    for (int i = 0; i < count; i++) {
        Plane q = faces[i].plane;
        if (mag(dot(q.n, f->normal)) < .74f || mag(q.n.y) < .28f)
            continue;
        if (mag(dot(p, q.n) + q.w) > 2.6f)
            continue;
        if (within(faces[i].xyz, p))
            return 1;
    }
    return 0;
}
static int fits(const Face* faces, int count, const Foot* f, float radius) {
    for (int i = 0; i < 8; i++) {
        int a = i < 3 ? 1 : i == 3 || i == 7 ? 0 : -1;
        int b = i == 0 || i == 6 || i == 7 ? -1 : i == 1 || i == 5 ? 0 : 1;
        if (!covered(faces, count, f, mad(mad(f->centre, f->right, a * radius), f->back, b * radius)))
            return 0;
    }
    return 1;
}
static float footprint(const Face* faces, int count, const Foot* f, float full) {
    if (fits(faces, count, f, full))
        return full;
    float low = 0, high = full;
    for (int i = 0; i < 3; i++) {
        float r = (low + high) * .5f;
        if (fits(faces, count, f, r))
            low = r;
        else
            high = r;
    }
    return low;
}
static int frame(Foot* f, short yaw, short pitch, int loop) {
    if (!f->found)
        return 0;
    float sy = wave(yaw), cy = wave(yaw + 16384), sp = wave(pitch), cp = wave(pitch + 16384);
    V back = loop ? V{cp * sy, -sp, cp * cy} : V{sy, 0, cy};
    f->right = unit(cross(f->normal, back));
    f->back = unit(cross(f->right, f->normal));
    if (dot(f->right, f->right) < .9f || dot(f->back, f->back) < .9f)
        return 0;
    /* On steep walls the Modern renderer normalises both texture axes by
       their XZ lengths. Put the long diagonal in the fall line, so neither
       texture tangent can collapse to zero and stretch across the map. */
    if (loop && mag(f->normal.y) < .99f) {
        V across = unit(cross(f->normal, V{0, 1, 0})), slope = cross(across, f->normal);
        float a = dot(f->right, across) < 0 ? -.70710678f : .70710678f;
        float b = dot(f->right, slope) < 0 ? -.70710678f : .70710678f;
        f->right = add(scale(across, a), scale(slope, b));
        f->back = cross(f->right, f->normal);
    }
    return 1;
}
} // namespace dkr::road
