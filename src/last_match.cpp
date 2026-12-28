// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 「上局玩家信息」：上一局名单记录 + ESC 菜单入口按钮 + 玩家列表弹窗。
#include "last_match.hpp"

#include "blocklist.hpp"
#include "card_panel.hpp"
#include "profile_common.hpp"
#include "ui_strings.hpp"

#include <algorithm>
#include <fstream>

namespace mbpid
{

namespace
{

const TCHAR* kBasicButtonClass = STR("/Game/UI/Art/WidgetParts/Basic_ButtonCutCorner.Basic_ButtonCutCorner_C");

std::mutex g_roster_mutex;
std::vector<LastMatchPlayer> g_current_match;
std::vector<LastMatchPlayer> g_last_match;
bool g_in_mission = false;

std::mutex g_ui_mutex;
FWeakObjectPtr g_menu;
FWeakObjectPtr g_top_button;
FWeakObjectPtr g_window;
FWeakObjectPtr g_close_button;
struct ProfileButtonLink
{
    FWeakObjectPtr button;
    std::string steam_id;
};
std::unordered_map<UObject*, ProfileButtonLink> g_profile_buttons;
bool g_window_open = false;

std::mutex g_action_mutex;
enum class PendingAction { None, Open, Close, Profile };
PendingAction g_pending_action = PendingAction::None;
std::string g_pending_profile_id;

std::mutex g_diag_mutex;
std::unordered_set<std::string> g_diag_seen;

auto diag(const std::string& text) -> void
{
    std::lock_guard<std::mutex> lock(g_diag_mutex);
    std::ofstream out(data_file(L"last_match.txt"), std::ios::binary | std::ios::app);
    if (out.is_open()) out << text << "\n";
}

auto diag_once(const std::string& text) -> void
{
    {
        std::lock_guard<std::mutex> lock(g_diag_mutex);
        if (!g_diag_seen.insert(text).second) return;
    }
    diag(text);
}

auto write_roster_diag(const std::vector<LastMatchPlayer>& roster) -> void
{
    std::lock_guard<std::mutex> lock(g_diag_mutex);
    // Append: truncating here used to wipe the state/match-transition diagnostics
    // collected earlier in the same session right when a match was finalized.
    std::ofstream out(data_file(L"last_match.txt"), std::ios::binary | std::ios::app);
    if (!out.is_open()) return;
    out << "# MBPId last match roster (" << roster.size() << ")\n";
    refresh_blocklist_if_needed();
    for (const auto& p : roster)
    {
        out << (p.is_host ? "HOST" : "-") << "\t" << p.name << "\t" << p.steam_id
            << "\trole=" << p.role << "\trank=" << p.account_level
            << "\tblocked=" << (is_blocked(p.steam_id) ? "1" : "0") << "\n";
    }
}

// ---------------- 持久化：仅保留最近一局 ----------------

const wchar_t* kLastMatchSavedFile = L"last_match_saved.txt";
const wchar_t* kLastMatchLiveFile = L"last_match_live.txt";

auto escape_field(const std::string& value) -> std::string
{
    std::string out;
    out.reserve(value.size());
    for (const char c : value)
    {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

auto unescape_field(const std::string& value) -> std::string
{
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i)
    {
        if (value[i] != '\\' || i + 1 >= value.size())
        {
            out.push_back(value[i]);
            continue;
        }
        const char next = value[++i];
        if (next == 't') out.push_back('\t');
        else if (next == 'n') out.push_back('\n');
        else if (next == 'r') out.push_back('\r');
        else out.push_back(next);
    }
    return out;
}

auto read_roster_file(const wchar_t* file_name) -> std::vector<LastMatchPlayer>
{
    std::vector<LastMatchPlayer> roster;
    std::ifstream in(data_file(file_name), std::ios::binary);
    if (!in.is_open()) return roster;

    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> cols;
        size_t from = 0;
        while (true)
        {
            const size_t tab = line.find('\t', from);
            cols.push_back(line.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
            if (tab == std::string::npos) break;
            from = tab + 1;
        }
        if (cols.size() != 5) continue;

        LastMatchPlayer player;
        player.steam_id = trim_ascii(cols[0]);
        if (!is_steam_id(player.steam_id)) continue;
        player.name = trim_ascii(unescape_field(cols[1]));
        if (player.name.empty()) continue;
        player.role = std::atoi(cols[2].c_str());
        if (player.role < -1 || player.role > 3) player.role = -1;
        player.account_level = std::atoi(cols[3].c_str());
        if (player.account_level < 0) player.account_level = 0;
        player.is_host = cols[4] == "1";

        bool duplicate = false;
        for (const auto& existing : roster)
        {
            if (existing.steam_id == player.steam_id) { duplicate = true; break; }
        }
        if (!duplicate) roster.push_back(player);
    }
    return roster;
}

auto write_roster_file_atomic(const wchar_t* file_name, const std::vector<LastMatchPlayer>& roster) -> bool
{
    if (roster.empty()) return false;
    std::string text = "# MBPId last match v1\n";
    for (const auto& player : roster)
    {
        text += player.steam_id;
        text += "\t";
        text += escape_field(player.name);
        text += "\t";
        text += std::to_string(player.role);
        text += "\t";
        text += std::to_string(player.account_level);
        text += "\t";
        text += player.is_host ? "1" : "0";
        text += "\n";
    }

    const std::wstring final_path = data_file(file_name);
    const std::wstring tmp_path = final_path + L".tmp";
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.close();
        if (!out.good())
        {
            std::error_code remove_ec;
            std::filesystem::remove(tmp_path, remove_ec);
            return false;
        }
    }
    if (MoveFileExW(tmp_path.c_str(), final_path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0)
    {
        std::error_code remove_ec;
        std::filesystem::remove(tmp_path, remove_ec);
        return false;
    }
    return true;
}

auto remove_roster_file(const wchar_t* file_name) -> void
{
    std::error_code ec;
    std::filesystem::remove(data_file(file_name), ec);
}

// ---------------- 数据：PlayerState -> 上一局名单 ----------------

auto bool_text(const std::string& value) -> bool
{
    const std::string lower = lower_ascii(trim_ascii(value));
    return lower == "true" || lower == "1" || lower == "yes";
}

auto role_from_name(const std::string& raw) -> int
{
    const std::string name = lower_ascii(raw);
    // Scout 的角色蓝图内部叫 BP_NavigatorCharacter（游戏没有 BP_ScoutCharacter）。
    if (name.find("scout") != std::string::npos || name.find("navigator") != std::string::npos) return 0;
    if (name.find("engineer") != std::string::npos) return 1;
    if (name.find("driller") != std::string::npos) return 2;
    if (name.find("gunner") != std::string::npos) return 3;
    return -1;
}

auto read_role(UObject* ps) -> int
{
    if (UObject* selected = get_object_prop(ps, STR("SelectedCharacter")))
    {
        const int role = role_from_name(wstr_to_utf8(selected->GetName()));
        if (role >= 0) return role;
    }
    if (UObject* pawn = get_object_prop(ps, STR("PawnPrivate")))
    {
        if (UClass* pawn_cls = pawn->GetClassPrivate())
        {
            const int role = role_from_name(wstr_to_utf8(pawn_cls->GetName()));
            if (role >= 0) return role;
        }
    }
    return -1;
}

// SaveGameStateComponent.PlayerProgress 是结构体：PlayerRank(int32) 在偏移 0、PlayerStars(int32) 在偏移 4。
// 用反射拿字段偏移和属性大小，不调用任何游戏 getter。
auto read_account_level(UObject* ps) -> int
{
    UObject* save = get_object_prop(ps, STR("SaveGameStateComponent"));
    if (!save) return 0;
    FProperty* progress_prop = save->GetPropertyByNameInChain(STR("PlayerProgress"));
    FStructProperty* struct_prop = CastField<FStructProperty>(progress_prop);
    if (!struct_prop) return 0;
    UScriptStruct* progress_struct = struct_prop->GetStruct();
    if (!progress_struct) return 0;
    FProperty* rank_prop = progress_struct->FindProperty(FName(STR("PlayerRank"), FNAME_Find));
    if (!rank_prop || rank_prop->GetSize() != static_cast<int32>(sizeof(int32))) return 0;
    const uint8* struct_ptr = static_cast<const uint8*>(progress_prop->ContainerPtrToValuePtr<void>(save));
    if (!struct_ptr) return 0;
    int32 rank = 0;
    std::memcpy(&rank, struct_ptr + rank_prop->GetOffset_Internal(), sizeof(rank));
    return static_cast<int>(rank);
}

auto add_to_current_match(const LastMatchPlayer& player) -> bool
{
    for (auto& existing : g_current_match)
    {
        if (existing.steam_id != player.steam_id) continue;
        bool changed = false;
        if (!player.name.empty() && existing.name != player.name) { existing.name = player.name; changed = true; }
        if (player.role >= 0 && existing.role != player.role) { existing.role = player.role; changed = true; }
        if (player.account_level > 0 && existing.account_level != player.account_level) { existing.account_level = player.account_level; changed = true; }
        if (player.is_host && !existing.is_host) { existing.is_host = true; changed = true; }
        return changed;
    }
    g_current_match.push_back(player);
    return true;
}

auto read_player_record(UObject* ps, LastMatchPlayer& player) -> bool
{
    if (!ps) return false;
    player.steam_id = trim_ascii(export_property(ps, STR("UniqueId")));
    if (!is_steam_id(player.steam_id)) return false;
    player.name = trim_ascii(export_property(ps, STR("PlayerNamePrivate")));
    if (player.name.empty()) player.name = trim_ascii(export_property(ps, STR("PlayerName")));
    if (player.name.empty()) return false;
    player.role = read_role(ps);
    player.account_level = read_account_level(ps);
    player.is_host = bool_text(export_property(ps, STR("bIsServer")));
    return true;
}

// 没有上一局时用于展示“本人信息”：只取当前空间站/任务 PlayerState，不把标题界面的原生占位状态当玩家。
auto read_local_player_snapshot(LastMatchPlayer& out) -> bool
{
    std::vector<UObject*> states;
    UObjectGlobals::FindAllOf(STR("PlayerState"), states);
    const std::string local_id = local_steam_id();
    UObject* fallback = nullptr;
    for (UObject* raw : states)
    {
        UObject* ps = as_live_object(raw);
        if (!ps) continue;
        UClass* cls = ps->GetClassPrivate();
        if (!cls) continue;
        const std::string cls_name = wstr_to_utf8(StringType(cls->GetName()));
        if (cls_name == "PlayerState" || cls_name.find("PlayerState") == std::string::npos) continue;

        LastMatchPlayer candidate;
        if (!read_player_record(ps, candidate)) continue;
        if (!local_id.empty() && candidate.steam_id == local_id)
        {
            out = candidate;
            return true;
        }
        if (!fallback) fallback = ps;
    }
    if (!fallback) return false;
    return read_player_record(fallback, out);
}

auto last_match_poll_roster() -> void
{
    std::vector<UObject*> states;
    UObjectGlobals::FindAllOf(STR("PlayerState"), states);

    // 每 200ms 只做轻量的状态分类；玩家详细字段（名字/职业/等级/房主）最多每秒
    // 或 PlayerState 集合变化时读取一次，避免每拍重复反射导出。
    static std::vector<FWeakObjectPtr> detail_states;
    static std::vector<LastMatchPlayer> cached_seen;
    static std::chrono::steady_clock::time_point last_detail{};
    static bool had_any_in_mission = false;
    static bool details_incomplete = false;
    static int detail_fail_streak = 0;
    static std::chrono::steady_clock::time_point incomplete_retry_at{};
    static std::unordered_set<std::string> logged_state_kinds;

    std::vector<UObject*> mission_states;
    mission_states.reserve(states.size());
    bool any_mission_state = false;
    bool any_other_state = false;
    for (UObject* raw : states)
    {
        UObject* ps = as_live_object(raw);
        if (!ps) continue;

        UClass* cls = ps->GetClassPrivate();
        if (!cls) continue;
        const std::string cls_name = wstr_to_utf8(StringType(cls->GetName()));
        // 实战发现任务里的 BP_PlayerState_C 的 IsInMission 可能为 false/未更新，
        // 因此以 PlayerState 类本身判定：SpaceRig 子类与标题界面的原生 PlayerState 是局外状态，
        // 其余（任务里的 BP_PlayerState_C 等）都视为本局任务状态。
        const bool is_space_rig = cls_name.find("SpaceRig") != std::string::npos;
        const bool is_native_title = cls_name == "PlayerState";
        const bool class_says_mission =
            !is_space_rig && !is_native_title && cls_name.find("PlayerState") != std::string::npos;
        // 只有类名无法判定为任务状态时才需要导出 IsInMission 布尔值。
        const bool flag = class_says_mission ? false : bool_text(export_property(ps, STR("IsInMission")));
        const bool is_mission_state = class_says_mission || flag;
        // 每种“类名+归类”只构造一次路径诊断字符串，不放进 200ms 热路径。
        const std::string state_kind = cls_name + (is_mission_state ? "#mission" : "#other");
        if (logged_state_kinds.insert(state_kind).second)
        {
            const std::string state_path = wstr_to_utf8(ps->GetPathName());
            const size_t persistent = state_path.find(":PersistentLevel");
            const bool diag_flag = class_says_mission
                ? bool_text(export_property(ps, STR("IsInMission")))
                : flag;
            diag_once("state " + cls_name + " map=" + state_path.substr(0, persistent)
                + " IsInMission=" + (diag_flag ? "1" : "0") + " active=" + (is_mission_state ? "1" : "0"));
        }
        if (!is_mission_state)
        {
            any_other_state = true;
            continue;
        }
        any_mission_state = true;
        mission_states.push_back(ps);
    }
    // 过渡期旧任务 PlayerState 可能尚未回收（例如回到空间站时同时看到旧任务+新空间站状态）。
    // 只要当前还存在任何局外 PlayerState，就认为本局已经结束并立即收口。
    const bool any_in_mission = any_mission_state && !any_other_state;

    bool topology_changed = detail_states.size() != mission_states.size();
    if (!topology_changed)
    {
        for (size_t i = 0; i < mission_states.size(); ++i)
        {
            if (detail_states[i].Get() != mission_states[i])
            {
                topology_changed = true;
                break;
            }
        }
    }
    const auto now = std::chrono::steady_clock::now();
    const bool detail_stale = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_detail).count() >= 1000;
    const bool incomplete_retry_due = details_incomplete && now >= incomplete_retry_at;
    const bool need_detail = any_in_mission
        && (topology_changed || !had_any_in_mission || detail_stale || incomplete_retry_due);

    std::vector<LastMatchPlayer> seen;
    if (need_detail)
    {
        seen.reserve(mission_states.size());
        details_incomplete = false;
        int failed = 0;
        for (UObject* ps : mission_states)
        {
            LastMatchPlayer player;
            if (read_player_record(ps, player)) seen.push_back(player);
            else ++failed;
        }
        if (failed > 0)
        {
            details_incomplete = true;
            // 迟到字段先每拍重试几次；持续失败的坏记录退避到 1s 节奏，避免永久 5Hz 全量读取。
            detail_fail_streak = std::min(detail_fail_streak + 1, 10);
            const auto retry_delay = detail_fail_streak <= 3
                ? std::chrono::milliseconds(200)
                : std::chrono::milliseconds(1000);
            incomplete_retry_at = now + retry_delay;
        }
        else
        {
            detail_fail_streak = 0;
        }
        detail_states.clear();
        detail_states.reserve(mission_states.size());
        for (UObject* ps : mission_states) detail_states.emplace_back(ps);
        cached_seen = seen;
        last_detail = now;
    }
    else if (any_in_mission)
    {
        seen = cached_seen;
    }
    else
    {
        detail_states.clear();
        cached_seen.clear();
        details_incomplete = false;
        detail_fail_streak = 0;
    }
    had_any_in_mission = any_in_mission;

    bool finalized = false;
    bool roster_changed = false;
    bool in_mission_after = false;
    std::vector<LastMatchPlayer> final_copy;
    {
        std::lock_guard<std::mutex> lock(g_roster_mutex);
        if (any_in_mission)
        {
            if (!g_in_mission)
            {
                g_in_mission = true;
                g_current_match.clear();
                diag("match started");
            }
            for (const auto& player : seen)
            {
                if (add_to_current_match(player)) roster_changed = true;
            }
        }
        else if (g_in_mission)
        {
            g_in_mission = false;
            if (!g_current_match.empty())
            {
                g_last_match = g_current_match;
                final_copy = g_last_match;
                finalized = true;
            }
            diag("match ended; finalized players=" + std::to_string(final_copy.size()));
            g_current_match.clear();
        }
        in_mission_after = g_in_mission;
    }

    if (roster_changed && in_mission_after)
    {
        std::vector<LastMatchPlayer> cur;
        { std::lock_guard<std::mutex> lock(g_roster_mutex); cur = g_current_match; }
        diag("match roster now " + std::to_string(cur.size()));
        if (!write_roster_file_atomic(kLastMatchLiveFile, cur))
            diag_once("live roster write failed");
    }
    if (finalized)
    {
        write_roster_diag(final_copy);
        if (write_roster_file_atomic(kLastMatchSavedFile, final_copy))
        {
            remove_roster_file(kLastMatchLiveFile);
            diag("last match persisted players=" + std::to_string(final_copy.size()));
        }
        else
        {
            diag("last match persist failed");
        }
    }
}

// ---------------- UMG 反射工具 ----------------

auto new_native_widget(UObject* outer, const TCHAR* class_path, const TCHAR* name) -> UObject*
{
    if (!outer) return nullptr;
    UClass* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, class_path);
    if (!cls) return nullptr;
    // UMG 子控件不能用相同的对象名：同名会被复用/覆盖，导致所有 TextBlock 显示最后写入的文字。
    static unsigned long long sequence = 0;
    StringType unique_name(name);
    unique_name += STR("_");
    unique_name += std::to_wstring(++sequence).c_str();
    return UObjectGlobals::NewObject<UObject>(outer, cls, FName(unique_name.c_str(), FNAME_Add));
}

auto set_sizebox_size(UObject* box, float width, float height) -> void
{
    if (!box) return;
    set_float_prop(box, STR("WidthOverride"), width);
    set_float_prop(box, STR("HeightOverride"), height);
    for (const TCHAR* name : { STR("bOverride_WidthOverride"), STR("bOverride_HeightOverride") })
    {
        FProperty* prop = box->GetPropertyByNameInChain(name);
        if (!prop) continue;
        uint8* ptr = reinterpret_cast<uint8*>(prop->ContainerPtrToValuePtr<void>(box));
        if (ptr) *ptr = 1;
    }
}

auto set_linear_color_prop(UObject* obj, const TCHAR* prop_name, float r, float g, float b, float a) -> bool
{
    if (!obj) return false;
    FProperty* prop = obj->GetPropertyByNameInChain(prop_name);
    if (!prop) return false;
    float* color = reinterpret_cast<float*>(prop->ContainerPtrToValuePtr<void>(obj));
    if (!color) return false;
    color[0] = r; color[1] = g; color[2] = b; color[3] = a;
    return true;
}

auto make_border(UObject* outer, const TCHAR* name, float r, float g, float b, float a, float pad) -> UObject*
{
    UObject* border = new_native_widget(outer, STR("/Script/UMG.Border"), name);
    if (!border) return nullptr;
    set_linear_color_prop(border, STR("BrushColor"), r, g, b, a);
    set_linear_color_prop(border, STR("Padding"), pad, pad, pad, pad);
    return border;
}

auto make_text(UObject* outer, const TCHAR* name, const std::wstring& text,
               float r, float g, float b, float a, UObject* font_source) -> UObject*
{
    UObject* label = new_native_widget(outer, STR("/Script/UMG.TextBlock"), name);
    if (!label) return nullptr;
    set_widget_text(label, STR("Text"), text.c_str());
    if (font_source) copy_property_from(label, font_source, STR("Font"));
    set_linear_color_prop(label, STR("ColorAndOpacity"), r, g, b, a);
    return label;
}

auto add_to_canvas(UObject* canvas, UObject* child, float z_order) -> UObject*
{
    UObject* slot = add_widget_to_canvas(canvas, child, static_cast<int32>(z_order));
    if (!slot) return nullptr;
    const float anchors[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    const float align[2] = { 0.5f, 0.5f };
    const float pos[2] = { 0.0f, 0.0f };
    set_canvas_slot_layout(slot, anchors, align, pos);
    return slot;
}

auto apply_basic_button_look(UObject* button, UClass* cls, UObject* reference, float width, float height, int font) -> void
{
    if (!button || !cls) return;
    if (reference)
    {
        for (const TCHAR* prop : { STR("Font"), STR("Font Size"), STR("Width (minimum)"), STR("Height") })
            copy_property_from(button, reference, prop);
    }
    set_float_prop(button, STR("Width (minimum)"), width);
    set_float_prop(button, STR("Height"), height);
    set_button_font_size(button, cls, font);
    update_button_look(button, cls);

    UObject* sizer = get_object_prop(button, STR("Sizer"));
    if (!sizer) sizer = find_widget_in_tree(button, STR("Sizer"));
    if (sizer)
    {
        sizebox_call(sizer, STR("SetMinDesiredWidth"), STR("InMinDesiredWidth"), width);
        sizebox_call(sizer, STR("SetWidthOverride"), STR("InWidthOverride"), width);
        sizebox_call(sizer, STR("SetHeightOverride"), STR("InHeightOverride"), height);
        sizebox_call(sizer, STR("SetMinDesiredHeight"), STR("InMinDesiredHeight"), 0.0f);
    }
}

auto create_basic_button(UObject* menu, UClass* cls, const std::wstring& label, UObject* reference,
                         float width, float height, int font) -> UObject*
{
    if (!menu || !cls) return nullptr;
    UObject* button = create_profile_button(menu, cls);
    if (!button) return nullptr;
    set_cutcorner_button_text(button, cls, label);
    apply_basic_button_look(button, cls, reference, width, height, font);
    return button;
}

// ---------------- 弹窗 ----------------

auto close_window_locked() -> void
{
    UObject* window = g_window.Get();
    if (window)
    {
        set_widget_visibility(window, 1);
        remove_widget_from_parent(window);
    }
    g_window = FWeakObjectPtr{};
    g_close_button = FWeakObjectPtr{};
    g_profile_buttons.clear();
    g_window_open = false;
}

auto close_window() -> void
{
    std::lock_guard<std::mutex> lock(g_ui_mutex);
    close_window_locked();
}

auto build_window(UObject* menu, UClass* basic_cls, UObject* exit_ref) -> UObject*
{
    const UiStrings& strings = ui_strings();
    UObject* canvas = find_widget_in_tree(menu, STR("CanvasPanel_0"));
    UObject* font_source = find_widget_in_tree(menu, STR("TextBlock_1"));
    if (!canvas) return nullptr;

    UObject* outer = make_border(menu, STR("MBP_LM_Outer"), 0.84f, 0.42f, 0.10f, 1.0f, 2.0f);
    UObject* inner = make_border(outer, STR("MBP_LM_Inner"), 0.018f, 0.022f, 0.027f, 0.97f, 14.0f);
    if (!outer || !inner) return nullptr;
    if (!call_add_child(outer, inner)) return nullptr;

    UObject* root_box = new_native_widget(outer, STR("/Script/UMG.VerticalBox"), STR("MBP_LM_RootBox"));
    if (!root_box) return nullptr;
    if (!call_add_child(inner, root_box)) return nullptr;

    // 标题栏
    UObject* header = new_native_widget(outer, STR("/Script/UMG.HorizontalBox"), STR("MBP_LM_Header"));
    UObject* title_size = new_native_widget(outer, STR("/Script/UMG.SizeBox"), STR("MBP_LM_TitleSize"));
    set_sizebox_size(title_size, 740.0f, 32.0f);
    UObject* title = make_text(outer, STR("MBP_LM_Title"), strings.last_match_title, 1.0f, 0.74f, 0.28f, 1.0f, font_source);
    if (!header || !title_size || !title) return nullptr;
    if (!call_add_child(title_size, title)) return nullptr;
    if (!call_add_child(header, title_size)) return nullptr;

    UObject* close_btn = create_basic_button(menu, basic_cls, L"X", exit_ref, 30.0f, 24.0f, 14);
    if (!close_btn) return nullptr;
    if (!call_add_child(header, close_btn)) return nullptr;
    g_close_button = FWeakObjectPtr(close_btn);
    set_slot_padding(close_btn, 8.0f, 0.0f, 0.0f, 0.0f);
    if (!call_add_child(root_box, header)) return nullptr;
    set_slot_padding(header, 0.0f, 0.0f, 0.0f, 8.0f);

    // 金色分隔线
    UObject* line = new_native_widget(outer, STR("/Script/UMG.Border"), STR("MBP_LM_Separator"));
    if (line)
    {
        set_linear_color_prop(line, STR("BrushColor"), 0.84f, 0.42f, 0.10f, 0.85f);
        UObject* line_size = new_native_widget(outer, STR("/Script/UMG.SizeBox"), STR("MBP_LM_LineSize"));
        set_sizebox_size(line_size, 776.0f, 2.0f);
        // Border 自己可以撑高；用 SizeBox 包住它以保证固定 2 像素线。
        if (line_size && call_add_child(line_size, line) && call_add_child(root_box, line_size))
            set_slot_padding(line_size, 0.0f, 0.0f, 0.0f, 8.0f);
    }

    // 玩家行：仅上一局，一行一个玩家。
    std::vector<LastMatchPlayer> roster;
    {
        std::lock_guard<std::mutex> lock(g_roster_mutex);
        roster = g_last_match;
    }
    // 没有上一局时展示本人信息，方便刚启动/尚未打完一局时也能验证窗口。
    if (roster.empty())
    {
        LastMatchPlayer self;
        if (read_local_player_snapshot(self))
        {
            roster.push_back(self);
            diag("self preview row: " + self.name + " role=" + std::to_string(self.role)
                + " rank=" + std::to_string(self.account_level));
        }
    }
    std::stable_sort(roster.begin(), roster.end(), [](const LastMatchPlayer& a, const LastMatchPlayer& b) {
        return a.is_host && !b.is_host;
    });
    refresh_blocklist_if_needed();

    for (const auto& player : roster)
    {
        UObject* row = new_native_widget(outer, STR("/Script/UMG.HorizontalBox"), STR("MBP_LM_Row"));
        if (!row) continue;

        auto add_cell = [&](const std::wstring& value, float width, float r, float g, float b, const TCHAR* name, bool clip = false) -> void {
            UObject* cell = new_native_widget(outer, STR("/Script/UMG.SizeBox"), name);
            if (!cell) return;
            set_sizebox_size(cell, width, 28.0f);
            UObject* label = make_text(outer, STR("MBP_LM_Text"), value, r, g, b, 1.0f, font_source);
            if (clip && label)
            {
                FProperty* clip_prop = label->GetPropertyByNameInChain(STR("Clipping"));
                if (clip_prop)
                {
                    uint8* mode = reinterpret_cast<uint8*>(clip_prop->ContainerPtrToValuePtr<void>(label));
                    if (mode) *mode = 1; // ETextClipping::Clip
                }
            }
            if (label && call_add_child(cell, label) && call_add_child(row, cell)) {}
        };

        const std::wstring host = player.is_host ? strings.host_tag : L"";
        add_cell(host, 64.0f, 1.0f, 0.64f, 0.18f, STR("MBP_LM_HostCell"));

        const bool blocked = is_blocked(player.steam_id);
        const std::wstring wname = utf8_to_wstr(player.name);
        if (blocked) add_cell(wname, 340.0f, 1.0f, 0.15f, 0.15f, STR("MBP_LM_NameCell"), true);
        else add_cell(wname, 340.0f, 0.94f, 0.94f, 0.94f, STR("MBP_LM_NameCell"), true);

        std::wstring role = L"\u2014";
        if (player.role >= 0 && player.role < static_cast<int>(strings.roles.size())) role = strings.roles[static_cast<size_t>(player.role)];
        add_cell(role, 150.0f, 0.86f, 0.90f, 0.96f, STR("MBP_LM_RoleCell"));

        std::wstring level = strings.level_prefix;
        level += player.account_level > 0 ? std::to_wstring(player.account_level) : L"-";
        add_cell(level, 126.0f, 0.95f, 0.78f, 0.38f, STR("MBP_LM_LevelCell"));

        UObject* profile_btn = create_basic_button(menu, basic_cls, strings.profile_button, exit_ref, 96.0f, 24.0f, 12);
        if (profile_btn)
        {
            if (call_add_child(row, profile_btn))
            {
                g_profile_buttons[profile_btn] = ProfileButtonLink{ FWeakObjectPtr(profile_btn), player.steam_id };
            }
        }

        if (call_add_child(root_box, row)) set_slot_padding(row, 0.0f, 0.0f, 0.0f, 3.0f);
    }

    if (!add_to_canvas(canvas, outer, 120.0f))
    {
        remove_widget_from_parent(outer);
        return nullptr;
    }
    return outer;
}

auto open_window_locked(UObject* menu, UClass* basic_cls, UObject* exit_ref) -> void
{
    close_window_locked();
    UObject* window = build_window(menu, basic_cls, exit_ref);
    if (!window)
    {
        // build_window 可能已经登记了部分行按钮/关闭按钮，失败时统一回滚窗口状态。
        close_window_locked();
        diag("open window failed");
        return;
    }
    g_window = FWeakObjectPtr(window);
    g_window_open = true;
    diag("window opened");
}

// ---------------- ESC 顶栏按钮 ----------------

auto find_widget_any(UObject* menu, const TCHAR* name) -> UObject*
{
    if (!menu) return nullptr;
    if (UObject* prop = get_object_prop(menu, name)) return prop;
    return find_widget_in_tree(menu, name);
}

// 顶栏按钮位于 HorizontalBox 内，没有 CanvasPanelSlot.Position 可写，偏移由
// profile_common 的 apply_widget_translation 通过 RenderTransform.Translation 应用。

auto inject_top_button(UObject* menu, UClass* basic_cls, UObject* exit_ref) -> UObject*
{
    if (!menu || !basic_cls) return nullptr;
    UObject* leave = find_widget_any(menu, STR("BTN_Leave"));
    // 优先用「解散队伍」按钮的真实父容器。菜单树里有多个同名 HorizontalBox_1；
    // 按名字深度优先搜索会先命中状态页里的那个，不能直接用。
    UObject* header = leave ? call_get_parent(leave) : nullptr;
    if (!header || call_get_children_count(header) <= 0)
    {
        UObject* header_box = find_widget_any(menu, STR("HorizontalBox_HeaderBox"));
        header = header_box ? find_widget_in_tree(header_box, STR("HorizontalBox_1")) : nullptr;
        if (!leave && header_box) leave = find_widget_in_tree(header_box, STR("BTN_Leave"));
    }
    if (!header || !leave)
    {
        diag_once(std::string("inject: missing ") + (header ? "leave" : "header") + " menu=" + wstr_to_utf8(menu->GetPathName()));
        return nullptr;
    }

    // 与「退出到桌面」同一套 Basic_ButtonCutCorner 控件与外观（深色底、白字、无图标）；
    // 宽度按当前语言文案估算，避免英文/俄文等长文案被裁切。
    const std::wstring& label = ui_strings().last_match_button;
    float text_width = 0.0f;
    for (const wchar_t ch : label)
    {
        if (ch == L' ') text_width += 6.0f;
        else if (ch >= 0x2E80) text_width += 20.0f;
        else if (ch >= 0x0400) text_width += 12.0f;
        else text_width += 11.0f;
    }
    const float button_width = std::max(160.0f, 56.0f + text_width);
    UObject* button = create_basic_button(menu, basic_cls, ui_strings().last_match_button,
                                          exit_ref, button_width, 33.0f, 20);
    if (!button) { diag_once("inject: create button failed"); return nullptr; }

    // AddChild 只能追加。保持原标题栏前两项不动，把「解散队伍」及其右侧兄弟移到新按钮之后。
    const int32 count = call_get_children_count(header);
    std::vector<UObject*> children;
    int32 leave_pos = -1;
    std::string child_names;
    for (int32 i = 0; i < count; ++i)
    {
        UObject* child = call_get_child_at(header, i);
        if (!child) continue;
        const std::string child_name = wstr_to_utf8(child->GetName());
        child_names += child_name + " ";
        if (child == leave || child_name == "BTN_Leave" || child_name.find("BTN_Leave") != std::string::npos)
            leave_pos = static_cast<int32>(children.size());
        children.push_back(child);
    }
    diag_once("inject: header=" + wstr_to_utf8(header->GetPathName()) + " children=" + child_names);
    if (leave_pos < 0) { diag_once("inject: leave not child of header"); remove_widget_from_parent(button); return nullptr; }
    std::vector<UObject*> tail(children.begin() + leave_pos, children.end());

    for (int32 i = static_cast<int32>(tail.size()) - 1; i >= 0; --i) call_remove_child(header, tail[static_cast<size_t>(i)]);
    if (!call_add_child(header, button))
    {
        diag_once("inject: add child failed");
        for (UObject* child : tail) call_add_child(header, child);
        remove_widget_from_parent(button);
        return nullptr;
    }
    for (UObject* child : tail) call_add_child(header, child);

    set_slot_padding(button, 0.0f, 0.0f, 10.0f, 0.0f);
    for (UObject* child : tail) set_slot_padding(child, 0.0f, 0.0f, 10.0f, 0.0f);

    const LastMatchButtonOffset offset = last_match_button_offset();
    if (!apply_widget_translation(button, offset.x, offset.y))
    {
        diag_once("inject: RenderTransform offset not applied ("
            + std::to_string(offset.x) + "," + std::to_string(offset.y) + ")");
    }
    else
    {
        diag("inject: last-match offset=" + std::to_string(offset.x) + "," + std::to_string(offset.y));
    }

    log(STR("[MBPId] last-match button created (headerChildren={})\n"), call_get_children_count(header));
    return button;
}

// ---------------- 点击 hook ----------------

auto last_match_on_click(UObject* button) -> void
{
    if (!button) return;
    static UObject* last_button = nullptr;
    static auto last_time = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (button == last_button && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_time).count() < 350) return;
    last_button = button;
    last_time = now;

    std::lock_guard<std::mutex> lock(g_ui_mutex);
    if (button == g_top_button.Get())
    {
        std::lock_guard<std::mutex> alock(g_action_mutex);
        g_pending_action = PendingAction::Open;
        return;
    }
    if (button == g_close_button.Get())
    {
        std::lock_guard<std::mutex> alock(g_action_mutex);
        g_pending_action = PendingAction::Close;
        return;
    }
    auto it = g_profile_buttons.find(button);
    if (it != g_profile_buttons.end() && it->second.button.Get() == button)
    {
        std::lock_guard<std::mutex> alock(g_action_mutex);
        g_pending_action = PendingAction::Profile;
        g_pending_profile_id = it->second.steam_id;
    }
}

// 公共切角按钮点击分发器回调：只处理上局窗口自己登记的按钮。
auto on_last_match_button_click(UObject* button) -> void
{
    try { last_match_on_click(button); } catch (...) {}
}

auto process_pending_actions(UObject* menu, UClass* basic_cls) -> void
{
    PendingAction action = PendingAction::None;
    std::string profile_id;
    {
        std::lock_guard<std::mutex> lock(g_action_mutex);
        action = g_pending_action;
        g_pending_action = PendingAction::None;
        if (action == PendingAction::Profile) profile_id = g_pending_profile_id;
    }
    if (action == PendingAction::None) return;

    if (action == PendingAction::Profile)
    {
        if (is_steam_id(profile_id))
        {
            if (!open_steam_profile_overlay(profile_id))
                launch_url("https://steamcommunity.com/profiles/" + profile_id);
        }
        return;
    }
    if (!menu) return;
    if (action == PendingAction::Open)
    {
        // exit_ref 只有真正要构建窗口时才需要，避免稳态每 200ms 做一次控件树查找。
        UObject* exit_ref = find_widget_any(menu, STR("BTN_Exit"));
        std::lock_guard<std::mutex> lock(g_ui_mutex);
        open_window_locked(menu, basic_cls, exit_ref);
    }
    else if (action == PendingAction::Close)
    {
        close_window();
        diag("window closed by X");
    }
}

auto widget_collapsed(UObject* widget) -> bool
{
    if (!widget) return true;
    FProperty* prop = widget->GetPropertyByNameInChain(STR("Visibility"));
    if (!prop) return false;
    const uint8* value = reinterpret_cast<const uint8*>(prop->ContainerPtrToValuePtr<void>(widget));
    return value && (*value == 1 || *value == 2); // Collapsed / Hidden
}

auto pump_escape_menu() -> void
{
    static int hidden_probes = 0;
    UObject* menu = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_ui_mutex);
        UObject* tracked = g_menu.Get();
        if (tracked && !widget_collapsed(tracked)) menu = tracked;
    }
    if (menu) hidden_probes = 0;

    if (!menu)
    {
        // 已跟踪的菜单实例只是隐藏时：隐藏后的前几拍保持 200ms 快扫，之后退避到 2s
        // 兜底扫一次（同实例重新显示会直接由上面的 Visibility 检查命中）；
        // 没有跟踪实例（首次打开/被销毁）时才每拍扫描。
        bool tracked_alive = false;
        bool should_scan = false;
        {
            std::lock_guard<std::mutex> lock(g_ui_mutex);
            tracked_alive = g_menu.Get() != nullptr;
        }
        if (!tracked_alive)
        {
            hidden_probes = 0;
            should_scan = true;
        }
        else
        {
            ++hidden_probes;
            if (hidden_probes <= 5)
            {
                should_scan = true;
            }
            else
            {
                static auto last_hidden_scan = std::chrono::steady_clock::now();
                const auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_hidden_scan).count() >= 2000)
                {
                    last_hidden_scan = now;
                    should_scan = true;
                }
            }
        }
        if (should_scan)
        {
            std::vector<UObject*> menus;
            UObjectGlobals::FindAllOf(STR("MENU_EscapeMenu_C"), menus);
            for (UObject* raw : menus)
            {
                UObject* candidate = as_live_object(raw);
                if (!candidate || widget_collapsed(candidate)) continue;
                const std::string path = wstr_to_utf8(candidate->GetPathName());
                if (path.find("Default__") != std::string::npos) continue;
                diag_once("menu instance: " + path);
                menu = candidate;
                break;
            }
            if (menu) hidden_probes = 0;
        }
    }

    if (!menu)
    {
        {
            std::lock_guard<std::mutex> lock(g_ui_mutex);
            const bool had_open = g_window_open;
            close_window_locked();
            // Keep g_menu/g_top_button pointing at the hidden menu instance: ESC menus can be
            // shown again without being recreated, and dropping the refs would inject a second
            // top-bar button. Only discard a queued Open so it cannot build a window into the
            // hidden menu after its click happened just before the menu went away.
            std::lock_guard<std::mutex> action_lock(g_action_mutex);
            if (g_pending_action == PendingAction::Open) g_pending_action = PendingAction::None;
            if (had_open) diag("window closed with ESC/menu hidden");
        }
        return;
    }

    std::lock_guard<std::mutex> lock(g_ui_mutex);
    UObject* tracked_menu = g_menu.Get();
    if (menu != tracked_menu || !g_top_button.Get())
    {
        g_menu = FWeakObjectPtr(menu);
        g_top_button = FWeakObjectPtr{};
        close_window_locked();

        UClass* basic_cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, kBasicButtonClass);
        UObject* exit_ref = find_widget_any(menu, STR("BTN_Exit"));
        UObject* button = inject_top_button(menu, basic_cls, exit_ref);
        if (button) g_top_button = FWeakObjectPtr(button);
        else diag("inject top button failed");
    }
    if (g_window_open && !g_window.Get()) close_window_locked();
}

} // namespace

auto last_match_init() -> void
{
    {
        std::lock_guard<std::mutex> lock(g_diag_mutex);
        g_diag_seen.clear();
        std::ofstream out(data_file(L"last_match.txt"), std::ios::binary | std::ios::trunc);
        if (out.is_open()) out << "# MBPId last_match diagnostics\n";
    }
    {
        std::lock_guard<std::mutex> lock(g_roster_mutex);
        g_current_match.clear();
        g_last_match.clear();
        g_in_mission = false;
    }

    std::vector<LastMatchPlayer> saved = read_roster_file(kLastMatchSavedFile);
    std::vector<LastMatchPlayer> live = read_roster_file(kLastMatchLiveFile);
    if (!live.empty())
    {
        // 上次进程在任务进行中退出/被踢/崩溃，尚未走正常收口：这一局就是上一局。
        saved = std::move(live);
        if (write_roster_file_atomic(kLastMatchSavedFile, saved))
            remove_roster_file(kLastMatchLiveFile);
    }
    const size_t restored = saved.size();
    {
        std::lock_guard<std::mutex> lock(g_roster_mutex);
        g_last_match = std::move(saved);
    }
    register_basic_button_click_handler(on_last_match_button_click);
    diag("restored last match players=" + std::to_string(restored));
}

auto last_match_pump() -> void
{
    last_match_poll_roster();

    static UClass* basic_cls = nullptr;
    if (!basic_cls) basic_cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, kBasicButtonClass);
    pump_escape_menu();

    UObject* menu_raw = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_ui_mutex);
        menu_raw = g_menu.Get();
    }
    process_pending_actions(menu_raw, basic_cls);
}

} // namespace mbpid
