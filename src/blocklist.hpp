// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Steam 屏蔽名单（SteamID64 集合）。
//
// 实时读 Steamworks：游戏进程已经初始化 SteamAPI，steam_api64.dll 也导出
// v017 的 friends 接口，直接枚举 k_EFriendFlagIgnored(0x200) / k_EFriendFlagBlocked(0x1)。
//
// 刷新策略：每 2 秒最多一次；接口暂时不可用（未就绪、正忙或退出中）时保留上一次
// 成功读到的结果，避免刚屏蔽的 ID 短暂消失；尚未成功读取过时名单为空。
#pragma once

#include "common.hpp"

namespace mbpid
{

// 按需刷新（上限 2 秒一次）；扫描前调用即可。
auto refresh_blocklist_if_needed() -> void;
// 查询单个 ID 是否在名单里。空字符串恒为 false。
auto is_blocked(const std::string& steam_id) -> bool;
auto blocked_count() -> std::size_t;
// 当前登录的本地 SteamID64；Steam 未就绪时返回空（不会缓存失败结果）。
auto local_steam_id() -> std::string;

} // namespace mbpid
