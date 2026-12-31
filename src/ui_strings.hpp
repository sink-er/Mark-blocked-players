// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 游戏语言 / 界面文案。
//
// 不依赖 UE4 的 FInternationalization 私有布局，直接读游戏自己的
// Saved/Config/WindowsNoEditor/GameUserSettings.ini 里的 [Internationalization]。
// 语言切换后重启游戏即可生效。文案表见 docs/TRANSLATIONS.md（17 种语言，两边一起改）。
#pragma once

#include "common.hpp"

namespace mbpid
{

struct UiStrings
{
    // 服务器列表行内标签，例如 [已屏蔽玩家]
    std::wstring blocked_tag;
    // ESC 玩家卡片的「主页」按钮
    std::wstring profile_button;
    // ESC 顶栏「上局玩家信息」按钮与弹窗标题
    std::wstring last_match_button;
    std::wstring last_match_title;
    // 弹窗内的房主标签与等级前缀
    std::wstring host_tag;
    std::wstring level_prefix;
    // 四个职业：Scout / Engineer / Driller / Gunner
    std::array<std::wstring, 4> roles;
};

// 当前语言的文案（进程内只解析一次）
auto ui_strings() -> const UiStrings&;

// 更新提示：{latest}/{current} 带前导 v，{url} 为固定发布页地址。
// 文案由游戏当前语言决定，未知语言回退英文。
auto update_available_message(const std::wstring& latest,
                              const std::wstring& current,
                              const std::wstring& url) -> std::wstring;

// 仅调试开关（data/update_debug.txt）存在时使用：最终失败后的聊天提示。
// {error} 是简短的技术摘要，例如 "HTTP 403" 或 "WinHTTP 12002"。
auto update_check_failed_message(const std::wstring& error) -> std::wstring;

} // namespace mbpid
