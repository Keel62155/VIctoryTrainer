// SPDX-License-Identifier: GPL-3.0-or-later
// Bounded editor state and portable creation format. No game memory or handles in files.
#pragma once
#include <shvi/natives_full.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace trainer::world_editor {
using Vec = shvi::nativedb::Vec3;
using Ref = shvi_entity_ref;
inline constexpr std::size_t MaxObjects=256, MaxHistory=64, MaxFileBytes=256*1024;
inline bool finite(Vec v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
inline bool bounded(Vec v,float limit) { return finite(v)&&std::abs(v.x)<=limit&&std::abs(v.y)<=limit&&std::abs(v.z)<=limit; }
inline bool same(Ref a,Ref b) { return a.lo==b.lo&&a.hi==b.hi; }
struct Pose { Vec position{},rotation{}; bool frozen=true,visible=true,collision=true; };
inline bool valid(const Pose& p) { return bounded(p.position,100000.0f)&&bounded(p.rotation,1000.0f); }
struct Item { std::uint32_t id=0; std::uint64_t model=0; Ref handle{}; Pose pose{}; bool owned=true; std::uint32_t parent=0; };
struct Edit { std::uint32_t id=0; Pose before{},after{}; };
using Command=std::vector<Edit>;
inline float snap(float v,float grid) { return std::isfinite(v)&&std::isfinite(grid)&&grid>0 ? std::round(v/grid)*grid : v; }
inline Vec snapped(Vec v,float grid) { v.x=snap(v.x,grid);v.y=snap(v.y,grid);v.z=snap(v.z,grid);return v; }

class State {
    std::vector<Item> items_;
    std::vector<std::uint32_t> selection_;
    std::vector<Command> undo_,redo_;
    std::uint32_t next_=1;
    bool faulted_=false;
public:
    using Apply=std::function<bool(const Item&,const Pose&)>;
    const auto& items() const { return items_; }
    const auto& selection() const { return selection_; }
    std::size_t undo_count() const { return undo_.size(); }
    std::size_t redo_count() const { return redo_.size(); }
    bool faulted() const { return faulted_; }
    void clear_history() {undo_.clear();redo_.clear();}
    void quarantine() {faulted_=true;}
    Item* find(std::uint32_t id) { auto i=std::find_if(items_.begin(),items_.end(),[&](const auto& x){return x.id==id;});return i==items_.end()?nullptr:&*i; }
    const Item* find(std::uint32_t id) const { return const_cast<State*>(this)->find(id); }
    std::uint32_t add(Item item) {
        if(items_.size()>=MaxObjects || !item.model || !(item.handle.lo||item.handle.hi) || !valid(item.pose)) return 0;
        if(std::any_of(items_.begin(),items_.end(),[&](const auto& x){return same(x.handle,item.handle);})) return 0;
        item.id=next_++; items_.push_back(item);return item.id;
    }
    bool select(std::uint32_t id,bool additive=false) {
        if(!find(id)) return false;
        if(!additive) selection_.clear();
        if(std::find(selection_.begin(),selection_.end(),id)==selection_.end()) selection_.push_back(id);
        return true;
    }
    void select_owned() { selection_.clear();for(const auto& e:items_) if(e.owned)selection_.push_back(e.id); }
    void clear_selection() { selection_.clear(); }
    void forget(std::uint32_t id) {
        std::erase_if(items_,[&](const auto& e){return e.id==id;});std::erase(selection_,id);
        auto invalid=[&](const Command& c){return std::any_of(c.begin(),c.end(),[&](const auto& e){return e.id==id;});};
        std::erase_if(undo_,invalid);std::erase_if(redo_,invalid);
    }
    // Failure is sticky. Never roll back blindly after a native fault: it could
    // fault again or mutate a recycled handle. Report possible partial edits instead.
    bool run(const Command& command,const Apply& apply,bool backwards=false) {
        if(faulted_ || command.empty() || command.size()>MaxObjects) return false;
        std::set<std::uint32_t> seen;
        for(const auto& e:command) if(!find(e.id)||!valid(e.before)||!valid(e.after)||!seen.insert(e.id).second) return false;
        for(const auto& e:command) {
            auto* item=find(e.id);const auto& pose=backwards?e.before:e.after;
            if(!apply(*item,pose)) { faulted_=true;return false; }
            item->pose=pose;
        }
        return true;
    }
    bool edit(const std::function<Pose(const Item&)>& transform,const Apply& apply) {
        Command command;
        for(auto id:selection_) if(const auto* item=find(id)) command.push_back({id,item->pose,transform(*item)});
        if(!run(command,apply)) return false;
        if(undo_.size()==MaxHistory) undo_.erase(undo_.begin());
        undo_.push_back(std::move(command));redo_.clear();return true;
    }
    bool undo(const Apply& apply) {
        if(undo_.empty()||!run(undo_.back(),apply,true))return false;
        redo_.push_back(std::move(undo_.back()));undo_.pop_back();return true;
    }
    bool redo(const Apply& apply) {
        if(redo_.empty()||!run(redo_.back(),apply))return false;
        undo_.push_back(std::move(redo_.back()));redo_.pop_back();return true;
    }
};

// Versioned, locale-independent text. Model keys are 64-bit. Never persist live
// entity handles, pointers, native hashes to execute, paths or script instructions.
struct Creation { std::uint64_t model=0; Pose pose{}; };
inline std::string encode(const std::vector<Creation>& objects) {
    if(objects.size()>MaxObjects) return {};
    std::ostringstream s;s.imbue(std::locale::classic());s<<"VICTORY_CREATION 1\n"<<objects.size()<<'\n'<<std::setprecision(9);
    for(const auto& e:objects) {
        if(!e.model||!valid(e.pose))return {};
        const auto& p=e.pose;
        s<<std::hex<<e.model<<std::dec<<' '<<p.position.x<<' '<<p.position.y<<' '<<p.position.z<<' '
         <<p.rotation.x<<' '<<p.rotation.y<<' '<<p.rotation.z<<' '<<p.frozen<<' '<<p.visible<<' '<<p.collision<<'\n';
    }
    return s.str();
}
inline bool decode(const std::string& text,std::vector<Creation>& result) {
    if(text.size()>MaxFileBytes)return false;
    std::istringstream s(text);s.imbue(std::locale::classic());std::string magic;unsigned version=0;std::size_t count=0;
    if(!(s>>magic>>version>>count)||magic!="VICTORY_CREATION"||version!=1||count>MaxObjects)return false;
    std::vector<Creation> temp;temp.reserve(count);
    for(std::size_t i=0;i<count;++i) {
        Creation e;int freeze,visible,collision;
        if(!(s>>std::hex>>e.model>>std::dec>>e.pose.position.x>>e.pose.position.y>>e.pose.position.z
             >>e.pose.rotation.x>>e.pose.rotation.y>>e.pose.rotation.z>>freeze>>visible>>collision))return false;
        if(!e.model||!valid(e.pose)||freeze<0||freeze>1||visible<0||visible>1||collision<0||collision>1)return false;
        e.pose.frozen=freeze!=0;e.pose.visible=visible!=0;e.pose.collision=collision!=0;temp.push_back(e);
    }
    s>>std::ws;if(!s.eof())return false;
    result=std::move(temp);return true;
}
inline bool safe_name(const std::string& name) {
    return !name.empty()&&name.size()<=40&&std::all_of(name.begin(),name.end(),[](unsigned char c){
        return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';
    });
}
// Ray distance is used only on demand, not a background world scan.
inline float ray_distance(Vec origin,Vec forward,Vec point,float range) {
    const Vec d{point.x-origin.x,point.y-origin.y,point.z-origin.z,0};
    const float along=d.x*forward.x+d.y*forward.y+d.z*forward.z;
    if(!finite(origin)||!finite(forward)||!finite(point)||along<0||along>range)return -1;
    const float x=d.x-forward.x*along,y=d.y-forward.y*along,z=d.z-forward.z*along;
    return x*x+y*y+z*z;
}
} // namespace trainer::world_editor
