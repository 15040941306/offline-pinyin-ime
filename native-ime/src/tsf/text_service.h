#pragma once

#include <windows.h>
#include <msctf.h>
#include <atomic>
#include <cstdint>
#include "ipc_client.h"
#include "protocol.h"
#include "tsf_guids.h"

namespace opime {

void DllAddRef();
void DllRelease();

// 100% 原创 Windows TSF 文本服务类（零 ATL/WTL/Weasel 依赖）
class OfflinePinyinTextService final : public ITfTextInputProcessorEx,
                                       public ITfThreadMgrEventSink,
                                       public ITfKeyEventSink,
                                       public ITfCompositionSink {
 public:
  OfflinePinyinTextService();
  ~OfflinePinyinTextService();

  // IUnknown
  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
  STDMETHODIMP_(ULONG) AddRef() override;
  STDMETHODIMP_(ULONG) Release() override;

  // ITfTextInputProcessor / ITfTextInputProcessorEx
  STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid) override;
  STDMETHODIMP ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD dwFlags) override;
  STDMETHODIMP Deactivate() override;

  // ITfThreadMgrEventSink
  STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* pdim) override;
  STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* pdim) override;
  STDMETHODIMP OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr* pdimPrevFocus) override;
  STDMETHODIMP OnPushContext(ITfContext* pic) override;
  STDMETHODIMP OnPopContext(ITfContext* pic) override;

  // ITfKeyEventSink
  STDMETHODIMP OnSetFocus(BOOL fForeground) override;
  STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
  STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
  STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
  STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
  STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten) override;

  // ITfCompositionSink
  STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition) override;

  // 供 EditSession 回调应用文本变更与光标位置更新
  void ApplyStateInEditSession(TfEditCookie ec, ITfContext* pic, const EngineStateReply& state);

 private:
  bool EnsureSession();
  bool EvaluateKey(WPARAM wParam, LPARAM lParam, bool is_key_up, EngineStateReply& reply);
  void RequestApplyState(ITfContext* pic, const EngineStateReply& state);
  void EndCompositionIfNeeded(TfEditCookie ec);
  void ReportCaretPosition(TfEditCookie ec, ITfContext* pic, ITfRange* range);

  std::atomic<LONG> ref_count_{1};
  ITfThreadMgr* thread_mgr_ = nullptr;
  TfClientId client_id_ = TF_CLIENTID_NULL;
  DWORD thread_mgr_sink_cookie_ = TF_INVALID_COOKIE;

  ITfComposition* composition_ = nullptr;
  IpcClient ipc_;
  uint64_t session_id_ = 0;

  bool has_pending_reply_ = false;
  EngineStateReply pending_reply_{};
};

}  // namespace opime
