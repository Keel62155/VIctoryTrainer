// SPDX-License-Identifier: GPL-3.0-or-later
#include "../samples/trainer/world_editor.hpp"
#include <cstdio>
#include <limits>
using namespace trainer::world_editor;
static int failures=0,checks=0;
#define CHECK(x) do {++checks;if(!(x)){++failures;std::printf("FAIL %d: %s\n",__LINE__,#x);}}while(0)
static Item item(unsigned n) { Item e;e.model=0xf123456789abcdefULL;e.handle={n,9};return e; }
int main() {
    State s;CHECK(s.add(item(0))!=0); // high half still identifies a valid handle; test null explicitly below
    // Ref is 128-bit: low zero with high nonzero IS valid.
    if(!s.items().empty())s.forget(s.items().front().id);
    auto empty=item(1);empty.handle={};CHECK(s.add(empty)==0);
    auto id=s.add(item(1));CHECK(id&&s.select(id));CHECK(!s.add(item(1)));
    CHECK(!s.select(9999));int calls=0;
    auto apply=[&](const Item&,const Pose&){++calls;return true;};
    CHECK(s.edit([](const Item& e){auto p=e.pose;p.position.x=4;return p;},apply));
    CHECK(s.find(id)->pose.position.x==4&&s.undo_count()==1);
    CHECK(s.undo(apply)&&s.find(id)->pose.position.x==0&&s.redo_count()==1);
    CHECK(s.redo(apply)&&s.find(id)->pose.position.x==4);
    CHECK(s.undo(apply));CHECK(s.edit([](const Item& e){return e.pose;},apply));CHECK(!s.redo(apply));
    for(unsigned n=0;n<MaxHistory*2;++n)CHECK(s.edit([](const Item& e){auto p=e.pose;p.position.y+=1;return p;},apply));
    CHECK(s.undo_count()==MaxHistory);
    auto bad=[](const Item& e){auto p=e.pose;p.position.x=std::numeric_limits<float>::infinity();return p;};
    const auto before=calls;CHECK(!s.edit(bad,apply)&&calls==before&&!s.faulted());
    CHECK(!s.edit([](const Item& e){return e.pose;},[](const Item&,const Pose&){return false;}));
    CHECK(s.faulted());CHECK(!s.undo(apply)&&calls==before);
    State many;for(unsigned n=1;n<=MaxObjects;++n)CHECK(many.add(item(n))!=0);
    CHECK(!many.add(item(999)));many.select_owned();CHECK(many.selection().size()==MaxObjects);
    int writes=0;CHECK(!many.edit([](const Item& e){return e.pose;},[&](const Item&,const Pose&){return ++writes<2;}));
    CHECK(writes==2&&many.faulted());CHECK(!many.redo(apply));
    State stale;id=stale.add(item(12));stale.select(id);CHECK(stale.edit([](const Item& e){return e.pose;},apply));stale.forget(id);
    CHECK(stale.selection().empty()&&stale.undo_count()==0&&!stale.undo(apply));
    std::vector<Creation> objects{{0xfedcba9876543210ULL,{}}},decoded;
    objects[0].pose.position={-123.125f,200,4,0};objects[0].pose.visible=false;
    auto text=encode(objects);CHECK(decode(text,decoded));CHECK(decoded.size()==1&&decoded[0].model==objects[0].model);
    CHECK(decoded[0].pose.position.x==-123.125f&&!decoded[0].pose.visible);
    const auto count=decoded.size();
    for(const auto& malformed:{"", "VICTORY_CREATION 2\n0\n", "VICTORY_CREATION 1\n257\n", "VICTORY_CREATION 1\n-1\n", "VICTORY_CREATION 1\n1\n0 0 0 0 0 0 0 1 1 1\n", "VICTORY_CREATION 1\n1\n1 nan 0 0 0 0 0 1 1 1\n", "VICTORY_CREATION 1\n1\n1 0 0 0 0 0 0 2 1 1\n", "VICTORY_CREATION 1\n0\nexecute anything"}) {
        CHECK(!decode(malformed,decoded));CHECK(decoded.size()==count);
    }
    CHECK(!decode(std::string(MaxFileBytes+1,'x'),decoded));
    CHECK(safe_name("My_creation-1")&&!safe_name("../save")&&!safe_name("a/b")&&!safe_name("C:\\a")&&!safe_name(""));
    CHECK(snap(1.24f,0.5f)==1.0f&&snap(-1.24f,0.5f)==-1.0f);
    CHECK(ray_distance({0,0,0,0},{0,1,0,0},{0,10,0,0},20)==0);
    CHECK(ray_distance({0,0,0,0},{0,1,0,0},{0,-1,0,0},20)<0);
    std::printf("world editor: %d checks, %d failed\n",checks,failures);return failures?1:0;
}
