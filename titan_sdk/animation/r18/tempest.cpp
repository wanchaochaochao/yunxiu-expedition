#include "tempest.hpp"
#include "pilot.hpp"
#include "prop_frame.hpp"
#include <iterator>

namespace r18 {
namespace {
using namespace ik;
constexpr double pi=3.14159265358979323846, rad=pi/180;
constexpr Vec X{1,0,0},Y{0,1,0},Z{0,0,1};
struct Flight {double start,end,height;};
constexpr Flight hops[]={{7.75,9.61,8.6},{11.15,13.00,2.15},{14.30,16.68,31.5}};

// All times refer to one continuous clip. Each beat is a silhouette, not
// a separate clip. Adjacent strokes share their exit and entry velocities.
// t | torso heading, lean, bank | side, compression, elbow bias |
// common centre (chest space) | unwrapped azimuth, elevation and roll.
struct Beat { double t; Vec body,load,centre,aim; };
constexpr Beat keys[]{
 {0,   {},{},{},{}},
 // Wind down to the left and carry the low, trailing silhouette through
 // the whole run. The hand centre and shoulder line counter the stride.
 { .27,{ 21,  8,-4},{-.3,1.15,.7},{1.6,-2.1,5.9},{108, 13,-31}},
 { .53,{ 43, 23,-8},{-.6,2.63,1.2},{2.9,-3.6,4.9},{147,-16,-16}},
 { .69,{ 50, 29,-8},{ .1,2.72,1.3},{3.1,-3.9,4.3},{156,-32,-14}},
 {1.02,{ 41, 25,-4},{-.1,1.58,1.4},{2.7,-3.0,4.6},{155,-33,-15}},
 {1.30,{ 38, 31,-3},{-.5,2.39,1.2},{2.6,-3.9,4.7},{151,-32,-19}},
 {1.54,{ 45, 28,-6},{ .1,1.39,1.3},{2.9,-3.2,4.4},{154,-32,-16}},
 {1.82,{ 47, 34,-8},{ .5,2.34,1.5},{3.1,-3.8,4.2},{158,-32,-12}},
 {2.04,{ 40, 27,-5},{-.1,1.30,1.3},{2.9,-3.0,4.5},{156,-32,-15}},
 {2.28,{ 37, 32,-3},{-.5,2.36,1.1},{2.7,-3.8,4.7},{153,-32,-19}},
 {2.49,{ 42, 28,-6},{ .1,1.28,1.2},{2.8,-3.1,4.4},{155,-32,-16}},
 {2.72,{ 48, 35,-9},{ .5,2.30,1.5},{3.1,-3.9,4.2},{159,-32,-17}},
 {2.91,{ 42, 30,-7},{-.1,1.33,1.4},{2.9,-3.1,4.4},{157,-32,-21}},
 {3.12,{ 38, 34,-4},{-.5,2.48,1.2},{2.6,-3.8,4.6},{154,-32,-23}},
 {3.33,{ 49, 30,-8},{ .1,1.53,1.4},{3.1,-3.1,4.3},{155,-32,-40}},
 // Brace in the long split, untwist from the hips, then leave a clear
 // apex on the right before the long, falling recovery down that side.
 {3.52,{ 60, 32,-12},{.6,3.47,1.5},{3.1,-4.1,4.0},{148,-22,-73}},
 {3.69,{ 35, 24, -8},{.8,3.65,1.6},{2.9,-3.5,5.3},{110, -9,-121}},
 {3.88,{ -9, 10,  7},{.5,3.36,1.4},{1.0,-.7,6.7},{ 27, 21,-144}},
 {4.10,{-52, -6, 13},{.2,2.78,1.4},{-.5,1.8,5.9},{-49, 54,-164}},
 {4.32,{-69,-12,  9},{-.2,2.04,1.2},{-.9,2.7,5.4},{-79, 65,-177}},
 {4.56,{-66, -7,  6},{-.4,1.50,1.1},{-.9,2.1,5.6},{-97, 56,-180}},
 {4.86,{-64, 10,  8},{-.7,2.16,1.2},{-.8,-1.5,5.5},{-118,12,-196}},
 // Catch the second plant on the opposite side. Rise left, open the
 // elbows, flatten the arc, then accelerate all the way across the lens.
 {5.10,{-73, 27, 13},{-.7,3.30,1.6},{-.9,-3.9,5.1},{-127,-18,-230}},
 {5.28,{-46, 19,  9},{-.6,3.46,1.6},{-.3,-3.1,5.8},{-91,-10,-234}},
 {5.49,{ 11,  9, -7},{-.4,3.20,1.3},{1.6,-.6,6.6},{ -4, 29,-217}},
 {5.72,{ 58, -8,-13},{ .1,2.06,1.4},{2.5,1.9,5.5},{ 64, 56,-193}},
 {5.94,{ 73,-12, -9},{ .4,1.43,1.3},{2.5,2.3,5.1},{ 91, 61,-176}},
 {6.25,{ 71,  0, -8},{ .6,1.82,1.3},{2.7,.9,5.1},{117, 35,-143}},
 {6.53,{ 74, 19,-11},{ .7,3.28,1.7},{2.8,-2.5,5.1},{137,  3,-113}},
 {6.69,{ 48, 16, -7},{ .6,3.36,1.6},{2.4,-1.8,5.9},{105,  0,-99}},
 {6.91,{ -9, 10,  6},{ .3,2.94,1.4},{ .6,-1.2,6.7},{  2,  1,-90}},
 {7.15,{-68, 14, 12},{-.3,2.52,1.5},{-.8,-1.5,5.7},{-102, 2,-80}},
 {7.39,{-77, 19, 14},{-.6,2.45,1.6},{-.9,-2.8,4.9},{-134, 4,-59}},
 {7.61,{-62, 24, 10},{-.5,3.26,1.6},{-.7,-3.6,4.8},{-122, 3,-33}},
 // First banked turn. Carry the lateral momentum into the landing.
 {7.83,{-41, 10, 7},{-.5,.29,1.2},{-.4,-1.6,6.0},{-90, 18,-26}},
 {8.19,{-17,  1,-2},{ 0,.16,1.4},{ .9,-.2,6.1},{-39, 23,-16}},
 {8.65,{ 39, -9,-9},{ .3,.13,1.1},{1.9, .9,6.0},{ 72, -4,-23}},
 {9.04,{ 46,-14,-6},{ .1,.16,1.4},{1.4,3.1,5.4},{ 85, 68,-17}},
 {9.25,{ 19,-10,-9},{ .2,.18,1.4},{ .9,3.4,4.8},{ 46, 92,  3}},
 {9.61,{ -8, 25, 8},{-.6,1.8,1.0},{ .3,-3.6,6.1},{ -7,-36,-38}},
 {9.78,{-18, 24,10},{-.5,1.6,1.3},{ .1,-4.0,5.3},{-19,-34,-50}},
 // A single rebound leads straight into the low traverse.
 {10.07,{-59, 14,12},{-.4,1.0,1.1},{-.2,-2.5,5.5},{-94,-12,-25}},
 {10.29,{-51,  6, 8},{-.3,.70,1.2},{-.4,-1.2,5.8},{-99,  2,-26}},
 {10.59,{ 22, -2,-7},{ .4,.56,1.1},{1.3, .9,6.1},{ 19, 31,-68}},
 {10.91,{ 71, -6,-9},{ .6,.45,1.4},{2.3,1.7,5.4},{119, 40,-18}},
 // Low boosted traverse. Arms unfurl through the reverse pirouette.
 {11.16,{ 31, 15,-5},{ .4,.44,1.0},{2.4,-1.5,5.6},{115, 11,-18}},
 {11.57,{ 12, 13, 2},{ .3,.27,1.1},{1.5,-1.7,6.2},{ 68,  2,-20}},
 {12.10,{-39,  4,11},{-.4,.19,1.5},{ .2,-.2,6.7},{-67,  4,-36}},
 {12.58,{-57,10,14},{-.5,.55,1.2},{-.5,-2.6,5.3},{-112, -6,-30}},
 {13.02,{-48,18,9},{-.5,1.5,1.3},{-.2,-3.8,5.4},{-100,-12,-42}},
 // Keep the momentum of the low pass. Lift through the first step,
 // then compress on the second plant to spring into the final vault.
 {13.27,{-55, 12, 9},{-.4,1.16,1.2},{-.4,-2.7,5.6},{-106,-6,-37}},
 {13.53,{-41,  5, 5},{ .4, .95,1.1},{-.1,-1.8,5.8},{ -91, 6,-29}},
 {13.84,{-61, 14,10},{-.1,1.16,1.3},{-.4,-2.7,5.5},{-115,-8,-23}},
 {14.10,{-56, 22,11},{-.5,2.10,1.4},{-.5,-4.0,5.2},{-122,-19,-21}},
 {14.21,{-42,23,8},{-.4,1.9,1.4},{-.3,-4.1,5.2},{-112,-18,-20}},
 // Rising vault. A short hang at full extension before the terminal fall.
 {14.61,{-19,-6,5},{-.1,.24,1.3},{ .4, .1,5.9},{-56, 33,-35}},
 {15.06,{ 23, 9,-4},{ .4,.10,.9},{1.8, .7,4.0},{ 71,  4,-33}},
 {15.40,{ 39, 7,-6},{ .3,.17,1.0},{2.0, .8,4.2},{101, 13,-18}},
 {15.83,{ 13,-13,-7},{ .2,.10,1.3},{ .9,3.5,4.9},{ 35, 92, -5}},
 {16.14,{  3,-17,-5},{ .1,.08,1.5},{ .4,4.4,4.1},{ -4,113, 13}},
 {16.34,{ -2, -9,-2},{-.1,.26,1.4},{ .3,3.9,4.6},{ -7, 91,  6}},
 {16.68,{ 14, 27, 5},{ .5,1.9,1.2},{ .6,-4.3,5.8},{ 11,-39,-41}},
 {16.89,{ 21, 29, 9},{ .5,1.8,1.3},{ .6,-4.5,5.5},{ 18,-38,-45}},
 {17.16,{ 14, 18, 4},{-.4,1.0,1.2},{ .4,-3.6,6.1},{ 14,-20,-56}},
 {17.51,{ 18, 20, 5},{ .3,1.3,1.1},{ .7,-3.8,5.9},{ 23,-28,-59}},
 {18.00,{ 27,  8,-4},{ .2,.82,.8},{1.4,-2.5,6.1},{ 79, -6,-39}},
 {18.43,{ 12, -1,-3},{-.1,.51,.6},{1.5,-1.7,6.2},{ 94, 25,-36}},
 {18.89,{},{},{},{}}
};

double gate(double t,double a,double b) {
    const double u=std::clamp((t-a)/(b-a),0.,1.);
    return u*u*(3-2*u);
}
// Shape-preserving cubic Hermite. Run through intermediate keys at speed,
// and decelerate only on the axes that actually reverse direction.
double tangent(double a,double b) { return a*b>0 ? 2*a*b/(a+b) : 0; }
Vec sample(double t,Vec Beat::*member,Vec home={}) {
    constexpr auto last=std::size(keys)-1;
    if(t<=0 || t>=keys[last].t) return home;
    const auto value=[&](size_t i) { return !i || i==last ? home : keys[i].*member; };
    const auto slope=[&](size_t i) { return (value(i+1)-value(i))*(1./(keys[i+1].t-keys[i].t)); };
    const auto velocity=[&](size_t i) {
        if(!i || i==last) return Vec{};
        auto a=slope(i-1),b=slope(i);
        return Vec{tangent(a.x,b.x),tangent(a.y,b.y),tangent(a.z,b.z)};
    };
    const auto i=std::upper_bound(std::begin(keys),std::end(keys),t,
        [](double s,const Beat& k){ return s<k.t; })-std::begin(keys)-1;
    const double h=keys[i+1].t-keys[i].t,u=(t-keys[i].t)/h;
    return value(i).lerp(value(i+1),u*u*(3-2*u))+
        (velocity(i)*(1-u)-velocity(i+1)*u)*(h*u*(1-u));
}
Quat rotate(Vec v) {
    return Quat::axis(Y,v.x*rad)*Quat::axis(X,v.y*rad)*Quat::axis(Z,v.z*rad);
}
struct AirPose { double lift; Quat spin; };
AirPose airborne(double t) {
    for(size_t i=0;i<std::size(hops);++i) {
        auto h=hops[i];
        if(t<=h.start || t>=h.end) continue;
        const double u=(t-h.start)/(h.end-h.start);
        const double lift=h.height*(1-std::pow(std::abs(2*u-1),2.45));
        if(i==2) return {lift,Quat::axis(X,2*pi*gate(t,14.68,15.96))};
        const double swing=gate(u,.068,.83);
        const double bank=std::sin(pi*swing);
        return {lift,Quat::axis(Y,(i==1?-2:2)*pi*swing)*
            Quat::axis(Z,rad*(i==1?16.:-14.)*bank*bank)};
    }
    return {};
}
double trail(double t) {
    // The three planted gestures have different holds and recovery times.
    struct Arc { double start, full, fade, end; };
    constexpr Arc opening[]={{3.49,3.76,4.09,4.48},{5.07,5.32,5.68,6.06},
                             {6.48,6.78,7.18,7.50}};
    double v=0;
    for(auto a:opening)
        v=std::max(v,gate(t,a.start,a.full)*(1-gate(t,a.fade,a.end)));
    constexpr double accents[]={8.64,9.61,10.55,12.04,15.10,16.68};
    for(double a:accents) {
        double u=t-a;
        bool longArc=a==8.64 || a==12.04 || a==15.10;
        bool impact=a==9.61 || a==16.68;
        v=std::max(v,gate(u,longArc?-.62:impact?-.46:-.34,impact?-.23:-.08)*
            (1-gate(u,impact?.01:longArc?.25:.16,impact?.26:longArc?.42:.36)));
    }
    return v;
}
} // namespace

double tempestLanding(double t) {
    for(auto h:hops) if(t>h.start && t<h.end+.14) return h.end+.14;
    return 0;
}
double tempestThrust(double t) {
    double v=.29*gate(t,.16,.81)*(1-gate(t,16.6,17.2));
    const double dash=gate(t,.4,1.2)*(1-gate(t,3.18,3.68));
    v=std::max(v,dash*(.76+.13*std::sin(t*14)));
    for(auto h:hops) {
        const double launch=gate(t,h.start-.22,h.start+.03)*(1-gate(t,h.start+.21,h.end-.43));
        const double flare=gate(t,h.end-.41,h.end-.16)*(1-gate(t,h.end,h.end+.28));
        v=std::max({v,launch,flare});
    }
    return v;
}

double animateTempest(const Rig& rig,Pose& p,const PairBinding& binding,double t,double weight) {
    if(!binding.left || weight<=0) return 0;
    const auto hips=sample(t+.145,&Beat::body), body=sample(t+.078,&Beat::body);
    const auto load=sample(t+.07,&Beat::load), delayed=sample(t-.11,&Beat::body);
    const Vec upper{body.x*.65,body.y,body.z};
    turn(p,2,rotate(upper*(.42*weight)));
    turn(p,3,rotate(upper*(.58*weight)));
    turn(p,54,rotate(Vec{-body.x*.28,-body.y*.26,-body.z*.4}*weight));
    turn(p,55,rotate(Vec{-body.x*.21,-body.y*.31,-body.z*.38}*weight));
    turn(p,4,rotate((delayed-body)*(.23*weight)));
    rig.tempestBase(p,t,weight,std::clamp(.35*hips.x,-27.,27.)*rad,load.x,load.y);
    const auto air=airborne(t);
    const Arm arms[]{Arm(p,10),Arm(p,32)};
    const auto prop=arms[0].palm*Affine::local(binding.centre,binding.rotation);
    auto chest=torso(p);
    chest.p.y+=air.lift;
    const auto pivot=(arms[0].palm.p+arms[1].palm.p)*.5;
    const auto rest=(chest.rotation()*prop.rotation()).unit();
    const auto dir=rest.rotate({0,-1,0});
    const double az=std::atan2(dir.x,dir.z),el=std::asin(std::clamp(dir.y,-1.,1.));
    const auto right=(Quat::axis(Y,az)*Quat::axis(X,-el)).inverse().rotate(rest.rotate(X));
    const Vec home{az/rad,el/rad,std::atan2(right.y,right.x)/rad};
    const auto aim=home.lerp(sample(t,&Beat::aim,home),weight);
    const auto centre=prop.p.lerp(sample(t+.043,&Beat::centre,prop.p),weight);
    const PropFrame frame{arms,chest,prop,pivot,centre,Quat::axis(Y,aim.x*rad),
                          Quat::axis(Z,aim.z*rad)*Quat::axis(X,-pi/2),binding.span};
    const auto target=frame.solve(aim.y);
    arms[0].solve(p,target.mid+target.half,target.spin,load.z*weight);
    arms[1].solve(p,target.mid-target.half,target.spin,load.z*weight);
    if(air.lift>0) {
        const auto base=local(p,0);
        const auto origin=(base*local(p,1)).p;
        (origin+Vec{0,air.lift,0}+air.spin.rotate(base.p-origin)).store(p.data());
        turn(p,0,air.spin);
    }
    return weight*trail(t);
}
} // namespace r18
