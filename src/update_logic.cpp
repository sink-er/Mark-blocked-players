// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
#include "update_logic.hpp"

#include <charconv>
#include <limits>
#include <utility>

namespace mbpid::update
{
namespace
{

constexpr int kMaxJsonDepth = 48;
constexpr int kMaxVersionComponents = 4;
constexpr int kMaxComponentDigits = 9;

auto is_json_space(char c) -> bool
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

auto is_digit(char c) -> bool
{
    return c >= '0' && c <= '9';
}

auto hex_value(char c) -> int
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

auto append_utf8(std::string& out, std::uint32_t cp) -> bool
{
    if (cp <= 0x7F)
    {
        out.push_back(static_cast<char>(cp));
    }
    else if (cp <= 0x7FF)
    {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0xFFFF)
    {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0x10FFFF)
    {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    else
    {
        return false;
    }
    return true;
}

// A small JSON syntax reader used to validate the response structure and
// obtain one top-level string. It checks escapes, numbers and containers but
// copies raw string bytes as-is (the fixed HTTPS endpoint is expected to send
// UTF-8). It deliberately does not deserialize the whole API object into
// mod-owned types.
class ReleaseJsonReader
{
public:
    explicit ReleaseJsonReader(std::string_view input) : m_input(input) {}

    auto parse_top_level() -> bool
    {
        skip_space();
        if (!consume('{')) return false;
        skip_space();
        if (consume('}')) return finish();

        for (;;)
        {
            std::string key;
            if (!parse_string(&key)) return false;
            skip_space();
            if (!consume(':')) return false;
            skip_space();
            if (key == "tag_name")
            {
                if (m_has_tag_name || m_pos >= m_input.size() || m_input[m_pos] != '"') return false;
                std::string value;
                if (!parse_string(&value)) return false;
                m_tag_name = std::move(value);
                m_has_tag_name = true;
            }
            else
            {
                if (!skip_value(0)) return false;
            }
            skip_space();
            if (consume(','))
            {
                skip_space();
                continue;
            }
            if (consume('}')) return finish();
            return false;
        }
    }

    auto has_tag_name() const -> bool { return m_has_tag_name; }
    auto tag_name() const -> const std::string& { return m_tag_name; }

private:
    std::string_view m_input;
    std::size_t m_pos = 0;
    bool m_has_tag_name = false;
    std::string m_tag_name;

    auto finish() -> bool
    {
        skip_space();
        return m_pos == m_input.size();
    }

    auto skip_space() -> void
    {
        while (m_pos < m_input.size() && is_json_space(m_input[m_pos])) ++m_pos;
    }

    auto consume(char expected) -> bool
    {
        if (m_pos >= m_input.size() || m_input[m_pos] != expected) return false;
        ++m_pos;
        return true;
    }

    auto read_hex4(std::uint32_t& value) -> bool
    {
        if (m_input.size() - m_pos < 4) return false;
        value = 0;
        for (int i = 0; i < 4; ++i)
        {
            const int digit = hex_value(m_input[m_pos++]);
            if (digit < 0) return false;
            value = (value << 4) | static_cast<std::uint32_t>(digit);
        }
        return true;
    }

    auto parse_string(std::string* output) -> bool
    {
        if (m_pos >= m_input.size() || m_input[m_pos] != '"') return false;
        ++m_pos;
        std::string decoded;
        std::string& out = output ? *output : decoded;
        out.clear();
        while (m_pos < m_input.size())
        {
            const unsigned char c = static_cast<unsigned char>(m_input[m_pos++]);
            if (c == '"') return true;
            if (c != '\\')
            {
                if (c < 0x20) return false;
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (m_pos >= m_input.size()) return false;
            const char escaped = m_input[m_pos++];
            switch (escaped)
            {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u':
            {
                std::uint32_t cp = 0;
                if (!read_hex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF)
                {
                    if (m_input.size() - m_pos < 6 || m_input[m_pos] != '\\' || m_input[m_pos + 1] != 'u')
                        return false;
                    m_pos += 2;
                    std::uint32_t low = 0;
                    if (!read_hex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                }
                else if (cp >= 0xDC00 && cp <= 0xDFFF)
                {
                    return false;
                }
                if (!append_utf8(out, cp)) return false;
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    auto parse_number() -> bool
    {
        if (m_pos < m_input.size() && m_input[m_pos] == '-') ++m_pos;
        if (m_pos >= m_input.size()) return false;
        if (m_input[m_pos] == '0')
        {
            ++m_pos;
        }
        else if (m_input[m_pos] >= '1' && m_input[m_pos] <= '9')
        {
            while (m_pos < m_input.size() && is_digit(m_input[m_pos])) ++m_pos;
        }
        else
        {
            return false;
        }
        if (m_pos < m_input.size() && m_input[m_pos] == '.')
        {
            ++m_pos;
            if (m_pos >= m_input.size() || !is_digit(m_input[m_pos])) return false;
            while (m_pos < m_input.size() && is_digit(m_input[m_pos])) ++m_pos;
        }
        if (m_pos < m_input.size() && (m_input[m_pos] == 'e' || m_input[m_pos] == 'E'))
        {
            ++m_pos;
            if (m_pos < m_input.size() && (m_input[m_pos] == '+' || m_input[m_pos] == '-')) ++m_pos;
            if (m_pos >= m_input.size() || !is_digit(m_input[m_pos])) return false;
            while (m_pos < m_input.size() && is_digit(m_input[m_pos])) ++m_pos;
        }
        return true;
    }

    auto parse_literal(std::string_view literal) -> bool
    {
        if (m_input.substr(m_pos, literal.size()) != literal) return false;
        m_pos += literal.size();
        return true;
    }

    auto skip_value(int depth) -> bool
    {
        if (depth > kMaxJsonDepth) return false;
        skip_space();
        if (m_pos >= m_input.size()) return false;
        const char c = m_input[m_pos];
        if (c == '"') return parse_string(nullptr);
        if (c == '{')
        {
            ++m_pos;
            skip_space();
            if (consume('}')) return true;
            for (;;)
            {
                if (!parse_string(nullptr)) return false;
                skip_space();
                if (!consume(':')) return false;
                if (!skip_value(depth + 1)) return false;
                skip_space();
                if (consume(','))
                {
                    skip_space();
                    continue;
                }
                if (consume('}')) return true;
                return false;
            }
        }
        if (c == '[')
        {
            ++m_pos;
            skip_space();
            if (consume(']')) return true;
            for (;;)
            {
                if (!skip_value(depth + 1)) return false;
                skip_space();
                if (consume(','))
                {
                    skip_space();
                    continue;
                }
                if (consume(']')) return true;
                return false;
            }
        }
        if (c == 't') return parse_literal("true");
        if (c == 'f') return parse_literal("false");
        if (c == 'n') return parse_literal("null");
        return parse_number();
    }
};

auto trim_ascii_space(std::string_view text) -> std::string_view
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

auto strip_utf8_bom(std::string_view text) -> std::string_view
{
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF
        && static_cast<unsigned char>(text[1]) == 0xBB
        && static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3);
    return text;
}

auto bounded_ascii(std::string_view value, std::size_t limit) -> std::string
{
    const std::size_t count = value.size() < limit ? value.size() : limit;
    std::string out;
    out.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        out.push_back(c >= 0x20 && c < 0x7F ? static_cast<char>(c) : '?');
    }
    return out;
}

} // namespace

auto parse_version(std::string_view text) -> std::optional<Version>
{
    if (text.empty()) return std::nullopt;
    std::size_t pos = 0;
    if (text[0] == 'v' || text[0] == 'V') pos = 1;
    if (pos >= text.size()) return std::nullopt;

    Version version;
    for (;;)
    {
        if (version.component_count >= kMaxVersionComponents) return std::nullopt;
        const std::size_t start = pos;
        std::uint64_t value = 0;
        int digits = 0;
        while (pos < text.size() && is_digit(text[pos]))
        {
            if (++digits > kMaxComponentDigits) return std::nullopt;
            value = value * 10 + static_cast<unsigned>(text[pos] - '0');
            ++pos;
        }
        if (digits == 0) return std::nullopt;
        if (digits > 1 && text[start] == '0') return std::nullopt;
        version.components[static_cast<std::size_t>(version.component_count++)] = value;
        if (pos == text.size()) break;
        if (text[pos] != '.') return std::nullopt;
        ++pos;
        if (pos == text.size()) return std::nullopt;
    }
    if (version.component_count < 2) return std::nullopt;
    return version;
}

auto is_newer(const Version& candidate, const Version& current) -> bool
{
    for (std::size_t i = 0; i < candidate.components.size(); ++i)
    {
        if (candidate.components[i] != current.components[i])
            return candidate.components[i] > current.components[i];
    }
    return false;
}

auto format_version(const Version& version) -> std::string
{
    std::string out = "v";
    for (int i = 0; i < version.component_count && i < kMaxVersionComponents; ++i)
    {
        if (i > 0) out.push_back('.');
        out += std::to_string(version.components[static_cast<std::size_t>(i)]);
    }
    return out;
}

auto extract_latest_tag(std::string_view json) -> std::optional<std::string>
{
    ReleaseJsonReader reader(json);
    if (!reader.parse_top_level() || !reader.has_tag_name()) return std::nullopt;
    return reader.tag_name();
}

auto should_retry_http_status(unsigned status) -> bool
{
    return status >= 500 && status <= 599;
}

auto parse_last_attempt_utc(std::string_view state_text) -> std::optional<std::int64_t>
{
    state_text = strip_utf8_bom(state_text);
    std::optional<std::int64_t> last_attempt;
    bool version_ok = true;
    std::size_t start = 0;
    while (start <= state_text.size())
    {
        const std::size_t end = state_text.find('\n', start);
        const std::size_t length = end == std::string_view::npos ? state_text.size() - start : end - start;
        std::string_view line = trim_ascii_space(state_text.substr(start, length));
        if (!line.empty() && line.front() != '#')
        {
            const std::size_t equals = line.find('=');
            if (equals != std::string_view::npos)
            {
                const std::string_view key = trim_ascii_space(line.substr(0, equals));
                const std::string_view value = trim_ascii_space(line.substr(equals + 1));
                if (key == "version")
                {
                    if (value != "1") version_ok = false;
                }
                else if (key == "last_attempt_utc")
                {
                    if (last_attempt.has_value() || value.empty()) return std::nullopt;
                    std::int64_t parsed = 0;
                    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
                    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed <= 0)
                        return std::nullopt;
                    last_attempt = parsed;
                }
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    if (!version_ok) return std::nullopt;
    return last_attempt;
}

auto format_last_attempt_state(std::int64_t attempt_utc) -> std::string
{
    return "# MBPId update check state\nversion=1\nlast_attempt_utc=" + std::to_string(attempt_utc) + "\n";
}

auto is_check_due(std::optional<std::int64_t> last_attempt_utc, std::int64_t now_utc) -> bool
{
    if (!last_attempt_utc.has_value()) return true;
    if (now_utc < *last_attempt_utc) return false;
    return now_utc - *last_attempt_utc >= kCooldownSeconds;
}

auto format_status_snapshot(const StatusSnapshot& snapshot) -> std::string
{
    std::string out;
    out.reserve(kMaxStatusFileBytes);
    out += "# MBPId update check status\n";
    out += "version=1\n";
    out += "last_attempt_utc=" + std::to_string(snapshot.attempt_utc) + "\n";
    out += "finished_utc=" + std::to_string(snapshot.finished_utc) + "\n";
    out += "result=" + bounded_ascii(snapshot.result, 32) + "\n";
    out += "attempts=" + std::to_string(snapshot.attempts) + "\n";
    out += "latest_version=" + bounded_ascii(snapshot.latest_version, 24) + "\n";
    out += "http_status=" + std::to_string(snapshot.http_status) + "\n";
    out += "win_error=" + std::to_string(snapshot.win_error) + "\n";
    out += "error_kind=" + bounded_ascii(snapshot.error_kind, 32) + "\n";
    out += "detail=" + bounded_ascii(snapshot.detail, kMaxStatusDetailBytes) + "\n";
    if (out.size() > kMaxStatusFileBytes) out.resize(kMaxStatusFileBytes);
    return out;
}

auto parse_update_config(std::string_view text) -> UpdateConfig
{
    text = strip_utf8_bom(text);
    UpdateConfig config;
    std::size_t start = 0;
    while (start <= text.size())
    {
        const std::size_t end = text.find('\n', start);
        const std::size_t length = end == std::string_view::npos ? text.size() - start : end - start;
        const std::string_view line = trim_ascii_space(text.substr(start, length));
        if (!line.empty() && line.front() != '#')
        {
            const std::size_t equals = line.find('=');
            if (equals != std::string_view::npos)
            {
                const std::string_view key = trim_ascii_space(line.substr(0, equals));
                if (key == "enabled")
                {
                    std::string_view value = line.substr(equals + 1);
                    if (const std::size_t comment = value.find('#'); comment != std::string_view::npos)
                        value = value.substr(0, comment);
                    value = trim_ascii_space(value);
                    std::string lower_value;
                    lower_value.reserve(value.size());
                    for (const char c : value)
                        lower_value.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
                    if (lower_value == "1" || lower_value == "true" || lower_value == "on" || lower_value == "yes")
                    {
                        config.enabled = true;
                        config.invalid_value = false;
                    }
                    else if (lower_value == "0" || lower_value == "false" || lower_value == "off" || lower_value == "no")
                    {
                        config.enabled = false;
                        config.invalid_value = false;
                    }
                    else
                    {
                        config.enabled = true;
                        config.invalid_value = true;
                    }
                }
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    return config;
}

} // namespace mbpid::update
