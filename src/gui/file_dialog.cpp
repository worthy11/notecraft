#include "file_dialog.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#endif

#include <algorithm>
#include <cstring>

namespace notecraft::gui {
namespace {

std::wstring to_filter(std::wstring_view pattern) {
  std::wstring out(pattern);
  for (wchar_t& c : out) {
    if (c == L'|') {
      c = L'\0';
    }
  }
  if (out.empty() || out.back() != L'\0') {
    out.push_back(L'\0');
  }
  return out;
}

#ifdef _WIN32

std::wstring path_buffer(const std::filesystem::path& initial) {
  std::wstring buffer(MAX_PATH, L'\0');
  if (!initial.empty()) {
    const std::wstring text = initial.filename().wstring();
    const std::size_t n = std::min<std::size_t>(text.size(), MAX_PATH - 1);
    std::wmemcpy(buffer.data(), text.data(), n);
  }
  return buffer;
}

std::optional<std::filesystem::path> show_dialog(
    bool save, std::wstring_view filter, std::wstring_view title,
    const std::filesystem::path& initial, std::wstring_view default_ext,
    void* owner) {
  auto file = path_buffer(initial);
  const std::wstring filter_owned = to_filter(filter);
  std::wstring title_owned(title);
  std::wstring ext_owned(default_ext);

  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = static_cast<HWND>(owner);
  ofn.lpstrFilter = filter_owned.c_str();
  ofn.lpstrFile = file.data();
  ofn.nMaxFile = static_cast<DWORD>(file.size());
  ofn.lpstrTitle = title_owned.empty() ? nullptr : title_owned.c_str();
  ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
  if (!ext_owned.empty()) {
    ofn.lpstrDefExt = ext_owned.c_str();
  }
  if (save) {
    ofn.Flags |= OFN_OVERWRITEPROMPT;
  } else {
    ofn.Flags |= OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  }

  std::wstring initial_dir;
  if (!initial.empty()) {
    std::error_code ec;
    const auto parent = initial.has_parent_path() ? initial.parent_path()
                                                  : std::filesystem::current_path(ec);
    if (!parent.empty()) {
      initial_dir = parent.wstring();
      ofn.lpstrInitialDir = initial_dir.c_str();
    }
  }

  const BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
  if (!ok) {
    return std::nullopt;
  }
  file.resize(std::wcslen(file.c_str()));
  return std::filesystem::path(file);
}

#endif

}  // namespace

std::optional<std::filesystem::path> pick_open_file(
    std::wstring_view filter, std::wstring_view title,
    const std::filesystem::path& initial, void* owner) {
#ifdef _WIN32
  return show_dialog(false, filter, title, initial, {}, owner);
#else
  (void)filter;
  (void)title;
  (void)initial;
  (void)owner;
  return std::nullopt;
#endif
}

std::optional<std::filesystem::path> pick_save_file(
    std::wstring_view filter, std::wstring_view title,
    const std::filesystem::path& initial, std::wstring_view default_ext,
    void* owner) {
#ifdef _WIN32
  return show_dialog(true, filter, title, initial, default_ext, owner);
#else
  (void)filter;
  (void)title;
  (void)initial;
  (void)default_ext;
  (void)owner;
  return std::nullopt;
#endif
}

}  // namespace notecraft::gui
