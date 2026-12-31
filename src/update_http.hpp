// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Minimal WinHTTP GET client for the update check. It only performs one GET;
// retry/cooldown decisions belong to update_logic/update_check.
#pragma once

#include <cstddef>
#include <cstdint>
#include <stop_token>
#include <string>

namespace mbpid::update
{

struct HttpEndpoint
{
    std::wstring host;
    std::wstring path;
    std::uint16_t port = 443;
    bool secure = true;
};

struct HttpGetResult
{
    enum class Kind
    {
        Ok,
        RetryableFailure,
        PermanentFailure,
        Cancelled,
    };

    Kind kind = Kind::PermanentFailure;
    unsigned long win_error = 0;
    unsigned long http_status = 0;
    std::string body;
    std::string detail;
};

// Hard deadline for one HTTP attempt (name resolution, proxy lookup, connect,
// TLS, headers and body together). Keeps a stalled proxy/server from holding a
// worker or update_check_shutdown() for the system's much longer defaults.
inline constexpr int kRequestDeadlineMs = 15000;

// Performs one asynchronous HTTPS/HTTP GET with certificate validation,
// system proxy detection on Windows 8.1+, a hard overall deadline, cooperative
// cancellation through stop, and a body-size cap. Successful responses must
// have HTTP 200. The caller thread waits for WinHTTP callbacks; no UObject or
// game state is touched here.
auto http_get(const HttpEndpoint& endpoint,
              const std::wstring& user_agent,
              const std::wstring& request_headers,
              std::size_t max_body_bytes,
              std::stop_token stop = {}) -> HttpGetResult;

// Network errors that may recover after a short wait. Certificate/TLS errors
// and local API errors are intentionally excluded.
auto is_retryable_winhttp_error(unsigned long error) -> bool;

} // namespace mbpid::update
