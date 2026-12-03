-- index-terms.lua: the book's index from a list of terms (book/index-terms.txt).
--
-- For each chapter and the appendix (a level-1 heading), the first place in running text where a term of the
-- list appears gets \index{KEY} in front of it. Headings, code blocks, figures and captions are
-- left alone, so no \index lands in a moving argument. The filter works only when the metadata
-- field index-terms names the list (the book sets it; the solutions manual does not).
--
-- In LaTeX, makeindex prints the index (\printindex). In the EPUB, and so in the web edition
-- made from it, the same places get an anchor, and the filter appends an Index chapter whose
-- entries link to them by chapter, so that a reader on an e-reader or a phone can look a term
-- up and jump to it. The [text]{.idx} spans of boxes.lua become anchors there too.

local stringify = pandoc.utils.stringify

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end

-- Lowercased word without the punctuation around it.
local function norm(s)
  s = s:lower():gsub("\u{2019}", "'")
  s = s:gsub("^[%(%[\"'\u{201C}\u{2018}]+", ""):gsub("[%)%]%.,;:!?\"'\u{201D}\u{2019}]+$", "")
  return s
end

local function load_terms(path)
  local f = io.open(path, "r")
  if not f then error("index-terms.lua: cannot read " .. path) end
  local terms = {}
  for line in f:lines() do
    local s = trim(line)
    if s ~= "" and s:sub(1, 1) ~= "#" then
      local phrase, key = s:match("^(.-)%s*|%s*(.-)$")
      if not phrase then phrase, key = s, s end
      if key == "" then key = phrase end
      local t = { key = key }
      if phrase:sub(1, 1) == "`" then
        t.code = phrase:gsub("^`", ""):gsub("`$", "")
      else
        t.words = {}
        for w in phrase:gmatch("%S+") do table.insert(t.words, norm(w)) end
      end
      table.insert(terms, t)
    end
  end
  f:close()
  return terms
end

local terms, by_first, by_code = nil, {}, {}
local seen = {}
local active = false
-- EPUB mode: the label of the chapter being walked ("12", "F3", "App. A"), the anchors made so
-- far, and for each key the chapters where it has one: entries[key] = { {label, id}, ... }.
local epub = false
local label = nil
local appendices = 0
local count = 0
local entries = {}

local function anchor(key)
  count = count + 1
  local id = "idx-" .. count
  entries[key] = entries[key] or {}
  local list = entries[key]
  local last = list[#list]
  if not (last and last.label == label) then table.insert(list, { label = label, id = id }) end
  return pandoc.Span({}, pandoc.Attr(id))
end

-- makeindex: a key may hold ! (levels) and @ (sort key) on purpose; quote the other specials
-- and escape LaTeX outside an explicit @ form.
local latex_map = {
  ["#"] = "\\#", ["$"] = "\\$", ["%"] = "\\%", ["&"] = "\\&", ["~"] = "\\textasciitilde{}",
  ["^"] = "\\textasciicircum{}",
}
local function index_key(key)
  local parts = {}
  for part in (key .. "!"):gmatch("(.-)!") do
    local sort, shown = part:match("^(.-)@(.*)$")
    if sort then
      table.insert(parts, sort .. "@" .. shown)
    else
      table.insert(parts, (part:gsub("[#$%%&~^]", latex_map):gsub("([^\\])_", "%1\\_")))
    end
  end
  return table.concat(parts, "!"):gsub("|", "\"|")
end

local function word_at(list, i)
  local el = list[i]
  if el and el.t == "Str" then return norm(el.text) end
  return nil
end

-- The next Str after position i, skipping spaces; returns its index.
local function next_word(list, i)
  local j = i + 1
  while list[j] and (list[j].t == "Space" or list[j].t == "SoftBreak") do j = j + 1 end
  if list[j] and list[j].t == "Str" then return j end
  return nil
end

local function matches(list, i, words)
  local j = i
  for n, w in ipairs(words) do
    local got = word_at(list, j)
    if not got then return false end
    if n == #words then
      if not (got == w or got == w .. "s" or got == w .. "es") then return false end
    elseif got ~= w then
      return false
    end
    if n < #words then
      j = next_word(list, j)
      if not j then return false end
    end
  end
  return true
end

local function mark(list)
  local out = pandoc.Inlines({})
  for i, el in ipairs(list) do
    local adds = {}
    if el.t == "Str" then
      local first = norm(el.text)
      for _, t in ipairs(by_first[first] or {}) do
        if not seen[t.key] and matches(list, i, t.words) then
          seen[t.key] = true
          table.insert(adds, t.key)
        end
      end
    elseif el.t == "Code" then
      for _, t in ipairs(by_code[el.text] or {}) do
        if not seen[t.key] then
          seen[t.key] = true
          table.insert(adds, t.key)
        end
      end
    end
    for _, k in ipairs(adds) do
      if epub then
        out:insert(anchor(k))
      else
        out:insert(pandoc.RawInline("latex", "\\index{" .. index_key(k) .. "}"))
      end
    end
    out:insert(el)
  end
  return out
end

local walker = {
  traverse = "topdown",
  Header = function(el)
    -- Only the chapters (#chNN) and the appendix (#app-...) are indexed, not the front matter
    -- or the Part openers.
    if el.level == 1 then
      seen = {}
      active = el.identifier:match("^ch%d") ~= nil or el.identifier:match("^app%-") ~= nil
      local n = el.identifier:match("^ch(%d+)$")
      local f = el.identifier:match("^chf(%d)$")
      if n then label = tostring(tonumber(n))
      elseif f then label = "F" .. f
      elseif el.identifier:match("^app%-") then
        appendices = appendices + 1
        label = "App. " .. string.char(64 + appendices)
      end
    end
    return el, false
  end,
  Span = function(el)
    if not (epub and el.classes:includes("idx")) then return nil end
    local key = el.attributes["key"] or stringify(el.content)
    local out = pandoc.Inlines({})
    if active then out:insert(anchor(key)) end
    out:extend(el.content)
    return out, false
  end,
  CodeBlock = function(el) return el, false end,
  RawBlock = function(el) return el, false end,
  Figure = function(el) return el, false end,
  Image = function(el) return el, false end,
  Link = function(el) return el, false end,
  Note = function(el) return el, false end,
  Inlines = function(list)
    if active then return mark(list) end
    return list
  end,
}

-- The EPUB's Index chapter ------------------------------------------------------------------

-- A makeindex level ("sort@shown" or "shown") as its sort key and its inlines: \texttt{x}
-- becomes code, \_ an underscore, \allowbreak nothing.
local function level_of(part)
  local sort, shown = part:match("^(.-)@(.*)$")
  if not sort then sort, shown = part, part end
  shown = shown:gsub("\\allowbreak%s*", ""):gsub("\\_", "_")
  local inl = pandoc.Inlines({})
  local pos = 1
  while true do
    local a, b, code = shown:find("\\texttt{(.-)}", pos)
    if not a then break end
    if a > pos then inl:extend(pandoc.Inlines(shown:sub(pos, a - 1))) end
    inl:insert(pandoc.Code(code))
    pos = b + 1
  end
  if pos <= #shown then inl:extend(pandoc.Inlines(shown:sub(pos))) end
  sort = sort:gsub("\\[%a]+", ""):gsub("[\\{}]", ""):lower()
  return sort, inl
end

local function links_of(list)
  local out = pandoc.Inlines({})
  for i, e in ipairs(list) do
    if i > 1 then out:insert(pandoc.Str(",")); out:insert(pandoc.Space()) end
    out:insert(pandoc.Link(e.label, "#" .. e.id))
  end
  return out
end

-- The Index chapter: a row of letters, then for each letter its entries, a subentry
-- ("main!sub") under its main entry.
local function index_blocks()
  local mains = {}
  for key, list in pairs(entries) do
    local main, sub = key:match("^(.-)!(.*)$")
    if not main then main = key end
    local m = mains[main]
    if not m then
      local sort, inl = level_of(main)
      m = { sort = sort, inl = inl, list = nil, subs = {} }
      mains[main] = m
    end
    if sub then
      local sort, inl = level_of(sub)
      table.insert(m.subs, { sort = sort, inl = inl, list = list })
    else
      m.list = list
    end
  end
  local sorted = {}
  for _, m in pairs(mains) do table.insert(sorted, m) end
  table.sort(sorted, function(a, b) return a.sort < b.sort end)
  local groups, order = {}, {}
  for _, m in ipairs(sorted) do
    local c = m.sort:sub(1, 1):upper()
    if not c:match("%a") then c = "#" end
    if not groups[c] then groups[c] = {}; table.insert(order, c) end
    table.insert(groups[c], m)
  end
  table.sort(order, function(a, b) return (a == "#" and " " or a) < (b == "#" and " " or b) end)
  local function letter_id(c) return c == "#" and "index-symbols" or "index-" .. c:lower() end
  local blocks = pandoc.Blocks({})
  blocks:insert(pandoc.Header(1, "Index", pandoc.Attr("book-index", { "unnumbered" })))
  blocks:insert(pandoc.Para(pandoc.Inlines(
    "Each entry links to the first place a chapter or an appendix uses the term: the label is "
    .. "the chapter's number, F1 to F7 for the foundation chapters, or the appendix.")))
  local bar = pandoc.Inlines({})
  for i, c in ipairs(order) do
    if i > 1 then bar:insert(pandoc.Space()) end
    bar:insert(pandoc.Link(c, "#" .. letter_id(c)))
  end
  blocks:insert(pandoc.Div({ pandoc.Para(bar) }, pandoc.Attr("", { "index-letters" })))
  for _, c in ipairs(order) do
    blocks:insert(pandoc.Div({ pandoc.Para({ pandoc.Strong(c == "#" and "Symbols" or c) }) },
      pandoc.Attr(letter_id(c), { "index-letter" })))
    for _, m in ipairs(groups[c]) do
      local line = pandoc.Inlines({})
      line:extend(m.inl)
      if m.list then
        line:insert(pandoc.Str(":")); line:insert(pandoc.Space()); line:extend(links_of(m.list))
      end
      blocks:insert(pandoc.Div({ pandoc.Plain(line) }, pandoc.Attr("", { "index-entry" })))
      table.sort(m.subs, function(a, b) return a.sort < b.sort end)
      for _, s in ipairs(m.subs) do
        local sl = pandoc.Inlines({})
        sl:extend(s.inl)
        sl:insert(pandoc.Str(":")); sl:insert(pandoc.Space()); sl:extend(links_of(s.list))
        blocks:insert(pandoc.Div({ pandoc.Plain(sl) }, pandoc.Attr("", { "index-entry", "index-sub" })))
      end
    end
  end
  return blocks
end

-- A document without an index (the solutions manual) keeps the text of [text]{.idx} spans.
local unwrap = {
  Span = function(el)
    if el.classes:includes("idx") then return el.content end
  end,
}

function Pandoc(doc)
  epub = FORMAT:match("epub") ~= nil or FORMAT:match("html") ~= nil
  if not FORMAT:match("latex") and not epub then return nil end
  local path = doc.meta["index-terms"]
  if not path then
    if epub then return doc:walk(unwrap) end
    return nil
  end
  path = stringify(path)
  if path:sub(1, 1) ~= "/" then
    path = (os.getenv("BOOK_REPO_ROOT") or ".") .. "/" .. path
  end
  terms = load_terms(path)
  for _, t in ipairs(terms) do
    if t.code then
      by_code[t.code] = by_code[t.code] or {}
      table.insert(by_code[t.code], t)
    else
      local w = t.words[1]
      by_first[w] = by_first[w] or {}
      table.insert(by_first[w], t)
    end
  end
  doc = doc:walk(walker)
  if epub then doc.blocks:extend(index_blocks()) end
  return doc
end
