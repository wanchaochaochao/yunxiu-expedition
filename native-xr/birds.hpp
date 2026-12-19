#pragma once
// Include after Model, Part and Mesh. The original parts stay in the ordinary
// batched render pass: one transform per placed wing/body, no duplicate birds.
class CraneFlight {
    struct Entry {
        unsigned models[3]; // right, left, body (body geometry is instanced)
        int flock;
        double phase;
        V3 home, scale;
    };
    // BEGIN pack_birds.py
    static constexpr unsigned material=990, wingIndices=14760, bodyIndices=23370;
    static constexpr Entry flights[] = {
        {{6211,6212,6213},0,0.25,{47.70000076293945f,123.80000305175781f,-164.5f},{1.0100003480911255f,1.0100001096725464f,1.010000228881836f}},
        {{6225,6226,6214},0,2.32,{42.29999923706055f,123.5f,-151.5f},{0.9499999284744263f,0.949999988079071f,0.9499999284744263f}},
        {{6227,6228,6215},0,4.23,{52.20000076293945f,124.19999694824219f,-159.6999969482422f},{1.0f,1.0f,1.0f}},
        {{6229,6230,6216},0,1.48,{51.79999923706055f,119.69999694824219f,-146.89999389648438f},{0.9399999976158142f,0.9399998784065247f,0.9399999976158142f}},
        {{6231,6232,6217},0,3.38,{58.400001525878906f,120.5f,-139.39999389648438f},{1.0f,1.0f,1.0f}},
        {{6233,6234,6218},0,5.23,{69.5999984741211f,125.0f,-115.0f},{1.0199998617172241f,1.0199999809265137f,1.0199999809265137f}},
        {{6235,6236,6219},0,0.78,{75.69999694824219f,125.0999984741211f,-109.19999694824219f},{0.9699999690055847f,0.9699999690055847f,0.9700000882148743f}},
        {{6237,6238,6220},1,0.48,{-40.0f,122.0f,-181.0f},{0.9899999499320984f,0.9900000095367432f,0.9899999499320984f}},
        {{6239,6240,6221},1,2.55,{-46.79999923706055f,120.30000305175781f,-176.1999969482422f},{0.9699999690055847f,0.9700000286102295f,0.9700000286102295f}},
        {{6241,6242,6222},1,3.92,{-49.599998474121094f,121.5f,-185.1999969482422f},{1.0400002002716064f,1.0399999618530273f,1.040000081062317f}},
        {{6243,6244,6223},1,1.56,{-52.79999923706055f,126.30000305175781f,-133.8000030517578f},{0.9399999976158142f,0.9399999380111694f,0.9399999976158142f}},
        {{6245,6246,6224},1,5.17,{-60.099998474121094f,128.1999969482422f,-124.0999984741211f},{0.9800000786781311f,0.9799999594688416f,0.9800000190734863f}},
    };
    // END pack_birds.py
    static constexpr unsigned count = sizeof(flights) / sizeof(Entry);
    struct Piece { Model local; unsigned part; };
    Piece pieces[count][3]{};
    bool ready=false;

    // glTF local Y yaw then local Z roll, as in scene-animation.js (YXZ).
    static Model pose(const Entry& e, double seconds, double& stroke) {
        const double L=e.flock ? 16. : 18.5, W=e.flock ? 8.3 : 9.5;
        const double t=seconds*(e.flock ? .28 : .30), s=std::sin(t), c=std::cos(t);
        const double p=std::sin(e.phase), q=std::cos(e.phase);
        const double yaw=(e.flock ? -1.25 : 1.80)+.069*p;
        const double beat=std::sin(seconds*(2.94+.10*q)+e.phase)-p;
        const double a=L*s, b=W*(1.-c);
        const float x=float(e.home.x-a*std::sin(yaw)+b*std::cos(yaw));
        const float y=float(e.home.y+.39*(std::sin(t+e.phase)-p)+.050*beat);
        const float z=float(e.home.z-a*std::cos(yaw)-b*std::sin(yaw));
        stroke=(.43+.32*std::sin(seconds*.31+e.phase))*beat;
        const double angle=yaw-std::atan2(W*s,L*c), bank=.070*q+.12*s;
        const float ca=float(std::cos(angle)), sa=float(std::sin(angle));
        const float cr=float(std::cos(bank)), sr=float(std::sin(bank));
        return {{{ca*cr*e.scale.x,-ca*sr*e.scale.y,sa*e.scale.z,x},
                 {sr*e.scale.x,cr*e.scale.y,0.f,y},
                 {-sa*cr*e.scale.x,sa*sr*e.scale.y,ca*e.scale.z,z}}};
    }

    // Undo the parent's rest TRS once. The packed child includes the authored
    // feather pitch, shoulder pivot, and the reflected basis on the left.
    static Model relative(const Model& parent, const Model& child) {
        Model out;
        const auto& p=parent.m;
        for(int i=0;i<3;++i) {
            const float n=p[0][i]*p[0][i]+p[1][i]*p[1][i]+p[2][i]*p[2][i];
            for(int j=0;j<4;++j) {
                float value=0;
                for(int k=0;k<3;++k)
                    value+=p[k][i]*(child.m[k][j]-(j==3?p[k][3]:0.f));
                out.m[i][j]=value/n;
            }
        }
        return out;
    }

public:
    void bind(const Mesh& world) {
        ready=false;
        for(unsigned i=0;i<count;++i) {
            auto& bird=flights[i];
            double stroke;
            const auto parent=pose(bird,0.,stroke);
            for(unsigned j=0;j<3;++j) {
                const auto model=bird.models[j];
                if(model>=world.models.size())return;
                auto& piece=pieces[i][j];
                unsigned found=0;
                for(unsigned k=0;k<world.parts.size();++k) {
                    const auto& part=world.parts[k];
                    if(part.instance!=model)continue;
                    if(part.prim>=world.prim.size() || part.mirrored!=(j==1))return;
                    const auto& prim=world.prim[part.prim];
                    if(prim.lod[0].count!=(j==2?bodyIndices:wingIndices) || prim.mat!=material)return;
                    piece.part=k;
                    ++found;
                }
                // A changed pack must never animate an unrelated instance.
                if(found!=1)return;
                piece.local=relative(parent,world.models[model]);
                for(int k=0;k<3;++k)
                    if(!(std::fabs(piece.local.m[k][3]) < .15f))return;
            }
        }
        ready=true;
    }
    unsigned size() const { return ready ? count : 0; }

    void update(Mesh& world, double seconds) const {
        if(!ready)return;
        for(unsigned i=0;i<count;++i) {
            const auto& bird=flights[i];
            double stroke;
            const auto body=pose(bird,seconds,stroke);
            const float c=float(std::cos(stroke)), s=float(std::sin(stroke));
            for(unsigned j=0;j<3;++j) {
                const auto& piece=pieces[i][j];
                auto& part=world.parts[piece.part];
                auto& m=world.models[part.instance].m;
                const auto& local=piece.local.m;
                for(int k=0;k<3;++k) {
                    float x=local[0][k], y=local[1][k];
                    if(j!=2) {
                        // Pre-multiply the rest rotation about the parent's Z.
                        // The shoulder translation itself never flaps.
                        const float signedSin=j==0 ? s : -s;
                        x=c*local[0][k]-signedSin*local[1][k];
                        y=signedSin*local[0][k]+c*local[1][k];
                    }
                    for(int r=0;r<3;++r) {
                        const auto& row=body.m[r];
                        m[r][k]=row[0]*x+row[1]*y+row[2]*local[2][k];
                    }
                }
                for(int r=0;r<3;++r) {
                    const auto& row=body.m[r];
                    m[r][3]=row[0]*local[0][3]+row[1]*local[1][3]+row[2]*local[2][3]+row[3];
                }
                // Keep both-eye culling/LOD synchronized with the pose. Scale
                // magnitudes and handedness are unchanged under these rotations.
                const V3 v=world.prim[part.prim].center;
                auto axis=[&](int k){return v.x*m[k][0]+v.y*m[k][1]+v.z*m[k][2]+m[k][3];};
                part.center={axis(0),axis(1),axis(2)};
            }
        }
    }
};
