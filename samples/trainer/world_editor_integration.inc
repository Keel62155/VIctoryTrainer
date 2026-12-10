// SPDX-License-Identifier: GPL-3.0-or-later
// Included inside Trainer. VISE camera/transform helpers and the existing
// confirmed-task spawner are reused; no second loader or allocator fallback.
    world_editor::State editor_;
    std::vector<world_editor::Creation> editorLoad_;
    std::size_t editorLoadAt_=0;
    std::optional<world_editor::Pose> editorSpawnPose_;
    std::uint32_t editorSpawnAt_=0;
    bool editorEnabled_=false,editorSnap_=false,editorGizmos_=false;
    float editorGrid_=0.5f,editorRange_=15.0f;
    int editorSlot_=1;
    int editorRay_=0,editorRayMode_=0;
    ModelKey editorRayModel_=0;
    bool editorRayAdd_=false,editorRayFaulted_=false;
    std::uint32_t editorRayAt_=0;
    std::vector<std::pair<ModelKey,std::string>> editorCatalog_;
    shvi::ui::Page* editorCatalogPage_=nullptr;
    std::string editorQuery_;

    bool EditorNatives(std::initializer_list<const char*> names) const {
        for(auto n:names)if(!exists_(n))return false;return true;
    }
    bool EditorValid(const world_editor::Item& e) {
        if(!vise_bridge::owned_object_alive({e.handle,e.model,e.pose.frozen}))return false;
        // Borrowed world objects are rechecked on EVERY operation. Becoming a
        // mission entity after selection revokes editing immediately.
        if(!e.owned) {
            if(!exists_("IS_ENTITY_A_MISSION_ENTITY"))return false;
            const bool mission=A::IS_ENTITY_A_MISSION_ENTITY(e.handle);
            if(!vise_bridge::call_ok()||mission)return false;
        }
        return true;
    }
    std::optional<world_editor::Item> EditorCapture(Ref handle,ModelKey model,bool owned) {
        world_editor::Item e;e.handle=handle;e.model=model;e.owned=owned;
        if(!EditorNatives({"DOES_ENTITY_EXIST","IS_ENTITY_AN_OBJECT","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_ROTATION","IS_ENTITY_VISIBLE","GET_ENTITY_COLLISION_DISABLED"})||!EditorValid(e))return {};
        e.pose.position=A::GET_ENTITY_COORDS(handle,true);if(!vise_bridge::call_ok())return {};
        e.pose.rotation=A::GET_ENTITY_ROTATION(handle,2);if(!vise_bridge::call_ok())return {};
        e.pose.visible=A::IS_ENTITY_VISIBLE(handle);if(!vise_bridge::call_ok())return {};
        e.pose.collision=!A::GET_ENTITY_COLLISION_DISABLED(handle);if(!vise_bridge::call_ok())return {};
        // Freeze state has no validated getter. Don't guess it for world objects.
        e.pose.frozen=false;
        return world_editor::valid(e.pose)?std::optional{e}:std::nullopt;
    }
    bool EditorApply(const world_editor::Item& e,const world_editor::Pose& pose) {
        if(!world_editor::valid(pose)||e.parent||!EditorValid(e))return false;
        if(!e.owned&&pose.frozen!=e.pose.frozen)return false; // original freeze state cannot be queried safely
        // VISE's existing object transform and flag call layouts.
        A::SET_ENTITY_COORDS_NO_OFFSET(e.handle,pose.position,false,false,false,0.0f);if(!vise_bridge::call_ok())return false;
        A::SET_ENTITY_ROTATION(e.handle,pose.rotation,2,true);if(!vise_bridge::call_ok())return false;
        if(e.owned || pose.frozen!=e.pose.frozen) {A::FREEZE_ENTITY_POSITION(e.handle,pose.frozen);if(!vise_bridge::call_ok())return false;}
        A::SET_ENTITY_VISIBLE(e.handle,pose.visible);if(!vise_bridge::call_ok())return false;
        A::SET_ENTITY_COLLISION(e.handle,pose.collision,true,false);return vise_bridge::call_ok();
    }
    world_editor::State::Apply EditorWriter() { return [this](const auto& e,const auto& p){return EditorApply(e,p);}; }
    void EditorReport(bool ok) {
        Notify(ok?"Editor change applied":editor_.faulted()?"Native failure: edits locked until restart; partial changes may remain":"Editor declined: invalid selection, ownership or unsupported operation");
    }
    bool EditorTrack(Ref handle,ModelKey model,bool owned) {
        for(const auto& e:editor_.items())if(Same(e.handle,handle)){editor_.select(e.id);return true;}
        auto e=EditorCapture(handle,model,owned);if(!e)return false;
        if(owned&&editorSpawnPose_) {
            if(!EditorApply(*e,*editorSpawnPose_)){editorSpawnPose_.reset();editorLoad_.clear();Notify("Creation placement failed; stopped loading");return false;}
            e->pose=*editorSpawnPose_;editorSpawnPose_.reset();
        }
        auto id=editor_.add(*e);if(id)editor_.select(id);return id!=0;
    }
    bool EditorQueueSpawn(ModelKey model,world_editor::Pose pose) {
        if(!Valid(ctx_.ped)||!model||!world_editor::valid(pose)||watch_.active||retry_.active||editorSpawnPose_||editor_.items().size()>=world_editor::MaxObjects)return false;
        if(!EditorNatives({"IS_MODEL_VALID","_IS_MODEL_AN_OBJECT"})||!ModelQuery("IS_MODEL_VALID",model)||!vise_bridge::call_ok()||!ModelQuery("_IS_MODEL_AN_OBJECT",model)||!vise_bridge::call_ok())return false;
        editorSpawnPose_=pose;editorSpawnAt_=ctx_.nowMs;
        SpawnObject(ctx_,model);return true;
    }
    std::optional<std::vector<world_editor::Creation>> EditorCreation() {
        std::vector<world_editor::Creation> result;
        for(const auto& e:editor_.items())if(e.owned){auto live=EditorCapture(e.handle,e.model,true);if(!live)return {};live->pose.frozen=e.pose.frozen;result.push_back({e.model,live->pose});}
        if(result.empty())return {};return result;
    }
    std::string EditorFile() const {return storageDir_+"trainer_creation_"+std::to_string(editorSlot_)+".vcreation";}
    void EditorSave() {
        const auto creation=EditorCreation();
        if(!creation){Notify("Save refused: no objects or stale entity; previous creation retained");return;}
        const auto text=world_editor::encode(*creation);
        if(storageDir_.empty()||text.empty()){Notify("Creation not saved: storage or object data unavailable");return;}
        Notify(WriteText(EditorFile(),text)?"Creation saved; copy the .vcreation file to export":"Creation save failed; previous file retained if available");
    }
    void EditorLoad() {
        if(watch_.active||retry_.active||editorSpawnPose_||!editorLoad_.empty()){Notify("Wait for active spawn/load, or cancel loading");return;}
        std::string text;std::vector<world_editor::Creation> data;
        if(storageDir_.empty()||!ReadText(EditorFile(),text)||!world_editor::decode(text,data)||data.size()+editor_.items().size()>world_editor::MaxObjects){Notify("Creation rejected: invalid file, capacity or storage");return;}
        editorLoad_=std::move(data);editorLoadAt_=0;Notify("Creation loading queued; originals are not deleted");
    }
    void StepEditor() {
        if(editorSpawnPose_&&ctx_.nowMs-editorSpawnAt_>15000u){editorSpawnPose_.reset();editorLoad_.clear();Notify("Creation spawn timeout; stopped (confirmed objects retained)");}
        if(editorRayMode_&&!viseCamera_.active){editorRayFaulted_=editorRay_!=0;editorRayMode_=0;}
        if(!Valid(ctx_.ped)){editorLoad_.clear();editorRayMode_=0;return;}
        if(!editorLoad_.empty()&&!editorSpawnPose_&&!watch_.active&&!retry_.active) {
            if(editorLoadAt_>=editorLoad_.size()){editorLoad_.clear();Notify("Creation load complete");}
            else {const auto e=editorLoad_[editorLoadAt_++];if(!EditorQueueSpawn(e.model,e.pose)){editorLoad_.clear();Notify("Creation load stopped; queue/capacity unavailable");}}
        }
    }
    void EditorRayRequest(int mode,ModelKey model=0,bool additive=false) {
        if(editorRayFaulted_||!editorEnabled_||!viseCamera_.active||editorRayMode_){Notify("Enable editor + freecam and wait for any pending pick");return;}
        editorRayMode_=mode;editorRayModel_=model;editorRayAdd_=additive;editorRay_=0;editorRayAt_=ctx_.nowMs;
    }
    // Called exclusively inside the existing same-owner resource camera callback.
    void EditorResourceStep() {
        if(!editorRayMode_)return;
        if(!editorEnabled_||!viseCamera_.active||ctx_.nowMs-editorRayAt_>1000u){editorRayFaulted_=editorRay_!=0;editorRayMode_=0;Notify("Editor pick cancelled/timed out; restart before another allocation");return;}
        if(!EditorNatives({"START_SHAPE_TEST_LOS_PROBE","GET_SHAPE_TEST_RESULT"})){editorRayMode_=0;Notify("Build lacks validated ray selection natives");return;}
        if(!editorRay_) {
            const auto f=vise_bridge::cam_rot_rad_to_forward(viseCamera_.rot);
            const auto start=Add(viseCamera_.pos,Mul(f,1.25f)),end=Add(viseCamera_.pos,Mul(f,editorRange_));
            editorRay_=A::START_SHAPE_TEST_LOS_PROBE(start,end,-1,ctx_.ped,4);
            if(!vise_bridge::call_ok()||!editorRay_){editorRayMode_=0;Notify("Editor ray refused; no repeated allocation");}return;
        }
        int hit=0;alignas(16) Vec3 at{},normal{};Ref entity{};
        const auto result=A::GET_SHAPE_TEST_RESULT(editorRay_,reinterpret_cast<std::uintptr_t>(&hit),reinterpret_cast<std::uintptr_t>(&at),reinterpret_cast<std::uintptr_t>(&normal),reinterpret_cast<std::uintptr_t>(&entity),false);
        if(!vise_bridge::call_ok()){editorRayFaulted_=true;editorRayMode_=0;Notify("Editor ray failed; restart before another allocation");return;}
        if(result==1)return;
        const auto mode=std::exchange(editorRayMode_,0);editorRay_=0;
        if(result!=2||!hit||!vise_bridge::finite_vec3(at)){Notify("No object/surface under the camera reticle");return;}
        if(mode==2) {
            // Defer script-task creation to the normal trainer tick (never yield here).
            world_editor::Pose pose;pose.position=editorSnap_?world_editor::snapped(at,editorGrid_):at;
            if(editorLoad_.empty()&&!editorSpawnPose_) {editorLoad_={{editorRayModel_,pose}};editorLoadAt_=0;}
            return;
        }
        if(!Valid(entity)){Notify("Surface has no editable entity");return;}
        for(const auto& e:editor_.items())if(Same(e.handle,entity)){editor_.select(e.id,editorRayAdd_);Notify("Object selected");return;}
        if(!EditorNatives({"IS_ENTITY_A_MISSION_ENTITY","GET_ENTITY_MODEL"})){Notify("World-object editing unavailable: mission safeguard not bound");return;}
        const auto model=ModelOf(entity);if(!vise_bridge::call_ok())return;
        if(std::none_of(editorCatalog_.begin(),editorCatalog_.end(),[&](const auto& e){return e.first==model;})){Notify("World model not in verified/user object catalog; selection refused");return;}
        auto e=EditorCapture(entity,model,false);
        if(!e){Notify("Selection refused: mission entity, invalid object or unavailable native");return;}
        auto id=editor_.add(*e);if(id)editor_.select(id,editorRayAdd_);
        Notify(id?"Non-mission world object selected; deletion remains disabled":"Editor object limit reached");
    }
    bool EditorEdit(const std::function<world_editor::Pose(const world_editor::Item&)>& transform) {
        for(auto id:editor_.selection()) {
            auto* e=editor_.find(id);if(!e||e->parent)return false;
            auto live=EditorCapture(e->handle,e->model,e->owned);if(!live)return false;
            live->pose.frozen=e->pose.frozen;e->pose=live->pose;
            if(!e->owned && transform(*e).frozen!=e->pose.frozen)return false;
        }
        return editor_.edit(transform,EditorWriter());
    }
    void EditorTransform(Vec3 delta,bool rotate) {
        for(auto id:editor_.selection())if(const auto* e=editor_.find(id);e&&e->parent){Notify("Detach attached children before direct transforms");return;}
        const bool ok=EditorEdit([&](const auto& e){auto p=e.pose;if(rotate)p.rotation=Add(p.rotation,delta);else{p.position=Add(p.position,delta);if(editorSnap_)p.position=world_editor::snapped(p.position,editorGrid_);}return p;});
        EditorReport(ok);
    }
    void RegisterWorldEditor() {
        using C=Category;
        Action(C::Spawn,"editor.catalog","Search objects / place at reticle",{},[](Ctx&,Feature&){});
        Toggle(C::Spawn,"editor.enabled","World editor controls",{},Hold::None,[this](Ctx&,Feature& f){editorEnabled_=f.on;if(!f.on){editorRayFaulted_=editorRayFaulted_||editorRay_!=0;editorRayMode_=0;editorLoad_.clear();}Notify(f.on?"Editor enabled; use freecam and left click to pick":"Editor input released; confirmed objects retained");});
        Toggle(C::Misc,"editor.mouse","Freecam mouse look",{},Hold::None,[](Ctx&,Feature&){});
        Toggle(C::Spawn,"editor.gizmos","Transformation guides",{},Hold::None,[this](Ctx&,Feature& f){editorGizmos_=f.on;});
        Toggle(C::Spawn,"editor.snap","Grid snapping",{},Hold::None,[this](Ctx&,Feature& f){editorSnap_=f.on;});
        Float(C::Spawn,"editor.grid","Grid spacing (m)",{},0.5f,0.1f,10,0.1f,[this](Ctx&,Feature& f){editorGrid_=f.f;});
        Float(C::Spawn,"editor.range","Placement / pick range (m)",{},15,2,100,1,[this](Ctx&,Feature& f){editorRange_=f.f;});
        Int(C::Spawn,"editor.slot","Creation file slot",{},1,1,20,1,[this](Ctx&,Feature& f){editorSlot_=f.i;});
        const std::vector<const char*> needs={"DOES_ENTITY_EXIST","IS_ENTITY_AN_OBJECT","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_ROTATION","SET_ENTITY_COORDS_NO_OFFSET","SET_ENTITY_ROTATION","FREEZE_ENTITY_POSITION","IS_ENTITY_VISIBLE","GET_ENTITY_COLLISION_DISABLED","SET_ENTITY_VISIBLE","SET_ENTITY_COLLISION"};
        auto action=[&](const char* id,const char* name,std::function<void()> fn){auto& f=Action(C::Spawn,id,name,needs,[fn](Ctx&,Feature&){fn();});f.guess=true;};
        auto attachNeeds=needs;attachNeeds.insert(attachNeeds.end(),{"ATTACH_ENTITY_TO_ENTITY","DETACH_ENTITY","GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS"});
        Action(C::Spawn,"editor.attach","Attach children to first selected object",attachNeeds,[this](Ctx&,Feature&){
            if(editor_.faulted()||editor_.selection().size()<2){Notify("Select parent first, then children (Shift+click)");return;}
            auto* parent=editor_.find(editor_.selection().front());if(!parent||!parent->owned||parent->parent||!EditorValid(*parent))return;
            for(std::size_t i=1;i<editor_.selection().size();++i){auto* child=editor_.find(editor_.selection()[i]);if(!child||!child->owned||child->parent||!EditorValid(*child))return;
                const auto pos=A::GET_ENTITY_COORDS(child->handle,true);if(!vise_bridge::call_ok()){editor_.quarantine();return;}
                const auto offset=A::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(parent->handle,pos);if(!vise_bridge::call_ok()||!vise_bridge::finite_vec3(offset)){editor_.quarantine();return;}
                A::FREEZE_ENTITY_POSITION(child->handle,false);if(!vise_bridge::call_ok()){editor_.quarantine();return;}
                A::ATTACH_ENTITY_TO_ENTITY(child->handle,parent->handle,0,offset,V(0,0,0),false,false,child->pose.collision,false,2);
                if(!vise_bridge::call_ok()){editor_.quarantine();return;}child->parent=parent->id;child->pose.frozen=false;
            }
            editor_.clear_history();Notify("Children attached/aligned to parent; transform history cleared");
        }).guess=true;
        Action(C::Spawn,"editor.detach","Detach selected children",attachNeeds,[this](Ctx&,Feature&){
            if(editor_.faulted())return;
            for(auto id:editor_.selection()){auto* e=editor_.find(id);if(!e||!e->owned||!e->parent||!EditorValid(*e))continue;A::DETACH_ENTITY(e->handle,true,e->pose.collision);if(!vise_bridge::call_ok()){editor_.quarantine();return;}e->parent=0;auto live=EditorCapture(e->handle,e->model,true);if(live)e->pose=live->pose;}
            editor_.clear_history();Notify("Detached; creation exports preserve world poses but flatten attachments");
        }).guess=true;
        action("editor.pick","Select object at reticle",[this]{EditorRayRequest(1);});
        action("editor.addpick","Add object at reticle to selection",[this]{EditorRayRequest(1,0,true);});
        action("editor.selectall","Select all owned objects",[this]{editor_.select_owned();Notify("Owned objects selected");});
        action("editor.clear","Clear object selection",[this]{editor_.clear_selection();});
        action("editor.undo","Undo transform / flags",[this]{EditorReport(editor_.undo(EditorWriter()));});
        action("editor.redo","Redo transform / flags",[this]{EditorReport(editor_.redo(EditorWriter()));});
        action("editor.duplicate","Duplicate selected object",[this]{if(editor_.selection().empty())return;const auto* e=editor_.find(editor_.selection().back());if(!e||!EditorValid(*e))return;auto p=e->pose;p.position.x+=editorGrid_;Notify(EditorQueueSpawn(e->model,p)?"Duplicate queued":"Duplicate refused; wait for active spawn");});
        action("editor.save","Save owned creation to slot",[this]{EditorSave();});
        action("editor.load","Load / import creation from slot",[this]{EditorLoad();});
        action("editor.cancel","Cancel creation loading",[this]{editorLoad_.clear();editorRayMode_=0;Notify("Queued loading cancelled; active spawn may still finish");});
        action("editor.freeze","Toggle selection freeze",[this]{EditorReport(EditorEdit([](const auto& e){auto p=e.pose;p.frozen=!p.frozen;return p;}));});
        action("editor.visible","Toggle selection visibility",[this]{EditorReport(EditorEdit([](const auto& e){auto p=e.pose;p.visible=!p.visible;return p;}));});
        action("editor.collision","Toggle selection collision",[this]{EditorReport(EditorEdit([](const auto& e){auto p=e.pose;p.collision=!p.collision;return p;}));});
        struct Axis{const char* id;const char* label;float x,y,z;};
        for(auto a:{Axis{"editor.xp","Selection X+",1,0,0},Axis{"editor.xn","Selection X-",-1,0,0},Axis{"editor.yp","Selection Y+",0,1,0},Axis{"editor.yn","Selection Y-",0,-1,0},Axis{"editor.zp","Selection up",0,0,1},Axis{"editor.zn","Selection down",0,0,-1}})
            action(a.id,a.label,[this,a]{EditorTransform(V(a.x*editorGrid_,a.y*editorGrid_,a.z*editorGrid_),false);});
        for(auto a:{Axis{"editor.pitch","Selection pitch +",1,0,0},Axis{"editor.roll","Selection roll +",0,1,0},Axis{"editor.yaw","Selection yaw +",0,0,1}})
            action(a.id,a.label,[this,a]{const float step=Find("vise.objectangle")->f*kDegToRad;EditorTransform(V(a.x*step,a.y*step,a.z*step),true);});
        editorCatalog_={{0x2C99CD370F6D3C78ULL,"Construction Lift"},{0x0C686280B006F6B0ULL,"World Prop"}};
    }
    void BuildEditorCatalog(shvi::ui::Menu& menu) {
        if(!editorCatalogPage_)return;auto& page=*editorCatalogPage_;page.ClearItems();
        page.SetSearchBar(editorQuery_.empty()?"Type object name or 64-bit model key":editorQuery_);
        std::size_t shown=0;const auto query=SearchKey(editorQuery_);
        for(const auto& [key,name]:editorCatalog_) {
            char hex[24];std::snprintf(hex,sizeof(hex),"%016llX",static_cast<unsigned long long>(key));
            if(!query.empty()&&SearchKey(name).find(query)==std::string::npos&&SearchKey(hex).find(query)==std::string::npos)continue;
            if(shown++>=60)break;
            page.Button(name,[this,key]{EditorRayRequest(2,key);}).Hint(std::string("Place at surface under freecam reticle | ")+hex);
        }
        if(!shown)page.Section("No matching named objects; add names to trainer_objects.txt");
        (void)menu;
    }
public:
    const world_editor::State& EditorState() const {return editor_;}
    void SetObjectCatalog(const std::vector<std::pair<ModelKey,std::string>>& entries) {
        for(const auto& e:entries)if(e.first&&!e.second.empty()&&e.second.size()<=100&&editorCatalog_.size()<2048&&std::none_of(editorCatalog_.begin(),editorCatalog_.end(),[&](const auto& x){return x.first==e.first;}))editorCatalog_.push_back(e);
    }
    void EditorPick(bool additive=false) {EditorRayRequest(1,0,additive);}
    bool EditorControlsActive() const {return editorEnabled_&&viseCamera_.active;}
    void DrawEditor(shvi::ui::Backend& backend) {
        if(!EditorControlsActive()||!editorGizmos_)return;
        shvi::ui::DrawCmd c;c.kind=shvi::ui::DrawCmd::Rect;c.x=0.496f;c.y=0.499f;c.w=0.008f;c.h=0.002f;c.color={80,255,150,240};backend.Draw(c);
        if(editor_.selection().empty()||!exists_("GET_SCREEN_COORD_FROM_WORLD_COORD"))return;
        const auto* e=editor_.find(editor_.selection().back());if(!e)return;
        auto project=[](Vec3 p,float& x,float& y){return A::GET_SCREEN_COORD_FROM_WORLD_COORD(p,reinterpret_cast<std::uintptr_t>(&x),reinterpret_cast<std::uintptr_t>(&y))&&vise_bridge::call_ok()&&std::isfinite(x)&&std::isfinite(y)&&x>=0&&x<=1&&y>=0&&y<=1;};
        float x=0,y=0;if(!project(e->pose.position,x,y))return;
        for(int axis=0;axis<3;++axis){auto p=e->pose.position;if(axis==0)p.x+=1;if(axis==1)p.y+=1;if(axis==2)p.z+=1;float bx=0,by=0;if(!project(p,bx,by))continue;
            for(int step=0;step<=12;++step){const float t=step/12.0f;c.x=x+(bx-x)*t;c.y=y+(by-y)*t;c.w=0.002f;c.h=0.003f;c.color=axis==0?shvi::ui::Color{255,70,70,230}:axis==1?shvi::ui::Color{70,255,100,230}:shvi::ui::Color{70,130,255,230};backend.Draw(c);}}
    }
private:
