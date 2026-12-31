// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
#include "update_http.hpp"

#include "update_logic.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <utility>

namespace mbpid::update
{
namespace
{

constexpr int kResolveTimeoutMs = 3000;
constexpr int kConnectTimeoutMs = 3000;
constexpr int kSendTimeoutMs = 3000;
constexpr int kReceiveTimeoutMs = 5000;
// This is a separate option from WinHttpSetTimeouts' receive timeout; its
// Windows default is 90 seconds and it is only checked when data arrives.
// The hard per-attempt deadline below is what actually bounds slow headers.
constexpr DWORD kReceiveResponseTimeoutMs = 5000;
constexpr std::size_t kReadChunkBytes = 4096;
constexpr DWORD kCloseWaitMs = 5000;

class WinHttpHandle
{
public:
    explicit WinHttpHandle(HINTERNET handle = nullptr) : m_handle(handle) {}
    ~WinHttpHandle() { close(); }
    WinHttpHandle(const WinHttpHandle&) = delete;
    auto operator=(const WinHttpHandle&) -> WinHttpHandle& = delete;

    auto get() const -> HINTERNET { return m_handle; }
    auto close() -> void
    {
        if (!m_handle) return;
        WinHttpCloseHandle(m_handle);
        m_handle = nullptr;
    }

private:
    HINTERNET m_handle = nullptr;
};

// One asynchronous GET per http_get() call. The callback only touches this
// state; the calling worker thread waits on the event and applies the deadline,
// stop token and response-size checks.
struct AsyncRequestState
{
    HANDLE signal = nullptr;
    HANDLE closed = nullptr;
    std::atomic<bool> send_complete{false};
    std::atomic<bool> headers_available{false};
    std::atomic<bool> data_available{false};
    std::atomic<bool> read_complete{false};
    std::atomic<DWORD> available_bytes{0};
    std::atomic<DWORD> bytes_read{0};
    std::atomic<DWORD> request_error{0};
    std::array<char, kReadChunkBytes> read_buffer{};

    ~AsyncRequestState()
    {
        if (signal) CloseHandle(signal);
        if (closed) CloseHandle(closed);
    }
};

enum class WaitStatus
{
    Ready,
    RequestError,
    Cancelled,
    Deadline,
    WaitFailed,
};

auto CALLBACK winhttp_status_callback(HINTERNET,
                                       DWORD_PTR context,
                                       DWORD status,
                                       LPVOID info,
                                       DWORD info_length) -> void
{
    auto* state = reinterpret_cast<AsyncRequestState*>(context);
    if (!state) return;

    switch (status)
    {
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
        state->send_complete.store(true, std::memory_order_release);
        SetEvent(state->signal);
        break;
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        state->headers_available.store(true, std::memory_order_release);
        SetEvent(state->signal);
        break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
    {
        const DWORD available = info ? *static_cast<const DWORD*>(info) : 0;
        state->available_bytes.store(available, std::memory_order_release);
        state->data_available.store(true, std::memory_order_release);
        SetEvent(state->signal);
        break;
    }
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        state->bytes_read.store(info_length, std::memory_order_release);
        state->read_complete.store(true, std::memory_order_release);
        SetEvent(state->signal);
        break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
    {
        const auto* result = static_cast<const WINHTTP_ASYNC_RESULT*>(info);
        const DWORD error = result && result->dwError ? result->dwError : ERROR_GEN_FAILURE;
        state->request_error.store(error, std::memory_order_release);
        SetEvent(state->signal);
        break;
    }
    case WINHTTP_CALLBACK_STATUS_SECURE_FAILURE:
        state->request_error.store(ERROR_WINHTTP_SECURE_FAILURE, std::memory_order_release);
        SetEvent(state->signal);
        break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        SetEvent(state->closed);
        break;
    default:
        break;
    }
}

auto failure(HttpGetResult::Kind kind, unsigned long error, std::string detail) -> HttpGetResult
{
    HttpGetResult result;
    result.kind = kind;
    result.win_error = error;
    result.detail = std::move(detail);
    return result;
}

auto winhttp_failure(unsigned long error, const char* stage) -> HttpGetResult
{
    const auto kind = is_retryable_winhttp_error(error)
        ? HttpGetResult::Kind::RetryableFailure
        : HttpGetResult::Kind::PermanentFailure;
    return failure(kind, error, std::string(stage) + " (WinHTTP " + std::to_string(error) + ")");
}

} // namespace

auto is_retryable_winhttp_error(unsigned long error) -> bool
{
    switch (error)
    {
    case ERROR_WINHTTP_TIMEOUT:
    case ERROR_WINHTTP_NAME_NOT_RESOLVED:
    case ERROR_WINHTTP_CANNOT_CONNECT:
    case ERROR_WINHTTP_CONNECTION_ERROR:
    case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
    case ERROR_WINHTTP_RESEND_REQUEST:
        return true;
    default:
        return false;
    }
}

auto http_get(const HttpEndpoint& endpoint,
              const std::wstring& user_agent,
              const std::wstring& request_headers,
              std::size_t max_body_bytes,
              std::stop_token stop) -> HttpGetResult
{
    if (endpoint.host.empty() || endpoint.path.empty() || endpoint.path.front() != L'/' || max_body_bytes == 0)
        return failure(HttpGetResult::Kind::PermanentFailure, 0, "invalid HTTP endpoint or body limit");

    auto state = std::make_unique<AsyncRequestState>();
    state->signal = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    state->closed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!state->signal || !state->closed)
    {
        const DWORD error = GetLastError();
        return failure(HttpGetResult::Kind::PermanentFailure,
                       error, "CreateEvent failed (Win32 " + std::to_string(error) + ")");
    }

    WinHttpHandle session(WinHttpOpen(user_agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC));
    if (!session.get()) return winhttp_failure(GetLastError(), "WinHttpOpen");

    if (!WinHttpSetTimeouts(session.get(), kResolveTimeoutMs, kConnectTimeoutMs,
                            kSendTimeoutMs, kReceiveTimeoutMs))
        return winhttp_failure(GetLastError(), "WinHttpSetTimeouts");

    DWORD receive_response_timeout_ms = kReceiveResponseTimeoutMs;
    if (!WinHttpSetOption(session.get(), WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT,
                          &receive_response_timeout_ms, sizeof(receive_response_timeout_ms)))
        return winhttp_failure(GetLastError(), "WinHttpSetOption(receive response timeout)");

    WinHttpHandle connection(WinHttpConnect(session.get(), endpoint.host.c_str(), endpoint.port, 0));
    if (!connection.get()) return winhttp_failure(GetLastError(), "WinHttpConnect");

    const DWORD request_flags = endpoint.secure ? WINHTTP_FLAG_SECURE : 0;
    WinHttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", endpoint.path.c_str(), nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, request_flags));
    if (!request.get()) return winhttp_failure(GetLastError(), "WinHttpOpenRequest");

    // The response-header timeout is enforced by the request handle.
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_RECEIVE_RESPONSE_TIMEOUT,
                          &receive_response_timeout_ms, sizeof(receive_response_timeout_ms)))
        return winhttp_failure(GetLastError(), "WinHttpSetOption(request receive response timeout)");

    DWORD redirect_policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect_policy, sizeof(redirect_policy)))
        return winhttp_failure(GetLastError(), "WinHttpSetOption(redirect policy)");

    if (!request_headers.empty()
        && !WinHttpAddRequestHeaders(request.get(), request_headers.c_str(), static_cast<DWORD>(-1),
                                     WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE))
        return winhttp_failure(GetLastError(), "WinHttpAddRequestHeaders");

    AsyncRequestState* context = state.get();
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context)))
        return winhttp_failure(GetLastError(), "WinHttpSetOption(context)");

    constexpr DWORD callback_flags = WINHTTP_CALLBACK_FLAG_SENDREQUEST_COMPLETE
        | WINHTTP_CALLBACK_FLAG_HEADERS_AVAILABLE | WINHTTP_CALLBACK_FLAG_DATA_AVAILABLE
        | WINHTTP_CALLBACK_FLAG_READ_COMPLETE | WINHTTP_CALLBACK_FLAG_REQUEST_ERROR
        | WINHTTP_CALLBACK_FLAG_SECURE_FAILURE | WINHTTP_CALLBACK_FLAG_HANDLES;
    if (WinHttpSetStatusCallback(request.get(), winhttp_status_callback, callback_flags, 0)
        == WINHTTP_INVALID_STATUS_CALLBACK)
        return winhttp_failure(GetLastError(), "WinHttpSetStatusCallback");

    // Once the callback is registered, every exit (normal return or an
    // exception such as bad_alloc while building a result) must close the
    // request and await HANDLE_CLOSING before state is destroyed. This local
    // guard is declared after request/state, so it runs first. If the closing
    // callback does not arrive in time, leak state instead of risking a UAF.
    struct CallbackCleanup
    {
        WinHttpHandle& request;
        std::unique_ptr<AsyncRequestState>& state;

        ~CallbackCleanup()
        {
            request.close();
            if (WaitForSingleObject(state->closed, kCloseWaitMs) == WAIT_OBJECT_0)
                state.reset();
            else
                state.release();
        }
    };
    CallbackCleanup callback_cleanup{request, state};

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kRequestDeadlineMs);
    DWORD wait_error = 0;
    auto wait_for = [&](auto&& is_ready) -> WaitStatus {
        for (;;)
        {
            if (state->request_error.load(std::memory_order_acquire) != 0) return WaitStatus::RequestError;
            if (is_ready()) return WaitStatus::Ready;
            if (stop.stop_requested()) return WaitStatus::Cancelled;
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline) return WaitStatus::Deadline;
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
            const DWORD slice = static_cast<DWORD>(std::min<long long>(remaining > 0 ? remaining : 1, 50));
            if (WaitForSingleObject(state->signal, slice) == WAIT_FAILED)
            {
                wait_error = GetLastError();
                return WaitStatus::WaitFailed;
            }
        }
    };

    auto wait_failure = [&](WaitStatus status, const char* stage) -> HttpGetResult {
        switch (status)
        {
        case WaitStatus::RequestError:
            return winhttp_failure(state->request_error.load(std::memory_order_acquire), stage);
        case WaitStatus::Cancelled:
            return failure(HttpGetResult::Kind::Cancelled, ERROR_WINHTTP_OPERATION_CANCELLED, "cancelled");
        case WaitStatus::Deadline:
            return failure(HttpGetResult::Kind::RetryableFailure, ERROR_WINHTTP_TIMEOUT,
                           "request deadline exceeded after " + std::to_string(kRequestDeadlineMs) + " ms");
        case WaitStatus::WaitFailed:
            return failure(HttpGetResult::Kind::PermanentFailure, wait_error,
                           std::string(stage) + " wait failed (Win32 " + std::to_string(wait_error) + ")");
        default:
            return failure(HttpGetResult::Kind::PermanentFailure, 0, "unexpected wait state");
        }
    };

    if (stop.stop_requested())
        return failure(HttpGetResult::Kind::Cancelled, ERROR_WINHTTP_OPERATION_CANCELLED, "cancelled");

    if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
    {
        const DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) return winhttp_failure(error, "WinHttpSendRequest");
    }
    WaitStatus status = wait_for([&] { return state->send_complete.load(std::memory_order_acquire); });
    if (status != WaitStatus::Ready) return wait_failure(status, "WinHttpSendRequest");

    if (!WinHttpReceiveResponse(request.get(), nullptr))
    {
        const DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) return winhttp_failure(error, "WinHttpReceiveResponse");
    }
    status = wait_for([&] { return state->headers_available.load(std::memory_order_acquire); });
    if (status != WaitStatus::Ready) return wait_failure(status, "WinHttpReceiveResponse");

    DWORD http_status = 0;
    DWORD http_status_size = sizeof(http_status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &http_status, &http_status_size, WINHTTP_NO_HEADER_INDEX))
        return winhttp_failure(GetLastError(), "WinHttpQueryHeaders(status)");

    HttpGetResult result;
    result.http_status = http_status;
    if (http_status != HTTP_STATUS_OK)
    {
        result.kind = should_retry_http_status(http_status) ? HttpGetResult::Kind::RetryableFailure
                                                            : HttpGetResult::Kind::PermanentFailure;
        result.detail = "HTTP " + std::to_string(http_status);
        return result;
    }

    for (;;)
    {
        state->data_available.store(false, std::memory_order_release);
        state->available_bytes.store(0, std::memory_order_release);
        if (!WinHttpQueryDataAvailable(request.get(), nullptr))
        {
            const DWORD error = GetLastError();
            if (error != ERROR_IO_PENDING) return winhttp_failure(error, "WinHttpQueryDataAvailable");
        }
        status = wait_for([&] { return state->data_available.load(std::memory_order_acquire); });
        if (status != WaitStatus::Ready) return wait_failure(status, "WinHttpQueryDataAvailable");
        const DWORD available = state->available_bytes.load(std::memory_order_acquire);
        if (available == 0) break;

        const DWORD to_read = static_cast<DWORD>(
            std::min<std::size_t>(available, state->read_buffer.size()));
        state->read_complete.store(false, std::memory_order_release);
        state->bytes_read.store(0, std::memory_order_release);
        if (!WinHttpReadData(request.get(), state->read_buffer.data(), to_read, nullptr))
        {
            const DWORD error = GetLastError();
            if (error != ERROR_IO_PENDING) return winhttp_failure(error, "WinHttpReadData");
        }
        status = wait_for([&] { return state->read_complete.load(std::memory_order_acquire); });
        if (status != WaitStatus::Ready) return wait_failure(status, "WinHttpReadData");

        const DWORD received = state->bytes_read.load(std::memory_order_acquire);
        if (received == 0) break;
        if (received > max_body_bytes || result.body.size() > max_body_bytes - received)
            return failure(HttpGetResult::Kind::PermanentFailure, 0,
                           "response body exceeds " + std::to_string(max_body_bytes) + " bytes");
        result.body.append(state->read_buffer.data(), received);
    }

    result.kind = HttpGetResult::Kind::Ok;
    return result;
}

} // namespace mbpid::update
