// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// ESC/Tab 玩家列表「主页」按钮 —— 按钮/URL 公共工具（原 profile_legacy 模块）。
//
// 旧版轮询实现已清理；这里保留的 create_profile_button / set_profile_button_text /
// launch_url 由现行事件驱动实现 card_panel.cpp 复用，仍属于生产代码。
#pragma once

#include "common.hpp"

namespace mbpid
{

// 取本地玩家控制器：WidgetBlueprintLibrary::Create 需要有效的 OwningPlayer。
auto mbp_local_player_controller(UObject* world_context) -> UObject*;
// UMG 蓝图工厂：按类创建一个新控件（OwningPlayer 走 GetOwningPlayer → 本地 PC 兜底）。
auto create_profile_button(UObject* entry, UClass* button_class) -> UObject*;
// 写 Basic_ButtonCutCorner 的按钮文字（先写 ButtonText，再调 SetButtonText / Update Look）。
auto set_profile_button_text(UObject* button, UClass* button_class) -> void;
// 通用切角按钮文案：由按钮蓝图自己的 SetButtonText / Update Look 刷新显示。
auto set_cutcorner_button_text(UObject* button, UClass* button_class, const std::wstring& label) -> void;
// 打开 Steam 游戏内叠加资料页；接口不可用时返回 false，由调用方回退浏览器。
auto open_steam_profile_overlay(const std::string& steam_id) -> bool;
// 用 KismetSystemLibrary:LaunchURL 打开浏览器。
auto launch_url(const std::string& url) -> void;

} // namespace mbpid
