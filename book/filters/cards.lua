-- cards.lua: the lookup card of each chapter (book/docs/PLAN-interior-design.md, section 10).
-- Runs after design.lua, before boxes.lua.
--
-- After the "Why it matters" box of each chapter of the book (#chNN, #chfN) the card says when
-- to open the chapter at work, lists the chapter's numbered sections, linked, and names the
-- chapters to read with it. The words come from book/chapter-cards.json; the sections from the
-- chapter's own level-2 headings. In LaTeX it is \dcards (templates/book-header.tex), a framed
-- card under "Why it matters". In the EPUB it is a
-- <div class="box-cards"> styled by templates/epub.css. The solutions manual has no cards.

local latex = FORMAT:match("latex") ~= nil
local here = PANDOC_SCRIPT_FILE:match("^(.*)/filters/[^/]*$") or "."

local function read_file(path)
  local f = io.open(path, "r")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end

local cards = pandoc.json.decode(read_file(here .. "/chapter-cards.json") or "{}", false)

-- Every chapter's title, by its identifier, from the book's sources (book.txt), so a card can
-- name a chapter of the other paperback volume.
local titles = {}
for line in (read_file(here .. "/book.txt") or ""):gmatch("[^\n]+") do
  if not line:match("^#") then
    local src = read_file(here .. "/" .. line) or ""
    local title, id = ("\n" .. src):match("\n# ([^\n{]-)%s*{#(ch[f%d]%d*)[%s}]")
    if title and id then titles[id] = title end
  end
end

local latex_map = {
  ["\\"] = "\\textbackslash{}", ["#"] = "\\#", ["$"] = "\\$", ["%"] = "\\%", ["&"] = "\\&",
  ["_"] = "\\_", ["{"] = "\\{", ["}"] = "\\}", ["~"] = "\\textasciitilde{}", ["^"] = "\\textasciicircum{}",
}
local function esc(s) return (s:gsub("[\\#$%%&_{}~^]", latex_map)) end

-- "ch02" -> "2", "chf3" -> "F3".
local function number_of(id)
  local f = id:match("^chf(%d)$")
  if f then return "F" .. f end
  local n = id:match("^ch(%d+)$")
  return n and tostring(tonumber(n)) or id
end

local function chapter_name(id)
  local t = titles[id] or ""
  return "Chapter " .. number_of(id) .. (t ~= "" and (", " .. t) or "")
end

-- The section's title without its number span (design.lua numbers Part 0 outside LaTeX).
local function section_title(h)
  local inl = pandoc.List()
  for _, x in ipairs(h.content) do
    if not (x.t == "Span" and x.classes:includes("header-section-number")) then inl:insert(x) end
  end
  return pandoc.utils.stringify(inl):gsub("^%s+", "")
end

-- The LaTeX label pandoc writes for an identifier (Text.Pandoc.Writers.LaTeX.Util.toLabel): a
-- character outside ASCII letters, digits and "_-+=:;." becomes "ux" and its hex code point, so
-- a section such as "The sign of τ" is \label{the-sign-of-ux3c4}.
local function latex_label(id)
  local out = {}
  for _, c in utf8.codes(id) do
    local ch = utf8.char(c)
    if c < 128 and ch:match("[%w_%-+=:;.]") then
      out[#out + 1] = ch
    else
      out[#out + 1] = string.format("ux%x", c)
    end
  end
  return table.concat(out)
end

local function card_block(id, sections, present)
  local c = cards[id]
  local when = c.when
  local with = c.with or {}
  if latex then
    local secs = {}
    for _, h in ipairs(sections) do
      secs[#secs + 1] = string.format("\\dcsec{%s}{%s}", latex_label(h.identifier), esc(section_title(h)))
    end
    local ws = {}
    for _, w in ipairs(with) do
      local name = esc(chapter_name(w))
      ws[#ws + 1] = present[w] and string.format("\\hyperref[%s]{%s}", w, name) or name
    end
    return pandoc.RawBlock("latex", string.format("\\dcards{%s}{%s}{%s}", esc(when),
      table.concat(secs), table.concat(ws, "; ")))
  end
  local blocks = pandoc.List()
  blocks:insert(pandoc.Para({ pandoc.Strong("Use this when"), pandoc.Space(), pandoc.Str(when) }))
  blocks:insert(pandoc.Para({ pandoc.Strong("In this chapter") }))
  local items = pandoc.List()
  for _, h in ipairs(sections) do
    local num = h.attributes["number"]
    local label = (num and (num .. " ") or "") .. section_title(h)
    items:insert({ pandoc.Plain({ pandoc.Link(label, "#" .. h.identifier) }) })
  end
  blocks:insert(pandoc.BulletList(items))
  local wi = pandoc.List({ pandoc.Strong("Read with"), pandoc.Space() })
  for i, w in ipairs(with) do
    if i > 1 then wi:extend({ pandoc.Str(";"), pandoc.Space() }) end
    if present[w] then
      wi:insert(pandoc.Link(chapter_name(w), "#" .. w))
    else
      wi:insert(pandoc.Str(chapter_name(w)))
    end
  end
  blocks:insert(pandoc.Para(wi))
  return pandoc.Div(blocks, pandoc.Attr("", { "box-cards" }))
end

function Pandoc(doc)
  local present = {}
  for _, b in ipairs(doc.blocks) do
    if b.t == "Header" and b.level == 1 and b.identifier ~= "" then present[b.identifier] = true end
  end
  -- For each chapter with a card: its numbered level-2 sections, and where its box-why ends.
  local out = pandoc.List()
  local i, n = 1, #doc.blocks
  while i <= n do
    local b = doc.blocks[i]
    out:insert(b)
    if b.t == "Header" and b.level == 1 and cards[b.identifier] then
      local id = b.identifier
      local sections, j = {}, i + 1
      while j <= n do
        local x = doc.blocks[j]
        if x.t == "Header" and x.level == 1 then break end
        if x.t == "Header" and x.level == 2 and
            (not x.classes:includes("unnumbered") or x.attributes["number"]) then
          sections[#sections + 1] = x
        end
        j = j + 1
      end
      -- Copy blocks up to and including the first box-why, then the card.
      local k = i + 1
      local placed = false
      while k < j do
        local x = doc.blocks[k]
        out:insert(x)
        if not placed and x.t == "Div" and x.classes:includes("box-why") then
          out:insert(card_block(id, sections, present))
          placed = true
        end
        k = k + 1
      end
      if not placed then io.stderr:write("cards.lua: no Why it matters box in " .. id .. "\n") end
      i = j
    else
      i = i + 1
    end
  end
  doc.blocks = out
  return doc
end
