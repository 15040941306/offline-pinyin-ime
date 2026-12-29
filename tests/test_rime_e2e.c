// tests/test_rime_e2e.c
// 基于真实 librime C API 的端到端行为测试套件（加载真实词库、Octagram 语法模型与全部 Lua 插件）
#include <rime_api.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// X11 KeySym 常量
#define XK_BackSpace 0xff08
#define XK_Tab       0xff09
#define XK_Return    0xff0d
#define XK_Escape    0xff1b
#define XK_space     0x0020
#define XK_Shift_L   0xffe1
#define XK_Shift_R   0xffe2
#define XK_Control_L 0xffe3
#define XK_Page_Up   0xff55
#define XK_Page_Down 0xff56
#define XK_Down      0xff54
#define XK_Up        0xff52

// Rime modifier masks
#define kShiftMask   (1 << 0)
#define kControlMask (1 << 2)
#define kReleaseMask (1 << 30)

static RimeApi* api = NULL;
static RimeSessionId sid = 0;
static int g_pass = 0;
static int g_fail = 0;

static void reset_session(void) {
  api->clear_composition(sid);
  api->set_option(sid, "ascii_mode", False);
  api->set_option(sid, "ascii_punct", False);
  api->set_option(sid, "full_shape", False);
  api->set_option(sid, "traditionalization", False);
  api->set_option(sid, "emoji", False);
  // 发送空格外的中性提交重置 smart_punct 状态
  api->process_key(sid, XK_Escape, 0);
}

static void feed_key(int keycode, int mask, char* commit_buf, size_t buf_sz) {
  api->process_key(sid, keycode, mask);
  RIME_STRUCT(RimeCommit, commit);
  if (api->get_commit(sid, &commit)) {
    if (commit.text && commit_buf) {
      strncat(commit_buf, commit.text, buf_sz - strlen(commit_buf) - 1);
    }
    api->free_commit(&commit);
  }
}

static void feed_string(const char* s, char* commit_buf, size_t buf_sz) {
  for (const char* p = s; *p; ++p) {
    int kc = (unsigned char)*p;
    int mask = 0;
    if (*p >= 'A' && *p <= 'Z') mask = kShiftMask;
    feed_key(kc, mask, commit_buf, buf_sz);
  }
}

static void get_candidates(char out[][256], char comments[][256], int* count, int* page_size, int* page_no) {
  *count = 0;
  *page_size = 0;
  *page_no = 0;
  for (int i = 0; i < 10; ++i) {
    out[i][0] = '\0';
    if (comments) comments[i][0] = '\0';
  }
  RIME_STRUCT(RimeContext, ctx);
  if (api->get_context(sid, &ctx)) {
    *page_size = ctx.menu.page_size;
    *page_no = ctx.menu.page_no;
    int n = ctx.menu.num_candidates;
    if (n > 10) n = 10;
    for (int i = 0; i < n; ++i) {
      strncpy(out[i], ctx.menu.candidates[i].text ? ctx.menu.candidates[i].text : "", 255);
      out[i][255] = '\0';
      if (comments) {
        strncpy(comments[i], ctx.menu.candidates[i].comment ? ctx.menu.candidates[i].comment : "", 255);
        comments[i][255] = '\0';
      }
    }
    *count = n;
    api->free_context(&ctx);
  }
}

static void assert_str_eq(const char* name, const char* actual, const char* expected) {
  if (actual && expected && strcmp(actual, expected) == 0) {
    g_pass++;
    printf("  [PASS] %s => %s\n", name, actual);
  } else {
    g_fail++;
    fprintf(stderr, "  [FAIL] %s: expected \"%s\", got \"%s\"\n",
            name, expected ? expected : "(null)", actual ? actual : "(null)");
  }
}

static void assert_true(const char* name, int cond, const char* detail) {
  if (cond) {
    g_pass++;
    printf("  [PASS] %s (%s)\n", name, detail ? detail : "ok");
  } else {
    g_fail++;
    fprintf(stderr, "  [FAIL] %s (%s)\n", name, detail ? detail : "failed");
  }
}

static int candidates_contain(char cands[][256], int count, const char* needle) {
  for (int i = 0; i < count; ++i) {
    if (strcmp(cands[i], needle) == 0) return i;
  }
  return -1;
}

static int candidates_contain_substr(char cands[][256], int count, const char* needle) {
  for (int i = 0; i < count; ++i) {
    if (strstr(cands[i], needle) != NULL) return i;
  }
  return -1;
}

int main(int argc, char** argv) {
  const char* rime_dir = (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : getenv("RIME_DIR");
  if (!rime_dir || !rime_dir[0]) {
    rime_dir = "./rime";
  }

  api = rime_get_api();
  RIME_STRUCT(RimeTraits, traits);
  traits.shared_data_dir = "/usr/share/rime-data";
  traits.user_data_dir = rime_dir;
  traits.distribution_name = "rime-mspy-test";
  traits.distribution_code_name = "rime-mspy-test";
  traits.distribution_version = "1.0.0";
  traits.app_name = "rime.mspy_test";

  api->setup(&traits);
  api->initialize(&traits);

  sid = api->create_session();
  if (!sid) {
    fprintf(stderr, "Failed to create Rime session\n");
    return 1;
  }
  api->select_schema(sid, "mspy");

  char schema_id[64] = {0};
  api->get_current_schema(sid, schema_id, sizeof(schema_id));
  printf("=== Loaded schema: %s ===\n", schema_id);
  assert_str_eq("active schema is mspy", schema_id, "mspy");

  char cands[10][256];
  char comments[10][256];
  char commit_buf[1024];
  int n = 0, ps = 0, pno = 0;

  // --- 1. 全拼整句 + 5 候选 + -/= 翻页 ---
  printf("\n[1] 全拼整句、5 候选与 -/= 翻页\n");
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("jintiantianqizhenhao", commit_buf, sizeof(commit_buf));
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("page_size == 5", ps == 5, "page_size=5");
  assert_str_eq("sentence: jintiantianqizhenhao", cands[0], "今天天气真好");
  feed_key(XK_space, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("space commits top candidate", commit_buf, "今天天气真好");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("woxiangqubeijinglvyou", commit_buf, sizeof(commit_buf));
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("sentence: woxiangqubeijinglvyou", cands[0], "我想去北京旅游");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("xi'an", commit_buf, sizeof(commit_buf));
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("syllable delimiter xi'an", cands[0], "西安");

  // 翻页 - / =
  reset_session();
  feed_string("shi", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  char first_page_cand0[256];
  snprintf(first_page_cand0, sizeof(first_page_cand0), "%s", cands[0]);
  assert_true("initial page_no == 0", pno == 0, "page 0");
  feed_key('=', 0, NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("equal (=) flips to page 1", pno == 1 && strcmp(cands[0], first_page_cand0) != 0, cands[0]);
  feed_key('-', 0, NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("minus (-) flips back to page 0", pno == 0 && strcmp(cands[0], first_page_cand0) == 0, cands[0]);

  // 短英文词降权（中文优先）
  reset_session();
  feed_string("rug", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("reduce_english: rug -> 如果 #1", cands[0], "如果");

  reset_session();
  feed_string("bus", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("reduce_english: bus -> 不是 #1", cands[0], "不是");

  // --- 2. Enter 上屏原始英文/拼音 & Shift 切中英 ---
  printf("\n[2] Enter 上屏原始编码 & Shift 切换中英文\n");
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("nihao", commit_buf, sizeof(commit_buf));
  feed_key(XK_Return, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("Enter commits raw nihao", commit_buf, "nihao");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("ubuntu", commit_buf, sizeof(commit_buf));
  feed_key(XK_Return, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("Enter in u-prefix word commits raw ubuntu", commit_buf, "ubuntu");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("vscode", commit_buf, sizeof(commit_buf));
  feed_key(XK_Return, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("Enter in v-prefix word commits raw vscode", commit_buf, "vscode");

  // Shift_L 单击切换英文
  reset_session();
  feed_key(XK_Shift_L, 0, NULL, 0);
  feed_key(XK_Shift_L, kReleaseMask | kShiftMask, NULL, 0);
  assert_true("Shift_L tap switches to ascii_mode", api->get_option(sid, "ascii_mode") == True, "ascii_mode=true");
  // 再按 Shift_R 切回中文
  feed_key(XK_Shift_R, 0, NULL, 0);
  feed_key(XK_Shift_R, kReleaseMask | kShiftMask, NULL, 0);
  assert_true("Shift_R tap switches back to Chinese", api->get_option(sid, "ascii_mode") == False, "ascii_mode=false");

  // 打字中途按 Shift 上屏原始字母并切换英文
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("hello", commit_buf, sizeof(commit_buf));
  feed_key(XK_Shift_L, 0, commit_buf, sizeof(commit_buf));
  feed_key(XK_Shift_L, kReleaseMask | kShiftMask, commit_buf, sizeof(commit_buf));
  assert_str_eq("Shift while composing commits raw hello", commit_buf, "hello");
  assert_true("Shift while composing switches to ascii_mode", api->get_option(sid, "ascii_mode") == True, "ascii_mode=true");

  // Shift+A 组合键不切换英文模式
  reset_session();
  feed_key(XK_Shift_L, 0, NULL, 0);
  feed_key('A', kShiftMask, NULL, 0);
  feed_key(XK_Shift_L, kReleaseMask | kShiftMask, NULL, 0);
  assert_true("Shift+A chord stays in Chinese mode", api->get_option(sid, "ascii_mode") == False, "ascii_mode=false");

  // --- 3. 标点符号直出、成对引号、数字后智能半角、快捷键 ---
  printf("\n[3] 微软拼音标点直出、成对引号、数字后 . / : 智能半角与快捷键\n");
  reset_session();
  const char* pkeys[] = { ",", ".", "?", "!", ";", ":", "\\", "/", "<", ">", "[", "]", "{", "}", "(", ")", "$", "^", "_", "`", "~" };
  const char* pexp[]  = { "，", "。", "？", "！", "；", "：", "、", "/", "《", "》", "【", "】", "{", "}", "（", "）", "￥", "……", "——", "·", "~" };
  for (size_t i = 0; i < sizeof(pkeys)/sizeof(pkeys[0]); ++i) {
    memset(commit_buf, 0, sizeof(commit_buf));
    int kc = (unsigned char)pkeys[i][0];
    Bool handled = api->process_key(sid, kc, 0);
    RIME_STRUCT(RimeCommit, commit);
    if (api->get_commit(sid, &commit)) {
      if (commit.text) strncpy(commit_buf, commit.text, sizeof(commit_buf) - 1);
      api->free_commit(&commit);
    } else if (!handled) {
      // 未被引擎拦截的半角符号会直接透传给应用
      commit_buf[0] = (char)kc;
      commit_buf[1] = '\0';
    }
    char label[64];
    snprintf(label, sizeof(label), "punct '%s'", pkeys[i]);
    assert_str_eq(label, commit_buf, pexp[i]);
  }

  // 成对双引号 & 单引号
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_key('"', kShiftMask, commit_buf, sizeof(commit_buf));
  feed_key('"', kShiftMask, commit_buf, sizeof(commit_buf));
  assert_str_eq("paired double quotes", commit_buf, "“”");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_key('\'', 0, commit_buf, sizeof(commit_buf));
  feed_key('\'', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("paired single quotes", commit_buf, "‘’");

  // 组词时按 , 直接上屏「你好，」
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("nihao", commit_buf, sizeof(commit_buf));
  feed_key(',', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("nihao + comma commits 你好，", commit_buf, "你好，");

  // 数字后 . 保持半角小数点
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_key('3', 0, commit_buf, sizeof(commit_buf));
  feed_key('.', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("digit '3' then '.' -> half-width '.'", commit_buf, ".");
  // 再按一次 '.' 恢复中文句号
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_key('.', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("second '.' after '.' -> '。'", commit_buf, "。");

  // 数字后按住 Shift 输入 : 保持半角冒号（模拟 12:30）
  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_key('1', 0, commit_buf, sizeof(commit_buf));
  feed_key('2', 0, commit_buf, sizeof(commit_buf));
  feed_key(XK_Shift_L, 0, commit_buf, sizeof(commit_buf));
  feed_key(':', kShiftMask, commit_buf, sizeof(commit_buf));
  feed_key(XK_Shift_L, kReleaseMask | kShiftMask, commit_buf, sizeof(commit_buf));
  assert_str_eq("digit '12' + Shift+':' -> half-width ':'", commit_buf, ":");

  // Ctrl+. 切换中英文标点
  reset_session();
  feed_key('.', kControlMask, NULL, 0);
  assert_true("Ctrl+. toggles ascii_punct ON", api->get_option(sid, "ascii_punct") == True, "ascii_punct=true");
  feed_key('.', kControlMask, NULL, 0);
  assert_true("Ctrl+. toggles ascii_punct OFF", api->get_option(sid, "ascii_punct") == False, "ascii_punct=false");

  // Shift+Space 切换全角/半角
  reset_session();
  feed_key(XK_space, kShiftMask, NULL, 0);
  assert_true("Shift+Space toggles full_shape ON", api->get_option(sid, "full_shape") == True, "full_shape=true");
  feed_key(XK_space, kShiftMask, NULL, 0);
  assert_true("Shift+Space toggles full_shape OFF", api->get_option(sid, "full_shape") == False, "full_shape=false");

  // Ctrl+Shift+F 切换简繁
  reset_session();
  feed_key('F', kControlMask | kShiftMask, NULL, 0);
  assert_true("Ctrl+Shift+F toggles traditionalization ON", api->get_option(sid, "traditionalization") == True, "traditionalization=true");
  feed_string("zhongguo", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("traditionalization: zhongguo -> 中國", cands[0], "中國");
  reset_session();

  // --- 4. U 模式（笔画 + 拆字反查注音 + 分类符号）---
  printf("\n[4] U 模式（笔画、拆字反查注音、分类符号）\n");
  reset_session();
  feed_string("u", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("bare u shows stroke guide #1", cands[0], "一");

  reset_session();
  feed_string("uhs", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("u stroke uhs contains 十", candidates_contain(cands, n, "十") >= 0, cands[0]);

  reset_session();
  feed_string("uhspd", NULL, 0); // 用 d 代表点/捺
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("u stroke uhspd (with d) contains 木", candidates_contain(cands, n, "木") >= 0, cands[0]);

  reset_session();
  feed_string("uriyue", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  int idx_ming = candidates_contain(cands, n, "明");
  assert_true("u radical uriyue contains 明", idx_ming >= 0, cands[0]);
  assert_true("u radical 明 has pinyin reverse lookup comment",
              idx_ming >= 0 && strstr(comments[idx_ming], "ming") != NULL,
              idx_ming >= 0 ? comments[idx_ming] : "");

  reset_session();
  feed_string("umumu", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("u radical umumu contains 林", candidates_contain(cands, n, "林") >= 0, cands[0]);

  reset_session();
  feed_string("uhuohuo", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("u radical uhuohuo contains 炎", candidates_contain(cands, n, "炎") >= 0, cands[0]);

  reset_session();
  feed_string("usx", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("u symbols usx contains ＋", candidates_contain(cands, n, "＋") >= 0, cands[0]);

  // --- 5. V 模式（中文数字、人民币大写、日期时间、算式计算器、Unicode、a-e 选词）---
  printf("\n[5] V 模式（数字/金额/日期/时间/算式/Unicode 与 a-e 选词）\n");
  reset_session();
  feed_string("v", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_true("bare v shows quick date/time guide", n >= 3 && strstr(cands[0], "年") != NULL, cands[0]);

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v1234", commit_buf, sizeof(commit_buf));
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("v1234 cand[0]", cands[0], "一千二百三十四");
  assert_str_eq("v1234 cand[1]", cands[1], "壹仟贰佰叁拾肆");
  assert_str_eq("v1234 cand[2]", cands[2], "壹仟贰佰叁拾肆元整");
  assert_true("v1234 cand[0] comment has [a]", strstr(comments[0], "[a]") != NULL, comments[0]);
  feed_key('c', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v1234 + 'c' commits RMB uppercase", commit_buf, "壹仟贰佰叁拾肆元整");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v123.45", commit_buf, sizeof(commit_buf));
  feed_key('c', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v123.45 + 'c' commits 壹佰贰拾叁元肆角伍分", commit_buf, "壹佰贰拾叁元肆角伍分");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v2026n12y29r", commit_buf, sizeof(commit_buf));
  feed_key('b', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v2026n12y29r + 'b' commits 二〇二六年十二月二十九日", commit_buf, "二〇二六年十二月二十九日");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v2026-12-29", commit_buf, sizeof(commit_buf));
  feed_key('a', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v2026-12-29 + 'a' commits 2026年12月29日", commit_buf, "2026年12月29日");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v14:30", commit_buf, sizeof(commit_buf));
  feed_key('a', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v14:30 + 'a' commits 14时30分", commit_buf, "14时30分");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v(12+34)*5", commit_buf, sizeof(commit_buf));
  feed_key('a', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v(12+34)*5 + 'a' commits 230", commit_buf, "230");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v10-3", commit_buf, sizeof(commit_buf));
  feed_key('a', 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v10-3 + 'a' commits 7 (minus not hijacked by paging)", commit_buf, "7");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("vu4e2d", commit_buf, sizeof(commit_buf));
  feed_key(XK_space, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("vu4e2d + Space commits 中", commit_buf, "中");

  reset_session();
  memset(commit_buf, 0, sizeof(commit_buf));
  feed_string("v1234", commit_buf, sizeof(commit_buf));
  feed_key(XK_Return, 0, commit_buf, sizeof(commit_buf));
  assert_str_eq("v1234 + Enter commits raw v1234", commit_buf, "v1234");

  // --- 6. 常规拼音动态日期/时间/星期 ---
  printf("\n[6] 常规拼音动态日期/时间/星期 (riqi / shijian / xingqi)\n");
  reset_session();
  feed_string("riqi", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("riqi cand[0] stays 日期", cands[0], "日期");
  assert_true("riqi includes live date YYYY年M月D日", candidates_contain_substr(cands, n, "年") >= 1, cands[1]);

  reset_session();
  feed_string("shijian", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("shijian cand[0] stays 时间", cands[0], "时间");
  assert_true("shijian includes live time HH:MM", candidates_contain_substr(cands, n, ":") >= 1, cands[1]);

  reset_session();
  feed_string("xingqi", NULL, 0);
  get_candidates(cands, comments, &n, &ps, &pno);
  assert_str_eq("xingqi cand[0] stays 星期", cands[0], "星期");
  assert_true("xingqi includes live weekday 星期X", candidates_contain_substr(cands, n, "星期") >= 0 && n >= 2, cands[1]);

  api->destroy_session(sid);
  api->finalize();

  printf("\n========================================\n");
  printf("Rime E2E tests: %d passed, %d failed\n", g_pass, g_fail);
  printf("========================================\n");
  return g_fail > 0 ? 1 : 0;
}
