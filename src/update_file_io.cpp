// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
#include "update_file_io.hpp"

#include <fstream>
#include <system_error>

namespace mbpid::update
{

auto read_text_file_limited(const std::filesystem::path& path,
                            std::string& text,
                            std::size_t max_bytes) -> TextFileRead
{
    text.clear();
    std::error_code ec;
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) return TextFileRead::Failed;
    if (!exists) return TextFileRead::Missing;
    if (!std::filesystem::is_regular_file(path, ec) || ec) return TextFileRead::Failed;

    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return TextFileRead::Failed;
    const std::streamoff end = static_cast<std::streamoff>(in.tellg());
    if (end < 0 || static_cast<std::uintmax_t>(end) > max_bytes) return TextFileRead::Failed;
    in.seekg(0, std::ios::beg);
    if (!in) return TextFileRead::Failed;

    const std::size_t size = static_cast<std::size_t>(end);
    text.assign(size, '\0');
    if (size > 0)
    {
        in.read(text.data(), static_cast<std::streamsize>(size));
        if (in.bad() || static_cast<std::size_t>(in.gcount()) != size)
        {
            text.clear();
            return TextFileRead::Failed;
        }
    }
    return TextFileRead::Ok;
}

} // namespace mbpid::update
