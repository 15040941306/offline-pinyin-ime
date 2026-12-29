#include "text_service.h"
#include "keymap.h"
#include "common/diag_log.h"
#include "common/utf_util.h"
#include <oleauto.h>
#include <utility>

namespace opime {
namespace {

// 轻量级 TSF 编辑会话对象，用于安全写入预编辑串/提交文本并读取光标屏幕坐标
class StateEditSession final : public ITfEditSession {
 public:
  StateEditSession(OfflinePinyinTextService* service, ITfContext* context, EngineStateReply state)
      : service_(service), context_(context), state_(std::move(state)) {
    service_->AddRef();
    context_->AddRef();
  }

  ~StateEditSession() {
    if (context_) context_->Release();
    if (service_) service_->Release();
  }

  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
      *ppvObj = static_cast<ITfEditSession*>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  STDMETHODIMP_(ULONG) AddRef() override { return ++ref_count_; }
  STDMETHODIMP_(ULONG) Release() override {
    ULONG c = --ref_count_;
    if (c == 0) delete this;
    return c;
  }

  STDMETHODIMP DoEditSession(TfEditCookie ec) override {
    service_->ApplyStateInEditSession(ec, context_, state_);
    return S_OK;
  }

 private:
  std::atomic<LONG> ref_count_{1};
  OfflinePinyinTextService* service_;
  ITfContext* context_;
  EngineStateReply state_;
};

uint32_t ResolveExtendedVk(WPARAM wParam, LPARAM lParam) {
  UINT sc = static_cast<UINT>((lParam >> 16) & 0xFF);
  bool extended = ((lParam >> 24) & 1) != 0;
  if (wParam == VK_SHIFT) {
    UINT mapped = MapVirtualKeyW(sc, MAPVK_VSC_TO_VK_EX);
    if (mapped == VK_LSHIFT || mapped == VK_RSHIFT) return mapped;
    return (sc == 0x36) ? VK_RSHIFT : VK_LSHIFT;
  }
  if (wParam == VK_CONTROL) return extended ? VK_RCONTROL : VK_LCONTROL;
  if (wParam == VK_MENU) return extended ? VK_RMENU : VK_LMENU;
  return static_cast<uint32_t>(wParam);
}

uint32_t QueryAsciiChar(WPARAM wParam, LPARAM lParam, const BYTE key_state[256]) {
  // Ctrl/Alt 按下时不依赖 ToUnicodeEx，交由 keymap 按 VK 规则映射快捷键
  if ((key_state[VK_CONTROL] & 0x80) || (key_state[VK_MENU] & 0x80)) {
    return 0;
  }
  UINT sc = static_cast<UINT>((lParam >> 16) & 0xFF);
  WCHAR buf[4] = {0};
  // 0x04 (Win10 1607+) 避免扰动死键键盘状态；若老版本不支持则回退 0
  int ret = ToUnicodeEx(static_cast<UINT>(wParam), sc, key_state, buf, 4, 0x04, GetKeyboardLayout(0));
  if (ret == 0) {
    ret = ToUnicodeEx(static_cast<UINT>(wParam), sc, key_state, buf, 4, 0, GetKeyboardLayout(0));
  }
  if (ret == 1 && buf[0] >= 0x20 && buf[0] <= 0x7E) {
    return static_cast<uint32_t>(buf[0]);
  }
  return 0;
}

}  // namespace

OfflinePinyinTextService::OfflinePinyinTextService() {
  DllAddRef();
}

OfflinePinyinTextService::~OfflinePinyinTextService() {
  if (composition_) {
    composition_->Release();
    composition_ = nullptr;
  }
  if (session_id_ != 0) {
    ipc_.DestroySession(session_id_);
    session_id_ = 0;
  }
  DllRelease();
}

STDMETHODIMP OfflinePinyinTextService::QueryInterface(REFIID riid, void** ppvObj) {
  if (!ppvObj) return E_INVALIDARG;
  *ppvObj = nullptr;
  if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfTextInputProcessor) ||
      IsEqualIID(riid, kIidTfTextInputProcessorEx)) {
    *ppvObj = static_cast<ITfTextInputProcessorEx*>(this);
  } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
    *ppvObj = static_cast<ITfThreadMgrEventSink*>(this);
  } else if (IsEqualIID(riid, IID_ITfThreadFocusSink)) {
    *ppvObj = static_cast<ITfThreadFocusSink*>(this);
  } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
    *ppvObj = static_cast<ITfKeyEventSink*>(this);
  } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
    *ppvObj = static_cast<ITfCompositionSink*>(this);
  } else {
    return E_NOINTERFACE;
  }
  AddRef();
  return S_OK;
}

STDMETHODIMP_(ULONG) OfflinePinyinTextService::AddRef() {
  return ++ref_count_;
}

STDMETHODIMP_(ULONG) OfflinePinyinTextService::Release() {
  ULONG c = --ref_count_;
  if (c == 0) {
    delete this;
  }
  return c;
}

STDMETHODIMP OfflinePinyinTextService::Activate(ITfThreadMgr* ptim, TfClientId tid) {
  return ActivateEx(ptim, tid, 0);
}

STDMETHODIMP OfflinePinyinTextService::ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD /*dwFlags*/) {
  if (!ptim) return E_INVALIDARG;
  thread_mgr_ = ptim;
  thread_mgr_->AddRef();
  client_id_ = tid;

  // 注册焦点、线程焦点与文档管理器回调
  ITfSource* src = nullptr;
  if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&src))) && src) {
    src->AdviseSink(IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this),
                    &thread_mgr_sink_cookie_);
    src->AdviseSink(IID_ITfThreadFocusSink, static_cast<ITfThreadFocusSink*>(this),
                    &thread_focus_sink_cookie_);
    src->Release();
  }

  // 注册键盘事件回调
  ITfKeystrokeMgr* ks = nullptr;
  if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&ks))) && ks) {
    ks->AdviseKeyEventSink(client_id_, static_cast<ITfKeyEventSink*>(this), TRUE);
    ks->Release();
  }

  // 关键修复：激活时确保系统键盘开关处于“打开”状态并初始化输入模式 Compartment
  EnsureKeyboardOpen();
  SyncInputModeCompartment(false);

  if (!EnsureSession()) {
    DiagLog(L"tsf", "ActivateEx: initial EnsureSession deferred/failed");
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::Deactivate() {
  if (composition_) {
    composition_->Release();
    composition_ = nullptr;
  }
  if (session_id_ != 0) {
    ipc_.FocusOut(session_id_);
    ipc_.DestroySession(session_id_);
    session_id_ = 0;
  }
  ipc_.Disconnect();

  if (thread_mgr_) {
    ITfKeystrokeMgr* ks = nullptr;
    if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&ks))) && ks) {
      ks->UnadviseKeyEventSink(client_id_);
      ks->Release();
    }

    ITfSource* src = nullptr;
    if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&src))) && src) {
      if (thread_mgr_sink_cookie_ != TF_INVALID_COOKIE) {
        src->UnadviseSink(thread_mgr_sink_cookie_);
        thread_mgr_sink_cookie_ = TF_INVALID_COOKIE;
      }
      if (thread_focus_sink_cookie_ != TF_INVALID_COOKIE) {
        src->UnadviseSink(thread_focus_sink_cookie_);
        thread_focus_sink_cookie_ = TF_INVALID_COOKIE;
      }
      src->Release();
    }

    thread_mgr_->Release();
    thread_mgr_ = nullptr;
  }
  client_id_ = TF_CLIENTID_NULL;
  has_pending_reply_ = false;
  has_synced_ascii_ = false;
  return S_OK;
}

void OfflinePinyinTextService::EnsureKeyboardOpen() {
  if (!thread_mgr_ || client_id_ == TF_CLIENTID_NULL) return;
  ITfCompartmentMgr* comp_mgr = nullptr;
  if (FAILED(thread_mgr_->QueryInterface(IID_ITfCompartmentMgr,
                                         reinterpret_cast<void**>(&comp_mgr))) || !comp_mgr) {
    return;
  }
  ITfCompartment* open_comp = nullptr;
  if (SUCCEEDED(comp_mgr->GetCompartment(kGuidCompartmentKeyboardOpenClose, &open_comp)) && open_comp) {
    VARIANT var{};
    VariantInit(&var);
    bool need_open = true;
    if (SUCCEEDED(open_comp->GetValue(&var)) && var.vt == VT_I4 && var.lVal != 0) {
      need_open = false;
    }
    VariantClear(&var);
    if (need_open) {
      VARIANT open_val{};
      VariantInit(&open_val);
      open_val.vt = VT_I4;
      open_val.lVal = 1;
      open_comp->SetValue(client_id_, &open_val);
    }
    open_comp->Release();
  }
  comp_mgr->Release();
}

void OfflinePinyinTextService::SyncInputModeCompartment(bool ascii_mode) {
  if (has_synced_ascii_ && last_synced_ascii_ == ascii_mode) return;
  if (!thread_mgr_ || client_id_ == TF_CLIENTID_NULL) return;
  ITfCompartmentMgr* comp_mgr = nullptr;
  if (FAILED(thread_mgr_->QueryInterface(IID_ITfCompartmentMgr,
                                         reinterpret_cast<void**>(&comp_mgr))) || !comp_mgr) {
    return;
  }
  ITfCompartment* mode_comp = nullptr;
  if (SUCCEEDED(comp_mgr->GetCompartment(kGuidCompartmentKeyboardInputModeConversion, &mode_comp)) &&
      mode_comp) {
    VARIANT val{};
    VariantInit(&val);
    val.vt = VT_I4;
    val.lVal = ascii_mode ? 0 : (kTfConvModeNative | kTfConvModeSymbol);
    if (SUCCEEDED(mode_comp->SetValue(client_id_, &val))) {
      last_synced_ascii_ = ascii_mode;
      has_synced_ascii_ = true;
    }
    mode_comp->Release();
  }
  comp_mgr->Release();
}

bool OfflinePinyinTextService::EnsureSession() {
  if (session_id_ != 0) return true;
  session_id_ = ipc_.CreateSession();
  return session_id_ != 0;
}

STDMETHODIMP OfflinePinyinTextService::OnInitDocumentMgr(ITfDocumentMgr* /*pdim*/) {
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnUninitDocumentMgr(ITfDocumentMgr* /*pdim*/) {
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnSetFocus(ITfDocumentMgr* pdimFocus,
                                                  ITfDocumentMgr* /*pdimPrevFocus*/) {
  if (!pdimFocus) {
    if (session_id_ != 0) {
      ipc_.FocusOut(session_id_);
    }
    return S_OK;
  }
  EnsureKeyboardOpen();
  if (EnsureSession()) {
    EngineStateReply reply{};
    if (ipc_.FocusIn(session_id_, reply)) {
      SyncInputModeCompartment(reply.ascii_mode);
    }
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnPushContext(ITfContext* /*pic*/) {
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnPopContext(ITfContext* /*pic*/) {
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnSetThreadFocus() {
  EnsureKeyboardOpen();
  if (EnsureSession()) {
    EngineStateReply reply{};
    if (ipc_.FocusIn(session_id_, reply)) {
      SyncInputModeCompartment(reply.ascii_mode);
    }
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnKillThreadFocus() {
  if (session_id_ != 0) {
    ipc_.FocusOut(session_id_);
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnSetFocus(BOOL fForeground) {
  if (!fForeground && session_id_ != 0) {
    ipc_.FocusOut(session_id_);
  } else if (fForeground) {
    EnsureKeyboardOpen();
    if (EnsureSession()) {
      EngineStateReply reply{};
      if (ipc_.FocusIn(session_id_, reply)) {
        SyncInputModeCompartment(reply.ascii_mode);
      }
    }
  }
  return S_OK;
}

bool OfflinePinyinTextService::EvaluateKey(WPARAM wParam, LPARAM lParam, bool is_key_up,
                                           EngineStateReply& reply) {
  if (!EnsureSession()) return false;

  BYTE ks[256] = {0};
  GetKeyboardState(ks);

  WinKeyInput in{};
  in.vk = ResolveExtendedVk(wParam, lParam);
  in.scan_code = static_cast<uint32_t>((lParam >> 16) & 0xFF);
  in.unicode_char = is_key_up ? 0 : QueryAsciiChar(wParam, lParam, ks);
  in.is_key_up = is_key_up;
  in.shift_down = (ks[VK_SHIFT] & 0x80) != 0;
  in.ctrl_down = (ks[VK_CONTROL] & 0x80) != 0;
  in.alt_down = (ks[VK_MENU] & 0x80) != 0;
  in.win_down = ((ks[VK_LWIN] & 0x80) != 0) || ((ks[VK_RWIN] & 0x80) != 0);
  in.caps_lock_on = (ks[VK_CAPITAL] & 0x01) != 0;

  // Shift 抬起时 GetKeyboardState 已清除 Shift 位；按 librime ascii_composer 语义补齐 Shift+Release 掩码
  if (is_key_up && (in.vk == VK_LSHIFT || in.vk == VK_RSHIFT || in.vk == VK_SHIFT)) {
    in.shift_down = true;
  }

  // Win+... 组合键（如 Win+Space、Win+D）始终放行给系统
  if (in.win_down) return false;

  RimeKeyOut rk = TranslateWinKeyToRime(in);
  if (!rk.valid) return false;

  if (!ipc_.ProcessKey(session_id_, rk.keycode, rk.mask, reply)) {
    // 断线自动重建会话并重试一次
    session_id_ = 0;
    if (!EnsureSession() || !ipc_.ProcessKey(session_id_, rk.keycode, rk.mask, reply)) {
      return false;
    }
  }
  SyncInputModeCompartment(reply.ascii_mode);
  return true;
}

STDMETHODIMP OfflinePinyinTextService::OnTestKeyDown(ITfContext* /*pic*/, WPARAM wParam,
                                                     LPARAM lParam, BOOL* pfEaten) {
  if (!pfEaten) return E_INVALIDARG;
  *pfEaten = FALSE;
  has_pending_reply_ = false;

  EngineStateReply reply{};
  if (!EvaluateKey(wParam, lParam, false, reply)) {
    return S_OK;
  }

  // 若 Rime 消费了该键、产生了提交文本或仍在组词，则在 OnKeyDown 中应用变更
  bool need_apply = reply.handled || !reply.commit_text.empty();
  if (need_apply) {
    pending_reply_ = std::move(reply);
    pending_vk_ = wParam;
    pending_lparam_ = lParam;
    pending_is_up_ = false;
    has_pending_reply_ = true;
    *pfEaten = pending_reply_.handled ? TRUE : FALSE;
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnKeyDown(ITfContext* pic, WPARAM wParam,
                                                 LPARAM lParam, BOOL* pfEaten) {
  if (!pfEaten) return E_INVALIDARG;
  if (has_pending_reply_ && !pending_is_up_ && pending_vk_ == wParam) {
    EngineStateReply reply = std::move(pending_reply_);
    has_pending_reply_ = false;
    *pfEaten = reply.handled ? TRUE : FALSE;
    if (pic) {
      RequestApplyState(pic, reply);
    }
    return S_OK;
  }

  // 兜底：若宿主未先调用 OnTestKeyDown 而直接调用 OnKeyDown，则直接送入引擎处理
  has_pending_reply_ = false;
  EngineStateReply reply{};
  if (EvaluateKey(wParam, lParam, false, reply)) {
    bool need_apply = reply.handled || !reply.commit_text.empty();
    *pfEaten = reply.handled ? TRUE : FALSE;
    if (need_apply && pic) {
      RequestApplyState(pic, reply);
    }
    return S_OK;
  }

  *pfEaten = FALSE;
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnTestKeyUp(ITfContext* /*pic*/, WPARAM wParam,
                                                   LPARAM lParam, BOOL* pfEaten) {
  if (!pfEaten) return E_INVALIDARG;
  *pfEaten = FALSE;
  has_pending_reply_ = false;

  // 仅向 librime 转发修饰键抬起（支持 Shift 单击切中英、打字中途按 Shift 上屏并切英文）
  if (wParam != VK_SHIFT && wParam != VK_LSHIFT && wParam != VK_RSHIFT &&
      wParam != VK_CONTROL && wParam != VK_LCONTROL && wParam != VK_RCONTROL &&
      wParam != VK_CAPITAL) {
    return S_OK;
  }

  EngineStateReply reply{};
  if (!EvaluateKey(wParam, lParam, true, reply)) {
    return S_OK;
  }

  if (reply.handled || !reply.commit_text.empty() || composition_ != nullptr) {
    pending_reply_ = std::move(reply);
    pending_vk_ = wParam;
    pending_lparam_ = lParam;
    pending_is_up_ = true;
    has_pending_reply_ = true;
    *pfEaten = TRUE;
  }
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnKeyUp(ITfContext* pic, WPARAM wParam,
                                               LPARAM /*lParam*/, BOOL* pfEaten) {
  if (!pfEaten) return E_INVALIDARG;
  if (has_pending_reply_ && pending_is_up_ && pending_vk_ == wParam) {
    EngineStateReply reply = std::move(pending_reply_);
    has_pending_reply_ = false;
    *pfEaten = TRUE;
    if (pic) {
      RequestApplyState(pic, reply);
    }
    return S_OK;
  }
  *pfEaten = FALSE;
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnPreservedKey(ITfContext* /*pic*/, REFGUID /*rguid*/,
                                                      BOOL* pfEaten) {
  if (pfEaten) *pfEaten = FALSE;
  return S_OK;
}

STDMETHODIMP OfflinePinyinTextService::OnCompositionTerminated(TfEditCookie /*ecWrite*/,
                                                               ITfComposition* pComposition) {
  if (composition_ && composition_ == pComposition) {
    composition_->Release();
    composition_ = nullptr;
  }
  if (session_id_ != 0) {
    EngineStateReply dummy{};
    ipc_.ClearComposition(session_id_, dummy);
  }
  return S_OK;
}

void OfflinePinyinTextService::RequestApplyState(ITfContext* pic, const EngineStateReply& state) {
  auto* session = new StateEditSession(this, pic, state);
  HRESULT hr_session = S_OK;
  pic->RequestEditSession(client_id_, session, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hr_session);
  session->Release();
}

void OfflinePinyinTextService::EndCompositionIfNeeded(TfEditCookie ec) {
  if (!composition_) return;
  composition_->EndComposition(ec);
  composition_->Release();
  composition_ = nullptr;
}

void OfflinePinyinTextService::ReportCaretPosition(TfEditCookie ec, ITfContext* pic, ITfRange* range) {
  if (session_id_ == 0) return;

  // 1. 优先通过 TSF GetTextExt 获取精确字符外框屏幕坐标
  if (pic && range) {
    ITfContextView* view = nullptr;
    if (SUCCEEDED(pic->GetActiveView(&view)) && view) {
      RECT rc{};
      BOOL clipped = FALSE;
      if (SUCCEEDED(view->GetTextExt(ec, range, &rc, &clipped))) {
        if (rc.right > rc.left || rc.bottom > rc.top) {
          ipc_.UpdateCaret(session_id_, rc.left, rc.top, rc.right, rc.bottom);
          view->Release();
          return;
        }
      }
      view->Release();
    }
  }

  // 2. 回退通过 Win32 GetGUIThreadInfo 获取当前线程文本光标坐标（适配尚未排版完成的现代应用）
  GUITHREADINFO gti{};
  gti.cbSize = sizeof(gti);
  if (GetGUIThreadInfo(GetCurrentThreadId(), &gti) && gti.hwndCaret) {
    POINT tl{gti.rcCaret.left, gti.rcCaret.top};
    POINT br{gti.rcCaret.right, gti.rcCaret.bottom};
    if (ClientToScreen(gti.hwndCaret, &tl) && ClientToScreen(gti.hwndCaret, &br)) {
      if (br.y <= tl.y) br.y = tl.y + 20;
      if (br.x <= tl.x) br.x = tl.x + 2;
      ipc_.UpdateCaret(session_id_, tl.x, tl.y, br.x, br.y);
    }
  }
}

void OfflinePinyinTextService::ApplyStateInEditSession(TfEditCookie ec, ITfContext* pic,
                                                       const EngineStateReply& state) {
  if (!pic) return;

  // 1. 若有提交文本，将当前组合替换为最终中文/标点并结束组合
  if (!state.commit_text.empty()) {
    std::wstring wcommit = Utf8ToWide(state.commit_text);
    if (composition_) {
      ITfRange* range = nullptr;
      if (SUCCEEDED(composition_->GetRange(&range)) && range) {
        range->SetText(ec, 0, wcommit.c_str(), static_cast<LONG>(wcommit.size()));
        range->Collapse(ec, TF_ANCHOR_END);
        TF_SELECTION sel{};
        sel.range = range;
        sel.style.ase = TF_AE_NONE;
        sel.style.fInterimChar = FALSE;
        pic->SetSelection(ec, 1, &sel);
        range->Release();
      }
      EndCompositionIfNeeded(ec);
    } else {
      ITfInsertAtSelection* ins = nullptr;
      if (SUCCEEDED(pic->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&ins))) && ins) {
        ITfRange* range = nullptr;
        if (SUCCEEDED(ins->InsertTextAtSelection(ec, 0, wcommit.c_str(),
                                                 static_cast<LONG>(wcommit.size()), &range)) && range) {
          range->Collapse(ec, TF_ANCHOR_END);
          TF_SELECTION sel{};
          sel.range = range;
          sel.style.ase = TF_AE_NONE;
          sel.style.fInterimChar = FALSE;
          pic->SetSelection(ec, 1, &sel);
          range->Release();
        }
        ins->Release();
      }
    }
  }

  // 2. 更新或结束行内预编辑串
  if (state.is_composing && !state.preedit.empty()) {
    std::wstring wpre = Utf8ToWide(state.preedit);
    if (!composition_) {
      ITfInsertAtSelection* ins = nullptr;
      ITfContextComposition* ctx_comp = nullptr;
      if (SUCCEEDED(pic->QueryInterface(IID_ITfInsertAtSelection, reinterpret_cast<void**>(&ins))) &&
          SUCCEEDED(pic->QueryInterface(IID_ITfContextComposition, reinterpret_cast<void**>(&ctx_comp)))) {
        ITfRange* range = nullptr;
        if (SUCCEEDED(ins->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range)) && range) {
          ctx_comp->StartComposition(ec, range, static_cast<ITfCompositionSink*>(this), &composition_);
          range->Release();
        }
      }
      if (ctx_comp) ctx_comp->Release();
      if (ins) ins->Release();
    }

    if (composition_) {
      ITfRange* range = nullptr;
      if (SUCCEEDED(composition_->GetRange(&range)) && range) {
        range->SetText(ec, 0, wpre.c_str(), static_cast<LONG>(wpre.size()));

        // 将光标置于精确 UTF-16 偏移位置并上报屏幕坐标给 Direct2D 候选窗口
        ITfRange* caret_range = nullptr;
        if (SUCCEEDED(range->Clone(&caret_range)) && caret_range) {
          caret_range->Collapse(ec, TF_ANCHOR_START);
          LONG woff = Utf8OffsetToWideOffset(state.preedit, state.caret_pos);
          LONG shifted = 0;
          if (woff > 0) {
            caret_range->ShiftStart(ec, woff, &shifted, nullptr);
            caret_range->ShiftEnd(ec, woff, &shifted, nullptr);
          }
          TF_SELECTION sel{};
          sel.range = caret_range;
          sel.style.ase = TF_AE_NONE;
          sel.style.fInterimChar = FALSE;
          pic->SetSelection(ec, 1, &sel);
          ReportCaretPosition(ec, pic, range);
          caret_range->Release();
        }
        range->Release();
      }
    } else {
      ReportCaretPosition(ec, pic, nullptr);
    }
  } else {
    // 取消或提交完成且无后续组词：清空残留预编辑文本并结束组合
    if (composition_) {
      if (state.commit_text.empty()) {
        ITfRange* range = nullptr;
        if (SUCCEEDED(composition_->GetRange(&range)) && range) {
          range->SetText(ec, 0, L"", 0);
          range->Release();
        }
      }
      EndCompositionIfNeeded(ec);
    }
  }
}

}  // namespace opime
