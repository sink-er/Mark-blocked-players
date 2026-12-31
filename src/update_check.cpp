// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
#include "update_check.hpp"

#include "common.hpp"
#include "ui_strings.hpp"
#include "update_file_io.hpp"
#include "update_http.hpp"
#include "update_logic.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mbpid
{
namespace
{

constexpr wchar_t kSenderName[] = L"MBPId";
constexpr unsigned char kSenderTypeModder = 5; // EChatSenderType::Modder
constexpr std::size_t kMaxReleaseResponseBytes = 64 * 1024;
constexpr std::size_t kMaxStateFileBytes = 1024;
constexpr std::size_t kMaxConfigFileBytes = 4096;
constexpr wchar_t kRequestHeaders[] =
    L"Accept: application/vnd.github+json\r\n"
    L"X-GitHub-Api-Version: 2022-11-28\r\n";

struct CheckOutcome
{
    enum class Status
    {
        None,
        UpdateAvailable,
        UpToDate,
        Failed,
    };

    Status status = Status::None;
    std::string latest_display;
    std::string error_kind = "none";
    std::string error_detail;
    unsigned long http_status = 0;
    unsigned long win_error = 0;
    std::int64_t attempt_utc = 0;
    int attempts = 0;
    // Worker collects log lines and the game thread emits them when joining,
    // so DynamicOutput is only ever written from the game thread.
    std::vector<std::string> log_lines;
};

std::atomic<bool> g_result_ready{false};
std::mutex g_result_mutex;
CheckOutcome g_result;
std::jthread g_worker;

// 以下变量只在游戏线程读写。
bool g_enabled = true;
bool g_was_in_space_rig = false;
std::string g_pending_notice_latest;
std::wstring g_pending_failure_text;
std::string g_pending_failure_error;
bool g_state_write_failure_logged = false;
bool g_state_read_failure_logged = false;
bool g_status_write_failure_logged = false;
bool g_chat_unavailable_logged = false;

auto wide(const std::string& text) -> std::wstring
{
    return utf8_to_wstr(text);
}

auto now_utc() -> std::int64_t
{
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

auto sanitize_for_log(std::string_view text) -> std::string
{
    std::string out;
    const std::size_t limit = std::min<std::size_t>(text.size(), 80);
    out.reserve(limit);
    for (std::size_t i = 0; i < limit; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        out.push_back(c >= 0x20 && c < 0x7F ? static_cast<char>(c) : '?');
    }
    if (text.size() > limit) out += "...";
    return out;
}

auto stop_aware_sleep(std::chrono::milliseconds duration, std::stop_token stop) -> bool
{
    const auto deadline = std::chrono::steady_clock::now() + duration;
    for (;;)
    {
        if (stop.stop_requested()) return false;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return true;
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now);
        std::this_thread::sleep_for(std::min(remaining, std::chrono::milliseconds(50)));
    }
}

auto write_file_text_atomic(const std::wstring& final_path, const std::string& content) -> bool
{
    const std::wstring temp_path = final_path + L".tmp";
    const std::filesystem::path dir = std::filesystem::path(final_path).parent_path();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;

    {
        std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good())
        {
            out.close();
            DeleteFileW(temp_path.c_str());
            return false;
        }
    }
    if (!MoveFileExW(temp_path.c_str(), final_path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        DeleteFileW(temp_path.c_str());
        return false;
    }
    return true;
}

auto write_state_file_atomic(std::int64_t attempt_utc) -> bool
{
    return write_file_text_atomic(data_file(L"update_state.txt"),
                                  update::format_last_attempt_state(attempt_utc));
}

auto write_status_snapshot(const update::StatusSnapshot& snapshot) -> void
{
    if (write_file_text_atomic(data_file(L"update_status.txt"), update::format_status_snapshot(snapshot)))
        return;
    if (g_status_write_failure_logged) return;
    g_status_write_failure_logged = true;
    log(STR("[MBPId] update check could not write data/update_status.txt\n"));
}

auto debug_notice_enabled() -> bool
{
    const DWORD attrs = GetFileAttributesW(data_file(L"update_debug.txt").c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

auto is_in_space_rig_now() -> bool
{
    std::vector<UObject*> states;
    UObjectGlobals::FindAllOf(STR("PlayerState"), states);
    for (UObject* raw : states)
    {
        UObject* state = as_live_object(raw);
        if (!state) continue;
        UClass* cls = state->GetClassPrivate();
        if (!cls) continue;
        const std::string cls_name = wstr_to_utf8(StringType(cls->GetName()));
        if (cls_name.find("SpaceRig") == std::string::npos) continue;
        if (cls_name.find("PlayerState") == std::string::npos) continue;
        const std::string path = wstr_to_utf8(StringType(state->GetPathName()));
        if (path.find("PersistentLevel") == std::string::npos) continue;
        return true;
    }
    return false;
}

auto run_update_attempts(std::stop_token stop) -> CheckOutcome
{
    CheckOutcome outcome;
    const auto note = [&outcome](std::string line) {
        outcome.log_lines.push_back(std::move(line));
    };
    const auto current_version = update::parse_version(MBPID_VERSION);
    if (!current_version)
    {
        outcome.status = CheckOutcome::Status::Failed;
        outcome.error_kind = "config";
        outcome.error_detail = "invalid compiled MBPID_VERSION";
        note("disabled: invalid compiled version '" + std::string(MBPID_VERSION) + "'");
        return outcome;
    }

    const update::HttpEndpoint endpoint{kUpdateApiHost, kUpdateApiPath, 443, true};
    const std::wstring user_agent = L"MBPId/" + wide(MBPID_VERSION) + L" (GitHub update check)";

    for (int attempt = 1; attempt <= update::kMaxAttempts; ++attempt)
    {
        if (stop.stop_requested())
        {
            outcome.status = CheckOutcome::Status::None;
            return outcome;
        }
        outcome.attempts = attempt;
        update::HttpGetResult response =
            update::http_get(endpoint, user_agent, kRequestHeaders, kMaxReleaseResponseBytes, stop);
        if (response.kind == update::HttpGetResult::Kind::Cancelled)
        {
            outcome.status = CheckOutcome::Status::None;
            return outcome;
        }
        outcome.http_status = response.http_status;
        outcome.win_error = response.win_error;

        if (response.kind == update::HttpGetResult::Kind::Ok)
        {
            outcome.error_kind = "none";
            outcome.error_detail.clear();
            const auto tag = update::extract_latest_tag(response.body);
            if (!tag)
            {
                outcome.status = CheckOutcome::Status::Failed;
                outcome.error_kind = "invalid_json";
                outcome.error_detail = "invalid GitHub release JSON (missing or malformed tag_name)";
                note("failed: " + outcome.error_detail + " (attempt " + std::to_string(attempt) + "/"
                     + std::to_string(update::kMaxAttempts) + ")");
                return outcome;
            }
            const auto latest = update::parse_version(*tag);
            if (!latest)
            {
                outcome.status = CheckOutcome::Status::Failed;
                outcome.error_kind = "invalid_tag";
                outcome.error_detail = "invalid release tag '" + sanitize_for_log(*tag) + "'";
                note("failed: " + outcome.error_detail + " (attempt " + std::to_string(attempt) + "/"
                     + std::to_string(update::kMaxAttempts) + ")");
                return outcome;
            }
            outcome.latest_display = update::format_version(*latest);
            if (update::is_newer(*latest, *current_version))
            {
                outcome.status = CheckOutcome::Status::UpdateAvailable;
                note("newer version " + outcome.latest_display + " available (current v"
                     + std::string(MBPID_VERSION) + "), attempts=" + std::to_string(attempt));
            }
            else
            {
                outcome.status = CheckOutcome::Status::UpToDate;
                note("up to date (latest=" + outcome.latest_display + ", current=v"
                     + std::string(MBPID_VERSION) + "), attempts=" + std::to_string(attempt));
            }
            return outcome;
        }

        const bool retryable = response.kind == update::HttpGetResult::Kind::RetryableFailure;
        outcome.error_kind = response.http_status != 0 ? "http" : "winhttp";
        outcome.error_detail = sanitize_for_log(response.detail);
        note("attempt " + std::to_string(attempt) + "/" + std::to_string(update::kMaxAttempts)
             + " failed" + (retryable ? " (retryable): " : ": ") + response.detail);
        if (!retryable || attempt == update::kMaxAttempts) break;

        note("retrying in " + std::to_string(update::kRetryDelayMs) + " ms");
        if (!stop_aware_sleep(std::chrono::milliseconds(update::kRetryDelayMs), stop))
        {
            outcome.status = CheckOutcome::Status::None;
            return outcome;
        }
    }

    outcome.status = CheckOutcome::Status::Failed;
    if (outcome.error_detail.empty()) outcome.error_detail = "all attempts failed";
    note("failed after " + std::to_string(outcome.attempts) + " attempt(s); next check is allowed in 24 hours");
    return outcome;
}

auto find_player_controller_with_chat() -> UObject*
{
    std::vector<UObject*> controllers;
    UObjectGlobals::FindAllOf(STR("PlayerController"), controllers);
    UObject* fallback = nullptr;
    for (UObject* raw : controllers)
    {
        UObject* controller = as_live_object(raw);
        if (!controller) continue;
        UClass* cls = controller->GetClassPrivate();
        if (!cls) continue;
        const std::string cls_name = wstr_to_utf8(StringType(cls->GetName()));
        if (cls_name.find("PlayerController") == std::string::npos) continue;
        const std::string path = wstr_to_utf8(StringType(controller->GetPathName()));
        if (path.find("PersistentLevel") == std::string::npos) continue;
        if (cls_name.find("SpaceRig") != std::string::npos) return controller;
        if (!fallback) fallback = controller;
    }
    return fallback;
}

auto send_chat_text(const std::wstring& text) -> bool
{
    UFunction* fn = find_ufunction(STR("/Script/FSD.FSDPlayerController:Server_NewMessage"));
    if (!fn)
    {
        if (!g_chat_unavailable_logged)
        {
            g_chat_unavailable_logged = true;
            log(STR("[MBPId] update notice not shown: chat function unavailable\n"));
        }
        return false;
    }
    UObject* controller = find_player_controller_with_chat();
    if (!controller) return false;

    const int32 parms_size = fn->GetParmsSize();
    if (parms_size <= 0) return false;
    FProperty* sender_prop = fn->FindProperty(FName(STR("Sender"), FNAME_Find));
    FProperty* text_prop = fn->FindProperty(FName(STR("Text"), FNAME_Find));
    FProperty* type_prop = fn->FindProperty(FName(STR("SenderType"), FNAME_Find));
    if (!sender_prop || !text_prop || !type_prop) return false;

    const int32 sender_offset = sender_prop->GetOffset_Internal();
    const int32 text_offset = text_prop->GetOffset_Internal();
    const int32 type_offset = type_prop->GetOffset_Internal();
    if (sender_offset < 0 || text_offset < 0 || type_offset < 0
        || sender_offset + sender_prop->GetSize() > parms_size
        || text_offset + text_prop->GetSize() > parms_size
        || type_offset + type_prop->GetSize() > parms_size)
        return false;

    CallBuffer buffer(parms_size);
    FString sender_key(kSenderName);
    FString message_text(text.c_str());
    sender_prop->CopyCompleteValue(buffer.data + sender_offset, &sender_key);
    text_prop->CopyCompleteValue(buffer.data + text_offset, &message_text);
    *reinterpret_cast<unsigned char*>(buffer.data + type_offset) = kSenderTypeModder;

    controller->ProcessEvent(fn, buffer.data);
    sender_prop->DestroyValue(buffer.data + sender_offset);
    text_prop->DestroyValue(buffer.data + text_offset);
    return true;
}

auto show_update_notice_in_chat(const std::string& latest_display) -> bool
{
    const std::wstring latest_w = wide(latest_display);
    const std::wstring current_w = L"v" + wide(MBPID_VERSION);
    return send_chat_text(update_available_message(latest_w, current_w, kUpdateReleasePageUrl));
}

auto apply_outcome(CheckOutcome&& outcome) -> void
{
    update::StatusSnapshot snapshot;
    snapshot.attempt_utc = outcome.attempt_utc;
    snapshot.finished_utc = now_utc();
    switch (outcome.status)
    {
    case CheckOutcome::Status::UpdateAvailable: snapshot.result = "update_available"; break;
    case CheckOutcome::Status::UpToDate: snapshot.result = "up_to_date"; break;
    case CheckOutcome::Status::Failed: snapshot.result = "failed"; break;
    default: snapshot.result = "checking"; break;
    }
    snapshot.attempts = outcome.attempts;
    snapshot.latest_version = outcome.latest_display;
    snapshot.http_status = outcome.http_status;
    snapshot.win_error = outcome.win_error;
    snapshot.error_kind = outcome.error_kind.empty() ? "none" : outcome.error_kind;
    snapshot.detail = outcome.error_detail;
    write_status_snapshot(snapshot);

    for (const auto& line : outcome.log_lines)
        log(STR("[MBPId] update check: {}\n"), wide(line));

    if (outcome.status == CheckOutcome::Status::UpdateAvailable)
    {
        g_pending_notice_latest = std::move(outcome.latest_display);
    }
    else if (outcome.status == CheckOutcome::Status::Failed && debug_notice_enabled())
    {
        const std::string detail = outcome.error_detail.empty() ? "unknown error" : outcome.error_detail;
        g_pending_failure_error = detail;
        g_pending_failure_text = update_check_failed_message(wide(detail));
    }
}

void begin_check_if_due()
{
    const std::int64_t now = now_utc();
    std::string state_text;
    const update::TextFileRead state_read = update::read_text_file_limited(
        data_file(L"update_state.txt"), state_text, kMaxStateFileBytes);
    if (state_read == update::TextFileRead::Failed)
    {
        if (!g_state_read_failure_logged)
        {
            g_state_read_failure_logged = true;
            log(STR("[MBPId] update check skipped: cannot read data/update_state.txt (unreadable or larger than {} bytes)\n"),
                kMaxStateFileBytes);
        }
        return;
    }
    const std::optional<std::int64_t> last = state_read == update::TextFileRead::Ok
        ? update::parse_last_attempt_utc(state_text)
        : std::nullopt;
    if (!update::is_check_due(last, now)) return;

    // 先落盘"本轮已尝试"再发请求：即使请求中退出/崩溃，24 小时内也不会再发。
    if (!write_state_file_atomic(now))
    {
        if (!g_state_write_failure_logged)
        {
            g_state_write_failure_logged = true;
            log(STR("[MBPId] update check skipped: cannot write data/update_state.txt\n"));
        }
        return;
    }

    update::StatusSnapshot checking;
    checking.attempt_utc = now;
    checking.result = "checking";
    checking.error_kind = "none";
    write_status_snapshot(checking);

    g_result_ready.store(false, std::memory_order_release);
    try
    {
        g_worker = std::jthread([attempt_utc = now](std::stop_token stop) {
            CheckOutcome outcome;
            try
            {
                outcome = run_update_attempts(stop);
            }
            catch (const std::exception& e)
            {
                outcome.status = CheckOutcome::Status::Failed;
                outcome.error_kind = "internal";
                outcome.error_detail = sanitize_for_log(e.what());
                outcome.log_lines.push_back(std::string("worker exception: ") + e.what());
            }
            catch (...)
            {
                outcome.status = CheckOutcome::Status::Failed;
                outcome.error_kind = "internal";
                outcome.error_detail = "unknown worker exception";
                outcome.log_lines.push_back("worker exception: unknown");
            }
            if (outcome.status == CheckOutcome::Status::None) return;
            outcome.attempt_utc = attempt_utc;
            {
                std::lock_guard<std::mutex> lock(g_result_mutex);
                g_result = std::move(outcome);
            }
            g_result_ready.store(true, std::memory_order_release);
        });
        log(STR("[MBPId] update check started (current=v{})\n"), wide(MBPID_VERSION));
    }
    catch (const std::exception& e)
    {
        CheckOutcome outcome;
        outcome.status = CheckOutcome::Status::Failed;
        outcome.attempt_utc = now;
        outcome.error_kind = "internal";
        outcome.error_detail = sanitize_for_log(e.what());
        outcome.log_lines.push_back(std::string("failed to start worker: ") + outcome.error_detail);
        apply_outcome(std::move(outcome));
    }
}

} // namespace

auto update_check_init() -> void
{
    if (g_worker.joinable())
    {
        g_worker.request_stop();
        g_worker.join();
    }
    g_result_ready.store(false, std::memory_order_release);
    g_enabled = true;
    std::string config_text;
    const update::TextFileRead config_read = update::read_text_file_limited(
        data_file(L"update_config.txt"), config_text, kMaxConfigFileBytes);
    if (config_read == update::TextFileRead::Ok)
    {
        const update::UpdateConfig config = update::parse_update_config(config_text);
        g_enabled = config.enabled;
        if (config.invalid_value)
            log(STR("[MBPId] update check config: invalid enabled value, defaulting to enabled\n"));
    }
    else if (config_read == update::TextFileRead::Failed)
    {
        log(STR("[MBPId] update check config: cannot read data/update_config.txt (unreadable or larger than {} bytes); using default enabled\n"),
            kMaxConfigFileBytes);
    }
    if (!g_enabled)
        log(STR("[MBPId] update check disabled by data/update_config.txt\n"));
    g_was_in_space_rig = false;
    g_pending_notice_latest.clear();
    g_pending_failure_text.clear();
    g_pending_failure_error.clear();
    g_state_write_failure_logged = false;
    g_state_read_failure_logged = false;
    g_status_write_failure_logged = false;
    g_chat_unavailable_logged = false;
}

auto update_check_pump() -> void
{
    if (!g_enabled) return;

    if (g_result_ready.exchange(false, std::memory_order_acq_rel))
    {
        if (g_worker.joinable()) g_worker.join();
        CheckOutcome outcome;
        {
            std::lock_guard<std::mutex> lock(g_result_mutex);
            outcome = std::move(g_result);
            g_result = {};
        }
        apply_outcome(std::move(outcome));
    }

    const bool in_space_rig = is_in_space_rig_now();
    const bool entered_space_rig = in_space_rig && !g_was_in_space_rig;
    g_was_in_space_rig = in_space_rig;

    if (entered_space_rig && !g_worker.joinable())
        begin_check_if_due();

    if (in_space_rig && !g_pending_notice_latest.empty())
    {
        if (show_update_notice_in_chat(g_pending_notice_latest))
        {
            log(STR("[MBPId] update notice shown in chat: latest={}, current=v{}\n"),
                wide(g_pending_notice_latest), wide(MBPID_VERSION));
            g_pending_notice_latest.clear();
        }
    }
    if (in_space_rig && !g_pending_failure_text.empty())
    {
        if (send_chat_text(g_pending_failure_text))
        {
            log(STR("[MBPId] update failure notice shown in chat (debug enabled): {}\n"),
                wide(g_pending_failure_error));
            g_pending_failure_text.clear();
            g_pending_failure_error.clear();
        }
    }
}

auto update_check_shutdown() -> void
{
    if (g_worker.joinable())
    {
        g_worker.request_stop();
        g_worker.join();
    }
    g_result_ready.store(false, std::memory_order_release);
    g_pending_notice_latest.clear();
    g_pending_failure_text.clear();
    g_pending_failure_error.clear();
}

} // namespace mbpid
