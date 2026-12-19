// Game actions live in the same OpenXR action set as the two sticks.
XrAction aimAction{},gripAction[2]{},fireAction[2]{},holdAction[2]{};
XrSpace aimSpace{},gripSpaces[2]{};
PFN_xrLocateHandJointsEXT locateHand{};
PFN_xrDestroyHandTrackerEXT destroyHand{};
XrHandTrackerEXT trackers[2]{};
bool triggerHeld=true,pinched[2]={true,true};
bool gameplay=false;

void createTracking(XrInstance instance, XrSession session, bool handTracking){
    auto create=[&](XrAction a,XrSpace& out){
        XrActionSpaceCreateInfo ci{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        ci.action=a;ci.poseInActionSpace.orientation.w=1;
        if(XR_FAILED(xrCreateActionSpace(session,&ci,&out)))out=XR_NULL_HANDLE;
    };
    create(aimAction,aimSpace);
    for(int i=0;i<2;i++)create(gripAction[i],gripSpaces[i]);
    if(!handTracking)return;
    PFN_xrCreateHandTrackerEXT make{};
    if(XR_FAILED(xrGetInstanceProcAddr(instance,"xrCreateHandTrackerEXT",(PFN_xrVoidFunction*)&make)) ||
       XR_FAILED(xrGetInstanceProcAddr(instance,"xrLocateHandJointsEXT",(PFN_xrVoidFunction*)&locateHand)) ||
       XR_FAILED(xrGetInstanceProcAddr(instance,"xrDestroyHandTrackerEXT",(PFN_xrVoidFunction*)&destroyHand)) ||
       !make || !locateHand || !destroyHand)return;
    for(int i=0;i<2;i++){
        XrHandTrackerCreateInfoEXT ci{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
        ci.hand=i?XR_HAND_RIGHT_EXT:XR_HAND_LEFT_EXT;
        ci.handJointSet=XR_HAND_JOINT_SET_DEFAULT_EXT;
        auto r=make(session,&ci,&trackers[i]);
        LOGI("Game hand %d tracker status %d",i,r);
        if(XR_FAILED(r))trackers[i]=XR_NULL_HANDLE;
    }
}
void destroyTracking(){
    for(auto t:trackers)if(t)destroyHand(t);
    for(auto s:gripSpaces)if(s)xrDestroySpace(s);
    if(aimSpace)xrDestroySpace(aimSpace);
}
void playInput(FlightInput& input,XrSession session,XrSpace local,XrTime time){
    XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
    auto analog=[&](XrAction a){
        get.action=a;
        XrActionStateFloat v{XR_TYPE_ACTION_STATE_FLOAT};
        return xrGetActionStateFloat(session,&get,&v)==XR_SUCCESS && v.isActive?v.currentState:0.f;
    };
    auto pose=[&](XrAction a,XrSpace space,XrPosef& out){
        if(!space)return false;
        get.action=a;
        XrActionStatePose v{XR_TYPE_ACTION_STATE_POSE};
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        constexpr auto ok=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if(xrGetActionStatePose(session,&get,&v)!=XR_SUCCESS || !v.isActive ||
            XR_FAILED(xrLocateSpace(space,local,time,&loc)) || (loc.locationFlags&ok)!=ok)return false;
        out=loc.pose;
        return true;
    };
    float fire=analog(fireAction[1]);
    if(fire<.32f)triggerHeld=false;
    input.firing=fire>.66f;
    input.click=input.firing && !triggerHeld;
    if(input.firing)triggerHeld=true;
    input.shield=analog(fireAction[0])>.48f;
    input.squeezeMask=(analog(holdAction[0])>.52f?1u:0u) | (analog(holdAction[1])>.52f?2u:0u);
    input.coupled=input.squeezeMask==3;
    input.hasAim=pose(aimAction,aimSpace,input.aim);
    for(int i=0;i<2;i++){
        if(pose(gripAction[i],gripSpaces[i],input.grips[i]))input.gripMask|=2u<<i;
        if(!trackers[i])continue;
        XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
        info.baseSpace=local;info.time=time;
        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT]{};
        XrHandJointLocationsEXT result{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
        result.jointCount=XR_HAND_JOINT_COUNT_EXT;result.jointLocations=joints;
        auto& thumb=joints[XR_HAND_JOINT_THUMB_TIP_EXT];
        auto& index=joints[XR_HAND_JOINT_INDEX_TIP_EXT];
        if(XR_FAILED(locateHand(trackers[i],&info,&result)) || !result.isActive ||
           !(thumb.locationFlags&index.locationFlags&XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
           (input.gripMask&(2u<<i))){
            pinched[i]=true;
            continue;
        }
        auto a=thumb.pose.position,b=index.pose.position;
        float gap=std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
        if(gap>.042f)pinched[i]=false;
        if(gap<.023f && !pinched[i]){
            pinched[i]=true;
            if(i)input.pinch=true;
            else input.pause=true;
        }
    }
}
