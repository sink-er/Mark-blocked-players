// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// MBPId 公共实现：路径推导、字符串转换、UObject 安全读取、UMG 反射调用。
// 业务无关，任何模块都可以调用；这里不持有模块自己的状态。
#include "common.hpp"

namespace mbpid
{

// ---------- 路径 ----------
namespace
{
auto mods_directory() -> const std::filesystem::path&
{
    static const std::filesystem::path dir = [] {
        std::filesystem::path path{UE4SSProgram::get_program().get_mods_directory()};
        if (path.empty())
        {
            wchar_t module_path[32768]{};
            if (GetModuleFileNameW(nullptr, module_path, static_cast<DWORD>(std::size(module_path))))
            {
                path = std::filesystem::path(module_path).parent_path() / L"ue4ss" / L"Mods";
            }
        }
        return path;
    }();
    return dir;
}
} // namespace

auto data_file(const wchar_t* name) -> std::wstring
{
    static const std::filesystem::path dir = mods_directory() / L"MBPId" / L"data";
    return (dir / name).wstring();
}

auto blocklist_fallback_file() -> const std::wstring&
{
    static const std::wstring path = (mods_directory() / L"MBPMarker" / L"data" / L"ignored.txt").wstring();
    return path;
}

auto game_config_directory() -> std::filesystem::path
{
    std::filesystem::path exe_dir{UE4SSProgram::get_program().get_game_executable_directory()};
    if (exe_dir.empty())
    {
        wchar_t module_path[32768]{};
        if (GetModuleFileNameW(nullptr, module_path, 32768))
        {
            exe_dir = std::filesystem::path(module_path).parent_path();
        }
    }
    // Some callers can hand us a path with a trailing separator.
    if (!exe_dir.empty() && exe_dir.filename().empty()) exe_dir = exe_dir.parent_path();
    return exe_dir.parent_path().parent_path() / L"Saved" / L"Config";
}

// ---------- 字符串 ----------
auto wstr_to_utf8(const StringType& w) -> std::string
{
    std::string out;
    out.reserve(w.size());
    const auto push_cp = [&out](unsigned int cp) {
        if (cp < 0x80)
        {
            out.push_back(static_cast<char>(cp));
        }
        else if (cp < 0x800)
        {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else if (cp < 0x10000)
        {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else
        {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    };

    constexpr unsigned int kReplacement = 0xFFFD;
    for (size_t i = 0; i < w.size(); ++i)
    {
        unsigned int cp = static_cast<unsigned int>(static_cast<unsigned short>(w[i]));
        if (cp >= 0xD800 && cp <= 0xDBFF)
        {
            if (i + 1 < w.size())
            {
                const unsigned int low = static_cast<unsigned int>(static_cast<unsigned short>(w[i + 1]));
                if (low >= 0xDC00 && low <= 0xDFFF)
                {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                }
                else
                {
                    cp = kReplacement;
                }
            }
            else
            {
                cp = kReplacement;
            }
        }
        else if (cp >= 0xDC00 && cp <= 0xDFFF)
        {
            cp = kReplacement; // 孤立的低代理项
        }
        push_cp(cp);
    }
    return out;
}

auto utf8_to_wstr(const std::string& s) -> std::wstring
{
    if (s.empty()) return {};
    const int length = static_cast<int>(s.size());
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), length, nullptr, 0);
    if (count <= 0)
    {
        count = MultiByteToWideChar(CP_UTF8, 0, s.data(), length, nullptr, 0);
    }
    if (count <= 0) return {};
    std::wstring out(static_cast<size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, s.data(), length, out.data(), count) <= 0) return {};
    return out;
}

auto fstring_to_utf8(const FString& str) -> std::string
{
    // FString 的数组包含结尾 NUL；只转换 Len() 个有效字符，避免诊断文本夹带 NUL。
    const int32 length = str.Len();
    const TCHAR* data = str.GetCharArray().GetData();
    if (length <= 0 || !data) return {};
    return wstr_to_utf8(StringType(data, static_cast<size_t>(length)));
}

auto trim_ascii(std::string s) -> std::string
{
    const auto is_space = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0';
    };
    size_t begin = 0;
    while (begin < s.size() && is_space(s[begin])) ++begin;
    size_t end = s.size();
    while (end > begin && is_space(s[end - 1])) --end;
    return s.substr(begin, end - begin);
}

auto lower_ascii(std::string s) -> std::string
{
    for (char& c : s)
    {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

auto is_steam_id(const std::string& id) -> bool
{
    if (id.size() != 17) return false;
    for (char c : id)
    {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

// ---------- UObject 安全访问 ----------
auto as_live_object(UObject* object) -> UObject*
{
    if (!object) return nullptr;
    FWeakObjectPtr weak(object);
    return weak.Get();
}

auto export_property(UObject* obj, const TCHAR* prop_name) -> std::string
{
    obj = as_live_object(obj);
    if (!obj) return {};
    auto* prop = obj->GetPropertyByNameInChain(prop_name);
    if (!prop) return {};
    FString text{};
    void* value_ptr = prop->ContainerPtrToValuePtr<void>(obj);
    if (!value_ptr) return {};
    prop->ExportTextItem(text, value_ptr, value_ptr, obj, 0);
    return fstring_to_utf8(text);
}

auto get_widget_text(UObject* obj, const TCHAR* prop_name) -> std::string
{
    obj = as_live_object(obj);
    if (!obj) return {};
    auto* prop = obj->GetPropertyByNameInChain(prop_name);
    if (!prop) return {};
    auto* value = prop->ContainerPtrToValuePtr<FText>(obj);
    if (!value) return {};
    return wstr_to_utf8(value->ToString());
}

auto set_widget_text(UObject* obj, const TCHAR* prop_name, const TCHAR* new_text) -> bool
{
    if (!obj) return false;
    auto* prop = obj->GetPropertyByNameInChain(prop_name);
    if (!prop) return false;
    void* dst = prop->ContainerPtrToValuePtr<void>(obj);
    if (!dst) return false;
    FText value(new_text);
    prop->CopyCompleteValue(dst, &value);
    return true;
}

auto get_object_prop(UObject* obj, const TCHAR* prop_name) -> UObject*
{
    obj = as_live_object(obj);
    if (!obj) return nullptr;
    auto* prop = obj->GetPropertyByNameInChain(prop_name);
    if (!prop) return nullptr;
    UObject** p = prop->ContainerPtrToValuePtr<UObject*>(obj);
    return p ? as_live_object(*p) : nullptr;
}

auto find_ufunction(const TCHAR* path) -> UFunction*
{
    return UObjectGlobals::StaticFindObject<UFunction*>(nullptr, nullptr, path);
}

auto copy_property_from(UObject* dst, UObject* src, const TCHAR* name) -> bool
{
    if (!dst || !src) return false;
    FProperty* dp = dst->GetPropertyByNameInChain(name);
    FProperty* sp = src->GetPropertyByNameInChain(name);
    if (!dp || !sp) return false;
    dp->CopyCompleteValue(dp->ContainerPtrToValuePtr<void>(dst), sp->ContainerPtrToValuePtr<void>(src));
    return true;
}

auto set_float_prop(UObject* obj, const TCHAR* name, float value) -> bool
{
    if (!obj) return false;
    FProperty* prop = obj->GetPropertyByNameInChain(name);
    if (!prop) return false;
    float* ptr = reinterpret_cast<float*>(prop->ContainerPtrToValuePtr<void>(obj));
    if (!ptr) return false;
    *ptr = value;
    return true;
}

auto get_float_prop(UObject* obj, const TCHAR* name, float& out) -> bool
{
    if (!obj) return false;
    FProperty* prop = obj->GetPropertyByNameInChain(name);
    if (!prop) return false;
    float* ptr = reinterpret_cast<float*>(prop->ContainerPtrToValuePtr<void>(obj));
    if (!ptr) return false;
    out = *ptr;
    return true;
}

auto slot_padding_left(UObject* slot) -> float
{
    if (!slot) return 0.0f;
    FProperty* pad = slot->GetPropertyByNameInChain(STR("Padding"));
    if (!pad) return 0.0f;
    const float* v = reinterpret_cast<const float*>(pad->ContainerPtrToValuePtr<void>(slot));
    return v ? v[0] : 0.0f;
}

// ---------- UMG 面板工具 ----------
namespace
{
// 这些 helper 位于 2~3 秒一次的扫描和菜单事件路径上。UFunction 只解析一次，
// 参数/返回值偏移在首次调用时缓存；小参数用栈缓冲，避免每次 ProcessEvent 都做
// FName/FindProperty 查找和堆分配。
struct ParamMeta
{
    UFunction* fn = nullptr;
    int32 parms_size = 0;
    int32 return_offset = -1;
    int32 return_size = 0;

    auto return_offset_valid(int32 min_size = 1) const -> bool
    {
        return return_offset >= 0 && return_size >= min_size
            && return_offset + return_size <= parms_size;
    }
};

auto resolve_param_meta(const TCHAR* fn_path, ParamMeta& meta, const TCHAR* return_name) -> void
{
    meta.fn = find_ufunction(fn_path);
    if (!meta.fn) return;
    meta.parms_size = meta.fn->GetParmsSize();
    if (meta.parms_size <= 0 || !return_name) return;
    if (FProperty* ret = meta.fn->FindProperty(FName(return_name, FNAME_Find)))
    {
        meta.return_offset = ret->GetOffset_Internal();
        meta.return_size = ret->GetSize();
    }
}

auto get_parent_meta() -> const ParamMeta&
{
    static const ParamMeta meta = [] {
        ParamMeta value;
        resolve_param_meta(STR("/Script/UMG.Widget:GetParent"), value, STR("ReturnValue"));
        return value;
    }();
    return meta;
}

auto children_count_meta() -> const ParamMeta&
{
    static const ParamMeta meta = [] {
        ParamMeta value;
        resolve_param_meta(STR("/Script/UMG.PanelWidget:GetChildrenCount"), value, STR("ReturnValue"));
        return value;
    }();
    return meta;
}

struct ChildAtMeta
{
    ParamMeta base;
    int32 index_offset = -1;
    int32 index_size = 0;

    auto valid() const -> bool
    {
        return base.fn && base.parms_size > 0
            && base.return_offset_valid(static_cast<int32>(sizeof(UObject*)))
            && index_offset >= 0 && index_size >= static_cast<int32>(sizeof(int32))
            && index_offset + index_size <= base.parms_size;
    }
};

auto child_at_meta() -> const ChildAtMeta&
{
    static const ChildAtMeta meta = [] {
        ChildAtMeta value;
        resolve_param_meta(STR("/Script/UMG.PanelWidget:GetChildAt"), value.base, STR("ReturnValue"));
        if (value.base.fn)
        {
            if (FProperty* p = value.base.fn->FindProperty(FName(STR("Index"), FNAME_Find)))
            {
                value.index_offset = p->GetOffset_Internal();
                value.index_size = p->GetSize();
            }
        }
        return value;
    }();
    return meta;
}

struct ObjectParamMeta
{
    ParamMeta base;
    int32 param_offset = -1;
    int32 param_size = 0;

    auto valid() const -> bool
    {
        return base.fn && base.parms_size > 0 && param_offset >= 0
            && param_size >= static_cast<int32>(sizeof(UObject*))
            && param_offset + param_size <= base.parms_size;
    }
};

auto resolve_object_param_meta(const TCHAR* fn_path, const TCHAR* param_name) -> ObjectParamMeta
{
    ObjectParamMeta meta;
    resolve_param_meta(fn_path, meta.base, nullptr);
    if (meta.base.fn)
    {
        if (FProperty* p = meta.base.fn->FindProperty(FName(param_name, FNAME_Find)))
        {
            meta.param_offset = p->GetOffset_Internal();
            meta.param_size = p->GetSize();
        }
    }
    return meta;
}

auto add_child_meta() -> const ObjectParamMeta&
{
    static const ObjectParamMeta meta = resolve_object_param_meta(STR("/Script/UMG.PanelWidget:AddChild"), STR("Content"));
    return meta;
}

auto remove_child_meta() -> const ObjectParamMeta&
{
    static const ObjectParamMeta meta = resolve_object_param_meta(STR("/Script/UMG.PanelWidget:RemoveChild"), STR("Content"));
    return meta;
}

struct VisibilityMeta
{
    ParamMeta base;
    int32 param_offset = -1;
    int32 param_size = 0;
};

auto visibility_meta() -> const VisibilityMeta&
{
    static const VisibilityMeta meta = [] {
        VisibilityMeta value;
        resolve_param_meta(STR("/Script/UMG.Widget:SetVisibility"), value.base, nullptr);
        if (value.base.fn)
        {
            if (FProperty* p = value.base.fn->FindProperty(FName(STR("InVisibility"), FNAME_Find)))
            {
                value.param_offset = p->GetOffset_Internal();
                value.param_size = p->GetSize();
            }
        }
        return value;
    }();
    return meta;
}
} // namespace

auto call_get_parent(UObject* widget) -> UObject*
{
    const ParamMeta& meta = get_parent_meta();
    if (!widget || !meta.fn || !meta.return_offset_valid(static_cast<int32>(sizeof(UObject*)))) return nullptr;
    CallBuffer buf(meta.parms_size);
    widget->ProcessEvent(meta.fn, buf.data);
    return *reinterpret_cast<UObject**>(buf.data + meta.return_offset);
}

auto call_get_children_count(UObject* panel) -> int32
{
    const ParamMeta& meta = children_count_meta();
    if (!panel || !meta.fn || !meta.return_offset_valid(static_cast<int32>(sizeof(int32)))) return 0;
    CallBuffer buf(meta.parms_size);
    panel->ProcessEvent(meta.fn, buf.data);
    return *reinterpret_cast<int32*>(buf.data + meta.return_offset);
}

auto call_get_child_at(UObject* panel, int32 index) -> UObject*
{
    const ChildAtMeta& meta = child_at_meta();
    if (!panel || !meta.valid()) return nullptr;
    CallBuffer buf(meta.base.parms_size);
    *reinterpret_cast<int32*>(buf.data + meta.index_offset) = index;
    panel->ProcessEvent(meta.base.fn, buf.data);
    return *reinterpret_cast<UObject**>(buf.data + meta.base.return_offset);
}

auto call_add_child(UObject* panel, UObject* child) -> bool
{
    const ObjectParamMeta& meta = add_child_meta();
    if (!panel || !child || !meta.valid()) return false;
    CallBuffer buf(meta.base.parms_size);
    *reinterpret_cast<UObject**>(buf.data + meta.param_offset) = child;
    panel->ProcessEvent(meta.base.fn, buf.data);
    return true;
}

auto call_remove_child(UObject* panel, UObject* child) -> bool
{
    const ObjectParamMeta& meta = remove_child_meta();
    if (!panel || !child || !meta.valid()) return false;
    CallBuffer buf(meta.base.parms_size);
    *reinterpret_cast<UObject**>(buf.data + meta.param_offset) = child;
    panel->ProcessEvent(meta.base.fn, buf.data);
    return true;
}

auto is_panel_class(UObject* obj) -> bool
{
    static UClass* panel_class = nullptr;
    if (!panel_class) panel_class = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, STR("/Script/UMG.PanelWidget"));
    return obj && panel_class && obj->IsA(panel_class);
}

auto set_widget_visibility(UObject* widget, uint8 visibility) -> bool
{
    if (!widget) return false;

    // 先直接写 Visibility 属性，保证即使 UFunction 不可用也能生效
    FProperty* prop = widget->GetPropertyByNameInChain(STR("Visibility"));
    if (prop)
    {
        uint8* value = reinterpret_cast<uint8*>(prop->ContainerPtrToValuePtr<void>(widget));
        if (value) *value = visibility;
    }

    const VisibilityMeta& meta = visibility_meta();
    if (!meta.base.fn) return prop != nullptr;
    if (meta.param_offset < 0 || meta.param_size < static_cast<int32>(sizeof(uint8))
        || meta.param_offset + meta.param_size > meta.base.parms_size) return prop != nullptr;

    CallBuffer buf(meta.base.parms_size);
    *reinterpret_cast<uint8*>(buf.data + meta.param_offset) = visibility;
    widget->ProcessEvent(meta.base.fn, buf.data);
    return true;
}

auto find_widget_in_tree(UObject* widget, const TCHAR* target, int depth) -> UObject*
{
    if (!widget || depth > 16) return nullptr;
    if (widget->GetName() == target) return widget;

    UObject* tree = get_object_prop(widget, STR("WidgetTree"));
    if (tree)
    {
        UObject* root = get_object_prop(tree, STR("RootWidget"));
        if (root && root != widget)
        {
            UObject* found = find_widget_in_tree(root, target, depth + 1);
            if (found) return found;
        }
    }

    if (is_panel_class(widget))
    {
        const int32 count = call_get_children_count(widget);
        for (int32 i = 0; i < count; ++i)
        {
            UObject* child = call_get_child_at(widget, i);
            if (!child || child == widget) continue;
            UObject* found = find_widget_in_tree(child, target, depth + 1);
            if (found) return found;
        }
    }
    return nullptr;
}

} // namespace mbpid
