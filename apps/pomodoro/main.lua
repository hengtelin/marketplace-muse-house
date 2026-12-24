-- Pomodoro: 25 min work / 5 min break, A=start/pause, B=reset,
-- UP/DOWN adjust work minutes while idle. See ../README.md (host API).
local UP, DOWN, A, B = 1, 2, 16, 32
local BG, FG, DIM, ACCENT, BREAK = 0x101418, 0xF0F0F0, 0x808890, 0xE5484D, 0x30A46C

local work_min, break_min = 25, 5
local phase = "idle"        -- idle | work | break
local running = false
local remain_ms = work_min * 60000
local total_ms = remain_ms
local cycles = 0
local prev_buttons = 0

function init()
  cycles = tonumber(host.kv_get("cycles") or "0") or 0
end

local function set_phase(p, minutes)
  phase = p
  total_ms = minutes * 60000
  remain_ms = total_ms
end

local function on_phase_end()
  if phase == "work" then
    cycles = cycles + 1
    host.kv_set("cycles", tostring(cycles))
    host.tone(880, 200)
    set_phase("break", break_min)
  else
    host.tone(660, 200)
    set_phase("work", work_min)
  end
end

local function pressed(mask, bit)
  return (mask & bit) ~= 0 and (prev_buttons & bit) == 0
end

function frame(dt_ms)
  local mask = host.buttons()
  if pressed(mask, A) then
    if phase == "idle" then set_phase("work", work_min) end
    running = not running
    host.tone(running and 990 or 550, 60)
  end
  if pressed(mask, B) then
    running = false
    set_phase("idle", work_min)
  end
  if phase == "idle" and pressed(mask, UP) and work_min < 60 then
    work_min = work_min + 5
    set_phase("idle", work_min)
  end
  if phase == "idle" and pressed(mask, DOWN) and work_min > 5 then
    work_min = work_min - 5
    set_phase("idle", work_min)
  end
  prev_buttons = mask

  if running then
    remain_ms = remain_ms - dt_ms
    while remain_ms <= 0 do           -- tolerate large dt (sleep/fast-fwd)
      local over = -remain_ms
      on_phase_end()
      remain_ms = remain_ms - over
    end
  end

  local color = (phase == "break") and BREAK or ACCENT
  host.clear(BG)
  host.text(16, 14, "POMODORO", FG, 2)
  host.text(16, 44, phase:upper() .. (running and "" or "  (paused)"), color, 1)

  local secs = math.max(0, math.ceil(remain_ms / 1000))
  host.text(84, 84, string.format("%02d:%02d", secs // 60, secs % 60), FG, 4)

  local frac = total_ms > 0 and (1 - remain_ms / total_ms) or 0
  host.rect(16, 150, 288, 14, 0x2A3038)
  host.rect(16, 150, math.floor(288 * frac), 14, color)

  host.text(16, 182, "Cycles today: " .. cycles, DIM, 1)
  host.text(16, 206, "A start/pause   B reset", DIM, 1)
  if phase == "idle" then
    host.text(16, 222, "UP/DOWN work: " .. work_min .. " min", DIM, 1)
  end
end
