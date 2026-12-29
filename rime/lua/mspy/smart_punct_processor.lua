-- lua/mspy/smart_punct_processor.lua
-- 微软拼音数字后智能标点处理器（兼容所有 librime 版本，包括 < 1.13）
-- 行为与 Windows 10/11 微软拼音保持一致：
--   在中文模式 + 中文标点 + 半角 + 非组词状态下，
--   紧跟阿拉伯数字 (0-9) 之后输入 `.` 或 `:` 时，自动保持半角小数点/冒号（如 3.14、12:30），
--   随后自动复位，避免影响正常中文句号与冒号输入。

local M = {}

local kRejected = 0
local kAccepted = 1
local kNoop = 2

local MODIFIER_KEYS = {
  [0xffe1] = true, -- Shift_L
  [0xffe2] = true, -- Shift_R
  [0xffe3] = true, -- Control_L
  [0xffe4] = true, -- Control_R
  [0xffe5] = true, -- Caps_Lock
  [0xffe6] = true, -- Shift_Lock
  [0xffe7] = true, -- Meta_L
  [0xffe8] = true, -- Meta_R
  [0xffe9] = true, -- Alt_L
  [0xffea] = true, -- Alt_R
  [0xffeb] = true, -- Super_L
  [0xffec] = true, -- Super_R
  [0xffed] = true, -- Hyper_L
  [0xffee] = true, -- Hyper_R
  [0xff7f] = true, -- Num_Lock
}

local function is_digit_keycode(kc)
  return (kc >= 0x30 and kc <= 0x39) or (kc >= 0xffb0 and kc <= 0xffb9)
end

function M.init(env)
  env.after_digit = false
  local context = env.engine.context
  env.commit_conn = context.commit_notifier:connect(function(ctx)
    local text = ctx:get_commit_text()
    if text and text:match("[0-9]$") then
      env.after_digit = true
    else
      env.after_digit = false
    end
  end)
end

function M.fini(env)
  if env.commit_conn then
    env.commit_conn:disconnect()
    env.commit_conn = nil
  end
end

function M.func(key, env)
  if key:release() then
    return kNoop
  end

  local context = env.engine.context
  local kc = key.keycode

  -- 英文模式下不干预，并清空状态
  if context:get_option("ascii_mode") then
    env.after_digit = false
    return kNoop
  end

  -- 仅按下修饰键（如按住 Shift 准备输入 :）时保留 after_digit 状态
  if MODIFIER_KEYS[kc] then
    return kNoop
  end

  -- 正在组词时不干预（交由后续处理器与 commit_notifier 处理）
  if context:is_composing() then
    return kNoop
  end

  -- 带 Ctrl/Alt/Super 组合键时重置状态
  if key:ctrl() or key:alt() or key:super() then
    env.after_digit = false
    return kNoop
  end

  -- 直接输入的阿拉伯数字（主键盘与小键盘）
  if is_digit_keycode(kc) then
    env.after_digit = true
    return kNoop
  end

  -- 紧跟数字后，且处于中文标点 + 半角模式：. 和 : 保持半角
  if env.after_digit
     and not context:get_option("ascii_punct")
     and not context:get_option("full_shape")
  then
    if kc == 0x2e or kc == 0xffae then -- '.' or KP_Decimal
      env.after_digit = false
      env.engine:commit_text(".")
      return kAccepted
    elseif kc == 0x3a then -- ':'
      env.after_digit = false
      env.engine:commit_text(":")
      return kAccepted
    end
  end

  -- 任何其他按键均清除数字后置状态
  env.after_digit = false
  return kNoop
end

return M
