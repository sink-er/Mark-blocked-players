// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 更新检查：进入空间站后，每 24 小时最多检查一轮 GitHub 最新正式版。
// 有更高版本时通过本机聊天消息提示；不自动下载/安装。
#pragma once

namespace mbpid
{

// 游戏线程：在 MBPIdMod 构造时调用一次，重置进程内状态。
auto update_check_init() -> void;
// 游戏线程：由 200ms 的 EngineTick 更新调用。内部自己做 5Hz 空间站状态检测。
auto update_check_pump() -> void;
// 卸载 mod 时调用：通知并等待后台检查线程结束。
auto update_check_shutdown() -> void;

// 供实现与（如需要）测试使用。
inline constexpr wchar_t kUpdateReleasePageUrl[] =
    L"https://github.com/sink-er/Mark-blocked-players/releases/latest";
inline constexpr wchar_t kUpdateApiHost[] = L"api.github.com";
inline constexpr wchar_t kUpdateApiPath[] = L"/repos/sink-er/Mark-blocked-players/releases/latest";

} // namespace mbpid
