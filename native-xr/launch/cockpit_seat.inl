// Dimensions in metres around the pilot's eye line. The chair and the
// stationary plinth occupy separate vertex ranges, sharing the same Y axis.
struct PodFinish {
    static constexpr uint32_t china=0xe4e7e3, pearl=0xb8c5ce, silver=0xbacbda,
        champagne=0xedc38b, brassShade=0x94623f, gunmetal=0x4d5b6b,
        carbon=0x172635, edgeBlack=0x0b121b, hide=0x20364e, 
        velvet=0x2b4360, porcelain=0xf2ede1, thread=0xd6ab77,
        whiteLamp=0xb2f4ff, blueLamp=0x39bbee;
};

// A deformed superellipsoid. Working from a six-face grid gives rounded
// seams with no collapsed vertices at the poles. The derivative is taken
// after deformation, so the leather and hard shell both have smooth normals.
static V podUnit(V q) {
    auto eighth=[](float x) { float u=x*x;u*=u;return u*u; };
    return q*(1.f/std::sqrt(std::sqrt(std::sqrt(eighth(q.x)+eighth(q.y)+eighth(q.z)))));
}
template<class Shape>
void podSkin(int nx,int ny,int nz,uint32_t tint,int kind,Shape shape) {
    V axis[]={X,Y,Z};
    int steps[]={nx,ny,nz};
    auto sample=[&](V q){return shape(podUnit(q));};
    // Concentrate samples where the material rolls over the corners.
    auto edge=[](float t){return std::sin(1.26f*t)/std::sin(1.26f);};
    std::vector<Vertex> patch;
    const auto finish=color(tint,kind);
    for(int f=0;f<3;f++)for(float s:{-1.f,1.f}){
        int u=(f+1)%3,v=(f+2)%3;
        V dx=axis[u]*s, dy=axis[v];
        int w=steps[u],h=steps[v];
        patch.resize((w+1)*(h+1));
        for(int j=0;j<=h;++j)for(int i=0;i<=w;++i){
            V q=axis[f]*s+dx*edge(2.f*i/w-1)+dy*edge(2.f*j/h-1);
            V du=sample(q+dx*.002f)-sample(q-dx*.002f);
            V dv=sample(q+dy*.002f)-sample(q-dy*.002f);
            patch[j*(w+1)+i]={sample(q),unit(cross(du,dv)),finish};
        }
        for(int j=0;j<h;++j)for(int i=0;i<w;++i){
            int l=j*(w+1)+i,r=l+w+1;
            for(int k:{l,l+1,r+1,l,r+1,r})vertices.push_back(patch[k]);
        }
    }
}

// Curved trim, seam tape and short lock-stitch runs follow the same control
// surfaces as the bolsters. Width is a half-vector in eye-local space.
template<class Path>
void podTape(int n,V width,uint32_t rgb,int kind,Path path,float duty=1.f){
    for(int i=0;i<n;++i){
        V a=path(float(i)/n),b=path((i+duty)/n);
        quad(a-width,a+width,b+width,b-width,rgb,kind);
    }
}

// Turned surfaces. Follow the profile from the foot of the part toward
// the rotational axis. The annuli share end vertices along each radius.
void podRing(float r0,float h0,float r1,float h1,uint32_t rgb,int kind,int n=72) {
    uint32_t tint=color(rgb,kind);
    V normal=unit({h1-h0,r0-r1,0});
    for(int j=0;j<n;++j){
        float a=tau*j/n,b=tau*((j+1)%n)/n;
        V m=radial(a,normal.x,normal.y),q=radial(b,normal.x,normal.y);
        Vertex l{radial(a,r0,h0),m,tint},r{radial(b,r0,h0),q,tint};
        Vertex u{radial(a,r1,h1),m,tint},v{radial(b,r1,h1),q,tint};
        if(r0>0)for(auto p:{l,r,v})vertices.push_back(p);
        if(r1>0)for(auto p:{l,v,u})vertices.push_back(p);
    }
}

void seat(){
    using S=PodFinish;
    // Turntable, isolation bellows, titanium neck and splayed bowl support.
    float r=.344f,h=-1.191f;
    auto turn=[&](float radius,float y,uint32_t c,int m){
        podRing(r,h,radius,y,c,m,56);
        r=radius;h=y;
    };
    turn(.344f,-1.153f,S::gunmetal,1);
    turn(.326f,-1.137f,S::champagne,1);
    turn(.281f,-1.137f,S::carbon,1);
    turn(.273f,-1.129f,S::blueLamp,2);
    turn(.254f,-1.116f,S::gunmetal,1);
    turn(.174f,-1.049f,S::china,0);
    turn(.154f,-1.041f,S::pearl,0);
    turn(.134f,-1.041f,S::edgeBlack,3);
    for(int i=0;i<4;i++){
        turn(.155f,h+.006f,S::gunmetal,1);
        turn(.134f,h+.006f,S::carbon,1);
    }
    turn(.128f,-.951f,S::silver,1);
    turn(.149f,-.947f,S::champagne,1);
    turn(.151f,-.939f,S::brassShade,1);
    turn(.194f,-.926f,S::gunmetal,1);
    turn(.201f,-.915f,S::whiteLamp,2);
    turn(.279f,-.873f,S::carbon,1);
    turn(.277f,-.846f,S::silver,1);
    turn(0,-.846f,S::carbon,1);

    // Waterfall front edge with a pinched waist and raised lateral supports.
    // Local X crosses the lap, local Y points towards the knees, Z is height.
    auto bowl=[](V q){
        float xx=q.x*q.x;
        return V{q.x*(.317f-.016f*q.y*q.y),
                 -.806f+.067f*q.z+.059f*xx+.015f*q.y-.013f*q.y*q.y,
                 .004f-.384f*q.y+.036f*xx*q.y};
    };
    podSkin(14,16,6,S::china,0,bowl);
    podSkin(12,14,4,S::carbon,3,[&](V q){
        return bowl({q.x*.93f,q.y*.972f,q.z*.49f})+Y*.037f;
    });
    // Three wide padded panels with a shallow chevron that continues into
    // the lumbar insert. The joints are recessed, not painted on.
    for(int i=0;i<3;++i){
        auto pan=[=](V q){
            float xx=q.x*q.x,l=.199f-.211f*i;
            return V{q.x*(.214f+.005f*q.y),
                     -.742f+q.z*.048f+.014f*xx-.008f*q.y*q.y-.009f*(1.f-i),
                     l-.103f*q.y-.029f*xx};
        };
        podSkin(12,6,4,S::hide,3,pan);
        for(float d:{-1.f,1.f}){
            podTape(38,Z*.00085f,S::thread,5,[=](float t){
                return pan(podUnit({1.66f*t-.83f,.69f*d,1})) +Y*.0014f;
            },.60f);
        }
    }
    // Compound curve of the spine and the transition out to the shoulders.
    // A full skin wraps around the rear of the seat, including the undercut
    // behind both arm hinges.
    auto width=[](float t){return .275f+.021f*t+.034f*std::sin(2.65f*t);};
    auto spine=[](float t){return .311f+.049f*t+.024f*t*t;};
    auto back=[&](V q){
        float t=(q.y+1)*.5f;
        return V{width(t)*q.x,-.493f+.310f*q.y-.024f*q.x*q.x,
                 spine(t)-(.092f+.064f*t)*q.x*q.x+.048f*q.z};
    };
    podSkin(18,16,6,S::china,0,back);
    podSkin(16,14,4,S::carbon,3,[&](V q){
        return back({q.x*.91f,q.y*.971f,q.z*.44f})-Z*.044f;
    });

    // Four separate sculpted leather pads, softly rolled over the torso.
    for(int i=0;i<4;++i){
        auto pad=[=](V q){
            float y=-.631f+.125f*i+.061f*q.y+.028f*q.x*q.x;
            float t=(y+.803f)/.62f;
            return V{(.168f+.020f*t)*q.x,y,
                     spine(t)-.075f-.033f*q.x*q.x+.051f*q.z+.008f*q.y*q.y};
        };
        podSkin(14,6,6,S::hide,3,pad);
        for(float e:{-1.f,1.f}){
            podTape(38,Y*.0008f,S::thread,5,[=](float t){
                return pad(podUnit({1.65f*t-.825f,e*.6f,-1}))-Z*.0014f;
            },.60f);
        }
    }

    // A low headrest below the rear horizon. Two sculpted suspension posts
    // leave a slot above the shoulders for the floating, winged neck rest.
    for(float s:{-1.f,1.f}){
        tube({s*.094f,-.221f,.362f},{s*.094f,-.106f,.392f},.017f,S::silver,1,16);
        tube({s*.094f,-.207f,.366f},{s*.094f,-.158f,.378f},.023f,S::carbon,1,16);
        tube({s*.094f,-.169f,.375f},{s*.094f,-.161f,.377f},.024f,S::champagne,1,16);
    }
    auto nape=[](V q){
        return V{q.x*(.224f+.008f*q.y),-.094f+.072f*q.y-.018f*q.x*q.x,
                 .397f+.041f*q.z-.107f*q.x*q.x+.012f*q.y};
    };
    podSkin(16,8,6,S::porcelain,0,nape);
    podSkin(14,8,4,S::champagne,1,[&](V q){
        return nape({q.x*.956f,q.y*.914f,q.z*.42f})-Z*.036f;
    });
    auto collar=[&](V q){
        return nape({q.x*.909f,q.y*.86f,q.z*.9f})-Z*.052f;
    };
    podSkin(18,8,6,S::hide,3,collar);
    for(float s:{-1.f,1.f}){
        // Hand-sewn rank insignia with a narrow central split.
        for(int j=0;j<3;++j){
            podTape(8,Y*.0021f,j?S::champagne:S::silver,5,[&](float t){
                return collar({s*(.035f+t*(.36f-.088f*j)),.058f-j*.123f+.18f*t,-1})-Z*.002f;
            });
        }
        podTape(8,X*.00175f,S::champagne,5,[&](float t){
            return collar({s*(.011f+.042f*t),.336f-.581f*t,-1})-Z*.002f;
        });
    }

    for(float s:{-1.f,1.f}){
        // Separate thigh and shoulder rolls with a continuous stitched welt.
        auto thigh=[=](V q){
            return V{q.x*.052f+s*(.247f-.009f*q.y*q.y),
                     -.688f+.059f*q.z-.020f*q.y-.024f*q.y*q.y,
                     -.010f-.333f*q.y+.009f*q.x*s};
        };
        podSkin(6,16,6,S::velvet,3,thigh);
        auto bolster=[=](V q){
            float t=.566f+.399f*q.y;
            return V{s*(.211f+.016f*t+.006f*std::cos(t*7.f))+q.x*(.052f+.007f*q.y),
                     -.458f+.245f*q.y-.016f*q.x*s,
                     spine(t)-.157f-.016f*q.x*s+.075f*q.z+.034f*q.y*q.y};
        };
        podSkin(8,16,8,S::velvet,3,bolster);
        for(int j=0;j<2;j++){
            float offset=.364f+j*.12f;
            podTape(58,X*.0009f,S::thread,5,[=](float t){
                return thigh(podUnit({s*offset,t*1.77f-.885f,1}))+Y*.0014f;
            },.63f);
            podTape(45,X*.0009f,S::thread,5,[=](float t){
                return bolster(podUnit({s*offset,t*1.76f-.88f,-1}))-Z*.0014f;
            },.63f);
        }

        // The outboard ribbon sits just proud of the uninterrupted ceramic
        // back. It sweeps under the shoulder and fades into the hinge.
        auto border=[&](V q){
            float t=.5f+.428f*q.y;
            float taper=1.f-.34f*q.y*q.y;
            return V{(width(t)-.001f)*s+.009f*q.x*taper,
                     -.517f+.26536f*q.y,
                     spine(t)-(.092f+.064f*t)+q.z*.029f*taper};
        };
        podSkin(4,16,4,S::champagne,1,border);
        podSkin(4,12,4,S::edgeBlack,1,[&](V q){
            return border({q.x*.46f,q.y*.947f,q.z*.63f})+X*(s*.0065f);
        });
        podSkin(4,12,4,S::blueLamp,2,[&](V q){
            return border({q.x*.34f,q.y*.815f,q.z*.16f})+X*(s*.009f);
        });
        podTape(20,Y*.0028f,S::champagne,1,[&](float t){
            return bowl(podUnit({s,t*1.76f-.88f,.155f}))+X*(s*.0014f);
        });

        // The cantilever grows from a low hinge, leaving the space under
        // the hands open. Finish the outer bearing with a recessed light.
        auto spar=[=](V q){
            float t=.5f+.5f*q.y;
            return V{s*(.319f+.05f*t)+.037f*q.x,
                    -.647f+.146f*q.y,
                     .132f-.111f*t+.048f*std::sin(t*pi)+q.z*(.082f-.026f*t)};
        };
        podSkin(6,12,6,S::carbon,1,spar);
        podSkin(4,12,4,S::china,0,[&](V q){
            return spar({q.x*.46f,q.y*.95f,q.z*.79f})+X*(s*.032f);
        });
        podTape(14,Z*.0031f,S::champagne,1,[&](float t){
            return spar({0,1.51f*t-.78f,.17f})+X*(s*.051f);
        });
        auto bearing=[&](float x,float y,float z,float radius){
            V o{x*s,y,z};
            auto disk=[&](float x0,float x1,float k,uint32_t tint,int kind){
                tube(o+X*(s*x0),o+X*(s*x1),radius*k,tint,kind,24);
            };
            disk(-.086f,0,1.02f,S::gunmetal,1);
            disk(-.001f,.005f,.929f,S::champagne,1);
            disk(.004f,.009f,.796f,S::edgeBlack,1);
            disk(.008f,.010f,.63f,S::whiteLamp,2);
            disk(.009f,.012f,.556f,S::gunmetal,1);
            disk(.011f,.014f,.308f,S::silver,1);
        };
        bearing(.369f,-.751f,.126f,.070f);
        bearing(.412f,-.537f,.032f,.045f);

        // Ceramic arms with soft, unbroken contact surfaces. No physical
        // sticks or switches intrude into the two-handed sword workspace.
        auto arm=[=](V q){
            return V{(.381f-.014f*q.y-.011f*q.y*q.y)*s+q.x*(.071f-.010f*q.y),
                     -.527f+.043f*q.z+.018f*q.y+.011f*q.y*q.y+.006f*q.x*q.x,
                    -.068f-.286f*q.y+.008f*s*q.x};
        };
        podSkin(8,16,6,S::porcelain,0,arm);
        podSkin(6,12,4,S::champagne,1,[&](V q){
            return arm({q.x*1.01f,q.y*1.008f,q.z*.12f})-Y*.002f;
        });
        podSkin(6,14,4,S::edgeBlack,1,[&](V q){
            return arm({.954f*q.x,.956f*q.y,.33f*q.z})+Y*.039f;
        });
        auto elbow=[&](V q){
            return arm({q.x*.918f,q.y*.939f,q.z*.668f})+Y*.058f;
        };
        podSkin(8,16,6,S::hide,3,elbow);
        for(float d:{-1.f,1.f}){
            podTape(48,X*.00083f,S::thread,5,[=](float t){
                return elbow(podUnit({d*.674f,1.69f*t-.845f,1}))+Y*.0015f;
            },.61f);
            podTape(16,Y*.0032f,S::blueLamp,2,[&](float t){
                return arm(podUnit({d,1.28f*t-.534f,.355f}))+X*(d*.0017f);
            });
        }
        podTape(7,X*.002f,S::gunmetal,1,[&](float t){
            return arm(podUnit({s*.31f,1.f,t*.64f-.24f}))-Z*.0015f;
        });
    }
}

void dais(){
    using S=PodFinish;
    // Low-profile bearing socket. A continuous lower disc provides a dark
    // reveal in the seams between removable curved floor panels.
    auto rim=[&](float a,float ha,float b,float hb,uint32_t tint,int m){
        podRing(a,ha,b,hb,tint,m,144);
    };
    rim(0,-1.385f,1.53f,-1.385f,S::carbon,1);
    rim(1.53f,-1.385f,1.763f,-1.33f,S::gunmetal,1);
    rim(1.763f,-1.33f,1.839f,-1.266f,S::pearl,0);
    rim(1.839f,-1.266f,1.839f,-1.244f,S::carbon,1);
    rim(1.839f,-1.244f,1.833f,-1.221f,S::blueLamp,2);
    rim(1.833f,-1.221f,1.81f,-1.202f,S::silver,1);
    rim(1.81f,-1.202f,1.795f,-1.20f,S::champagne,1);
    rim(1.795f,-1.20f,1.778f,-1.218f,S::gunmetal,1);
    rim(1.778f,-1.218f,.582f,-1.218f,S::edgeBlack,1);
    rim(.582f,-1.218f,.555f,-1.201f,S::silver,1);
    rim(.555f,-1.201f,.532f,-1.201f,S::blueLamp,2);
    rim(.532f,-1.201f,.504f,-1.192f,S::carbon,1);
    rim(.504f,-1.192f,.419f,-1.192f,S::gunmetal,1);
    rim(.419f,-1.192f,.413f,-1.183f,S::champagne,1);
    rim(.413f,-1.183f,.373f,-1.183f,S::carbon,3);
    rim(.373f,-1.183f,.368f,-1.178f,S::whiteLamp,2);
    rim(.368f,-1.178f,0,-1.178f,S::edgeBlack,3);

    // Each sector is defined on concentric rails. A shallow twist over the
    // tread radius gives the interlocking floor a turbine-like silhouette.
    auto strip=[&](int n,float at,float span,float r0,float y0,float r1,float y1,
                   uint32_t tint,int kind,float twist=0){
        auto pt=[&](int i,float r,float y){
            return radial(at+span*i/n+twist*(r-.58f),r,y);
        };
        for(int i=0;i<n;++i)
            quad(pt(i,r0,y0),pt(i+1,r0,y0),pt(i+1,r1,y1),pt(i,r1,y1),tint,kind);
    };
    // Gasket, luminous guide and lower silver lip under the outer petals.
    rim(1.561f,-1.217f,1.529f,-1.194f,S::gunmetal,1);
    rim(1.529f,-1.194f,1.503f,-1.194f,S::whiteLamp,2);
    rim(1.503f,-1.194f,1.497f,-1.19f,S::silver,1);
    rim(1.497f,-1.19f,1.474f,-1.19f,S::carbon,1);
    rim(1.474f,-1.19f,1.466f,-1.206f,S::champagne,1);
    rim(1.466f,-1.206f,1.446f,-1.214f,S::gunmetal,1);
    rim(1.321f,-1.217f,1.301f,-1.193f,S::gunmetal,1);
    rim(1.301f,-1.193f,1.296f,-1.192f,S::champagne,1);
    rim(1.296f,-1.192f,1.287f,-1.217f,S::carbon,1);
    for(int k=0;k<12;++k){
        float center=k*tau/12;
        auto petal=[&](float ra,float h0,float rb,float h1,uint32_t tint,int m){
            strip(12,center-.256f,.512f,ra,h0,rb,h1,tint,m);
        };
        petal(1.786f,-1.217f,1.768f,-1.191f,S::gunmetal,1);
        petal(1.768f,-1.191f,1.742f,-1.184f,S::pearl,0);
        petal(1.742f,-1.184f,1.603f,-1.187f,S::china,0);
        petal(1.603f,-1.187f,1.574f,-1.199f,S::pearl,0);
        petal(1.574f,-1.199f,1.558f,-1.217f,S::gunmetal,1);
        // Inlaid guide lights are interrupted by small metal clips.
        strip(8,center-.171f,.342f,1.656f,-1.183f,1.629f,-1.183f,S::carbon,1);
        strip(8,center-.162f,.324f,1.648f,-1.182f,1.637f,-1.182f,S::blueLamp,2);
        for(float d:{-1.f,1.f})
            strip(1,center+d*.183f-.004f,.008f,1.676f,-1.182f,1.612f,-1.182f,S::champagne,1);

        auto tread=[&](float ra,float h0,float rb,float h1,uint32_t tint,int m){
            strip(12,center-.257f,.514f,ra,h0,rb,h1,tint,m,.172f);
        };
        tread(1.292f,-1.217f,1.282f,-1.20f,S::gunmetal,1);
        tread(1.282f,-1.20f,1.245f,-1.196f,S::carbon,1);
        tread(1.245f,-1.196f,.632f,-1.196f,k%2?0x31465b:0x2b4054,4);
        tread(.632f,-1.196f,.599f,-1.2f,S::carbon,1);
        tread(.599f,-1.2f,.578f,-1.215f,S::gunmetal,1);
        for(float d:{-1.f,1.f}){
            strip(7,center+d*.223f-.025f,.05f,1.233f,-1.194f,1.22f,-1.194f,S::gunmetal,1,.172f);
            strip(3,center+d*.218f-.012f,.024f,.713f,-1.194f,.705f,-1.194f,S::champagne,1,.172f);
        }
        for(int j=-6;j<=6;++j){
            float a=center+j*.038f;
            strip(1,a-.011f,.022f,1.444f,-1.209f,1.335f,-1.209f,S::gunmetal,1);
            strip(1,a-.009f,.018f,1.444f,-1.206f,1.34f,-1.206f,S::carbon,1);
            strip(1,a-.006f,.012f,1.427f,-1.202f,j==0?1.345f:1.403f,-1.202f,
                  j==0?S::champagne:(j%3?S::silver:S::blueLamp),j%3||j==0?1:2);
        }
        for(int j=-4;j<=4;++j){
            float a=center+j*.051f;
            strip(1,a-.012f,.024f,.492f,-1.19f,.466f,-1.19f,
                  j==0?S::blueLamp:S::silver,j==0?2:1);
        }
    }
}
