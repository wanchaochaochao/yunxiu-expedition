#include "flourish.hpp"
#include "pilot.hpp"
#include "prop_frame.hpp"

namespace r18 {
namespace {
using namespace ik;
constexpr double rad=3.14159265358979323846/180.;
constexpr Vec X{1,0,0},Y{0,1,0},Z{0,0,1};

// Absolute time in seconds at the far end. Torso and arm centres are read
// ahead of this clock. Angles are continuous (unwrapped) in the actor frame.
// The centre is in chest space, in original rig units. The wings read late.
struct Beat {
    double t;
    Vec body;  // total heading, forward lean, bank
    Vec load;  // lateral shift, spring compression, upper-arm spread
    Vec centre;
    Vec aim;   // azimuth, elevation, rotation about the long axis
};
constexpr Beat score[]{
    {0,   {},{0,0,0}, {},{}},
    { .48,{ 17,  6, -4},{-.34,.68, .3},{1.62,-3.0,5.9},{ 95,  6,-30}},
    { .79,{ 34, 14, -7},{-.35,.97, .6},{2.10,-4.1,5.4},{129,-22,-20}},
    {1.53,{ 42, 16, -9},{ .03,.83, .7},{2.38,-4.4,5.0},{119,-24,-15}},
    {1.79,{ 35, 19,-10},{ .38,1.4,1.1},{2.46,-4.8,5.1},{114,-23,-12}},
    {2.16,{-15, -6,  8},{-.24,.17,1.0},{1.25, 1.1,6.1},{ 36, 61,-43}},
    {2.34,{-20,-11, 10},{-.39,.29,1.2},{ .96, 2.3,5.7},{ 18, 73,-58}},
    {2.78,{ -9, -5,  6},{-.18,.43,1.0},{1.25, 1.5,5.8},{ 32, 62,-53}},
    {3.23,{ 34,  2, -4},{ .25,.73, .7},{2.36,-1.4,5.7},{ 95, 15,-22}},
    {3.40,{ 39,  6, -6},{ .39,.96, .9},{2.44,-1.8,5.5},{106,  7,-24}},
    {3.90,{-66,  5,  8},{-.34,.76,1.1},{ .05,-1.3,6.2},{-84, -5,-42}},
    {4.08,{-79, 10, 10},{-.44,1.2,1.3},{-.54,-2.2,5.7},{-113,-7,-26}},
    {4.30,{-73,  9,  6},{-.35,.92,1.2},{-.36,-2.0,6.0},{-106,-5,-27}},
    {4.70,{-45,  4,  3},{-.24,.67,1.2},{ .36,-.55,6.3},{-70, 21,-35}},
    {5.24,{-16,-10, -5},{ .11,.23,1.4},{ .34, 3.5,4.9},{-18, 90,  9}},
    {5.53,{ -8,-12, -6},{ .23,.15,1.5},{ .24, 4.1,4.4},{ -7,104, 15}},
    {5.95,{ 17, 23,  5},{-.31,1.4,1.1},{ .56,-3.7,6.1},{ 13,-28,-44}},
    {6.10,{ 19, 26,  7},{-.45,1.4,1.3},{ .51,-4.2,5.8},{ 15,-34,-52}},
    {6.31,{ 15, 19,  4},{ .06,1.0, .9},{ .66,-3.6,6.0},{ 14,-19,-64}},
    {6.57,{ 14, 21,  4},{ .33,1.2,1.0},{ .65,-3.9,5.9},{ 14,-30,-62}},
    {6.99,{ 10, 16,  1},{ .16,.89, .8},{ .77,-3.4,6.0},{ 19,-26,-58}},
    {7.68,{  6,  4, -2},{-.11,.48, .6},{1.24,-2.6,6.4},{ 61, 10,-44}},
    {8.24,{}, {}, {},{}}
};
double smooth(double t) {
    t=std::clamp(t,0.,1.);
    return t*t*t*(10+t*(6*t-15));
}
double gate(double t,double lo,double hi) { return smooth((t-lo)/(hi-lo)); }
// Each interval overlaps its neighbours just enough for a weighted hand-off.
Vec sample(double t, Vec Beat::*member) {
    Vec value{};
    for (unsigned i=1; i<sizeof(score)/sizeof(*score); ++i) {
        const auto& a=score[i-1]; const auto& b=score[i];
        const double overlap=std::min(.082,(b.t-a.t)*.21);
        if(t<=a.t-overlap) break;
        value=value+(b.*member-a.*member)*gate(t,a.t-overlap,b.t+overlap);
    }
    return value;
}
Quat rotate(Vec angles) {
    return Quat::axis(Y,angles.x*rad)*Quat::axis(X,angles.y*rad)*Quat::axis(Z,angles.z*rad);
}

} // namespace

double animateHeavy(const Rig& rig, Pose& p, const PairBinding& binding, double t, double weight) {
    if (!binding.left || weight<=0) return 0;
    // A 2/72 s final follow-through is time based, independent of display Hz.
    const double tail=2./72.;
    const double gain=gate(t,.06,.49)*gate(8.32-t,.03,.65)*weight;
    const auto hips=sample(t+.164,&Beat::body);
    const auto load=sample(t+.112,&Beat::load);
    const auto body=sample(t+.095,&Beat::body);
    const auto delayed=sample(t-.12,&Beat::body);
    const auto waist=std::clamp(.35*hips.x,-25.,25.);
    const Vec upper{body.x*.65,body.y,body.z};
    turn(p,2,rotate(upper*(.42*weight)));
    turn(p,3,rotate(upper*(.58*weight)));
    turn(p,54,rotate(Vec{-body.x*.28,-body.y*.26,-body.z*.4}*weight));
    turn(p,55,rotate(Vec{-body.x*.21,-body.y*.31,-body.z*.38}*weight));
    turn(p,4,rotate((delayed-body)*(.28*weight)));
    rig.heavyBase(p,t,weight,waist*rad,load.x,load.y);
    const Arm arms[]{Arm(p,10),Arm(p,32)};
    const auto prop=arms[0].palm*Affine::local(binding.centre,binding.rotation);
    const auto chest=torso(p);
    const auto pivot=(arms[0].palm.p+arms[1].palm.p)*.5;
    // Extract the starting azimuth, elevation and roll of the attached visual.
    const auto rest=(chest.rotation()*prop.rotation()).unit();
    const auto dir=rest.rotate({0,-1,0});
    const double az=std::atan2(dir.x,dir.z), el=std::asin(std::clamp(dir.y,-1.,1.));
    const auto unbanked=Quat::axis(Y,az)*Quat::axis(X,-el);
    const auto right=unbanked.inverse().rotate(rest.rotate(X));
    const Vec home{az/rad,el/rad,std::atan2(right.y,right.x)/rad};
    auto aim=sample(t,&Beat::aim);
    // Blend the absolute frame to/from the actual idle cycle. Do not shorten
    // the signed horizontal arc across its centre as shortest-path slerp would.
    // The first and last beats are the actual sampled idle transform.
    const auto idle=[](double s) {
        return 1-gate(s,-.082,.562)+gate(s,7.598,8.322);
    };
    aim=aim+home*idle(t);
    aim=home.lerp(aim,gain);
    const auto reachTime=t+tail+.034*gate(5.90-t,0.,.33);
    const Vec centre=prop.p.lerp(sample(reachTime,&Beat::centre)+prop.p*idle(reachTime),gain);
    PropFrame frame{arms,chest,prop,pivot,centre,Quat::axis(Y,aim.x*rad),
                Quat::axis(Z,aim.z*rad)*Quat::axis(X,-90*rad),binding.span};
    const auto target=frame.solve(aim.y);
    const double spread=load.z*weight;
    arms[0].solve(p,target.mid+target.half,target.spin,spread);
    arms[1].solve(p,target.mid-target.half,target.spin,spread);
    return weight*(gate(t,1.68,1.97)*gate(2.48-t,0,.34)+gate(t,3.25,3.63)*gate(4.28-t,0,.35)
                 +gate(t,5.46,5.79)*gate(6.12-t,0,.20));
}
} // namespace r18
