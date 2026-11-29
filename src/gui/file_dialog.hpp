#pragma once

#include <filesystem>
#include <optional>
#include <string_view>

namespace notecraft::gui {

// `owner` — natywny uchwyt okna (HWND na Windows), może być nullptr.
std::optional<std::filesystem::path> pick_open_file(
    std::wstring_view filter, std::wstring_view title,
    const std::filesystem::path& initial = {}, void* owner = nullptr);

std::optional<std::filesystem::path> pick_save_file(
    std::wstring_view filter, std::wstring_view title,
    const std::filesystem::path& initial = {},
    std::wstring_view default_ext = {}, void* owner = nullptr);

}  // namespace notecraft::gui
