// Each clip has exactly one chapter/briefing-local clock. The same cue and
// elapsed sample offset drive the HUD and the audio callback, even on resume.
// The salute flows into Victory. Save the chapter id so jumping straight
// to Victory never starts the commander's line halfway through a sentence.
int wonRun=-1;
void guide(){
    using namespace narration;
    f.voice=Silent;f.voiceTime=0;
    if(f.loading || f.titleScene)return;
    auto say=[&](Line id,float t){
        if(t>=0 && t<narration::duration[id]+.12f){f.voice=id;f.voiceTime=t;}
    };
    if(f.menu!=Menu::None){
        if(f.menu==Menu::End)say(CReturn,f.clock-menuSince-.2f);
        if(f.menu==Menu::Failed)say(SRetry,f.clock-menuSince-.2f);
        return;
    }
    const float b=f.briefTime,t=f.time;
    constexpr float saluteLead=1.6f;
    switch(f.briefing){
    case Briefing::Street:
        if(f.walkLesson==0)say(STreetMove,f.walkTime-.30f);
        if(f.walkLesson==1)say(STreetTurn,f.walkTime-.23f);
        if(f.walkLesson==2){
            say(CCall,f.walkTime-3.75f);
            say(CPickup,f.walkTime-8.58f);
            say(CBoard,f.walkTime-12.27f);
        }
        if(f.walkLesson==3)say(SWalkIn,f.walkTime-.18f);
        return;
    case Briefing::Shuttle:
        say(CSignal,b-.3f);say(CCloud,b-6.5f);say(CFire,b-11.4f);
        say(CGiant,b-16.4f);say(CTask,b-21.f);return;
    case Briefing::Arrival:say(CLand,b-.38f);if(!f.onLift && f.exitTime<0)say(SWalkOut,b-4.3f);return;
    case Briefing::Demo:
        say(SBlade,b-.3f);say(SSpin,b-6.05f);say(SLand,b-13.65f);return;
    case Briefing::Practice:
        say(f.lesson==2?(f.fieldLaunch?SShow:SApron):Line(SGrips+f.lesson),f.lessonTime-.27f);
        return;
    case Briefing::None:break;
    }
    switch(f.chapter){
    case Chapter::Tower:
        if(f.walkToSeat){say(SChair,f.seatTime-.2f);return;}
        say(SLift,t-.84f);say(SStairs,t-8.66f);say(SHatch,t-15.45f);
        say(SAwake,t-boarding::duration-.45f);
        say(SNeural,t-boarding::sealed-.15f);
        if(f.trainingPending){say(SDeck,t-boarding::ready-.08f);say(SLaunchView,t-boarding::ready-4.1f);}
        else {
            say(CReady,t-boarding::clearance);
            say(CThree,t-boarding::countdown);
            say(CTwo,t-boarding::countdown-1);
            say(COne,t-boarding::countdown-2);
        }
        break;
    case Chapter::Launch:
        say(CIgnite,t);say(SLaunch,t-1.45f);
        say(SCloud,t-18.85f);say(CArc,t-27.4f);
        break;
    case Chapter::Orbit:say(SOrbit,t-1.35f);break;
    case Chapter::Rift:{
        const float s=f.gate.lockTime;
        if(s<0){
            say(CGateRoute,t-.30f);
            say(CGateStick,t-3.98f);
            say(SGateTrim,t-9.05f);
        }else{
            say(CJumpReady,s-.2f);
            say(CThree,s-GateFlight::countdown);
            say(CTwo,s-GateFlight::countdown-1);
            say(COne,s-GateFlight::countdown-2);
            say(SRift,s-GateFlight::jump);
            say(STransit,s-14);
            say(SExitGate,s-21);
        }
        break;
    }
    // Give the original battle soundtrack the stage as Jinque opens fire.
    // The controls lesson remains in the launch field.
    case Chapter::Arrival:say(SPlanet,t-2.4f);break;
    case Chapter::Descent:break; // Intercept above the cloud tops, no ground landing.
    case Chapter::Impact:break;
    case Chapter::Battle:
        if(f.duelTime>=duel::duration-saluteLead){
            wonRun=f.runId+1;
            say(CWon,f.duelTime-(duel::duration-saluteLead));
        }
        break;
    case Chapter::Victory:if(wonRun==f.runId)say(CWon,t+saluteLead);break;
    case Chapter::Egress:say(SExit,t-.5f);break;
    case Chapter::Glide:say(SGlide,t-.4f);break;
    case Chapter::Flight:say(SFly,t-.3f);break;
    case Chapter::Climb:
        if(spokenStop<f.objective){spokenStop=f.objective;climbCue=t+.3f;}
        say(Line(SGate+spokenStop),t-climbCue);
        break;
    case Chapter::Shrine:if(!f.confirmed)say(SPray,t-.22f);break;
    case Chapter::Roam:say(SRoam,t-.32f);break;
    case Chapter::Explore:{
        if(!f.autopilot || tourSpeed<.99f)break;
        // Key speech to the same clock as the landmarks, including after
        // resuming a save. Manual scrubbing never plays speech backwards.
        say(SExplore,move-.4f);
        auto nearView=[&](tour::Site place,Line id){
            say(id,move-tour::course().visit[place]+2.4f);
        };
        nearView(tour::Slips,SSlips);
        nearView(tour::Gorge,SGorge); nearView(tour::North,SSnow);
        nearView(tour::Scroll,SScroll); nearView(tour::Cliff,SCliff);
        nearView(tour::Screen,SScreen); nearView(tour::City,SStream);
        nearView(tour::Three,SWeather); nearView(tour::Library,SLibrary);
        nearView(tour::Horizontal,SHorizontal); nearView(tour::Pass,SPass);
        nearView(tour::Long,SLong); nearView(tour::Gallery,SGallery);
        nearView(tour::Bell,SBell); nearView(tour::Maple,SMaple);
        say(SHome,move-tour::course().seconds+7.f);
        break;
    }
    }
}
