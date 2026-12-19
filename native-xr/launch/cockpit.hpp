#pragma once
#include "yard.hpp"

// Local metres, origin at the seated pilot's binocular centre. All panels and
// gauges share the launch pass, stereo depth and a single immutable vertex buffer.
namespace cockpit {
using namespace launch_yard;
constexpr float pi=3.14159265359f;
constexpr V X{1,0,0},Y{0,1,0},Z{0,0,1};
constexpr uint32_t paint=0x253448,coal=0x101828,liner=0x38465a,
    metal=0x8196ac,ivory=0xcdd4d8,bronze=0xd19c55,rubber=0x131d26,
    aqua=0x50e5f6,ice=0xd9fcff,orange=0xffad4e,vermilion=0xd64427;
struct Builder {
    std::vector<Vertex> vertices;
    Section foundation,chair,chart,panorama,displays;
    static uint32_t color(uint32_t rgb,int kind){
        return (rgb&0xff00)+(rgb>>16)+((rgb&255)<<16)+(uint32_t(kind)<<24);
    }
    void tri(V a,V b,V c,uint32_t rgb,int kind){
        V n=cross(b-a,c-a);
        if(n.x*n.x+n.y*n.y+n.z*n.z<1.e-20f)return;
        n=unit(n);
        for(V p:{a,b,c})vertices.push_back({p,n,color(rgb,kind)});
    }
    void quad(V a,V b,V c,V d,uint32_t rgb,int kind=0){
        tri(a,b,c,rgb,kind);tri(a,c,d,rgb,kind);
    }
    void screen(V o,V u,V v,int kind,uint32_t rgb=0xffffff){
        for(V st:{V{0,0,0},V{1,0,0},V{1,1,0},V{0,0,0},V{1,1,0},V{0,1,0}})
            vertices.push_back({o+u*(st.x-.5f)+v*(st.y-.5f),st,color(rgb,kind)});
    }
    void block(V o,V a,V b,V c,uint32_t rgb,float bevel,int kind=0){
        auto length=[](V p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};
        float r=std::min({bevel,.46f*length(a),.46f*length(b),.46f*length(c)});
        V h[]={a*.5f,b*.5f,c*.5f},q[]={a*.5f,b*.5f,c*.5f};
        if(r>0)for(int i=0;i<3;++i)q[i]=h[i]-unit(h[i])*r;
        for(int i=0;i<3;++i){
            int j=(i+1)%3,k=(i+2)%3;
            for(float s:{-1.f,1.f}){
                V p=o+h[i]*s,l=q[j]*s,t=q[k];
                quad(p-l-t,p+l-t,p+l+t,p-l+t,rgb,kind);
                if(r>0)for(float e:{-1.f,1.f}){
                    V m=p+q[j]*e,n=o+q[i]*s+h[j]*e;
                    quad(m-t,n-t,n+t,m+t,rgb,kind);
                }
            }
        }
        if(r>0)for(float i:{-1.f,1.f})for(float j:{-1.f,1.f})for(float k:{-1.f,1.f}){
            V p=o+q[0]*i+q[1]*j+q[2]*k;
            tri(p+(h[0]-q[0])*i,p+(h[1]-q[1])*j,p+(h[2]-q[2])*k,rgb,kind);
        }
    }
    void box(V center,V size,uint32_t rgb,float bevel=0,int kind=0){
        block(center,X*size.x,Y*size.y,Z*size.z,rgb,bevel,kind);
    }
    void beam(V a,V b,float w,float h,uint32_t rgb,float bevel=0,int kind=0){
        V d=unit(b-a),x=std::abs(d.y)>.985f?unit(cross(d,Z)):unit(cross(Y,d));
        block((a+b)*.5f,x*w,cross(d,x)*h,b-a,rgb,bevel,kind);
    }
    void tube(V a,V b,float r,uint32_t rgb,int kind=0,int sides=12){
        V d=unit(b-a),u=unit(cross(d,std::abs(d.y)>.95f?Z:Y)),v=cross(d,u);
        auto at=[&](int i){float t=tau*i/sides;return u*std::cos(t)+v*std::sin(t);};
        for(int j=0;j<sides;++j){
            V l=at(j),h=at(j+1);
            uint32_t co=color(rgb,kind);
            tri(b,b+l*r,b+h*r,rgb,kind);
            tri(a,a+h*r,a+l*r,rgb,kind);
            for(Vertex q:{Vertex{a+l*r,l,co},Vertex{a+h*r,h,co},Vertex{b+h*r,h,co},
                          Vertex{a+l*r,l,co},Vertex{b+h*r,h,co},Vertex{b+l*r,l,co}})
                vertices.push_back(q);
        }
    }
    #include "cockpit_seat.inl"

    // The 10 m screen has no upright mullions. Only the rim and the optical
    // coating live at screen depth. Exterior geometry keeps binocular depth.
    static constexpr float radius=Structure::bridgeRadius;
    void nacelle(){
        auto flange=[&](float r,float y,float ro,float yo,uint32_t material,int kind){
            for(int i=0;i<192;i++){
                float a=tau*i/192,b=tau*(i+1)/192;
                quad(radial(a,r,y),radial(b,r,y),radial(b,ro,yo),radial(a,ro,yo),material,kind);
            }
        };
        for(float s:{1.f,-1.f}) {
            float y=s>0?3.64f:-2.91f;
            flange(5,y,4.97f,y+.056f*s,metal,1);
            flange(4.97f,y+.056f*s,4.86f,y+.065f*s,aqua,2);
            flange(4.86f,y+.065f*s,4.84f,y+.141f*s,coal,1);
            flange(4.84f,y+.141f*s,4.50f,y+.268f*s,liner,1);
            flange(4.50f,y+.268f*s,4.48f,y+.288f*s,bronze,1);
            flange(4.48f,y+.288f*s,4.39f,y+.32f*s,paint,0);
            flange(4.39f,y+.32f*s,4.37f,y+.32f*s,ice,2);
            for(int i=0;i<96;i++){
                V a=radial(i*tau/96,4.7f,y+.174f*s);
                V b=radial((i+.59f)*tau/96,4.7f,y+.174f*s);
                beam(a,b,.022f,.03f,i%8==0?orange:aqua,0,2);
            }
        }
        // Transparent ceiling, radial bearings and a low lightwell beneath the floating deck.
        flange(4.37f,-3.23f,3.0f,-3.57f,paint,6);
        flange(3.0f,-3.57f,2.97f,-3.57f,ice,2);
        flange(2.97f,-3.57f,1.02f,-3.84f,coal,6);
        flange(1.02f,-3.84f,.82f,-1.34f,metal,1);
        flange(4.37f,3.96f,4.335f,4.05f,metal,1);
        flange(4.335f,4.05f,4.30f,4.10f,coal,0);
    }
    void orbital(){
        // A free-standing navigation globe between the left-hand displays.
        V o{-1.149f,.105f,-.448f};
        for(int j=0;j<24;++j)for(int i=0;i<48;++i){
            for(int k:{0,1,2,0,2,3}){
                float a=tau*(i+(k==1||k==2))/48.f,b=pi*((j+(k>=2))/24.f-.5f);
                V n=radial(a,std::cos(b),std::sin(b));
                vertices.push_back({o+n*.174f,n,color(aqua,7)});
            }
        }
        V u=unit(V{.18f,.52f,-.83f}),v=unit(cross(u,Y));
        auto orbit=[&](float a){return o+u*(.285f*std::cos(a))+v*(.216f*std::sin(a));};
        for(int j=0;j<80;++j)tube(orbit(tau*j/80),orbit(tau*(j+1)/80),.00135f,j%8?bronze:ice,2,4);
        tube(orbit(.41f),orbit(.47f),.009f,orange,2,12);
    }
    void glass(){
        for(int i=0;i<192;i++){
            float a=tau*i/192,b=tau*(i+1)/192;
            // Winding matches the instruments, with the pilot on the front.
            for(int k:{0,2,1,0,3,2}){
                float phi=(k==1||k==2)?b:a, v=k>=2?1.f:0.f;
                vertices.push_back({radial(phi,radius,-2.91f+v*6.55f),{phi/tau,v,0},color(aqua,8)});
            }
        }
    }
    struct Pane{float degrees,distance,y,width,height; int instrument;};
    // Azimuth (positive to the right), radial distance, elevation and
    // physical dimensions in metres. Clear sightline through the centre.
    static constexpr Pane panes[]={
        {-34,1.44f,-.065f,.604f,.46f,0}, {34,1.36f,.023f,.58f,.495f,1},
        {0,1.43f,-.68f,.865f,.20f,2},
        {-35,1.35f,-.473f,.62f,.213f,3}, {35,1.31f,-.425f,.614f,.267f,4},
        {-42,1.48f,.504f,.674f,.363f,5}, {41,1.48f,.496f,.615f,.257f,6},
        {-68,1.39f,-.424f,.762f,.334f,7},
        {-96,1.28f,.105f,.658f,.767f,8}, {-125,1.41f,-.134f,.63f,.524f,9},
        {-123,1.31f,.36f,.678f,.28f,6}, {-154,1.25f,.11f,.62f,.67f,10},
        {175,1.41f,.28f,.774f,.49f,11}, {176,1.29f,-.34f,.612f,.477f,8},
        {141,1.25f,-.055f,.635f,.667f,12}, {111,1.43f,.205f,.68f,.555f,13},
        {107,1.39f,-.335f,.736f,.315f,3}, {81,1.36f,-.067f,.55f,.712f,10},
        {57,1.43f,-.207f,.452f,.70f,9},
    };
    void instruments(){
        for(const Pane& i:panes){
            float a=pi*i.degrees/180;
            V o{std::sin(a)*i.distance,i.y,-std::cos(a)*i.distance};
            V u{std::cos(a),0,std::sin(a)};
            screen(o,u*i.width,Y*i.height,20+i.instrument,uint32_t((i.degrees+180.f)*255.f/360.f)<<16);
        }
    }
    Builder(){
        vertices.reserve(200000);
        unsigned first=0;
        auto finish=[&](Section& range){
            range={first,uint32_t(vertices.size())-first};
            first=uint32_t(vertices.size());
        };
        nacelle();dais();finish(foundation);
        seat();finish(chair);
        orbital();finish(chart);
        glass();finish(panorama);
        instruments();finish(displays);
    }
};
}

