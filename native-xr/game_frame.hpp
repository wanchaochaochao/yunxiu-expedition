#pragma once
#include "bridge.hpp"
#include <array>
enum class Chapter { Tower, Launch, Orbit, Rift, Arrival, Descent, Impact, Battle, Victory, Egress, Glide, Flight, Climb, Shrine, Roam, Explore };
enum class FlightView { Cinematic, Pilot, Chase };
enum class Menu { None, Title, Pause, Help, End, Failed };
struct Point3 {float x=0,y=0,z=0;};
// Pilot offsets from the gate axis, in metres. Lock and the rest of the
// transfer use a separate clock because the pilot may linger indefinitely.
struct GateFlight {
    static constexpr float start=3000, hold=540, tolerance=84, maxSpeed=205;
    static constexpr float countdown=4.6f, jump=countdown+3, entry=11, exit=24, end=26;
    float range=start, x=-380, y=-70, speed=0, lateral=0, vertical=0;
    float lockTime=-1, elapsed=0;
};
struct Landing {
    static constexpr float approach=12.f, descent=27.f, contact=2.2f;
    static constexpr float mapStart=16.5f, clear=21.f;
};
enum class Briefing { None, Street, Shuttle, Arrival, Demo, Practice };
struct GameFrame {
    GateFlight gate{};
    Briefing briefing=Briefing::None;
    float briefTime=0,lessonTime=0,voiceTime=0;
    int lesson=0,voice=0;
    Point3 transferEye{};
    float transferYaw=0,transferWalk=0,exitTime=-1;
    int walkLesson=0;
    float walkTime=0,walkProgress=0;
    bool onLift=false;
    bool walkToSeat=false,autoSeat=false;
    float aisleDistance=0,seatTime=0;
    unsigned squeezeMask=0; // left/right grip buttons, distinct from tracked poses
    float lessonProgress=0;
    bool trainingPending=false,returning=false,fieldLaunch=false;
    Chapter chapter=Chapter::Tower;
    Menu menu=Menu::Title;
    float time=0, duration=0, dt=0, clock=0; // seconds in chapter, length, animation delta, UI clock
    float duelTime=-1; // original 35 s choreography, including the incoming barrage before contact
    float vp[32]{}; // stereo world -> clip
    XrVector3f pupils[2]{}; // same world origins used to construct the two projections
    Point3 eye{},mech{},demon{},blade{}; // actor feet and rider's point of contact
    // Fresh ground contacts from the rig: world X, Z, age, impulse.
    std::array<std::array<float,4>,3> footDust{};
    float mechYaw=0,demonYaw=0,bladeYaw=0; // radians, facing +Z at 0
    float bladePitch=0; // radians, positive raises the tip without pitching the headset
    // The pilot frame stays fixed to the vehicle while the tracked head moves independently.
    Point3 station{};
    bool cockpit=false;
    float sensorBlend=0; // 0 physical chest cabin, 1 stabilized binocular feed
    FlightView flightView=FlightView::Cinematic;
    float systems=0,ignition=0,warning=0;
    // Locomotion is in metres. The arms and blade share the SDK pose used by both eyes.
    float stride=0, moveX=0, moveZ=0, battleYaw=0;
    bool manualStrike=false, edgeValid=false;
    Point3 edgeRoot{},edgeTip{}; // world-space sharpened RIFT segment from the previous frame
    float swivel=0; // independent seat yaw in radians
    float hatch=0; // 0 closed, 1 open
    bool showMech=false,showDemon=false,ride=false,tracking=false;
    unsigned poseMask=0; double poses[21]{}; // head / left grip / right grip
    int runId=0,attack=0,attackId=0; // 1 Sweep 2 combo 3 finisher, id changes per command
    bool guard=false,barrage=false;
    float bossHp=1,hp=1,progress=0,fade=0; // 0..1, fade 1 black
    float caption=0; // scenic nameplate opacity
    float objectiveDir=0,objectiveDy=0,distance=0,cooldown=0; bool autopilot=false,titleScene=true;
    int objective=0; // climb checkpoint or tour landmark index
    int selected=0; bool hasSave=false, loading=false, confirmed=false;
    Point3 panel{}; float panelYaw=0; // world panel center; panel normal +Z rotated by yaw
    float u=.5f,v=.5f; bool pointing=false; // UV origin top left
};
