// Reuse the annular carrier and its counter-rotating iris at both ends.
// Local XY is the orbital plane. The clear radius is 245 metres.
void stargate(bool rotor){
    constexpr uint32_t armor=0x435976,deep=0x17243d,rim=0x95b9c7,gilt=0xd8a668;
    auto p=[](float a,float r,float z){return V{std::cos(a)*r,std::sin(a)*r,z};};
    // Sweep a strip between points on a radial cross-section.
    auto skin=[&](float r,float z,float R,float Z,uint32_t rgb,int n,int kind=0){
        for(int i=0;i<n;++i){
            float a=tau*i/n,b=tau*(i+1)/n;
            quad(p(a,r,z),p(a,R,Z),p(b,R,Z),p(b,r,z),rgb,kind);
        }
    };
    auto segment=[&](float a,float half,float inner,float outer,float z,float back,uint32_t c){
        V a0=p(a-half,inner,z),a1=p(a-half,outer,z),b0=p(a+half,inner,z),b1=p(a+half,outer,z);
        V d{0,0,back-z};
        quad(a0,a1,b1,b0,c);quad(a0+d,b0+d,b1+d,a1+d,c);
        quad(a0,b0,b0+d,a0+d,steel);quad(a1,a1+d,b1+d,b1,armor);
        quad(a0,a0+d,a1+d,a1,gilt);quad(b0,b1,b1+d,b0,gilt);
    };
    if(rotor){
        skin(245,-12,245,11,cyan,144,1);
        skin(245,11,250,17,rim,144);
        skin(250,17,264,17,deep,144);
        skin(264,17,268,10,gilt,144);
        skin(268,10,268,-12,steel,144);
        skin(268,-12,245,-12,armor,144);
        skin(252,17.2f,254,17.2f,cyan,144,1);
        for(int i=0;i<96;++i){
            float a=tau*i/96;
            segment(a,.0295f,256,265,20,15,i%4==0?amber:rim);
            if(i%4==0)segment(a,.016f,243,252,18,10,white);
        }
        return;
    }
    skin(275,-24,275,21,armor,144);
    skin(275,21,282,28,gilt,144);
    skin(282,28,314,28,deep,144);
    skin(314,28,324,15,rim,144);
    skin(324,15,324,-18,deep,144);
    skin(324,-18,315,-27,steel,144);
    skin(315,-27,275,-24,armor,144);
    for(float z:{-16.f,-3.f,12.f})skin(274.8f,z,274.8f,z+2,cyan,144,1);
    skin(282,28.3f,286,28.3f,cyan,144,1);
    skin(310,28.3f,312,28.3f,amber,144,1);
    skin(348,-5,352,-5,gilt,144);
    skin(348,-5,348,-12,steel,144);
    for(int i=0;i<72;++i){
        float a=tau*i/72;
        segment(a,.040f,289,307,32,26,i%3?armor:rim);
        segment(a,.028f,295,299,33,31,i%3?cyan:amber);
        segment(a,.027f,324,332,7,-13,steel);
    }
    for(int i=0;i<12;++i){
        float a=tau*i/12;
        V r=p(a,1,0),v=p(a+tau*.25f,1,0);
        auto pod=[&](float radius,float z,float w,float h,float depth,uint32_t rgb){
            block(p(a,radius,z),r*(w*.5f),v*(h*.5f),{0,0,depth*.5f},rgb);
        };
        pod(329,1,94,31,63,deep);
        pod(317,23,77,25,35,steel);
        pod(319,40,53,16,5,gilt);
        pod(319,43,43,7,4,cyan);
        pod(369,0,12,19,70,gilt);
        pod(376,0,4,14,55,cyan);
        for(float s:{-1.f,1.f}){
            rail(p(a,368,10)+v*(s*13),p(a+.16f*s,327,-7),6,rim);
            rail(p(a,360,4)+v*(s*13),p(a+.16f*s,327,-10),3,cyan);
            V head=p(a,276,44);
            rail(head,head+v*(s*16)+r*17,4,amber);
        }
    }
}
