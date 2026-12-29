-- lua/mspy/v_mode_filter.lua
-- 统一模式滤镜（V 模式 [a]~[e] 提示 + 裸 u 模式纯净过滤 + 动态日期/时间/星期置前）
--   1. 在 V 模式数值/日期/算式状态下，为每页 5 个候选项标注 [a]~[e] 选词提示
--   2. 在仅输入单个 "u" 时，过滤非 u_mode 候选（避免 cn_en 的 U盾/U盘 抢占 U 模式笔画引导）
--   3. 在输入 rq/riqi、sj/shijian、xq/xingqi 时，保留中文第 1 候选（日期/时间/星期），
--      并将动态日期/时间/星期候选紧随其后排在第 2~4 位（与 Windows 微软拼音一致）

local M = {}

local LABELS = { "a", "b", "c", "d", "e" }
local DATETIME_CODES = {
  rq = true, riqi = true,
  sj = true, shijian = true,
  xq = true, xingqi = true,
}

function M.func(input, env)
  local code = env.engine.context.input or ""

  -- 1. 裸 "u" / "v"：只展示对应模式引导候选
  if code == "u" then
    for cand in input:iter() do
      if cand.type == "u_mode" then
        yield(cand)
      end
    end
    return
  end
  if code == "v" then
    for cand in input:iter() do
      if cand.type == "v_mode" then
        yield(cand)
      end
    end
    return
  end

  -- 2. V 模式数值/日期/时间/算式：标注 [a]~[e]
  if code:match("^v[0-9(]") then
    local idx = 0
    for cand in input:iter() do
      idx = idx + 1
      local slot = ((idx - 1) % 5) + 1
      local tag = "[" .. LABELS[slot] .. "]"
      local comment = cand.comment or ""
      if comment ~= "" then
        cand.comment = tag .. " " .. comment
      else
        cand.comment = tag
      end
      yield(cand)
    end
    return
  end

  -- 3. 动态日期/时间/星期：#1 保留中文首选，#2 起插入动态日期/时间/星期
  if DATETIME_CODES[code] then
    local dt_cands = {}
    local normal_cands = {}
    local limit = 30
    local count = 0
    for cand in input:iter() do
      count = count + 1
      if cand.type == "mspy_datetime" then
        table.insert(dt_cands, cand)
      else
        table.insert(normal_cands, cand)
      end
      if count >= limit and #dt_cands > 0 then
        break
      end
    end

    if #normal_cands > 0 then
      yield(normal_cands[1])
    end
    for _, c in ipairs(dt_cands) do
      yield(c)
    end
    for i = 2, #normal_cands do
      yield(normal_cands[i])
    end
    for cand in input:iter() do
      if cand.type ~= "mspy_datetime" then
        yield(cand)
      end
    end
    return
  end

  -- 默认透传
  for cand in input:iter() do
    yield(cand)
  end
end

return M
