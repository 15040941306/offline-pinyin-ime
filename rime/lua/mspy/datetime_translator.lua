-- lua/mspy/datetime_translator.lua
-- 还原 Windows 微软拼音的动态日期/时间/星期候选：
--   输入 rq / riqi   → 保留「日期」首选，同时在后续候选给出当前日期（2026年12月29日、2026-12-29 等）
--   输入 sj / shijian → 保留「时间」首选，同时给出当前时间（18:30、18时30分 等）
--   输入 xq / xingqi  → 保留「星期」首选，同时给出当前星期（星期二、周二）

local M = {}

local DIGITS_ZERO_O = { [0] = "〇", "一", "二", "三", "四", "五", "六", "七", "八", "九" }
local WEEKDAYS_ZH = { "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六" }
local WEEKDAYS_SHORT = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" }

local function small_num_zh(n)
  local map = { [0] = "零", "一", "二", "三", "四", "五", "六", "七", "八", "九" }
  if n < 10 then
    return map[n]
  elseif n < 20 then
    return "十" .. (n % 10 == 0 and "" or map[n % 10])
  else
    local t = math.floor(n / 10)
    local u = n % 10
    return map[t] .. "十" .. (u == 0 and "" or map[u])
  end
end

local function year_to_zh(y)
  local s = string.format("%04d", y)
  local out = {}
  for i = 1, #s do
    local d = tonumber(s:sub(i, i))
    table.insert(out, DIGITS_ZERO_O[d])
  end
  return table.concat(out)
end

local function yield_dt(text, seg, quality)
  local cand = Candidate("mspy_datetime", seg.start, seg._end, text, "")
  cand.quality = quality or 0.5
  yield(cand)
end

function M.func(input, seg, env)
  if not seg:has_tag("abc") then
    return
  end
  if input == "rq" or input == "riqi" then
    local t = os.date("*t")
    yield_dt(string.format("%d年%d月%d日", t.year, t.month, t.day), seg, 0.5)
    yield_dt(string.format("%04d-%02d-%02d", t.year, t.month, t.day), seg, 0.49)
    yield_dt(string.format("%04d/%02d/%02d", t.year, t.month, t.day), seg, 0.48)
    yield_dt(string.format("%s年%s月%s日", year_to_zh(t.year), small_num_zh(t.month), small_num_zh(t.day)), seg, 0.47)
  elseif input == "sj" or input == "shijian" then
    local t = os.date("*t")
    yield_dt(string.format("%02d:%02d", t.hour, t.min), seg, 0.5)
    yield_dt(string.format("%d时%d分", t.hour, t.min), seg, 0.49)
    yield_dt(string.format("%02d:%02d:%02d", t.hour, t.min, t.sec), seg, 0.48)
  elseif input == "xq" or input == "xingqi" then
    local t = os.date("*t")
    yield_dt(WEEKDAYS_ZH[t.wday], seg, 0.5)
    yield_dt(WEEKDAYS_SHORT[t.wday], seg, 0.49)
  end
end

return M
