-- Progetti della MPC: lo stato completo dell'ER-301 accanto alle sequenze.
-- Cartella front/Projects/<nome>: sequencer.txt (lo scrive il motore), er301.save, samples/.
-- I campioni dentro la cartella sono scritti con percorso relativo: il progetto si puo' spostare.
local app = app
local Path = require "Path"
local Utils = require "Utils"
local Timer = require "Timer"
local Serialization = require "Persist.Serialization"

local Project = {}
local busy = false

local function reply(state, fmt, ...)
  local text = fmt and string.format(fmt, ...) or ""
  app.logInfo("Project: %s %s", state, text)
  if emu and emu.pushControlReply then
    emu.pushControlReply("project " .. state .. " " .. text)
  end
end

-- "Sto lavorando": lo schermo aspetta finche' arrivano questi segnali
local function alive()
  if emu and emu.pushControlReply then
    emu.pushControlReply("project working")
  end
end

local function rootDir()
  return Path.join(app.roots.front, "Projects")
end

-- Un nome solo sta in Projects; un percorso completo e' un progetto in un'altra cartella
local function dirOf(name)
  if name:sub(1, 1) == "/" then
    return name
  end
  return Path.join(rootDir(), name)
end

local function markerPath()
  return Path.join(rootDir(), "loading.txt")
end

local function writeText(path, text)
  local f = io.open(path, "w")
  if f then
    f:write(text)
    f:close()
    return true
  end
  return false
end

local function readLine(path)
  local f = io.open(path, "r")
  if f then
    local line = f:read("l")
    f:close()
    return line and line:gsub("\r", "")
  end
end

-- Dimensione di un file, o nil se non c'e'
local function sizeOf(path)
  local f = io.open(path, "rb")
  if f then
    local n = f:seek("end")
    f:close()
    return n
  end
end

local function anyPending()
  for _, sample in pairs(require("Sample.Pool").samples) do
    if sample:isPending() then
      return true
    end
  end
  return false
end

-- Richiama task quando nessun campione e' in lettura o scrittura (al massimo dopo limit secondi)
local function whenIdle(limit, task)
  local waited = 0
  if not anyPending() then
    return task(true)
  end
  for path, sample in pairs(require("Sample.Pool").samples) do
    if sample:isPending() then
      app.logInfo("Project: waiting for %s (%s)", path, tostring(sample:getStatusText()))
    end
  end
  Timer.every(0.4, function()
    waited = waited + 0.4
    alive()
    if anyPending() and waited < limit then
      return
    end
    task(not anyPending())
    return false
  end)
end

local function cleanName(name)
  name = name:gsub("[^%w%-%._ ]", "_")
  return name == "" and "sample" or name
end

-- Nome libero nella cartella dei campioni; used tiene quelli gia' dati in questo salvataggio
local function freeName(dir, name, used)
  local stem, ext = name:match("^(.*)%.([^%.]*)$")
  stem, ext = stem or name, ext and ("." .. ext) or ""
  local candidate, i = name, 1
  while used[candidate:lower()] or app.pathExists(Path.join(dir, candidate)) do
    i = i + 1
    candidate = string.format("%s-%d%s", stem, i, ext)
  end
  used[candidate:lower()] = true
  return candidate
end

-- L'audio che esiste solo in memoria (registrazioni, loop, campioni modificati) diventa un file del
-- progetto: altrimenti andrebbe perso. I file originali modificati non vengono mai sovrascritti.
local function keepBuffers(samplesDir)
  local Pool = require "Sample.Pool"
  local dirty = {}
  for _, sample in pairs(Pool.samples) do
    if sample:isDirty() and sample:length() > 0 and not sample:isMulti() then
      dirty[#dirty + 1] = sample
    end
  end
  local prefix, used = samplesDir .. "/", {}
  for _, sample in ipairs(dirty) do
    if not Utils.startsWith(sample.path, prefix) then
      Path.createAll(samplesDir)
      local name = sample:isBuffer() and "recording" or cleanName(sample:getSuggestedFilename())
      if not name:lower():match("%.wav$") then
        name = name .. ".wav"
      end
      Pool.rename(sample, prefix .. freeName(samplesDir, name, used))
    end
    Pool.save(sample)
  end
  return #dirty, dirty
end

local function walk(t, f)
  for k, v in pairs(t) do
    if type(v) == "table" then
      walk(v, f)
    elseif type(v) == "string" then
      local new = f(v)
      if new then
        t[k] = new
      end
    end
  end
end

-- Copia i campioni nel progetto. index ricorda da dove viene ogni copia, per non rifarla a ogni
-- salvataggio e non confondere due file con lo stesso nome.
local function collect(data, samplesDir)
  local prefix = samplesDir .. "/"
  local sources = {}
  local function add(path)
    if type(path) == "string" and Path.isAbsolute(path) and not Utils.startsWith(path, prefix) and app.pathExists(path) and
        not app.isDirectory(path) then
      sources[path] = true
    end
  end
  for _, item in ipairs(data.pool or {}) do
    add(item.path)
    for _, path in ipairs(item.opts and item.opts.paths or {}) do
      add(path)
    end
  end
  local list = {}
  for path in pairs(sources) do
    list[#list + 1] = path
  end
  if #list == 0 then
    return {}, 0
  end
  table.sort(list)
  Path.createAll(samplesDir)
  local indexPath = prefix .. "index.lua"
  local index = app.pathExists(indexPath) and Serialization.readTable(indexPath) or {}
  local used, map, failed = {}, {}, 0
  for _, name in pairs(index) do
    used[name:lower()] = true
  end
  for _, path in ipairs(list) do
    local name = index[path]
    if not (name and sizeOf(prefix .. name) == sizeOf(path)) then
      name = name or freeName(samplesDir, cleanName(Path.getFilename(path)), used)
      if app.copyFile(path, prefix .. name, true) then
        local slices = Path.replaceExtension(path, "slc")
        if app.pathExists(slices) then
          app.copyFile(slices, Path.replaceExtension(prefix .. name, "slc"), true)
        end
      else
        failed = failed + 1
        name = nil
      end
    end
    if name then
      index[path] = name
      map[path] = "samples/" .. name
    end
  end
  Serialization.writeTable(indexPath, index)
  return map, failed
end

local function writeSafely(preset, file)
  local new = file .. ".new"
  if not preset:write(new) then
    return false
  end
  return app.moveFile(new, file, true)
end

local function guarded(what, f)
  local ok, err = xpcall(f, debug.traceback)
  if not ok then
    app.logError("Project: %s: %s", what, tostring(err))
    require("Busy").stop()
    busy = false
    reply("error", "ER-301 %s FAILED, SEE LOG", what)
  end
end

function Project.save(name, withSamples)
  if busy then
    return reply("error", "ER-301 IS STILL BUSY")
  end
  busy = true
  app.logInfo("Project: saving %s", name)
  alive()
  guarded("SAVE", function()
    local dir = dirOf(name)
    local samplesDir = Path.join(dir, "samples")
    Path.createAll(dir)
    whenIdle(15, function()
      guarded("SAVE", function()
        local kept, buffers = keepBuffers(samplesDir)
        whenIdle(120, function(finished)
          guarded("SAVE", function()
            local preset = require("Persist.QuickSavePreset")()
            preset:populate()
            local map, failed = {}, 0
            if withSamples then
              map, failed = collect(preset.data, samplesDir)
            end
            local prefix = dir .. "/"
            walk(preset.data, function(v)
              return map[v] or (Utils.startsWith(v, prefix) and v:sub(#prefix + 1)) or nil
            end)
            for _, sample in ipairs(buffers) do
              if sample.reason then -- scrittura non riuscita
                failed = failed + 1
              end
            end
            local ok = writeSafely(preset, Path.join(dir, "er301.save"))
            busy = false
            if not ok then
              reply("error", "ER-301 NOT SAVED: DISK FULL?")
            elseif not finished or failed > 0 then
              reply("error", "SAVED, BUT SOME SAMPLES ARE MISSING")
            else
              reply("saved", kept > 0 and "%s  (RECORDINGS KEPT: %d)" or "%s", name, kept)
            end
          end)
        end)
      end)
    end)
  end)
end

local function apply(name)
  local dir = dirOf(name)
  local file = Path.join(dir, "er301.save")
  local preset = require("Persist.QuickSavePreset")()
  if not app.pathExists(file) or not preset:read(file) then
    return false
  end
  local Busy = require "Busy"
  Busy.start("Loading project '%s'...", name)
  -- Se questa patch bloccasse il programma, al prossimo avvio non viene ricaricata.
  writeText(markerPath(), name .. "\n")
  Path.pushWorkingDirectory(dir)
  local ok, err = xpcall(function()
    preset:apply()
  end, debug.traceback)
  Path.popWorkingDirectory()
  Busy.stop()
  if not ok then
    error(err, 0)
  end
  Timer.after(6, function()
    app.deleteFile(markerPath())
  end)
  return true
end

function Project.load(name)
  if busy then
    return reply("error", "ER-301 IS STILL BUSY")
  end
  guarded("LOAD", function()
    if apply(name) then
      reply("loaded", "%s", name)
    else
      require("Application").resetToInitialState()
      reply("loaded", "%s  (NO ER-301 PATCH)", name)
    end
  end)
end

function Project.clear()
  if busy then
    return reply("error", "ER-301 IS STILL BUSY")
  end
  guarded("RESET", function()
    require("Application").resetToInitialState()
    reply("loaded", "NEW PROJECT")
  end)
end

-- All'avvio si riprende il progetto aperto: le sequenze le ha gia' il motore, qui torna la patch.
function Project.onBoot()
  local current = readLine(Path.join(rootDir(), "current.txt"))
  if not current or current == "" then
    return false
  end
  if app.pathExists(markerPath()) then
    app.deleteFile(markerPath())
    app.logInfo("Project: %s did not load last time, skipped.", current)
    reply("error", "PATCH SKIPPED: IT DID NOT LOAD LAST TIME")
    return true
  end
  local ok, result = pcall(apply, current)
  if not ok then
    app.logError("Project: boot: %s", tostring(result))
    return true
  end
  return result
end

return Project
