local app = app

app.logInfo("Setup app module.")
app.AudioThread.init()
app.UIThread.init()

-- enable/disable gc calls in the code
function app.collectgarbage()
  -- app.logInfo("Collecting garbage...")
  collectgarbage()
  -- app.logInfo("Garbage collection finished.")
end

function app.luaMemoryUsage()
  return collectgarbage("count")
end

-- Buttons

function app.getButtonCenter(n)
  return (n - 1) * 43 + 20
end

function app.MainButton(text, pos, opaque)
  local button = app.SoftButton(text, pos)
  button:setOpaque(opaque or false)
  return button
end

function app.SubButton(text, pos, opaque)
  local button = app.SoftButton(text, pos)
  button:setOpaque(opaque or false)
  return button
end

function app.addButtons(graphic, ...)
  local texts = {
    ...
  }
  for i, text in ipairs(texts) do
    local button = app.SoftButton(text, i)
    graphic:addChild(button)
  end
end

function app.FittedTextBox(text, justify, shrink)
  local graphic = app.RichTextBox(text, 10)
  local ply = app.SECTION_PLY
  shrink = shrink or 2
  justify = justify or app.justifyCenter
  if graphic:flowText(ply - shrink, 2) then
    graphic:fitHeight(ply - shrink)
  elseif graphic:flowText(2 * ply - shrink, 2) then
    graphic:fitHeight(2 * ply - shrink)
  else
    graphic:fitHeight(3 * ply - shrink)
  end
  graphic:setJustification(justify)
  graphic:setBorder(1)
  graphic:setBorderColor(app.GRAY7)
  graphic:setCornerRadius(3, 3, 3, 3)
  return graphic
end

local externalSources = {}
local externalDestinations = {}

do
  local inputTask = app.AudioThread.getInputTask()
  local outputTask = app.AudioThread.getOutputTask()
  local sequencerTask = app.AudioThread.getSequencerTask()
  local Source = require "Source.External"

  externalSources["A1"] = Source("A1", inputTask.mA1)
  externalSources["A2"] = Source("A2", inputTask.mA2)
  externalSources["A3"] = Source("A3", inputTask.mA3)

  externalSources["B1"] = Source("B1", inputTask.mB1)
  externalSources["B2"] = Source("B2", inputTask.mB2)
  externalSources["B3"] = Source("B3", inputTask.mB3)

  externalSources["C1"] = Source("C1", inputTask.mC1)
  externalSources["C2"] = Source("C2", inputTask.mC2)
  externalSources["C3"] = Source("C3", inputTask.mC3)

  externalSources["D1"] = Source("D1", inputTask.mD1)
  externalSources["D2"] = Source("D2", inputTask.mD2)
  externalSources["D3"] = Source("D3", inputTask.mD3)

  externalSources["G1"] = Source("G1", inputTask.mG1, true)
  externalSources["G2"] = Source("G2", inputTask.mG2, true)
  externalSources["G3"] = Source("G3", inputTask.mG3, true)
  externalSources["G4"] = Source("G4", inputTask.mG4, true)

  externalSources["IN1"] = Source("IN1", inputTask.mIN1)
  externalSources["IN2"] = Source("IN2", inputTask.mIN2)
  externalSources["IN3"] = Source("IN3", inputTask.mIN3)
  externalSources["IN4"] = Source("IN4", inputTask.mIN4)

  externalSources["OUT1"] = Source("OUT1", outputTask.mMonitor1)
  externalSources["OUT2"] = Source("OUT2", outputTask.mMonitor2)
  externalSources["OUT3"] = Source("OUT3", outputTask.mMonitor3)
  externalSources["OUT4"] = Source("OUT4", outputTask.mMonitor4)

  -- Sequencer slots (v2 layout): 4 slots, 4 externally-patchable outputs
  -- per slot -- cv1 / cv2 bipolar, gate1 / gate2 unipolar. step_len and
  -- transpose are sequencer-internal (engine Outlets exist + are written
  -- per frame, but no Source.External registration here). Authoring of
  -- those internal values happens in the takeover grid. v0.1 had cv3 +
  -- a single gate; v2 drops cv3 and gate-amp in favour of dual gates.
  externalSources["seq1.cv1"]   = Source("seq1.cv1",   sequencerTask.mSeq1Cv1)
  externalSources["seq1.cv2"]   = Source("seq1.cv2",   sequencerTask.mSeq1Cv2)
  externalSources["seq1.gate1"] = Source("seq1.gate1", sequencerTask.mSeq1Gate1Amp, true)
  externalSources["seq1.gate2"] = Source("seq1.gate2", sequencerTask.mSeq1Gate2Amp, true)

  externalSources["seq2.cv1"]   = Source("seq2.cv1",   sequencerTask.mSeq2Cv1)
  externalSources["seq2.cv2"]   = Source("seq2.cv2",   sequencerTask.mSeq2Cv2)
  externalSources["seq2.gate1"] = Source("seq2.gate1", sequencerTask.mSeq2Gate1Amp, true)
  externalSources["seq2.gate2"] = Source("seq2.gate2", sequencerTask.mSeq2Gate2Amp, true)

  externalSources["seq3.cv1"]   = Source("seq3.cv1",   sequencerTask.mSeq3Cv1)
  externalSources["seq3.cv2"]   = Source("seq3.cv2",   sequencerTask.mSeq3Cv2)
  externalSources["seq3.gate1"] = Source("seq3.gate1", sequencerTask.mSeq3Gate1Amp, true)
  externalSources["seq3.gate2"] = Source("seq3.gate2", sequencerTask.mSeq3Gate2Amp, true)

  externalSources["seq4.cv1"]   = Source("seq4.cv1",   sequencerTask.mSeq4Cv1)
  externalSources["seq4.cv2"]   = Source("seq4.cv2",   sequencerTask.mSeq4Cv2)
  externalSources["seq4.gate1"] = Source("seq4.gate1", sequencerTask.mSeq4Gate1Amp, true)
  externalSources["seq4.gate2"] = Source("seq4.gate2", sequencerTask.mSeq4Gate2Amp, true)

  -- Pad, tastiera, Q-Link e sequencer della MPC
  local groove = app.AudioThread.getGrooveTask()
  for i = 1, 16 do
    externalSources["pad" .. i] = Source("pad" .. i, groove["mPad" .. i], true)
    externalSources["vel" .. i] = Source("vel" .. i, groove["mVel" .. i], true)
  end
  for i = 1, 8 do -- otto voci: key (la prima), key2 ... key8
    local n = i == 1 and "" or tostring(i)
    externalSources["key" .. n .. ".oct"] = Source("key" .. n .. ".oct", groove["mKey" .. n .. "Cv"])
    externalSources["key" .. n .. ".gate"] = Source("key" .. n .. ".gate", groove["mKey" .. n .. "Gate"], true)
    externalSources["key" .. n .. ".vel"] = Source("key" .. n .. ".vel", groove["mKey" .. n .. "Vel"], true)
  end
  for name, title in pairs {
    Bar = "bar", ["4"] = "4", ["8"] = "8", ["16"] = "16", ["32"] = "32", ["8T"] = "8T", ["16T"] = "16T",
    ["24"] = "24", Start = "start", Seq = "seq", Run = "run",
    ["8Sw"] = "8sw", ["16Sw"] = "16sw", ["32Sw"] = "32sw", ["24Sw"] = "24sw"
  } do -- clock del sequencer
    externalSources["clk." .. title] = Source("clk." .. title, groove["mClk" .. name], true)
  end
  -- Mandate e submix del mixer: sorgenti per le chain di effetti
  local mixer = app.AudioThread.getMixerTask()
  for _, bus in ipairs {"A", "B", "C", "D", "1", "2", "3", "4"} do
    for _, side in ipairs {"L", "R"} do
      local kind = tonumber(bus) and "ub" or "nd"
      local name = "s" .. kind .. bus .. "." .. side
      externalSources[name] = Source(name, mixer["mS" .. kind .. bus .. side])
    end
  end
  for i = 1, 4 do
    externalSources["q" .. i] = Source("q" .. i, groove["mKnob" .. i], true)
  end
  for i = 1, 16 do -- automazioni del sequencer
    externalSources["auto" .. i] = Source("auto" .. i, groove["mAuto" .. i], true)
  end

  externalDestinations["OUT1"] = outputTask.mOut1
  externalDestinations["OUT2"] = outputTask.mOut2
  externalDestinations["OUT3"] = outputTask.mOut3
  externalDestinations["OUT4"] = outputTask.mOut4
end

function app.getExternalSource(name)
  return externalSources[name]
end

function app.getExternalDestination(name)
  return externalDestinations[name]
end

function app.getModeToggleState()
  if app.Gpio_read(app.TOGGLE_MODE_A) then
    return "hold"
  elseif app.Gpio_read(app.TOGGLE_MODE_B) then
    return "scope"
  else
    return "edit"
  end
end

function app.getStorageToggleState()
  if app.Gpio_read(app.TOGGLE_STORAGE_A) then
    return "user"
  elseif app.Gpio_read(app.TOGGLE_STORAGE_B) then
    return "eject"
  else
    return "admin"
  end
end

function app.isCancelButtonPushed()
  if app.Gpio_read(app.BUTTON_DIAL2) then
    return false
  else
    return true
  end
end

function app.isShiftButtonPushed()
  if app.Gpio_read(app.BUTTON_SHIFT) then
    return false
  else
    return true
  end
end

