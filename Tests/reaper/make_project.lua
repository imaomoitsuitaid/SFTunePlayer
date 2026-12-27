-- REAPER, with an old release of the plug-in: makes a project with a long note, changed knobs and an automation envelope.
local r, dir = reaper, os.getenv("HR_DIR")
local log = io.open(dir .. "/make.log", "w")
local function say(s) log:write(s .. "\n") log:flush() end

local b = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
local function enc(s)
  return ((s:gsub('.', function(x) local v, c = '', x:byte() for i = 8, 1, -1 do v = v .. (c % 2^i - c % 2^(i-1) > 0 and '1' or '0') end return v end) .. '0000'):gsub('%d%d%d?%d?%d?%d?', function(x)
    if #x < 6 then return '' end local c = 0 for i = 1, 6 do c = c + (x:sub(i, i) == '1' and 2^(6-i) or 0) end c = math.floor(c) return b:sub(c+1, c+1) end) .. ({ '', '==', '=' })[#s % 3 + 1])
end

local function go()
  r.InsertTrackAtIndex(0, true)
  local t = r.GetTrack(0, 0)
  local fx = r.TrackFX_AddByName(t, "SF Tune Player", false, 1)
  say("fx " .. fx)
  local xml = '<?xml version="1.0" encoding="UTF-8"?> <PARAMS soundFile="' .. os.getenv("HR_SF2") .. '" preset="0"><PARAM id="attack" value="0.001"/><PARAM id="sustain" value="1.0"/><PARAM id="detune" value="20.0"/><PARAM id="voices" value="7.0"/></PARAMS>'
  local state = string.pack("<I4I4", 0x21324356, #xml) .. xml .. "\0"
  local ok = r.TrackFX_SetNamedConfigParm(t, fx, "vst_chunk", enc(string.pack("<I4I4", #state, 1) .. state .. string.pack("<I4I4", 0, 0)))
  say("chunk " .. tostring(ok))
  local item = r.CreateNewMIDIItemInProj(t, 0, 60)
  local take = r.GetActiveTake(item)
  r.MIDI_InsertNote(take, false, false, 0, r.MIDI_GetPPQPosFromProjTime(take, 60), 0, 69, 100)
  for i = 0, r.TrackFX_GetNumParams(t, fx) - 1 do
    local _, name = r.TrackFX_GetParamName(t, fx, i)
    if name == "Gain" then
      local env = r.GetFXEnvelope(t, fx, i, true)
      r.InsertEnvelopePoint(env, 0, 0.80, 0, 0, false, true)
      r.InsertEnvelopePoint(env, 60, 0.70, 0, 0, false, true)
      r.Envelope_SortPoints(env)
      say("envelope on " .. i)
    end
  end
  r.Main_SaveProjectEx(0, dir .. "/song.rpp", 0)
  say("saved")
  r.Main_OnCommand(40004, 0)
end
local n = 0
local function wait() n = n + 1 if n < 60 then r.defer(wait) else local ok, e = xpcall(go, debug.traceback) if not ok then say("ERROR " .. e) end end end
wait()
