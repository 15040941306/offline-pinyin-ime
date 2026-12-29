#pragma once

#ifdef _WIN32
#include <windows.h>
#include <string>

namespace opime {

inline std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}

inline std::string WideToUtf8(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

// 将 UTF-8 字节偏移精确转换为 UTF-16 码元偏移（用于 TSF 光标定位）
inline int32_t Utf8OffsetToWideOffset(const std::string& utf8, int32_t byte_offset) {
  if (byte_offset <= 0 || utf8.empty()) return 0;
  size_t clamped = static_cast<size_t>(byte_offset);
  if (clamped > utf8.size()) clamped = utf8.size();
  return MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(clamped), nullptr, 0);
}

}  // namespace opime
#endif
