-- design.lua: the book's page design (book/docs/PLAN-interior-design.md, section 3). Runs before
-- boxes.lua and diagrams.lua.
--
-- * A Part header (# Part II: Title {.part}) becomes \dpart, the Part opener page with the
--   book's scan after that Part's number of coincidences; every block after it belongs to
--   that Part (its color). Outside LaTeX the header is followed by the same ring as a picture.
-- * A chapter header (# Title {#ch08}, {#sol-ch08}) sets the Part from the chapter number, so
--   the solutions manual uses the colors of the Part it answers. In the EPUB it also sets
--   data-kicker for the Atlas opener (Part / Chapter, in the Part color).
-- * In "Exercises", each **Exercise n.m ...** paragraph and what follows it up to the next one
--   becomes a box-exercise. "Check yourself" and "Summary" get their cards. "Learning
--   objectives" and "Prerequisites and estimated time" stay body text under an opener heading.
-- * Diagram and figure blocks learn their Part (attribute part) for their colors.

local latex = FORMAT:match("latex") ~= nil

local roman = { ["0"] = 0, I = 1, II = 2, III = 3, IV = 4, V = 5, VI = 6, VII = 7, VIII = 8, IX = 9, X = 10,
                XI = 11, XII = 12, XIII = 13 }
-- The stages each Part works on, named on its opener's "Works on" line (\dpart in book-header.tex).
local lit = {
  [0] = "cpp,ro,sort",
  [1] = "cpp,ro,sort", [2] = "det,ro,sort,lm,sino", [3] = "reg", [4] = "test",
  [5] = "hw,ro", [6] = "det,corr,recon,qc", [7] = "py,qc",
  [8] = "det,ro,sort,lm,sino,corr,recon,qc,dicom,cpp,reg,test,hw,py",
  [9] = "dicom,team",
  [10] = "det,ro,sort,hw,recon,reg",
  [11] = "ro,sort,lm,reg,test",
  [12] = "cpp,recon,py",
  [13] = "reg,team",
}

-- The coincidences of each Part opener's ring, Part 0 to Part XIII (PART_COUNTS in
-- book/tools/cover_art.py, \dpartcounts in templates/book-header.tex).
local part_counts = { [0] = "1", "4", "16", "64", "250", "1,000", "4,000", "16,000", "64,000", "250,000",
                      "1,000,000", "4,000,000", "16,000,000", "64,000,000" }

local function part_ring(part)
  local n = part_counts[part]
  if not n then return nil end
  local what = n == "1" and "one coincidence" or (n .. " coincidences")
  local alt = "A PET detector ring with the book's simulated scan after " .. what .. "."
  local img = pandoc.Image({ pandoc.Str(alt) }, string.format("assets/parts/part-%02d.jpg", part), "",
    pandoc.Attr("", { "part-ring" }))
  return pandoc.Div({ pandoc.Para({ img }),
    pandoc.Para({ pandoc.Str("The scan after " .. what) }) }, pandoc.Attr("", { "part-ring" }))
end

local function part_of_chapter(n)
  if n <= 7 then return 1 elseif n <= 12 then return 2 elseif n <= 17 then return 3
  elseif n <= 21 then return 4 elseif n <= 25 then return 5 elseif n <= 30 then return 6
  elseif n <= 32 then return 7 elseif n <= 34 then return 8 elseif n <= 37 then return 9
  elseif n <= 40 then return 10 elseif n <= 45 then return 11 elseif n <= 49 then return 12
  else return 13 end
end

local latex_map = {
  ["\\"] = "\\textbackslash{}", ["#"] = "\\#", ["$"] = "\\$", ["%"] = "\\%", ["&"] = "\\&",
  ["_"] = "\\_", ["{"] = "\\{", ["}"] = "\\}", ["~"] = "\\textasciitilde{}", ["^"] = "\\textasciicircum{}",
}
local function esc(s) return (s:gsub("[\\#$%%&_{}~^]", latex_map)) end

local function raw(s) return pandoc.RawBlock("latex", s) end

-- Sections whose content becomes a card, by their (unnumbered) title.
local cards = {
  ["Check yourself"] = "box-check",
  ["Summary"] = "box-summary",
}
local opener_heads = {
  ["Learning objectives"] = true,
  ["Prerequisites and estimated time"] = true,
}
-- The recurring sections every chapter has, left out of the PDF's contents: there they took
-- six lines a chapter and hid the chapter's own sections; the opener lists them anyway.
-- "Exercises" and each "MiniDAQ milestone" stay, they are what a reader looks up.
local unlisted_heads = {
  ["Learning objectives"] = true,
  ["Prerequisites and estimated time"] = true,
  ["Check yourself"] = true,
  ["Summary"] = true,
  ["Further reading"] = true,
  ["Reading MiniDAQ"] = true,
}
local part_roman = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X", "XI", "XII", "XIII" }

local function kicker_of(part, chapter_n)
  if part == "A" then return "Appendix" end
  if part == 0 and chapter_n and chapter_n:match("^F%d$") then
    return "Part 0 / Chapter " .. chapter_n
  end
  local roman_name = part_roman[part]
  local n = tonumber(chapter_n)
  if not roman_name or not n then return nil end
  return string.format("Part %s / Chapter %02d", roman_name, n)
end

local function is_exercise_para(b)
  if b.t ~= "Para" or #b.content == 0 or b.content[1].t ~= "Strong" then return false end
  return pandoc.utils.stringify(b.content[1]):match("^Exercise F?%d+%.%d+") ~= nil
end

-- Wraps the blocks of one level-2 section according to its title.
local function wrap_section(title, blocks, part)
  local card = cards[title]
  if card then
    if #blocks == 0 then return blocks end
    return { pandoc.Div(blocks, pandoc.Attr("", { card })) }
  end
  if title ~= "Exercises" then return blocks end
  local out, cur = {}, nil
  for _, b in ipairs(blocks) do
    if is_exercise_para(b) then
      if cur then out[#out + 1] = cur end
      local head = pandoc.utils.stringify(b.content[1]):gsub("%.$", "")
      local rest = {}
      for i = 2, #b.content do rest[#rest + 1] = b.content[i] end
      while #rest > 0 and (rest[1].t == "Space" or rest[1].t == "SoftBreak") do table.remove(rest, 1) end
      cur = pandoc.Div({ pandoc.Para(rest) }, pandoc.Attr("", { "box-exercise" }, { title = head }))
    elseif cur then
      cur.content:insert(b)
    else
      out[#out + 1] = b
    end
  end
  if cur then out[#out + 1] = cur end
  return out
end

local function tag_part(b, part)
  if b.t == "CodeBlock" and (b.classes:includes("dot") or b.classes:includes("figure")) then
    b.attributes["part"] = tostring(part)
  end
  return b
end

-- The chapters of each Part, for its opener: {part block index = "\\dpartch{..}{..}{..}..."}.
local function part_chapters(blocks)
  local lists, cur = {}, nil
  for i, b in ipairs(blocks) do
    if b.t == "Header" and b.level == 1 and b.classes:includes("part") then
      cur = i
      lists[cur] = {}
    elseif b.t == "RawBlock" and b.text:match("\\appendix") then
      cur = nil
    elseif cur and b.t == "Header" and b.level == 1 then
      local n = b.identifier:match("^ch(%d+)$")
      local f = b.identifier:match("^chf(%d)$")
      if f then
        table.insert(lists[cur], string.format("\\dpartch{F%s}{%s}{%s}", f,
          esc(pandoc.utils.stringify(b.content)), b.identifier))
      elseif n then
        table.insert(lists[cur], string.format("\\dpartch{%d}{%s}{%s}", tonumber(n),
          esc(pandoc.utils.stringify(b.content)), b.identifier))
      end
    end
  end
  local out = {}
  for k, v in pairs(lists) do out[k] = table.concat(v) end
  return out
end

-- Outside LaTeX, --number-sections would number the appendix after the last chapter (38, 38.1);
-- LaTeX's \appendix restarts at A. So each heading after the appendix marker is numbered here as
-- LaTeX numbers it (A, A.1, A.1.1) and marked unnumbered for the writer.
local function number_appendix(blocks)
  local counters, letter, seen = {}, 64, false
  for _, b in ipairs(blocks) do
    if b.t == "RawBlock" and b.text:match("\\appendix") then
      seen = true
    elseif seen and b.t == "Header" and not b.classes:includes("unnumbered") then
      if b.level == 1 then letter = letter + 1 end
      counters[b.level] = (counters[b.level] or 0) + 1
      for l = b.level + 1, 6 do counters[l] = 0 end
      local parts = { string.char(letter) }
      for l = 2, b.level do parts[#parts + 1] = tostring(counters[l] or 0) end
      local number = table.concat(parts, ".")
      b.classes:insert("unnumbered")
      b.attributes["number"] = number
      b.content = { pandoc.Span({ pandoc.Str(number) }, { class = "header-section-number" }), pandoc.Space(),
        table.unpack(b.content) }
    end
  end
end

-- Part 0's chapters are lettered (F1 to F7, roadmap 3.0.0 Theme F). LaTeX numbers them with
-- \thechapter set to F\arabic in book/src/part0/part0.md; outside LaTeX each heading of a
-- chapter #chfN or #sol-chfN is numbered here (F1, F1.1, F1.1.1) and marked unnumbered, so
-- --number-sections starts Chapter 1 at 1.
local function number_part0(blocks)
  local prefix, counters = nil, {}
  for _, b in ipairs(blocks) do
    if b.t == "Header" and b.level == 1 and not b.classes:includes("part") then
      local f = b.identifier:match("^chf(%d)$") or b.identifier:match("^sol%-chf(%d)$")
      prefix, counters = f and ("F" .. f) or nil, {}
      if prefix then
        b.classes:insert("unnumbered")
        b.attributes["number"] = prefix
        b.content = { pandoc.Span({ pandoc.Str(prefix) }, { class = "header-section-number" }), pandoc.Space(),
          table.unpack(b.content) }
      end
    elseif prefix and b.t == "Header" and b.level > 1 and not b.classes:includes("unnumbered") then
      counters[b.level] = (counters[b.level] or 0) + 1
      for l = b.level + 1, 6 do counters[l] = 0 end
      local parts = { prefix }
      for l = 2, b.level do parts[#parts + 1] = tostring(counters[l] or 0) end
      local number = table.concat(parts, ".")
      b.classes:insert("unnumbered")
      b.attributes["number"] = number
      b.content = { pandoc.Span({ pandoc.Str(number) }, { class = "header-section-number" }), pandoc.Space(),
        table.unpack(b.content) }
    end
  end
end

function Pandoc(doc)
  if not latex then number_appendix(doc.blocks) end
  if not latex then number_part0(doc.blocks) end
  local chapters = part_chapters(doc.blocks)
  local volume = doc.meta["d2d-volume"] and pandoc.utils.stringify(doc.meta["d2d-volume"]) or "book"
  local part = volume == "solutions" and "S" or 0
  local out = pandoc.List()
  if latex then out:insert(raw("\\dsetpart{" .. part .. "}")) end
  -- Level-2 section being collected: its title and blocks.
  local sec_title, sec_blocks = nil, nil
  local function flush()
    if sec_title then out:extend(wrap_section(sec_title, sec_blocks, part)) end
    sec_title, sec_blocks = nil, nil
  end
  for idx, b in ipairs(doc.blocks) do
    if b.t == "RawBlock" and b.format == "latex" and b.text:match("\\appendix") then
      flush()
      part = "A"
      out:insert(b)
      if latex then out:insert(raw("\\dsetpart{A}")) end
    elseif b.t == "Header" and b.level == 1 and b.classes:includes("part") then
      flush()
      local title = pandoc.utils.stringify(b.content)
      local r, rest = title:match("^Part ([IVX0]+):%s*(.*)$")
      part = roman[r] or part
      if latex then
        out:insert(raw(string.format("\\dpart{%s}{%s}{%s}{%s}{%s}", part, r, esc(rest), lit[part] or "",
          chapters[idx] or "")))
      else
        b.classes:insert("part-" .. tostring(part))
        out:insert(b)
        local ring = part_ring(part)
        if ring then out:insert(ring) end
      end
    elseif b.t == "Header" and b.level == 1 then
      flush()
      if latex and b.classes:includes("unnumbered") then
        -- \chapter* sets no running head: without this, the Afterword's pages named the last
        -- chapter (templates/book-header.tex, running heads).
        local t = esc(pandoc.utils.stringify(b.content))
        out:insert(b)
        out:insert(raw("\\markboth{\\dmarktitle{" .. t .. "}}{\\dmarktitle{" .. t .. "}}"))
        goto continue
      end
      local n = b.identifier:match("^ch(%d+)$") or b.identifier:match("^sol%-ch(%d+)$")
      local f = b.identifier:match("^chf(%d)$") or b.identifier:match("^sol%-chf(%d)$")
      if n then part = part_of_chapter(tonumber(n)) end
      if f then part, n = 0, "F" .. f end
      if latex then
        out:insert(raw("\\dsetpart{" .. part .. "}\\dsetemblem{" .. b.identifier .. "}"))
      else
        b.classes:insert("part-" .. tostring(part))
        local kick = kicker_of(part, n)
        if kick then b.attributes["data-kicker"] = kick end
      end
      out:insert(b)
    elseif b.t == "Header" and b.level == 2 then
      flush()
      local t = pandoc.utils.stringify(b.content)
      if opener_heads[t] then
        b.classes:insert("opener-head")
      end
      if latex and unlisted_heads[t] then b.classes:insert("unlisted") end
      out:insert(b)
      -- An unnumbered section (Exercises, Summary) names itself in the running head.
      if latex and b.classes:includes("unnumbered") and not opener_heads[t] then
        out:insert(raw("\\markright{" .. esc(t) .. "}"))
      end
      sec_title, sec_blocks = pandoc.utils.stringify(b.content), pandoc.List()
    elseif b.t == "Header" then
      flush()
      out:insert(b)
    else
      b = tag_part(b, part)
      if sec_title then sec_blocks:insert(b) else out:insert(b) end
    end
    ::continue::
  end
  flush()
  doc.blocks = out
  return doc
end
