// Included by Game. Keep walking, the call and vehicle motion on independent
// clocks. In particular reaching the end of a voice clip cannot board a ship.
float walkYawDistance=0;
Point3 boardingPoint{};
void walkLesson(int index) {
    f.walkLesson=index;
    f.walkTime=f.walkProgress=0;
    walkYawDistance=0;
}
void enterTransfer(Briefing stage){
    f.transferYaw=f.transferWalk=0;
    f.exitTime=-1;
    f.onLift=false;
    walkLesson(0);
    if(stage==Briefing::Street)f.transferEye={0,1.60f,12.8f};
    if(stage==Briefing::Arrival)f.transferEye={boarding::x,1.92f,boarding::liftZ+10.2f};
}
void walkTransfer(const FlightInput& in,float dt){
    const bool street=f.briefing==Briefing::Street;
    f.walkTime+=dt;
    if(!street && f.exitTime>=0)f.exitTime+=dt;
    if((street && f.walkLesson==4) || f.onLift){
        // A short settle only after the player has crossed the threshold.
        const float k=ease(f.walkTime/(street?.72f:.50f));
        const Point3 center=street?Point3{0,1.92f,0}:Point3{boarding::x,1.60f,boarding::liftZ};
        f.transferEye=mix(boardingPoint,center,k);
        if(street)f.briefTime=12+clamp(f.walkTime);
        if(f.walkTime>=(street?1.f:.55f)){
            origin=head;heading=body;
            f.transferYaw=0;
            briefing(street?Briefing::Shuttle:Briefing::None);
        }
        return;
    }
    const bool allow=blockInput<=0;
    const float yawDelta=allow?-1.25f*axis(in.rx)*dt:0.f;
    f.transferYaw=std::remainder(f.transferYaw+yawDelta,2*pi);
    const float side=allow?axis(in.lx):0, ahead=allow?axis(in.ly):0;
    const float speed=street && f.transferEye.z>3.4f ? 2.35f:1.78f;
    auto delta=turn(Point3{side,0,-ahead}*(speed*dt/std::max(1.f,std::hypot(side,ahead))),
                    f.transferYaw+body-heading);
    auto before=f.transferEye;
    auto p=before+delta;
    if(street){
        const float stop=f.walkLesson<3?5.2f:.06f;
        p.z=std::clamp(p.z,stop,20.f);
        p.x=std::clamp(p.x,-4.3f,4.3f);
        // Allow sliding along the outside of the fuselage, never through
        // the side pods. Guide only the last few cm of a forward step.
        if(p.z<3.4f && before.z>=3.4f && std::abs(p.x)>.44f)p.z=3.4f;
        if(p.z<3.4f)p.x=std::clamp(p.x,-.44f,.44f);
        p.y=1.6f+.32f*launch_path::curve(2.77f,1.88f,p.z);
    }else{
        const float z0=boarding::liftZ+10.2f;
        float d=std::clamp(z0-p.z,f.exitTime>=0?3.30f:0.f,10.2f);
        if(f.briefTime<.36f)d=0;
        const float width=d<3.3f?.43f:d<8.f?1.45f:1.15f;
        p.x=std::clamp(p.x,boarding::x-width,boarding::x+width);
        p.z=z0-d;
        p.y=1.60f+.32f*(1-launch_path::curve(1.22f,2.19f,d));
        if(d>=3.3f && f.exitTime<0)f.exitTime=0;
    }
    f.transferEye=p;
    f.transferWalk+=std::hypot(p.x-before.x,p.z-before.z);
    if(street){
        switch(f.walkLesson){
        case 0:
            f.briefTime=0;
            f.walkProgress=clamp(f.transferWalk/1.7f);
            if(f.walkProgress>=1 && f.walkTime>=narration::duration[narration::STreetMove]+.5f)walkLesson(1);
            break;
        case 1:
            f.briefTime=0;
            walkYawDistance+=std::abs(yawDelta);
            f.walkProgress=clamp(walkYawDistance/.24f);
            if(f.walkProgress>=1 && f.walkTime>=narration::duration[narration::STreetTurn]+.45f)walkLesson(2);
            break;
        case 2:
            f.briefTime=std::min(12.f,f.walkTime);
            if(f.walkTime>=15.25f)walkLesson(3);
            break;
        case 3:
            f.briefTime=12;
            if(p.z<=.40f){boardingPoint=p;walkLesson(4);}
            break;
        }
    }else if(p.z<=boarding::liftZ+.40f){
        f.onLift=true;f.walkTime=0;boardingPoint=p;
    }
}
void transferHud(){
    const bool street=f.briefing==Briefing::Street;
    if(!street && f.briefing!=Briefing::Arrival)return;
    auto p=f.transferEye;
    Point3 dest=street?Point3{0,p.y,0}:Point3{boarding::x,p.y,boarding::liftZ};
    // Outside the cabin aim at its doorway first, especially when approaching
    // from the side. Distances are always measured to the actual trigger.
    f.distance=norm(dest-p);
    if(street && p.z>=3.4f && std::abs(p.x)>.44f)dest.z=3.35f;
    f.objectiveDir=std::remainder(worldYaw+body-yawTo(p,dest),2*pi);
    if(street && f.walkLesson==0)f.fade=1-ease(f.walkTime/.45f);
    if(street && f.walkLesson==4)f.fade=ease((f.walkTime-.75f)/.25f);
    if(f.onLift)f.fade=ease((f.walkTime-.36f)/.19f);
}
