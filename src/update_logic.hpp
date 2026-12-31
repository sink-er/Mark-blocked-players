// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Pure update-check logic: no UE4SS, WinHTTP, or filesystem dependencies.
// Keeping this separate lets the release tag, JSON, retry and cooldown rules
// be tested without launching the game or touching GitHub.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace mbpid::update
{
inline constexpr std::int64_t kCooldownSeconds = 24 * 60 * 60;
inline constexpr int kMaxAttempts = 3;
inline constexpr int kRetryDelayMs = 5000;
inline constexpr std::size_t kMaxStatusFileBytes = 512;
inline constexpr std::size_t kMaxStatusDetailBytes = 160;

struct Version
{
    std::array<std::uint64_t, 4> components{};
    int component_count = 0;
};

// Accepts an optional leading v/V followed by 2–4 dot-separated decimal
// components (the repository has used both v0.2 and v0.2.1 tags). Leading
// zeroes, suffixes ("-beta", "+build") and non-numeric parts are rejected.
auto parse_version(std::string_view text) -> std::optional<Version>;
auto is_newer(const Version& candidate, const Version& current) -> bool;
// Canonical display form with a lower-case leading v, e.g. "v0.3.0".
auto format_version(const Version& version) -> std::string;

// Extracts the top-level string field "tag_name" from a GitHub release JSON
// response. Returns nullopt for malformed JSON, a wrong value type, a missing
// field, or duplicate top-level tag_name fields.
auto extract_latest_tag(std::string_view json) -> std::optional<std::string>;

// Only server-side transient errors should be retried after a short delay.
auto should_retry_http_status(unsigned status) -> bool;

// Persistent 24-hour throttle state stored in data/update_state.txt.
auto parse_last_attempt_utc(std::string_view state_text) -> std::optional<std::int64_t>;
auto format_last_attempt_state(std::int64_t attempt_utc) -> std::string;
auto is_check_due(std::optional<std::int64_t> last_attempt_utc, std::int64_t now_utc) -> bool;

// Fixed-field snapshot of the most recent check (data/update_status.txt).
// The formatter replaces control/non-ASCII characters and truncates free-text
// fields, so the result is always a bounded, single-copy overwrite.
struct StatusSnapshot
{
    std::int64_t attempt_utc = 0;
    std::int64_t finished_utc = 0;
    std::string result;        // checking / update_available / up_to_date / failed
    int attempts = 0;
    std::string latest_version;
    unsigned long http_status = 0;
    unsigned long win_error = 0;
    std::string error_kind;    // none / http / winhttp / invalid_json / invalid_tag / config / internal
    std::string detail;
};
auto format_status_snapshot(const StatusSnapshot& snapshot) -> std::string;

struct UpdateConfig
{
    bool enabled = true;
    bool invalid_value = false;
};

// Parses an optional data/update_config.txt. The "enabled" setting defaults
// to true when the file or key is absent. Accepted values (case-insensitive):
// 1/true/on/yes enable, 0/false/off/no disable. Invalid values fall back to
// enabled and set invalid_value so the caller can log a diagnostic.
auto parse_update_config(std::string_view text) -> UpdateConfig;

} // namespace mbpid::update
