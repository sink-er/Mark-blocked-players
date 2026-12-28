// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 服务器列表标记：房主 SteamID 解析 + 只在命中时插入自有红色标签。
#include "server_list.hpp"

#include "blocklist.hpp"
#include "ui_strings.hpp"

#include <fstream>

namespace mbpid
{

namespace
{

bool g_hooked = false;
// 记录曾经挂过 MBP_Tag 的父容器；未记录过的非命中行不需要遍历子控件清理。
// 值存弱引用，用于识别 UObject 地址回收复用。
std::unordered_map<UObject*, FWeakObjectPtr> g_tagged_parents;

// ---------- 房主 SteamID ----------
// 行控件的 Session 是 FBlueprintSessionResult；反射调用
// USessionHandling::FSDGetHostUserID(Session) -> FString，避免自己解析 UniqueNetId。
auto get_host_id(UObject* row) -> std::string
{
    row = as_live_object(row);
    if (!row) return {};

    static UFunction* fn = nullptr;
    static UObject* static_self = nullptr;
    static bool logged = false;

    // 类/函数可能比本 mod 的首轮扫描晚一点就绪，没找到就下一轮再试。
    if (!fn) fn = find_ufunction(STR("/Script/FSD.SessionHandling:FSDGetHostUserID"));
    if (!static_self) static_self = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/FSD.Default__SessionHandling"));

    if (!fn || !static_self)
    {
        if (!logged)
        {
            log(STR("[MBPId] FSDGetHostUserID unavailable (fn={} self={})\n"),
                fn != nullptr, static_self != nullptr);
            logged = true;
        }
        return {};
    }

    FProperty* result_prop = fn->FindProperty(FName(STR("Result"), FNAME_Find));
    FProperty* ret_prop = fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find));
    FProperty* session_prop = row->GetPropertyByNameInChain(STR("Session"));
    if (!result_prop || !ret_prop || !session_prop)
    {
        if (!logged)
        {
            log(STR("[MBPId] FSDGetHostUserID params missing (Result={} Return={} Session={})\n"),
                result_prop != nullptr, ret_prop != nullptr, session_prop != nullptr);
            logged = true;
        }
        return {};
    }

    const int32 size = fn->GetParmsSize();
    const int32 struct_size = result_prop->GetSize();
    if (size <= 0 || struct_size <= 0 || size < struct_size) return {};
    if (session_prop->GetSize() != struct_size) return {};

    std::vector<uint8_t> buf(static_cast<size_t>(size), 0);
    void* dst = result_prop->ContainerPtrToValuePtr<void>(buf.data());
    void* src = session_prop->ContainerPtrToValuePtr<void>(row);
    if (!dst || !src) return {};

    // 注意：FBlueprintSessionResult::OnlineResult 在 UE4.27 头里没有 UPROPERTY 标记，
    // 反射式的 CopyCompleteValue 可能只走反射、把真正的 OnlineResult 丢掉；这里按字节
    // 复制整块 C++ 结构，只读使用。调用后不要 DestroyValue(dst)，否则会重复释放
    // 源行里 TSharedPtr/FString 的内部对象。
    std::memcpy(dst, src, static_cast<size_t>(struct_size));
    static_self->ProcessEvent(fn, buf.data());

    void* ret_ptr = ret_prop->ContainerPtrToValuePtr<void>(buf.data());
    std::string host_id = ret_ptr ? trim_ascii(fstring_to_utf8(*static_cast<FString*>(ret_ptr))) : std::string{};

    if (ret_ptr) ret_prop->DestroyValue(ret_ptr);

    return host_id;
}

// ---------- 自有标签（MBP_Tag）管理 ----------
auto is_our_tag(UObject* child) -> bool
{
    if (!child) return false;
    return child->GetName().find(STR("MBP_Tag")) == 0;
}

struct ChildTagInfo
{
    int32 children = 0;
    int32 tag_count = 0;
    UObject* tag = nullptr;
    int32 tag_index = -1;
    int32 region_index = -1;
};

auto inspect_children(UObject* parent, UObject* region) -> ChildTagInfo
{
    ChildTagInfo info;
    if (!parent) return info;
    info.children = call_get_children_count(parent);
    for (int32 i = 0; i < info.children; ++i)
    {
        UObject* child = call_get_child_at(parent, i);
        if (!child) continue;
        if (is_our_tag(child))
        {
            ++info.tag_count;
            if (!info.tag)
            {
                info.tag = child;
                info.tag_index = i;
            }
        }
        if (child == region) info.region_index = i;
    }
    return info;
}

// 移除容器里所有我们创建的标签（阶段清理，避免刷新后堆积）
auto remove_all_our_tags(UObject* parent) -> void
{
    for (int32 i = call_get_children_count(parent) - 1; i >= 0; --i)
    {
        UObject* child = call_get_child_at(parent, i);
        if (is_our_tag(child))
        {
            call_remove_child(parent, child);
        }
    }
}

auto remember_tagged_parent(UObject* parent) -> void
{
    if (parent) g_tagged_parents[parent] = FWeakObjectPtr(parent);
}

auto prune_tagged_parents() -> void
{
    for (auto it = g_tagged_parents.begin(); it != g_tagged_parents.end();)
    {
        if (it->second.Get() != it->first) it = g_tagged_parents.erase(it);
        else ++it;
    }
}

// 把控件颜色改成红色（FSlateColor 内部第一个成员是 FLinearColor）
auto force_red(UObject* widget) -> bool
{
    if (!widget) return false;
    FProperty* prop = widget->GetPropertyByNameInChain(STR("ColorAndOpacity"));
    if (!prop) return false;
    float* color = reinterpret_cast<float*>(prop->ContainerPtrToValuePtr<void>(widget));
    if (!color) return false;
    color[0] = 1.0f;  // R
    color[1] = 0.15f; // G
    color[2] = 0.15f; // B
    color[3] = 1.0f;  // A
    return true;
}

// ---------- 行控件打标（只插入自有控件，不改游戏文本） ----------
// 只有房主 SteamID 命中屏蔽名单时才加标签；未命中或会话已换则移除旧标签。
auto tag_row(UObject* row, const std::string* known_host_id = nullptr, int known_blocked = -1) -> bool
{
    row = as_live_object(row);
    if (!row) return false;

    UObject* region_widget = get_object_prop(row, STR("TXT_Region"));
    if (!region_widget) return false;

    UObject* parent = call_get_parent(region_widget);
    if (!parent) return false;

    const std::string host_id = known_host_id ? *known_host_id : get_host_id(row);
    bool blocked = false;
    if (known_blocked >= 0)
    {
        blocked = known_blocked != 0;
    }
    else
    {
        refresh_blocklist_if_needed();
        blocked = is_blocked(host_id);
    }
    if (!blocked)
    {
        auto tracked = g_tagged_parents.find(parent);
        if (tracked != g_tagged_parents.end())
        {
            const bool same_parent = tracked->second.Get() == parent;
            g_tagged_parents.erase(tracked);
            if (same_parent) remove_all_our_tags(parent);
        }
        return false;
    }

    ChildTagInfo info = inspect_children(parent, region_widget);
    UObject* tag = info.tag;
    if (info.tag_count != 1 || !tag)
    {
        // 没有标签，或异常残留了多个标签：清空后重建一个。
        if (info.tag_count > 0) remove_all_our_tags(parent);

        UClass* tb_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/UMG.TextBlock"));
        if (!tb_class) return false;

        tag = UObjectGlobals::NewObject<UObject>(parent, tb_class, FName(STR("MBP_Tag"), FNAME_Add));
        if (!tag) return false;

        set_widget_text(tag, STR("Text"), ui_strings().blocked_tag.c_str());
        copy_property_from(tag, region_widget, STR("Font"));
        copy_property_from(tag, region_widget, STR("ColorAndOpacity"));
        force_red(tag);

        if (!call_add_child(parent, tag)) return false;
        if (info.tag_count == 0)
        {
            StringType host_w{host_id.begin(), host_id.end()};
            log(STR("[MBPId] HIT host={} -> tagged row\n"), host_w);
        }
        remember_tagged_parent(parent);
        info = inspect_children(parent, region_widget);
    }
    else
    {
        remember_tagged_parent(parent);
    }

    // 标签紧跟在 region 之后；已就位时不碰容器，只有新建/错位才调整子控件顺序。
    if (info.region_index >= 0 && info.tag_index == info.region_index + 1) return true;

    if (info.tag_index != info.children - 1)
    {
        if (!call_remove_child(parent, tag)) return false;
        if (!call_add_child(parent, tag)) return false;
        info = inspect_children(parent, region_widget);
        if (info.tag_index != info.children - 1) return false;
    }
    if (info.region_index < 0 || info.children > 10) return true;   // 条件不满足就接受末尾位置

    std::vector<UObject*> tail;
    for (int32 i = info.children - 1; i > info.region_index; --i)
    {
        UObject* child = call_get_child_at(parent, i);
        if (!child || child == tag || child == region_widget) continue;
        tail.push_back(child);
    }
    for (auto* c : tail) call_remove_child(parent, c);
    for (auto it = tail.rbegin(); it != tail.rend(); ++it) call_add_child(parent, *it);

    return true;
}

auto on_set_session_post(UnrealScriptFunctionCallableContext& ctx, void*) -> void
{
    try { tag_row(ctx.Context); } catch (...) {}
}

// 在第一次看到行控件时挂 hook（post 阶段：行内文字已经填好）
auto ensure_hook() -> void
{
    if (g_hooked) return;

    std::vector<UObject*> rows;
    UObjectGlobals::FindAllOf(STR("ITM_ServerList_Entry_C"), rows);
    if (rows.empty()) return;

    UClass* cls = rows[0]->GetClassPrivate();
    if (!cls)
    {
        log(STR("[MBPId] row class is null\n"));
        return;
    }

    // UE4SS 没有 UClass::FindFunctionByName，用「完整对象路径」注册
    StringType func_path = cls->GetFullName();
    func_path += STR(":SetSession");
    log(STR("[MBPId] trying hook path: {}\n"), func_path);

    auto ids = UObjectGlobals::RegisterHook(func_path,
        [](UnrealScriptFunctionCallableContext&, void*) {},
        on_set_session_post,
        nullptr);
    g_hooked = true;
    log(STR("[MBPId] RegisterHook ids=({}, {})\n"), ids.first, ids.second);
}

} // namespace

auto scan_rows() -> void
{
    ensure_hook();
    prune_tagged_parents();
    refresh_blocklist_if_needed();

    std::vector<UObject*> rows;
    UObjectGlobals::FindAllOf(STR("ITM_ServerList_Entry_C"), rows);
    if (rows.empty()) return;

    std::string log_text;
    int tagged = 0;
    int host_ids = 0;

    for (UObject* row : rows)
    {
        if (!row) continue;

        UObject* name_widget   = get_object_prop(row, STR("TXT_ServerName"));
        UObject* region_widget = get_object_prop(row, STR("TXT_Region"));

        std::string name   = get_widget_text(name_widget, STR("Text"));
        std::string region = get_widget_text(region_widget, STR("Text"));
        std::string session = export_property(row, STR("Session"));

        std::string host_id;
        bool blocked = false;
        if (region_widget)
        {
            host_id = get_host_id(row);
            blocked = is_blocked(host_id);
            if (!host_id.empty()) ++host_ids;
        }

        log_text += name;
        log_text += "\t";
        log_text += region;
        log_text += "\t";
        log_text += host_id.empty() ? "-" : host_id;
        log_text += "\t";
        log_text += blocked ? "BLOCKED" : "-";
        log_text += "\t";

        // 诊断：父容器信息（每行都记，便于定位）
        {
            UObject* parent = region_widget ? call_get_parent(region_widget) : nullptr;
            std::string pcls = "null";
            int32 count = 0;
            int32 found = -1;
            if (parent)
            {
                if (parent->GetClassPrivate()) pcls = wstr_to_utf8(parent->GetClassPrivate()->GetFullName());
                count = call_get_children_count(parent);
                for (int32 i = 0; i < count; ++i)
                {
                    if (call_get_child_at(parent, i) == region_widget) { found = i; break; }
                }
            }
            log_text += pcls + " count=" + std::to_string(count) + " idx=" + std::to_string(found);
        }

        log_text += "\t";
        if (region_widget && region_widget->GetClassPrivate())
        {
            log_text += wstr_to_utf8(region_widget->GetClassPrivate()->GetFullName());
        }
        log_text += "\t";
        log_text += session;
        log_text += "\n";

        // hook 还没触发时（例如列表已经在屏幕上）也在这里兜底
        if (tag_row(row, &host_id, blocked ? 1 : 0)) ++tagged;
    }

    static std::string last_log;
    if (log_text != last_log)
    {
        std::ofstream out(data_file(L"rows.txt"), std::ios::binary | std::ios::trunc);
        if (out.is_open())
        {
            out.write(log_text.c_str(), static_cast<std::streamsize>(log_text.size()));
            out.close();
            if (out.good()) last_log = log_text;
        }
    }

    static int32 last_rows = -1;
    static int last_host_ids = -1;
    static int last_tagged = -1;
    static int last_hooked = -1;
    static std::size_t last_blocked_total = static_cast<std::size_t>(-1);
    const int32 row_count = static_cast<int32>(rows.size());
    const std::size_t blocked_total = blocked_count();
    if (row_count != last_rows || host_ids != last_host_ids || tagged != last_tagged
        || static_cast<int>(g_hooked) != last_hooked || blocked_total != last_blocked_total)
    {
        last_rows = row_count;
        last_host_ids = host_ids;
        last_tagged = tagged;
        last_hooked = static_cast<int>(g_hooked);
        last_blocked_total = blocked_total;
        log(STR("[MBPId] rows={} hostIds={} blockedRows={} hooked={} blockedTotal={}\n"),
            rows.size(), host_ids, tagged, g_hooked, blocked_total);
    }
}

} // namespace mbpid
