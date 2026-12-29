#pragma once

#include <windows.h>
#include <shlobj.h>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>

namespace opime {

// 轻量级生命周期与错误诊断日志（严格禁止记录用户输入内容或按键序列，仅记录初始化/管道/COM错误码）
inline void DiagLog(const wchar_t* module_name, const char* fmt, ...) {
  static std::mutex log_mu;
  std::lock_guard<std::mutex> lock(log_mu);

  wchar_t local_app[MAX_PATH] = {0};
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local_app))) {
    return;
  }

  std::error_code ec;
  std::filesystem::path dir = std::filesystem::path(local_app) / L"OfflinePinyin" / L"logs";
  std::filesystem::create_directories(dir, ec);
  if (ec) return;

  std::filesystem::path path = dir / (std::wstring(module_name) + L".log");
  FILE* fp = _wfopen(path.c_str(), L"ab");
  if (!fp) return;

  SYSTEMTIME st{};
  GetLocalTime(&st);
  std::fprintf(fp, "[%04u-%02u-%02u %02u:%02u:%02u.%03u pid=%lu] ",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
               static_cast<unsigned long>(GetCurrentProcessId()));

  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(fp, fmt, ap);
  va_end(ap);

  std::fputc('\n', fp);
  std::fclose(fp);
}

}  // namespace opime
