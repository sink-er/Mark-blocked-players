// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 按钮 / URL 公共工具 + UMG 反射小工具 + 切角按钮点击分发（原 profile_legacy 模块）。
//
// 模块名里不再有 "legacy"：旧轮询实现早已清理，这里承载 card_panel 与 last_match
// 共用的现行工具，避免两套近似实现继续分叉。
#pragma once

#include "common.hpp"

namespace mbpid
{

// 取本地玩家控制器：WidgetBlueprintLibrary::Create 需要有效的 OwningPlayer。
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

// ---------- 共用 UMG 反射工具 ----------
auto call_umg_floats(UObject* obj, const TCHAR* fn_path, const TCHAR* param,
                     const float* values, int count) -> bool;
auto sizebox_call(UObject* sizer, const TCHAR* func, const TCHAR* param, float value) -> bool;
auto set_button_font_size(UObject* button, UClass* button_class, int font_size) -> void;
auto update_button_look(UObject* button, UClass* button_class) -> bool;
auto set_slot_padding(UObject* widget, float left, float top, float right, float bottom) -> void;
// 把 child 加入 CanvasPanel 并设置 AutoSize/ZOrder，返回 UCanvasPanelSlot；布局由调用方设置。
auto add_widget_to_canvas(UObject* canvas, UObject* child, int32 z_order) -> UObject*;
auto set_canvas_slot_layout(UObject* slot, const float anchors[4],
                            const float alignment[2], const float position[2]) -> void;
// 用 UMG RenderTransform.Translation 平移控件（只移动绘制与命中区域，不重排容器）。
auto apply_widget_translation(UObject* widget, float x, float y) -> bool;
auto remove_widget_from_parent(UObject* widget) -> void;

// ---------- 切角按钮点击 hook（只注册一次，分发给各模块） ----------
using BasicButtonClickHandler = void (*)(UObject*);
auto register_basic_button_click_handler(BasicButtonClickHandler handler) -> void;
auto ensure_basic_button_click_hooks() -> bool;

} // namespace mbpid
