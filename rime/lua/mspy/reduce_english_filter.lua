-- lua/mspy/reduce_english_filter.lua
-- 降低容易与全拼/简拼冲突的短英文单词排序，避免英文词抢占中文首选
-- 与 Windows 微软拼音的排序习惯保持一致（中文优先，按 Enter 直接上屏英文）

local M = {}

local DEFAULT_WORDS = {
  "aid", "aim", "air", "all", "and", "ann", "ant", "any", "are", "bad", "bag", "bail", "bait",
  "bam", "ban", "band", "bang", "bank", "bans", "bar", "bat", "bay", "bend", "bent", "benz",
  "bib", "bid", "big", "bin", "bit", "biz", "bob", "bog", "bop", "bot", "bow", "box", "boy",
  "bud", "bug", "bus", "but", "buy", "cab", "cad", "cam", "can", "cap", "car", "cat", "cent",
  "chad", "chan", "chap", "char", "chat", "chef", "chen", "chew", "chic", "chin", "chip",
  "coup", "cup", "cur", "cut", "dab", "dad", "dam", "day", "def", "del", "den", "dent", "deny",
  "dew", "dial", "did", "die", "diet", "dig", "dim", "din", "dip", "dir", "dis", "diy", "don",
  "dub", "dug", "dun", "end", "err", "fab", "fan", "fans", "faq", "far", "fat", "fax", "fend",
  "fog", "for", "foul", "four", "fox", "fun", "fur", "gag", "gain", "gal", "gam", "gan", "gang",
  "gap", "gas", "gay", "gel", "gem", "gen", "get", "gum", "gun", "gut", "guy", "had", "hail",
  "hair", "ham", "han", "hand", "hang", "has", "hat", "hay", "heir", "hem", "hen", "her", "hex",
  "hey", "him", "his", "hour", "how", "hub", "hug", "huh", "hum", "hung", "hunt", "hut", "its",
  "jim", "jug", "junk", "key", "lab", "lad", "lag", "laid", "lam", "lan", "land", "lang", "lap",
  "lat", "law", "lax", "lay", "led", "leg", "len", "let", "liar", "lib", "lid", "lie", "lies",
  "ling", "link", "lip", "lit", "lob", "log", "lol", "lot", "loud", "low", "lug", "lung", "lux",
  "mac", "mad", "mag", "maid", "mail", "main", "man", "many", "map", "mar", "mat", "max", "may",
  "med", "men", "mend", "met", "mic", "mid", "min", "mind", "ming", "mint", "mit", "mix", "mob",
  "mod", "mom", "mop", "mud", "mug", "mum", "nail", "nan", "nap", "nas", "nat", "nay", "net",
  "new", "nib", "nil", "nip", "not", "noun", "now", "nun", "nut", "old", "one", "our", "out",
  "pac", "pad", "paid", "pail", "pain", "pair", "pal", "pam", "pan", "pant", "pap", "par", "pat",
  "paw", "pay", "pen", "pic", "pier", "pig", "pin", "ping", "pink", "pint", "pit", "pix", "pod",
  "pop", "pos", "pot", "pour", "pow", "pub", "put", "rand", "rang", "rank", "rant", "red", "rent",
  "rep", "res", "ret", "rex", "rib", "rid", "rig", "rim", "rip", "rub", "rug", "ruin", "rum",
  "run", "sad", "said", "sail", "sal", "sam", "san", "sand", "sang", "sap", "sat", "saw", "say",
  "sec", "see", "send", "sent", "set", "sew", "sex", "sham", "she", "shed", "shin", "ship",
  "shut", "sig", "sim", "sin", "sip", "sir", "sis", "sit", "six", "soul", "soup", "sour", "sub",
  "suit", "sum", "sun", "sung", "sup", "sur", "tab", "tad", "tag", "tail", "tan", "tang", "tank",
  "tap", "tar", "tax", "tea", "ted", "tel", "ten", "the", "tic", "tie", "tier", "tim", "tin",
  "tip", "tit", "too", "tour", "tout", "two", "use", "wag", "wait", "wail", "wan", "wand",
  "want", "war", "was", "wax", "way", "went", "who", "win", "won", "wow", "yan", "yang", "yen",
  "yep", "yes", "yet", "yin", "you", "your", "yum", "zen", "zip",
  "bach", "bash", "bench", "bush", "cash", "couch", "dash", "dish", "hash", "hush", "lash",
  "lunch", "lush", "mesh", "much", "pinch", "pouch", "push", "ranch", "rich", "rush", "such",
  "tech", "touch", "wash",
  "eg", "my", "mt", "dj", "as", "js", "cs", "ak", "ps", "cd", "cn", "hk", "bt", "pk", "ml",
}

function M.init(env)
  local config = env.engine.schema.config
  local ns = "reduce_english_filter"

  env.idx = config:get_int(ns .. "/idx") or 2
  if env.idx < 2 then
    env.idx = 2
  end

  local mode = config:get_string(ns .. "/mode") or "all"
  env.map = {}

  if mode ~= "custom" and mode ~= "none" then
    for _, w in ipairs(DEFAULT_WORDS) do
      env.map[w] = true
    end
  end

  if mode ~= "none" then
    local list = config:get_list(ns .. "/words")
    if list then
      for i = 0, list.size - 1 do
        local v = list:get_value_at(i)
        if v and v.value then
          env.map[v.value:lower()] = true
        end
      end
    end
  end
end

function M.func(input, env)
  local code = (env.engine.context.input or ""):lower()
  if not env.map or not env.map[code] then
    for cand in input:iter() do
      yield(cand)
    end
    return
  end

  local pending = {}
  local emitted = 0
  for cand in input:iter() do
    -- 仅降低纯 ASCII 英文词条（且不是用户词库自定义短语）
    if cand.text:match("^[A-Za-z0-9%-%.' ]+$") and cand.type ~= "user_table" and emitted < (env.idx - 1) then
      table.insert(pending, cand)
    else
      yield(cand)
      emitted = emitted + 1
      if emitted >= (env.idx - 1) and #pending > 0 then
        for _, p in ipairs(pending) do
          yield(p)
        end
        pending = {}
      end
    end
  end

  for _, p in ipairs(pending) do
    yield(p)
  end
end

return M
