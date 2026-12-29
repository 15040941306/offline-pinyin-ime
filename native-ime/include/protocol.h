#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace opime {

// 原创二进制 Named Pipe IPC 协议（版本 1）
// 设计原则：零第三方依赖、定长包头 + 变长紧凑载荷、支持 x86 客户端 <-> x64 服务端跨架构通信
inline constexpr uint32_t kIpcMagic = 0x4F50494D;  // 'OPIM'
inline constexpr uint16_t kIpcVersion = 1;

enum class MsgType : uint16_t {
  kCreateSession = 1,
  kDestroySession = 2,
  kProcessKey = 3,
  kUpdateCaret = 4,
  kFocusIn = 5,
  kFocusOut = 6,
  kClearComposition = 7,
  kCommitComposition = 8,
  kSelectCandidate = 9,
  kChangePage = 10,
  kShutdown = 11,
};

#pragma pack(push, 1)
struct PacketHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t type;
  uint32_t payload_len;
};

struct KeyReqPayload {
  uint64_t session_id;
  int32_t keycode;
  int32_t mask;
};

struct CaretReqPayload {
  uint64_t session_id;
  int32_t left;
  int32_t top;
  int32_t right;
  int32_t bottom;
};

struct SessionOnlyPayload {
  uint64_t session_id;
};

struct SelectCandidatePayload {
  uint64_t session_id;
  int32_t index;
};

struct ChangePagePayload {
  uint64_t session_id;
  int32_t backward;
};
#pragma pack(pop)

struct CandidateItem {
  std::string text;
  std::string comment;
};

struct EngineStateReply {
  uint64_t session_id = 0;
  bool handled = false;
  bool is_composing = false;
  bool ascii_mode = false;
  bool ascii_punct = false;
  bool full_shape = false;
  bool is_last_page = true;
  int32_t caret_pos = 0;       // UTF-8 字节偏移
  int32_t page_size = 5;
  int32_t page_no = 0;
  int32_t highlighted_index = 0;
  std::string commit_text;
  std::string preedit;
  std::string raw_input;
  std::vector<CandidateItem> candidates;
};

// 紧凑二进制序列化（小端序，跨 x86/x64 一致）
inline void AppendU32(std::vector<uint8_t>& buf, uint32_t v) {
  const uint8_t b[4] = {
      static_cast<uint8_t>(v & 0xFFu),
      static_cast<uint8_t>((v >> 8) & 0xFFu),
      static_cast<uint8_t>((v >> 16) & 0xFFu),
      static_cast<uint8_t>((v >> 24) & 0xFFu),
  };
  buf.insert(buf.end(), b, b + 4);
}

inline void AppendU64(std::vector<uint8_t>& buf, uint64_t v) {
  AppendU32(buf, static_cast<uint32_t>(v & 0xFFFFFFFFull));
  AppendU32(buf, static_cast<uint32_t>((v >> 32) & 0xFFFFFFFFull));
}

inline void AppendString(std::vector<uint8_t>& buf, const std::string& s) {
  AppendU32(buf, static_cast<uint32_t>(s.size()));
  buf.insert(buf.end(), s.begin(), s.end());
}

inline bool ReadU32(const uint8_t* data, size_t len, size_t& off, uint32_t& out) {
  if (off + 4 > len) return false;
  out = static_cast<uint32_t>(data[off]) |
        (static_cast<uint32_t>(data[off + 1]) << 8) |
        (static_cast<uint32_t>(data[off + 2]) << 16) |
        (static_cast<uint32_t>(data[off + 3]) << 24);
  off += 4;
  return true;
}

inline bool ReadU64(const uint8_t* data, size_t len, size_t& off, uint64_t& out) {
  uint32_t lo = 0, hi = 0;
  if (!ReadU32(data, len, off, lo) || !ReadU32(data, len, off, hi)) return false;
  out = static_cast<uint64_t>(lo) | (static_cast<uint64_t>(hi) << 32);
  return true;
}

inline bool ReadString(const uint8_t* data, size_t len, size_t& off, std::string& out) {
  uint32_t sz = 0;
  if (!ReadU32(data, len, off, sz)) return false;
  if (off + sz > len) return false;
  out.assign(reinterpret_cast<const char*>(data + off), sz);
  off += sz;
  return true;
}

inline std::vector<uint8_t> SerializeReply(const EngineStateReply& r) {
  std::vector<uint8_t> buf;
  buf.reserve(256);
  AppendU64(buf, r.session_id);
  uint32_t flags = 0;
  if (r.handled) flags |= (1u << 0);
  if (r.is_composing) flags |= (1u << 1);
  if (r.ascii_mode) flags |= (1u << 2);
  if (r.ascii_punct) flags |= (1u << 3);
  if (r.full_shape) flags |= (1u << 4);
  if (r.is_last_page) flags |= (1u << 5);
  AppendU32(buf, flags);
  AppendU32(buf, static_cast<uint32_t>(r.caret_pos));
  AppendU32(buf, static_cast<uint32_t>(r.page_size));
  AppendU32(buf, static_cast<uint32_t>(r.page_no));
  AppendU32(buf, static_cast<uint32_t>(r.highlighted_index));
  AppendString(buf, r.commit_text);
  AppendString(buf, r.preedit);
  AppendString(buf, r.raw_input);
  AppendU32(buf, static_cast<uint32_t>(r.candidates.size()));
  for (const auto& c : r.candidates) {
    AppendString(buf, c.text);
    AppendString(buf, c.comment);
  }
  return buf;
}

inline bool DeserializeReply(const uint8_t* data, size_t len, EngineStateReply& r) {
  size_t off = 0;
  uint32_t flags = 0, caret = 0, ps = 0, pno = 0, hi = 0, cnt = 0;
  if (!ReadU64(data, len, off, r.session_id)) return false;
  if (!ReadU32(data, len, off, flags)) return false;
  if (!ReadU32(data, len, off, caret)) return false;
  if (!ReadU32(data, len, off, ps)) return false;
  if (!ReadU32(data, len, off, pno)) return false;
  if (!ReadU32(data, len, off, hi)) return false;
  r.handled = (flags & (1u << 0)) != 0;
  r.is_composing = (flags & (1u << 1)) != 0;
  r.ascii_mode = (flags & (1u << 2)) != 0;
  r.ascii_punct = (flags & (1u << 3)) != 0;
  r.full_shape = (flags & (1u << 4)) != 0;
  r.is_last_page = (flags & (1u << 5)) != 0;
  r.caret_pos = static_cast<int32_t>(caret);
  r.page_size = static_cast<int32_t>(ps);
  r.page_no = static_cast<int32_t>(pno);
  r.highlighted_index = static_cast<int32_t>(hi);
  if (!ReadString(data, len, off, r.commit_text)) return false;
  if (!ReadString(data, len, off, r.preedit)) return false;
  if (!ReadString(data, len, off, r.raw_input)) return false;
  if (!ReadU32(data, len, off, cnt) || cnt > 64) return false;
  r.candidates.clear();
  r.candidates.reserve(cnt);
  for (uint32_t i = 0; i < cnt; ++i) {
    CandidateItem item;
    if (!ReadString(data, len, off, item.text)) return false;
    if (!ReadString(data, len, off, item.comment)) return false;
    r.candidates.push_back(std::move(item));
  }
  return true;
}

}  // namespace opime
