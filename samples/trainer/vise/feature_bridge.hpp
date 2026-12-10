// SPDX-License-Identifier: MIT
// Adapted from supplied VISE-main/plugins/vise-menu/src/trainer.cpp, trainer.hpp,
// and object_ped_catalog.hpp. Copyright holders and permission: see LICENSE.
// Included inside namespace trainer, after common SHVI types. This compatibility
// module deliberately uses only the existing native API and the existing spawn task path.
#pragma once
namespace vise_bridge {
namespace native {
inline constexpr auto GET_GAMEPLAY_CAM_COORD = &shvi::nativedb::CAM::GET_GAMEPLAY_CAM_COORD; // 0XF467A691A6ACDFDF
inline constexpr auto GET_GAMEPLAY_CAM_ROT = &shvi::nativedb::CAM::GET_GAMEPLAY_CAM_ROT; // 0XA7D6A859FDAD2D4A
inline constexpr auto CREATE_CAMERA_WITH_PARAMS = &shvi::nativedb::CAM::CREATE_CAMERA_WITH_PARAMS; // 0XD81D29F467466460
inline constexpr auto CREATE_CAMERA = &shvi::nativedb::CAM::CREATE_CAMERA; // 0X15B993B9A8320786
inline constexpr auto DOES_CAM_EXIST = &shvi::nativedb::CAM::DOES_CAM_EXIST; // 0X89B028FBEAC52BA8
inline constexpr auto SET_CAM_COORD = &shvi::nativedb::CAM::SET_CAM_COORD; // 0X611B6219061182BE
inline constexpr auto SET_CAM_ROT = &shvi::nativedb::CAM::SET_CAM_ROT; // 0XF52878E69C20597E
inline constexpr auto SET_CAM_FOV = &shvi::nativedb::CAM::SET_CAM_FOV; // 0X77262BD6D89991A6
inline constexpr auto SET_CAM_ACTIVE = &shvi::nativedb::CAM::SET_CAM_ACTIVE; // 0X9EC7FF3778D6A435
inline constexpr auto RENDER_SCRIPT_CAMS = &shvi::nativedb::CAM::RENDER_SCRIPT_CAMS; // 0X1B6BD1B0CCD7EE98
inline constexpr auto DESTROY_CAM = &shvi::nativedb::CAM::DESTROY_CAM; // 0X2802AEBAB1981F49
inline constexpr auto CLEAR_FOCUS = &shvi::nativedb::STREAMING::CLEAR_FOCUS; // 0X1B6C104179335083
inline constexpr auto SET_FOCUS_POS_AND_VEL = &shvi::nativedb::STREAMING::SET_FOCUS_POS_AND_VEL; // 0X99BABF1DDA091077
inline constexpr auto IS_PLAYER_SWITCH_IN_PROGRESS = &shvi::nativedb::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS; // 0XAD6886E212DF34E0
inline constexpr auto DOES_ENTITY_EXIST = &shvi::nativedb::ENTITY::DOES_ENTITY_EXIST; // 0XD1F0E9882BD42914
inline constexpr auto GET_ENTITY_COORDS = &shvi::nativedb::ENTITY::GET_ENTITY_COORDS; // 0X6C660BB25792A0F9
inline constexpr auto SET_ENTITY_COORDS_NO_OFFSET = &shvi::nativedb::ENTITY::SET_ENTITY_COORDS_NO_OFFSET; // 0X53E25C7ADC65CCAE
inline constexpr auto GET_ENTITY_ROTATION = &shvi::nativedb::ENTITY::GET_ENTITY_ROTATION; // 0X3CD34B701F635079
inline constexpr auto SET_ENTITY_ROTATION = &shvi::nativedb::ENTITY::SET_ENTITY_ROTATION; // 0X0121BBE16337CEB2
inline constexpr auto FREEZE_ENTITY_POSITION = &shvi::nativedb::ENTITY::FREEZE_ENTITY_POSITION; // 0X294E68AB82610485
inline constexpr auto SET_ENTITY_COLLISION = &shvi::nativedb::ENTITY::SET_ENTITY_COLLISION; // 0XF6BAC47309907DF6
inline constexpr auto PLACE_OBJECT_ON_GROUND_PROPERLY = &shvi::nativedb::OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY; // 0X11DF055CA757AF15
inline constexpr auto DELETE_ENTITY_DEFERRED = &shvi::nativedb::_UNNAMED::_0x18DF83E9A16B15F6; // 0X18DF83E9A16B15F6
inline constexpr auto GET_PLAYER_CHARACTER_HASH = &shvi::nativedb::PLAYER::VI_GET_PLAYER_CHARACTER_HASH; // 0X6BB683FC651CCE47
inline constexpr auto GET_PARTNER_PLAYER_CHARACTER_HASH = &shvi::nativedb::POPULATION::_0xD619914E19AA62DD; // 0XD619914E19AA62DD
inline constexpr auto GET_PARTNER_PED = &shvi::nativedb::PLAYER::VI_GET_SECONDARY_PLAYER_PED; // 0XDA47D31E9BE29968
inline constexpr auto GET_PLAYER_CHARACTER_SWAP_ACTIVE = &shvi::nativedb::MISC::_0xDDDB538E4C474272; // 0XDDDB538E4C474272
inline constexpr auto IS_PERSISTENT_CHARACTER_ENTITY_READY = &shvi::nativedb::_UNNAMED::_0xCD0642905E055F22; // 0XCD0642905E055F22
inline constexpr auto QUERY_PERSCHAR_INDEX_FROM_HASH = &shvi::nativedb::PERSCHAR::VI_GET_PERSISTENT_CHARACTER; // 0XCFF4391AEED220A9
inline constexpr auto GET_PERSCHAR_PED_INDEX = &shvi::nativedb::PERSCHAR::_GET_PERSCHAR_PED_INDEX; // 0X9351E011CE38F58E
inline constexpr auto IS_PROTAGONIST_PED_READY_FOR_SWITCH = &shvi::nativedb::PLAYER::_0x317FC19343F91A7B; // 0X317FC19343F91A7B
inline constexpr auto CHANGE_PLAYER_TO_PED = &shvi::nativedb::_UNNAMED::_0x0AB768C90340657C; // 0X0AB768C90340657C
inline constexpr auto PLAYER_ID = &shvi::nativedb::_UNNAMED::_0xBE0F39BFDF49C015; // 0XBE0F39BFDF49C015
inline constexpr auto SET_EXPLOSIVE_AMMO_CHEAT = &shvi::nativedb::_UNNAMED::_0xFC2FB742A0E6A6F3; // 0XFC2FB742A0E6A6F3
inline constexpr auto SET_FORCE_PLAYER_CHEAT_FLAG = &shvi::nativedb::_UNNAMED::_0x080FFE81EDA3499E; // 0X080FFE81EDA3499E
inline constexpr auto SET_PED_CONFIG_FLAG = &shvi::nativedb::PED::SET_PED_CONFIG_FLAG; // 0X40BE3B9CE6EC01B3
} // namespace native
inline bool finite_vec3(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
[[nodiscard]] inline Vec3 cam_rot_rad_to_forward(Vec3 rot_rad) noexcept {
    const float cos_x = std::cos(rot_rad.x);
    return {
        -std::sin(rot_rad.z) * cos_x,
         std::cos(rot_rad.z) * cos_x,
         std::sin(rot_rad.x),
    };
}


inline constexpr float kPi = 3.14159265358979323846f;
struct CameraInput { float ahead=0, side=0, up=0, pitch=0, yaw=0, mousePitch=0, mouseYaw=0; bool fast=false, slow=false, resetRoll=false; };
// Original VISE camera movement/rotation math, with normalized input from the existing trainer.
inline void move_camera(Vec3& pos, Vec3& rot, CameraInput input, float dt, float speed, float lookSpeed) {
    const float dt_f=std::clamp(dt,0.0f,0.1f);
    const float look_rad=std::clamp(lookSpeed,30.0f,180.0f)*kDegToRad*dt_f;
    rot.x += input.pitch*look_rad + std::clamp(input.mousePitch,-0.5f,0.5f);
    rot.z += input.yaw*look_rad + std::clamp(input.mouseYaw,-0.5f,0.5f);
    if (input.resetRoll) rot.y=0.0f;
    rot.x=std::clamp(rot.x,-1.52f,1.52f); rot.y=std::clamp(rot.y,-1.45f,1.45f);
    while(rot.z>kPi) rot.z-=2.0f*kPi;
    while(rot.z< -kPi) rot.z+=2.0f*kPi;
    const auto fwd=cam_rot_rad_to_forward(rot);
    const Vec3 right{std::cos(rot.z),std::sin(rot.z),0.0f,0.0f};
    Vec3 move=Add(Mul(fwd,input.ahead),Mul(right,input.side)); move.z+=input.up;
    float speed_mult=input.fast?2.5f:input.slow?0.35f:1.0f;
    const float len=std::sqrt(move.x*move.x+move.y*move.y+move.z*move.z);
    if(len>0.001f) {
        const float step=(std::clamp(speed,5.0f,150.0f)*speed_mult*dt_f)/len;
        pos.x+=move.x*step; pos.y+=move.y*step; pos.z+=move.z*step;
    }
}
// Native status is separate from the value: zero is a legitimate result for
// many game functions. Never chain a second camera allocation after a fault.
inline bool call_ok() {
    const auto* api=shvi::api();
    return api && SHVI_API_HAS(api,native_last_call_ok) && api->native_last_call_ok && api->native_last_call_ok();
}
inline std::uint64_t camera_context() {
    const auto* api=shvi::api();
    if(!api || !SHVI_API_HAS(api,native_last_call_ok) || !api->native_last_call_ok ||
       !SHVI_API_HAS(api,native_exists) || !api->native_exists ||
       !api->native_exists(shvi::sdk::EngineHash("VI_CAMERA_CONTEXT_TOKEN"))) return 0;
    auto token=shvi::invoke<std::uint64_t>(shvi::sdk::EngineHash("VI_CAMERA_CONTEXT_TOKEN"));
    return call_ok() ? token : 0;
}
struct Camera {
    int handle=-1;
    Vec3 pos{},rot{};
    float lastFov=60.0f;
    bool active=false, pendingStop=false, faulted=false;
    std::uint64_t owner=0;
    const char* error="Freecam unavailable";
    // A fault may have interrupted a game-side allocation/mutation. Do not
    // immediately call more camera natives, or automatically retry in this session.
    bool fail(const char* reason) {
        error=reason; faulted=true; active=false; pendingStop=false; return false;
    }
    bool start(float fov) {
        if(active) return true;
        if(faulted || pendingStop) {error="Freecam locked until restart or cleanup";return false;}
        const auto token=camera_context();
        if(!token) {error="Freecam waiting for live script resource context";return false;}
        pos=native::GET_GAMEPLAY_CAM_COORD();
        if(!call_ok()) return fail("Freecam: gameplay camera coordinate call failed; restart before retry");
        rot=native::GET_GAMEPLAY_CAM_ROT(2);
        if(!call_ok()) return fail("Freecam: gameplay camera rotation call failed; restart before retry");
        if(!finite_vec3(pos)||!finite_vec3(rot)) return fail("Freecam: invalid camera transform; restart before retry");
        rot.x=std::clamp(rot.x,-1.52f,1.52f); rot.y=0.0f; rot.z=std::remainder(rot.z,2.0f*kPi);
        fov=std::clamp(fov,20.0f,110.0f);
        const int cam=native::CREATE_CAMERA_WITH_PARAMS(0x019286A9u,pos,rot,fov,true,2);
        if(!call_ok()) return fail("Freecam: CREATE_CAMERA_WITH_PARAMS faulted/refused; fallback suppressed; restart before retry");
        if(cam<0) return fail("Freecam: camera allocation declined; restart before retry");
        const bool exists=native::DOES_CAM_EXIST(cam);
        if(!call_ok() || !exists) return fail("Freecam: camera handle not validated; restart before retry");
        handle=cam; owner=token; lastFov=fov;
        native::SET_CAM_ACTIVE(handle,true);
        if(!call_ok()) return fail("Freecam: camera activation failed; restart");
        native::RENDER_SCRIPT_CAMS(true,false,0,true,false,0);
        if(!call_ok()) return fail("Freecam: camera rendering failed; restart");
        active=true;
        return true;
    }
    void stop() {
        if(faulted || (!active && !pendingStop)) return;
        active=false; pendingStop=true;
        if(camera_context()!=owner) return; // wait for the original owner; never mutate another script's camera
        const bool exists=native::DOES_CAM_EXIST(handle);
        if(!call_ok()) {fail("Freecam: cleanup validation failed; restart");return;}
        native::RENDER_SCRIPT_CAMS(false,false,0,true,false,0);
        if(!call_ok()) {fail("Freecam: render cleanup failed; restart");return;}
        if(exists) {
            native::SET_CAM_ACTIVE(handle,false);
            if(!call_ok()) {fail("Freecam: deactivate failed; restart");return;}
            native::DESTROY_CAM(handle,false);
            if(!call_ok()) {fail("Freecam: destroy failed; restart");return;}
        }
        native::CLEAR_FOCUS();
        if(!call_ok()) {fail("Freecam: focus cleanup failed; restart");return;}
        handle=-1; owner=0; pendingStop=false;
    }
    bool tick(CameraInput input,float dt,float speed,float look,float fov) {
        if(!active) return false;
        if(camera_context()!=owner) return true; // skip this tick, don't reuse stale ownership
        const bool exists=native::DOES_CAM_EXIST(handle);
        if(!call_ok()) return fail("Freecam: handle check failed; restart");
        if(!exists) {error="Freecam: camera no longer exists";return false;}
        move_camera(pos,rot,input,dt,speed,look);
        native::SET_CAM_COORD(handle,pos,false);
        if(!call_ok()) return fail("Freecam: position update failed; restart");
        native::SET_CAM_ROT(handle,rot,2,false);
        if(!call_ok()) return fail("Freecam: rotation update failed; restart");
        fov=std::clamp(fov,20.0f,110.0f);
        if(std::fabs(fov-lastFov)>0.01f) {
            native::SET_CAM_FOV(handle,fov);
            if(!call_ok()) return fail("Freecam: FOV update failed; restart");
            lastFov=fov;
        }
        native::SET_FOCUS_POS_AND_VEL(pos,Vec3{});
        if(!call_ok()) return fail("Freecam: streaming focus update failed; restart");
        return true;
    }
};
// VISE object_nudge/object_rotate native sequences. The caller supplies only task-confirmed owned objects.
inline bool nudge(Ref handle,float dx,float dy,float dz) {
    const auto pos=native::GET_ENTITY_COORDS(handle,true);
    if(!call_ok() || !finite_vec3(pos)) return false;
    const Vec3 next{pos.x+(std::isfinite(dx)?dx:0.0f),pos.y+(std::isfinite(dy)?dy:0.0f),pos.z+(std::isfinite(dz)?dz:0.0f),0};
    native::SET_ENTITY_COORDS_NO_OFFSET(handle,next,false,false,false,0.0f); return call_ok();
}
inline bool rotate(Ref handle,float dpitch_deg,float droll_deg,float dyaw_deg) {
    auto rot=native::GET_ENTITY_ROTATION(handle,2);
    if(!call_ok() || !finite_vec3(rot)) return false;
    rot.x+=(std::isfinite(dpitch_deg)?dpitch_deg:0.0f)*kDegToRad;
    rot.y+=(std::isfinite(droll_deg)?droll_deg:0.0f)*kDegToRad;
    rot.z+=(std::isfinite(dyaw_deg)?dyaw_deg:0.0f)*kDegToRad;
    native::SET_ENTITY_ROTATION(handle,rot,2,true); return call_ok();
}
struct Object {Ref handle{}; ModelKey model=0; bool frozen=false;};
inline bool owned_object_alive(const Object& e) {
    if(!Valid(e.handle) || !A::DOES_ENTITY_EXIST(e.handle) || !call_ok()) return false;
    if(!A::IS_ENTITY_AN_OBJECT(e.handle) || !call_ok()) return false;
    const auto model=ModelOf(e.handle);
    return call_ok() && model==e.model;
}
// Called only with the existing SHVI asynchronous spawn task's confirmed result, never with a world scan candidate.
inline bool remember_object(std::vector<Object>& objects,Ref object,ModelKey model) {
    Object item{object,model,false};
    if(objects.size()>=256 || !owned_object_alive(item)) return false;
    if(std::any_of(objects.begin(),objects.end(),[&](const auto& e){return Same(e.handle,object);})) return false;
    objects.push_back(item); return true;
}
// VISE's DROWNS_IN_WATER config flag, with preservation of the original value instead of assuming its default.
struct DrownProtection {
    Ref ped{}; bool original=true, faulted=false;
    bool restore() {
        if(faulted) return false;
        if(Valid(ped)) {
            const bool exists=A::DOES_ENTITY_EXIST(ped);
            if(!call_ok()) {faulted=true;return false;}
            if(exists) {A::SET_PED_CONFIG_FLAG(ped,211,original);if(!call_ok()) {faulted=true;return false;}}
        }
        ped={}; return true;
    }
    bool apply(Ref next) {
        if(faulted) return false;
        if(!Same(ped,next)) {
            if(!restore()) return false;
            if(!Valid(next)) return true;
            const bool exists=A::DOES_ENTITY_EXIST(next);
            if(!call_ok()) {faulted=true;return false;}
            if(!exists) return true;
            original=A::GET_PED_CONFIG_FLAG(next,211);
            if(!call_ok()) {faulted=true;return false;}
            ped=next;
        }
        if(Valid(ped)) {A::SET_PED_CONFIG_FLAG(ped,211,false); if(!call_ok()) {faulted=true;return false;}}
        return true;
    }
};
// Live-only subset of VISE try_swap_protagonist_path_a/execute_protagonist_swap.
// No model replacement, forced spawn, task clearing, or direct writes to story state.
inline std::string switch_character(Ref current,std::uint32_t target) {
    constexpr const char* failed="Character switch: native fault/refusal; no further calls attempted";
    const bool swap=native::GET_PLAYER_CHARACTER_SWAP_ACTIVE();
    if(!call_ok()) return failed;
    if(swap) return "A character switch is already active";
    const bool busy=native::IS_PLAYER_SWITCH_IN_PROGRESS();
    if(!call_ok()) return failed;
    if(busy) return "A character switch is already active";
    const auto cur=static_cast<std::uint32_t>(native::GET_PLAYER_CHARACTER_HASH(0));
    if(!call_ok()) return failed;
    const auto partner=static_cast<std::uint32_t>(native::GET_PARTNER_PLAYER_CHARACTER_HASH());
    if(!call_ok()) return failed;
    if(cur==target) return "Already playing as requested character";
    if(cur!=0x072B3FF4u && cur!=0xD058819Fu) return "Current story character not recognized";
    Ref ped{};
    if(partner==target) {ped=native::GET_PARTNER_PED();if(!call_ok()) return failed;}
    if(!Valid(ped)) {
        const bool ready=native::IS_PERSISTENT_CHARACTER_ENTITY_READY(static_cast<std::int32_t>(target));
        if(!call_ok()) return failed;
        if(ready) {
            const auto pc=native::QUERY_PERSCHAR_INDEX_FROM_HASH(target);
            if(!call_ok()) return failed;
            if(Valid(pc)) {ped=native::GET_PERSCHAR_PED_INDEX(pc);if(!call_ok()) return failed;}
        }
    }
    if(!Valid(ped) || Same(current,ped)) return "Requested live character is unavailable";
    const bool exists=native::DOES_ENTITY_EXIST(ped);
    if(!call_ok()) return failed;
    if(!exists) return "Requested live character is unavailable";
    const bool ready=native::IS_PROTAGONIST_PED_READY_FOR_SWITCH(ped);
    if(!call_ok()) return failed;
    if(!ready) return "Requested character is not ready to switch";
    const auto here=native::GET_ENTITY_COORDS(current,true);
    if(!call_ok() || !finite_vec3(here)) return failed;
    const auto there=native::GET_ENTITY_COORDS(ped,true);
    if(!call_ok() || !finite_vec3(there)) return failed;
    if(Dist2(here,there)>100.0f) return "Bring the other character nearby first (within 10 m)";
    const bool switched=native::CHANGE_PLAYER_TO_PED(0,ped,false,false,false);
    if(!call_ok()) return failed;
    return switched?"Game accepted character switch; wait for handover":"Game declined character switch";
}
inline bool ammo_cheat(bool explosive,bool on) {
    const auto pid=static_cast<std::int32_t>(native::PLAYER_ID());
    if(!call_ok() || pid<0) return false;
    if(explosive) native::SET_EXPLOSIVE_AMMO_CHEAT(pid,on);
    else native::SET_FORCE_PLAYER_CHEAT_FLAG(pid,on);
    return call_ok();
}
} // namespace vise_bridge
