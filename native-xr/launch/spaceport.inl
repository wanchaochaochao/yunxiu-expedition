// Members of launch_yard::Structure. The launch apron is a single static
// section. Car, gangway, restraining arms and the original hatch remain separate.
static constexpr uint32_t alloy=0x98a1a4, skin=0xd2d1c6, enamel=0xc05037, oxide=0x87372a,
    navy=0x334453, black=0x19222b, zinc=0x778898, glass=0x2a5172,
    corrugated=0x617688, lamp=0xffe4b2, blink=0xf34222, hazard=0xd69c39;
bool atPort=false;
int finish(uint32_t c)const{
    if(c==amber || c==cyan || c==lamp)return 1;
    if(c==glass)return 10;
    if(c==blink)return 11;
    if(c==corrugated)return 12;
    if(c==alloy || c==edge || c==brass)return 13;
    return 6;
}
// Rounded pressure vessels and pipelines. Lighting uses the analytical radial
// normal at each rim, independently of the segment count.
void lathe(V o,float low,float high,float r,float s,uint32_t c,int sides=20){
    const float slope=(r-s)/(high-low);
    uint32_t k=(c&0xff00)+(c>>16)+((c&255)<<16)+(uint32_t(finish(c))<<24);
    for(int i=0;i<sides;i++){
        float a=tau*i/sides,b=tau*(i+1)/sides;
        V n=unit(radial(a,1,slope)),m=unit(radial(b,1,slope));
        Vertex p{o+radial(a,r,low),n,k},q{o+radial(b,r,low),m,k},
               u{o+radial(b,s,high),m,k},v{o+radial(a,s,high),n,k};
        vertices.insert(vertices.end(),{p,q,u,p,u,v});
    }
}
void arch(V o,float y,float r,float h,uint32_t c,int sides=20){
    V prev{r,y,0};
    for(int i=1;i<=5;i++){
        float a=tau*.05f*i;
        V p{r*std::max(.001f,std::cos(a)),y+h*std::sin(a),0};
        lathe(o,prev.y,p.y,prev.x,p.x,c,sides);
        prev=p;
    }
}
void guard(V a,V b,float h=1.06f,int posts=4){
    V top{0,h,0};
    rail(a+top,b+top,.068f,hazard);
    rail(a+top*.49f,b+top*.49f,.049f,zinc);
    for(int i=0;i<=posts;i++){
        V p=a+(b-a)*(float(i)/posts);
        rail(p,p+top,.073f,zinc);
    }
}
void gantry(float x,float z,int floors,float w,float h){
    const float top=floors*h;
    const bool cage=w<2.f;
    const bool main=w>3.4f;
    const float size=cage?.14f:.38f;
    // Four latticed chords around the insulated feed lines. The red-grey
    // service core has different sections for electrical and fluid systems.
    V o{x,0,z};
    box(o+V{0,.38f,0},{2.44f*w,.84f,2.44f*w},zinc);
    box(o+V{0,top*.5f,-.28f*w},{.62f*w,top,.73f*w},corrugated);
    for(float s:{-1.f,1.f}){
        for(float t:{-1.f,1.f}){
            V p{x+w*s,top*.5f,z+w*t};
            box(p,{size,top,size},alloy);
            if(main||cage){
                box(p+V{0,0,size*.5f*t},{size*1.48f,top,.12f},skin);
                box({p.x,1,p.z},{size*2.7f,2,size*2.7f},navy);
            }
        }
        lathe(o+V{.62f*s*w,0,0},0,top,.163f*w,.163f*w,s>0?oxide:alloy,10);
        if(main)lathe(o+V{.33f*s*w,0,w*.53f},0,top,.37f,.37f,s<0?skin:zinc,8);
        V mast{x+s*w,top,z+w};
        rail(mast,mast+V{0,4,0},.13f,zinc);
        box(mast+V{0,4,0},{.25f,.33f,.25f},blink);
    }
    for(int i=0;i<=floors;i++){
        float y=i*h;
        box(o+V{0,y,0},{2.24f*w,.35f,2.24f*w},navy);
        box(o+V{0,y+.15f,0},{2.29f*w,.12f,2.29f*w},i%3?alloy:enamel);
        if(i==floors || (i%3==1 && main)){
            for(float s:{-1.f,1.f}){
                guard({x-1.1f*w,y+.18f,z+1.1f*w*s},{x+1.1f*w,y+.18f,z+1.1f*w*s});
                guard({x+1.1f*w*s,y+.18f,z-1.1f*w},{x+1.1f*w*s,y+.18f,z+1.1f*w});
            }
        }
        if(i==floors)break;
        float a=w*(i%2?1:-1);
        for(float s:{-1.f,1.f}){
            rail({x+a,y,z+w*s},{x-a,y+h,z+w*s},.059f*w,i%3?zinc:enamel);
            rail({x+w*s,y,z-a},{x+w*s,y+h,z+a},.057f*w,i%3?navy:enamel);
            if(main){
                rail({x-a,y,z+w*s},{x+a,y+h,z+w*s},.034f*w,skin);
                rail({x+w*s,y,z+a},{x+w*s,y+h,z-a},.034f*w,skin);
            }
            box({x,y+h-.26f,z+1.115f*w*s},{.51f*w,.12f,.2f},lamp);
            // Flange couplers and ribs.
            box({x+.62f*s*w,y+.65f,z},{.369f*w,.15f,.369f*w},navy);
        }
    }
}
// Articulated hold-down arm. All the bracing, lighting and supply lines are
// in the moving section so the whole assembly withdraws before ignition.
void restraint(float side,float y){
    auto p=[&](float x,float h,float z){return V{x*side,y+h,-9+z};};
    box(p(21,.59f,0),{18.9f,.45f,3.9f},navy);
    box(p(12,0,0),{1.8f,2.1f,4.15f},oxide);
    box(p(11.05f,0,0),{.27f,1.98f,4.16f},navy);
    for(int i=0;i<6;i++){
        float z=-1.71f+i*.685f;
        box(p(10.88f,.12f,z),{.12f,1.38f,.55f},black);
        box(p(10.8f,.12f,z),{.11f,1.02f,.22f},alloy);
        box(p(10.72f,-.61f,z),{.115f,.125f,.27f},i%3?amber:lamp);
    }
    for(float z:{-1.8f,1.8f}){
        rail(p(12,-.69f,z),p(30,-.69f,z),.26f,skin);
        rail(p(12,.71f,z),p(30,.71f,z),.21f,enamel);
        for(int i=0;i<12;i++)
            rail(p(12+1.5f*i,i%2?.6f:-.68f,z),p(13.5f+1.5f*i,i%2?-.68f:.6f,z),.14f,alloy);
        guard(p(12,.83f,z),p(28,.83f,z),1.f,7);
        rail(p(27,-6,z),p(15,-.78f,z),.42f,oxide);
        rail(p(26.5f,-5.25f,z),p(21,-.78f,z),.16f,alloy);
        for(int i=0;i<3;++i)box(p(14+i*6.f,-.65f,z*1.07f),{1,.087f,.09f},lamp);
        box(p(12,.12f,z*1.14f),{1.64f,1.44f,.12f},hazard);
        for(int i=0;i<3;i++)
            rail(p(11.25f+i*.43f,-.52f,z*1.19f),p(11.67f+i*.43f,.77f,z*1.19f),.2f,black);
    }
    for(int i=-1;i<=1;i++)
        tube(p(12,0,i*.74f),p(31,0,i*.74f),.24f,i?alloy:enamel);
}
void cryogen(V o,float r,float h){
    lathe(o,-.03f,1,r*1.2f,r*1.18f,navy);
    lathe(o,1,h,r,r,skin,28);
    arch(o,h,r,.56f*r,skin,28);
    for(float y:{1.1f,.78f*h,h})
        lathe(o,y,y+.38f,r+.055f,r+.055f,y==.78f*h?enamel:zinc,28);
    lathe(o,1.5f,2.1f,r+.075f,r+.075f,enamel,28);
    lathe(o,h-2.15f,h-1.4f,r+.06f,r+.06f,oxide,28);
    for(float s:{-1.f,1.f}){
        V foot=o+V{r*.46f*s,0,r*.94f};
        lathe(foot,.055f,h+1,.21f,.21f,s<0?navy:alloy,8);
        rail(foot+V{0,h+1,0},o+V{0,h+1.92f,0},.24f,zinc);
        for(int i=0;i<6;i++)box(foot+V{0,h*(i+.56f)/6,0},{.66f,.17f,.85f},zinc);
    }
    lathe(o,h+.45f*r,h+.56f*r+1,.57f,.54f,steel,10);
    box(o+V{0,h+.56f*r+1,0},{.38f,.64f,.38f},blink);
    // Crowning maintenance ring and safety barrier.
    for(int j=0;j<16;j++){
        float a=tau*j/16,b=tau*(j+1)/16;
        rail(o+radial(a,r*1.11f,h-.9f),o+radial(b,r*1.11f,h-.9f),.21f,navy);
        rail(o+radial(a,r*1.11f,h+.18f),o+radial(b,r*1.11f,h+.18f),.075f,hazard);
        rail(o+radial(a,r*1.11f,h-.9f),o+radial(a,r*1.11f,h+.18f),.064f,alloy);
        if(!(j%2))rail(o+radial(a,r*1.11f,h-.9f),o+radial(a,r*.95f,h-1.74f),.11f,zinc);
    }
}
void trackingDish(V o,float r,V look){
    lathe(o,-.02f,r*1.25f,r*.56f,r*.2f,skin,12);
    lathe(o,r,r*1.22f,r*.34f,r*.33f,oxide,12);
    V axis=unit(look),u=unit(cross(axis,V{0,1,0})),v=cross(u,axis);
    V p=o+V{0,r*1.23f,0};
    auto point=[&](float a,float t){return p+(u*std::sin(a)+v*std::cos(a))*(r*t)+axis*(.33f*r*t*t);};
    for(int i=0;i<24;i++){
        float a=tau*i/24,b=tau*(i+1)/24;
        for(int j=1;j<=4;j++)
            quad(point(a,.25f*(j-1)),point(a,.25f*j),point(b,.25f*j),point(b,.25f*(j-1)),skin);
        rail(point(a,1),point(b,1),.13f,alloy);
        if(!(i%2))rail(p-axis*.23f,point(a,1),.23f,zinc);
        if(!(i%8))rail(point(a,.94f),p+axis*(r*.87f),.15f,steel);
    }
    box(p+axis*(r*.87f),{1.1f,1.04f,1.1f},navy);
}
void hangar(V o,float k,int dir){
    // A ribbed assembly hall with side clean rooms, sliding weather seals,
    // elevated observation galleries and roof lanterns.
    auto p=[&](float x,float y,float z){return o+V{x*k,y*k,z*k*dir};};
    auto b=[&](float x,float y,float z,float w,float h,float d,uint32_t c){
        box(p(x,y,z),{w*k,h*k,d*k},c);
    };
    b(0,14.9f,0,59,30,42,corrugated);
    b(0,29.95f,0,60,1,43,navy);
    b(0,30.5f,0,62,.48f,45,skin);
    b(0,24.6f,21.18f,58,6.4f,.58f,skin);
    b(0,28.83f,21.35f,58,.64f,.3f,enamel);
    b(0,10.5f,21.35f,40,21,.61f,navy);
    b(0,10.28f,21.63f,38,20.6f,.38f,corrugated);
    b(0,21.05f,22.33f,42,.42f,3.5f,alloy);
    b(0,20.32f,22.31f,41,.31f,2.95f,black);
    for(int i=-3;i<=3;i++){
        b(i*5.33f,10.02f,21.9f,.31f,20.14f,.26f,dark);
        b(i*5.33f,20.05f,23.36f,1.88f,.24f,.38f,lamp);
    }
    for(float s:{-1.f,1.f}){
        b(25*s,14.9f,21.96f,6.5f,29.9f,2.44f,skin);
        b(25*s,21,23.2f,6.67f,9,.81f,oxide);
        b(25*s,5,23.3f,6.6f,9.81f,.51f,navy);
        for(int j=0;j<7;j++)b(25*s,1.9f+j*.84f,23.57f,4.54f,.35f,.36f,zinc);
        b(25*s,12,23.32f,5.82f,2.12f,.43f,glass);
        b(25*s,12.91f,23.77f,6.3f,.34f,1.21f,navy);
        for(int j=0;j<4;j++)b(25*s,17.88f+j*1.85f,23.64f,6.57f,.21f,.34f,alloy);
        for(int j=0;j<6;j++)b(30.27f*s,15,17-j*6.47f,1.48f,30,.7f,zinc);
        b(34*s,5.3f,2.8f,13.7f,10.75f,41,alloy);
        b(34*s,9.16f,3,14,1.88f,42,glass);
        b(34*s,10.96f,3,15,.71f,42,navy);
        for(int j=0;j<5;j++){
            b(32*s,11.93f,16-j*6.55f,5.6f,1.52f,4.5f,zinc);
            b(32*s,12.74f,16-j*6.55f,4.8f,.33f,3.9f,navy);
        }
        b(17*s,30.93f,0,5.5f,1.02f,39,glass);
        b(28.7f*s,32,18,.19f,3.2f,.19f,steel);
        b(28.7f*s,33.61f,18,.34f,.44f,.34f,blink);
        b(15.9f*s,25,21.9f,8.5f,2.8f,.66f,glass);
    }
    if(dir<0)return;
    // Raised stencil on the facade. Same unit designation as the chest hatch.
    auto stroke=[&](float x,float y,float x2,float y2){
        rail(p(dir*x,y,21.67f),p(dir*x2,y2,21.67f),.67f*k,navy);
    };
    stroke(-4,22.67f,-4,26.97f);stroke(-.92f,22.67f,-.92f,26.97f);
    stroke(-4.28f,22.87f,-.7f,22.87f);stroke(-4.28f,26.69f,-.7f,26.69f);
    stroke(.78f,26.69f,4.24f,26.69f);stroke(4.11f,26.69f,1.65f,22.64f);
}
void control(V o){
    // Operations gallery and cantilevered observation deck.
    box(o+V{0,6,0},{46,12.12f,22},skin);
    for(int i=0;i<3;i++){
        box(o+V{0,2+3.9f*i,0},{46.56f,2,22.28f},glass);
        box(o+V{0,3.19f+3.9f*i,0},{47,.38f,23},navy);
    }
    box(o+V{0,12,0},{48,.85f,24},navy);
    for(float s:{-1.f,1.f}){
        box(o+V{0,2.63f,12.25f*s},{9,.3f,3.15f},zinc);
        for(int i=-5;i<=5;i++)
            box(o+V{4.51f*i,6.f,11.25f*s},{.46f,11.96f,.47f},skin);
        for(int j=0;j<4;j++){
            box(o+V{22.95f*s,6,5.f*j-7.5f},{.96f,12,.55f},navy);
        }
    }
    box(o+V{0,1.32f,11.8f},{6.83f,2.61f,1.48f},glass);
    box(o+V{0,.24f,13.45f},{9,.49f,1.7f},zinc);
    box(o+V{0,.12f,14.53f},{9.25f,.26f,.6f},alloy);
    V p=o+V{9,0,-2};
    lathe(p,12,34,6,4.1f,skin,8);
    lathe(p,32,35,4.5f,9.85f,navy,12);
    lathe(p,35,36,9.85f,9.8f,skin,12);
    lathe(p,36,40.4f,8,9.4f,glass,12);
    lathe(p,40.4f,40.8f,10.8f,10.8f,black,12);
    lathe(p,40.8f,41.6f,10.8f,9.5f,skin,12);
    lathe(p,41.6f,42.9f,9.5f,.05f,navy,12);
    for(int i=0;i<12;i++){
        float a=i*tau/12;
        rail(p+radial(a,8,36),p+radial(a,9.4f,40.47f),.24f,zinc);
    }
    for(float x:{-1.f,0.f,1.f}){
        rail(p+V{x*4,42,0},p+V{x*4,46+6*(1-std::abs(x)),0},.2f,steel);
        box(p+V{x*4,46+6*(1-std::abs(x)),0},{.44f,.64f,.44f},blink);
    }
    trackingDish(o+V{-11,12,0},6.2f,{.3f,.9f,.43f});
}
void serviceVehicle(V p,bool tanker,float side){
    auto b=[&](float x,float y,float z,float w,float h,float d,uint32_t c){
        box(p+V{x*side,y,z},{w,h,d},c);
    };
    b(0,.81f,0,8.7f,.42f,2.5f,black);
    b(3.1f,1.77f,0,2.34f,1.85f,2.53f,tanker?oxide:hazard);
    b(3.25f,2.43f,0,2.14f,.93f,2.56f,glass);
    b(3.1f,2.95f,0,2.48f,.18f,2.61f,skin);
    b(3.f,3.14f,0,.28f,.28f,1.11f,amber);
    for(float z:{-1.21f,1.21f}){
        b(4.32f,1.16f,z*.7f,.15f,.33f,.52f,lamp);
        for(float x:{-3.35f,-1.95f,2.9f}){
            b(x,.62f,z,1.14f,1.25f,.42f,black);
            b(x,.62f,z*1.21f,.64f,.64f,.08f,zinc);
        }
    }
    if(tanker){
        tube(p+V{-4.32f*side,2,0},p+V{1.63f*side,2,0},1.06f,skin);
        for(int i=-1;i<=1;i++)b(-1.33f+2.98f*i,2,0,.13f,2.03f,2.09f,navy);
    }else b(-1.32f,2,0,5.9f,1.96f,2.57f,corrugated);
}
void crane(float s){
    auto p=[s](float x,float y,float z){return V{x*s,y,z-10};};
    box(p(31,77.6f,0),{6,1.56f,6},navy);
    box(p(32,85.5f,0),{1.22f,15,1.4f},oxide);
    box(p(32,93,0),{.37f,.65f,.44f},blink);
    box(p(37,80,0),{5.64f,3.3f,4.6f},alloy);
    box(p(37,80.5f,0),{5.69f,.97f,4.66f},glass);
    for(float z:{-1.3f,1.3f}){
        rail(p(8,78,z),p(43,78,z),.32f,oxide);
        rail(p(8,80.4f,z),p(43,80.4f,z),.24f,enamel);
        rail(p(32,92,0),p(9,80.4f,z),.091f,steel);
        rail(p(32,92,0),p(21,80.4f,z),.094f,steel);
        rail(p(32,92,0),p(42,80.4f,z),.124f,steel);
        for(int j=0;j<14;j++){
            rail(p(8+j*2.5f,j%2?78:80.4f,z),p(10.5f+j*2.5f,j%2?80.4f:78,z),.21f,(j/2)%2?enamel:skin);
            if(z>0)rail(p(8+j*2.5f,78,-z),p(8+j*2.5f,78,z),.16f,steel);
        }
        rail(p(12,78,z*.67f),p(12,67,z*.67f),.083f,black);
    }
    box(p(12,77.57f,0),{2.65f,.8f,3.56f},navy);
    box(p(12,67,0),{1.2f,.75f,2.13f},hazard);
    box(p(12,66.11f,0),{.49f,1.36f,.6f},steel);
}
// Project fronts of the fixed launch structures on the flat apron just once
// when building the station. This keeps tight contact shadows without an
// extra render pass or shadow texture. Skip strands below the distant pixel size.
void apronShade(size_t first=0){
    const size_t end=vertices.size();
    auto project=[](V p){return V{p.x+1.25349f*(p.y+.02f),-.016f,p.z-1.18962f*(p.y+.02f)};};
    for(size_t i=first;i<end;i+=3){
        Vertex a=vertices[i],b=vertices[i+1],c=vertices[i+2];
        auto n=a.normal;
        if(n.y*.501f-n.x*.628f+n.z*.596f<=0 || a.point.y+b.point.y+c.point.y<.12f)continue;
        V p=project(a.point),q=project(b.point),r=project(c.point);
        if(cross(q-p,r-p).y<.25f)continue;
        auto outside=[](V x){return std::abs(x.x)>310 || x.z>218 || x.z< -848;};
        if(outside(p)||outside(q)||outside(r))continue;
        for(V x:{p,q,r})vertices.push_back({x,{0,1,0},0x08000000});
    }
}
void orbitalDock(float x,float z,float k){
    // Heavy lift booster undergoing integration at the secondary cradle.
    V o{x,0,z};
    box(o+V{0,-3,0},{84*k,15,105*k},zinc);
    box(o+V{0,5,0},{34*k,2,38*k},navy);
    for(float s:{-1.f,1.f}){
        V b=o+V{9.f*k*s,6,0};
        lathe(b,0,7*k,3.4f*k,3.8f*k,navy,12);
        lathe(b,7*k,42*k,3.8f*k,3.8f*k,skin,12);
        lathe(b,42*k,43.5f*k,3.85f*k,3.85f*k,oxide,12);
        lathe(b,43.5f*k,52*k,3.8f*k,.05f*k,skin,12);
    }
    lathe(o,6,17*k,5*k,5*k,navy);
    lathe(o,17*k,59*k,5*k,5*k,white);
    lathe(o,59*k,66*k,5*k,5*k,black);
    lathe(o,66*k,89*k,5*k,5*k,skin);
    lathe(o,89*k,91*k,5*k,5*k,oxide);
    lathe(o,91*k,96*k,5*k,6.5f*k,skin);
    lathe(o,96*k,110*k,6.5f*k,6.5f*k,skin);
    arch(o,110*k,6.5f*k,13*k,white);
    for(float s:{1.f,-1.f})rail(o+V{0,16*k,5*s*k},o+V{0,65*k,5*s*k},.59f,zinc);
    box(o+V{0,78*k,5*k},{2.3f*k,6.1f*k,.54f},enamel);
    // Lattice elevator mast with linked servicing decks.
    V main=o+V{19*k,6,-5*k};
    box(main+V{0,54*k,0},{5.4f*k,109*k,4.3f*k},corrugated);
    for(float s:{-1.f,1.f}){
        V e=main+V{5*k*s,0,3.3f*k};
        rail(e,e+V{0,126*k,0},.93f,steel);
        box(e+V{0,126*k,0},{.8f,1,.91f},blink);
        for(int i=0;i<10;i++){
            V a=e+V{0,i*11.f*k,0};
            rail(a,a+V{-10*k*s,11.f*k,0},.65f,alloy);
            rail(a,a+V{0,11.f*k,0},.93f,i%2?oxide:skin);
        }
    }
    for(float y:{21.f,49.f,68.f,84.f,105.f}){
        box(main+V{-7.4f*k,y*k,0},{23*k,1.57f*k,7.76f*k},oxide);
        rail(main+V{0,(y-8)*k,3*k},main+V{-13*k,y*k,3*k},1.3f,navy);
    }
}
void shoreline(){
    // Reclaimed harbour with natural gaps out to sea. Low roofs and sunlit
    // windows preserve the scale of the foreground crane from the pilot seat.
    box({0,-6,-1060},{1250,14,174},zinc);
    box({-516,-6,-275},{136,14,1400},zinc);
    for(int i=0;i<37;i++){
        if(i==4||i==11||i==12||i==17||i==18||i==22||i==32)continue;
        float x=i*32-597.f,z=-1070+32*std::sin(i*5.1f);
        float y=8+15*std::sin(1.4f*i)*std::sin(1.4f*i);
        if(i%5==1)y+=14;
        float w=(i%4)?13.f+11*std::sin(.81f*i)*std::sin(.81f*i):28.f;
        box({x,.5f*y,z},{w,y,36},i%4?alloy:corrugated);
        box({x,y-3,z},{w+.22f,2.7f,36.3f},glass);
        box({x,y+.35f,z},{w+1.3f,1.2f,37.3f},navy);
        if(i%6==1)trackingDish({x-24,1,z+28},12,{-.23f,.66f,.1f});
        if(i%2==0)box({x-5,y+2.2f,z+6},{11,3.2f,12},skin);
        if(i%5==1){
            lathe({x,0,z},y,y+26,1.15f,.45f,oxide,6);
            box({x,y+26,z},{1,1.8f,1},blink);
        }
    }
    V hub{19,1,-1024};
    for(float s:{-1.f,1.f}){
        for(int i=0;i<3;i++){
            float x=s*(56+i*26.f);
            V p=hub+V{x,0,s*2.3f};
            float y=14+9*std::abs(i-2);
            box(p+V{0,.5f*y,0},{21,y,32},s<0?navy:zinc);
            box(p+V{0,y-3,0},{22,3,32.4f},glass);
            box(p+V{0,y+.7f,0},{23,1.4f,34},skin);
        }
        V p=hub+V{s*26,0,18};
        lathe(p,0,16,8.82f,8.8f,zinc,12);
        lathe(p,15,18,10,10,oxide,12);
        arch(p,18,9.67f,10,alloy,16);
    }
    for(int i=0;i<31;i++){
        if(i%4==1)continue;
        float z=41.f*i-887,x=-502-17*std::cos(i*11.f);
        lathe({x,0,z},0,15,12,12,skin,10);
        lathe({x,0,z},15,19,12,.02f,zinc,10);
    }
    orbitalDock(-390,-470,1.03f);
    orbitalDock(-465,193,.85f);
    for(float z:{-441.f,-497.f}){
        box({-378,-2,z},{142,3.8f,8},alloy);
        for(int j=0;j<6;j++)box({-316-j*25.f,-5,z},{2.4f,9.8f,6},navy);
    }
    for(int i=0;i<15;i++){
        float z=430+18*std::sin(i*11.f),x=(i-7)*62.f;
        lathe({x,0,z},-10,53,2.3f,.92f,skin,8);
        box({x,52.5f,z},{3.76f,3.3f,5},zinc);
        V hub{x,52.5f,z-3};
        size_t first=vertices.size();
        for(int j=0;j<3;j++){
            float a=i*11.f+tau*j/3;
            V d{std::cos(a),std::sin(a),0},l{-d.y,d.x,0};
            quad(hub,hub+d*7+l*1.6f,hub+d*24,hub+d*7-l*.65f,skin);
            rail(hub+d*21,hub+d*24,.49f,enamel);
        }
        for(size_t j=first;j<vertices.size();j++)
            vertices[j].color=(vertices[j].color&0xffffffu)|(14u<<24);
    }
}
void serviceTowers(){
    const size_t first=vertices.size();
    // Cross-tied stainless feed runs with captive elbow joints, valve
    // chambers, and caged ladders up the sides of the crew access tower.
    for(float s:{-1.f,1.f}){
        for(int j=0;j<3;j++){
            float x=31*s+s*(j-1)*.61f;
            V a{x,0,-5.52f};
            lathe(a,.1f,63+3*j,.205f,.205f,j==1?enamel:alloy,9);
            for(int k=0;k<=10;k++){
                V p=a+V{0,1.5f+k*6,0};
                box(p,{.48f,.24f,.57f},navy);
                box(p+V{0,.26f,0},{.45f,.16f,.47f},hazard);
            }
            tube({x,63+3.f*j,-5.52f},{x,63+3.f*j,-11.52f},.203f,alloy);
        }
        for(int j=0;j<3;j++){
            V a{31*s,11.f+j*21,-5.52f};
            box(a,{2.63f,1.86f,1.34f},navy);
            box(a+V{0,.27f,.72f},{2.2f,.66f,.17f},corrugated);
            box(a+V{0,-.36f,.71f},{1.95f,.24f,.16f},skin);
        }
        gantry(31*s,-10,11,3.9f,7);
        crane(s);
    }
    apronShade(first);
}
void utilities(){
    for(float s:{-1.f,1.f}){
        // The moving lift travels between these fixed transmission channels.
        float m=boarding::x+4.12f*s;
        float z=boarding::liftZ+1.74f;
        for(int j=0;j<3;j++){
            float x=m+s*(.51f*j-.42f);
            lathe({x,0,z},.11f,39,.153f,.153f,j?alloy:enamel,9);
            for(int k=0;k<8;k++){
                float y=1.7f+k*4.88f;
                box({x,y,z},{.39f,.16f,.55f},navy);
                box({x,y+.47f,z},{.32f,.23f,.318f},j?oxide:skin);
            }
        }
        for(float a:{.82f,1.37f})rail({m+s*a,0,z},{m+s*a,39,z},.076f,alloy);
        for(int i=0;i<85;i++)
            rail({m+s*.82f,.42f+i*.45f,z},{m+s*1.37f,.42f+i*.45f,z},.046f,zinc);
        for(int j=0;j<6;j++){
            float x=m-1.6f*s,y=1.4f+j*6.4f;
            box({x,y,boarding::liftZ-1.58f},{.46f,1.71f,.73f},oxide);
            box({x,y+.24f,boarding::liftZ-1.58f},{.49f,.66f,.78f},skin);
        }
        // A walkable service run along the two rows of vent cabinets.
        for(int j=0;j<8;j++){
            float x=s*(134.66f+j*3);
            box({x,1.56f,-83.28f},{.33f,3.24f,.35f},navy);
        }
        for(int j=0;j<3;j++)
            tube({134.66f*s,2.66f+j*.47f,-83.28f},{155.66f*s,2.66f+j*.47f,-83.28f},.164f,j?alloy:oxide);
        for(float x:{134.66f,155.66f}){
            box({x*s,2.13f,-83.28f},{1.53f,4.35f,1.54f},corrugated);
            box({x*s,4.24f,-83.28f},{1.78f,.34f,1.84f},navy);
        }
    }
}
void terminal(){
    // Canopy truss, roof ridge vents and glazing above the door leaves.
    V p{238,0,-399};
    for(float s:{1.f,-1.f}){
        for(int i=0;i<9;i++){
            float x=2.17f+i*2.35f;
            rail(p+V{x*s,21.31f,23.8f},p+V{(x-1.13f)*s,22.31f,23.8f},.13f,steel);
            rail(p+V{x*s,21.31f,23.8f},p+V{(x+1.13f)*s,22.31f,23.8f},.13f,steel);
        }
        box(p+V{25*s,3.12f,24.8f},{7,1.12f,2.67f},black);
        box(p+V{25*s,3.63f,24.8f},{7.42f,.27f,2.81f},skin);
        box(p+V{25*s,1.31f,24.4f},{4,2.67f,2.63f},glass);
        box(p+V{19.89f*s,10.16f,22.21f},{.76f,20.43f,1.68f},alloy);
        for(int i=0;i<7;i++)box(p+V{19.89f*s,1.71f+i*2.68f,23.11f},{.8f,1.2f,.19f},oxide);
        box(p+V{7.21f*s,31.62f,0},{3.62f,2.29f,26},corrugated);
        box(p+V{7.21f*s,32.85f,0},{4,.22f,26.47f},alloy);
        box(p+V{7.21f*s,32.f,13.26f},{2.74f,.81f,.61f},navy);
        for(int i=0;i<5;i++){
            box(p+V{11.3f*s,31.41f,16.f-i*7.f},{2.79f,1.71f,3.18f},zinc);
            box(p+V{11.3f*s,32.31f,16.f-i*7.f},{2.52f,.18f,2.63f},navy);
        }
    }
    box(p+V{0,22.32f,23.8f},{43,.21f,.28f},zinc);
    for(int i=-3;i<=2;i++){
        float x=i*5.33f+2.66f;
        box(p+V{x,16.2f,22.21f},{4.8f,2.12f,.71f},glass);
        box(p+V{x,17.42f,22.48f},{5.33f,.27f,.85f},navy);
        box(p+V{x,4.12f,22.06f},{5.09f,.36f,.46f},skin);
    }
    for(float y:{1.f,7.7f,15.f,19.23f}){
        box(p+V{0,y,22.07f},{38,.25f,.25f},navy);
    }
    // Rooftop radar, cooling stacks and an off-axis comms substation.
    V c{234,0,-189};
    for(int i=0;i<4;i++){
        box(c+V{-12+5.f*i,13.53f,7},{3.85f,2.47f,4.2f},alloy);
        box(c+V{-12+5.f*i,14.63f,7},{3.15f,.23f,3.73f},navy);
    }
    guard(c+V{-23,12.51f,11.47f},c+V{23,12.51f,11.47f},1.18f,18);
    V tower=c+V{9,0,-2};
    for(int i=0;i<12;i++){
        float a=i*tau/12,b=(i+1)*tau/12;
        rail(tower+radial(a,10.16f,35.95f),tower+radial(b,10.16f,35.95f),.21f,zinc);
        rail(tower+radial(a,10.16f,36),tower+radial(a,10.16f,37.24f),.13f,zinc);
        rail(tower+radial(a,10.16f,37.24f),tower+radial(b,10.16f,37.24f),.13f,zinc);
        rail(tower+radial(a,4.4f,32),tower+radial(a,5.65f,12),.47f,zinc);
    }
    lathe(tower,22.7f,24,5.56f,5.49f,navy,16);
    lathe(tower,25.1f,25.81f,5.49f,5.4f,oxide,16);
    lathe(tower,42,43.5f,4.21f,3.61f,navy);
    arch(tower,43.5f,3.61f,4.1f,skin);
    box(c+V{27,3.52f,2},{10,7.1f,18},corrugated);
    box(c+V{27,7.3f,2},{11,.62f,19},alloy);
    box(c+V{27,4.52f,11.2f},{9,1.3f,.52f},glass);
}
// A CPU-only orthographic depth bake for the stationary masts and façades.
// Use the normal's length for visibility, so the vertex format, draw calls and
// texture set do not change. The movable gangway and machinery never cast
// into this map. The more detailed contact shadows on the apron are separate.
void bakeLight(){
    constexpr int side=1536;
    std::vector<float> map(size_t(side)*side,-80.f);
    auto uv=[](V p){return V{(p.x+1.25349f*p.y)*2+768,(p.z-1.18962f*p.y)*1.35f+1216,p.y};};
    for(size_t i=0;i<vertices.size();i+=3){
        V a=uv(vertices[i].point),b=uv(vertices[i+1].point),c=uv(vertices[i+2].point);
        if(a.z+b.z+c.z<.9f)continue;
        V s=b-a,t=c-a;
        float det=s.x*t.y-s.y*t.x;
        if(det>-.13f)continue;
        int x0=std::max(0,int(std::min({a.x,b.x,c.x}))),x1=std::min(side-1,int(std::max({a.x,b.x,c.x})));
        int y0=std::max(0,int(std::min({a.y,b.y,c.y}))),y1=std::min(side-1,int(std::max({a.y,b.y,c.y})));
        float inv=1/det;
        for(int j=y0;j<=y1;++j)for(int k=x0;k<=x1;++k){
            float u=(k-a.x)*t.y-(j-a.y)*t.x,v=s.x*(j-a.y)-s.y*(k-a.x);
            if(u>0||v>0||u+v<det)continue;
            float h=a.z+inv*(u*s.z+v*t.z);
            map[j*side+k]=std::max(map[j*side+k],h);
        }
    }
    for(size_t i=0;i<vertices.size();i+=3){
        V center=(vertices[i].point+vertices[i+1].point+vertices[i+2].point)*(1.f/3.f);
        for(size_t j=i;j<i+3;++j){
            Vertex& v=vertices[j];
            V p=uv(v.point*.935f+center*.065f);
            int x=int(p.x+.5f),y=int(p.y+.5f);
            if(x<=0||y<=0||x>=side-1||y>=side-1)continue;
            int id=x+y*side;float shade=0;
            for(int k:{0,1,-1,side,-side})
                shade+=map[id+k]>p.z+.61f?.2f:0.f;
            v.normal=v.normal*(1-.53f*shade);
        }
    }
}
void staticYard(){
    atPort=true;
    // Breakwater, access road, and supply berths on the sheltered side.
    box({0,-5.11f,-315},{620,10.12f,1066},zinc);
    for(float s:{-1.f,1.f}){
        box({s*310,-2,-315},{1.2f,4.4f,1066},navy);
        box({0,-2,s*533-315},{620,4.4f,1.2f},navy);
        for(int i=-12;i<=12;i++){
            box({s*310.8f,-2,43.f*i-315},{2.1f,5.9f,2.4f},black);
            box({25.f*i,-2,s*533.8f-315},{2.4f,5.9f,2.1f},black);
        }
    }
    for(float x:{-181.f,153.f}){
        box({x,-1.4f,288},{14,2.63f,142},alloy);
        for(int j=0;j<7;j++){
            box({x,-5.f,230+21.f*j},{12,10,2},navy);
            box({x-6,.26f,230+21.f*j},{.38f,.63f,.42f},amber);
        }
    }
    hangar({238,0,-399},1,1);
    hangar({118,0,141},.78f,-1);
    hangar({-112,0,171},.58f,-1);
    control({234,0,-189});
    control({-146,0,49});
    trackingDish({-226,0,-76},14,{.5f,1,.85f});
    trackingDish({-241,0,-133},10,{.52f,1,.85f});
    trackingDish({-45,0,140},12,{1,.7f,-.54f});
    // Cryogenic stores are in three groups tied into a shared pipe rack.
    for(float s:{-1.f,1.f}){
        for(int i=0;i<3;i++){
            float x=113.f*s,z=(i-1)*28.f;
            cryogen({x,0,z},i==1?9.7f:7.7f,i==1?27:19);
            for(float y:{1.5f,2.9f}){
                tube({x,y,z},{93*s,y,z},.54f,alloy);
                box({93*s,y,z},{1.59f,1.42f,1.58f},oxide);
            }
        }
        for(float y:{1.5f,2.9f})tube({93*s,y,35},{93*s,y,-59},.54f,alloy);
        for(float z:{35.f,-59.f}){
            box({93*s,1.85f,z},{2.7f,3.77f,1.82f},navy);
            box({93*s,3.8f,z},{2.95f,.24f,1.99f},alloy);
            box({93*s,2.04f,z+(z<0?-.924f:.924f)},{1.85f,2.37f,.09f},oxide);
        }
        for(int i=0;i<11;i++){
            box({93*s,1.67f,34-9.f*i},{.75f,3.45f,.97f},navy);
            box({93*s,3.41f,34-9.f*i},{1.62f,.12f,1.02f},hazard);
        }
        for(int i=0;i<4;i++){
            V p{s*(126+14.f*i),0,-88};
            lathe(p,-.03f,11,6,6,skin,16);
            lathe(p,10.75f,11.25f,6.2f,6.2f,oxide,16);
            arch(p,11.21f,6,1.1f,zinc,16);
        }
        for(int j=0;j<4;j++){
            V p{166*s,0,3+17.f*j};
            box(p+V{0,3.43f,0},{44,7,13},corrugated);
            box(p+V{0,5.14f,0},{44.21f,1.6f,13.14f},glass);
            box(p+V{0,7,0},{45,.46f,14.1f},skin);
            box(p+V{7,8,0},{10,2.34f,5},zinc);
        }
        // Secondary towers and high-mast floodlights along the inner road.
        gantry(49*s,28,7,3,6);
        gantry(256*s,-272,9,3.2f,9);
        auto floodlight=[&](float x,float z){
            V p{x*s,0,z};
            lathe(p,0,19,.4f,.19f,alloy,7);
            box(p+V{0,18.5f,0},{4.4f,1.7f,.88f},navy);
            for(int i=-2;i<=2;i++)box(p+V{i*.81f,18.5f,z>0?-.45f:.45f},{.64f,1.37f,.17f},lamp);
        };
        for(float x:{24.f,67.f,175.f})floodlight(x,82);
        for(float z:{-759.f,-608.f,-458.f,-308.f,-158.f})floodlight(197,z);
        // The airside maintenance bays face the strip, outside the blade
        // envelope and the tracking camera along the western shoulder.
        for(float z:{-555.f,-698.f}){
            size_t first=vertices.size();
            hangar({},z< -600?.73f:.93f,1);
            auto turn=[s](V p){return V{-s*p.z,p.y,s*p.x};};
            for(size_t i=first;i<vertices.size();++i){
                auto& v=vertices[i];
                v.point=turn(v.point)+V{241*s,0,z};
                v.normal=turn(v.normal);
            }
        }
        for(int i=0;i<4;i++){
            V p{256*s,0,-602.f-17.f*i};
            lathe(p,-.03f,13,7,7,skin,16);
            lathe(p,12.7f,13.2f,7.2f,7.2f,oxide,16);
            arch(p,13.2f,7,1.3f,zinc,16);
            if(i)tube(p+V{0,2,6},p+V{0,2,11},.53f,alloy);
        }
        // Elevating rack stays clear of the original long stair.
        using namespace boarding;
        gantry(x+4.12f*s,liftZ,8,1.6f,liftLevel/8);
        box({x+2.42f*s,liftLevel/2,liftZ},{.28f,liftLevel,1.24f},dark);
        for(int i=0;i<39;i++)
            box({x+2.26f*s,i+.14f,liftZ},{.08f,.11f,1.f},i%4?edge:hazard);
        for(int j=0;j<7;j++){
            V o{s*(34+5.f*j),0,89.f+(j%2)*8};
            box(o+V{0,1.4f,0},{3.46f,2.86f,10},j%3?corrugated:oxide);
            box(o+V{0,2.78f,0},{3.6f,.22f,10.4f},navy);
        }
    }
    serviceVehicle({-115,0,-67},true,1);
    serviceVehicle({207,0,-245},false,-1);
    serviceVehicle({216,0,-245},false,-1);
    serviceVehicle({68,0,58},true,-1);
    serviceVehicle({-53,0,8},false,1);
    // Mobile service cradles, exposed deck ribs and vent panels.
    for(float s:{-1.f,1.f}){
        for(int i=0;i<3;i++){
            V p{s*(139+7.f*i),0,-70};
            box(p+V{0,1.33f,0},{4.55f,2.72f,8.91f},navy);
            box(p+V{0,2.77f,0},{4.79f,.21f,9.2f},alloy);
            for(int j=0;j<4;j++)box(p+V{0,.54f+.48f*j,4.53f},{3.61f,.16f,.28f},zinc);
        }
        for(float y:{2.f,3.f}){
            tube({101*s,y,-15},{101*s,y,-51},.28f,y<3?alloy:oxide);
            tube({101*s,y,-51},{134*s,y,-51},.28f,y<3?alloy:oxide);
        }
        // Protected junction cabinets at the turn and both endpoints.
        for(V p:{V{101*s,0,-15},V{101*s,0,-51},V{134*s,0,-51}}){
            box(p+V{0,1.79f,0},{1.68f,3.63f,1.85f},navy);
            box(p+V{0,3.61f,0},{1.9f,.16f,2.04f},alloy);
            box(p+V{0,1.78f,1.f},{1.32f,2.57f,.21f},oxide);
            box(p+V{0,2.72f,1.13f},{.91f,.23f,.06f},skin);
        }
        for(int i=0;i<6;i++){
            for(V p:{V{101*s,0,-16.f-i*6},V{(101.f+6*i)*s,0,-51}}){
                box(p+V{0,1.62f,0},{.47f,3.41f,.47f},navy);
                box(p+V{0,3.33f,0},{.71f,.22f,.71f},hazard);
            }
        }
    }
    // Inset steel ring, recessed runway lights.
    for(int i=0;i<40;i++){
        V p=radial(i*tau/40,44,0);
        if(p.z<0 && std::abs(p.x)<32)continue;
        box(p+V{0,.10f,0},{.59f,.3f,.55f},navy);
        box(p+V{0,.325f,0},{.37f,.21f,.41f},i%5?lamp:amber);
    }
    // A broad cargo conveyor and transfer pipes above the access lane.
    for(int j=0;j<5;j++){
        V p{-226.f-j*5,0,-185.f};
        box(p+V{0,1.36f,0},{4,2.79f,12},j%3?oxide:navy);
        box(p+V{0,2.76f,0},{4.3f,.14f,12.2f},zinc);
    }
    for(float x:{-218.f,211.f}){
        box({x,5.5f,-141},{5.2f,11.1f,26},corrugated);
        box({x,11.f,-141},{5.7f,.42f,26.6f},navy);
        for(int i=0;i<3;i++){
            V p{x+1.46f*(i-1),0,-132};
            lathe(p,11,25-i, .55f,.55f,alloy,8);
            lathe(p,24-i,26-i,.65f,.65f,oxide,8);
        }
    }
    utilities();
    terminal();
    bakeLight();
    apronShade();
    shoreline();
    // The shadow geometry writes depth first, so only uncovered parts of
    // the ground need the sunlit material.
    quad({-310,-.02f,218},{310,-.02f,218},{310,-.02f,-848},{-310,-.02f,-848},steel,7);
    atPort=false;
}
