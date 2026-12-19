#pragma once
#include "../game/duel.hpp"
#include "skeleton/math.hpp"
#include <titan/actor.hpp>
#include <cstring>
#include <stdexcept>

// Additional bone transforms and world-space salvos from battle/combat.js.
// They are sampled on the same clock as the flight, independent of frame rate.
// These helpers only touch the current slot's copy of the skin.
namespace duel_fx {
using character::math::Vec;
using character::math::Quat;
using character::math::Affine;
using titan::Actor;
using duel::window;
using duel::pulse;
using duel::smooth;
constexpr Vec xAxis{1,0,0},yAxis{0,1,0},zAxis{0,0,1};
inline Vec xyz(Point3 p){return {p.x,p.y,p.z};}
inline Vec xyz(const float* p){return {p[0],p[1],p[2]};}
inline Vec world(Vec p){return {duel::origin.x-p.x,duel::origin.y+p.y,duel::origin.z-p.z};}
inline void put(float* p,Vec v){p[0]=float(v.x);p[1]=float(v.y);p[2]=float(v.z);}
inline Quat rx(double a){return Quat::axis(xAxis,a);}
inline Quat ry(double a){return Quat::axis(yAxis,a);}
inline Quat rz(double a){return Quat::axis(zAxis,a);}

inline void move(float* matrix,const Affine& a){
    for(int j=0;j<12;j+=4)put(matrix+j,a.direction(xyz(matrix+j)));
    put(matrix+12,a.point(xyz(matrix+12)));
}
inline Affine about(Vec point,Quat q,double scale=1){
    return Affine::local(point-q.rotate(point)*scale,q,{scale,scale,scale});
}
inline Affine localTurn(const Actor& actor,const char* name,Quat turn,double scale=1){
    const auto p=actor.joint(name);
    const Affine m{xyz(p),xyz(p+4),xyz(p+8),xyz(p+12)};
    auto q=m.rotation().unit();
    return about(m.p,q*turn*q.inverse(),scale);
}

// Hero's brace, moving parry and salute. World axes here are +Z-forward
// before the expedition half turn. Both wrists and RIFT follow the spine.
inline Affine stance(const Actor& actor,float t,float* palette=nullptr,bool cockpit=false){
    if(t>=10 && t<29)return {};
    // The movie reveals the airborne carrier abruptly at 6.09. On the
    // continuous approach ease into that pose and keep the pilot shell in
    // its stabilised sensor frame. A tilt around the feet would move the
    // shoulders eleven metres in front of the view. Parries remain live.
    const float air=cockpit?0.f:smooth(t,4.7f,6.09f)*duel::airborne(t);
    const float brace=window(t,7.18f,7.71f,8.21f);
    const float block=window(t,7.76f,8.52f,9.94f);
    const float recoil=pulse(t,8.38f,.43f)+pulse(t,8.72f,.39f)+pulse(t,9.11f,.44f);
    const float salute=smooth(t,29.34f,31.57f);
    auto bend=rz(.18*block-.16*air+.16*salute)*
              ry(-.48*block+.08*recoil-.39*salute)*
              rx(.29*brace-.095*recoil+.12*window(t,29,29.68f,30.92f)-.075*salute);
    auto carrier=Affine::local({},rx(.2*air));
    auto torso=about(xyz(actor.joint("spine")+12),bend)*carrier;
    if(palette){
        const auto neck=about(torso.point(xyz(actor.joint("neck")+12)),rx(-.21*brace-.135*salute))*torso;
        for(unsigned i=0;i<73;++i){
            const bool upper=(i>=2 && i<56) || i==68 || i==71 || i==72;
            if(upper || air>0)move(palette+16*i,i==54 || i==55?neck:upper?torso:carrier);
        }
    }
    return torso;
}

inline void pose(Actor& actor,float t){
    const float phase=t-(t>=19.85f?19.85f:t>=8.5f?8.5f:2.5f);
    const char* action="Vigil";
    float at=phase-6;
    if(t<2.5f){action="Unveil";at=7*smooth(t,-.35f,2.5f);}
    else if(phase<6){action="Barrage";at=phase;}
    else if(t>14.5f && t<19.85f){action="Eclipse";at=(t-14.5f)*6/5.35f;}
    if(std::strcmp(actor.action(),action)!=0 && !actor.play(action))
        throw std::runtime_error("Jinque clip absent");
    if(!actor.seek(at))throw std::runtime_error("Jinque seek failed");
}
inline constexpr const char* palms[]={"Palm_R0","Palm_R1","Palm_R2","Palm_L0","Palm_L1","Palm_L2"};
inline constexpr const char* shoulders[]={"Shoulder_R0","Shoulder_R1","Shoulder_R2",
                                          "Shoulder_L0","Shoulder_L1","Shoulder_L2"};
struct Reaction {
    const Actor& actor;
    duel::Response r;
    Affine root,heart;
    Reaction(const Actor& boss,float t):actor(boss),r(duel::response(t)){
        const double scale=1-.999*r.collapse;
        root=Affine::local({},rx(.038*r.recoil)*rz(.07*r.twist-.16*r.fall),{scale,scale,scale});
        heart=root*localTurn(actor,"Heart",rx(-.20*r.recoil+.48*r.fall)*ry(.25*r.twist));
    }
    Affine arm(unsigned i) const {
        return heart*localTurn(actor,shoulders[i],rx((.12+.09*(i%3))*r.echo)*
                               rz((i<3?-1:1)*(.23*r.echo-.52*r.fall)));
    }
    Vec hand(unsigned i) const {
        float p[3]{};
        if(!actor.socket(palms[i],p))throw std::runtime_error("Jinque palm missing");
        return arm(i).point(xyz(p));
    }
    void apply(float t,float* m) const {
        if(r.recoil==0 && r.echo==0 && r.fall==0 && t<24.1f)return;
        const auto head=heart*localTurn(actor,"Head",rx(-.19*r.echo+.32*r.fall-.46*window(t,24.1f,25.8f,26.6f)));
        const auto wheel=root*localTurn(actor,"Wheel",rz(.26*r.twist+r.fall*1.6),1-.73*r.fall);
        const auto sun=heart*localTurn(actor,"Sun",{},1-.18*r.recoil+.76*r.fall);
        for(int j=0;j<127;++j){
            if((j>=4 && j<52) || (j>=79 && j<109))continue;
            move(m+16*j,j==2?heart:j==3?head:j==76?wheel:j==78?sun:root);
        }
        for(unsigned i=0;i<6;++i){
            const auto a=arm(i);
            for(unsigned j=0;j<8;++j)move(m+16*(4+8*i+j),a);
            for(unsigned j=0;j<5;++j)move(m+16*(79+5*i+j),a);
        }
    }
};

struct Release {unsigned hand;float when,arc,radius;};
inline constexpr Release releases[]={
#include "battle-events.inc"
};
static_assert(std::size(releases)==90);

struct Round {Vec start,delta;float when,life,radius,arc;};
enum class Impact { Cut, Parry, Brake, Finale };
struct Burst {Vec position;float time,strength;Impact kind;};
struct Effects {
    std::vector<Round> rounds;
    std::vector<Burst> impacts;
    float last=-1;

    // Store the release point once, before the caster is pushed away.
    // The last wave is fired during a moving, recoiling, six-arm attack.
    void init(Actor& mech,Actor& demon){
        if(mech.matrixCount()!=73 || demon.matrixCount()!=127)
            throw std::runtime_error("Unexpected duel rigs");
        auto blade=[&](float t,float distance){
            mech.reset();mech.step(.55);
            if(t>=10 && !mech.play("Tempest"))throw std::runtime_error("R19 Tempest missing");
            mech.step(t>=10?t-10:t);
            auto m=mech.weapon();
            return world(stance(mech,t).point(xyz(m+12)-xyz(m+4)*distance));
        };
        for(auto c:duel::cuts)impacts.push_back({blade(c.time,c.distance),c.time,c.strength,Impact::Cut});
        impacts.push_back({world({0,0,0}),duel::contact,1.3f,Impact::Brake});
        impacts.push_back({world({10,52,553}),27.4f,1,Impact::Finale});
        constexpr float distance[]={15,23,12};
        Vec parries[3];
        for(int j=0;j<3;++j){
            parries[j]=blade(duel::guards[j],distance[j]);
            impacts.push_back({parries[j],duel::guards[j],1,Impact::Parry});
        }
        auto launch=[&](Release shot,float wave,float arrival,Vec destination,float radius,float arc){
            const float when=wave+shot.when;
            pose(demon,when);
            auto start=xyz(duel::boss(when))+ry(duel::yaw(when)).rotate(Reaction(demon,when).hand(shot.hand));
            if(arrival<=when)throw std::runtime_error("Invalid Jinque intercept");
            rounds.push_back({start,destination-start,when,arrival-when,radius,arc});
        };
        constexpr int count=int(std::size(releases))-9,nTargets=int(duel::targets.size());
        rounds.reserve(std::size(releases)+66+56);
        for(int i=0;i<count;++i){
            auto shot=releases[i];
            const int n=i*nTargets/count,offset=i-(n*count+nTargets-1)/nTargets;
            const auto point=xyz(duel::targets[n])+Vec{2.7,-2,3}*offset;
            launch(shot,2.5f,duel::impact(n)+offset*.064f,world(point),shot.radius*1.45f,shot.arc*1.7f+4);
            if(!offset)impacts.push_back({world(point),duel::impact(n),.54f,Impact::Cut});
        }
        for(int i=0;i<9;++i)
            launch(releases[count+i],2.5f,duel::guards[i%3],parries[i%3],2.3f,releases[count+i].arc*2);
        for(bool first:{true,false}){
            const float wave=first?8.5f:19.85f,end=first?13.78f:24.98f;
            const int n=first?66:56;
            for(int i=0;i<n;++i){
                auto shot=releases[i];
                const float t=wave+2.48f+(end-wave-2.48f)*i/(n-1);
                const int lane=(i%2?1:-1)*(12+(i*13)%39);
                const auto point=world({double(lane-(first?0:29)),i%4?1:29+16*std::sin(double(i)),
                                        first?(t-10.9)*51:351+(t-23)*31});
                launch(shot,wave,t,point,shot.radius*1.18f,shot.arc*.7f);
                if(i%5==1 && i%4)impacts.push_back({point,t,.52f,Impact::Cut});
            }
        }
        mech.reset();demon.reset();
    }
    // The SDK advances with a delta; on a seek reconstruct the recent
    // history for the 160 ms world-space trail, without simulating 35 s.
    void sample(Actor& mech,float t) {
        if(t==last)return;
        if(t<10){
            if(last<0 || t<last || t-last>.12f){mech.reset();mech.step(.55+t);}
            else mech.step(double(t)-last);
        }else{
            if(last<10 || t<last || t-last>.12f){
                mech.reset();mech.step(.55);
                if(!mech.play("Tempest"))throw std::runtime_error("R19 Tempest missing");
                last=std::max(10.f,t-.22f);
                mech.step(last-10.);
            }
            const int steps=std::max(1,int(std::ceil((t-last)*55)));
            const double dt=(double(t)-last)/steps;
            for(int i=0;i<steps;++i)mech.step(dt);
        }
        last=t;
    }
    static constexpr unsigned capacity=512;
    // Existing instanced flame stream. The integer part of progress selects
    // a different effect after 1, with age within each effect's interval.
    unsigned emit(titan::Projectile* out,float t,const Actor& demon) const {
        unsigned count=0;
        auto add=[&](Vec p,Vec velocity,float radius,float progress){
            if(count==capacity)return;
            auto& s=out[count++];
            put(s.position,p);put(s.velocity,velocity);s.radius=radius;s.progress=progress;
        };
        for(auto& shot:rounds){
            const float u=(t-shot.when)/shot.life;
            if(u<0 || u>=1)continue;
            auto p=shot.start+shot.delta*u;
            auto v=shot.delta;
            p.y+=4*shot.arc*u*(1-u);
            v.y+=4*shot.arc*(1-2*u);
            add(p,v*(1/shot.life),shot.radius,u);
        }
        const float intro=1-smooth(t,2.15f,3.55f);
        const float guard=window(t,15.75f,16.7f,17.33f)+window(t,25,26.32f,26.99f);
        if(intro+guard>.002f){
            const float breach=1.28f*(smooth(t,16.88f,17.36f)*(1-smooth(t,17.38f,18))
                                        +smooth(t,26.52f,27));
            const Vec center=xyz(duel::boss(t))+Vec{0,intro>0?60.:49.,intro>0?-31.:23.};
            add(center,{t,intro+.95*guard,breach},intro>0?84+8*std::cos(t*1.1f):16+37*guard,
                intro>0?2.f:2.5f);
        }
        // The six signs are attached to the live palms, unlike the fireballs.
        const float phase=t-(t>=19.85f?19.85f:t>=8.5f?8.5f:2.5f);
        if(phase>0 && phase<4.7f){
            const float power=smooth(phase,.2f,1.4f)*(1-smooth(phase,3.86f,4.7f));
            const auto recoil=Reaction(demon,t);
            for(unsigned i=0;i<6;++i)
                add(xyz(duel::boss(t))+ry(duel::yaw(t)).rotate(recoil.hand(i)),
                    {t*6+(i%3),power,0},7.5f,2.75f);
        }
        for(auto& impact:impacts){
            const bool finale=impact.kind==Impact::Finale,parry=impact.kind==Impact::Parry;
            if(t<impact.time || t-impact.time>(finale?5.4f:1.2f))continue;
            for(int j=0;j<(finale?3:1);++j){
                const float age=t-impact.time-(j==0?0:j==1?.26f:.54f);
                if(age<0)continue;
                const float k=impact.strength*(j==0?1.f:.56f);
                const Vec pos=impact.position+(j==0?Vec{}:j==1?Vec{26,-12,-6}:Vec{-26,12,-6});
                const float flash=age/(finale?.82f:.32f);
                if(flash<1)add(pos,{},k*(finale?108:29),(parry?4.f:3.f)+flash);
                const float ripple=age/(finale?1.66f:.65f);
                if(ripple<1 && (finale || impact.kind==Impact::Brake))
                    add(pos+Vec{0,1,0},{},k*(finale?145:72)*std::sqrt(ripple),5.f+ripple);
                // Deterministic ballistic fragments, no particle pool, no
                // simulation to catch up when the replay seeks over a frame.
                const int n=finale?82:impact.strength<.6f?7:23;
                for(int i=0;i<n;++i){
                    const float life=age/((finale?1.62f:.42f)*(.56f+float((i*17)%31)/31));
                    if(life>=1)continue;
                    const float a=i*2.399963f+impact.time+j;
                    const float speed=(finale?105.f:74.f)*k*(.58f+float((i*41)%27)/40);
                    Vec v=Vec{std::cos(a),((i*13)%25)/14.-.47,std::sin(a)}*speed;
                    Vec p=pos+v*age;
                    p.y-=age*age*38;v.y-=76*age;
                    if(p.y>duel::origin.y-65)add(p,v,(finale?.97f:.46f)*k*(1-.64f*life),(parry?7.f:6.f)+life);
                }
                if(finale && age<4.8f){
                    for(int i=0;i<13;++i){
                        const float phase=(age-i*.07f)/3.92f;
                        if(phase<0 || phase>=1)continue;
                        const auto center=pos+Vec{17*std::cos(i*2.4+j),phase*58+std::sin(i*2.71)*13,
                                                  18*std::sin(i*2.4+j)}*k;
                        add(center,{i*1.1,0,0},(20+37*phase)*k,8+phase);
                    }
                }
            }
        }
        return count;
    }
};
} // namespace duel_fx
