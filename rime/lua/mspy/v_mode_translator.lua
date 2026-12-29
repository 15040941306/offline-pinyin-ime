-- lua/mspy/v_mode_translator.lua
-- 微软拼音 V 模式完整翻译器（纯 Lua 实现，零外部依赖，100% 离线）
-- 支持功能（完全对齐 Windows 10/11 微软拼音）：
--   1. 中文数字（小写/大写/逐位读法）：v1234、v123.45
--   2. 人民币金额大写：v1234 → 壹仟贰佰叁拾肆元整；v123.45 → 壹佰贰拾叁元肆角伍分
--   3. 日期转换：v2026n12y29r、v2026.12.29、v2026-12-29、v2026/12/29、v12y29r、v2026n12y
--   4. 时间转换：v14s30f、v14s30f25m、v14:30、v14:30:25
--   5. 数学算式计算器：v1+2、v(12+34)*5、v100/8、v2^10
--   6. Unicode 码位输入：vu4e2d → 中、vu1f600 → 😀
--   7. 快捷日期时间与分类符号：vrq、vsj、vxq、vbd、vsx、vxl、vjt、vsz、vdw

local M = {}

local DIGITS_LOWER = { [0] = "零", "一", "二", "三", "四", "五", "六", "七", "八", "九" }
local DIGITS_ZERO_O = { [0] = "〇", "一", "二", "三", "四", "五", "六", "七", "八", "九" }
local DIGITS_UPPER = { [0] = "零", "壹", "贰", "叁", "肆", "伍", "陆", "柒", "捌", "玖" }
local UNITS_LOWER = { "", "十", "百", "千" }
local UNITS_UPPER = { "", "拾", "佰", "仟" }
local BIG_UNITS = { "", "万", "亿", "万亿" }

local WEEKDAYS_ZH = { "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六" }
local WEEKDAYS_SHORT = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" }

-- 纯 Lua UTF-8 编码器（兼容 Lua 5.1/5.2/5.3/5.4 与 LuaJIT）
local function codepoint_to_utf8(cp)
  if not cp or cp < 0 or cp > 0x10FFFF then
    return nil
  end
  if cp >= 0xD800 and cp <= 0xDFFF then
    return nil -- 排除代理项
  end
  if cp <= 0x7F then
    return string.char(cp)
  elseif cp <= 0x7FF then
    local b1 = 0xC0 + math.floor(cp / 64)
    local b2 = 0x80 + (cp % 64)
    return string.char(b1, b2)
  elseif cp <= 0xFFFF then
    local b1 = 0xE0 + math.floor(cp / 4096)
    local b2 = 0x80 + (math.floor(cp / 64) % 64)
    local b3 = 0x80 + (cp % 64)
    return string.char(b1, b2, b3)
  else
    local b1 = 0xF0 + math.floor(cp / 262144)
    local b2 = 0x80 + (math.floor(cp / 4096) % 64)
    local b3 = 0x80 + (math.floor(cp / 64) % 64)
    local b4 = 0x80 + (cp % 64)
    return string.char(b1, b2, b3, b4)
  end
end

-- 将 0~9999 的 4 位整数节转换为中文
local function section_to_zh(sec, digits, units, omit_leading_one_ten)
  if sec == 0 then
    return ""
  end
  local out = {}
  local need_zero = false
  local d3 = math.floor(sec / 1000) % 10
  local d2 = math.floor(sec / 100) % 10
  local d1 = math.floor(sec / 10) % 10
  local d0 = sec % 10
  local arr = { d3, d2, d1, d0 }
  local pos_units = { units[4], units[3], units[2], units[1] }

  for i = 1, 4 do
    local d = arr[i]
    if d == 0 then
      if #out > 0 then
        need_zero = true
      end
    else
      if need_zero then
        table.insert(out, digits[0])
        need_zero = false
      end
      if i == 3 and d == 1 and #out == 0 and omit_leading_one_ten then
        table.insert(out, pos_units[i])
      else
        table.insert(out, digits[d] .. pos_units[i])
      end
    end
  end
  return table.concat(out)
end

-- 整数字符串转中文数字（支持最大 16 位整数）
local function int_str_to_zh(int_str, upper)
  int_str = int_str:gsub("^0+", "")
  if int_str == "" then
    return upper and DIGITS_UPPER[0] or DIGITS_LOWER[0]
  end
  if #int_str > 16 then
    return nil
  end
  local digits = upper and DIGITS_UPPER or DIGITS_LOWER
  local units = upper and UNITS_UPPER or UNITS_LOWER

  -- 从右向左每 4 位切分
  local sections = {}
  local idx = #int_str
  while idx > 0 do
    local start_idx = math.max(1, idx - 3)
    table.insert(sections, 1, tonumber(int_str:sub(start_idx, idx)))
    idx = start_idx - 1
  end

  local result = {}
  local total = #sections
  local prev_zero_gap = false

  for i = 1, total do
    local sec = sections[i]
    local big_idx = total - i + 1
    if sec == 0 then
      if #result > 0 then
        prev_zero_gap = true
      end
    else
      if #result > 0 and (prev_zero_gap or sec < 1000) then
        table.insert(result, digits[0])
      end
      prev_zero_gap = false
      local omit_one = (not upper) and (i == 1)
      local s = section_to_zh(sec, digits, units, omit_one)
      table.insert(result, s .. BIG_UNITS[big_idx])
    end
  end
  return table.concat(result)
end

-- 逐位数字读法（如 2026 -> 二〇二六 / 二零二六 / 贰零贰陆）
local function digits_verbatim(str, table_map)
  local out = {}
  for i = 1, #str do
    local ch = str:sub(i, i)
    if ch == "." then
      table.insert(out, "点")
    else
      local d = tonumber(ch)
      if d then
        table.insert(out, table_map[d])
      end
    end
  end
  return table.concat(out)
end

-- 小数转中文数字
local function number_to_zh(int_str, frac_str, upper)
  local int_part = int_str_to_zh(int_str, upper)
  if not int_part then
    return nil
  end
  if not frac_str or frac_str == "" then
    return int_part
  end
  local digits = upper and DIGITS_UPPER or DIGITS_LOWER
  return int_part .. "点" .. digits_verbatim(frac_str, digits)
end

-- 人民币大写转换
local function number_to_rmb(int_str, frac_str)
  local int_clean = int_str:gsub("^0+", "")
  if #int_clean > 16 then
    return nil
  end
  local int_zh = int_clean ~= "" and int_str_to_zh(int_clean, true) or nil

  local jiao, fen = 0, 0
  if frac_str and frac_str ~= "" then
    jiao = tonumber(frac_str:sub(1, 1)) or 0
    if #frac_str >= 2 then
      fen = tonumber(frac_str:sub(2, 2)) or 0
    end
  end

  if not int_zh and jiao == 0 and fen == 0 then
    return "零元整"
  end

  local out = {}
  if int_zh then
    table.insert(out, int_zh .. "元")
  end
  if jiao == 0 and fen == 0 then
    table.insert(out, "整")
  else
    if jiao > 0 then
      table.insert(out, DIGITS_UPPER[jiao] .. "角")
      if fen > 0 then
        table.insert(out, DIGITS_UPPER[fen] .. "分")
      else
        table.insert(out, "整")
      end
    else
      -- jiao == 0 and fen > 0
      if int_zh then
        table.insert(out, "零")
      end
      table.insert(out, DIGITS_UPPER[fen] .. "分")
    end
  end
  return table.concat(out)
end

-- 日期数字转中文（年份逐位，月/日按读法）
local function format_date_candidates(year_s, month_s, day_s)
  local out = {}
  local y = year_s and tonumber(year_s) or nil
  local m = month_s and tonumber(month_s) or nil
  local d = day_s and tonumber(day_s) or nil

  if m and (m < 1 or m > 12) then return out end
  if d and (d < 1 or d > 31) then return out end

  if y and m and d then
    local y_o = digits_verbatim(year_s, DIGITS_ZERO_O)
    local y_l = digits_verbatim(year_s, DIGITS_LOWER)
    local m_zh = int_str_to_zh(tostring(m), false)
    local d_zh = int_str_to_zh(tostring(d), false)
    table.insert(out, { string.format("%d年%d月%d日", y, m, d), "日期" })
    table.insert(out, { string.format("%s年%s月%s日", y_o, m_zh, d_zh), "中文日期" })
    table.insert(out, { string.format("%s年%s月%s日", y_l, m_zh, d_zh), "中文日期" })
    table.insert(out, { string.format("%04d-%02d-%02d", y, m, d), "ISO日期" })
    table.insert(out, { string.format("%04d/%02d/%02d", y, m, d), "斜杠日期" })
  elseif y and m then
    local y_o = digits_verbatim(year_s, DIGITS_ZERO_O)
    local y_l = digits_verbatim(year_s, DIGITS_LOWER)
    local m_zh = int_str_to_zh(tostring(m), false)
    table.insert(out, { string.format("%d年%d月", y, m), "年月" })
    table.insert(out, { string.format("%s年%s月", y_o, m_zh), "中文年月" })
    table.insert(out, { string.format("%s年%s月", y_l, m_zh), "中文年月" })
  elseif m and d then
    local m_zh = int_str_to_zh(tostring(m), false)
    local d_zh = int_str_to_zh(tostring(d), false)
    table.insert(out, { string.format("%d月%d日", m, d), "月日" })
    table.insert(out, { string.format("%s月%s日", m_zh, d_zh), "中文月日" })
  end
  return out
end

-- 时间转候选
local function format_time_candidates(h_s, m_s, s_s)
  local out = {}
  local h = tonumber(h_s)
  local mi = tonumber(m_s)
  local se = s_s and tonumber(s_s) or nil
  if not h or not mi or h < 0 or h > 23 or mi < 0 or mi > 59 then
    return out
  end
  if se and (se < 0 or se > 59) then
    return out
  end
  local h_zh = int_str_to_zh(tostring(h), false)
  local m_zh = int_str_to_zh(tostring(mi), false)
  if se then
    local s_zh = int_str_to_zh(tostring(se), false)
    table.insert(out, { string.format("%d时%d分%d秒", h, mi, se), "时间" })
    table.insert(out, { string.format("%s时%s分%s秒", h_zh, m_zh, s_zh), "中文时间" })
    table.insert(out, { string.format("%d点%d分%d秒", h, mi, se), "口语时间" })
    table.insert(out, { string.format("%02d:%02d:%02d", h, mi, se), "标准时间" })
  else
    table.insert(out, { string.format("%d时%d分", h, mi), "时间" })
    table.insert(out, { string.format("%s时%s分", h_zh, m_zh), "中文时间" })
    table.insert(out, { string.format("%d点%d分", h, mi), "口语时间" })
    table.insert(out, { string.format("%02d:%02d", h, mi), "标准时间" })
  end
  return out
end

-- 安全递归下降算术表达式求值器（支持 + - * / % ^ 括号 一元负号）
local function eval_arithmetic(expr)
  local pos = 1
  local len = #expr

  local function skip_ws()
    while pos <= len and expr:sub(pos, pos) == " " do
      pos = pos + 1
    end
  end

  local parse_expr

  local function parse_number()
    skip_ws()
    local s = expr:match("^%d+%.?%d*", pos)
    if not s then
      return nil
    end
    pos = pos + #s
    return tonumber(s)
  end

  local function parse_primary()
    skip_ws()
    local ch = expr:sub(pos, pos)
    if ch == "(" then
      pos = pos + 1
      local val = parse_expr()
      if not val then return nil end
      skip_ws()
      if expr:sub(pos, pos) ~= ")" then
        return nil
      end
      pos = pos + 1
      return val
    elseif ch == "-" then
      pos = pos + 1
      local val = parse_primary()
      return val and (-val) or nil
    elseif ch == "+" then
      pos = pos + 1
      return parse_primary()
    else
      return parse_number()
    end
  end

  local function parse_power()
    local left = parse_primary()
    if not left then return nil end
    skip_ws()
    if expr:sub(pos, pos) == "^" then
      pos = pos + 1
      local right = parse_power() -- 右结合
      if not right then return nil end
      return left ^ right
    end
    return left
  end

  local function parse_term()
    local left = parse_power()
    if not left then return nil end
    while true do
      skip_ws()
      local op = expr:sub(pos, pos)
      if op == "*" or op == "/" or op == "%" then
        pos = pos + 1
        local right = parse_power()
        if not right then return nil end
        if op == "*" then
          left = left * right
        elseif op == "/" then
          if right == 0 then return nil end
          left = left / right
        else
          if right == 0 then return nil end
          left = left % right
        end
      else
        break
      end
    end
    return left
  end

  parse_expr = function()
    local left = parse_term()
    if not left then return nil end
    while true do
      skip_ws()
      local op = expr:sub(pos, pos)
      if op == "+" or op == "-" then
        pos = pos + 1
        local right = parse_term()
        if not right then return nil end
        if op == "+" then
          left = left + right
        else
          left = left - right
        end
      else
        break
      end
    end
    return left
  end

  local val = parse_expr()
  skip_ws()
  if not val or pos <= len then
    return nil
  end
  if val ~= val or val == math.huge or val == -math.huge then
    return nil
  end
  return val
end

local function format_calc_number(val)
  -- 修正浮点微误差（如 0.1+0.2 = 0.30000000000000004）
  local rounded = math.floor(val + 0.5)
  if math.abs(val - rounded) < 1e-12 and math.abs(rounded) < 1e15 then
    return string.format("%.0f", rounded)
  end
  local s = string.format("%.10f", val)
  s = s:gsub("0+$", ""):gsub("%.$", "")
  return s
end

-- 常用分类符号表（vbd / vsx / vxl / vjt / vsz / vdw / vbh）
local SYMBOL_CATEGORIES = {
  bd = { "，", "。", "、", "；", "：", "？", "！", "“", "”", "‘", "’", "（", "）", "【", "】", "《", "》", "—", "…", "·", "～", "￥", "「", "」", "『", "』" },
  sx = { "＋", "－", "×", "÷", "＝", "≠", "≈", "≤", "≥", "±", "∞", "√", "∑", "∏", "∫", "∂", "∈", "∉", "⊂", "∪", "∩", "⊥", "∥", "∠", "°", "‰", "∵", "∴" },
  xl = { "α", "β", "γ", "δ", "ε", "ζ", "η", "θ", "ι", "κ", "λ", "μ", "ν", "ξ", "ο", "π", "ρ", "σ", "τ", "υ", "φ", "χ", "ψ", "ω", "Α", "Β", "Γ", "Δ", "Θ", "Λ", "Π", "Σ", "Φ", "Ψ", "Ω" },
  jt = { "→", "←", "↑", "↓", "↔", "↕", "↗", "↘", "↙", "↖", "⇒", "⇐", "⇔", "➜", "➔" },
  sz = { "①", "②", "③", "④", "⑤", "⑥", "⑦", "⑧", "⑨", "⑩", "Ⅰ", "Ⅱ", "Ⅲ", "Ⅳ", "Ⅴ", "Ⅵ", "Ⅶ", "Ⅷ", "Ⅸ", "Ⅹ", "⑴", "⑵", "⑶", "⑷", "⑸" },
  dw = { "℃", "℉", "㎡", "㎥", "㎞", "㎝", "㎜", "㎏", "㎎", "㎖", "％", "‰", "°", "′", "″", "￥", "$", "€", "£", "¥" },
  bh = { "一", "丨", "丿", "丶", "乙", "㇐", "㇑", "㇒", "㇏", "㇖" },
}

local function yield_item(text, comment, start_pos, end_pos)
  local cand = Candidate("v_mode", start_pos, end_pos, text, comment or "")
  cand.quality = 100
  yield(cand)
end

-- 供单元测试导出内部函数
M._internal = {
  codepoint_to_utf8 = codepoint_to_utf8,
  int_str_to_zh = int_str_to_zh,
  number_to_zh = number_to_zh,
  number_to_rmb = number_to_rmb,
  format_date_candidates = format_date_candidates,
  format_time_candidates = format_time_candidates,
  eval_arithmetic = eval_arithmetic,
  format_calc_number = format_calc_number,
}

function M.func(input, seg, env)
  local full_input = env.engine.context.input or ""
  if full_input:sub(1, 1) ~= "v" then
    return
  end
  if full_input ~= "v" and not seg:has_tag("v_mode") then
    return
  end

  local body = full_input:sub(2)
  local s_pos, e_pos = seg.start, seg._end

  -- 1. 仅输入 v：给出快捷日期时间与用法提示
  if body == "" then
    local t = os.date("*t")
    local y_o = digits_verbatim(string.format("%04d", t.year), DIGITS_ZERO_O)
    local m_zh = int_str_to_zh(tostring(t.month), false)
    local d_zh = int_str_to_zh(tostring(t.day), false)
    yield_item(string.format("%d年%d月%d日", t.year, t.month, t.day), "当前日期", s_pos, e_pos)
    yield_item(string.format("%02d:%02d", t.hour, t.min), "当前时间", s_pos, e_pos)
    yield_item(WEEKDAYS_ZH[t.wday], "星期", s_pos, e_pos)
    yield_item(string.format("%s年%s月%s日", y_o, m_zh, d_zh), "中文日期", s_pos, e_pos)
    yield_item(string.format("%04d-%02d-%02d", t.year, t.month, t.day), "输入数字/日期/算式/vu码位", s_pos, e_pos)
    return
  end

  -- 2. Unicode 编码输入：vu4e2d / vU1f600
  local hex = body:match("^[uU]([0-9a-fA-F]+)$")
  if hex then
    local cp = tonumber(hex, 16)
    local ch = codepoint_to_utf8(cp)
    if ch then
      yield_item(ch, string.format("Unicode U+%X", cp), s_pos, e_pos)
    end
    return
  end

  -- 3. 快捷关键字（vrq / vsj / vxq / 分类符号）
  local lower_body = body:lower()
  if lower_body == "rq" or lower_body == "riqi" then
    local t = os.date("*t")
    for _, item in ipairs(format_date_candidates(tostring(t.year), tostring(t.month), tostring(t.day))) do
      yield_item(item[1], item[2], s_pos, e_pos)
    end
    return
  elseif lower_body == "sj" or lower_body == "shijian" then
    local t = os.date("*t")
    for _, item in ipairs(format_time_candidates(tostring(t.hour), tostring(t.min), tostring(t.sec))) do
      yield_item(item[1], item[2], s_pos, e_pos)
    end
    return
  elseif lower_body == "xq" or lower_body == "xingqi" then
    local t = os.date("*t")
    yield_item(WEEKDAYS_ZH[t.wday], "星期", s_pos, e_pos)
    yield_item(WEEKDAYS_SHORT[t.wday], "星期", s_pos, e_pos)
    return
  elseif SYMBOL_CATEGORIES[lower_body] then
    for _, sym in ipairs(SYMBOL_CATEGORIES[lower_body]) do
      yield_item(sym, "", s_pos, e_pos)
    end
    return
  end

  -- 4. 日期模式：v2026n12y29r / v2026.12.29 / v2026-12-29 / v2026/12/29 / v12y29r / v2026n12y
  local y_s, m_s, d_s = body:match("^(%d%d%d%d)[nN](%d%d?)[yY](%d%d?)[rR]?$")
  if not y_s then
    y_s, m_s, d_s = body:match("^(%d%d%d%d)%.(%d%d?)%.(%d%d?)$")
  end
  if not y_s then
    y_s, m_s, d_s = body:match("^(%d%d%d%d)%-(%d%d?)%-(%d%d?)$")
  end
  if not y_s then
    y_s, m_s, d_s = body:match("^(%d%d%d%d)/(%d%d?)/(%d%d?)$")
  end
  if y_s then
    local items = format_date_candidates(y_s, m_s, d_s)
    if #items > 0 then
      for _, item in ipairs(items) do
        yield_item(item[1], item[2], s_pos, e_pos)
      end
      return
    end
  end

  local ym_y, ym_m = body:match("^(%d%d%d%d)[nN](%d%d?)[yY]?$")
  if ym_y then
    local items = format_date_candidates(ym_y, ym_m, nil)
    if #items > 0 then
      for _, item in ipairs(items) do
        yield_item(item[1], item[2], s_pos, e_pos)
      end
      return
    end
  end

  local md_m, md_d = body:match("^(%d%d?)[yY](%d%d?)[rR]?$")
  if md_m then
    local items = format_date_candidates(nil, md_m, md_d)
    if #items > 0 then
      for _, item in ipairs(items) do
        yield_item(item[1], item[2], s_pos, e_pos)
      end
      return
    end
  end

  -- 5. 时间模式：v14s30f25m / v14s30f / v14:30:25 / v14:30
  local th, tm, ts = body:match("^(%d%d?)[sS](%d%d?)[fF](%d%d?)[mM]?$")
  if not th then
    th, tm, ts = body:match("^(%d%d?):(%d%d?):(%d%d?)$")
  end
  if not th then
    th, tm = body:match("^(%d%d?)[sS](%d%d?)[fF]?$")
  end
  if not th then
    th, tm = body:match("^(%d%d?):(%d%d?)$")
  end
  if th then
    local items = format_time_candidates(th, tm, ts)
    if #items > 0 then
      for _, item in ipairs(items) do
        yield_item(item[1], item[2], s_pos, e_pos)
      end
      return
    end
  end

  -- 6. 纯数字与小数：v1234 / v123.45（中文数字 + 大写数字 + 人民币大写 + 逐位读法）
  local int_part, dot_part = body:match("^(%d+)(%.?%d*)$")
  if int_part then
    local frac_part = dot_part:gsub("^%.", "")
    local zh_lower = number_to_zh(int_part, frac_part, false)
    local zh_upper = number_to_zh(int_part, frac_part, true)
    local rmb = number_to_rmb(int_part, frac_part)
    local verb_lower = digits_verbatim(body, DIGITS_LOWER)
    local verb_upper = digits_verbatim(body, DIGITS_UPPER)

    if zh_lower then yield_item(zh_lower, "中文数字", s_pos, e_pos) end
    if zh_upper then yield_item(zh_upper, "中文大写", s_pos, e_pos) end
    if rmb then yield_item(rmb, "人民币大写", s_pos, e_pos) end
    if verb_lower and verb_lower ~= zh_lower then
      yield_item(verb_lower, "逐位小写", s_pos, e_pos)
    end
    if verb_upper and verb_upper ~= zh_upper then
      yield_item(verb_upper, "逐位大写", s_pos, e_pos)
    end
    return
  end

  -- 7. 数学算式计算器：v1+2 / v(12+34)*5 / v2^10
  if body:match("^[0-9(]") and body:match("[%+%-%*%/%^%%%(%)]") then
    local val = eval_arithmetic(body)
    if val ~= nil then
      local num_str = format_calc_number(val)
      yield_item(num_str, "计算结果", s_pos, e_pos)
      yield_item(body .. "=" .. num_str, "算式", s_pos, e_pos)
      local sign_prefix = ""
      local abs_str = num_str
      if abs_str:sub(1, 1) == "-" then
        sign_prefix = "负"
        abs_str = abs_str:sub(2)
      end
      local ci, cf = abs_str:match("^(%d+)%.?(%d*)$")
      if ci then
        local zh_l = number_to_zh(ci, cf, false)
        local zh_u = number_to_zh(ci, cf, true)
        if zh_l then yield_item(sign_prefix .. zh_l, "中文结果", s_pos, e_pos) end
        if zh_u then yield_item(sign_prefix .. zh_u, "大写结果", s_pos, e_pos) end
      end
    end
  end
end

return M
