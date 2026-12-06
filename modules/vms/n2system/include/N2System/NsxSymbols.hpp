// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
namespace N2System {
// Wire IDs follow the pinned NitroSharp rebuild BuiltInFunction and BuiltInConstant enums.
inline constexpr std::string_view nsxBuiltinNames[] = {"Request","SetAlias","Delete","CreateProcess","CreateName","Wait","WaitKey","LoadImage","LoadColor","CreateColor","CreateTexture","CreateClipTexture","CreateMask","CreateWindow","CreateChoice","CreateText","LoadFont","LoadText","SetFont","WaitText","CreateCube","SetFov","CreateMovie","WaitPlay","Fade","Move","Zoom","Rotate","MoveCube","BezierMove","DrawTransition","WaitMove","WaitAction","Shake","SetBlur","CreateEffect","SetTone","SetShade","Draw","SetVertex","CreateSound","SetVolume","SetLoop","SetLoopPoint","DurationTime","PassageTime","RemainTime","ImageHorizon","ImageVertical","Random","SoundAmplitude","Platform","ModuleFileName","String","Time","Integer","DateTime","CursorPosition","Position","SetNextFocus","MoveCursor","LoadFile","UnloadFile","Save","Load","ExistSave","ClearScore","Reset","DeleteSaveFile","MountSavedata","AvailableFile","Escape","CreateBacklog","SetBacklog","EnableBacklog","ClearBacklog","CreateScrollbar","SetScrollbar","ScrollbarValue","SetScrollSpeed","SetFrequency","SetPan","SetStream","Exit","XBOX360_LockVideo","XBOX360_Presence","XBOX360_AwardGameIcon","XBOX360_Achieved","XBOX360_IsAchieved","XBOX360_InitUser","XBOX360_IsSignin","XBOX360_CheckStorage","XBOX360_SelectStorage","XBOX360_ExistContent","XBOX360_StorageSize","XBOX360_UserIndex","XBOX360_PadTrigger","XBOX360_CurrentStorage","log","assert","assert_eq","fail","fail_msg"};
inline constexpr std::string_view nsxConstantNames[] = {u8"_None",u8"Center",u8"Middle",u8"InLeft",u8"OnLeft",u8"OutLeft",u8"Left",u8"InTop",u8"OnTop",u8"OutTop",u8"Top",u8"InRight",u8"OnRight",u8"OutRight",u8"Right",u8"InBottom",u8"OnBottom",u8"OutBottom",u8"Bottom",u8"Up",u8"Down",u8"LeftUp",u8"RightUp",u8"LeftDown",u8"RightDown",u8"LightDown",u8"Around",u8"None",u8"Black",u8"White",u8"Whited",u8"Gray",u8"Red",u8"Green",u8"Blue",u8"Yellow",u8"Axl1",u8"Axl2",u8"Axl3",u8"Dxl1",u8"Dxl2",u8"Dxl3",u8"AxlAuto",u8"DxlAuto",u8"AxlDxl",u8"DxlAxl",u8"Lock",u8"Unlock",u8"Disused",u8"Erase",u8"Enter",u8"Start",u8"Stop",u8"Pause",u8"Resume",u8"AddRender",u8"SubRender",u8"MulRender",u8"Smoothing",u8"Play",u8"PushText",u8"NoLog",u8"NoIcon",u8"CompulsorySuspend",u8"EntrustSuspend",u8"Hideable",u8"SCREEN",u8"Video",u8"Auto",u8"Inherit",u8"Normal",u8"Medium",u8"Heavy",u8"Monochrome",u8"Vertical",u8"Horizon",u8"BGM",u8"SE",u8"Voice",u8"Local",u8"Global",u8"Xxx",u8"ナイトハルト",u8"梨深",u8"星来",u8"波多野",u8"美愛",u8"優愛",u8"あやせ",u8"拓巳",u8"諏訪",u8"将軍",u8"男",u8"葉月",u8"太田",u8"セナ",u8"七海",u8"女子Ａ",u8"女子Ｂ",u8"女子Ｃ",u8"女子Ｄ",u8"女子Ｅ",u8"美菜子",u8"若い女Ａ",u8"若い男Ａ",u8"若い男Ｂ",u8"男子高校生Ａ",u8"男子高校生Ｂ",u8"女子高生Ａ",u8"女子高生Ｂ",u8"キャスターＡ",u8"ケータイアナウンス"};
inline bool nsxNameEqual(std::string_view a,std::string_view b) {
  if (a.size()!=b.size()) return false;
  auto lower=[](char c){return c>='A'&&c<='Z'?char(c-'A'+'a'):c;};
  for(std::size_t i=0;i<a.size();++i) if(lower(a[i])!=lower(b[i])) return false;
  return true;
}
inline std::optional<uint8_t> nsxBuiltinId(std::string_view name) {
  for(std::size_t i=0;i<sizeof(nsxBuiltinNames)/sizeof(*nsxBuiltinNames);++i)
    if(nsxNameEqual(name,nsxBuiltinNames[i])) return static_cast<uint8_t>(i);
  return std::nullopt;
}
inline std::optional<uint8_t> nsxConstantId(std::string_view name) {
  for(std::size_t i=0;i<sizeof(nsxConstantNames)/sizeof(*nsxConstantNames);++i)
    if(nsxNameEqual(name,nsxConstantNames[i])) return static_cast<uint8_t>(i);
  return std::nullopt;
}
inline std::string_view nsxConstantName(uint8_t id) {
  return id<sizeof(nsxConstantNames)/sizeof(*nsxConstantNames)?nsxConstantNames[id]:std::string_view{};
}
} // namespace N2System
