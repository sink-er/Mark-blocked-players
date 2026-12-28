// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// 按钮 / URL 公共工具 + UMG 反射小工具 + 切角按钮点击分发。
#include "profile_common.hpp"

#include "ui_strings.hpp"

namespace mbpid
{

namespace
{

const TCHAR* kBasicButtonClassPath =
    STR("/Game/UI/Art/WidgetParts/Basic_ButtonCutCorner.Basic_ButtonCutCorner_C");

struct OwningPlayerMeta
{
    UFunction* fn = nullptr;
    int32 size = 0;
    int32 ret_offset = -1;
    int32 ret_size = 0;
};

auto owning_player_meta() -> const OwningPlayerMeta&
{
    static const OwningPlayerMeta meta = [] {
        OwningPlayerMeta value;
        value.fn = find_ufunction(STR("/Script/UMG.UserWidget:GetOwningPlayer"));
        if (!value.fn) return value;
        value.size = value.fn->GetParmsSize();
        if (FProperty* ret = value.fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find)))
        {
            value.ret_offset = ret->GetOffset_Internal();
            value.ret_size = ret->GetSize();
        }
        return value;
    }();
    return meta;
}

auto call_get_owning_player(UObject* widget) -> UObject*
{
    const OwningPlayerMeta& meta = owning_player_meta();
    if (!widget || !meta.fn || meta.size <= 0 || meta.ret_offset < 0
        || meta.ret_size < static_cast<int32>(sizeof(UObject*))
        || meta.ret_offset + meta.ret_size > meta.size) return nullptr;
    CallBuffer buf(meta.size);
    widget->ProcessEvent(meta.fn, buf.data);
    return *reinterpret_cast<UObject**>(buf.data + meta.ret_offset);
}

struct LocalControllerMeta
{
    UFunction* fn = nullptr;
    UObject* static_self = nullptr;
    int32 size = 0;
    int32 world_offset = -1;
    int32 world_size = 0;
    int32 index_offset = -1;
    int32 index_size = 0;
    int32 ret_offset = -1;
    int32 ret_size = 0;
};

auto local_controller_meta() -> const LocalControllerMeta&
{
    static const LocalControllerMeta meta = [] {
        LocalControllerMeta value;
        value.fn = find_ufunction(STR("/Script/Engine.GameplayStatics:GetPlayerController"));
        value.static_self = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
        if (!value.fn) return value;
        value.size = value.fn->GetParmsSize();
        if (FProperty* p = value.fn->FindProperty(FName(STR("WorldContextObject"), FNAME_Find)))
        {
            value.world_offset = p->GetOffset_Internal();
            value.world_size = p->GetSize();
        }
        if (FProperty* p = value.fn->FindProperty(FName(STR("PlayerIndex"), FNAME_Find)))
        {
            value.index_offset = p->GetOffset_Internal();
            value.index_size = p->GetSize();
        }
        if (FProperty* p = value.fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find)))
        {
            value.ret_offset = p->GetOffset_Internal();
            value.ret_size = p->GetSize();
        }
        return value;
    }();
    return meta;
}

auto mbp_local_player_controller(UObject* world_context) -> UObject*
{
    const LocalControllerMeta& meta = local_controller_meta();
    if (!meta.fn || !meta.static_self || meta.size <= 0
        || meta.world_offset < 0 || meta.world_size < static_cast<int32>(sizeof(UObject*))
        || meta.world_offset + meta.world_size > meta.size
        || meta.index_offset < 0 || meta.index_size < static_cast<int32>(sizeof(int32))
        || meta.index_offset + meta.index_size > meta.size
        || meta.ret_offset < 0 || meta.ret_size < static_cast<int32>(sizeof(UObject*))
        || meta.ret_offset + meta.ret_size > meta.size) return nullptr;
    CallBuffer buf(meta.size);
    *reinterpret_cast<UObject**>(buf.data + meta.world_offset) = world_context;
    *reinterpret_cast<int32*>(buf.data + meta.index_offset) = 0;
    meta.static_self->ProcessEvent(meta.fn, buf.data);
    return *reinterpret_cast<UObject**>(buf.data + meta.ret_offset);
}

std::mutex g_click_handlers_mutex;
std::vector<BasicButtonClickHandler> g_click_handlers;

auto dispatch_button_click(UObject* button) -> void
{
    if (!button) return;
    std::vector<BasicButtonClickHandler> handlers;
    {
        std::lock_guard<std::mutex> lock(g_click_handlers_mutex);
        handlers = g_click_handlers;
    }
    for (const auto handler : handlers)
    {
        try { handler(button); } catch (...) {}
    }
}

auto on_button_click_post(UnrealScriptFunctionCallableContext& ctx, void*) -> void
{
    dispatch_button_click(ctx.Context);
}

auto on_button_click_pre(UnrealScriptFunctionCallableContext&, void*) -> void {}

auto hook_button_function(UClass* cls, const TCHAR* func_name) -> bool
{
    if (!cls) return false;
    StringType path = cls->GetPathName();
    path += STR(":");
    path += func_name;
    UFunction* fn = find_ufunction(path.c_str());
    if (!fn) return false;
    try
    {
        UObjectGlobals::RegisterHook(fn, on_button_click_pre, on_button_click_post, nullptr);
        return true;
    }
    catch (const std::exception& e)
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            const std::wstring message = utf8_to_wstr(e.what());
            log(STR("[MBPId] basic button hook failed: {}\n"), message.c_str());
        }
        return false;
    }
    catch (...)
    {
        static bool logged = false;
        if (!logged)
        {
            logged = true;
            log(STR("[MBPId] basic button hook failed with unknown exception\n"));
        }
        return false;
    }
}

} // namespace

auto create_profile_button(UObject* entry, UClass* button_class) -> UObject*
{
    if (!entry || !button_class) return nullptr;

    static UFunction* fn = nullptr;
    static UObject* static_self = nullptr;
    static bool logged = false;
    if (!fn) fn = find_ufunction(STR("/Script/UMG.WidgetBlueprintLibrary:Create"));
    if (!static_self) static_self = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/UMG.Default__WidgetBlueprintLibrary"));
    if (!fn || !static_self)
    {
        if (!logged)
        {
            log(STR("[MBPId] profile Create unavailable (fn={} self={})\n"),
                fn != nullptr, static_self != nullptr);
            logged = true;
        }
        return nullptr;
    }

    const int32 size = fn->GetParmsSize();
    if (size <= 0) return nullptr;

    CallBuffer buf(size);
    FProperty* world_prop = fn->FindProperty(FName(STR("WorldContextObject"), FNAME_Find));
    FProperty* type_prop = fn->FindProperty(FName(STR("WidgetType"), FNAME_Find));
    FProperty* owner_prop = fn->FindProperty(FName(STR("OwningPlayer"), FNAME_Find));
    FProperty* ret_prop = fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find));
    if (!world_prop || !type_prop || !owner_prop || !ret_prop)
    {
        if (!logged)
        {
            log(STR("[MBPId] profile Create params missing\n"));
            logged = true;
        }
        return nullptr;
    }

    const int32 world_off = world_prop->GetOffset_Internal();
    const int32 type_off = type_prop->GetOffset_Internal();
    const int32 owner_off = owner_prop->GetOffset_Internal();
    const int32 ret_off = ret_prop->GetOffset_Internal();
    const int32 ptr_size = static_cast<int32>(sizeof(UObject*));
    if (world_off < 0 || world_prop->GetSize() < ptr_size || world_off + world_prop->GetSize() > size
        || type_off < 0 || type_prop->GetSize() < ptr_size || type_off + type_prop->GetSize() > size
        || owner_off < 0 || owner_prop->GetSize() < ptr_size || owner_off + owner_prop->GetSize() > size
        || ret_off < 0 || ret_prop->GetSize() < ptr_size || ret_off + ret_prop->GetSize() > size) return nullptr;

    *reinterpret_cast<UObject**>(buf.data + world_off) = entry;
    *reinterpret_cast<UClass**>(buf.data + type_off) = button_class;
    UObject* owner_player = call_get_owning_player(entry);
    if (!owner_player) owner_player = mbp_local_player_controller(entry);
    *reinterpret_cast<UObject**>(buf.data + owner_off) = owner_player;

    static_self->ProcessEvent(fn, buf.data);
    return *reinterpret_cast<UObject**>(buf.data + ret_off);
}

auto set_profile_button_text(UObject* button, UClass* button_class) -> void
{
    set_cutcorner_button_text(button, button_class, ui_strings().profile_button);
}

auto set_cutcorner_button_text(UObject* button, UClass* button_class, const std::wstring& label) -> void
{
    if (!button || !button_class) return;

    set_widget_text(button, STR("ButtonText"), label.c_str());

    StringType path = button_class->GetFullName();
    path += STR(":SetButtonText");
    UFunction* fn = find_ufunction(path.c_str());
    if (fn)
    {
        const int32 size = fn->GetParmsSize();
        if (size > 0)
        {
            CallBuffer buf(size);
            FProperty* p = nullptr;
            const TCHAR* names[] = { STR("ButtonText"), STR("InText"), STR("Text") };
            for (auto* n : names)
            {
                p = fn->FindProperty(FName(n, FNAME_Find));
                if (p) break;
            }
            if (p)
            {
                const int32 offset = p->GetOffset_Internal();
                if (offset >= 0 && offset + p->GetSize() <= size)
                {
                    FText text(label.c_str());
                    void* dst = buf.data + offset;
                    p->CopyCompleteValue(dst, &text);
                    button->ProcessEvent(fn, buf.data);
                    p->DestroyValue(dst);
                    return;
                }
            }
        }
    }

    // 兜底：让 Basic_ButtonCutCorner 按 ButtonText 刷新显示
    StringType update_path = button_class->GetFullName();
    update_path += STR(":Update Look");
    UFunction* update_fn = find_ufunction(update_path.c_str());
    if (update_fn)
    {
        const int32 size = update_fn->GetParmsSize();
        CallBuffer buf(size > 0 ? size : 0);
        button->ProcessEvent(update_fn, buf.data);
    }
}

auto open_steam_profile_overlay(const std::string& steam_id) -> bool
{
    if (!is_steam_id(steam_id)) return false;

    using SteamFriendsFn = void* (__cdecl*)();
    using ActivateOverlayToUserFn = void (__cdecl*)(void*, const char*, unsigned long long);
    static SteamFriendsFn get_friends = nullptr;
    static ActivateOverlayToUserFn activate = nullptr;
    if (!get_friends || !activate)
    {
        HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
        if (!steam) return false;
        get_friends = reinterpret_cast<SteamFriendsFn>(
            GetProcAddress(steam, "SteamAPI_SteamFriends_v017"));
        activate = reinterpret_cast<ActivateOverlayToUserFn>(
            GetProcAddress(steam, "SteamAPI_ISteamFriends_ActivateGameOverlayToUser"));
        if (!get_friends || !activate) return false;
    }

    void* friends = get_friends();
    if (!friends) return false;
    const unsigned long long id = std::strtoull(steam_id.c_str(), nullptr, 10);
    if (id == 0) return false;
    activate(friends, "steamid", id);
    return true;
}

auto launch_url(const std::string& url) -> void
{
    if (url.empty()) return;

    static UFunction* fn = nullptr;
    static UObject* static_self = nullptr;
    static bool logged = false;
    if (!fn) fn = find_ufunction(STR("/Script/Engine.KismetSystemLibrary:LaunchURL"));
    if (!static_self) static_self = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__KismetSystemLibrary"));
    if (!fn || !static_self)
    {
        if (!logged)
        {
            log(STR("[MBPId] LaunchURL unavailable (fn={} self={})\n"),
                fn != nullptr, static_self != nullptr);
            logged = true;
        }
        return;
    }

    const int32 size = fn->GetParmsSize();
    if (size <= 0) return;

    CallBuffer buf(size);
    FProperty* p = fn->FindProperty(FName(STR("URL"), FNAME_Find));
    if (!p) return;

    // URL 只包含 ASCII（Steam 社区资料固定前缀 + 17 位数字）。
    StringType w{ url.begin(), url.end() };
    FString f(w.c_str());
    const int32 offset = p->GetOffset_Internal();
    if (offset < 0 || offset + p->GetSize() > size) return;
    void* dst = buf.data + offset;
    p->CopyCompleteValue(dst, &f);
    static_self->ProcessEvent(fn, buf.data);
    p->DestroyValue(dst);
}

namespace
{

auto call_umg_bool(UObject* obj, const TCHAR* fn_path, const TCHAR* param, bool value) -> bool
{
    if (!obj) return false;
    UFunction* fn = find_ufunction(fn_path);
    if (!fn) return false;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return false;
    FProperty* p = fn->FindProperty(FName(param, FNAME_Find));
    if (!p) return false;
    const int32 offset = p->GetOffset_Internal();
    if (p->GetSize() < static_cast<int32>(sizeof(bool))
        || offset < 0 || offset + static_cast<int32>(sizeof(bool)) > size) return false;
    CallBuffer buf(size);
    *reinterpret_cast<bool*>(buf.data + offset) = value;
    obj->ProcessEvent(fn, buf.data);
    return true;
}

auto call_umg_int(UObject* obj, const TCHAR* fn_path, const TCHAR* param, int32 value) -> bool
{
    if (!obj) return false;
    UFunction* fn = find_ufunction(fn_path);
    if (!fn) return false;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return false;
    FProperty* p = fn->FindProperty(FName(param, FNAME_Find));
    if (!p) return false;
    const int32 offset = p->GetOffset_Internal();
    if (p->GetSize() < static_cast<int32>(sizeof(int32))
        || offset < 0 || offset + static_cast<int32>(sizeof(int32)) > size) return false;
    CallBuffer buf(size);
    *reinterpret_cast<int32*>(buf.data + offset) = value;
    obj->ProcessEvent(fn, buf.data);
    return true;
}

} // namespace

auto call_umg_floats(UObject* obj, const TCHAR* fn_path, const TCHAR* param,
                     const float* values, int count) -> bool
{
    if (!obj || !values || count <= 0) return false;
    UFunction* fn = find_ufunction(fn_path);
    if (!fn) return false;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return false;
    FProperty* p = fn->FindProperty(FName(param, FNAME_Find));
    if (!p) return false;
    const int32 offset = p->GetOffset_Internal();
    const int32 bytes = count * static_cast<int32>(sizeof(float));
    if (p->GetSize() < bytes || offset < 0 || offset + bytes > size) return false;
    CallBuffer buf(size);
    std::memcpy(buf.data + offset, values, static_cast<size_t>(bytes));
    obj->ProcessEvent(fn, buf.data);
    return true;
}

auto sizebox_call(UObject* sizer, const TCHAR* func, const TCHAR* param, float value) -> bool
{
    if (!sizer) return false;
    StringType path = STR("/Script/UMG.SizeBox:");
    path += func;
    UFunction* fn = find_ufunction(path.c_str());
    if (!fn) return false;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return false;
    FProperty* p = fn->FindProperty(FName(param, FNAME_Find));
    if (!p) return false;
    const int32 offset = p->GetOffset_Internal();
    if (p->GetSize() < static_cast<int32>(sizeof(float))
        || offset < 0 || offset + static_cast<int32>(sizeof(float)) > size) return false;
    CallBuffer buf(size);
    *reinterpret_cast<float*>(buf.data + offset) = value;
    sizer->ProcessEvent(fn, buf.data);
    return true;
}

auto set_button_font_size(UObject* button, UClass* button_class, int font_size) -> void
{
    if (!button || !button_class) return;
    StringType path = button_class->GetPathName();
    path += STR(":SetFontSize");
    UFunction* fn = find_ufunction(path.c_str());
    if (!fn) return;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return;
    FProperty* p = fn->FindProperty(FName(STR("FontSize"), FNAME_Find));
    if (!p) p = fn->FindProperty(FName(STR("InFontSize"), FNAME_Find));
    if (!p) return;
    const int32 offset = p->GetOffset_Internal();
    if (p->GetSize() < static_cast<int32>(sizeof(int32))
        || offset < 0 || offset + static_cast<int32>(sizeof(int32)) > size) return;
    CallBuffer buf(size);
    *reinterpret_cast<int32*>(buf.data + offset) = font_size;
    button->ProcessEvent(fn, buf.data);
}

auto update_button_look(UObject* button, UClass* button_class) -> bool
{
    if (!button || !button_class) return false;
    StringType path = button_class->GetPathName();
    path += STR(":Update Look");
    UFunction* fn = find_ufunction(path.c_str());
    if (!fn) return false;
    const int32 size = fn->GetParmsSize();
    CallBuffer buf(size > 0 ? size : 0);
    button->ProcessEvent(fn, buf.data);
    return true;
}

auto set_slot_padding(UObject* widget, float left, float top, float right, float bottom) -> void
{
    if (!widget) return;
    UObject* slot = get_object_prop(widget, STR("Slot"));
    if (!slot) return;
    UClass* slot_cls = slot->GetClassPrivate();
    if (!slot_cls) return;
    StringType path = STR("/Script/UMG.");
    path += slot_cls->GetName();
    path += STR(":SetPadding");
    UFunction* fn = find_ufunction(path.c_str());
    if (!fn) return;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return;
    FProperty* p = fn->FindProperty(FName(STR("InPadding"), FNAME_Find));
    if (!p) p = fn->FindProperty(FName(STR("Padding"), FNAME_Find));
    if (!p) return;
    const int32 offset = p->GetOffset_Internal();
    const int32 need = static_cast<int32>(4 * sizeof(float));
    if (p->GetSize() < need || offset < 0 || offset + need > size) return;
    CallBuffer buf(size);
    float* margin = reinterpret_cast<float*>(buf.data + offset);
    margin[0] = left;
    margin[1] = top;
    margin[2] = right;
    margin[3] = bottom;
    slot->ProcessEvent(fn, buf.data);
}

auto add_widget_to_canvas(UObject* canvas, UObject* child, int32 z_order) -> UObject*
{
    if (!canvas || !child) return nullptr;
    UFunction* fn = find_ufunction(STR("/Script/UMG.CanvasPanel:AddChildToCanvas"));
    if (!fn) return nullptr;
    const int32 size = fn->GetParmsSize();
    if (size <= 0) return nullptr;
    FProperty* content = fn->FindProperty(FName(STR("Content"), FNAME_Find));
    FProperty* ret = fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find));
    if (!content || !ret) return nullptr;
    const int32 content_off = content->GetOffset_Internal();
    const int32 ret_off = ret->GetOffset_Internal();
    if (content_off < 0 || content->GetSize() < static_cast<int32>(sizeof(UObject*))
        || content_off + content->GetSize() > size) return nullptr;
    if (ret_off < 0 || ret->GetSize() < static_cast<int32>(sizeof(UObject*))
        || ret_off + ret->GetSize() > size) return nullptr;

    CallBuffer buf(size);
    *reinterpret_cast<UObject**>(buf.data + content_off) = child;
    canvas->ProcessEvent(fn, buf.data);
    UObject* slot = *reinterpret_cast<UObject**>(buf.data + ret_off);
    if (!slot) return nullptr;
    call_umg_bool(slot, STR("/Script/UMG.CanvasPanelSlot:SetAutoSize"), STR("InbAutoSize"), true);
    call_umg_int(slot, STR("/Script/UMG.CanvasPanelSlot:SetZOrder"), STR("InZOrder"), z_order);
    return slot;
}

auto set_canvas_slot_layout(UObject* slot, const float anchors[4],
                            const float alignment[2], const float position[2]) -> void
{
    if (!slot) return;
    call_umg_floats(slot, STR("/Script/UMG.CanvasPanelSlot:SetAnchors"), STR("InAnchors"), anchors, 4);
    call_umg_floats(slot, STR("/Script/UMG.CanvasPanelSlot:SetAlignment"), STR("InAlignment"), alignment, 2);
    call_umg_floats(slot, STR("/Script/UMG.CanvasPanelSlot:SetPosition"), STR("InPosition"), position, 2);
}

auto apply_widget_translation(UObject* widget, float x, float y) -> bool
{
    if (!widget) return false;
    if (x == 0.0f && y == 0.0f) return true;

    const float translation[2] = { x, y };
    if (call_umg_floats(widget, STR("/Script/UMG.Widget:SetRenderTranslation"),
                        STR("Translation"), translation, 2))
        return true;

    // 兜底：直接写 RenderTransform.Translation（FVector2D，两个 float）。
    FProperty* transform_prop = widget->GetPropertyByNameInChain(STR("RenderTransform"));
    FStructProperty* struct_prop = CastField<FStructProperty>(transform_prop);
    if (!struct_prop) return false;
    UScriptStruct* transform_struct = struct_prop->GetStruct();
    if (!transform_struct) return false;
    FProperty* translation_prop = transform_struct->FindProperty(FName(STR("Translation"), FNAME_Find));
    if (!translation_prop || translation_prop->GetSize() < static_cast<int32>(sizeof(translation))) return false;
    const int32 offset = translation_prop->GetOffset_Internal();
    if (offset < 0 || offset + static_cast<int32>(sizeof(translation)) > struct_prop->GetSize()) return false;
    uint8* transform_ptr = static_cast<uint8*>(transform_prop->ContainerPtrToValuePtr<void>(widget));
    if (!transform_ptr) return false;
    std::memcpy(transform_ptr + offset, translation, sizeof(translation));
    return true;
}

auto remove_widget_from_parent(UObject* widget) -> void
{
    if (!widget) return;
    static UFunction* fn = find_ufunction(STR("/Script/UMG.Widget:RemoveFromParent"));
    if (!fn) return;
    const int32 size = fn->GetParmsSize();
    CallBuffer buf(size > 0 ? size : 0);
    widget->ProcessEvent(fn, buf.data);
}

auto register_basic_button_click_handler(BasicButtonClickHandler handler) -> void
{
    if (!handler) return;
    std::lock_guard<std::mutex> lock(g_click_handlers_mutex);
    for (const auto existing : g_click_handlers)
    {
        if (existing == handler) return;
    }
    g_click_handlers.push_back(handler);
}

auto ensure_basic_button_click_hooks() -> bool
{
    static bool installed = false;
    if (installed) return true;
    static auto last_attempt = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (last_attempt.time_since_epoch().count() != 0
        && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_attempt).count() < 1000)
        return false;
    last_attempt = now;

    UClass* cls = UObjectGlobals::StaticFindObject<UClass*>(nullptr, nullptr, kBasicButtonClassPath);
    if (!cls) return false;

    const bool click = hook_button_function(cls, STR("Click"));
    const bool bndevt = hook_button_function(
        cls, STR("BndEvt__Button_0_K2Node_ComponentBoundEvent_0_OnButtonClickedEvent__DelegateSignature"));
    if (click || bndevt) installed = true;
    return installed;
}

} // namespace mbpid
