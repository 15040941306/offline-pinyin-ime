-- lua/mspy/v_mode_processor.lua
-- 微软拼音 V 模式按键处理器
-- 完全还原 Windows 微软拼音 V 模式交互：
--   1. 输入 v 后接数字或 ( 进入数值/日期/时间/算式模式（如 v1234、v2026n12y29r、v14:30、v(12+34)*5）
--   2. 在数值/算式子模式下：
--      - 0-9、+ - * / ^ ( ) . : 及 n y r s f m 作为输入字符追加，不误触发选词或翻页
--      - a / b / c / d / e 选择当前页第 1~5 个候选并立即上屏（与微软拼音完全一致）
--      - Space 上屏当前高亮项，Enter 上屏原始编码，Page_Up/Page_Down/=/Up/Down 翻页与选词
--   3. 输入 vu / vU 后接十六进制码位（如 vu4e2d → 中）时，0-9 和 a-f 追加为十六进制输入

local M = {}

local kRejected = 0
local kAccepted = 1
local kNoop = 2

local KEYCODE_TO_CHAR = {
  [0x30] = "0", [0x31] = "1", [0x32] = "2", [0x33] = "3", [0x34] = "4",
  [0x35] = "5", [0x36] = "6", [0x37] = "7", [0x38] = "8", [0x39] = "9",
  [0xffb0] = "0", [0xffb1] = "1", [0xffb2] = "2", [0xffb3] = "3", [0xffb4] = "4",
  [0xffb5] = "5", [0xffb6] = "6", [0xffb7] = "7", [0xffb8] = "8", [0xffb9] = "9",
  [0x2b] = "+", [0xffab] = "+",
  [0x2d] = "-", [0xffad] = "-",
  [0x2a] = "*", [0xffaa] = "*",
  [0x2f] = "/", [0xffaf] = "/",
  [0x2e] = ".", [0xffae] = ".",
  [0x3a] = ":",
  [0x28] = "(",
  [0x29] = ")",
  [0x5e] = "^",
  [0x25] = "%",
  -- 日期时间后缀（年、月、日、时、分、秒）
  [0x6e] = "n", [0x79] = "y", [0x72] = "r",
  [0x73] = "s", [0x66] = "f", [0x6d] = "m",
}

local SELECT_KEY_OFFSET = {
  [0x61] = 0, -- a -> 第 1 项
  [0x62] = 1, -- b -> 第 2 项
  [0x63] = 2, -- c -> 第 3 项
  [0x64] = 3, -- d -> 第 4 项
  [0x65] = 4, -- e -> 第 5 项
}

local HEX_CHAR = {
  [0x30] = "0", [0x31] = "1", [0x32] = "2", [0x33] = "3", [0x34] = "4",
  [0x35] = "5", [0x36] = "6", [0x37] = "7", [0x38] = "8", [0x39] = "9",
  [0xffb0] = "0", [0xffb1] = "1", [0xffb2] = "2", [0xffb3] = "3", [0xffb4] = "4",
  [0xffb5] = "5", [0xffb6] = "6", [0xffb7] = "7", [0xffb8] = "8", [0xffb9] = "9",
  [0x61] = "a", [0x62] = "b", [0x63] = "c", [0x64] = "d", [0x65] = "e", [0x66] = "f",
  [0x41] = "A", [0x42] = "B", [0x43] = "C", [0x44] = "D", [0x45] = "E", [0x46] = "F",
}

local function select_page_candidate(env, offset)
  local context = env.engine.context
  local comp = context.composition
  if comp:empty() then
    return false
  end
  local seg = comp:back()
  if not seg or not seg.menu then
    return false
  end
  local page_size = env.engine.schema.page_size or 5
  local page_start = math.floor((seg.selected_index or 0) / page_size) * page_size
  local target = page_start + offset
  -- 触发按需加载直到 target 位置
  if seg.menu:prepare(target + 1) <= target then
    return false
  end
  if context:select(target) then
    if not context:has_menu() then
      context:commit()
    end
    return true
  end
  return false
end

function M.func(key, env)
  if key:release() then
    return kNoop
  end

  local context = env.engine.context
  if context:get_option("ascii_mode") then
    return kNoop
  end
  if key:ctrl() or key:alt() or key:super() then
    return kNoop
  end

  local input = context.input
  if not input or input:sub(1, 1) ~= "v" then
    return kNoop
  end

  local kc = key.keycode

  -- 情形 1：刚输入单个 "v"，按下数字或 "(" 进入 V 数值/日期/算式模式
  if input == "v" then
    local ch = KEYCODE_TO_CHAR[kc]
    if ch and (ch:match("^[0-9]$") or ch == "(") then
      context:push_input(ch)
      return kAccepted
    end
    return kNoop
  end

  -- 情形 2：Unicode 编码模式（vu / vU 后接 1~6 位十六进制数，如 vu4e2d）
  if input:match("^v[uU][0-9a-fA-F]*$") then
    local hex = HEX_CHAR[kc]
    if hex then
      if #input < 8 then
        context:push_input(hex)
      end
      return kAccepted
    end
    return kNoop
  end

  -- 情形 3：数值 / 日期 / 时间 / 算式模式（^v[0-9(]）
  if input:match("^v[0-9(]") then
    -- a~e 选词（微软拼音 V 模式核心特性）
    local offset = SELECT_KEY_OFFSET[kc]
    if offset ~= nil then
      if select_page_candidate(env, offset) then
        return kAccepted
      end
      return kAccepted
    end

    -- 数字、运算符与日期时间后缀字符直接追加到输入串
    local ch = KEYCODE_TO_CHAR[kc]
    if ch then
      context:push_input(ch)
      return kAccepted
    end
  end

  return kNoop
end

return M
