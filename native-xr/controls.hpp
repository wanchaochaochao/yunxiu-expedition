#pragma once

// One action per device and function. No Android gamepad mirroring, so an
// inactive hand cannot keep injecting stale axes after the runtime loses focus.
struct FlightActions {
    XrActionSet set{};
    XrAction sticks[2]{}, buttons[2]{}, chairButton{};
    XrPath hands[2]{};
    bool attached = false;
    // A disconnected controller or a focus handoff can leave a non-neutral
    // sample latched. One hand must never prevent the other from steering.
    bool centered[2]{},warned[2]{};
    #include "game/actions.inl"
    void resetSticks(){
        pinched[0]=pinched[1]=triggerHeld=true;
        for(int i=0;i<2;i++){centered[i]=false;warned[i]=false;}
    }

    void init(XrInstance instance, XrSession session, bool game, bool handTracking) {
        gameplay=game;
        XrActionSetCreateInfo ci{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy(ci.actionSetName, "flight");
        strcpy(ci.localizedActionSetName, "Flight");
        XR(xrCreateActionSet(instance, &ci, &set));
        auto action = [&](XrAction &out, const char *name, XrActionType type) {
            XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO};
            ai.actionType = type;
            strcpy(ai.actionName, name);
            strcpy(ai.localizedActionName, name);
            XR(xrCreateAction(set, &ai, &out));
        };
        action(sticks[0], "translate", XR_ACTION_TYPE_VECTOR2F_INPUT);
        action(sticks[1], "turn_and_lift", XR_ACTION_TYPE_VECTOR2F_INPUT);
        action(buttons[0], "next_view", XR_ACTION_TYPE_BOOLEAN_INPUT);
        action(buttons[1], "quality", XR_ACTION_TYPE_BOOLEAN_INPUT);

        if(game){
            action(chairButton,"seat",XR_ACTION_TYPE_BOOLEAN_INPUT);
            action(aimAction,"point",XR_ACTION_TYPE_POSE_INPUT);
            for(int i=0;i<2;i++){
                action(gripAction[i],i?"right_hand":"left_hand",XR_ACTION_TYPE_POSE_INPUT);
                action(fireAction[i],i?"strike":"shield",XR_ACTION_TYPE_FLOAT_INPUT);
                action(holdAction[i],i?"hold_r":"hold_l",XR_ACTION_TYPE_FLOAT_INPUT);
            }
        }
        auto path = [&](const char *s) {
            XrPath p{};
            XR(xrStringToPath(instance, s, &p));
            return p;
        };
        hands[0] = path("/user/hand/left");
        hands[1] = path("/user/hand/right");
        std::vector<XrActionSuggestedBinding> bindings = {
            {sticks[0], path("/user/hand/left/input/thumbstick")},
            {sticks[1], path("/user/hand/right/input/thumbstick")},
            {buttons[0], path("/user/hand/right/input/a/click")},
            {buttons[1], path("/user/hand/right/input/b/click")}
        };
        if(game){
            bindings.push_back({aimAction,path("/user/hand/right/input/aim/pose")});
            bindings.push_back({gripAction[0],path("/user/hand/left/input/grip/pose")});
            bindings.push_back({gripAction[1],path("/user/hand/right/input/grip/pose")});
            bindings.push_back({fireAction[0],path("/user/hand/left/input/trigger/value")});
            bindings.push_back({fireAction[1],path("/user/hand/right/input/trigger/value")});
            bindings.push_back({holdAction[0],path("/user/hand/left/input/squeeze/value")});
            bindings.push_back({holdAction[1],path("/user/hand/right/input/squeeze/value")});
            bindings.push_back({chairButton,path("/user/hand/right/input/thumbstick/click")});
        }
        for (auto name : {"/interaction_profiles/bytedance/pico4s_controller",
                          "/interaction_profiles/bytedance/pico4_controller",
                          "/interaction_profiles/bytedance/pico_neo3_controller",
                          "/interaction_profiles/oculus/touch_controller"}) {
            XrInteractionProfileSuggestedBinding b{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
            b.interactionProfile = path(name);
            b.suggestedBindings = bindings.data();
            b.countSuggestedBindings = bindings.size();
            auto result = xrSuggestInteractionProfileBindings(instance, &b);
            if(game && XR_FAILED(result)){
                // Optional seat button must never disable grip or trigger bindings.
                for(uint32_t count:{11u,9u,4u}){
                    b.countSuggestedBindings=count;
                    result=xrSuggestInteractionProfileBindings(instance,&b);
                    if(XR_SUCCEEDED(result))break;
                }
            }
            LOGI("controller binding %s actions=%u result=%d", name, b.countSuggestedBindings, result);
        }
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets = 1;
        attach.actionSets = &set;
        XR(xrAttachSessionActionSets(session, &attach));
        attached = true;
        if(game)createTracking(instance,session,handTracking);
    }

    void describe(XrInstance instance, XrSession session) const {
        if (!attached) return;
        for (int i=0; i<2; ++i) {
            XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};
            if (XR_FAILED(xrGetCurrentInteractionProfile(session, hands[i], &state))) continue;
            char name[XR_MAX_PATH_LENGTH] = "none";
            uint32_t n = 0;
            if (state.interactionProfile)
                xrPathToString(instance, state.interactionProfile, sizeof(name), &n, name);
            LOGI("controller %s profile=%s", i ? "right" : "left", name);
        }
    }

    FlightInput read(XrSession session,XrSpace local,XrTime time) {
        if (!attached) return {};
        XrActiveActionSet active{set, XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
        sync.countActiveActionSets = 1;
        sync.activeActionSets = &active;
        if (xrSyncActions(session, &sync) != XR_SUCCESS) return {};
        XrActionStateGetInfo ai{XR_TYPE_ACTION_STATE_GET_INFO};
        auto vec = [&](int hand) {
            ai.action=sticks[hand];
            XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F};
            if(xrGetActionStateVector2f(session,&ai,&v)!=XR_SUCCESS || !v.isActive ||
               !std::isfinite(v.currentState.x) || !std::isfinite(v.currentState.y) ||
               std::abs(v.currentState.x)>1.001f || std::abs(v.currentState.y)>1.001f){
                centered[hand]=false;
                return XrVector2f{};
            }
            if(!centered[hand]){
                if(std::max(std::abs(v.currentState.x),std::abs(v.currentState.y))<=.15f){
                    centered[hand]=true;
                    if(warned[hand])LOGI("controller %d centered, input enabled",hand);
                    warned[hand]=false;
                }else if(!warned[hand]){
                    LOGI("controller %d waiting for neutral x=%.3f y=%.3f",hand,v.currentState.x,v.currentState.y);
                    warned[hand]=true;
                }
                return XrVector2f{};
            }
            return v.currentState;
        };
        auto edge = [&](XrAction a) {
            ai.action = a;
            XrActionStateBoolean b{XR_TYPE_ACTION_STATE_BOOLEAN};
            return xrGetActionStateBoolean(session, &ai, &b) == XR_SUCCESS &&
                   b.isActive && b.currentState && b.changedSinceLastSync;
        };
        const auto l = vec(0), r = vec(1);
        FlightInput input{l.x,l.y,r.x,r.y,edge(buttons[0]),edge(buttons[1])};
        if(gameplay){input.stickClick=edge(chairButton);playInput(input,session,local,time);}
        return input;
    }
};
