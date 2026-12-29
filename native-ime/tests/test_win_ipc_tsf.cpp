// Windows 端真实集成测试：验证 Named Pipe SDDL、IpcServer <-> IpcClient 全链路、
// librime + Lua + Octagram 整句/V模式/U模式/Shift切中英，以及 TSF COM DLL 接口实例化
#include <windows.h>
#include <msctf.h>
#include <objbase.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include "app_ids.h"
#include "keymap.h"
#include "core/ipc_server.h"
#include "core/rime_host.h"
#include "tsf/ipc_client.h"
#include "tsf/tsf_guids.h"

namespace {

int g_pass = 0;
int g_fail = 0;

void Check(bool cond, const char* msg) {
  if (cond) {
    ++g_pass;
    std::printf("  [PASS] %s\n", msg);
  } else {
    ++g_fail;
    std::fprintf(stderr, "  [FAIL] %s\n", msg);
  }
}

std::wstring Utf8ArgToWide(const char* s) {
  if (!s || !*s) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
  if (n <= 1) return {};
  std::wstring out(static_cast<size_t>(n - 1), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s, -1, out.data(), n);
  return out;
}

}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 4) {
    std::fprintf(stderr, "Usage: %s <shared_data_dir> <user_data_dir> <tsf_x64_dll_path>\n", argv[0]);
    return 2;
  }

  std::wstring shared_dir = Utf8ArgToWide(argv[1]);
  std::wstring user_dir = Utf8ArgToWide(argv[2]);
  std::wstring tsf_dll_path = Utf8ArgToWide(argv[3]);

  std::printf("=== Windows Native IPC + SDDL + Rime + TSF COM Integration Test ===\n");

  // 1. 验证 Named Pipe SDDL 构造在真实 Windows 内核上成功解析（回归测试：修复 S: 在 D: 前的致命缺陷）
  PSECURITY_DESCRIPTOR sd = nullptr;
  bool sddl_ok = opime::IpcServer::BuildPipeSecurityDescriptor(&sd);
  Check(sddl_ok && sd != nullptr, "BuildPipeSecurityDescriptor succeeds with valid D:...S:... SDDL");
  if (sd) LocalFree(sd);

  // 2. 启动真实 RimeHost（同步部署/加载离线词库与万象语法模型）+ 真实 IpcServer
  opime::RimeHost host;
  bool init_ok = host.Initialize(false, shared_dir, user_dir);
  Check(init_ok, "RimeHost::Initialize loads rime.dll and offline dictionaries");

  std::atomic<int> ui_state_callbacks{0};
  std::wstring pipe_name = L"\\\\.\\pipe\\OfflinePinyinTest_" + std::to_wstring(GetCurrentProcessId());
  opime::IpcServer::Callbacks cbs;
  cbs.on_state_changed = [&](const opime::EngineStateReply&) { ++ui_state_callbacks; };
  opime::IpcServer server(host, std::move(cbs), pipe_name);
  Check(server.Start(), "IpcServer::Start begins listening on Named Pipe");
  Sleep(100);

  // 3. 真实 IpcClient 连接管道并端到端测试整句、V模式、U模式与 Shift 切中英
  opime::IpcClient client;
  client.SetPipeNameForTest(pipe_name);
  Check(client.EnsureConnected(), "IpcClient connects to Named Pipe without ERROR_ACCESS_DENIED");

  uint64_t sid = client.CreateSession();
  Check(sid != 0, "IpcClient::CreateSession returns valid Rime session ID");

  auto feed_ascii = [&](const char* str, opime::EngineStateReply& out) -> bool {
    for (const char* p = str; *p; ++p) {
      if (!client.ProcessKey(sid, static_cast<unsigned char>(*p), 0, out)) return false;
    }
    return true;
  };

  opime::EngineStateReply reply{};
  Check(feed_ascii("jintiantianqizhenhao", reply), "ProcessKey streams full sentence over Named Pipe");
  Check(reply.handled && reply.is_composing && !reply.preedit.empty(),
        "Sentence input enters composing state with non-empty preedit");
  Check(!reply.candidates.empty() && reply.candidates[0].text == "今天天气真好",
        "Octagram sentence decode top candidate == 今天天气真好");
  Check(ui_state_callbacks.load() > 0, "IpcServer triggers UI state callbacks for CandidateWindow");

  Check(client.ProcessKey(sid, 0x20, 0, reply), "Space key selects top candidate over Named Pipe");
  Check(reply.commit_text == "今天天气真好", "Space commits 今天天气真好");

  // V 模式 Lua 插件测试
  Check(feed_ascii("v1234", reply), "V-mode input v1234 processed over Named Pipe");
  Check(reply.candidates.size() >= 3 && reply.candidates[2].text == "壹仟贰佰叁拾肆元整",
        "V-mode Lua returns 壹仟贰佰叁拾肆元整");
  Check(client.ClearComposition(sid, reply), "ClearComposition resets V-mode state");

  // U 模式拆字反查测试
  Check(feed_ascii("uriyue", reply), "U-mode input uriyue processed over Named Pipe");
  bool found_ming = false;
  for (const auto& c : reply.candidates) {
    if (c.text == "明") found_ming = true;
  }
  Check(found_ming, "U-mode radical lookup finds 明");
  client.ClearComposition(sid, reply);

  // Shift 单击切换中英文模式（验证 key_up 带 Shift+Release 掩码）
  Check(client.ProcessKey(sid, 0xFFE1, opime::kRimeShiftMask, reply), "Shift_L key-down sent");
  Check(client.ProcessKey(sid, 0xFFE1, opime::kRimeShiftMask | opime::kRimeReleaseMask, reply),
        "Shift_L key-up sent");
  Check(reply.ascii_mode == true, "Shift tap toggles ascii_mode ON");
  client.ProcessKey(sid, 0xFFE1, opime::kRimeShiftMask, reply);
  client.ProcessKey(sid, 0xFFE1, opime::kRimeShiftMask | opime::kRimeReleaseMask, reply);
  Check(reply.ascii_mode == false, "Second Shift tap toggles ascii_mode OFF");

  client.DestroySession(sid);
  client.Disconnect();
  server.Stop();
  host.Finalize();

  // 4. 真实加载 OfflinePinyinTSF_x64.dll 验证 COM 类工厂与全部 TSF 接口
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  HMODULE tsf_mod = LoadLibraryW(tsf_dll_path.c_str());
  Check(tsf_mod != nullptr, "LoadLibraryW loads OfflinePinyinTSF_x64.dll");
  if (tsf_mod) {
    using DllGetClassObjectFn = HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, LPVOID*);
    using DllCanUnloadNowFn = HRESULT(STDAPICALLTYPE*)();
    auto get_cls = reinterpret_cast<DllGetClassObjectFn>(GetProcAddress(tsf_mod, "DllGetClassObject"));
    auto can_unload = reinterpret_cast<DllCanUnloadNowFn>(GetProcAddress(tsf_mod, "DllCanUnloadNow"));
    Check(get_cls != nullptr && can_unload != nullptr, "TSF DLL exports DllGetClassObject and DllCanUnloadNow");
    if (get_cls) {
      IClassFactory* factory = nullptr;
      HRESULT hr = get_cls(opime::kClsidTextService, IID_IClassFactory, reinterpret_cast<void**>(&factory));
      Check(SUCCEEDED(hr) && factory != nullptr, "DllGetClassObject returns IClassFactory for CLSID_OfflinePinyinTSF");
      if (factory) {
        ITfTextInputProcessor* tip = nullptr;
        hr = factory->CreateInstance(nullptr, IID_ITfTextInputProcessor, reinterpret_cast<void**>(&tip));
        Check(SUCCEEDED(hr) && tip != nullptr, "IClassFactory creates ITfTextInputProcessor instance");
        if (tip) {
          void* p = nullptr;
          Check(SUCCEEDED(tip->QueryInterface(opime::kIidTfTextInputProcessorEx, &p)) && p,
                "TIP implements ITfTextInputProcessorEx");
          if (p) static_cast<IUnknown*>(p)->Release();
          p = nullptr;
          Check(SUCCEEDED(tip->QueryInterface(IID_ITfKeyEventSink, &p)) && p,
                "TIP implements ITfKeyEventSink");
          if (p) static_cast<IUnknown*>(p)->Release();
          p = nullptr;
          Check(SUCCEEDED(tip->QueryInterface(IID_ITfThreadMgrEventSink, &p)) && p,
                "TIP implements ITfThreadMgrEventSink");
          if (p) static_cast<IUnknown*>(p)->Release();
          p = nullptr;
          Check(SUCCEEDED(tip->QueryInterface(IID_ITfThreadFocusSink, &p)) && p,
                "TIP implements ITfThreadFocusSink");
          if (p) static_cast<IUnknown*>(p)->Release();
          p = nullptr;
          Check(SUCCEEDED(tip->QueryInterface(IID_ITfCompositionSink, &p)) && p,
                "TIP implements ITfCompositionSink");
          if (p) static_cast<IUnknown*>(p)->Release();
          tip->Release();
        }
        factory->Release();
      }
      if (can_unload) {
        Check(can_unload() == S_OK, "DllCanUnloadNow returns S_OK after releasing COM objects");
      }
    }
    FreeLibrary(tsf_mod);
  }
  CoUninitialize();

  std::printf("\nWindows integration tests: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
