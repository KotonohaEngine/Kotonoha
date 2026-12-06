// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <N2System/NsxVm.hpp>
#include <N2System/SceneGraph.hpp>
#include <N2System/DialogueSystem.hpp>
#include <N2System/DialogueMarkup.hpp>
#include <algorithm>
#include <cmath>
#include <limits>

namespace N2System {

// Typed NSX adapter for the shared N2 scene and dialogue systems. Unsupported
// builtins fail explicitly; the native renderer is not required by this core.
class NsxGameHost {
public:
  NsxGameHost() {
    vm_.setDispatcher([this](NsxVm &vm,uint8_t id,const auto &args) {
      return dispatch(vm,id,args);
    });
    vm_.setChoiceQuery([this](std::string_view choice) {
      if (std::find(choices_.begin(),choices_.end(),choice)==choices_.end())
        choices_.emplace_back(choice);
      return !selected_.empty() && selected_==choice;
    });
    vm_.setSelectEnd([this] { choices_.clear(); selected_.clear(); });
  }
  NsxGameHost(const NsxGameHost &)=delete;
  NsxGameHost &operator=(const NsxGameHost &)=delete;
  NsxVm &vm() { return vm_; }
  const NsxVm &vm() const { return vm_; }
  SceneGraph &sceneGraph() { return scene_; }
  DialogueSystem &dialogueSystem() { return dialogue_; }
  const std::vector<std::string> &choices() const { return choices_; }
  bool select(std::size_t index) {
    if (index>=choices_.size()) return false;
    selected_=choices_[index]; return true;
  }
  bool boot(NsxVm::Module module,std::string_view name) {
    scene_.clear(); dialogue_=DialogueSystem{};
    choices_.clear(); selected_.clear(); wait_=Wait::None;
    remaining_=-1; elapsed_=0; query_.clear(); cursorX_=cursorY_=0;
    return vm_.boot(std::move(module),name);
  }
  void update(float dt) {
    if (!std::isfinite(dt)||dt<0) return;
    elapsed_+=dt;
    scene_.update(dt); dialogue_.update(dt);
    if (remaining_>=0) {
      remaining_=std::max(0.0f,remaining_-dt);
      if (remaining_==0) {
        if(wait_==Wait::Key && dialogue_.isWaitingForKey()) {
          dialogue_.finishTyping(); dialogue_.advance();
        }
        wait_=Wait::None;
      }
    }
    if (wait_==Wait::Text && !dialogue_.isTyping()) wait_=Wait::None;
    if (wait_==Wait::Move || wait_==Wait::Animation) {
      bool busy=false;
      for (const auto *e:scene_.queryEntities(query_))
        busy |= wait_==Wait::Move ? e->isMoving : e->isAnimating();
      if (!busy) wait_=Wait::None;
    }
  }
  bool advance() {
    if (wait_!=Wait::Key) return false;
    if (dialogue_.isTyping()) { dialogue_.finishTyping(); return true; }
    dialogue_.advance(); wait_=Wait::None; remaining_=-1; return true;
  }
  std::size_t run(std::size_t budget=4096) {
    if (wait_!=Wait::None) return 0;
    return vm_.run(budget);
  }
private:
  enum class Wait { None, Timer, Key, Text, Move, Animation };
  NsxVm vm_;
  SceneGraph scene_;
  DialogueSystem dialogue_;
  std::vector<std::string> choices_;
  std::string selected_,query_;
  Wait wait_=Wait::None;
  float remaining_=-1,elapsed_=0,cursorX_=0,cursorY_=0;
  static float number(const NsxValue &v) {
    auto n=v.asNumber();
    if (!n || !std::isfinite(*n)) throw std::runtime_error("expected finite NSX number");
    return *n;
  }
  static float coordinate(const NsxValue &v,float current) {
    if(v.kind==NsxValueKind::Delta) {
      if(!std::isfinite(v.number+current)) throw std::runtime_error("invalid delta");
      return current+v.number;
    }
    if(v.kind!=NsxValueKind::Number) throw std::runtime_error("unsupported NSX alignment coordinate");
    return number(v);
  }
  static EaseFunction ease(const NsxValue &v) {
    constexpr std::string_view names[]={"_None","Axl1","Axl2","Axl3","Dxl1","Dxl2","Dxl3","AxlAuto","DxlAuto","AxlDxl","DxlAxl"};
    if(v.kind==NsxValueKind::Constant || v.kind==NsxValueKind::String) {
      auto s=v.asString();
      for(std::size_t i=0;i<11;++i) if(nsxNameEqual(s,names[i])) return static_cast<EaseFunction>(i);
      if(nsxNameEqual(s,"None")) return EaseFunction::Linear;
      throw std::runtime_error("unknown NSX easing");
    }
    auto n=number(v);
    if(n<0||n>10||std::trunc(n)!=n) throw std::runtime_error("unknown NSX easing");
    return static_cast<EaseFunction>(static_cast<int>(n));
  }
  static uint32_t color(const NsxValue &v) {
    const auto s=v.asString();
    constexpr std::pair<std::string_view,uint32_t> colors[]={
      {"Black",0xff000000},{"White",0xffffffff},{"Whited",0xffffffff},
      {"Gray",0xff808080},{"Red",0xffff0000},{"Green",0xff00ff00},
      {"Blue",0xff0000ff},{"Yellow",0xffffff00}};
    for(const auto &c:colors) if(nsxNameEqual(s,c.first)) return c.second;
    throw std::runtime_error("unsupported NSX color");
  }
  NsxDispatchResult suspend(Wait w,float ms=-1,std::string query={}) {
    wait_=w; remaining_=ms<0?-1:ms/1000.0f; query_=std::move(query);
    return {{},true,false};
  }
  std::optional<NsxDispatchResult> dispatch(NsxVm &vm,uint8_t id,
                                            const std::vector<NsxValue> &a) {
    if(id>=sizeof(nsxBuiltinNames)/sizeof(*nsxBuiltinNames)) return std::nullopt;
    const auto name=nsxBuiltinNames[id];
    auto count=[&](std::size_t n) {
      if(a.size()!=n) throw std::runtime_error("invalid argument count for "+std::string(name));
    };
    auto str=[&](std::size_t i){return a.at(i).asString();};
    auto num=[&](std::size_t i){return number(a.at(i));};
    auto ref=[&](std::size_t i,float v){
      if(!a.at(i).ref) throw std::runtime_error("NSX output slot expected");
      vm.setSlot(a[i].ref->index,NsxValue::numeric(v),a[i].ref->flag);
    };
    auto result=[](NsxValue v){return NsxDispatchResult{std::move(v),false,false};};
    auto none=NsxDispatchResult{};
    auto create=[&](EntityType type,bool spatial) {
      auto *e=scene_.createEntity(str(0),type);
      if(spatial) {
        e->x=coordinate(a.at(2),0); e->y=coordinate(a.at(3),0);
        scene_.setPriority(e->name,num(1));
      }
      return e;
    };
    if(name=="CreateName"||name=="CreateChoice") {
      count(1); create(name=="CreateName"?EntityType::Container:EntityType::Choice,false);
    } else if(name=="CreateColor") {
      count(7); auto *e=create(EntityType::Color,true);
      e->width=std::max(0.0f,num(4)); e->height=std::max(0.0f,num(5)); e->solidColor=color(a[6]);
    } else if(name=="CreateTexture"||name=="CreateClipTexture") {
      count(name=="CreateTexture"?5:9);
      auto *e=create(EntityType::Sprite,true); e->imagePath=str(a.size()-1);
      if(a.size()==9) {
        e->hasClipRect=true; e->clipX=num(4); e->clipY=num(5);
        e->clipW=e->width=std::max(0.0f,num(6)); e->clipH=e->height=std::max(0.0f,num(7));
      }
    } else if(name=="CreateText") {
      count(7); auto *e=create(EntityType::Text,true);
      e->width=num(4); e->height=num(5); e->text=parseDialogueMarkup(str(6)).text;
    } else if(name=="CreateWindow") {
      count(7); auto *e=create(EntityType::Window,true);
      e->width=num(4); e->height=num(5);
      if(!a[6].asBool().has_value()) throw std::runtime_error("expected window inheritance flag");
    } else if(name=="Delete") {
      count(1); scene_.destroyMatching(str(0));
    } else if(name=="SetAlias") {
      count(2); scene_.setAlias(str(0),str(1));
    } else if(name=="Request") {
      count(2); const auto action=str(1);
      if(nsxNameEqual(action,"PushText")) dialogue_.finishTyping();
      else {
        if(!nsxNameEqual(action,"Enter")&&!nsxNameEqual(action,"Erase")&&
           !nsxNameEqual(action,"Lock")&&!nsxNameEqual(action,"Unlock")&&
           !nsxNameEqual(action,"Smoothing"))
          throw std::runtime_error("unsupported NSX entity request "+action);
        for(auto *e:scene_.queryEntities(str(0))) {
          if(nsxNameEqual(action,"Enter")) e->visible=true;
          else if(nsxNameEqual(action,"Erase")) e->visible=false;
          else if(nsxNameEqual(action,"Lock")) e->locked=true;
          else if(nsxNameEqual(action,"Unlock")) e->locked=false;
          else e->smoothing=true;
        }
      }
    } else if(name=="Move"||name=="Fade"||name=="Zoom"||name=="Rotate") {
      count(name=="Fade"?5:name=="Rotate"?7:6);
      const float ms=std::max(0.0f,num(1));
      const auto easing=ease(a[a.size()-2]);
      const float w=num(a.size()-1);
      for(auto *e:scene_.queryEntities(str(0))) {
        if(name=="Move") scene_.moveEntity(e->name,coordinate(a[2],e->x),coordinate(a[3],e->y),ms,easing);
        else if(name=="Fade") scene_.fadeEntity(e->name,std::clamp(num(2)/1000.0f,0.0f,1.0f),ms,easing);
        else if(name=="Zoom") scene_.zoomEntity(e->name,num(2)/1000.0f,num(3)/1000.0f,ms,easing);
        else {
          if(num(2)!=0||num(3)!=0) throw std::runtime_error("NSX 3D rotation not supported");
          scene_.rotateEntity(e->name,coordinate(a[4],e->angle),ms,easing);
        }
      }
      if(w>0 && ms>0) return suspend(name=="Move"?Wait::Move:Wait::Animation,w==1?ms:w,str(0));
    } else if(name=="WaitMove"||name=="WaitAction") {
      count(name=="WaitMove"?1:2);
      auto w=name=="WaitMove"?Wait::Move:Wait::Animation;
      bool busy=false;
      for(auto *e:scene_.queryEntities(str(0))) busy|=w==Wait::Move?e->isMoving:e->isAnimating();
      if(busy) return suspend(w,a.size()==2&&num(1)>0?num(1):-1,str(0));
    } else if(name=="Wait") {
      count(1); if(num(0)>0) return suspend(Wait::Timer,num(0));
    } else if(name=="WaitKey") {
      if(a.size()>1) throw std::runtime_error("invalid WaitKey arguments");
      dialogue_.setWaitKey(); return suspend(Wait::Key,!a.empty()&&num(0)>0?num(0):-1);
    } else if(name=="WaitText") {
      count(2); if(dialogue_.isTyping()) return suspend(Wait::Text,num(1)>0?num(1):-1);
    } else if(name=="SetTone") {
      count(2); if(!nsxNameEqual(str(1),"Monochrome")) return std::nullopt;
      scene_.setMonochrome(str(0),true);
    } else if(name=="SetShade") {
      count(2); const auto s=str(1);
      if(!nsxNameEqual(s,"Normal")&&!nsxNameEqual(s,"Medium")&&!nsxNameEqual(s,"Heavy")) return std::nullopt;
      scene_.setBoxBlur(str(0),nsxNameEqual(s,"Heavy")?16:nsxNameEqual(s,"Medium")?8:0);
    } else if(name=="Position"||name=="CursorPosition") {
      count(name=="Position"?3:2);
      if(name=="Position") {
        const auto entities=scene_.queryEntities(str(0));
        if(entities.empty()) throw std::runtime_error("NSX Position entity missing");
        ref(1,entities.front()->x); ref(2,entities.front()->y);
      } else { ref(0,cursorX_); ref(1,cursorY_); }
    } else if(name=="MoveCursor") {
      count(2); cursorX_=num(0); cursorY_=num(1);
    } else if(name=="ImageHorizon"||name=="ImageVertical") {
      count(1); const auto entities=scene_.queryEntities(str(0));
      return result(NsxValue::numeric(entities.empty()?0:
        name=="ImageHorizon"?entities.front()->width:entities.front()->height));
    } else if(name=="SetBacklog") {
      count(1); dialogue_.appendBacklog(str(0));
    } else if(name=="ClearBacklog") {
      count(0); dialogue_.clearBacklog();
    } else if(name=="Integer") {
      count(1); return result(NsxValue::numeric(std::trunc(num(0))));
    } else if(name=="String") {
      count(1); return result(NsxValue::string(str(0)));
    } else if(name=="Exit") {
      count(0); return NsxDispatchResult{{},false,true};
    } else {
      return std::nullopt;
    }
    return none;
  }
};
} // namespace N2System
