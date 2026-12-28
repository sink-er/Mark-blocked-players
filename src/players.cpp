// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 玩家档案：PlayerState 导出 + 玩家名反查 SteamID64。
#include "players.hpp"

#include <fstream>

namespace mbpid
{

namespace
{

// 玩家名（小写、trim） -> SteamID64；同名不同 ID 时标记 ambiguous，红名逻辑不会用它。
struct PlayerNameId
{
    std::string id;
    bool ambiguous = false;
};

std::unordered_map<std::string, PlayerNameId> g_player_name_to_id;
std::mutex g_player_name_map_mutex;

} // namespace

auto dump_players() -> void
{
    std::vector<UObject*> states;
    UObjectGlobals::FindAllOf(STR("PlayerState"), states);

    std::string out;
    std::unordered_map<std::string, PlayerNameId> name_map;
    int with_id = 0;
    std::unordered_set<std::string> seen;

    for (UObject* ps : states)
    {
        if (!ps) continue;

        std::string name = trim_ascii(export_property(ps, STR("PlayerNamePrivate")));
        if (name.empty()) name = trim_ascii(export_property(ps, STR("PlayerName")));

        std::string uid = trim_ascii(export_property(ps, STR("UniqueId")));
        if (uid.empty()) continue;

        if (!seen.insert(uid).second) continue;
        ++with_id;

        if (!name.empty())
        {
            const std::string key = lower_ascii(name);
            auto it = name_map.find(key);
            if (it == name_map.end())
            {
                name_map[key] = { uid, false };
            }
            else if (it->second.id != uid)
            {
                it->second.ambiguous = true;
            }
        }
        out += uid + "\t" + name + "\n";
    }

    static int last_logged_states = -1;
    static int last_logged_with_id = -1;
    auto log_counts_if_changed = [&]() {
        const int state_count = static_cast<int>(states.size());
        if (state_count == last_logged_states && with_id == last_logged_with_id) return;
        last_logged_states = state_count;
        last_logged_with_id = with_id;
        log(STR("[MBPId] PlayerStates={} uniqueWithId={}\n"), states.size(), with_id);
    };

    if (with_id == 0)
    {
        log_counts_if_changed();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(g_player_name_map_mutex);
        g_player_name_to_id.swap(name_map);
    }

    const std::wstring final_path = data_file(L"players.txt");
    static std::string last_written;
    static bool have_written = false;
    std::error_code exists_ec;
    if (have_written && out == last_written && std::filesystem::exists(final_path, exists_ec))
    {
        log_counts_if_changed();
        return;
    }

    const std::wstring tmp = data_file(L"players.tmp");
    bool write_ok = false;
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (f.is_open())
        {
            f.write(out.c_str(), static_cast<std::streamsize>(out.size()));
            f.close();
            write_ok = f.good();
        }
    }
    if (write_ok)
    {
        // 原子替换，避免先删旧文件后改名失败造成诊断文件丢失。
        write_ok = MoveFileExW(tmp.c_str(), final_path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    if (write_ok)
    {
        last_written = out;
        have_written = true;
    }
    else
    {
        std::error_code remove_ec;
        std::filesystem::remove(tmp, remove_ec);
    }

    log_counts_if_changed();
}

auto get_steam_id_by_player_name(const std::string& name) -> std::string
{
    const std::string key = lower_ascii(trim_ascii(name));
    if (key.empty()) return {};
    std::lock_guard<std::mutex> lock(g_player_name_map_mutex);
    auto it = g_player_name_to_id.find(key);
    if (it == g_player_name_to_id.end() || it->second.ambiguous) return {};
    return it->second.id;
}

auto get_player_state_steam_id(UObject* player_state) -> std::string
{
    if (!player_state) return {};
    return trim_ascii(export_property(player_state, STR("UniqueId")));
}

auto get_widget_own_player_state(UObject* widget) -> UObject*
{
    widget = as_live_object(widget);
    if (!widget) return nullptr;
    FProperty* prop = widget->GetPropertyByNameInChain(STR("PlayerState"));
    if (!prop) return nullptr;

    const std::string cpp_type = fstring_to_utf8(prop->GetCPPType());
    if (cpp_type.find("Weak") != std::string::npos || cpp_type.find("Soft") != std::string::npos) return nullptr;

    UObject** value = prop->ContainerPtrToValuePtr<UObject*>(widget);
    return value ? as_live_object(*value) : nullptr;
}

} // namespace mbpid
