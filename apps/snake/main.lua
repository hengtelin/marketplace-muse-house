-- Snake: slide a finger to steer (host.swipe, beta.23+), no tap
-- pause; tap restarts after game over. On older firmware without
-- host.swipe it falls back to the touch-zone arrows. The core
-- shows manifest instructions on a How-to-play page at open.
-- Grid 20x14 cells of 16px under a 16px header = 320x240.
local UP, DOWN, LEFT, RIGHT, A = 1, 2, 4, 8, 16
local COLS, ROWS, CELL, HEADER = 20, 14, 16, 16
local BG, FG, DIM = 0x0C1410, 0xF0F0F0, 0x808890
local HEAD_C, BODY_C, FOOD_C = 0x7EE787, 0x30A46C, 0xE5484D

local snake, dir, turn_queue, food, score, best
local step_ms, acc_ms, alive, prev_buttons

local function place_food()
  while true do
    local fx, fy = host.rand(COLS) - 1, host.rand(ROWS) - 1
    local clash = false
    for i = 1, #snake do
      if snake[i].x == fx and snake[i].y == fy then clash = true break end
    end
    if not clash then food = { x = fx, y = fy } return end
  end
end

local function reset()
  snake = { {x=9,y=7}, {x=8,y=7}, {x=7,y=7} }
  dir, turn_queue = {x=1,y=0}, {}
  score, step_ms, acc_ms, alive = 0, 160, 0, true
  place_food()
end

function init()
  best = tonumber(host.kv_get("best") or "0") or 0
  prev_buttons = 0
  reset()
end

local function step()
  if turn_queue[1] then dir = table.remove(turn_queue, 1) end
  local head = { x = snake[1].x + dir.x, y = snake[1].y + dir.y }
  if head.x < 0 or head.x >= COLS or head.y < 0 or head.y >= ROWS then
    alive = false host.tone(196, 300) return
  end
  for i = 1, #snake - 1 do  -- tail cell vacates, so exclude it
    if snake[i].x == head.x and snake[i].y == head.y then
      alive = false host.tone(196, 300) return
    end
  end
  table.insert(snake, 1, head)
  if head.x == food.x and head.y == food.y then
    score = score + 10
    step_ms = math.max(70, step_ms - 4)
    host.tone(1320, 50)
    place_food()
  else
    table.remove(snake)
  end
end

-- Queue up to two turns so a fast slide-slide (e.g. up then left
-- within one step) is not lost; reject same/180-degree turns
-- against the last queued direction.
local function steer(mask)
  local want
  if (mask & UP) ~= 0 then want = {x=0,y=-1}
  elseif (mask & DOWN) ~= 0 then want = {x=0,y=1}
  elseif (mask & LEFT) ~= 0 then want = {x=-1,y=0}
  elseif (mask & RIGHT) ~= 0 then want = {x=1,y=0} end
  if not want or #turn_queue >= 2 then return end
  local last = turn_queue[#turn_queue] or dir
  if want.x == last.x and want.y == last.y then return end
  if want.x == -last.x and want.y == -last.y then return end
  turn_queue[#turn_queue + 1] = want
end

function frame(dt_ms)
  local mask = host.buttons()
  local swipe = host.swipe and host.swipe() or 0
  if alive then
    -- Slide steering first; zone arrows only as old-firmware
    -- fallback when no swipe arrived. Tap does nothing (no pause).
    if swipe ~= 0 then steer(swipe)
    elseif not host.swipe then steer(mask) end
    acc_ms = acc_ms + dt_ms
    while acc_ms >= step_ms and alive do
      acc_ms = acc_ms - step_ms
      step()
    end
    if not alive and score > best then
      best = score
      host.kv_set("best", tostring(best))
    end
  elseif swipe ~= 0 or ((mask & A) ~= 0 and (prev_buttons & A) == 0) then
    reset()
  end
  prev_buttons = mask

  host.clear(BG)
  host.text(8, 4, "SCORE " .. score, FG, 1)
  host.text(216, 4, "BEST " .. best, DIM, 1)
  host.rect(food.x * CELL + 2, HEADER + food.y * CELL + 2, CELL - 4, CELL - 4, FOOD_C)
  for i = #snake, 1, -1 do
    local s = snake[i]
    host.rect(s.x * CELL + 1, HEADER + s.y * CELL + 1, CELL - 2, CELL - 2,
              i == 1 and HEAD_C or BODY_C)
  end
  if not alive then
    host.text(96, 104, "GAME OVER", FG, 2)
    host.text(88, 132, "Slide or tap to restart", DIM, 1)
  end
end
