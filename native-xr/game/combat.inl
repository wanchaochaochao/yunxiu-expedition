// Included inside expedition::Game. Manual two-hand control is retained in
// the launch training course, independent of the authored aerial choreography.
Point3 battleOffset{},walkVelocity{},lastAxis{};
float walkTurn=0,liveWindow=0,linkedAge=0;
void resetCombat(Chapter) {
    battleOffset=walkVelocity={};
    walkTurn=liveWindow=linkedAge=0;
    f.edgeValid=f.manualStrike=false;
    f.stride=f.moveX=f.moveZ=f.battleYaw=0;
}
void turnChassis(const FlightInput& in,float dt){
    walkTurn+=(1-std::exp(-12.f*dt))*(-axis(in.rx)*1.45f-walkTurn);
    f.battleYaw=std::remainder(f.battleYaw+dt*walkTurn,2*pi);
}
void liveBlade(const FlightInput& in,float dt) {
    liveWindow=std::max(0.f,liveWindow-dt);
    bool previous=f.tracking;
    auto l=xyz(in.grips[0].position),r=xyz(in.grips[1].position);
    auto span=l-r;
    float d=norm(span);
    f.tracking=in.coupled && f.poseMask==7 && !f.attack && d>=.075f && d<1.9f;
    // Calibrate in the chassis basis even if the wearer is looking sideways.
    if(f.tracking && !previous){
        f.poses[3]=f.poses[5]=0;f.poses[4]=std::sin(heading*.5f);f.poses[6]=std::cos(heading*.5f);
    }
    if(!f.tracking || dt<=0 || dt>=.09f || blockInput>0){
        linkedAge=handTime=liveWindow=0;
        f.edgeValid=f.manualStrike=false;
        return;
    }
    auto midpoint=(l+r)*.5f-head;
    auto line=span*(1/d);
    linkedAge+=dt;
    if(handTime>0 && linkedAge>.18f) {
        Point3 delta=midpoint-handStart;
        float along=delta.x*line.x+delta.y*line.y+delta.z*line.z;
        float arc=norm(line-lastAxis), travel=norm(delta-line*along);
        if(arc>1.45f || travel>.42f){
            linkedAge=liveWindow=0;
            f.edgeValid=false;
        }else if((arc>.09f && arc>1.9f*handTime) || (travel>.046f && travel>.61f*handTime)){
            // Keep the hand solver active instead of replacing the motion
            // with a prerecorded strike. The blade catches up after filtering.
            if(liveWindow<=0)++f.attackId;
            liveWindow=.18f;
        }
    }
    if(handTime<=0 || handTime>=.093f || linkedAge<=.18f){
        handStart=midpoint;lastAxis=line;handTime=0;
    }
    handTime+=dt;
    f.manualStrike=liveWindow>0;
    f.edgeValid=false;
}

void battleStage(Point3& target){
    const float t=f.duelTime;
    f.mech=duel::hero(t);
    f.mechYaw=pi;
    f.distance=norm(f.demon-f.mech);
    f.objectiveDir=-yawTo(f.mech,f.demon);
    f.progress=t/duel::duration;
    if(f.cockpit){
        f.systems=f.sensorBlend=1;
        f.eye=f.station=boarding::sensor(f.mech,0);
        target=f.eye+Point3{0,0,-100};
    }else{
        // Keep the director's right-hand dolly (negative X in the original
        // shot). Smooth the track in seconds, independent of headset Hz.
        // The head owns pitch, roll and FOV; avoid the 16 movie camera cuts.
        Point3 focus{};
        for(int i=-5;i<=5;++i){
            const float at=std::min(duel::duration,t+.29f*i);
            auto p=duel::hero(at);
            p=mix(p,duel::boss(at),.43f*(1-duel::smooth(at,27,30)));
            focus=focus+p*((6-std::abs(i))/36.f);
        }
        focus.y=anchor.y+44;
        const float pursue=duel::smooth(t,8,14),finish=duel::smooth(t,28.4f,35);
        float wide=duel::window(t,22.1f,25,27.9f);
        float angle=.84f+.40f*pursue+1.43f*finish;
        float radius=233-102*pursue+45*wide;
        auto eye=focus+Point3{radius*std::sin(angle),38-32*pursue+28*wide-20*finish,radius*std::cos(angle)};
        const float dolly=duel::smooth(t,duel::contact,10.85f);
        auto chase=f.mech+launch_path::chaseOffset;
        f.eye=mix(chase,eye,dolly);
        const float yaw=launch_path::chaseYaw+(angle-launch_path::chaseYaw)*dolly;
        target=f.eye+turn({0,0,-100},yaw);
    }
    if(f.chapter==Chapter::Victory){
        // Track the same salute into the southern berth. Move the camera
        // and the root by the same amount, keeping the machine in frame.
        const float u=boarding::travel(f.time,dockTime-.65f,1.8f);
        const Point3 shift=(parking-anchor)*u;
        f.mech=anchor+shift;
        f.eye=f.eye+shift;
        target=target+shift;
        f.fade=ease((f.time-dockTime+.55f)/.55f);
    }
    if(viewTransition>0)f.fade=std::max(f.fade,ease(1-std::abs(viewTransition-.2f)/.2f));
}
