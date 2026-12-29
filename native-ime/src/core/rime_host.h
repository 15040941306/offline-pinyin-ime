#pragma once

#include <windows.h>
#include <cstdint>
#include <mutex>
#include <string>
#include "protocol.h"
#include "rime_api.h"

namespace opime {

// 直接基于 librime C API 的单实例引擎宿主（动态加载 rime.dll，零 Weasel 依赖）
class RimeHost {
 public:
  RimeHost() = default;
  ~RimeHost();

  RimeHost(const RimeHost&) = delete;
  RimeHost& operator=(const RimeHost&) = delete;

  bool Initialize(bool full_deploy = false);
  void Finalize();
  bool Redeploy();

  uint64_t CreateSession();
  void DestroySession(uint64_t session_id);
  bool ProcessKey(uint64_t session_id, int32_t keycode, int32_t mask, EngineStateReply& reply);
  bool QuerySessionState(uint64_t session_id, EngineStateReply& reply);
  bool ClearComposition(uint64_t session_id, EngineStateReply& reply);
  bool CommitComposition(uint64_t session_id, EngineStateReply& reply);

  bool ToggleOptionOnActive(const char* option_name, bool& new_value);
  bool GetActiveAsciiMode();
  std::wstring GetUserDataDir() const { return user_data_dir_; }
  std::wstring GetSharedDataDir() const { return shared_data_dir_; }

 private:
  void FillStateLocked(uint64_t session_id, bool handled, const std::string& commit_text,
                       EngineStateReply& reply);
  bool InitRimeLocked(bool full_deploy);
  void ResolveDirectories();

  HMODULE rime_dll_ = nullptr;
  RimeApi* api_ = nullptr;
  bool initialized_ = false;
  uint64_t last_active_session_ = 0;

  std::wstring shared_data_dir_;
  std::wstring user_data_dir_;
  std::wstring log_dir_;
  std::string shared_dir_utf8_;
  std::string user_dir_utf8_;
  std::string log_dir_utf8_;

  mutable std::mutex mu_;
};

}  // namespace opime
