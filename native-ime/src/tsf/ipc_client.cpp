#include "ipc_client.h"
#include "app_ids.h"
#include "common/diag_log.h"
#include <filesystem>
#include <vector>

namespace opime {

namespace {

bool ResolveCoreExePath(std::wstring& out_exe, std::wstring& out_dir) {
  // 1. 优先从当前 DLL/EXE 所在目录定位 OfflinePinyinCore.exe（不依赖注册表，速度更快）
  HMODULE hmod = nullptr;
  if (GetModuleHandleExW(
          GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
          reinterpret_cast<LPCWSTR>(&ResolveCoreExePath), &hmod) && hmod) {
    wchar_t mod_path[MAX_PATH] = {0};
    if (GetModuleFileNameW(hmod, mod_path, MAX_PATH) > 0) {
      std::error_code ec;
      std::filesystem::path dir = std::filesystem::path(mod_path).parent_path();
      std::filesystem::path cand = dir / kCoreExeName;
      if (std::filesystem::exists(cand, ec)) {
        out_dir = dir.wstring();
        out_exe = cand.wstring();
        return true;
      }
    }
  }

  // 2. 回退读取 HKLM\Software\OfflinePinyin\InstallDir
  wchar_t install_dir[MAX_PATH] = {0};
  DWORD buf_bytes = sizeof(install_dir);
  DWORD reg_type = 0;
  LONG rc = RegGetValueW(HKEY_LOCAL_MACHINE, kRegAppKey, L"InstallDir",
                         RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, &reg_type,
                         install_dir, &buf_bytes);
  if (rc != ERROR_SUCCESS) {
    buf_bytes = sizeof(install_dir);
    rc = RegGetValueW(HKEY_LOCAL_MACHINE, kRegAppKey, L"InstallDir",
                      RRF_RT_REG_SZ, &reg_type, install_dir, &buf_bytes);
  }
  if (rc != ERROR_SUCCESS || install_dir[0] == L'\0') {
    return false;
  }

  std::filesystem::path dir(install_dir);
  out_dir = dir.wstring();
  out_exe = (dir / kCoreExeName).wstring();
  return true;
}

}  // namespace

IpcClient::~IpcClient() {
  Disconnect();
}

std::wstring IpcClient::BuildPipeName() const {
  if (!custom_pipe_name_.empty()) {
    return custom_pipe_name_;
  }
  DWORD session_id = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session_id);
  return std::wstring(kPipePrefix) + std::to_wstring(session_id);
}

void IpcClient::Disconnect() {
  if (pipe_ != INVALID_HANDLE_VALUE) {
    CloseHandle(pipe_);
    pipe_ = INVALID_HANDLE_VALUE;
  }
}

bool IpcClient::TryLaunchCoreProcess() {
  DWORD now = GetTickCount();
  if (last_launch_tick_ != 0 && (now - last_launch_tick_) < 3000) {
    return false;
  }
  last_launch_tick_ = now;

  std::wstring exe_path, work_dir;
  if (!ResolveCoreExePath(exe_path, work_dir)) {
    DiagLog(L"tsf", "ResolveCoreExePath failed");
    return false;
  }

  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (CreateProcessW(exe_path.c_str(), nullptr, nullptr, nullptr, FALSE,
                     DETACHED_PROCESS | CREATE_NO_WINDOW, nullptr,
                     work_dir.c_str(), &si, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    DiagLog(L"tsf", "Launched OfflinePinyinCore.exe");
    return true;
  }
  DiagLog(L"tsf", "CreateProcessW(OfflinePinyinCore.exe) failed: err=%lu", GetLastError());
  return false;
}

bool IpcClient::EnsureConnected() {
  if (pipe_ != INVALID_HANDLE_VALUE) {
    return true;
  }

  std::wstring pipe_name = BuildPipeName();
  bool launched = false;
  DWORD last_err = 0;

  for (int attempt = 0; attempt < 35; ++attempt) {
    HANDLE h = CreateFileW(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE,
                           0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
      pipe_ = h;
      return true;
    }

    last_err = GetLastError();
    if (last_err == ERROR_PIPE_BUSY) {
      WaitNamedPipeW(pipe_name.c_str(), 150);
      continue;
    }
    if (last_err == ERROR_FILE_NOT_FOUND) {
      if (!launched && custom_pipe_name_.empty()) {
        launched = TryLaunchCoreProcess();
        if (!launched) {
          // 可能是刚启动过或沙箱禁止 CreateProcess，短暂等待已启动中的 Core 创建管道
          Sleep(60);
          if (attempt >= 5) break;
          continue;
        }
      }
      if (launched) {
        // WaitNamedPipeW 在管道尚未创建时会立即返回 0ms，因此改用短轮询等待 Core 完成建管
        Sleep(50);
        continue;
      }
    }
    break;
  }

  DWORD now = GetTickCount();
  if (last_err_log_tick_ == 0 || (now - last_err_log_tick_) > 5000) {
    last_err_log_tick_ = now;
    DiagLog(L"tsf", "Connect pipe failed: last_err=%lu (launched=%d)", last_err, launched ? 1 : 0);
  }
  return false;
}

bool IpcClient::WriteExact(const void* src, uint32_t len) {
  const uint8_t* p = static_cast<const uint8_t*>(src);
  uint32_t written_total = 0;
  while (written_total < len) {
    DWORD chunk = 0;
    if (!WriteFile(pipe_, p + written_total, len - written_total, &chunk, nullptr) || chunk == 0) {
      return false;
    }
    written_total += chunk;
  }
  return true;
}

bool IpcClient::ReadExact(void* dst, uint32_t len) {
  uint8_t* p = static_cast<uint8_t*>(dst);
  uint32_t read_total = 0;
  while (read_total < len) {
    DWORD chunk = 0;
    if (!ReadFile(pipe_, p + read_total, len - read_total, &chunk, nullptr) || chunk == 0) {
      return false;
    }
    read_total += chunk;
  }
  return true;
}

bool IpcClient::SendRequest(MsgType type, const void* payload, uint32_t payload_len,
                            EngineStateReply* reply) {
  for (int retry = 0; retry < 2; ++retry) {
    if (!EnsureConnected()) {
      return false;
    }
    PacketHeader req_hdr{kIpcMagic, kIpcVersion, static_cast<uint16_t>(type), payload_len};
    bool ok = WriteExact(&req_hdr, sizeof(req_hdr));
    if (ok && payload_len > 0) {
      ok = WriteExact(payload, payload_len);
    }
    if (!ok) {
      Disconnect();
      continue;
    }

    PacketHeader resp_hdr{};
    if (!ReadExact(&resp_hdr, sizeof(resp_hdr)) || resp_hdr.magic != kIpcMagic ||
        resp_hdr.payload_len > (1024u * 1024u)) {
      Disconnect();
      continue;
    }

    std::vector<uint8_t> body(resp_hdr.payload_len);
    if (resp_hdr.payload_len > 0 && !ReadExact(body.data(), resp_hdr.payload_len)) {
      Disconnect();
      continue;
    }

    if (reply) {
      return DeserializeReply(body.data(), body.size(), *reply);
    }
    return true;
  }
  return false;
}

uint64_t IpcClient::CreateSession() {
  EngineStateReply reply{};
  if (SendRequest(MsgType::kCreateSession, nullptr, 0, &reply)) {
    return reply.session_id;
  }
  return 0;
}

void IpcClient::DestroySession(uint64_t session_id) {
  if (session_id == 0) return;
  SessionOnlyPayload req{session_id};
  SendRequest(MsgType::kDestroySession, &req, sizeof(req), nullptr);
}

bool IpcClient::ProcessKey(uint64_t session_id, int32_t keycode, int32_t mask,
                           EngineStateReply& reply) {
  KeyReqPayload req{session_id, keycode, mask};
  return SendRequest(MsgType::kProcessKey, &req, sizeof(req), &reply);
}

bool IpcClient::UpdateCaret(uint64_t session_id, int32_t left, int32_t top,
                            int32_t right, int32_t bottom) {
  CaretReqPayload req{session_id, left, top, right, bottom};
  return SendRequest(MsgType::kUpdateCaret, &req, sizeof(req), nullptr);
}

bool IpcClient::FocusIn(uint64_t session_id, EngineStateReply& reply) {
  SessionOnlyPayload req{session_id};
  return SendRequest(MsgType::kFocusIn, &req, sizeof(req), &reply);
}

void IpcClient::FocusOut(uint64_t session_id) {
  if (session_id == 0) return;
  SessionOnlyPayload req{session_id};
  SendRequest(MsgType::kFocusOut, &req, sizeof(req), nullptr);
}

bool IpcClient::ClearComposition(uint64_t session_id, EngineStateReply& reply) {
  SessionOnlyPayload req{session_id};
  return SendRequest(MsgType::kClearComposition, &req, sizeof(req), &reply);
}

bool IpcClient::CommitComposition(uint64_t session_id, EngineStateReply& reply) {
  SessionOnlyPayload req{session_id};
  return SendRequest(MsgType::kCommitComposition, &req, sizeof(req), &reply);
}

}  // namespace opime
