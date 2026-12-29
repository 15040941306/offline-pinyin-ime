#pragma once

#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <memory>
#include "rime_session_mgr.h"

namespace opime {

class OfflinePinyinEngine;

class OfflinePinyinContextState final : public fcitx::InputContextProperty {
 public:
  OfflinePinyinContextState(OfflinePinyinEngine* engine, fcitx::InputContext* ic);
  ~OfflinePinyinContextState() override;

  uintptr_t EnsureSession();
  void ClearAndHide();
  void ApplyState(const LinuxEngineState& st);
  void SelectCandidate(int index);
  void ChangePage(bool backward);
  void KeyEvent(fcitx::KeyEvent& event);
  std::string SubModeLabel();

 private:
  OfflinePinyinEngine* engine_;
  fcitx::InputContext* ic_;
  uintptr_t session_id_ = 0;
};

class OfflinePinyinEngine final : public fcitx::InputMethodEngine {
 public:
  explicit OfflinePinyinEngine(fcitx::Instance* instance);
  ~OfflinePinyinEngine() override;

  void activate(const fcitx::InputMethodEntry& entry,
                fcitx::InputContextEvent& event) override;
  void deactivate(const fcitx::InputMethodEntry& entry,
                  fcitx::InputContextEvent& event) override;
  void reset(const fcitx::InputMethodEntry& entry,
             fcitx::InputContextEvent& event) override;
  void keyEvent(const fcitx::InputMethodEntry& entry,
                fcitx::KeyEvent& keyEvent) override;
  std::string subMode(const fcitx::InputMethodEntry& entry,
                      fcitx::InputContext& inputContext) override;

 private:
  fcitx::Instance* instance_;
  fcitx::FactoryFor<OfflinePinyinContextState> factory_;
};

class OfflinePinyinEngineFactory final : public fcitx::AddonFactory {
 public:
  fcitx::AddonInstance* create(fcitx::AddonManager* manager) override {
    return new OfflinePinyinEngine(manager->instance());
  }
};

}  // namespace opime
