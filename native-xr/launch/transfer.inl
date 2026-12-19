// Transfer geometry is in metres. The craft faces -Z. Two doors allow
// uninterrupted boarding from aft and a straight walk out through the nose.
void door(float s,bool front){
    float z=front?-1.39f:2.18f;
    V p{.41f*s,0,z};
    if(front){
        box(p+V{0,.47f,0},{.818f,.30f,.085f},navy);
        box(p+V{0,.62f,0},{.816f,.033f,.091f},alloy);
        box(p+V{0,.553f,.048f},{.65f,.022f,.012f},cyan);
        return;
    }
    box(p+V{0,1.59f,0},{.816f,2.51f,.068f},black);
    box(p+V{0,.87f,.038f},{.77f,1.02f,.04f},skin);
    box(p+V{0,2.06f,.043f},{.766f,1.22f,.042f},0x15324a);
    box(p+V{0,1.38f,.065f},{.762f,.092f,.02f},oxide);
    box(p+V{0,2.56f,.07f},{.65f,.037f,.02f},cyan);
    for(int j=0;j<3;j++)
        rail(p+V{(.33f-.16f*j)*s,.57f,.076f},p+V{(.21f-.16f*j)*s,.84f,.076f},.065f,navy);
    // Tail number 07 cut into the aft glazing.
    auto stroke=[&](float a,float b,float c,float d){
        rail(p+V{a,b,.078f},p+V{c,d,.078f},.069f,lamp);
    };
    stroke(-.21f,2.36f,.21f,2.36f);
    if(s<0){
        for(float side:{-.18f,.18f})stroke(side,2.36f,side,1.72f);
        stroke(-.21f,1.72f,.21f,1.72f);
    }else stroke(.185f,2.36f,-.134f,1.69f);
    box(p+V{0,1.54f,-.04f},{.74f,1.85f,.026f},navy);
    box(p+V{0,2.41f,-.057f},{.55f,.026f,.008f},cyan);
}
void dropship(){
    // Longitudinal keel, anti-slip boarding plates and luminous thresholds.
    box({0,.221f,.39f},{2.52f,.16f,3.73f},black);
    box({0,.31f,2.19f},{1.72f,.02f,.127f},brass);
    for(int j=0;j<22;j++)
        box({0,.304f,-1.37f+.161f*j},{2.33f,.032f,.158f},j==0||j==21?brass:navy);
    box({0,2.95f,.54f},{2.55f,.192f,3.08f},navy);
    box({0,3.051f,.62f},{2.36f,.101f,2.81f},skin);
    box({0,2.849f,.27f},{.80f,.045f,2.02f},black);
    for(int i=0;i<7;i++)box({0,2.821f,.10f+i*.147f},{.54f,.016f,.033f},i==3?cyan:zinc);
    for(float s:{-1.f,1.f}){
        auto p=[s](float x,float y,float z){return V{x*s,y,z};};
        // Faceted pressure shell with a wide, slanted observation window.
        struct Ring {float z,w,h;};
        Ring sections[]={{-1.81f,1.05f,.56f},{-1.31f,1.39f,.86f},{.95f,1.48f,.98f},{2.01f,1.18f,.84f}};
        auto point=[&](Ring a,int k){
            V v[]={p(.94f,.12f,a.z),p(a.w,.43f,a.z),p(a.w,a.h,a.z),p(a.w-.17f,a.h+.09f,a.z)};
            return v[k];
        };
        for(int i=0;i<3;i++)for(int j=0;j<3;j++)
            quad(point(sections[i],j),point(sections[i+1],j),point(sections[i+1],j+1),
                 point(sections[i],j+1),j==1?white:navy);
        box(p(1.07f,.58f,.37f),{.33f,.50f,3.12f},navy);
        box(p(1.09f,1.61f,1.96f),{.52f,2.57f,.134f},skin);
        box(p(1.09f,1.73f,2.04f),{.40f,1.89f,.062f},navy);
        box(p(1.09f,2.45f,2.086f),{.25f,.22f,.044f},blink);
        for(int i=0;i<9;i++)box(p(1.09f,1.17f+.089f*i,2.08f),{.305f,.038f,.04f},black);
        box(p(.84f,1.56f,2.084f),{.031f,2.21f,.036f},amber);
        box(p(.72f,.326f,.32f),{.028f,.01f,3.48f},cyan);
        box(p(.91f,2.839f,.43f),{.057f,.046f,2.67f},lamp);
        rail(p(1.16f,.52f,-1.52f),p(1.28f,2.95f,-.88f),.13f,skin);
        rail(p(1.08f,.52f,-1.54f),p(1.20f,2.92f,-.90f),.049f,navy);
        tube(p(1.04f,.81f,-1.32f),p(1.16f,2.49f,-.88f),.019f,brass);
        rail(p(1.37f,.7f,.78f),p(1.22f,2.95f,.94f),.135f,black);
        rail(p(1.22f,2.91f,-.85f),p(1.22f,2.91f,1.95f),.16f,white);
        rail(p(1.10f,.74f,-1.36f),p(1.24f,.97f,1.88f),.14f,steel);
        // Side bench, passenger restraints and recessed system readout.
        box(p(.96f,.58f,.99f),{.42f,.53f,1.41f},black);
        box(p(.96f,.84f,.99f),{.50f,.11f,1.44f},0x395064);
        box(p(1.19f,1.26f,1.05f),{.135f,.87f,1.34f},navy);
        for(float z:{.7f,1.39f}){
            box(p(1.13f,1.79f,z),{.16f,.26f,.43f},black);
            rail(p(1.074f,1.62f,z+.21f),p(1.074f,.89f,z-.23f),.049f,black);
            box(p(1.07f,.95f,z-.17f),{.086f,.099f,.078f},red);
        }
        box(p(.93f,.795f,-1.082f),{.565f,.39f,.22f},black);
        box(p(.93f,.99f,-1.091f),{.521f,.028f,.22f},alloy);
        V a=p(.683f,.78f,-.881f),b=p(1.147f,.78f,-.881f);
        for(V pt:{a,b})rail(pt,pt+V{0,.31f,-.084f},.021f,zinc);
        for(float y:{0.f,1.f})rail(a+V{0,.31f*y,-.084f*y},b+V{0,.31f*y,-.084f*y},.023f,zinc);
        for(V pt:{a,b})rail(pt,pt+V{0,-.042f,-.102f},.039f,steel);
        quad(a,b,b+V{0,.31f,-.084f},a+V{0,.31f,-.084f},black,19);
        for(int j=0;j<5;j++)
            box(p(.77f+.081f*j,.706f,-.964f),{.047f,.026f,.028f},j==1?amber:cyan);
        for(float z:{-1.30f,1.48f}){
            rail(p(1.04f,.53f,z),p(1.41f,.083f,z),.108f,alloy);
            box(p(1.39f,.069f,z),{.25f,.136f,.72f},black);
        }
        rail(p(.88f,2.76f,2.19f),p(1.36f,2.57f,2.19f),.093f,zinc);
        box(p(1.08f,.423f,-1.50f),{.33f,.32f,.50f},navy);
        box(p(1.08f,.47f,-1.765f),{.29f,.119f,.049f},lamp);
        // Swept twin fins and four ducted fans. The fan animation is filtered
        // in the material to avoid a stroboscopic effect at headset frame rates.
        quad(p(1.14f,2.42f,.64f),p(2.13f,3.72f,2.20f),p(2.23f,3.65f,2.53f),p(1.31f,1.52f,1.91f),navy);
        rail(p(2.14f,3.69f,2.20f),p(2.23f,3.65f,2.53f),.086f,blink);
        for(float z:{-1.28f,1.41f}){
            V o=p(2.74f,0,z);
            rail(p(1.15f,.65f,z*.51f),o+V{0,1.17f,0},.36f,steel);
            rail(p(1.21f,.79f,z*.59f),o+V{0,1.24f,0},.14f,white);
            lathe(o,.78f,.96f,1.05f,1.24f,navy,28);
            lathe(o,.96f,1.03f,1.24f,1.24f,cyan,28);
            lathe(o,1.03f,1.35f,1.24f,1.23f,skin,28);
            lathe(o,1.35f,1.47f,1.23f,1.10f,alloy,28);
            band(o,1.47f,1.47f,1.10f,.96f,black,28);
            band(o,1.47f,.78f,.96f,.91f,navy,28);
            band(o,.78f,.78f,.91f,1.05f,cyan,28);
            band(o,1.12f,1.12f,.97f,.09f,steel,28,17);
            lathe(o,.70f,1.39f,.17f,.22f,steel,16);
            arch(o,1.39f,.22f,.14f,alloy,16);
            for(int i=0;i<3;i++){
                float a=tau*i/3;
                rail(o+radial(a,.16f,1.39f),o+radial(a,1,1.41f),.052f,zinc);
            }
            box(o+V{0,1.19f,1.215f},{.49f,.158f,.078f},black);
            box(o+V{0,1.19f,1.261f},{.38f,.083f,.032f},s<0?blink:cyan);
        }
    }
}

// A coastal transit avenue. Windows and finely spaced mullions are filtered
// in the fragment shader. The foreground uses full geometry for parallax.
void avenue(){
    quad({-330,0,330},{330,0,330},{330,0,-330},{-330,0,-330},steel,15);
    auto tower=[&](V o,float w,float h,float d,int i){
        auto b=[&](float x,float y,float z,float dx,float dy,float dz,uint32_t c){
            box(o+V{x,y,z},{dx,dy,dz},c);
        };
        auto face=[&](V x,V z){
            V a=o+x,b=o+z;
            V y{0,h,0};
            quad(a,b,b+y,a+y,i%3?0x25617b:0x375270,16);
        };
        for(float s:{-1.f,1.f}){
            face({s*w,0,s*d},{-s*w,0,s*d});
            face({s*w,0,-s*d},{s*w,0,s*d});
            b(s*(w-.42f),h*.5f,0,1.12f,h+1,2*d+.30f,i%3?navy:zinc);
            b(s*w,h*.5f,d-.76f,.51f,h,.72f,i%4?alloy:brass);
            b(s*w,h*.5f,d-.36f,.29f,h,.11f,i%2?cyan:lamp);
        }
        for(int j=1;j<h/17;j++)b(0,j*17,0,2*w+1,.75f,2*d+.47f,navy);
        b(0,h,0,2*w+1.3f,1.3f,2*d+.63f,steel);
        b(0,h-.95f,0,2*w+.62f,.33f,2*d+.26f,i%3?cyan:amber);
        b(0,h+2,0,1.42f*w,4,1.26f*d,navy);
        if(i%3==1){
            b(0,h+11,0,.69f,19,.69f,alloy);
            b(0,h+20,0,.82f,.88f,.82f,blink);
        }
    };
    for(int i=0;i<42;i++){
        float a=tau*i/42;
        tower(radial(a,182+29*std::sin(i*33.f),0),12.8f,52+94*std::abs(std::sin(17.f*i)),13.2f,i);
    }
    for(float s:{-1.f,1.f}){
        for(int i=0;i<10;i++){
            float z=81-i*21.f;
            float h=36+60*std::abs(std::sin(2.6f*i+s));
            tower({s*(22+(i%3)*3.7f),0,z},9,h,9,i+int(s));
            tower({s*58,0,z+6},12,84+42*std::sin(5*i+s),10,i);
            box({s*15,3.1f,z},{9,6.2f,20.9f},navy);
            box({s*10.53f,2.21f,z},{.31f,4.26f,20.43f},glass);
            box({s*13.55f,6.21f,z},{10.7f,.58f,21},zinc);
            box({s*8.19f,6.11f,z},{.12f,.16f,19.3f},i%3?cyan:amber);
            box({s*10,4.71f,z},{1.17f,.5f,20.71f},black);
            for(int j=0;j<5;j++){
                float v=z-8.4f+j*4.2f;
                box({s*10.23f,2.31f,v},{.53f,4.62f,.31f},alloy);
                box({s*9.41f,4.74f,v},{.05f,.19f,3.14f},i%2?lamp:cyan);
            }
            if(i%2==0){
                box({s*11.37f,14.8f,z+5},{1.4f,15.4f,3.3f},navy);
                V p{s*11.37f,14.8f,z+6.71f},x{.65f,0,0},y{0,7.61f,0};
                quad(p-x-y,p+x-y,p+x+y,p-x+y,s<0?cyan:amber,21);
            }
        }
        box({s*8.11f,.044f,0},{4.38f,.14f,218},navy);
        box({s*5.94f,.11f,0},{.11f,.092f,218},zinc);
        for(int i=0;i<26;i++){
            float z=40-4.78f*i;
            V p{s*6.19f,.11f,z};
            if(i%3==0 && std::abs(z)>6){
                lathe(p,0,5.64f,.134f,.061f,black,8);
                rail(p+V{0,5.54f,0},p+V{-s*1.54f,6.42f,0},.16f,zinc);
                box(p+V{-s*2.29f,6.42f,0},{1.61f,.12f,.31f},navy);
                box(p+V{-s*2.24f,6.34f,0},{1.44f,.053f,.21f},lamp);
                box(p+V{0,1.24f,0},{.31f,2.48f,.31f},navy);
                box(p+V{-s*.162f,1.54f,0},{.015f,1.65f,.096f},cyan);
                box(p+V{s*.86f,4.18f,0},{1.32f,1.95f,.18f},black);
                V a=p+V{s*.86f,4.18f,.097f},x{.58f,0,0},y{0,.92f,0};
                quad(a-x-y,a+x-y,a+x+y,a-x+y,s>0?amber:cyan,21);
            }else{
                lathe(p,0,.76f,.091f,.082f,steel,8);
                lathe(p,.76f,.87f,.086f,.086f,i%2?cyan:lamp,8);
                lathe(p,.87f,.92f,.086f,.001f,black,8);
            }
        }
        for(int i=0;i<3;i++){
            float z=14.f+17.f*i;
            box({s*7.2f,.89f,z},{.86f,1.59f,2.1f},white);
            box({s*7.2f,2.06f,z},{.69f,1.18f,1.88f},glass);
            box({s*7.2f,2.64f,z},{.92f,.06f,2.19f},cyan);
        }
        V p{s*5.28f,0,5.9f};
        box(p+V{0,1.13f,0},{1.02f,2.26f,.28f},black);
        box(p+V{0,2.26f,0},{1.04f,.10f,.31f},amber);
        box(p+V{0,1.49f,.154f},{.92f,1.24f,.032f},jade);
        for(int i=0;i<5;i++)
            box(p+V{0,.37f+.064f*i,.153f},{.65f,.031f,.024f},i==3?amber:zinc);
        // Matching 07 on each call post.
        auto stroke=[&](float x,float y,float u,float v){rail(p+V{x,y,.19f},p+V{u,v,.19f},.046f,cyan);};
        stroke(-.36f,1.82f,-.068f,1.82f);stroke(-.36f,1.23f,-.068f,1.23f);
        for(float x:{-.34f,-.09f})stroke(x,1.23f,x,1.82f);
        stroke(.052f,1.82f,.36f,1.82f);stroke(.34f,1.82f,.10f,1.21f);
    }
    // Skybridge and high-level maglev guideway span the canyon behind
    // the descending craft, beyond the outbound climb corridor.
    box({0,22,-102},{45,5.25f,5.62f},glass);
    for(float h:{19.23f,24.7f})box({0,h,-102},{46,.52f,6.15f},skin);
    for(int j=-5;j<=5;j++)rail({3.5f*j-1.75f,19.23f,-99},{3.5f*j+1.75f,24.7f,-99},.29f,alloy);
    for(int j=-4;j<=4;j++){
        box({21.f*j+10.5f,6,-54},{1.46f,12,4.5f},steel);
        for(float s:{-1.f,1.f})
            rail({21.f*j+10.5f,7,-52},{21.f*j+10.5f+4*s,12,-52},.66f,alloy);
    }
    box({0,12,-54},{220,.92f,5.26f},navy);
    box({0,12.51f,-54},{220,.13f,5.53f},cyan);
    box({0,11.34f,-54},{220,.46f,4.17f},zinc);
}
void express(){
    for(int i=0;i<6;i++){
        V p{-14.2f*i,14.04f,-54};
        box(p,{14,2.67f,3.87f},skin);
        box(p+V{0,.21f,0},{14.02f,1.43f,3.91f},black);
        box(p+V{0,-.81f,0},{14,.22f,3.92f},enamel);
        for(int j=0;j<6;j++)box(p+V{j*2.26f-5.68f,.21f,1.962f},{1.84f,.84f,.024f},lamp);
        box(p+V{0,1.36f,0},{12,.14f,2.71f},zinc);
    }
}
