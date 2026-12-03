-- links.lua: makes the book's cross references clickable in the EPUB and the web edition.
--
-- The text names its targets in words: "Chapter 21", "Chapters 18, 19 and 21", "Chapter F3",
-- "Appendix B", "Part XI", "Exercise 18.5". The PDF reader has page numbers and
-- an index; a reader on an e-reader or a phone, looking something up on the job, has neither,
-- so in the EPUB each such number becomes a link to its target. Only a target that exists in
-- the document is linked: the solutions manual names the book's chapters, which are not in it.
--
-- Targets: a chapter's heading (#ch01 to #ch51, #chf1 to #chf7), an appendix's (#app-..., A, B,
-- C in order), a Part's opener, and an exercise ("**Exercise N.M (E): ...**",
-- which gets the anchor #ex-N-M; F chapters' exercises are "F3.2", #ex-f3-2). "Section N.M" is
-- not linked: the text also uses it for the sections of a checklist or a standard. Headings,
-- links, code and image descriptions are left alone.
--
-- In LaTeX only the Boox PDF (BOOK_PROFILE=boox) is changed: it is read on a 10.3 inch E Ink
-- tablet, where a tap on "Chapter 21" is the way to get there. Its Parts are not linked (the
-- Part opener is raw LaTeX, with no label). The 8.5 x 11 in screen PDF and the paperback keep
-- their references as text.

local stringify = pandoc.utils.stringify

local chapters, appendices, parts, exercises = {}, {}, {}, {}

local roman = { I = 1, II = 2, III = 3, IV = 4, V = 5, VI = 6, VII = 7, VIII = 8, IX = 9, X = 10,
  XI = 11, XII = 12, XIII = 13 }

-- The chapter key of a level-1 heading's identifier: "21", "F3", or nil.
local function chapter_key(id)
  local n = id:match("^ch(%d+)$")
  if n then return tostring(tonumber(n)) end
  local f = id:match("^chf(%d)$")
  if f then return "F" .. f end
  return nil
end

local function exercise_id(num)
  return "ex-" .. num:lower():gsub("%.", "-")
end

-- Pass 1: the targets, and an anchor in front of each exercise's definition.
local function collect(doc)
  local apps = 0
  for _, b in ipairs(doc.blocks) do
    if b.t == "Header" and b.level == 1 then
      local key = chapter_key(b.identifier)
      if key then
        chapters[key] = b.identifier
      elseif b.identifier:match("^app%-") then
        apps = apps + 1
        appendices[string.char(64 + apps)] = b.identifier
      elseif b.classes:includes("part") then
        local r = stringify(b.content):match("^Part ([IVX0]+):")
        if r then parts[r] = b.identifier end
      end
    end
  end
  doc = doc:walk({
    Para = function(p)
      local first = p.content[1]
      if not (first and first.t == "Strong") then return nil end
      local num = stringify(first):match("^Exercise (F?%d+%.%d+) %(")
      if not num or exercises[num] then return nil end
      local id = exercise_id(num)
      exercises[num] = id
      p.content:insert(1, pandoc.Span({}, pandoc.Attr(id)))
      return p
    end,
  })
  return doc
end

-- The words that name a kind of target, singular and plural, and the table of its targets.
local kinds = {
  Chapter = chapters, Chapters = chapters,
  Appendix = appendices, Appendices = appendices,
  Part = parts, Parts = parts,
  Exercise = exercises, Exercises = exercises,
}

-- The patterns of a target's number in a Str, with what may follow it (punctuation, "'s").
local number_pattern = {
  [chapters] = "^(F?%d+)(.*)$",
  [appendices] = "^([A-C])(.*)$",
  [parts] = "^([IVX0]+)(.*)$",
  [exercises] = "^(F?%d+%.%d+)(.*)$",
}

-- Splits a Str into the number and the rest, if it is one of the kind's targets.
local function split_number(text, targets)
  local num, rest = text:match(number_pattern[targets])
  if not num then return nil end
  -- "Chapter 12.3" is not chapter 12, nor "Exercise 5.2.1" exercise 5.2.
  if rest:match("^%.%d") then return nil end
  if targets == parts and rest:match("^%a") then return nil end
  if targets == appendices and rest:match("^%w") then return nil end
  if not targets[num] then return nil end
  return num, rest
end

-- The words that join the numbers of a list: "18, 19 and 21", "46 to 48", "5.1 or 5.2".
local joiners = { ["and"] = true, ["to"] = true, ["or"] = true, ["through"] = true }

-- A space between words, or the line break of the source that stands for one.
local function is_space(el) return el and (el.t == "Space" or el.t == "SoftBreak") end

local function link_list(list)
  local out = pandoc.Inlines({})
  local i, n = 1, #list
  while i <= n do
    local el = list[i]
    out:insert(el)
    local word = el.t == "Str" and el.text:match("^[%(%[]?(%a+)$")
    local targets = word and kinds[word]
    if targets and is_space(list[i + 1]) then
      -- Read numbers while they follow: NUMBER(,)? (Space (and|to|or) Space)? ... The first
      -- link takes the word with it ("Chapter 21", not "21"), a larger target to tap.
      local j, first = i + 1, true
      while j <= n do
        if not is_space(list[j]) then break end
        local s = list[j + 1]
        if not (s and s.t == "Str") then break end
        if joiners[s.text] and not first then
          -- "and" between two numbers: keep it as text, then expect a number.
          local s2 = list[j + 3]
          if not (is_space(list[j + 2]) and s2 and s2.t == "Str"
                  and split_number(s2.text, targets)) then break end
          out:insert(list[j]); out:insert(s)
          j = j + 2
        else
          local num, rest = split_number(s.text, targets)
          if not num then break end
          if first then
            out:remove()  -- the word, which goes into the link
            local before = el.text:sub(1, #el.text - #word)
            if before ~= "" then out:insert(pandoc.Str(before)) end
            out:insert(pandoc.Link({ pandoc.Str(word), pandoc.Space(), pandoc.Str(num) }, "#" .. targets[num]))
            first = false
          else
            out:insert(list[j])
            out:insert(pandoc.Link(num, "#" .. targets[num]))
          end
          if rest ~= "" then out:insert(pandoc.Str(rest)) end
          j = j + 2
          -- A list goes on only after a comma ("18, 19") or before a joiner ("18 and 21").
          local after = list[j + 1]
          local joins = after and after.t == "Str" and joiners[after.text]
          if not (rest == "," or joins) then break end
        end
      end
      i = j
    else
      i = i + 1
    end
  end
  return out
end

local skip = function(el) return el, false end

-- An exercise's own title ("**Exercise 18.5 (E): ...**") is not a reference to itself.
local function strong(el)
  if stringify(el):match("^Exercise ") then return el, false end
  return nil
end

function Pandoc(doc)
  local boox = FORMAT:match("latex") and os.getenv("BOOK_PROFILE") == "boox"
  if not (FORMAT:match("epub") or FORMAT:match("html") or boox) then return nil end
  doc = collect(doc)
  if boox then
    for k in pairs(parts) do parts[k] = nil end
  end
  return doc:walk({
    traverse = "topdown",
    Header = skip, Link = skip, Code = skip, CodeBlock = skip, RawBlock = skip, Image = skip, Strong = strong,
    Inlines = link_list,
  })
end
