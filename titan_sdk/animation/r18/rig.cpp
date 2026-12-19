#include "animation/r18/rig.hpp"
#include "heavy_steps.hpp"
#include "tempest_steps.hpp"
#include "skeleton/math.hpp"

#include <algorithm>
#include <cmath>

namespace r18 {
namespace {
using character::math::Affine;
using character::math::Quat;
using character::math::Vec;
using Parents = std::array<int32_t, 72>;

// Joint slots of the validated XY07 R18 skin. Mesh tiers share this layout.
enum { root = 0, pelvis = 1, spine = 2, chest = 3, pack = 4, cradle = 5, neck = 54, head = 55 };
struct Side {
    int sign, clavicle, thigh, apron, toe, booster;
};
constexpr Side sides[] = {{1, 10, 56, 62, 66, 6}, {-1, 32, 59, 64, 69, 8}};
constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1};
constexpr double pi = 3.14159265358979323846;
constexpr double rad(double x) { return x * (pi / 180); }
constexpr double deg(double x) { return x * (180 / pi); }
constexpr double sq(double x) { return x * x; }
double sat(double x) { return std::clamp(x, 0., 1.); }
double lerp(double x, double y, double u) { return (1 - u) * x + u * y; }
double smooth(double x, double a, double b) {
    const double t = sat((x - a) / (b - a));
    return t * t * t * (t * (6 * t - 15) + 10);
}
double pulse(double x, double a, double b, double c) {
    return smooth(x, a, b) * (1 - smooth(x, b, c));
}

Vec position(const Pose& p, int i) { return Vec::load(p.data() + 10 * i); }
Quat rotation(const Pose& p, int i) { return Quat::load(p.data() + 10 * i + 3); }
void setPosition(Pose& p, int i, Vec v) { v.store(p.data() + 10 * i); }
void setRotation(Pose& p, int i, Quat q) { q.store(p.data() + 10 * i + 3); }
Affine joint(const Pose& p, int i) {
    return Affine::local(position(p, i), rotation(p, i), Vec::load(p.data() + 10 * i + 7));
}
Affine frame(const Pose& p, const Parents& parents, int i) {
    Affine m = joint(p, i);
    while ((i = parents[i]) >= 0) m = joint(p, i) * m;
    return m;
}

Quat zxy(double x, double y, double z) {
    return Quat::axis(Z, z) * Quat::axis(X, x) * Quat::axis(Y, y);
}
Quat zyx(double x, double y, double z) {
    return Quat::axis(Z, z) * Quat::axis(Y, y) * Quat::axis(X, x);
}
Quat yxz(double x, double y, double z) {
    return Quat::axis(Y, y) * Quat::axis(X, x) * Quat::axis(Z, z);
}
// All FK controls are relative to the exported local bind orientation.
void rotate(Pose& p, int i, Quat delta) {
    setRotation(p, i, rotation(p, i) * delta);
}

struct Target { Vec p; Quat q; };

// Shared two-link solve for walking and the transfer to a presentation pose.
// Use matrix columns for forward kinematics so the lengths and the straight-
// knee threshold agree with the GLB even at float32 bind precision.
void solve(Pose& p, int i, const Affine& hip, const Affine& upper,
           const Target& target, Vec pole) {
    const Affine lower = upper * joint(p, i + 1);
    const Vec a = upper.p, b = lower.p, c = lower.point(position(p, i + 2));
    const double l1 = (a - b).length(), l2 = (c - b).length();
    const double epsilon2 = sq((l1 + l2) * 1e-5);
    Vec axis = target.p - a;
    const double distance = axis.length();
    const bool straight = distance >= (l1 + l2) * (1 - 1e-7);
    // R18 knee limits: 0 to 115 degrees.
    const double minimum = std::sqrt(l1*l1 + l2*l2 + 2*l1*l2*std::cos(rad(115)));
    const double len = straight ? l1 + l2 : std::clamp(distance, minimum, l1 + l2);
    axis = (axis.length2() < epsilon2 ? c - a : axis).unit();
    Vec bend = pole - a;
    bend = bend - axis * bend.dot(axis);
    if (bend.length2() < epsilon2) {
        bend = b - a;
        bend = bend - axis * bend.dot(axis);
        if (bend.length2() < epsilon2) bend = axis.cross(std::abs(axis.x) < .8 ? X : Z);
    }
    bend = bend.unit();
    const double along = straight ? l1 : (len*len + l1*l1 - l2*l2) / (2*len);
    const Vec knee = a + axis * along + bend * std::sqrt(std::max(0., l1*l1 - along*along));
    const Vec end = a + axis * len;
    const Vec normal = bend.cross(axis).unit();
    const auto aim = [normal](Vec direction) {
        const Vec y = direction.unit();
        return Affine{y.cross(normal).unit(), y, normal, {}}.rotation();
    };
    setRotation(p, i, hip.rotation().inverse() * aim(knee - a));
    const Affine thigh = hip * joint(p, i);
    setRotation(p, i + 1, thigh.rotation().inverse() * aim(end - knee));
    const Affine shin = thigh * joint(p, i + 1);
    setRotation(p, i + 2, shin.rotation().inverse() * target.q);
}

// The shoe's +Y axis runs along the sole. Preserve the toe tip when the
// forefoot flexes, and pivot around the heel on the opposite contact edge.
void rollFoot(Target& f, double pitch, double flex) {
    const Vec pivot = pitch > 0 ? Vec{0, -1.339, -1.616998} : Vec{0, 1.76, -.57};
    const Quat delta = Quat::axis(X, pitch);
    Vec before = pivot, after = pivot;
    if (pitch < 0) {
        const Vec tip = Vec{0, 2.644, -1.616998} - pivot;
        before = before + tip;
        after = after + Quat::axis(X, flex).rotate(tip);
    }
    f.p = f.q.rotate(before - delta.rotate(after));
    f.q = f.q * delta;
}

// The actor and the event sampler share one shoe trajectory. R19 retains
// the 32-frame contact windows and softer opening/closing arc of the study.
Target shoe(const Step& step, const double* ankle, int s, double u, double scale, double& toe) {
    const auto& a = step.a;
    const auto& b = step.b;
    const auto& c = step.c;
    const Vec rest = Vec::load(ankle);
    const bool moving = s == step.swing;
    const bool boundary = step.opening || step.closing;
    const double amount = (step.before + step.after) / 2;
    const double t = !moving ? 0 : step.weighted ? smooth(u, .075, .925) : smooth(u, .07, .93);
    const double arc = !moving ? 0 : sq(std::sin(pi * sat(step.weighted ? (u - .075) / .85 : (u - .07) / .86)));
    // Distribute a pivot over the airborne part of the stride. Using the
    // translation ease for a 60-degree turn snaps the knee around at midstep.
    // The correction and its velocity vanish at both planted endpoints.
    // The correction ends at the earliest landing (frame 29) so even the
    // reported heel impact and the last few degrees of foot roll match.
    double swivel = t;
    if (step.weighted && moving && c.yaw != a.yaw) {
        const double v = sat((32*u - 3) / 26);
        const double w = v * (1 - v);
        swivel += 11 * w*w*w * (1 - 2*v);
    }
    const double heading = moving ? lerp(a.yaw, c.yaw, swivel) : b.yaw;
    const double narrow = moving ? lerp(a.narrow, c.narrow, t) : b.narrow;
    const double width = step.weighted ? lerp(rest.x, s * 1.77, narrow) + s * .19 * arc :
                                        lerp(rest.x, s * 1.83, narrow) + s * .17 * arc;
    double lift = (.44 + .40 * amount) * arc;
    double push = (boundary ? 4. : 10.) * amount * pulse(u, 0, .30, .66);
    if (step.weighted) {
        lift = boundary ? .36 * std::pow(arc, 1.55) : .67 * arc;
        push = boundary ? 2.9 * pulse(u, .08, .46, .70) : 10 * pulse(u, 0, .29, .65);
    }
    toe = moving ? rad(push) : 0;
    const double strike = moving ? 5.5 * (step.weighted ? 1. : amount) * pulse(u, .55, .79, 1) : 0;
    Target f{{}, Quat::axis(Y, heading - s * rad(3) * narrow) * Quat::load(ankle + 3)};
    if (moving) rollFoot(f, rad(strike - push), toe);
    const double sn = std::sin(heading), cs = std::cos(heading);
    f.p.x += width * cs + rest.z * sn;
    f.p.z += -width * sn + rest.z * cs;
    f.p.y += rest.y + lift;
    f.p = f.p * scale + Vec{moving ? lerp(a.x, c.x, t) : b.x, 0, moving ? lerp(a.z, c.z, t) : b.z};
    return f;
}

// Apply vertical compliance by refitting both knee hinges on their existing
// planes. The ankle frames and the articulated toes are not low-pass filtered.
void compress(Pose& p, double sink) {
    if (sink < 1e-7) return;
    const Affine base = joint(p, root);
    const Affine original = base * joint(p, pelvis);
    const Vec shift = base.inverseDirection({0, -sink, 0});
    setPosition(p, pelvis, position(p, pelvis) + shift);
    const Affine hip = base * joint(p, pelvis);
    for (auto side : sides) {
        const int i = side.thigh, cap = side.toe + 1;
        const Affine upper = original * joint(p, i);
        const Affine lower = upper * joint(p, i + 1);
        const Affine foot = lower * joint(p, i + 2);
        const Affine moved = hip * joint(p, i);
        const Vec bend = (foot.p - moved.p).cross(upper.z).unit();
        const auto knee = [](Vec a, Vec b, Vec c) {
            return std::acos(std::clamp((b-a).unit().dot((c-b).unit()), -1., 1.));
        };
        const double before = knee(upper.p, lower.p, foot.p);
        solve(p, i, hip, moved, {foot.p, foot.rotation()}, moved.p + bend);
        const Vec pivot = (hip * joint(p, i)).point(position(p, i + 1));
        const double after = knee(moved.p, pivot, foot.p);
        rotate(p, cap, Quat::axis(Z, -.43 * (after - before)));
        p[10 * cap] += .22 * (std::sin(.87 * after) - std::sin(.87 * before));
    }
}

// The five finger controls are in key order (index, middle, ring, little,
// thumb), which differs from the exported joint order. Ring and little have
// one extra palm link.
void arm(Pose& p, Side side, double swing, double weight, double phase, double ease,
         double rock, bool weighted, double transfer) {
    const int i = side.clavicle, s = side.sign;
    const double drive = s * swing * (.35 + .65 * weight);
    // The heavier shell follows the shoulder. Let the forearm continue
    // forward briefly after the upper arm starts its return.
    const double reach = drive * std::cos(phase - (weighted ? .25 : .16));
    const double flex = ease * (1 + (weighted ? 15.7 : 13.8) * reach);
    const double raise = ease * ((weighted ? 2.4 : 1.5) + .8 * rock * rock);
    // The outer thigh plates flare as the same-side leg advances. Clear
    // them in an outward arc before the hand swings past the hip.
    const double clearance = weighted ? transfer * (5.1 - 3.3 * s * swing * std::cos(phase + .31)) : 0;
    const double sweep = raise + (s > 0 ? .225 : .09) * std::max(0., flex) + clearance;
    const double elbow = weighted ? ease * (10 + 5.8 * drive * std::cos(phase - .76)) :
                                   ease * (9 + 4.2 * drive * std::cos(phase - .56));
    const double wrist = weighted ? 3.6 * ease * drive * std::cos(phase - 1.02) :
                                   2.8 * ease * drive * std::cos(phase - .84);
    rotate(p, i + 1, zxy(rad(-s * sweep), 0, rad(flex)));
    rotate(p, i + 2, Quat::axis(Z, rad(elbow)));
    rotate(p, i + 3, Quat::axis(X, rad(wrist)));

    constexpr int first[] = {4, 7, 14, 18, 10};
    constexpr int fan[] = {-9, -2, 5, 13, 0};
    constexpr int curl[][3] = {{70,87,54}, {72,88,56}, {71,87,54}, {69,85,54}, {11,48,64}};
    const double grip = ease * (.315 + .026 * reach);
    const double spread = .096 * ease, palm = .8 * grip;
    rotate(p, i + 13, zyx(rad(palm * 3.5), -s * rad(palm * 4.5), 0));
    rotate(p, i + 17, zyx(rad(palm * 7), -s * rad(palm * 10), 0));
    for (int f = 0; f < 5; ++f) {
        const double angle = -s * rad(fan[f]) * (1 - grip) * spread;
        for (int j = 0; j < 3; ++j)
            rotate(p, i + first[f] + j, zyx(rad(curl[f][j] * grip), 0, j ? 0 : angle));
    }
}

// Extract the x and z rotations in ZXY order for the linked shell carriers.
Vec angles(const Pose& bind, const Pose& p, int i) {
    const Affine m = Affine::local({}, rotation(bind, i).inverse() * rotation(p, i));
    const double x = std::asin(std::clamp(m.y.z, -1., 1.));
    const double z = std::abs(m.y.z) < .9999999 ?
        std::atan2(-m.y.x, m.y.y) : std::atan2(m.x.y, m.x.x);
    return {x, 0, z};
}

void shell(Pose& p, int i, Quat ref, double x, double z, Vec offset) {
    setRotation(p, i, ref * zyx(x, 0, z));
    setPosition(p, i, position(p, i) + ref.rotate(offset));
}

void articulation(Pose& p, const Pose& bind, Side side, double toe, double vent) {
    const int s = side.sign, mantle = side.clavicle + 21, apron = side.apron, flank = apron + 1;
    const Vec armAngles = angles(bind, p, side.clavicle + 1);
    const Vec legAngles = angles(bind, p, side.thigh);
    const double a = armAngles.z, h = legAngles.z;
    const double lift = std::min(1.65, std::max({0., a, -s * armAngles.x}));
    shell(p, mantle, rotation(bind, mantle), std::clamp(a * .23, -.21, .36), s * .33 * lift,
          {s * std::min(1.10, .17 * lift + std::max(0., a - .66) * .62),
           .73 * lift, -std::min(.82, std::max(0., a - .51) * .7)});
    const double front = std::max(0., -h);
    // The R18 bind pose already includes a small neutral offset on each skirt.
    shell(p, apron, rotation(bind, apron) * Quat::axis(X, .112),
          std::clamp(h * 1.18 - .112, -1.47, .04), std::clamp(legAngles.x * .67, -.43, .43),
          {0, std::min(.28, front * .3), std::min(.55, .12 + front * .42) - .12});
    shell(p, flank, rotation(bind, flank), std::clamp(h * .26, -.35, .2),
          s * std::min(.85, std::max(0., s * legAngles.x) * 1.15 + front * .17),
          {s * std::min(.59, .105 + front * .47) - s * .105, 0, 0});
    const double clearance = sat(-2 * rotation(p, apron).x - .18);
    setPosition(p, apron, position(p, apron) + Vec{0, .28 * clearance, .34 * clearance});

    const int shin = side.thigh + 1, cap = side.toe + 1;
    const Quat dq = rotation(bind, shin).inverse() * rotation(p, shin);
    const double knee = std::min(2.02, 2 * std::atan2(std::abs(dq.z), std::abs(dq.w)));
    rotate(p, cap, Quat::axis(Z, -.43 * knee));
    p[10 * cap] += .22 * std::sin(.87 * knee);
    rotate(p, side.toe, Quat::axis(X, std::clamp(toe, -.07, .34)));
    rotate(p, side.toe + 2, Quat::axis(Z, -s * std::min(.40, vent + .062 * knee)));
}

void backpack(Pose& p, const Parents& parents) {
    const Affine m = frame(p, parents, cradle);
    constexpr double reach = 15.64 + 1.86, radius = 1.3;
    const double lower = m.p.y - .56 - (1.72 + reach * std::sin(rad(14))) * std::abs(m.x.y);
    const double minimum = std::acos(sat(lower / std::hypot(reach, radius))) +
                           std::atan2(radius, reach) - std::atan2(m.y.y, m.z.y);
    const double pitch = std::clamp(deg(minimum), 10., 82.);
    for (Side side : sides) rotate(p, side.booster, Quat::axis(X, rad(pitch - 10)));
}
} // namespace

Rig::Rig(const int32_t* parents, const Pose& rest) : rest_(rest) {
    std::copy_n(parents, parents_.size(), parents_.begin());
    for (int i = 0; i < 2; ++i) {
        const auto m = frame(rest_, parents_, sides[i].thigh + 2);
        m.p.store(ankles_[i].data());
        m.rotation().store(ankles_[i].data() + 3);
    }
}

void Rig::walk(const Step& step, double u, double scale, double& x, double& z,
               double& yaw, Pose& local) {
    const auto& a = step.a;
    const auto& b = step.b;
    const auto& c = step.c;
    const double wa = .5 * sq(1 - u), wc = .5 * sq(u), wb = 1 - wa - wc;
    x = wa * a.x + wb * b.x + wc * c.x;
    z = wa * a.z + wb * b.z + wc * c.z;
    yaw = wa * a.yaw + wb * b.yaw + wc * c.yaw;
    local = rest_;

    const double phase = pi * u;
    const double ease = step.opening ? smooth(u, 0, .75) : step.closing ? smooth(1 - u, 0, .75) : 1;
    // The next waypoint may be replaced between steps. Interpolate its
    // influence with zero end velocity so a retarget never jerks the arms.
    const double blend = step.weighted ? smooth(u, 0, 1) : u;
    const double weight = lerp(step.before, step.after, blend);
    const double transfer = step.opening ? smooth(u, 0, .56) : step.closing ? smooth(1-u, 0, .57) : 1;
    // Shift onto the support before the other knee reaches its apex.
    // Ease out the phase lead on the last step so the hip settles centrally.
    const double lead = step.closing ? .27 * (1 - blend) : .27;
    const double rock = step.swing * (step.weighted ? transfer * std::sin(phase + lead) :
                                                       std::sin(phase) * ease);
    const double twist = step.swing * std::cos(phase) * ease * (.4 + .6 * weight);
    const double turn = lerp(b.yaw - a.yaw, c.yaw - b.yaw, blend);
    const double sway = (step.weighted ? -.72 - .12 * weight : -.66) * rock;
    const double oscillation = std::cos(2 * phase - .41);
    const double dip = ease * (step.weighted ? .353 + .101 * oscillation : .40 + .11 * oscillation);
    const Affine model = Affine::local({x, 0, z}, Quat::axis(Y, yaw), {scale, scale, scale});
    const Affine base = model * joint(local, root);
    const Vec shift{sway * std::cos(yaw) * scale, -dip * scale, -sway * std::sin(yaw) * scale};
    setPosition(local, pelvis, position(rest_, pelvis) + base.inverseDirection(shift));
    double look = .44 * deg(turn) + 4 * twist, roll = -.85 * rock;
    if (step.weighted) {
        // Acceleration pitches the chest into the stride. Brake against the
        // final plant and let the pack lag, with the head leading a turn.
        const double drive = (step.after - step.before) * sq(std::sin(phase));
        const double counter = ease * step.swing * std::cos(phase - .36);
        const double bank = ease * step.swing * std::sin(phase - .18);
        const double lean = ease * (1.65 + 1.8 * weight) + 1.55 * drive;
        rotate(local, pelvis, yxz(0, rad(4.3 * twist), rad(1.05 * rock)));
        rotate(local, spine, zxy(rad(lean), rad(-7.1 * twist) + .14 * turn, rad(.9 * rock) - .045 * turn));
        rotate(local, chest, zxy(rad(.52 * drive), rad(-2.55 * counter), rad(-.85 * bank)));
        rotate(local, pack, zxy(rad(-1.35 * drive), rad(.95 * bank), rad(-1.55 * counter) - .08 * turn));
        look += 5.6 * ease + .6 * counter;
        roll = -.9 * rock + .035 * deg(turn);
    } else {
        rotate(local, pelvis, Quat::axis(Y, rad(3.8 * twist)));
        rotate(local, spine, zxy(rad(ease * (1.7 + 1.55 * weight)), rad(-7 * twist), rad(1.85 * rock)));
        rotate(local, chest, zxy(0, rad(-1.8 * ease * step.swing * std::cos(phase - .33)), rad(-.65 * rock)));
    }
    rotate(local, neck, Quat::axis(Y, rad(look * .4)));
    rotate(local, head, yxz(rad(-2 * ease), rad(look * .6), rad(roll)));
    const Vec lift = rotation(rest_, head).rotate({0, .12 * sq(roll / 16), 0});
    setPosition(local, head, position(rest_, head) + lift);

    const Affine hip = base * joint(local, pelvis);
    for (int i = 0; i < 2; ++i) {
        const Side side = sides[i];
        arm(local, side, step.swing, weight, phase, ease, rock, step.weighted, transfer);
        double toe;
        const Target f = shoe(step, ankles_[i].data(), side.sign, u, scale, toe);
        Vec forward = f.q.rotate(Y);
        forward.y = 0;
        const Affine upper = hip * joint(local, side.thigh);
        const Vec pole = upper.p.lerp(f.p, .5) + forward.unit() * (6 * scale);
        solve(local, side.thigh, hip, upper, f, pole);
        articulation(local, rest_, side, toe, rad(4 * ease));
    }
    backpack(local, parents_);
}

Contact Rig::touchdown(const Step& step, double scale, double seconds) const {
    const auto* ankle = ankles_[step.swing > 0 ? 0 : 1].data();
    const auto sole = [&](int frame) {
        double toe;
        const auto f = shoe(step, ankle, step.swing, frame / 32., scale, toe);
        constexpr double height = 1.6169978380203247;
        const Vec hinge{0, 1.76, -.57};
        const Vec tip = hinge + Quat::axis(X, toe).rotate({0, .884, .57 - height});
        return std::array<Vec, 2>{f.p + f.q.rotate({0, -1.339, -height}) * scale,
                                  f.p + f.q.rotate(tip) * scale};
    };
    // Evaluate on the authored time grid even when the host skips a frame.
    // The two pivot heights cross the 3 mm threshold on frame 29 or 30.
    const int frame = step.opening || step.closing ? 29 : 30;
    const auto at = sole(frame), prior = sole(frame - 5);
    const int lead = at[0].y < at[1].y ? 0 : 1;
    const double speed = (prior[lead].y - at[lead].y) * 32 / (5 * seconds);
    const double power = std::clamp(.49 + .22 * speed, .56, 1.17);
    const Vec centre = (at[0] + at[1]) * .5;
    const Vec f = Vec{at[1].x - at[0].x, 0, at[1].z - at[0].z}.unit();
    return {centre.x, centre.z, -1, lead ? power : -power, f.x, f.z, step.swing,
            frame / 32., step.closing};
}

void Rig::suspend(Pose& p, const std::array<Contact, 2>& hits, double seconds,
                  double remainingFrames) const {
    double sink = 0, pitch = 0, roll = 0, tilt = 0, bank = 0;
    // R19/weight.py response, in the 32-frame clock of each procedural step.
    for (const auto& h : hits) {
        const double t = h.age * 32 / seconds;
        if (t <= 0 || t > 32 || h.terminal) continue;
        const double force = std::abs(h.power) * smooth(remainingFrames, 0, 12);
        const int edge = h.power < 0 ? 1 : -1;
        sink += force * .24 * pulse(t, 0, 5.5, 17);
        const double lag = pulse(t, 1.5, 8, 17) - .24 * pulse(t, 12, 18, 26);
        pitch += edge * force * 1.31 * lag;
        roll += h.side * force * .68 * lag;
        const double settle = pulse(t, 4, 11.5, 21) - .35 * pulse(t, 14, 22, 31);
        tilt -= edge * force * 2.27 * settle;
        bank += h.side * force * 1.2 * settle;
    }
    compress(p, sink / studyScale);
    rotate(p, chest, Quat::axis(X, rad(pitch)) * Quat::axis(Z, rad(roll)));
    rotate(p, pack, Quat::axis(X, rad(tilt)) * Quat::axis(Y, rad(bank)));
    rotate(p, neck, Quat::axis(X, rad(-.65 * pitch)) * Quat::axis(Z, rad(-.55 * roll)));
}

void Rig::brace(Pose& p, double side, double sink, double push, double yaw,
                double tuck, double drop, double stride) const {
    const double air = tuck + drop;
    if (sink < 1e-8 && air <= 0 && stride <= 0) return;
    const auto base = joint(p, root);
    const auto before = base * joint(p, pelvis);
    setPosition(p, pelvis, position(p, pelvis) + base.inverseDirection({side, -sink, push}));
    rotate(p, pelvis, Quat::axis(Y, yaw));
    const auto hip = base * joint(p, pelvis);
    for (auto leg : sides) {
        const int i = leg.thigh;
        const auto foot = before * joint(p, i) * joint(p, i+1) * joint(p, i+2);
        const auto upper = hip * joint(p, i);
        Vec guide{leg.sign * .12 + yaw * .55, 0, 1};
        Target goal{foot.p, foot.rotation()};
        if (air > 0) {
            // Lead with the left knee on ascent. Exchange the long and
            // short leg on descent without straightening either midair.
            const bool left = leg.sign > 0;
            const double front = left ? tuck : drop;
            const double trail = left ? drop * (.76 + .24 * drop) : tuck * (.62 + .38 * tuck);
            const double lift = (left ? 3.25 : 2.45) * front + (left ? 1.45 : 1.95) * trail;
            const double reach = (left ? 1.15 : .85) * front - (left ? 1.60 : 2.25) * trail;
            const Vec arc{leg.sign * (.48 * front + .23 * trail), lift, reach};
            // Follow hip translation and yaw only after leaving the ground.
            // Work in the pre-flight frame even when the world root spins.
            const Quat follow = Quat::axis(Y, air * yaw);
            goal.p = before.p + follow.rotate(foot.p - before.p + arc) + Vec{side * air, 0, push * air};
            goal.q = follow * goal.q * Quat::axis(X, rad(-17 * front - 31 * trail));
            guide = guide.lerp(follow.rotate({leg.sign * .24, 0, 1}), air);
        } else if (leg.sign > 0 && stride > 0) {
            // Reversing the same curve recovers the original planted pose.
            // The foot clears the floor before the bulk of its forward travel.
            const double u = sat(stride);
            const double arc = 16 * sq(u * (1-u));
            goal.p = goal.p + Vec{.10 * arc, .70 * arc, 1.8 * smooth(u, 0, 1)};
        }
        solve(p, i, hip, upper, goal, upper.p + guide);
        // Refit skirt panels and knee covers once from their neutral frames.
        for (int part : {leg.apron, leg.apron+1, leg.toe+1})
            std::copy_n(rest_.data()+part*10, 10, p.data()+part*10);
        // The authored stance already positions the shoulder caps. Fade
        // the additional mechanical travel in with load, including on stop.
        const int cap = leg.clavicle + 21;
        const Vec origin = position(p, cap);
        const Quat rest = rotation(p, cap);
        articulation(p, rest_, leg, 0, std::min(.21, sink*.2));
        const double follow = smooth(sink, 0, .095);
        setPosition(p, cap, origin.lerp(position(p, cap), follow));
        setRotation(p, cap, rest.slerp(rotation(p, cap), follow));
    }
    backpack(p, parents_);
}

namespace {
Contact flatContact(const double* ankle, Vec offset, double heading, int side, double power,
                    const Station& start, double scale) {
    // The sole is flat at the end of the swing. Its ankle pivots in place;
    // rotating the whole station would instead move the shoe in an arc.
    const auto frame = Quat::axis(Y,start.yaw);
    const auto shoe = frame * Quat::axis(Y,rad(heading)) * Quat::load(ankle+3);
    const auto centre = frame.rotate(Vec::load(ankle) + offset)
                      + shoe.rotate({0,(2.644-1.339)*.5,-1.6169978380203247});
    const auto forward = shoe.rotate(Y);
    return {start.x+centre.x*scale, start.z+centre.z*scale, 0, power,
            forward.x, forward.z, side, 1, true};
}

void fitChassis(Pose& p, const Pose& rest, const Parents& parents, const Affine& base,
                double mix, double turn, double sway, double drop, const Target* goals,
                const double* flex, const double* swivel);
} // namespace

Contact Rig::heavyContact(const HeavyStep& beat, const Station& start, double scale) const {
    return flatContact(ankles_[beat.side > 0 ? 0 : 1].data(), {0,0,beat.z},
                       beat.turnDegrees, beat.side, beat.power, start, scale);
}

Contact Rig::tempestContact(const TempestStep& beat, const Station& start, double scale) const {
    return flatContact(ankles_[beat.side > 0 ? 0 : 1].data(), beat.station,
                       beat.turnDegrees, beat.side, beat.power, start, scale);
}

void Rig::heavyBase(Pose& p, double t, double weight, double yaw, double side, double sink) const {
    const double mix = weight * smooth(t, 0, .36) * (1 - smooth(t, 7.80, 8.34));
    if (mix <= 0) return;
    const double travel = heavyTravel(t);
    const auto base = joint(p, root);
    const auto before = base * joint(p, pelvis);
    Target goals[2];
    double flex[2]{}, swivel[2]{};
    double transfer = 0, compression = 0;
    for (int n = 0; n < 2; ++n) {
        const Side leg = sides[n];
        const int i = leg.thigh;
        const auto foot = before * joint(p,i) * joint(p,i+1) * joint(p,i+2);
        double z = 0, heading = 0, lift = 0, pitch = 0;
        for (const auto& beat : heavySteps) {
            if (beat.side != leg.sign) continue;
            // Load the supporting foot a little before lift-off; compress
            // the suspension just after contact, not at the apex of a step.
            const double d = beat.end - beat.start;
            transfer -= leg.sign * pulse(t, beat.start - .25, beat.start + .35*d, beat.end + .16);
            compression += beat.power * pulse(t, beat.end - .045, beat.end + .115, beat.end + .49);
            if (t < beat.start) continue;
            const double u = sat((t - beat.start)/d);
            const double move = smooth(u, .035, .98);
            z = lerp(z, beat.z, move);
            heading = lerp(heading, rad(beat.turnDegrees), move);
            lift = beat.lift * 16 * sq(u*(1-u));
            pitch = lift * .20 * (2*u-1);
            flex[n] = mix * std::max(0., -pitch);
        }
        // Subtract the exact displacement applied by the scene host. The
        // soles only pivot while lifted and return flat at every contact.
        swivel[n] = heading * mix;
        goals[n] = {foot.p + Vec{leg.sign*.17*lift, lift, z-travel}*weight,
                    Quat::axis(Y,swivel[n]) * foot.rotation() * Quat::axis(X,pitch*mix)};
    }
    fitChassis(p,rest_,parents_,base,mix,mix*yaw,mix*(side+.71*transfer),
               mix*(sink+.185*compression),goals,flex,swivel);
}

namespace {
void fitChassis(Pose& p, const Pose& rest, const Parents& parents, const Affine& base,
                double mix, double turn, double sway, double drop, const Target* goals,
                const double* flex, const double* swivel) {
    // The two links start almost straight. Reserve a little bend even on
    // wide turns, so a far ankle isn't pulled along by the reach clamp.
    setPosition(p,pelvis,position(p,pelvis) + base.inverseDirection({sway,0,0}));
    rotate(p,pelvis,Quat::axis(Y,turn));
    const auto level = base * joint(p,pelvis);
    for (int n = 0; n < 2; ++n) {
        const int i = sides[n].thigh;
        const Vec delta = (level * joint(p,i)).p - goals[n].p;
        const double limit = position(p,i+1).length() + position(p,i+2).length() - .08*mix;
        const double room = std::sqrt(std::max(0.,sq(limit)-sq(delta.x)-sq(delta.z)));
        drop = std::max(drop,delta.y-room);
    }
    setPosition(p,pelvis,position(p,pelvis) + base.inverseDirection({0,-drop,0}));
    const auto hip = base * joint(p,pelvis);
    for (int n = 0; n < 2; ++n) {
        const auto leg = sides[n];
        const int i = leg.thigh;
        const auto upper = hip * joint(p,i);
        const Vec guide = Quat::axis(Y,turn*.58 + swivel[n]*.42).rotate({leg.sign*.122,0,1});
        solve(p,i,hip,upper,goals[n],upper.p + guide);
        // Recompute moving knee covers and skirt plates, leaving the
        // shoulder cap and its authored clearances to the upper-body layer.
        const int cap = leg.clavicle + 21;
        const Vec origin = position(p,cap);
        const Quat orientation = rotation(p,cap);
        for (int part : {leg.apron, leg.apron+1, leg.toe+1})
            std::copy_n(rest.data()+part*10, 10, p.data()+part*10);
        articulation(p,rest,leg,flex[n],std::min(.21,drop*.2));
        setPosition(p,cap,origin);
        setRotation(p,cap,orientation);
    }
    backpack(p,parents);
}

// Airborne targets are relative to the carrier. The host can bank or spin
// the whole skeleton about joint zero without counter-rotating either leg.
struct AirPose { Vec offset; double heading, pitch; };
AirPose flightLeg(int flight, int s, double u) {
    const bool left = s > 0;
    const double arc = 16*sq(u*(1-u));
    switch (flight) {
        case 1: {
            // A high leading knee gives way to the opposite landing shoe.
            const double change = smooth(u,.29,.76);
            const double lead = left ? 1-change : change;
            return {{s*(.64+.32*arc), 1.85+2.44*lead, lerp(-4.15,3.51,lead)},
                    12+s*15*arc, -47+38*lead};
        }
        case 2: {
            // A low lateral silhouette, both feet trailing the boost.
            const double trail = pulse(u,.07,.40,.90);
            return {{left ? 1.4+2.38*trail : -.55+1.24*trail,
                     left ? 1.88+.66*arc : 3.51-.65*arc,
                     left ? -2.68-1.65*arc : 2.91-2.13*trail},
                    left ? 5. : -33., left ? -44. : -21.};
        }
        default: {
            // Stretch out for the long glide and open into a split landing.
            const double catchUp = smooth(u,.37,.82);
            const double front = left ? 1-catchUp : catchUp;
            return {{s*(.63+.61*catchUp), 1.43+2.56*front+.28*arc,
                     lerp(-4.60,3.91,front)-.53*arc},
                    5.+s*12, -54+45*front};
        }
    }
}
} // namespace

void Rig::tempestBase(Pose& p, double t, double weight, double yaw, double side, double sink) const {
    const double mix = weight*smooth(t,0,.29)*(1-smooth(t,18.66,18.97));
    if (mix <= 0) return;
    const Vec travel = tempestTravel(t);
    const auto base = joint(p,root);
    const auto before = base*joint(p,pelvis);
    Target goals[2];
    double flex[2]{}, swivel[2]{};
    double transfer = 0, compression = 0, floating = 0;
    for (int n = 0; n < 2; ++n) {
        const Side leg = sides[n];
        const int i = leg.thigh;
        const auto foot = before * joint(p,i) * joint(p,i+1) * joint(p,i+2);
        Vec offset = travel*(-1);
        double heading = 0, pitch = 0;
        for (const auto& beat : tempestSteps) {
            if (beat.side != leg.sign) continue;
            const double d = beat.end - beat.start;
            if (beat.flight) {
                // Paired landings share a longer, damped compression curve.
                compression += .32*pulse(t,beat.start-.36,beat.start-.125,beat.start+.12)
                             + .24*beat.power*pulse(t,beat.end-.08,beat.end+.115,beat.end+.46);
            } else {
                transfer -= leg.sign * pulse(t,beat.start-.18,beat.start+.42*d,beat.end+.11);
                compression += .21*beat.power*pulse(t,beat.end-.05,beat.end+.085,beat.end+.27);
                // The pelvis rises as the other shoe leaves, then absorbs
                // the next landing. Longer double-support braces stay low.
                const double spring = beat.end<3.45 ? .55 : beat.start>=9.61 ? .40 : 0;
                compression -= spring*pulse(t,beat.end-.31,beat.end-.10,beat.end+.035);
            }
            if (t <= beat.start) break;
            const Vec land = beat.station-travel;
            if (t >= beat.end) {
                offset = land;
                heading = beat.turnDegrees;
                continue;
            }
            const double u = (t-beat.start)/d;
            if (beat.flight) {
                // Preserve incoming and outgoing world-space ankle velocities.
                // A straight blend across the entire boost would drag the
                // shoes through the scene while the chassis is spinning.
                const auto air = flightLeg(beat.flight,leg.sign,u);
                const double enter = smooth(u,0,.214), exit = smooth(u,.775,1);
                floating = enter*(1-exit);
                offset = offset.lerp(air.offset,enter).lerp(land,exit);
                heading = lerp(lerp(heading,air.heading,enter),beat.turnDegrees,exit);
                pitch = rad(air.pitch)*enter*(1-exit);
                flex[n] = -.18*pitch*weight;
            } else {
                // Lift the heel before advancing the knee and unfold the
                // shin late. A forefoot clears even on the last braking step.
                const double move = smooth(u,0,.988);
                const double lift = beat.lift*16*sq(u*(1-u))*(1.36-.72*u);
                offset = offset.lerp(land,move) + Vec{leg.sign*.113*lift,lift,0};
                heading = lerp(heading,beat.turnDegrees,move);
                pitch = lift*lerp(-.278,.085,smooth(u,.23,.73));
                flex[n] = weight*std::max(0.,-.24*pitch);
            }
        }
        swivel[n] = rad(heading)*weight;
        goals[n] = {foot.p + offset*weight,
                    Quat::axis(Y,swivel[n])*foot.rotation()*Quat::axis(X,pitch*weight)};
    }
    const double leadL = pulse(t,3.30,3.84,4.53)+pulse(t,6.34,6.86,7.29);
    const double leadR = pulse(t,4.99,5.44,5.94);
    const double brace = leadL+leadR;
    const double sway = side+.56*transfer+.31*(leadL-leadR);
    // Keep spring travel in reserve beneath the upper-body animation. A
    // fully straight leg snaps back into flexion on the next fast support.
    const double reserve = 1.22*(1-floating)*(1-smooth(sink,.14,2.38));
    fitChassis(p,rest_,parents_,base,mix,mix*yaw,mix*sway,
               mix*(sink+reserve+compression+.52*brace),goals,flex,swivel);
}

void Rig::stance(Pose& local, const Pose& display, int kit, double weight,
                 double amount, double travel, double scale, bool weighted) {
    if (!kit) return;
    const bool planted = weighted && kit == 2;
    const bool moving = amount > 0 && amount < 1 && !planted;
    std::array<Target, 2> feet;
    if (moving) {
        for (int i = 0; i < 2; ++i) {
            const Affine ankle = frame(local, parents_, sides[i].thigh + 2);
            feet[i] = {ankle.p, ankle.rotation()};
        }
    }
    // The six auxiliary R18 joints remain under animation control.
    for (int i = 0; i < 66; ++i) {
        const bool armChannel = i >= 10 && i <= 53;
        const bool free = kit == 1 && armChannel && i < 32;
        const double t = free ? weight * (1 - .72 * travel * (1 - amount)) : armChannel ? weight : amount;
        if (t == 0) continue;
        setPosition(local, i, position(local, i).lerp(position(display, i), t));
        setRotation(local, i, rotation(local, i).slerp(rotation(display, i), t));
    }
    if (planted && amount > 0) {
        // The combined study already has a two-foot stance. Settle into it
        // without lifting either foot, retaining the local hand transforms.
        compress(local, .33 * amount);
        rotate(local, chest, Quat::axis(X, rad(2.6 * amount)));
        rotate(local, 4, Quat::axis(X, rad(-3.1 * amount)));
    }
    if (!moving) return;
    const Affine hip = frame(local, parents_, pelvis);
    for (int i = 0; i < 2; ++i) {
        const int thigh = sides[i].thigh;
        const Affine goal = frame(display, parents_, thigh + 2);
        const double t = smooth(amount, i ? .47 : 0, i ? 1 : .53);
        Target& f = feet[i];
        f.p = f.p.lerp(goal.p, t);
        f.p.y += (weighted ? .078 / .132 : .078 / scale) * sq(std::sin(pi * t));
        f.q = f.q.slerp(goal.rotation(), t);
        const Affine upper = hip * joint(local, thigh);
        solve(local, thigh, hip, upper, f, upper.p + upper.rotation().rotate(X));
    }
}
} // namespace r18
