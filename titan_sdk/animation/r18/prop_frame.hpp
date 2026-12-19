#pragma once
#include "pair_ik.hpp"

namespace r18::ik {
// Solve an entire pose for one elevation guess. The support of the broad
// tip depends on roll. Measure it AFTER projecting into the reach lens.
struct PropTarget { Vec mid, half; Quat spin; double floor; };
struct PropFrame {
    const Arm (&arms)[2];
    Affine chest, prop;
    Vec pivot, centre;
    Quat before, after;
    double span;
    PropTarget at(double elevation) const {
        constexpr double rad=3.14159265358979323846/180.;
        constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1};
        const auto q=before*Quat::axis(X,-elevation*rad)*after;
        const auto spin=(chest.rotation().inverse()*q*prop.rotation().inverse()).unit();
        const auto half=spin.rotate(arms[0].palm.p-pivot);
        const auto mid=reachable(centre+spin.rotate(pivot-prop.p),arms,half);
        const auto contact=chest.point(mid+spin.rotate(prop.p-pivot));
        const double x=std::abs(q.rotate(X).y), y=q.rotate(Y).y, z=q.rotate(Z).y;
        const double floor=contact.y-span*y+std::min({
            -.081*x-2.076*z,-.081*x+1.091*z,.079*y-.028*x-2.152*z,
            .74*y-.216*x+1.846*z,
            // Broad side vertices become lowest during the opening roll.
            .815*y-.523*x+1.231*z,1.444*y-.572*x+1.922*z});
        return {mid,half,spin,floor};
    }
    PropTarget solve(double degrees) const {
        auto low=at(degrees);
        if (low.floor>=.02) return low;
        double a=degrees,b=std::max(6.,degrees+6.);
        auto high=at(b);
        // Bounded work, also on frames that skip over a contact. Keep the
        // closest non-penetrating direction instead of translating the wrists.
        for(int i=0;i<10 && high.floor>.0201;++i) {
            const double u=std::clamp((.02-low.floor)/(high.floor-low.floor),.07,.93);
            const double m=a+(b-a)*u;
            const auto v=at(m);
            if(v.floor>=.02) { high=v; b=m; }
            else { low=v; a=m; }
        }
        return high;
    }
};
} // namespace r18::ik
