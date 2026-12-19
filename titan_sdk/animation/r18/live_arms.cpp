#include "animation/r18/live_arms.hpp"

#include <algorithm>
#include <cmath>

namespace r18 {
namespace {
using character::math::Affine;
using character::math::Quat;
using character::math::Vec;

constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1};
constexpr double degree = 3.14159265358979323846 / 180.;

// The R19 Study bind has a pitched and yawed chest and asymmetric palm axes.
// Use its neutral torso as the reference even when a walking clip is already
// swinging the arms. Animated torso motion is inherited exactly once via FK.
constexpr Quat chest{.095720425, .066632167, .006422031, .993154824};
struct Socket {
    int joint;
    Quat clavicle, palm, panel;
};
constexpr Socket left{10,
    {-.473683596,-.597658753,-.483106345,.430158317},
    {0,.100673243,0,.994919538},
    {.414814234,.536929429,.536929488,.501340926}};
constexpr Socket right{32,
    {-.557770431,.518405020,.392130673,.516122103},
    {0,.994919538,0,.100673229},
    {.492204398,-.466948599,-.466948599,.567144454}};

double ramp(double x, double lo, double hi) {
    const double t = std::clamp((x - lo) / (hi - lo), 0., 1.);
    return t*t*(3 - 2*t);
}

// Soft lower bound, with a linear region outside the transition band.
double floorAt(double x, double lo, double band) {
    const double d = std::max(0., band - std::abs(x - lo));
    return std::max(x, lo) + d*d / (4*band);
}

Quat wristTurn(Quat q) {
    // A bounded swing in torso coordinates. q and -q must give the same
    // result, including when a controller rolls through the half turn.
    q = q.unit();
    const Vec v{q.x, q.y, q.z};
    const double length = v.length();
    if (length < 1e-9) return {};
    const double theta = 2*std::atan2(length, std::abs(q.w));
    const double turn = .83*std::tanh(theta*.89)*ramp(std::abs(q.w), 0., .32);
    return Quat::axis(v*(1./length), std::copysign(turn, q.w));
}
} // namespace

void liveArm(Pose& pose, int side, Vec target, Quat orientation, double amount) {
    if (!(amount > 0) || (side != 1 && side != -1) ||
        !std::isfinite(target.length2()) ||
        !std::isfinite(orientation.x*orientation.x + orientation.y*orientation.y +
                       orientation.z*orientation.z + orientation.w*orientation.w)) return;
    const Socket& bind = side > 0 ? left : right;
    const int i = bind.joint;
    const auto pos = [&](int n) { return Vec::load(pose.data() + 10*n); };
    const double a = pos(i+2).length(), b = pos(i+3).length();
    if (a < 1e-6 || b < 1e-6) return;
    const double s = side, full = a+b;
    const double weight = std::min(1., amount);
    const auto aim = [&](int n, Quat q) {
        auto* p = pose.data() + 10*n + 3;
        Quat::load(p).slerp(q.unit(), weight).unit().store(p);
    };

    // Remap the human shoulder span separately from reach. Near the body,
    // sweep around the skirt and chest before allowing the palms to meet.
    const double reach = full/.66;
    const Vec grip = target.limited(1.35);
    const double y = (grip.y + .19)*reach;
    // At head height a forearm needs room in front of the shoulder cover.
    // Release this limit at the hips and on a full sideways reach.
    const double wide = ramp(s*grip.x, .47, .8);
    const double guard = 4.11 + .61*ramp(y, .2, 3.5) - wide*2.47;
    const double z = floorAt((grip.z + .025)*reach,
                             guard - (guard + 2.32)*ramp(-y, 2.05, 4.7), .88);
    const double free = ramp(z, 1.55, 4.4);
    const double flank = 4.30 + .98*ramp(-y, 1., 5.);
    const double width = floorAt(3.39 + (s*grip.x - .19)*reach,
                                 flank + (.92 - flank)*free, .63);
    const double raise = ramp(y, -4.8, 4.4);
    const double extend = ramp(z, 1., 7.);
    const double lateral = ramp(width, 4.6, 9.);
    const Quat follow = Quat::axis(Z, s*(.20*raise + .11*lateral)) *
                        Quat::axis(Y, -s*(.17*extend + .034*raise));
    const Quat base = (chest * bind.clavicle).unit();
    const Quat socket = follow * base;
    const Vec delta = Vec{s*width,y+.92,z} - chest.rotate(pos(i)) - socket.rotate(pos(i+1));
    const Vec axis = delta.unit();

    // The local +Y axes run down both links. Preserve the single local +Z
    // elbow hinge with a small reserve before either mechanical end stop.
    const double minimum = std::sqrt(a*a + b*b + 2*a*b*std::cos(119*degree));
    const double maximum = std::sqrt(a*a + b*b + 2*a*b*std::cos(10*degree));
    const double distance = -floorAt(-floorAt(delta.length(), minimum, .39), -maximum, .38);
    const double along = (a*a + distance*distance - b*b)/(2*distance);
    const double off = std::sqrt(std::max(0., a*a - along*along));
    // Transport the pole from a forward reach. Unlike projecting a fixed
    // down vector this remains well-defined for raised and hanging hands.
    const double spread = .23 + .35*raise + .29*ramp(3.4-width, 0., 2.5);
    const Vec pole = Quat::fromUnitVectors(Z, axis).rotate(Vec{s*spread,-1,0}.unit());
    const Vec upperY = (axis*along + pole*off).unit();
    const Vec hinge = pole.cross(axis).unit();
    const Quat upper = Affine{upperY.cross(hinge), upperY, hinge, {}}.rotation().unit();
    const Quat elbow = Quat::axis(Z, std::atan2(off*distance, along*distance - a*a));
    const Quat forearm = upper * elbow;
    aim(i, chest.inverse()*socket);
    aim(i+1, socket.inverse()*upper);
    aim(i+2, elbow);
    aim(i+3, forearm.inverse()*wristTurn(orientation)*forearm*bind.palm);

    // Slide the floating shoulder plate on the same rail as the baked rig.
    // Use the socket pivot directly so the clip's old rail offset is removed.
    const double front = std::atan2(upperY.z, std::max(.08, -upperY.y));
    const double lift = std::min(1.65, std::max({0., front, s*upperY.x-.208, 1.5*upperY.y}));
    // Raise the plate when the forearm folds in. Roll it back and slide it
    // clear of the elbow for an overhead or diagonal reach.
    const double high = ramp(upperY.y, -.50, .25);
    const double folded = ramp(-upperY.y, .43, .86)*ramp(y, -3.8, -1.4);
    const double retreat = high*(.76 + .77*ramp(width, 5., 7.5)) + .39*folded;
    const Vec shift{s*std::min(1.10, .17*lift + std::max(0., front-.66)*.62),
                    .73*lift + .56*folded, -std::min(.82, std::max(0., front-.51)*.7) - retreat};
    const int cap = i+21;
    pos(cap).lerp(pos(i+1) + bind.panel.rotate(shift), weight).store(pose.data() + cap*10);
    const double tilt = std::clamp(front*.23, -.21, .36) - high*.31 + .18*folded;
    aim(cap, bind.panel * Quat::axis(Z, s*.33*lift) * Quat::axis(X, tilt));
}
} // namespace r18
