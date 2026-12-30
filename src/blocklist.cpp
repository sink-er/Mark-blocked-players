// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Steam 屏蔽名单：实时枚举。
#include "blocklist.hpp"

#include <limits>

namespace mbpid
{

namespace
{

using SteamId64 = unsigned long long;
std::unordered_set<SteamId64> g_blocked_ids;
std::mutex g_blocklist_mutex;
std::mutex g_blocklist_refresh_mutex;
bool g_blocklist_logged = false;

// steam_api64.dll 导出的 v017 friends / v021 user 接口。
using SteamFriendsFn        = void* (__cdecl*)();
using SteamUserFn           = void* (__cdecl*)();
using SteamIsRunningFn      = bool  (__cdecl*)();
using SteamGetSteamIDFn     = unsigned long long (__cdecl*)(void*);
using SteamFriendCountFn    = int   (__cdecl*)(void*, int);
using SteamFriendByIndexFn  = unsigned long long (__cdecl*)(void*, int, int);

constexpr int kFriendFlagBlocked = 0x1;
constexpr int kFriendFlagIgnored = 0x200;

auto parse_steam_id(const std::string& text, SteamId64& out) -> bool
{
    if (text.empty() || text.size() > 20) return false;
    SteamId64 value = 0;
    for (const char c : text)
    {
        if (c < '0' || c > '9') return false;
        const SteamId64 digit = static_cast<SteamId64>(c - '0');
        if (value > (std::numeric_limits<SteamId64>::max() - digit) / 10) return false;
        value = value * 10 + digit;
    }
    if (value == 0) return false;
    out = value;
    return true;
}

// 返回 true 表示「成功读到实时列表」（哪怕是空的）；false 表示接口还没就绪。
auto load_live_steam_blocklist(std::unordered_set<SteamId64>& ids) -> bool
{
    static HMODULE steam_module = nullptr;
    static SteamFriendsFn get_friends = nullptr;
    static SteamUserFn get_user = nullptr;
    static SteamIsRunningFn is_running = nullptr;
    static SteamGetSteamIDFn get_steam_id = nullptr;
    static SteamFriendCountFn get_count = nullptr;
    static SteamFriendByIndexFn get_by_index = nullptr;
    static bool resolved = false;
    static auto last_resolve = std::chrono::steady_clock::now() - std::chrono::seconds(5);

    const auto now = std::chrono::steady_clock::now();
    if (!resolved)
    {
        if (std::chrono::duration_cast<std::chrono::seconds>(now - last_resolve).count() < 5) return false;
        last_resolve = now;

        steam_module = GetModuleHandleW(L"steam_api64.dll");
        if (!steam_module) return false;

        get_friends  = reinterpret_cast<SteamFriendsFn>(GetProcAddress(steam_module, "SteamAPI_SteamFriends_v017"));
        get_user     = reinterpret_cast<SteamUserFn>(GetProcAddress(steam_module, "SteamAPI_SteamUser_v021"));
        is_running   = reinterpret_cast<SteamIsRunningFn>(GetProcAddress(steam_module, "SteamAPI_IsSteamRunning"));
        get_steam_id = reinterpret_cast<SteamGetSteamIDFn>(GetProcAddress(steam_module, "SteamAPI_ISteamUser_GetSteamID"));
        get_count    = reinterpret_cast<SteamFriendCountFn>(GetProcAddress(steam_module, "SteamAPI_ISteamFriends_GetFriendCount"));
        get_by_index = reinterpret_cast<SteamFriendByIndexFn>(GetProcAddress(steam_module, "SteamAPI_ISteamFriends_GetFriendByIndex"));
        resolved = get_friends && get_count && get_by_index;
        if (!resolved) return false;
    }

    if (is_running && !is_running()) return false;

    // 确认 SteamAPI 已经初始化（本机 SteamID 非 0），避免在引擎初始化前调用接口。
    if (get_user && get_steam_id)
    {
        void* user = get_user();
        if (!user || get_steam_id(user) == 0) return false;
    }

    void* friends = get_friends();
    if (!friends) return false;

    bool any = false;
    for (const int flags : { kFriendFlagIgnored, kFriendFlagBlocked })
    {
        const int count = get_count(friends, flags);
        if (count < 0) continue;
        any = true;
        for (int i = 0; i < count; ++i)
        {
            const SteamId64 id = get_by_index(friends, i, flags);
            if (id != 0) ids.insert(id);
        }
    }
    return any;
}

auto load_blocklist() -> void
{
    std::unordered_set<SteamId64> ids;
    ids.reserve(256);
    // 接口尚未就绪时名单保持为空；曾成功读取后，偶发失败（Steam 正忙/退出中）
    // 保留上一次实时结果，避免刚屏蔽的两个 ID 短暂消失。
    if (!load_live_steam_blocklist(ids)) return;

    std::lock_guard<std::mutex> lock(g_blocklist_mutex);
    const bool changed = ids != g_blocked_ids;
    g_blocked_ids.swap(ids);
    if (changed || !g_blocklist_logged)
    {
        log(STR("[MBPId] blocklist loaded: {} ids (source=steam)\n"), g_blocked_ids.size());
        g_blocklist_logged = true;
    }
}

} // namespace

auto refresh_blocklist_if_needed() -> void
{
    std::lock_guard<std::mutex> refresh_lock(g_blocklist_refresh_mutex);
    static auto last = std::chrono::steady_clock::now() - std::chrono::seconds(3);
    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::seconds>(now - last).count() < 2) return;
    last = now;
    load_blocklist();
}

auto is_blocked(const std::string& steam_id) -> bool
{
    if (steam_id.empty()) return false;
    SteamId64 id = 0;
    if (!parse_steam_id(steam_id, id)) return false;
    std::lock_guard<std::mutex> lock(g_blocklist_mutex);
    return g_blocked_ids.find(id) != g_blocked_ids.end();
}

auto blocked_count() -> std::size_t
{
    std::lock_guard<std::mutex> lock(g_blocklist_mutex);
    return g_blocked_ids.size();
}

auto local_steam_id() -> std::string
{
    static std::mutex mutex;
    static std::string cached;
    std::lock_guard<std::mutex> lock(mutex);
    if (!cached.empty()) return cached;

    HMODULE steam_module = GetModuleHandleW(L"steam_api64.dll");
    if (!steam_module) return {};
    auto get_user = reinterpret_cast<SteamUserFn>(GetProcAddress(steam_module, "SteamAPI_SteamUser_v021"));
    auto get_steam_id = reinterpret_cast<SteamGetSteamIDFn>(GetProcAddress(steam_module, "SteamAPI_ISteamUser_GetSteamID"));
    if (!get_user || !get_steam_id) return {};
    void* user = get_user();
    if (!user) return {};
    const unsigned long long id = get_steam_id(user);
    if (id == 0) return {};
    cached = std::to_string(id);
    return cached;
}

} // namespace mbpid
