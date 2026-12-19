#pragma once
#include "../game_frame.hpp"
#include <cmath>

namespace yxui {
// Anchor plane in metres. Input and drawing share the same 1800 x 1200 canvas.
inline constexpr float width=2.94f, height=1.96f;
inline constexpr float W=1800, H=1200;

struct Rect { float x, y, w, h; };
inline constexpr int count(Menu page) {
    switch(page) {
        case Menu::Title: return 6;
        case Menu::Pause: return 6;
        case Menu::Help: return 1;
        case Menu::End: return 3;
        case Menu::Failed: return 2;
        default: return 0;
    }
}
inline constexpr Rect option(Menu page,int i) {
    if(page==Menu::Help) return {640,923,520,106};
    return {1090, 607 - 62*float(count(page)) + 124*i, 574, 110};
}
// Test in panel coordinates after intersecting the actual controller ray.
inline int hit(Menu page,float u,float v) {
    float x=u*W, y=v*H;
    for(int i=0;i<count(page);++i) {
        const auto b=option(page,i);
        if(x>=b.x && x<b.x+b.w && y>=b.y && y<b.y+b.h) return i;
    }
    return -1;
}
// Precompose VP * model once per eye. X grows toward the panel's right,
// Y downward. Double precision avoids cancellation near large world offsets.
inline void planeTransform(const GameFrame& f,float* dst) {
    // Keep prompts above the target and leave interactive menus centred.
    const double lift=f.cockpit && f.menu==Menu::None ? (f.chapter==Chapter::Battle?.405:.20):0;
    const double sx=width/W, sy=height/H, c=std::cos(double(f.panelYaw)), s=std::sin(double(f.panelYaw));
    for(int e=0;e<2;++e) {
        const auto p=f.vp+16*e;
        auto m=dst+16*e;
        for(int r=0;r<4;++r) {
            double x=p[r], y=p[r+4], z=p[r+8];
            double right=c*x-s*z;
            m[r] = float(right*sx);
            m[r+4] = float(-y*sy);
            m[r+8] = float(s*x+c*z);
            m[r+12] = float(p[r+12]+x*f.panel.x+y*(f.panel.y+lift)+z*f.panel.z-right*width*.5+y*height*.5);
        }
    }
}
} // namespace yxui
