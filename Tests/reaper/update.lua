-- REAPER, with the new release: opens that project, plays it, has "Update now" clicked and compares everything.
local r, dir = reaper, os.getenv("HR_DIR")
local log = io.open(dir .. "/update.log", "w")
local function say(s) log:write(s .. "\n") log:flush() end
local bad = 0
local function check(c, s) say((c and "[OK]   " or "[FAIL] ") .. s) if not c then bad = bad + 1 end end
local function exists(p) local f = io.open(p) if f then f:close() end return f ~= nil end
local function wait(sec) local e = r.time_precise() + sec while r.time_precise() < e do coroutine.yield() end end

local function params(t)
  local s = {}
  for i = 0, r.TrackFX_GetNumParams(t, 0) - 1 do
    local _, name = r.TrackFX_GetParamName(t, 0, i)
    local _, id = r.TrackFX_GetParamIdent(t, 0, i)
    if name ~= "Gain" then s[#s+1] = id .. "|" .. name .. "|" .. string.format("%.5f", (r.TrackFX_GetParamNormalized(t, 0, i))) end
  end
  return table.concat(s, "\n"), #s
end
local quiet, blocks = 0, 0
local listening = false
local function listen(t) if listening then blocks = blocks + 1 if r.Track_GetPeakInfo(t, 0) < 0.001 then quiet = quiet + 1 end end end

local track
local function go()
  r.Main_openProject("noprompt:" .. dir .. "/song.rpp")
  wait(2)
  track = r.GetTrack(0, 0)
  local _, name = r.TrackFX_GetFXName(track, 0)
  check(r.TrackFX_GetCount(track) == 1 and name:find("SF Tune Player") ~= nil, "project opened with " .. name)
  local before, n = params(track)
  check(before:find("Detune|0.6") ~= nil, "settings of the old release are there (" .. n .. " parameters)")
  local env = r.GetTrackEnvelope(track, 0)
  local _, ename = r.GetEnvelopeName(env)
  check(r.CountTrackEnvelopes(track) == 1 and ename:find("Gain") ~= nil and r.CountEnvelopePoints(env) >= 2, "automation: " .. ename)
  r.Main_SaveProjectEx(0, dir .. "/before.rpp", 0)
  r.TrackFX_Show(track, 0, 3)
  wait(1)
  r.SetEditCurPos(0, false, false)
  r.OnPlayButton()
  wait(2)
  listening = true
  wait(1)
  check(blocks > 5 and quiet == 0, "playing, peak " .. string.format("%.3f", r.Track_GetPeakInfo(track, 0)))
  local g1 = r.TrackFX_GetParamNormalized(track, 0, 0)
  io.open(dir .. "/click", "w"):close()
  local limit = r.time_precise() + 40
  while not exists(os.getenv("HR_OK")) and r.time_precise() < limit do coroutine.yield() end
  check(exists(os.getenv("HR_OK")), "Update now: exchanged while REAPER plays")
  wait(3)
  io.open(dir .. "/shot", "w"):close()
  wait(3)
  check(quiet == 0, "sound never stopped (" .. quiet .. " of " .. blocks .. " readings silent)")
  local after = params(track)
  check(after == before, "all parameters as before")
  if after ~= before then local f = io.open(dir .. "/before.txt", "w") f:write(before) f:close() f = io.open(dir .. "/after.txt", "w") f:write(after) f:close() end
  check(r.CountTrackEnvelopes(track) == 1 and r.CountEnvelopePoints(env) >= 2, "envelope still there")
  local i = 0
  for k = 0, r.TrackFX_GetNumParams(track, 0) - 1 do local _, nm = r.TrackFX_GetParamName(track, 0, k) if nm == "Gain" then i = k end end
  local v1 = r.TrackFX_GetParamNormalized(track, 0, i)
  r.SetEditCurPos(50, false, true) wait(1.5)
  local v2 = r.TrackFX_GetParamNormalized(track, 0, i)
  check(math.abs(v1 - v2) > 0.03, string.format("automation moves the knob: %.3f -> %.3f", v1, v2))
  r.OnStopButton() wait(0.5)
  check(r.TrackFX_AddByName(track, "SF Tune Player", false, -1) == 1, "another player can be inserted")
  wait(1)
  r.TrackFX_Delete(track, 1)
  r.Main_SaveProjectEx(0, dir .. "/after.rpp", 0)
  say(bad == 0 and "ALL PASSED" or "FAILED")
end
local co = coroutine.create(function() wait(3) go() end)
local function loop()
  if track then listen(track) end
  local ok, e = coroutine.resume(co)
  if not ok then say("ERROR " .. tostring(e)) end
  if ok and coroutine.status(co) ~= "dead" then r.defer(loop) else io.open(dir .. "/done", "w"):close() end
end
loop()
