// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 「上局玩家信息」：记录最近一局任务里出现过的玩家，并在 ESC 菜单中提供入口与弹窗。
//
// 数据只在游戏线程更新：
//   · 任务进行中按任务 PlayerState 类（如 BP_PlayerState_C）累积本局见过的玩家，按 SteamID 去重。
//     IsInMission 只作补充；实测任务中的 BP_PlayerState_C 可能没有置位该布尔值。
//   · 本局结束、主动退出或被踢时，任务 PlayerState 消失或出现空间站/标题界面的局外 PlayerState，
//     立即用本局名单覆盖上一局名单；新一局开始不会清空上一局。
//   · 上一局持久化到 data/last_match_saved.txt；任务中持续写 live 快照，意外退出/被踢后下次启动
//     会把 live 提升为上一局。只有从未记录过任何一局时，窗口才回退显示当前本人信息。
//   · 角色取 SelectedCharacter 的蓝图类名（Scout=BP_NavigatorCharacter，Engineer/Driller/Gunner 同名）；
//   · 账号等级取 SaveGameStateComponent.PlayerProgress.PlayerRank；
//   · 房主标记取 PlayerState.bIsServer。
//   · 弹窗每次打开时重新按当前屏蔽名单着色，不做缓存。
#pragma once

#include "common.hpp"

namespace mbpid
{

struct LastMatchPlayer
{
    std::string steam_id;
    std::string name;
    int role = -1;       // 0 Scout / 1 Engineer / 2 Driller / 3 Gunner / -1 unknown
    int account_level = 0;
    bool is_host = false;
};

// 进程启动时调用一次：清理上次运行的诊断输出，并恢复已保存的上一局名单。
auto last_match_init() -> void;
// 游戏线程每 200ms 调一次：更新名单；ESC 菜单出现时挂按钮；维护弹窗。
auto last_match_pump() -> void;

} // namespace mbpid
