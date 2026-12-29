#include "ipc_server.h"
#include "app_ids.h"
#include <sddl.h>
#include <vector>

namespace opime {

IpcServer::IpcServer(RimeHost& host, Callbacks callbacks)
    : host_(host), cb_(std::move(callbacks)), pipe_name_(BuildPipeName()) {}

IpcServer::~IpcServer() {
  Stop();
}

std::wstring IpcServer::BuildPipeName() {
  DWORD session_id = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session_id);
  return std::wstring(kPipePrefix) + std::to_wstring(session_id);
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
  // 允许低完整性与 UWP AppContainer (AC) 应用连接本命名管道
  PSECURITY_DESCRIPTOR sd = nullptr;
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = FALSE;
  if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
          L"S:(ML;;NW;;;LW)D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;AU)(A;;GRGW;;;AC)",
          SDDL_REVISION_1, &sd, nullptr)) {
    sa.lpSecurityDescriptor = sd;
  }

  while (running_.load()) {
    HANDLE pipe = CreateNamedPipeW(
        pipe_name_.c_str(),
        PIPE_ACCESS_DUPLEX,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        PIPE_UNLIMITED_INSTANCES,
        64 * 1024,
        64 * 1024,
        0,
        sd ? &sa : nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
      Sleep(50);
      continue;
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
