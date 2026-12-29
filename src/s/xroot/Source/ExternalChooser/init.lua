local app = app
local Class = require "Base.Class"
local SpottedStrip = require "SpottedStrip"
local SourceGroup = require "Source.ExternalChooser.Group"

local externals = {
  INx = {
    app.getExternalSource("IN1"),
    app.getExternalSource("IN2"),
    app.getExternalSource("IN3"),
    app.getExternalSource("IN4")
  },
  Ax = {
    app.getExternalSource("A1"),
    app.getExternalSource("A2"),
    app.getExternalSource("A3")
  },
  Bx = {
    app.getExternalSource("B1"),
    app.getExternalSource("B2"),
    app.getExternalSource("B3")
  },
  Cx = {
    app.getExternalSource("C1"),
    app.getExternalSource("C2"),
    app.getExternalSource("C3")
  },
  Dx = {
    app.getExternalSource("D1"),
    app.getExternalSource("D2"),
    app.getExternalSource("D3")
  },
  Gx = {
    app.getExternalSource("G1"),
    app.getExternalSource("G2"),
    app.getExternalSource("G3"),
    app.getExternalSource("G4")
  },
  OUTx = {
    app.getExternalSource("OUT1"),
    app.getExternalSource("OUT2"),
    app.getExternalSource("OUT3"),
    app.getExternalSource("OUT4")
  },
  -- 4 outputs per slot exposed in the picker (v2 layout): cv1, cv2,
  -- gate1, gate2. step_len and transpose are sequencer-internal (drive
  -- the tick clock and pre-applied cv1 transpose respectively) and are
  -- not patchable. The full 6 columns still exist in the grid view for
  -- authoring.
  seq1 = {
    app.getExternalSource("seq1.cv1"),
    app.getExternalSource("seq1.cv2"),
    app.getExternalSource("seq1.gate1"),
    app.getExternalSource("seq1.gate2")
  },
  seq2 = {
    app.getExternalSource("seq2.cv1"),
    app.getExternalSource("seq2.cv2"),
    app.getExternalSource("seq2.gate1"),
    app.getExternalSource("seq2.gate2")
  },
  seq3 = {
    app.getExternalSource("seq3.cv1"),
    app.getExternalSource("seq3.cv2"),
    app.getExternalSource("seq3.gate1"),
    app.getExternalSource("seq3.gate2")
  },
  seq4 = {
    app.getExternalSource("seq4.cv1"),
    app.getExternalSource("seq4.cv2"),
    app.getExternalSource("seq4.gate1"),
    app.getExternalSource("seq4.gate2")
  }
}

local ExternalChooser = Class {}
ExternalChooser:include(SpottedStrip)

function ExternalChooser:init(ring)
  SpottedStrip.init(self)
  self:setClassName("Source.ExternalChooser")
  self.ring = ring

  self.groups = {}
  -- Sulla MPC le sorgenti utili sono queste: vengono per prime.
  local function group(title, prefix, first, last)
    local list = {}
    for i = first, last do
      list[#list + 1] = app.getExternalSource(prefix .. i)
    end
    self:addSourceGroup(title, list)
  end
  for i = 1, 13, 4 do
    group("pad" .. i .. "+", "pad", i, i + 3)
  end
  local function clocks(title, names)
    local list = {}
    for _, name in ipairs(names) do
      list[#list + 1] = app.getExternalSource("clk." .. name)
    end
    self:addSourceGroup(title, list)
  end
  clocks("clock", {"4", "8", "16", "32"})
  clocks("clock3", {"8T", "16T", "24"})
  clocks("clkSwing", {"8sw", "16sw", "32sw", "24sw"})
  clocks("start", {"bar", "seq", "start", "run"})
  self:addSourceGroup("INx", externals["INx"])
  local function buses(title, a, b)
    local list = {}
    for _, bus in ipairs {a, b} do
      list[#list + 1] = app.getExternalSource(bus .. ".L")
      list[#list + 1] = app.getExternalSource(bus .. ".R")
    end
    self:addSourceGroup(title, list)
  end
  buses("sendAB", "sndA", "sndB")
  buses("sendCD", "sndC", "sndD")
  buses("sub1-2", "sub1", "sub2")
  buses("sub3-4", "sub3", "sub4")
  for i = 1, 8 do
    local n = i == 1 and "" or tostring(i)
    self:addSourceGroup("key" .. i, {
      app.getExternalSource("key" .. n .. ".oct"),
      app.getExternalSource("key" .. n .. ".gate"),
      app.getExternalSource("key" .. n .. ".vel")
    })
  end
  group("Qlink", "q", 1, 4)
  for i = 1, 13, 4 do
    group("auto" .. i .. "+", "auto", i, i + 3)
  end
  for i = 1, 13, 4 do
    group("vel" .. i .. "+", "vel", i, i + 3)
  end
  self:addSourceGroup("Ax", externals["Ax"])
  self:addSourceGroup("Bx", externals["Bx"])
  self:addSourceGroup("Cx", externals["Cx"])
  self:addSourceGroup("Dx", externals["Dx"])
  self:addSourceGroup("Gx", externals["Gx"])
  self:addSourceGroup("OUTx", externals["OUTx"])
  self:addSourceGroup("seq1", externals["seq1"])
  self:addSourceGroup("seq2", externals["seq2"])
  self:addSourceGroup("seq3", externals["seq3"])
  self:addSourceGroup("seq4", externals["seq4"])
end

function ExternalChooser:addSourceGroup(name, sources)
  local group = SourceGroup(name, sources)
  self.groups[name] = group
  self:appendSection(group)
end

function ExternalChooser:choose(src)
  return self.ring:choose(src)
end

function ExternalChooser:homeReleased()
  return self.ring:homeReleased()
end

function ExternalChooser:subReleased(i, shifted)
  return self.ring:subReleased(i, shifted)
end

function ExternalChooser:cancelReleased(shifted)
  return self.ring:cancelReleased(shifted)
end

function ExternalChooser:upReleased(shifted)
  return self.ring:upReleased(shifted)
end

return ExternalChooser
