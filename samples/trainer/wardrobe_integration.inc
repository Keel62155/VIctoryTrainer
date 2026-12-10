// SPDX-License-Identifier: GPL-3.0-or-later
// VISE's original outfit collection implementation, via the existing resource bridge.
    std::array<vise_bridge::OutfitCollection,8> outfitSlots_{};
    int outfitSlot_=1;
    bool wardrobeFaulted_=false;
    std::vector<Ref> companions_;
    Ref NearestSafePed() {
        if(!Valid(ctx_.ped))return {};
        const auto here=A::GET_ENTITY_COORDS(ctx_.ped,true);if(!vise_bridge::call_ok())return {};
        std::array<Ref,128> peds{};const auto count=shvi::world_get_all(SHVI_ENTITY_PED,peds.data(),static_cast<int>(peds.size()));
        Ref nearest{};float distance=400;
        for(int i=0;i<std::clamp(count,0,128);++i) {
            const auto ped=peds[static_cast<std::size_t>(i)];if(!Valid(ped)||Same(ped,ctx_.ped))continue;
            const bool exists=A::DOES_ENTITY_EXIST(ped);if(!vise_bridge::call_ok())return {};if(!exists)continue;
            const bool mission=A::IS_ENTITY_A_MISSION_ENTITY(ped);if(!vise_bridge::call_ok())return {};if(mission)continue;
            const auto at=A::GET_ENTITY_COORDS(ped,true);if(!vise_bridge::call_ok())return {};
            const float d=Dist2(at,here);if(d<distance){distance=d;nearest=ped;}
        }
        return nearest;
    }
    void RegisterWardrobe() {
        using C=Category;
        Int(C::Player,"wardrobe.slot","Outfit snapshot slot (session)",{},1,1,8,1,[this](Ctx&,Feature& f){outfitSlot_=f.i;});
        const std::vector<const char*> needs={"VI_CAMERA_CONTEXT_TOKEN","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","_0xF3C87E2F9F2FF6B1","_0xC4A66B60B1AB2291","_0xB50C7619AE6B8700","_0xE8D8030504D180D3","_0x445E49C55E96BD9E","_0x8D7FC24751107432"};
        auto action=[&](const char* id,const char* label,std::function<void()> run){auto& f=Action(C::Player,id,label,needs,[this,run](Ctx&,Feature&){if(wardrobeFaulted_){Notify("Wardrobe locked after native failure; restart");return;}run();});f.guess=true;};
        action("wardrobe.save","Save current outfit snapshot",[this]{const auto index=static_cast<std::size_t>(std::clamp(outfitSlot_,1,8)-1);auto& slot=outfitSlots_[index];Notify(QueueResourceWork([this,index]{const bool ok=outfitSlots_[index].capture(ctx_.ped);wardrobeFaulted_=wardrobeFaulted_||outfitSlots_[index].faulted;Notify(ok?"Outfit snapshot saved for this session":"Outfit snapshot declined; no repeated native retry");},slot.valid()?slot.owner:0)?"Outfit capture queued":"Finish the pending resource action first");});
        action("wardrobe.load","Apply saved outfit snapshot",[this]{const auto index=static_cast<std::size_t>(std::clamp(outfitSlot_,1,8)-1);auto& slot=outfitSlots_[index];if(!slot.valid()){Notify("No snapshot in this slot");return;}Notify(QueueResourceWork([this,index]{const bool ok=outfitSlots_[index].apply(ctx_.ped);wardrobeFaulted_=wardrobeFaulted_||outfitSlots_[index].faulted;Notify(ok?"Outfit snapshot applied":"Outfit apply declined (owner/model/native mismatch)");},slot.owner)?"Outfit apply queued":"Finish the pending resource action first");});
        action("wardrobe.clear","Release selected outfit snapshot",[this]{const auto index=static_cast<std::size_t>(std::clamp(outfitSlot_,1,8)-1);auto& slot=outfitSlots_[index];Notify(QueueResourceWork([this,index]{Notify(outfitSlots_[index].release()?"Outfit resource released":"Original outfit resource context unavailable");},slot.owner)?"Outfit release queued":"Finish the pending resource action first");});
        auto copyNeeds=needs;copyNeeds.insert(copyNeeds.end(),{"GET_ENTITY_COORDS","IS_ENTITY_A_MISSION_ENTITY"});
        Action(C::Player,"wardrobe.copy","Copy nearest non-mission NPC outfit",copyNeeds,[this](Ctx&,Feature&){if(wardrobeFaulted_){Notify("Wardrobe locked until restart");return;}const auto source=NearestSafePed();if(!Valid(source)){Notify("No eligible NPC within 20 m");return;}Notify(QueueResourceWork([this,source]{if(!A::DOES_ENTITY_EXIST(source)||!vise_bridge::call_ok())return;vise_bridge::OutfitCollection temp;if(temp.capture(source)){const bool ok=temp.apply(ctx_.ped);if(!temp.faulted)temp.release();wardrobeFaulted_=wardrobeFaulted_||temp.faulted;Notify(ok?"NPC outfit copied":"Outfit declined; different character models are not force-converted");}else{wardrobeFaulted_=wardrobeFaulted_||temp.faulted;Notify("NPC outfit capture declined");}})?"Outfit copy queued":"Finish the pending resource action first");}).guess=true;
        // A lightweight companion follows using VISE's native task model. Group
        // combat AI is deliberately not guessed: VI's group handles are 16 bytes.
        Action(C::Player,"companion.follow","Recruit nearest NPC as following companion",{"GET_ENTITY_COORDS","DOES_ENTITY_EXIST","IS_ENTITY_A_MISSION_ENTITY","TASK_FOLLOW_TO_OFFSET_OF_ENTITY","VI_CAMERA_CONTEXT_TOKEN"},[this](Ctx&,Feature&){
            if(companions_.size()>=4){Notify("Dismiss companions first (limit four)");return;}
            const auto source=NearestSafePed();if(!Valid(source)){Notify("No non-mission NPC nearby");return;}
            if(std::any_of(companions_.begin(),companions_.end(),[&](Ref x){return Same(x,source);})){Notify("This NPC is already following");return;}
            Notify(QueueResourceWork([this,source]{
                if(!A::DOES_ENTITY_EXIST(source)||!vise_bridge::call_ok())return;
                if(A::IS_ENTITY_A_MISSION_ENTITY(source)||!vise_bridge::call_ok())return;
                A::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(source,ctx_.ped,V(1.5f,-1.5f,0),2.0f,-1,2.0f,true,false,false,false,false);
                if(vise_bridge::call_ok()){companions_.push_back(source);Notify("Companion following (not combat bodyguard AI)");}
            })?"Companion recruitment queued":"Finish pending resource action first");
        }).guess=true;
        Action(C::Player,"companion.dismiss","Dismiss following companions",{"DOES_ENTITY_EXIST","IS_ENTITY_A_MISSION_ENTITY","CLEAR_PED_TASKS_IMMEDIATELY","VI_CAMERA_CONTEXT_TOKEN"},[this](Ctx&,Feature&){
            QueueResourceWork([this]{
                auto entries=std::exchange(companions_,{});
                for(auto ped:entries){if(!A::DOES_ENTITY_EXIST(ped)||!vise_bridge::call_ok())continue;const bool mission=A::IS_ENTITY_A_MISSION_ENTITY(ped);if(!vise_bridge::call_ok())break;if(mission)continue;A::CLEAR_PED_TASKS_IMMEDIATELY(ped,false,false);if(!vise_bridge::call_ok())break;}
                Notify("Companion follow tasks released; NPCs were not deleted");
            });
        }).guess=true;
    }
