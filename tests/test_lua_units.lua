-- tests/test_lua_units.lua
-- 纯 Lua 单元测试：验证 V 模式数字、人民币大写、日期、时间、算式计算器与 Unicode UTF-8 编码

local rime_dir = os.getenv("RIME_DIR")
if not rime_dir or rime_dir == "" then
  local script_dir = (arg and arg[0] and arg[0]:match("^(.*)[/\\]")) or "."
  rime_dir = script_dir .. "/../rime"
end
package.path = rime_dir .. "/lua/?.lua;" .. package.path
local vmod = require("mspy.v_mode_translator")._internal

local passed = 0
local failed = 0

local function assert_eq(name, actual, expected)
  if actual == expected then
    passed = passed + 1
  else
    failed = failed + 1
    io.stderr:write(string.format("[FAIL] %s: expected %q, got %q\n", name, tostring(expected), tostring(actual)))
  end
end

-- 1. 中文数字（小写 & 大写）
assert_eq("int 0 lower", vmod.int_str_to_zh("0", false), "零")
assert_eq("int 10 lower", vmod.int_str_to_zh("10", false), "十")
assert_eq("int 12 lower", vmod.int_str_to_zh("12", false), "十二")
assert_eq("int 100 lower", vmod.int_str_to_zh("100", false), "一百")
assert_eq("int 105 lower", vmod.int_str_to_zh("105", false), "一百零五")
assert_eq("int 1005 lower", vmod.int_str_to_zh("1005", false), "一千零五")
assert_eq("int 1234 lower", vmod.int_str_to_zh("1234", false), "一千二百三十四")
assert_eq("int 10000 lower", vmod.int_str_to_zh("10000", false), "一万")
assert_eq("int 10001 lower", vmod.int_str_to_zh("10001", false), "一万零一")
assert_eq("int 100000000 lower", vmod.int_str_to_zh("100000000", false), "一亿")
assert_eq("int 1234 upper", vmod.int_str_to_zh("1234", true), "壹仟贰佰叁拾肆")
assert_eq("int 10 upper", vmod.int_str_to_zh("10", true), "壹拾")
assert_eq("decimal 123.45 lower", vmod.number_to_zh("123", "45", false), "一百二十三点四五")
assert_eq("decimal 123.45 upper", vmod.number_to_zh("123", "45", true), "壹佰贰拾叁点肆伍")

-- 2. 人民币金额大写
assert_eq("rmb 0", vmod.number_to_rmb("0", ""), "零元整")
assert_eq("rmb 1234", vmod.number_to_rmb("1234", ""), "壹仟贰佰叁拾肆元整")
assert_eq("rmb 123.45", vmod.number_to_rmb("123", "45"), "壹佰贰拾叁元肆角伍分")
assert_eq("rmb 123.40", vmod.number_to_rmb("123", "40"), "壹佰贰拾叁元肆角整")
assert_eq("rmb 123.05", vmod.number_to_rmb("123", "05"), "壹佰贰拾叁元零伍分")
assert_eq("rmb 0.56", vmod.number_to_rmb("0", "56"), "伍角陆分")
assert_eq("rmb 100.00", vmod.number_to_rmb("100", "00"), "壹佰元整")

-- 3. 日期与时间
local dates = vmod.format_date_candidates("2026", "12", "29")
assert_eq("date[1]", dates[1][1], "2026年12月29日")
assert_eq("date[2]", dates[2][1], "二〇二六年十二月二十九日")
assert_eq("date[3]", dates[3][1], "二零二六年十二月二十九日")
assert_eq("date[4]", dates[4][1], "2026-12-29")
assert_eq("date[5]", dates[5][1], "2026/12/29")

local bad_dates = vmod.format_date_candidates("2026", "13", "40")
assert_eq("invalid date rejected", #bad_dates, 0)

local times = vmod.format_time_candidates("14", "30", nil)
assert_eq("time[1]", times[1][1], "14时30分")
assert_eq("time[2]", times[2][1], "十四时三十分")
assert_eq("time[4]", times[4][1], "14:30")

-- 4. 算术表达式计算器
assert_eq("calc 1+2", vmod.format_calc_number(vmod.eval_arithmetic("1+2")), "3")
assert_eq("calc (12+34)*5", vmod.format_calc_number(vmod.eval_arithmetic("(12+34)*5")), "230")
assert_eq("calc 10-3", vmod.format_calc_number(vmod.eval_arithmetic("10-3")), "7")
assert_eq("calc 100/8", vmod.format_calc_number(vmod.eval_arithmetic("100/8")), "12.5")
assert_eq("calc 2^10", vmod.format_calc_number(vmod.eval_arithmetic("2^10")), "1024")
assert_eq("calc 0.1+0.2", vmod.format_calc_number(vmod.eval_arithmetic("0.1+0.2")), "0.3")
assert_eq("calc div0 nil", vmod.eval_arithmetic("5/0"), nil)
assert_eq("calc incomplete nil", vmod.eval_arithmetic("12+"), nil)

-- 5. Unicode UTF-8 编码
assert_eq("unicode 4e2d", vmod.codepoint_to_utf8(0x4e2d), "中")
assert_eq("unicode 1f600", vmod.codepoint_to_utf8(0x1f600), "😀")
assert_eq("unicode invalid surrogate", vmod.codepoint_to_utf8(0xD800), nil)

print(string.format("Lua unit tests: %d passed, %d failed", passed, failed))
if failed > 0 then
  os.exit(1)
end
