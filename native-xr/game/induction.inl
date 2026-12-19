// Inside expedition::Game. The entire induction shares Tower's checkpoint.
// Nothing here advances the launch clock or causes damage in the arena.
float climbCue=0,menuSince=0;
int spokenStop=-1;
Point3 lessonAxis{};
float practiced=0,returnFade=0;
static constexpr float linkTime=boarding::ready+8.7f;

void briefing(Briefing next) {
    const auto old=f.briefing;
    f.briefing=next;
    if(next==Briefing::Street || next==Briefing::Arrival)enterTransfer(next);
    f.briefTime=f.lessonTime=practiced=f.lessonProgress=0;
    f.lesson=0;
    returnFade=0;lessonAxis={};
    if(next==Briefing::Demo){
        f.fieldLaunch=true;
        f.flightView=FlightView::Chase;
    }
    if(next==Briefing::None)f.flightView=FlightView::Cinematic;
    viewTransition=0;
    f.returning=false;
    blockInput=.32f;
    if(next==Briefing::Demo || next==Briefing::Practice || old==Briefing::Practice){
        f.time=boarding::ready;
        f.swivel=swivelRate=f.ignition=0;
        f.tracking=homeChair=false;
        resetCombat(Chapter::Tower);
        origin=head;heading=body;
        handTime=0;
        if(next==Briefing::None){
            f.returning=true;
            f.trainingPending=false;
        }
    }
}
void walkAisle(const FlightInput& in,float dt){
    // Halt the ignition and seat timeline until the player reaches the chair.
    f.time=boarding::duration;
    f.seatTime+=dt;
    if(blockInput>0)return;
    if(in.next || in.click || in.pinch)f.autoSeat=true;
    const float drive=f.autoSeat?1.f:axis(in.ly);
    const float remaining=boarding::aisleLength-f.aisleDistance;
    const float speed=(1.04f+.33f*(1-ease((f.aisleDistance-2.40f)/1.1f)))*drive;
    // Ease off on the bend and approach the seat without a sudden stop.
    const float limit=std::sqrt(4.f*remaining);
    aisleSpeed+=(std::min(speed,limit)-aisleSpeed)*(1-std::exp(-12.f*dt));
    if(drive==0 && std::abs(aisleSpeed)<.003f)aisleSpeed=0;
    f.aisleDistance=std::clamp(f.aisleDistance+aisleSpeed*dt,0.f,boarding::aisleLength);
    if(f.aisleDistance==0)aisleSpeed=0;
    if(f.aisleDistance>=boarding::aisleLength){
        f.walkToSeat=f.autoSeat=false;
        aisleSpeed=0;blockInput=.35f;
    }
}
void startMission(){
    enter(Chapter::Tower);
    f.trainingPending=true;
    briefing(Briefing::Street);
}
// Lesson IDs are stable because the voice bank also indexes them.
void beginWalk(){
    f.fieldLaunch=false;
    briefing(Briefing::Practice);
    f.lesson=2;
}
static constexpr float announceTime=.55f+narration::duration[narration::SShow];
void trainingStage(Point3& target){
    const bool demo=f.briefing==Briefing::Demo, walk=!demo && f.lesson==2;
    f.hatch=0;f.showMech=true;f.systems=1;
    f.mech=walk?battleOffset:demo?runway::position(f.briefTime):runway::finish;
    f.mechYaw=demo?runway::yaw:pi+f.battleYaw;
    f.station=boarding::sensor(f.mech,f.battleYaw);
    f.cockpit=f.flightView==FlightView::Pilot ||
              (walk && f.flightView==FlightView::Cinematic);
    if(f.cockpit){
        f.sensorBlend=1;
        f.eye=f.station;
        target=f.eye+turn({0,0,-100},f.battleYaw);
    }else if(demo){
        f.eye=runway::dolly(f.briefTime);
        target=f.eye+Point3{125,0,104};
    }else{
        f.eye=f.mech+(walk?Point3{78,67,9}:Point3{108,42,36});
        target=f.mech+(walk?Point3{0,43,-22}:Point3{0,40,-24});
    }
    f.fade=1-ease(f.briefTime/.28f);
    if(walk && f.fieldLaunch)f.fade=std::max(f.fade,ease(1+(f.lessonTime-announceTime)/.32f));
    if(demo)f.fade=std::max(f.fade,ease(1+(f.briefTime-19.f)/.24f));
    if(returnFade>0)f.fade=std::max(f.fade,ease(returnFade/.34f));
}
void walkToField(const FlightInput& in,float dt){
    if(f.fieldLaunch){
        if(f.lessonTime>=announceTime)briefing(Briefing::Demo);
        return;
    }
    // The tower approach is a straight clearance lane, with no combat
    // collision volumes. Keep the blade stowed until both feet clear it.
    const float drive=blockInput>0?0:axis(in.ly);
    const float old=battleOffset.z;
    if(drive>0 && f.flightView==FlightView::Cinematic && viewTransition<=0)
        viewTransition=.4f;
    const float k=1-std::exp(-12.f*dt);
    walkVelocity.z+=k*(-12.f*drive-walkVelocity.z);
    if(!drive && std::abs(walkVelocity.z)<.005f)walkVelocity.z=0;
    battleOffset.z=std::clamp(old+walkVelocity.z*dt,boarding::fieldZ,0.f);
    if(battleOffset.z==0 || battleOffset.z==boarding::fieldZ)walkVelocity.z=0;
    f.stride+=std::abs(battleOffset.z-old);
    f.moveZ=-walkVelocity.z/12.f;
    f.lessonProgress=battleOffset.z/boarding::fieldZ;
    if(battleOffset.z==boarding::fieldZ){
        f.fieldLaunch=true;
        f.lessonTime=0;
    }
}
void practice(const FlightInput& in,float dt){
    if(returnFade>0){
        returnFade+=dt;
        if(returnFade>=.34f)briefing(f.lesson==2?Briefing::Demo:Briefing::None);
        return;
    }
    f.lessonTime+=dt;
    if(blockInput<=0 && (in.pinch||in.click)){returnFade=.001f;return;}
    if(f.lesson==2){walkToField(in,dt);return;}
    // Route both tracked hands through the live combat solver. The final
    // turning lesson pivots in place to keep the launch point fixed.
    liveBlade(in,dt);
    if(f.lesson==3){
        const float yaw=f.battleYaw;
        turnChassis(in,dt);
        practiced+=std::abs(std::remainder(f.battleYaw-yaw,2*pi));
    }
    if(f.lesson==0){
        practiced=f.tracking?practiced+dt:0;
    }else if(f.lesson==1){
        if(f.tracking){
            const auto delta=xyz(in.grips[0].position)-xyz(in.grips[1].position);
            const auto line=delta*(1.f/std::max(.075f,norm(delta)));
            if(norm(lessonAxis)<.5f)lessonAxis=line;
            practiced=std::max(practiced,norm(line-lessonAxis));
        }else lessonAxis={};
    }
    constexpr float goal[]={.7f,.28f,3.4f,.32f};
    f.lessonProgress=clamp(practiced/goal[f.lesson]);
    if(f.lessonProgress>=1 && f.lessonTime>=narration::duration[narration::SGrips+f.lesson]+.62f){
        if(f.lesson<3){
            f.lesson=f.lesson==0?1:3;
            practiced=f.lessonProgress=f.lessonTime=0;
            lessonAxis={};
        }else returnFade=.001f;
    }
}
void induction(const FlightInput& in,float dt){
    f.time=launch_path::training(f.briefing)?boarding::ready:0.f;
    f.briefTime+=dt;
    const float t=f.briefTime;
    const bool skip=blockInput<=0 && (in.pinch||in.click||(f.briefing==Briefing::Shuttle && in.next));
    switch(f.briefing){
    case Briefing::Street:case Briefing::Arrival:walkTransfer(in,dt);break;
    case Briefing::Shuttle:if(skip || t>=32)briefing(Briefing::Arrival);break;
    case Briefing::Demo:
        if(skip || t>=19.f+dt)briefing(Briefing::Practice);
        else f.briefTime=std::min(t,19.f);
        break;
    case Briefing::Practice:practice(in,dt);break;
    case Briefing::None:break;
    }
}
