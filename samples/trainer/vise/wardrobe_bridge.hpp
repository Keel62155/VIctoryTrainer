// SPDX-License-Identifier: MIT
// Adapted from letilav0/VISE, trainer.cpp copy_outfit_between_peds,
// save_outfit_snapshot and apply_saved_outfit_snapshot (MIT; see LICENSE).
// The original collection algorithm is retained, with fail-fast native status
// checks and explicit ownership. Must run inside the resource bridge.
#pragma once
namespace vise_bridge {
struct OutfitCollection {
    std::int32_t id=-1;
    std::uint64_t owner=0;
    ModelKey model=0;
    bool faulted=false;
    bool valid() const {return id>=0&&(static_cast<std::uint32_t>(id)&0xffffu)!=0xffffu;}
    bool release() {
        if(faulted)return false;
        if(!valid())return true;
        if(camera_context()!=owner)return false;
        shvi::nativedb::_UNNAMED::_0x8D7FC24751107432(id);
        if(!call_ok()){faulted=true;return false;}
        id=-1;owner=0;model=0;return true;
    }
    bool capture(Ref ped) {
        if(faulted||!Valid(ped)||!camera_context())return false;
        const auto nextModel=ModelOf(ped);if(!call_ok()||!nextModel)return false;
        if(!release())return false;
        const auto next=shvi::nativedb::PLAYER::_0xF3C87E2F9F2FF6B1();
        if(!call_ok()){faulted=true;return false;}
        if(next<0||(static_cast<std::uint32_t>(next)&0xffffu)==0xffffu)return false;
        id=next;owner=camera_context();model=nextModel;
        bool copied=shvi::nativedb::_UNNAMED::_0xC4A66B60B1AB2291(ped,id);
        if(!call_ok()){faulted=true;return false;}
        if(!copied){copied=shvi::nativedb::_UNNAMED::_0xB50C7619AE6B8700(ped,id);if(!call_ok()){faulted=true;return false;}}
        if(!copied){release();return false;}return true;
    }
    bool apply(Ref ped) {
        if(faulted||!valid()||camera_context()!=owner||!Valid(ped))return false;
        const auto targetModel=ModelOf(ped);if(!call_ok()||targetModel!=model)return false;
        bool applied=shvi::nativedb::MISC::_0xE8D8030504D180D3(id,0,ped,0,0,0);
        if(!call_ok()){faulted=true;return false;}
        if(!applied){applied=shvi::nativedb::MISC::_0x445E49C55E96BD9E(id,0,ped,0);if(!call_ok()){faulted=true;return false;}}
        return applied;
    }
};
}
