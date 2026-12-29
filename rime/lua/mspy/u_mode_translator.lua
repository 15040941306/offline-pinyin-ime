-- lua/mspy/u_mode_translator.lua
-- 微软拼音 U 模式辅助翻译器
-- 配合 u_stroke（笔画 h/s/p/n/d/z）与 u_radical（部件拆字）提供：
--   1. 单按 u 时的五种基本笔画与按键提示
--   2. Windows 微软拼音 U 模式分类符号（ubd/usx/uxl/ujt/usz/udw/upy/ubh）

local M = {}

local U_SYMBOLS = {
  bd = { "，", "。", "、", "；", "：", "？", "！", "“", "”", "‘", "’", "（", "）", "【", "】", "《", "》", "—", "…", "·", "～", "￥", "「", "」", "『", "』" },
  sx = { "＋", "－", "×", "÷", "＝", "≠", "≈", "≤", "≥", "±", "∞", "√", "∑", "∏", "∫", "∂", "∈", "∉", "⊂", "∪", "∩", "⊥", "∥", "∠", "°", "‰", "∵", "∴" },
  xl = { "α", "β", "γ", "δ", "ε", "ζ", "η", "θ", "ι", "κ", "λ", "μ", "ν", "ξ", "ο", "π", "ρ", "σ", "τ", "υ", "φ", "χ", "ψ", "ω", "Α", "Β", "Γ", "Δ", "Θ", "Λ", "Π", "Σ", "Φ", "Ψ", "Ω" },
  jt = { "→", "←", "↑", "↓", "↔", "↕", "↗", "↘", "↙", "↖", "⇒", "⇐", "⇔", "➜", "➔" },
  sz = { "①", "②", "③", "④", "⑤", "⑥", "⑦", "⑧", "⑨", "⑩", "Ⅰ", "Ⅱ", "Ⅲ", "Ⅳ", "Ⅴ", "Ⅵ", "Ⅶ", "Ⅷ", "Ⅸ", "Ⅹ", "⑴", "⑵", "⑶", "⑷", "⑸" },
  dw = { "℃", "℉", "㎡", "㎥", "㎞", "㎝", "㎜", "㎏", "㎎", "㎖", "％", "‰", "°", "′", "″", "￥", "$", "€", "£", "¥" },
  py = { "ā", "á", "ǎ", "à", "ō", "ó", "ǒ", "ò", "ē", "é", "ě", "è", "ī", "í", "ǐ", "ì", "ū", "ú", "ǔ", "ù", "ǖ", "ǘ", "ǚ", "ǜ", "ü" },
  bh = { "一", "丨", "丿", "丶", "乙", "㇐", "㇑", "㇒", "㇏", "㇖" },
}

function M.func(input, seg, env)
  local full_input = env.engine.context.input or ""
  if full_input:sub(1, 1) ~= "u" then
    return
  end
  if full_input ~= "u" and not seg:has_tag("u_mode") then
    return
  end

  local body = full_input:sub(2)
  local s_pos, e_pos = seg.start, seg._end

  -- 单按 u：显示五种基本笔画作为快速参考与候选
  if body == "" then
    local guide = {
      { "一", "h 横 (例: uhs→十)" },
      { "丨", "s 竖 (拆字例: uriyue→明)" },
      { "丿", "p 撇 (符号例: usx/uxl/ujt)" },
      { "丶", "d/n 点捺" },
      { "乙", "z 折" },
    }
    for _, item in ipairs(guide) do
      local cand = Candidate("u_mode", s_pos, e_pos, item[1], item[2])
      cand.quality = 50
      yield(cand)
    end
    return
  end

  local syms = U_SYMBOLS[body:lower()]
  if syms then
    for _, sym in ipairs(syms) do
      local cand = Candidate("u_mode", s_pos, e_pos, sym, "")
      cand.quality = 10
      yield(cand)
    end
  end
end

return M
