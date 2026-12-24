// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// ESC/Tab 玩家列表「主页」按钮 —— 按钮/URL 公共工具。
// 旧轮询实现（update_profile_buttons* / hover / 旧数据按钮等）已清理；
// 这里只保留现行事件驱动实现（card_panel.cpp）复用的工具。
#include "profile_legacy.hpp"

#include "ui_strings.hpp"

namespace mbpid
{

namespace
{

auto call_get_owning_player(UObject* widget) -> UObject*
{
    if (!widget) return nullptr;
    static UFunction* fn = find_ufunction(STR("/Script/UMG.UserWidget:GetOwningPlayer"));
    if (!fn) return nullptr;

    const int32 size = fn->GetParmsSize();
    std::vector<uint8_t> buf(static_cast<size_t>(size), 0);
    widget->ProcessEvent(fn, buf.data());

    FProperty* ret = fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find));
    return ret ? *reinterpret_cast<UObject**>(&buf[ret->GetOffset_Internal()]) : nullptr;
}

} // namespace

auto mbp_local_player_controller(UObject* world_context) -> UObject*
{
    static UFunction* fn = nullptr;
    static UObject* static_self = nullptr;
    if (!fn) fn = find_ufunction(STR("/Script/Engine.GameplayStatics:GetPlayerController"));
    if (!static_self) static_self = UObjectGlobals::StaticFindObject<UObject*>(nullptr, nullptr, STR("/Script/Engine.Default__GameplayStatics"));
    if (!fn || !static_self) return nullptr;

    const int32 size = fn->GetParmsSize();
    if (size <= 0) return nullptr;
    std::vector<uint8_t> buf(static_cast<size_t>(size), 0);

    FProperty* world_prop = fn->FindProperty(FName(STR("WorldContextObject"), FNAME_Find));
    FProperty* index_prop = fn->FindProperty(FName(STR("PlayerIndex"), FNAME_Find));
    FProperty* ret_prop   = fn->FindProperty(FName(STR("ReturnValue"), FNAME_Find));
    if (!world_prop || !index_prop || !ret_prop) return nullptr;

    *reinterpret_cast<UObject**>(&buf[world_prop->GetOffset_Internal()]) = world_context;
    *reinterpret_cast<int32*>(&buf[index_prop->GetOffset_Internal()]) = 0;

    static_self->ProcessEvent(fn, buf.data());
    return *reinterpret_cast<UObject**>(&buf[ret_prop->GetOffset_Internal()]);
}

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

    std::vector<uint8_t> buf(static_cast<size_t>(size), 0);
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

    *reinterpret_cast<UObject**>(&buf[world_prop->GetOffset_Internal()]) = entry;
    *reinterpret_cast<UClass**>(&buf[type_prop->GetOffset_Internal()]) = button_class;
    UObject* owner_player = call_get_owning_player(entry);
    if (!owner_player) owner_player = mbp_local_player_controller(entry);
    *reinterpret_cast<UObject**>(&buf[owner_prop->GetOffset_Internal()]) = owner_player;

    static_self->ProcessEvent(fn, buf.data());
    return *reinterpret_cast<UObject**>(&buf[ret_prop->GetOffset_Internal()]);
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
        std::vector<uint8_t> buf(static_cast<size_t>(size), 0);
        FProperty* p = nullptr;
        const TCHAR* names[] = { STR("ButtonText"), STR("InText"), STR("Text") };
        for (auto* n : names)
        {
            p = fn->FindProperty(FName(n, FNAME_Find));
            if (p) break;
        }
        if (p)
        {
            FText text(label.c_str());
            void* dst = p->ContainerPtrToValuePtr<void>(buf.data());
            if (dst)
            {
                p->CopyCompleteValue(dst, &text);
                button->ProcessEvent(fn, buf.data());
                p->DestroyValue(dst);
                return;
            }
        }
    }

    // 兜底：让 Basic_ButtonCutCorner 按 ButtonText 刷新显示
    StringType update_path = button_class->GetFullName();
    update_path += STR(":Update Look");
    UFunction* update_fn = find_ufunction(update_path.c_str());
    if (update_fn)
    {
        std::vector<uint8_t> buf(static_cast<size_t>(update_fn->GetParmsSize()), 0);
        button->ProcessEvent(update_fn, buf.data());
    }
}

auto open_steam_profile_overlay(const std::string& steam_id) -> bool
{
    if (!is_steam_id(steam_id)) return false;

    using SteamFriendsFn = void* (__cdecl*)();
    using ActivateOverlayToUserFn = void (__cdecl*)(void*, const char*, unsigned long long);
    static bool resolved = false;
    static SteamFriendsFn get_friends = nullptr;
    static ActivateOverlayToUserFn activate = nullptr;
    if (!resolved)
    {
        resolved = true;
        HMODULE steam = GetModuleHandleW(L"steam_api64.dll");
        if (steam)
        {
            get_friends = reinterpret_cast<SteamFriendsFn>(GetProcAddress(steam, "SteamAPI_SteamFriends_v017"));
            activate = reinterpret_cast<ActivateOverlayToUserFn>(
                GetProcAddress(steam, "SteamAPI_ISteamFriends_ActivateGameOverlayToUser"));
        }
    }
    if (!get_friends || !activate) return false;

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

    std::vector<uint8_t> buf(static_cast<size_t>(size), 0);
    FProperty* p = fn->FindProperty(FName(STR("URL"), FNAME_Find));
    if (!p) return;

    // URL 只包含 ASCII（Steam 社区资料固定前缀 + 17 位数字）。
    StringType w{ url.begin(), url.end() };
    FString f(w.c_str());
    void* dst = p->ContainerPtrToValuePtr<void>(buf.data());
    if (!dst) return;
    p->CopyCompleteValue(dst, &f);
    static_self->ProcessEvent(fn, buf.data());
    p->DestroyValue(dst);
}

} // namespace mbpid
