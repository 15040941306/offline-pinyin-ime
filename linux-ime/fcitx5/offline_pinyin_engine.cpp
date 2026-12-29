// 原生 Linux Fcitx5 输入法插件 (libofflinepinyin.so)
// 直接基于 Fcitx5Core + librime 独立编写，零 fcitx5-rime / Weasel 代码
#include "offline_pinyin_engine.h"
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/text.h>
#include <algorithm>
#include <utility>
#include <vector>

namespace opime {
namespace {

constexpr int32_t kRimeShiftMask = 1 << 0;
constexpr int32_t kRimeLockMask = 1 << 1;
constexpr int32_t kRimeControlMask = 1 << 2;
constexpr int32_t kRimeAltMask = 1 << 3;
constexpr int32_t kRimeSuperMask = 1 << 6;
constexpr int32_t kRimeReleaseMask = 1 << 30;

int32_t ConvertFcitxKeyStates(const fcitx::KeyStates& states, bool is_release) {
  int32_t mask = 0;
  if (states.test(fcitx::KeyState::Shift)) mask |= kRimeShiftMask;
  if (states.test(fcitx::KeyState::CapsLock)) mask |= kRimeLockMask;
  if (states.test(fcitx::KeyState::Ctrl)) mask |= kRimeControlMask;
  if (states.test(fcitx::KeyState::Alt)) mask |= kRimeAltMask;
  if (states.test(fcitx::KeyState::Super)) mask |= kRimeSuperMask;
  if (is_release) mask |= kRimeReleaseMask;
  return mask;
}

class OfflinePinyinCandidateWord final : public fcitx::CandidateWord {
 public:
  OfflinePinyinCandidateWord(OfflinePinyinContextState* state, int index,
                             const std::string& text, const std::string& comment)
      : state_(state), index_(index) {
    fcitx::Text t;
    t.append(text);
    if (!comment.empty()) {
      t.append(" ");
      t.append(comment, fcitx::TextFormatFlag::DontCommit);
    }
    setText(std::move(t));
  }

  void select(fcitx::InputContext* /*ic*/) const override {
    if (state_) {
      state_->SelectCandidate(index_);
    }
  }

 private:
  OfflinePinyinContextState* state_;
  int index_;
};

class OfflinePinyinCandidateList final : public fcitx::CandidateList,
                                         public fcitx::PageableCandidateList {
 public:
  OfflinePinyinCandidateList(OfflinePinyinContextState* state, const LinuxEngineState& st)
      : state_(state),
        cursor_(st.highlighted_index),
        has_prev_(st.page_no > 0),
        has_next_(!st.is_last_page) {
    setPageable(this);

    bool is_v_alpha = st.raw_input.size() >= 2 && st.raw_input[0] == 'v' &&
                      ((st.raw_input[1] >= '0' && st.raw_input[1] <= '9') ||
                       st.raw_input[1] == '(');

    for (size_t i = 0; i < st.candidates.size(); ++i) {
      std::string lbl = is_v_alpha
                            ? std::string(1, static_cast<char>('a' + i))
                            : std::to_string(i + 1);
      labels_.emplace_back(lbl + " ");
      words_.push_back(std::make_unique<OfflinePinyinCandidateWord>(
          state_, static_cast<int>(i), st.candidates[i].text, st.candidates[i].comment));
    }
  }

  const fcitx::Text& label(int idx) const override { return labels_.at(static_cast<size_t>(idx)); }
  const fcitx::CandidateWord& candidate(int idx) const override {
    return *words_.at(static_cast<size_t>(idx));
  }
  int size() const override { return static_cast<int>(words_.size()); }
  int cursorIndex() const override { return cursor_; }
  fcitx::CandidateLayoutHint layoutHint() const override {
    return fcitx::CandidateLayoutHint::Horizontal;
  }

  bool hasPrev() const override { return has_prev_; }
  bool hasNext() const override { return has_next_; }
  void prev() override {
    if (state_) state_->ChangePage(true);
  }
  void next() override {
    if (state_) state_->ChangePage(false);
  }
  bool usedNextBefore() const override { return has_prev_; }

 private:
  OfflinePinyinContextState* state_;
  int cursor_ = 0;
  bool has_prev_ = false;
  bool has_next_ = false;
  std::vector<fcitx::Text> labels_;
  std::vector<std::unique_ptr<fcitx::CandidateWord>> words_;
};

}  // namespace

OfflinePinyinContextState::OfflinePinyinContextState(OfflinePinyinEngine* engine,
                                                     fcitx::InputContext* ic)
    : engine_(engine), ic_(ic) {}

OfflinePinyinContextState::~OfflinePinyinContextState() {
  if (session_id_ != 0) {
    RimeSessionMgr::Instance().DestroySession(session_id_);
    session_id_ = 0;
  }
}

uintptr_t OfflinePinyinContextState::EnsureSession() {
  if (session_id_ == 0) {
    session_id_ = RimeSessionMgr::Instance().CreateSession();
  }
  return session_id_;
}

void OfflinePinyinContextState::ClearAndHide() {
  if (session_id_ != 0) {
    LinuxEngineState dummy{};
    RimeSessionMgr::Instance().ClearComposition(session_id_, dummy);
  }
  ic_->inputPanel().reset();
  ic_->updatePreedit();
  ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

void OfflinePinyinContextState::ApplyState(const LinuxEngineState& st) {
  auto& panel = ic_->inputPanel();
  panel.reset();

  if (!st.commit_text.empty()) {
    ic_->commitString(st.commit_text);
  }

  if (st.is_composing && !st.preedit.empty()) {
    fcitx::Text preedit(st.preedit, fcitx::TextFormatFlag::Underline);
    preedit.setCursor(std::clamp<int>(st.caret_pos, 0, static_cast<int>(st.preedit.size())));
    if (ic_->capabilityFlags().test(fcitx::CapabilityFlag::Preedit)) {
      panel.setClientPreedit(preedit);
    } else {
      panel.setPreedit(preedit);
    }
  }

  if (st.is_composing && !st.candidates.empty()) {
    panel.setCandidateList(std::make_unique<OfflinePinyinCandidateList>(this, st));
  }

  ic_->updatePreedit();
  ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
  ic_->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
}

void OfflinePinyinContextState::SelectCandidate(int index) {
  if (session_id_ == 0) return;
  LinuxEngineState st{};
  if (RimeSessionMgr::Instance().SelectCandidateOnCurrentPage(session_id_, index, st)) {
    ApplyState(st);
  }
}

void OfflinePinyinContextState::ChangePage(bool backward) {
  if (session_id_ == 0) return;
  LinuxEngineState st{};
  if (RimeSessionMgr::Instance().ChangePage(session_id_, backward, st)) {
    ApplyState(st);
  }
}

void OfflinePinyinContextState::KeyEvent(fcitx::KeyEvent& event) {
  auto key = event.rawKey();
  if (key.states().test(fcitx::KeyState::Super)) {
    return;
  }

  uintptr_t sid = EnsureSession();
  if (sid == 0) return;

  int32_t sym = static_cast<int32_t>(key.sym());
  int32_t mask = ConvertFcitxKeyStates(key.states(), event.isRelease());

  LinuxEngineState st{};
  if (!RimeSessionMgr::Instance().ProcessKey(sid, sym, mask, st)) {
    return;
  }

  if (st.handled) {
    event.filterAndAccept();
  }
  if (st.handled || !st.commit_text.empty() || event.isRelease()) {
    ApplyState(st);
  }
}

std::string OfflinePinyinContextState::SubModeLabel() {
  if (session_id_ == 0) return "中";
  LinuxEngineState st{};
  if (RimeSessionMgr::Instance().QueryState(session_id_, st)) {
    return st.ascii_mode ? "英" : "中";
  }
  return "中";
}

OfflinePinyinEngine::OfflinePinyinEngine(fcitx::Instance* instance)
    : instance_(instance),
      factory_([this](fcitx::InputContext& ic) {
        return new OfflinePinyinContextState(this, &ic);
      }) {
  RimeSessionMgr::Instance().StartInitializeAsync(false);
  instance_->inputContextManager().registerProperty("offlinePinyinState", &factory_);
}

OfflinePinyinEngine::~OfflinePinyinEngine() {
  RimeSessionMgr::Instance().Finalize();
}

void OfflinePinyinEngine::activate(const fcitx::InputMethodEntry& /*entry*/,
                                   fcitx::InputContextEvent& event) {
  auto* state = event.inputContext()->propertyFor(&factory_);
  if (state) state->EnsureSession();
}

void OfflinePinyinEngine::deactivate(const fcitx::InputMethodEntry& /*entry*/,
                                     fcitx::InputContextEvent& event) {
  auto* state = event.inputContext()->propertyFor(&factory_);
  if (state) state->ClearAndHide();
}

void OfflinePinyinEngine::reset(const fcitx::InputMethodEntry& /*entry*/,
                                fcitx::InputContextEvent& event) {
  auto* state = event.inputContext()->propertyFor(&factory_);
  if (state) state->ClearAndHide();
}

void OfflinePinyinEngine::keyEvent(const fcitx::InputMethodEntry& /*entry*/,
                                   fcitx::KeyEvent& keyEvent) {
  auto* state = keyEvent.inputContext()->propertyFor(&factory_);
  if (state) state->KeyEvent(keyEvent);
}

std::string OfflinePinyinEngine::subMode(const fcitx::InputMethodEntry& /*entry*/,
                                         fcitx::InputContext& inputContext) {
  auto* state = inputContext.propertyFor(&factory_);
  return state ? state->SubModeLabel() : "中";
}

}  // namespace opime

FCITX_ADDON_FACTORY(opime::OfflinePinyinEngineFactory)
