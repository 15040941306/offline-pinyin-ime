// 原生 Linux IBus 输入法引擎 (ibus-engine-offline-pinyin)
// 直接基于 libibus-1.0 + librime 独立编写，零 ibus-rime / Weasel 代码
#include <ibus.h>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include "rime_session_mgr.h"

namespace {

constexpr int32_t kRimeShiftMask = 1 << 0;
constexpr int32_t kRimeLockMask = 1 << 1;
constexpr int32_t kRimeControlMask = 1 << 2;
constexpr int32_t kRimeAltMask = 1 << 3;
constexpr int32_t kRimeSuperMask = 1 << 6;
constexpr int32_t kRimeReleaseMask = 1 << 30;

int32_t ConvertIBusModifiers(guint state) {
  int32_t mask = 0;
  if (state & IBUS_SHIFT_MASK) mask |= kRimeShiftMask;
  if (state & IBUS_LOCK_MASK) mask |= kRimeLockMask;
  if (state & IBUS_CONTROL_MASK) mask |= kRimeControlMask;
  if (state & IBUS_MOD1_MASK) mask |= kRimeAltMask;
  if (state & IBUS_SUPER_MASK) mask |= kRimeSuperMask;
  if (state & IBUS_RELEASE_MASK) mask |= kRimeReleaseMask;
  return mask;
}

guint Utf8ByteOffsetToCharOffset(const std::string& utf8, int32_t byte_off) {
  if (byte_off <= 0 || utf8.empty()) return 0;
  gsize clamped = static_cast<gsize>(byte_off);
  if (clamped > utf8.size()) clamped = utf8.size();
  return static_cast<guint>(g_utf8_strlen(utf8.data(), static_cast<gssize>(clamped)));
}

struct IBusOfflinePinyinEngine {
  IBusEngine parent;
  uintptr_t session_id;
  IBusLookupTable* table;
  IBusPropList* props;
  IBusProperty* prop_ascii;
  IBusProperty* prop_punct;
  IBusProperty* prop_trad;
};

struct IBusOfflinePinyinEngineClass {
  IBusEngineClass parent;
};

GType ibus_offline_pinyin_engine_get_type(void);
G_DEFINE_TYPE(IBusOfflinePinyinEngine, ibus_offline_pinyin_engine, IBUS_TYPE_ENGINE)

static void UpdateProperties(IBusOfflinePinyinEngine* self, const opime::LinuxEngineState& st) {
  if (!self->props) return;
  if (self->prop_ascii) {
    IBusText* lbl = ibus_text_new_from_static_string(st.ascii_mode ? "模式：英文 (Shift)" : "模式：中文 (Shift)");
    ibus_property_set_label(self->prop_ascii, lbl);
    IBusText* sym = ibus_text_new_from_static_string(st.ascii_mode ? "英" : "中");
    ibus_property_set_symbol(self->prop_ascii, sym);
    ibus_engine_update_property(IBUS_ENGINE(self), self->prop_ascii);
  }
  if (self->prop_punct) {
    IBusText* lbl = ibus_text_new_from_static_string(st.ascii_punct ? "标点：英文 (Ctrl+.)" : "标点：中文 (Ctrl+.)");
    ibus_property_set_label(self->prop_punct, lbl);
    ibus_engine_update_property(IBUS_ENGINE(self), self->prop_punct);
  }
  if (self->prop_trad) {
    IBusText* lbl = ibus_text_new_from_static_string(st.traditional ? "字形：繁体 (Ctrl+Shift+F)" : "字形：简体 (Ctrl+Shift+F)");
    ibus_property_set_label(self->prop_trad, lbl);
    ibus_engine_update_property(IBUS_ENGINE(self), self->prop_trad);
  }
}

static void RenderState(IBusOfflinePinyinEngine* self, const opime::LinuxEngineState& st) {
  IBusEngine* eng = IBUS_ENGINE(self);
  UpdateProperties(self, st);

  if (!st.commit_text.empty()) {
    IBusText* commit = ibus_text_new_from_string(st.commit_text.c_str());
    ibus_engine_commit_text(eng, commit);
  }

  if (st.is_composing && !st.preedit.empty()) {
    IBusText* pre = ibus_text_new_from_string(st.preedit.c_str());
    guint len = static_cast<guint>(g_utf8_strlen(st.preedit.c_str(), -1));
    ibus_text_append_attribute(pre, IBUS_ATTR_TYPE_UNDERLINE, IBUS_ATTR_UNDERLINE_SINGLE, 0, len);
    guint caret = Utf8ByteOffsetToCharOffset(st.preedit, st.caret_pos);
    ibus_engine_update_preedit_text_with_mode(eng, pre, caret, TRUE, IBUS_ENGINE_PREEDIT_COMMIT);
  } else {
    ibus_engine_hide_preedit_text(eng);
  }

  if (st.is_composing && !st.candidates.empty()) {
    ibus_lookup_table_clear(self->table);
    ibus_lookup_table_set_page_size(self->table, static_cast<guint>(st.page_size > 0 ? st.page_size : 5));
    ibus_lookup_table_set_orientation(self->table, IBUS_ORIENTATION_HORIZONTAL);

    bool is_v_alpha = st.raw_input.size() >= 2 && st.raw_input[0] == 'v' &&
                      ((st.raw_input[1] >= '0' && st.raw_input[1] <= '9') ||
                       st.raw_input[1] == '(');

    for (size_t i = 0; i < st.candidates.size(); ++i) {
      std::string display = st.candidates[i].text;
      if (!st.candidates[i].comment.empty()) {
        display += " ";
        display += st.candidates[i].comment;
      }
      ibus_lookup_table_append_candidate(self->table, ibus_text_new_from_string(display.c_str()));

      std::string label_str = is_v_alpha
                                  ? std::string(1, static_cast<char>('a' + i))
                                  : std::to_string(i + 1);
      ibus_lookup_table_set_label(self->table, static_cast<guint>(i),
                                  ibus_text_new_from_string(label_str.c_str()));
    }

    guint hi = static_cast<guint>(st.highlighted_index >= 0 ? st.highlighted_index : 0);
    if (hi < st.candidates.size()) {
      ibus_lookup_table_set_cursor_pos(self->table, hi);
    }
    ibus_engine_update_lookup_table(eng, self->table, TRUE);
  } else {
    ibus_engine_hide_lookup_table(eng);
  }
}

static void EnsureSession(IBusOfflinePinyinEngine* self) {
  if (self->session_id == 0) {
    self->session_id = opime::RimeSessionMgr::Instance().CreateSession();
  }
}

static gboolean EngineProcessKeyEvent(IBusEngine* engine, guint keyval,
                                      guint /*keycode*/, guint state) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  // Super/Win 系统快捷键放行
  if (state & IBUS_SUPER_MASK) return FALSE;

  EnsureSession(self);
  if (self->session_id == 0) return FALSE;

  int32_t mask = ConvertIBusModifiers(state);
  opime::LinuxEngineState st{};
  if (!opime::RimeSessionMgr::Instance().ProcessKey(
          self->session_id, static_cast<int32_t>(keyval), mask, st)) {
    return FALSE;
  }

  if (st.handled || !st.commit_text.empty() || (state & IBUS_RELEASE_MASK)) {
    RenderState(self, st);
  }
  return st.handled ? TRUE : FALSE;
}

static void EngineFocusIn(IBusEngine* engine) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  EnsureSession(self);
  ibus_engine_register_properties(engine, self->props);
  opime::LinuxEngineState st{};
  if (self->session_id && opime::RimeSessionMgr::Instance().QueryState(self->session_id, st)) {
    UpdateProperties(self, st);
  }
}

static void EngineFocusOut(IBusEngine* engine) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  ibus_engine_hide_preedit_text(engine);
  ibus_engine_hide_lookup_table(engine);
  if (self->session_id) {
    opime::LinuxEngineState st{};
    opime::RimeSessionMgr::Instance().ClearComposition(self->session_id, st);
  }
}

static void EngineReset(IBusEngine* engine) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  ibus_engine_hide_preedit_text(engine);
  ibus_engine_hide_lookup_table(engine);
  if (self->session_id) {
    opime::LinuxEngineState st{};
    opime::RimeSessionMgr::Instance().ClearComposition(self->session_id, st);
  }
}

static void EngineCandidateClicked(IBusEngine* engine, guint index,
                                   guint /*button*/, guint /*state*/) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  if (!self->session_id) return;
  opime::LinuxEngineState st{};
  if (opime::RimeSessionMgr::Instance().SelectCandidateOnCurrentPage(
          self->session_id, static_cast<int32_t>(index), st)) {
    RenderState(self, st);
  }
}

static void EnginePageUp(IBusEngine* engine) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  if (!self->session_id) return;
  opime::LinuxEngineState st{};
  if (opime::RimeSessionMgr::Instance().ChangePage(self->session_id, true, st)) {
    RenderState(self, st);
  }
}

static void EnginePageDown(IBusEngine* engine) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  if (!self->session_id) return;
  opime::LinuxEngineState st{};
  if (opime::RimeSessionMgr::Instance().ChangePage(self->session_id, false, st)) {
    RenderState(self, st);
  }
}

static void EnginePropertyActivate(IBusEngine* engine, const gchar* prop_name,
                                   guint /*prop_state*/) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(engine);
  EnsureSession(self);
  if (!prop_name || !self->session_id) return;

  bool v = false;
  if (std::strcmp(prop_name, "mode.ascii") == 0) {
    opime::RimeSessionMgr::Instance().ToggleOption(self->session_id, "ascii_mode", v);
  } else if (std::strcmp(prop_name, "mode.punct") == 0) {
    opime::RimeSessionMgr::Instance().ToggleOption(self->session_id, "ascii_punct", v);
  } else if (std::strcmp(prop_name, "mode.trad") == 0) {
    opime::RimeSessionMgr::Instance().ToggleOption(self->session_id, "traditionalization", v);
  } else if (std::strcmp(prop_name, "action.deploy") == 0) {
    opime::RimeSessionMgr::Instance().Redeploy();
    self->session_id = opime::RimeSessionMgr::Instance().CreateSession();
  }

  opime::LinuxEngineState st{};
  if (opime::RimeSessionMgr::Instance().QueryState(self->session_id, st)) {
    UpdateProperties(self, st);
  }
}

static void EngineDestroy(IBusObject* object) {
  auto* self = reinterpret_cast<IBusOfflinePinyinEngine*>(object);
  if (self->session_id) {
    opime::RimeSessionMgr::Instance().DestroySession(self->session_id);
    self->session_id = 0;
  }
  if (self->table) {
    g_object_unref(self->table);
    self->table = nullptr;
  }
  if (self->props) {
    g_object_unref(self->props);
    self->props = nullptr;
  }
  IBUS_OBJECT_CLASS(ibus_offline_pinyin_engine_parent_class)->destroy(object);
}

static void ibus_offline_pinyin_engine_init(IBusOfflinePinyinEngine* self) {
  self->session_id = 0;
  self->table = ibus_lookup_table_new(5, 0, TRUE, FALSE);
  g_object_ref_sink(self->table);

  self->props = ibus_prop_list_new();
  g_object_ref_sink(self->props);

  self->prop_ascii = ibus_property_new(
      "mode.ascii", PROP_TYPE_NORMAL,
      ibus_text_new_from_static_string("模式：中文 (Shift)"), nullptr,
      ibus_text_new_from_static_string("切换中英文模式"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
  ibus_property_set_symbol(self->prop_ascii, ibus_text_new_from_static_string("中"));
  ibus_prop_list_append(self->props, self->prop_ascii);

  self->prop_punct = ibus_property_new(
      "mode.punct", PROP_TYPE_NORMAL,
      ibus_text_new_from_static_string("标点：中文 (Ctrl+.)"), nullptr,
      ibus_text_new_from_static_string("切换中英文标点"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
  ibus_prop_list_append(self->props, self->prop_punct);

  self->prop_trad = ibus_property_new(
      "mode.trad", PROP_TYPE_NORMAL,
      ibus_text_new_from_static_string("字形：简体 (Ctrl+Shift+F)"), nullptr,
      ibus_text_new_from_static_string("切换简体/繁体"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
  ibus_prop_list_append(self->props, self->prop_trad);

  IBusProperty* prop_deploy = ibus_property_new(
      "action.deploy", PROP_TYPE_NORMAL,
      ibus_text_new_from_static_string("重新部署离线词库"), nullptr,
      ibus_text_new_from_static_string("重新编译离线词库与配置"), TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
  ibus_prop_list_append(self->props, prop_deploy);
}

static void ibus_offline_pinyin_engine_class_init(IBusOfflinePinyinEngineClass* klass) {
  IBusObjectClass* obj_class = IBUS_OBJECT_CLASS(klass);
  obj_class->destroy = EngineDestroy;

  IBusEngineClass* eng_class = IBUS_ENGINE_CLASS(klass);
  eng_class->process_key_event = EngineProcessKeyEvent;
  eng_class->focus_in = EngineFocusIn;
  eng_class->focus_out = EngineFocusOut;
  eng_class->reset = EngineReset;
  eng_class->candidate_clicked = EngineCandidateClicked;
  eng_class->page_up = EnginePageUp;
  eng_class->page_down = EnginePageDown;
  eng_class->property_activate = EnginePropertyActivate;
}

static void OnBusDisconnected(IBusBus* /*bus*/, gpointer /*user_data*/) {
  ibus_quit();
}

static void OnSignal(int /*sig*/) {
  ibus_quit();
}

}  // namespace

int main(int argc, char* argv[]) {
  bool started_by_ibus = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--ibus") == 0) {
      started_by_ibus = true;
    }
  }

  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);

  if (!opime::RimeSessionMgr::Instance().Initialize(false)) {
    std::fprintf(stderr, "ibus-engine-offline-pinyin: failed to initialize librime\n");
    return 1;
  }

  ibus_init();
  IBusBus* bus = ibus_bus_new();
  if (!bus || !ibus_bus_is_connected(bus)) {
    std::fprintf(stderr, "ibus-engine-offline-pinyin: cannot connect to IBus daemon\n");
    opime::RimeSessionMgr::Instance().Finalize();
    return 1;
  }
  g_signal_connect(bus, "disconnected", G_CALLBACK(OnBusDisconnected), nullptr);

  IBusFactory* factory = ibus_factory_new(ibus_bus_get_connection(bus));
  ibus_factory_add_engine(factory, "offline-pinyin", ibus_offline_pinyin_engine_get_type());

  if (started_by_ibus) {
    ibus_bus_request_name(bus, "org.freedesktop.IBus.OfflinePinyin", 0);
  } else {
    IBusComponent* comp = ibus_component_new(
        "org.freedesktop.IBus.OfflinePinyin",
        "离线拼音输入法",
        "1.1.0",
        "MIT / GPLv3",
        "OfflinePinyin",
        "https://github.com/15040941306/offline-pinyin-ime",
        "",
        "offline-pinyin");
    ibus_component_add_engine(
        comp,
        ibus_engine_desc_new("offline-pinyin",
                             "离线拼音",
                             "完全离线的中文全拼输入法（对齐微软拼音行为）",
                             "zh_CN",
                             "MIT",
                             "OfflinePinyin",
                             "/usr/share/icons/hicolor/256x256/apps/offline-pinyin.png",
                             "us"));
    ibus_bus_register_component(bus, comp);
  }

  ibus_main();

  g_object_unref(factory);
  g_object_unref(bus);
  opime::RimeSessionMgr::Instance().Finalize();
  return 0;
}
