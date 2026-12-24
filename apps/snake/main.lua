-- Snake: arrows steer, A restarts after game over. See ../README.md (host API).
-- Grid 20x14 cells of 16px under a 16px header = 320x240.
local UP, DOWN, LEFT, RIGHT, A = 1, 2, 4, 8, 16
local COLS, ROWS, CELL, HEADER = 20, 14, 16, 16
local BG, FG, DIM = 0x0C1410, 0xF0F0F0, 0x808890
local HEAD_C, BODY_C, FOOD_C = 0x7EE787, 0x30A46C, 0xE5484D

local snake, dir, pending_dir, food, score, best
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
  dir, pending_dir = {x=1,y=0}, nil
  score, step_ms, acc_ms, alive = 0, 160, 0, true
  place_food()
end

function init()
  best = tonumber(host.kv_get("best") or "0") or 0
  prev_buttons = 0
  reset()
end

local function step()
  if pending_dir then dir, pending_dir = pending_dir, nil end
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
  if not alive and score > best then best = score end
end

local function steer(mask)
  local want
  if (mask & UP) ~= 0 then want = {x=0,y=-1}
  elseif (mask & DOWN) ~= 0 then want = {x=0,y=1}
  elseif (mask & LEFT) ~= 0 then want = {x=-1,y=0}
  elseif (mask & RIGHT) ~= 0 then want = {x=1,y=0} end
  -- reject 180-degree turns
  if want and not (want.x == -dir.x and want.y == -dir.y) then
    pending_dir = want
  end
end

function frame(dt_ms)
  local mask = host.buttons()
  if alive then
    steer(mask)
    acc_ms = acc_ms + dt_ms
    while acc_ms >= step_ms and alive do
      acc_ms = acc_ms - step_ms
      step()
    end
    if not alive and score > best then
      best = score
      host.kv_set("best", tostring(best))
    end
  elseif (mask & A) ~= 0 and (prev_buttons & A) == 0 then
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
    host.text(104, 132, "A to restart", DIM, 1)
  end
end
