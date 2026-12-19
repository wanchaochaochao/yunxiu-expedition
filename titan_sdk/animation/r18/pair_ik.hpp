#pragma once
#include "rig.hpp"
#include "skeleton/math.hpp"

// The display, tracking and choreography solvers all use chest-local frames.
namespace r18::ik {
using namespace character::math;
inline Affine local(const Pose& p, int i) {
    const auto* row=p.data()+10*i;
    return Affine::local(Vec::load(row),Quat::load(row+3));
}
inline void orient(Pose& p, int i, Quat q) { q.unit().store(p.data()+10*i+3); }
inline void turn(Pose& p,int i, Quat q) { orient(p,i,q*Quat::load(p.data()+10*i+3)); }

struct Arm {
    int joint;
    Affine socket, upper, fore, palm;
    explicit Arm(const Pose& p, int i) :
        joint(i),socket(local(p,i)),upper(socket*local(p,i+1)),
        fore(upper*local(p,i+2)),palm(fore*local(p,i+3)) {}
    void solve(Pose& pose, Vec wrist, Quat spin, double spread, double pole=0, const Vec* elbowGuide=nullptr) const {
        const Vec a=upper.p, b=fore.p, c=palm.p;
        const double l1=(b-a).length(), l2=(c-b).length();
        const Vec axis=(wrist-a).unit();
        const double d=(wrist-a).length();
        if (d<1e-6 || l1<1e-6 || l2<1e-6) return;
        const double along=(l1*l1+d*d-l2*l2)/(2*d);
        const Vec guide=elbowGuide ? *elbowGuide-a : b-a+Vec{joint==10?spread:-spread,0,0};
        Vec plane=guide-axis*guide.dot(axis);
        if (plane.length2()<1.e-14) plane=axis.cross(std::abs(axis.x)<.9 ? Vec{1,0,0} : Vec{0,1,0});
        const Vec bend=Quat::axis(axis,pole).rotate(plane.unit());
        const Vec elbow=a+axis*along+bend*std::sqrt(std::max(0.,l1*l1-along*along));
        const Quat q1=Quat::fromUnitVectors((b-a).unit(), (elbow-a).unit()) * upper.rotation();
        const Quat q2=Quat::fromUnitVectors((c-b).unit(), (wrist-elbow).unit()) * fore.rotation();
        orient(pose,joint+1,socket.rotation().inverse()*q1);
        orient(pose,joint+2,q1.inverse()*q2);
        orient(pose,joint+3,q2.inverse()*spin*palm.rotation());
    }
};

inline Affine torso(const Pose& p) {
    return local(p,0)*local(p,1)*local(p,2)*local(p,3);
}

// Closest feasible shared centre. For fixed wrist offsets each arm contributes
// a ball. If neither individual projection works, use the circle where both
// constraints are tight. This stays symmetric when the leading input changes.
inline Vec reachable(Vec target, const Arm (&arms)[2], Vec half) {
    const Vec a=arms[0].upper.p-half, b=arms[1].upper.p+half;
    const auto length=[](const Arm& arm) {
        return (arm.fore.p-arm.upper.p).length()+(arm.palm.p-arm.fore.p).length()-.09;
    };
    const double l=length(arms[0]), r=length(arms[1]);
    const Vec left=a+(target-a).limited(l);
    if ((left-b).length2()<=r*r) return left;
    const Vec right=b+(target-b).limited(r);
    if ((right-a).length2()<=l*l) return right;
    const double d=(b-a).length();
    if (d<1e-8) return (l<r?left:right);
    const Vec axis=(b-a)*(1/d);
    const double along=(d*d+l*l-r*r)/(2*d);
    const Vec c=a+axis*along;
    Vec radial=target-c-axis*(target-c).dot(axis);
    if (radial.length2()<1e-12) radial=axis.cross({0,1,0});
    if (radial.length2()<1e-12) radial=axis.cross({1,0,0});
    return c+radial.unit()*std::sqrt(std::max(0.,l*l-along*along));
}

inline Vec mirror(Vec p) { return {-p.x,p.y,p.z}; }
inline Quat mirror(Quat q) { return {q.x,-q.y,-q.z,q.w}; }
} // namespace r18::ik
