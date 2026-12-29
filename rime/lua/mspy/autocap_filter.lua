-- lua/mspy/autocap_filter.lua
-- 英文首字母大写 / 全大写自动匹配滤镜
-- 输入 Hello → 候选保持 Hello；输入 HELLO / HEllo → 候选转为全大写 HELLO

local M = {}

function M.func(input, env)
  local code = env.engine.context.input or ""
  local code_len = #code
  if code_len <= 1 or code:find("^[%l%p%d]") then
    for cand in input:iter() do
      yield(cand)
    end
    return
  end

  local all_upper = code:find("^%u%u+") ~= nil
  local first_upper = (not all_upper) and (code:find("^%u") ~= nil)
  if not all_upper and not first_upper then
    for cand in input:iter() do
      yield(cand)
    end
    return
  end

  local pure_code = code:gsub("[%s%p]", ""):lower()
  for cand in input:iter() do
    local text = cand.text
    local pure_text = text:gsub("[%s%p]", "")
    if text:find("[^%w%p%s]")
       or text:find("%s")
       or pure_text:find("^" .. code, 1, true)
       or (cand.type ~= "completion" and pure_code ~= pure_text:lower())
    then
      yield(cand)
    elseif all_upper then
      yield(Candidate(cand.type, cand.start, cand._end, text:upper(), cand.comment))
    elseif first_upper then
      local capped = text:gsub("^%a", string.upper)
      yield(Candidate(cand.type, cand.start, cand._end, capped, cand.comment))
    else
      yield(cand)
    end
  end
end

return M
