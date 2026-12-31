// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 MBPId contributors
//
// Small bounded file reader used for update_state.txt / update_config.txt.
// Kept free of UE4SS/WinHTTP so the real file behavior can be unit-tested.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace mbpid::update
{

enum class TextFileRead
{
    Ok,
    Missing,
    Failed,
};

// Missing means the path does not exist. Failed means it exists but cannot be
// inspected/opened as a regular file, is larger than max_bytes, or a read
// returns fewer bytes than announced. On success text contains exactly the
// file bytes (no BOM stripping here; parsers handle a UTF-8 BOM if needed).
auto read_text_file_limited(const std::filesystem::path& path,
                            std::string& text,
                            std::size_t max_bytes) -> TextFileRead;

} // namespace mbpid::update
