#include "ipc_server.h"
#include "app_ids.h"
#include "common/diag_log.h"
#include <sddl.h>
#include <vector>

#ifndef PIPE_REJECT_REMOTE_CLIENTS
#define PIPE_REJECT_REMOTE_CLIENTS 0x00000008
#endif

namespace opime {

IpcServer::IpcServer(RimeHost& host, Callbacks callbacks, const std::wstring& custom_pipe_name)
    : host_(host),
      cb_(std::move(callbacks)),
      pipe_name_(custom_pipe_name.empty() ? BuildPipeName() : custom_pipe_name) {}

IpcServer::~IpcServer() {
  Stop();
}

std::wstring IpcServer::BuildPipeName() {
  DWORD session_id = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session_id);
  return std::wstring(kPipePrefix) + std::to_wstring(session_id);
}

bool IpcServer::BuildPipeSecurityDescriptor(PSECURITY_DESCRIPTOR* out_sd) {
  if (!out_sd) return false;
  *out_sd = nullptr;

  // 关键修复：Windows SDDL 必须严格按 O:G:D:S: 顺序书写（D: 在 S: 之前）！
  // 此前误将 S: 写在 D: 之前导致 ConvertStringSecurityDescriptorToSecurityDescriptorW 失败，
  // 回退为默认管理员高完整性 ACL，进而导致所有普通程序与 UWP/LPAC 应用访问命名管道返回 ERROR_ACCESS_DENIED (5)。
  // 同时显式授权 ALL APPLICATION PACKAGES (AC / S-1-15-2-1) 与 ALL RESTRICTED APPLICATION PACKAGES (S-1-15-2-2，Win11 记事本/Edge/Chrome LPAC)，
  // 并设置 Untrusted/Low 强制完整性标签，配合 PIPE_REJECT_REMOTE_CLIENTS 仅允许本机进程通信。
  static constexpr const wchar_t* kCandidates[] = {
      L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;AU)(A;;GRGW;;;WD)"
      L"(A;;GRGW;;;AC)(A;;GRGW;;;S-1-15-2-2)"
      L"S:(ML;;NW;;;S-1-16-0)",
      L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;AU)(A;;GRGW;;;WD)"
      L"(A;;GRGW;;;AC)(A;;GRGW;;;S-1-15-2-2)"
      L"S:(ML;;NW;;;LW)",
      L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;WD)(A;;GRGW;;;AC)"
      L"S:(ML;;NW;;;LW)",
  };

  for (size_t i = 0; i < sizeof(kCandidates) / sizeof(kCandidates[0]); ++i) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            kCandidates[i], SDDL_REVISION_1, &sd, nullptr) && sd) {
      *out_sd = sd;
      DiagLog(L"core", "Pipe SDDL candidate[%zu] initialized successfully", i);
      return true;
    }
    DiagLog(L"core", "Pipe SDDL candidate[%zu] failed: err=%lu", i, GetLastError());
  }
  return false;
}

bool IpcServer::Start() {
  if (running_.exchange(true)) return true;
  accept_thread_ = std::thread(&IpcServer::AcceptLoop, this);
  return true;
}

void IpcServer::Stop() {
  if (!running_.exchange(false)) return;
  // 用一次短连接唤醒阻塞在 ConnectNamedPipe 的监听线程
  HANDLE h = CreateFileW(pipe_name_.c_str(), GENERIC_READ | GENERIC_WRITE,
                         0, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h != INVALID_HANDLE_VALUE) {
    CloseHandle(h);
  }
  if (accept_thread_.joinable()) {
    accept_thread_.join();
  }
}

bool IpcServer::SendShutdownToRunningInstance() {
  std::wstring pname = BuildPipeName();
  HANDLE h = CreateFileW(pname.c_str(), GENERIC_READ | GENERIC_WRITE,
                         0, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  PacketHeader hdr{kIpcMagic, kIpcVersion, static_cast<uint16_t>(MsgType::kShutdown), 0};
  DWORD written = 0;
  WriteFile(h, &hdr, sizeof(hdr), &written, nullptr);
  CloseHandle(h);
  return true;
}

void IpcServer::AcceptLoop() {
  PSECURITY_DESCRIPTOR sd = nullptr;
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = FALSE;
  if (BuildPipeSecurityDescriptor(&sd)) {
    sa.lpSecurityDescriptor = sd;
  }

  bool logged_first_pipe = false;
  while (running_.load()) {
    HANDLE pipe = CreateNamedPipeW(
        pipe_name_.c_str(),
        PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        PIPE_UNLIMITED_INSTANCES,
        64 * 1024,
        64 * 1024,
        0,
        sd ? &sa : nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
      DiagLog(L"core", "CreateNamedPipeW failed: err=%lu", GetLastError());
      Sleep(50);
      continue;
    }
    if (!logged_first_pipe) {
      logged_first_pipe = true;
      DiagLog(L"core", "Named pipe listening (sd=%d)", sd ? 1 : 0);
    }

    BOOL connected = ConnectNamedPipe(pipe, nullptr)
                         ? TRUE
                         : (GetLastError() == ERROR_PIPE_CONNECTED);
    if (!running_.load()) {
      CloseHandle(pipe);
      break;
    }
    if (connected) {
      std::thread(&IpcServer::HandleClient, this, pipe).detach();
    } else {
      CloseHandle(pipe);
    }
  }

  if (sd) {
    LocalFree(sd);
  }
}

bool IpcServer::ReadExact(HANDLE pipe, void* dst, uint32_t len) {
  uint8_t* p = static_cast<uint8_t*>(dst);
  uint32_t got = 0;
  while (got < len) {
    DWORD chunk = 0;
    if (!ReadFile(pipe, p + got, len - got, &chunk, nullptr) || chunk == 0) {
      return false;
    }
    got += chunk;
  }
  return true;
}

bool IpcServer::WriteExact(HANDLE pipe, const void* src, uint32_t len) {
  const uint8_t* p = static_cast<const uint8_t*>(src);
  uint32_t sent = 0;
  while (sent < len) {
    DWORD chunk = 0;
    if (!WriteFile(pipe, p + sent, len - sent, &chunk, nullptr) || chunk == 0) {
      return false;
    }
    sent += chunk;
  }
  return true;
}

void IpcServer::HandleClient(HANDLE pipe) {
  while (running_.load()) {
    PacketHeader hdr{};
    if (!ReadExact(pipe, &hdr, sizeof(hdr))) break;
    if (hdr.magic != kIpcMagic || hdr.payload_len > (256u * 1024u)) break;

    std::vector<uint8_t> req(hdr.payload_len);
    if (hdr.payload_len > 0 && !ReadExact(pipe, req.data(), hdr.payload_len)) break;

    EngineStateReply reply{};
    auto type = static_cast<MsgType>(hdr.type);
    switch (type) {
      case MsgType::kCreateSession: {
        reply.session_id = host_.CreateSession();
        if (reply.session_id != 0) {
          host_.QuerySessionState(reply.session_id, reply);
          if (cb_.on_state_changed) cb_.on_state_changed(reply);
        }
        break;
      }
      case MsgType::kDestroySession: {
        if (req.size() >= sizeof(SessionOnlyPayload)) {
          SessionOnlyPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          host_.DestroySession(p.session_id);
          if (cb_.on_hide_ui) cb_.on_hide_ui();
        }
        break;
      }
      case MsgType::kProcessKey: {
        if (req.size() >= sizeof(KeyReqPayload)) {
          KeyReqPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          if (host_.ProcessKey(p.session_id, p.keycode, p.mask, reply)) {
            if (cb_.on_state_changed) cb_.on_state_changed(reply);
          }
        }
        break;
      }
      case MsgType::kUpdateCaret: {
        if (req.size() >= sizeof(CaretReqPayload)) {
          CaretReqPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          RECT rc{p.left, p.top, p.right, p.bottom};
          if (cb_.on_caret_moved) cb_.on_caret_moved(rc);
        }
        break;
      }
      case MsgType::kFocusIn: {
        if (req.size() >= sizeof(SessionOnlyPayload)) {
          SessionOnlyPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          if (host_.QuerySessionState(p.session_id, reply)) {
            if (cb_.on_state_changed) cb_.on_state_changed(reply);
          }
        }
        break;
      }
      case MsgType::kFocusOut: {
        if (cb_.on_hide_ui) cb_.on_hide_ui();
        break;
      }
      case MsgType::kClearComposition: {
        if (req.size() >= sizeof(SessionOnlyPayload)) {
          SessionOnlyPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          if (host_.ClearComposition(p.session_id, reply)) {
            if (cb_.on_state_changed) cb_.on_state_changed(reply);
          }
        }
        break;
      }
      case MsgType::kCommitComposition: {
        if (req.size() >= sizeof(SessionOnlyPayload)) {
          SessionOnlyPayload p{};
          std::memcpy(&p, req.data(), sizeof(p));
          if (host_.CommitComposition(p.session_id, reply)) {
            if (cb_.on_state_changed) cb_.on_state_changed(reply);
          }
        }
        break;
      }
      case MsgType::kShutdown: {
        if (cb_.on_shutdown) cb_.on_shutdown();
        FlushFileBuffers(pipe);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        return;
      }
      default:
        break;
    }

    std::vector<uint8_t> body = SerializeReply(reply);
    PacketHeader resp{kIpcMagic, kIpcVersion, hdr.type, static_cast<uint32_t>(body.size())};
    if (!WriteExact(pipe, &resp, sizeof(resp))) break;
    if (!body.empty() && !WriteExact(pipe, body.data(), static_cast<uint32_t>(body.size()))) break;
  }

  FlushFileBuffers(pipe);
  DisconnectNamedPipe(pipe);
  CloseHandle(pipe);
}

}  // namespace opime
