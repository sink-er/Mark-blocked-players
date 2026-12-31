// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Standalone update tests (no game or network; temporary files exercise the
// real bounded file reader and its interaction with the parsers).
#include "update_logic.hpp"
#include "update_file_io.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace
{

int g_failures = 0;

auto check(bool condition, const char* expression, int line) -> void
{
    if (condition) return;
    ++g_failures;
    std::cerr << "FAIL line " << line << ": " << expression << "\n";
}

#define CHECK(expression) check((expression), #expression, __LINE__)

auto parse(std::string_view text) -> std::optional<mbpid::update::Version>
{
    return mbpid::update::parse_version(text);
}

auto test_version_parsing() -> void
{
    using mbpid::update::format_version;
    using mbpid::update::Version;

    const auto v021 = parse("v0.2.1");
    CHECK(v021.has_value());
    if (v021)
    {
        CHECK(v021->component_count == 3);
        CHECK(v021->components[0] == 0);
        CHECK(v021->components[1] == 2);
        CHECK(v021->components[2] == 1);
        CHECK(format_version(*v021) == "v0.2.1");
    }
    CHECK(parse("0.2.1").has_value());
    CHECK(format_version(*parse("V0.2.1")) == "v0.2.1");
    CHECK(format_version(*parse("v0.3")) == "v0.3");
    CHECK(format_version(*parse("v1.2.3.4")) == "v1.2.3.4");
    CHECK(parse("V1.0")->components[0] == 1);

    for (std::string_view bad : {
             "", "v", "0", "v0.", "v.0.1", "v0..1", "v0.2.1.",
             "v0.2.1-beta", "v0.2.1+build", "v0.2.x", "release-0.2.1",
             "v01.2.3", "v1.02.3", "v1.2.03", "v1.2.3.4.5", "vv0.2.1",
             " v0.2.1", "v0.2.1 ", "v0.2.1\n", "v-1.2.3", "v0.2.-1",
             "v1234567890.2.3", "v0.2,1"})
    {
        if (parse(bad).has_value())
        {
            std::cerr << "unexpected valid version: [" << bad << "]\n";
            ++g_failures;
        }
    }

    const auto max_component = parse("v999999999.0.0");
    CHECK(max_component.has_value());
    CHECK(max_component && max_component->components[0] == 999999999);
}

auto test_version_compare() -> void
{
    using mbpid::update::is_newer;
    const auto newer = [](const char* a, const char* b) {
        return is_newer(*parse(a), *parse(b));
    };

    CHECK(newer("v0.2.2", "v0.2.1"));
    CHECK(newer("v0.3", "v0.2.99"));
    CHECK(newer("v0.3.0", "v0.2.1"));
    CHECK(newer("v0.10.0", "v0.9.9"));
    CHECK(newer("v1.0.0", "v0.9.9"));
    CHECK(newer("v1.0.0.0", "v0.9.9.9"));
    CHECK(newer("v1.0.0.1", "v1.0.0"));
    CHECK(newer("v999999999.0.0", "v999999998.999.999"));

    CHECK(!newer("v0.2.1", "v0.2.1"));
    CHECK(!newer("v0.2.1", "0.2.1"));
    CHECK(!newer("v0.2", "v0.2.0"));
    CHECK(!newer("v0.2.0", "v0.2"));
    CHECK(!newer("v0.2.1", "v0.2.2"));
    CHECK(!newer("v0.9.9", "v0.10.0"));
    CHECK(!newer("v1.0.0", "v1.0.0.0"));
    CHECK(!newer("v1.0.0", "v1.0.0.1"));
}

auto test_tag_extraction() -> void
{
    using mbpid::update::extract_latest_tag;

    CHECK(extract_latest_tag(R"({"tag_name":"v0.3.0","html_url":"https://example.invalid"})")
          == std::optional<std::string>("v0.3.0"));
    CHECK(extract_latest_tag(R"({"url":"https://api.github.com/x","assets":[{"name":"a","tag_name":"v9.9.9"}],"tag_name":"v0.2.9","draft":false,"id":123})")
          == std::optional<std::string>("v0.2.9"));
    CHECK(extract_latest_tag(" { \"tag_name\" : \"v1.2\" } \r\n") == std::optional<std::string>("v1.2"));
    CHECK(extract_latest_tag(R"({"note":"quote \" brace } bracket ] slash \\","tag_name":"v0.4.0"})")
          == std::optional<std::string>("v0.4.0"));
    CHECK(extract_latest_tag(R"({"meta":{"a":[1,-2,3.5,6e-2,true,false,null]},"tag_name":"v0.3.0"})")
          == std::optional<std::string>("v0.3.0"));
    CHECK(extract_latest_tag(R"({"tag_name":"\u00760.3.0"})") == std::optional<std::string>("v0.3.0"));
    CHECK(extract_latest_tag(R"({"tag_name":"a\"b"})") == std::optional<std::string>("a\"b"));

    for (std::string_view bad : {
             "", "null", "[]", "{", R"({"tag_name":"v0.3.0"}) trailing",
             R"({"tag_name":123})", R"({"tag_name":null})", R"({"html_url":"x"})",
             R"({"tag_name":"v0.1.0","tag_name":"v0.2.0"})",
             R"({"tag_name":"v0.3.0",})", R"({"tag_name":"unterminated})",
             R"({"tag_name":"bad\qescape"})", R"({"tag_name":"\uD800"})",
             R"({"tag_name":"v0.3.0"} {})", R"({"x":[1,2,})",
             R"({"x":01})", R"({"x":tru})"})
    {
        if (extract_latest_tag(bad).has_value())
        {
            std::cerr << "unexpected extracted tag from: " << bad << "\n";
            ++g_failures;
        }
    }
}

auto test_http_status_policy() -> void
{
    using mbpid::update::should_retry_http_status;
    for (unsigned status : {500u, 502u, 503u, 504u, 599u}) CHECK(should_retry_http_status(status));
    for (unsigned status : {0u, 200u, 204u, 301u, 302u, 400u, 401u, 403u, 404u, 408u, 429u, 499u, 600u, 999u})
        CHECK(!should_retry_http_status(status));
}

auto test_state_and_cooldown() -> void
{
    using namespace mbpid::update;
    constexpr std::int64_t base = 1798765432;

    const std::string state = format_last_attempt_state(base);
    CHECK(state.find("version=1") != std::string::npos);
    CHECK(state.find("last_attempt_utc=1798765432") != std::string::npos);
    CHECK((parse_last_attempt_utc(state) == std::optional<std::int64_t>(base)));
    CHECK((parse_last_attempt_utc("# comment\r\nversion=1\r\nlast_attempt_utc=1798765432\r\n")
           == std::optional<std::int64_t>(base)));
    CHECK((parse_last_attempt_utc("\xEF\xBB\xBF# BOM\r\nversion=1\r\nlast_attempt_utc=1798765432\r\n")
           == std::optional<std::int64_t>(base)));

    for (std::string_view bad : {
             "", "garbage", "last_attempt_utc=", "last_attempt_utc=abc",
             "last_attempt_utc=0", "last_attempt_utc=-5", "last_attempt_utc=12x",
             "version=2\nlast_attempt_utc=1798765432\n",
             "last_attempt_utc=1798765432\nlast_attempt_utc=1798765433\n"})
    {
        if (parse_last_attempt_utc(bad).has_value())
        {
            std::cerr << "unexpected parsed state: [" << bad << "]\n";
            ++g_failures;
        }
    }

    CHECK(is_check_due(std::nullopt, base));
    CHECK(!is_check_due(base, base));
    CHECK(!is_check_due(base, base + kCooldownSeconds - 1));
    CHECK(is_check_due(base, base + kCooldownSeconds));
    CHECK(is_check_due(base, base + kCooldownSeconds + 12345));
    CHECK(!is_check_due(base, base - 1));
    CHECK(!is_check_due(base, 0));
    CHECK(kCooldownSeconds == 86400);
}

auto test_status_snapshot() -> void
{
    using namespace mbpid::update;
    StatusSnapshot status;
    status.attempt_utc = 1798658599;
    status.finished_utc = 1798658610;
    status.result = "failed";
    status.attempts = 3;
    status.latest_version = "";
    status.http_status = 403;
    status.win_error = 0;
    status.error_kind = "http";
    status.detail = "HTTP 403";

    const std::string text = format_status_snapshot(status);
    CHECK(text.find("last_attempt_utc=1798658599\n") != std::string::npos);
    CHECK(text.find("finished_utc=1798658610\n") != std::string::npos);
    CHECK(text.find("result=failed\n") != std::string::npos);
    CHECK(text.find("attempts=3\n") != std::string::npos);
    CHECK(text.find("http_status=403\n") != std::string::npos);
    CHECK(text.find("win_error=0\n") != std::string::npos);
    CHECK(text.find("error_kind=http\n") != std::string::npos);
    CHECK(text.find("detail=HTTP 403\n") != std::string::npos);

    StatusSnapshot checking;
    checking.attempt_utc = 1798658599;
    checking.result = "checking";
    checking.error_kind = "none";
    CHECK(format_status_snapshot(checking).find("result=checking\n") != std::string::npos);

    // Free text cannot inject new fields or newlines and cannot grow the file.
    StatusSnapshot hostile = status;
    hostile.detail = "x\r\nlast_attempt_utc=1\n" + std::string(1000, 'y');
    const std::string hostile_text = format_status_snapshot(hostile);
    CHECK(hostile_text.size() <= kMaxStatusFileBytes);
    CHECK(hostile_text.find('\r') == std::string::npos);
    CHECK(hostile_text.find("last_attempt_utc=1798658599\n") != std::string::npos);
    CHECK(hostile_text.find("detail=x??last_attempt_utc=1?") != std::string::npos);
    CHECK(hostile_text.find("last_attempt_utc=1\n") == std::string::npos);

    StatusSnapshot oversized = status;
    oversized.result = std::string(100, 'r');
    oversized.error_kind = std::string(100, 'e');
    oversized.latest_version = std::string(100, 'v');
    oversized.detail = std::string(1000, 'd');
    const std::string oversized_text = format_status_snapshot(oversized);
    CHECK(oversized_text.size() <= kMaxStatusFileBytes);
    CHECK(oversized_text.find("result=" + std::string(32, 'r') + "\n") != std::string::npos);
    CHECK(oversized_text.find("error_kind=" + std::string(32, 'e') + "\n") != std::string::npos);
    CHECK(oversized_text.find("detail=" + std::string(kMaxStatusDetailBytes, 'd') + "\n") != std::string::npos);
}

auto test_update_config() -> void
{
    using mbpid::update::parse_update_config;

    // Missing/empty config, comments, unknown keys: enabled by default.
    CHECK(parse_update_config("").enabled);
    CHECK(!parse_update_config("").invalid_value);
    CHECK(parse_update_config("# enabled=0\r\n\r\n").enabled);
    CHECK(parse_update_config("other=0\n").enabled);
    CHECK(parse_update_config("enable=0\n").enabled);
    CHECK(parse_update_config("enabled_extra=0\n").enabled);
    CHECK(!parse_update_config("enabled_extra=0\n").invalid_value);
    const auto bom_disabled = parse_update_config("\xEF\xBB\xBF# UTF-8 BOM\r\nenabled=0\r\n");
    CHECK(!bom_disabled.enabled && !bom_disabled.invalid_value);
    const auto bom_only = parse_update_config("\xEF\xBB\xBF" "enabled=0");
    CHECK(!bom_only.enabled && !bom_only.invalid_value);

    for (const char* disabled : {"enabled=0", "enabled = 0\r\n", "enabled=false", "enabled=OFF",
                                 "enabled=No", "enabled = 0 # disable", "junk=1\nenabled=0\n"})
    {
        const auto config = parse_update_config(disabled);
        if (config.enabled || config.invalid_value)
        {
            std::cerr << "unexpected enabled state for: " << disabled << "\n";
            ++g_failures;
        }
    }

    for (const char* enabled : {"enabled=1", "enabled = 1\r\n", "enabled=true", "ENABLED=ON",
                                "enabled=Yes", "enabled=1 # keep checks on"})
    {
        const auto config = parse_update_config(enabled);
        if (!config.enabled || config.invalid_value)
        {
            std::cerr << "unexpected disabled state for: " << enabled << "\n";
            ++g_failures;
        }
    }

    for (const char* invalid : {"enabled=", "enabled=2", "enabled=maybe", "enabled=on off"})
    {
        const auto config = parse_update_config(invalid);
        if (!config.enabled || !config.invalid_value)
        {
            std::cerr << "invalid value should fall back to enabled: " << invalid << "\n";
            ++g_failures;
        }
    }

    // Last occurrence wins.
    const auto reenabled = parse_update_config("enabled=0\nenabled=1\n");
    CHECK(reenabled.enabled && !reenabled.invalid_value);
    const auto redisabled = parse_update_config("enabled=maybe\nenabled=0\n");
    CHECK(!redisabled.enabled && !redisabled.invalid_value);
    const auto invalid_last = parse_update_config("enabled=0\nenabled=maybe\n");
    CHECK(invalid_last.enabled && invalid_last.invalid_value);
}

struct TempFile
{
    std::filesystem::path path;

    explicit TempFile(const char* suffix)
    {
        const auto tick = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path()
            / ("mbpid_update_test_" + std::to_string(tick) + suffix);
    }

    ~TempFile()
    {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    auto write(std::string_view data) const -> void
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
    }
};

auto test_file_io() -> void
{
    using mbpid::update::TextFileRead;
    using mbpid::update::parse_last_attempt_utc;
    using mbpid::update::parse_update_config;
    using mbpid::update::read_text_file_limited;

    // Existing valid files must be readable (regression: iterator eof check).
    TempFile small(".txt");
    small.write("hello");
    std::string text = "stale";
    CHECK(read_text_file_limited(small.path, text, 1024) == TextFileRead::Ok);
    CHECK(text == "hello");

    TempFile binary(".bin");
    binary.write(std::string_view("a\0b", 3));
    CHECK(read_text_file_limited(binary.path, text, 1024) == TextFileRead::Ok);
    CHECK(text.size() == 3 && text[0] == 'a' && text[1] == '\0' && text[2] == 'b');

    TempFile empty(".txt");
    empty.write("");
    text = "stale";
    CHECK(read_text_file_limited(empty.path, text, 1024) == TextFileRead::Ok);
    CHECK(text.empty());

    TempFile exact(".txt");
    exact.write(std::string(1024, 'a'));
    CHECK(read_text_file_limited(exact.path, text, 1024) == TextFileRead::Ok);
    CHECK(text.size() == 1024 && text[0] == 'a' && text[1023] == 'a');

    TempFile over(".txt");
    over.write(std::string(1025, 'a'));
    CHECK(read_text_file_limited(over.path, text, 1024) == TextFileRead::Failed);
    CHECK(text.empty());

    TempFile missing(".txt");
    CHECK(read_text_file_limited(missing.path, text, 1024) == TextFileRead::Missing);
    CHECK(text.empty());

    CHECK(read_text_file_limited(std::filesystem::temp_directory_path(), text, 4096) == TextFileRead::Failed);

    // Real BOM files through the reader and into the actual parsers.
    TempFile bom_config(".txt");
    bom_config.write("\xEF\xBB\xBF" "enabled=0\r\n");
    CHECK(read_text_file_limited(bom_config.path, text, 4096) == TextFileRead::Ok);
    const auto config = parse_update_config(text);
    CHECK(!config.enabled && !config.invalid_value);

    TempFile bom_state(".txt");
    bom_state.write("\xEF\xBB\xBF" "version=1\r\nlast_attempt_utc=1798765432\r\n");
    CHECK(read_text_file_limited(bom_state.path, text, 1024) == TextFileRead::Ok);
    CHECK((parse_last_attempt_utc(text) == std::optional<std::int64_t>(1798765432)));
}

} // namespace

auto main() -> int
{
    test_version_parsing();
    test_version_compare();
    test_tag_extraction();
    test_http_status_policy();
    test_state_and_cooldown();
    test_status_snapshot();
    test_update_config();
    test_file_io();

    if (g_failures == 0)
    {
        std::cout << "MBPId update logic tests: all checks passed\n";
        return 0;
    }
    std::cerr << "MBPId update logic tests: " << g_failures << " check(s) failed\n";
    return 1;
}
