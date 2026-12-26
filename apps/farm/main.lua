-- Tiny Farm: sprite sample (host_api 2, "sprites" + "touch").
-- Original art: apps/tools/farm-src/*.png converted with
-- apps/tools/make_sprite.py into assets/*.mspr. Tap a crop to
-- grow it; tap a ripe (red tomato) crop to harvest a coin.
local stages = { 1, 2, 3, 4, 2, 1, 4, 3 }
local coins = 0
local splash_ms = 0  -- water-drop icon flash after a tap
local house_w, house_h = 72, 60

local function plot_xy(i)
  local col = (i - 1) % 4
  local row = math.floor((i - 1) / 4)
  return 24 + col * 72, 152 + row * 42
end

function init()
  coins = tonumber(host.kv_get("coins") or "0") or 0
  local saved = host.kv_get("stages")
  if saved and #saved == 8 then
    for i = 1, 8 do
      local s = tonumber(string.sub(saved, i, i)) or 1
      if s >= 1 and s <= 4 then stages[i] = s end
    end
  end
  local w, h = host.sprite_size("house")
  if w then house_w, house_h = w, h end
end

local function save()
  host.kv_set("coins", tostring(coins))
  local s = ""
  for i = 1, 8 do s = s .. stages[i] end
  host.kv_set("stages", s)
end

function frame(dt)
  local tx, ty = host.tap()
  if tx then
    for i = 1, 8 do
      local px, py = plot_xy(i)
      if tx >= px and tx < px + 56 and ty >= py and ty < py + 36 then
        if stages[i] >= 4 then
          stages[i] = 1
          coins = coins + 1
          host.tone(880, 120)
        else
          stages[i] = stages[i] + 1
          host.tone(520, 70)
        end
        splash_ms = 600
        save()
      end
    end
  end
  if splash_ms > 0 then splash_ms = splash_ms - dt end

  -- Sky, sun, clouds, grass.
  host.clear(0x9ED8F2)
  host.circle(288, 64, 12, 0xFFD93D)
  host.circle(148, 84, 12, 0xFFFFFF)
  host.circle(165, 88, 9, 0xFFFFFF)
  host.rect(0, 138, 320, 102, 0x6FCF6B)
  host.rect(0, 138, 320, 6, 0x57B84F)

  -- House (left) and tree (right, flipped so its apples face
  -- the house), both sitting on the grass line at y=140.
  host.sprite("house", 16, 140 - house_h)
  host.sprite("tree", 258, 84, 1, true)

  -- Soil plots + crops (frame = growth stage 1..4).
  for i = 1, 8 do
    local px, py = plot_xy(i)
    host.rect(px + 6, py + 4, 44, 32, 0x8A5A33)
    host.rect(px + 9, py + 7, 38, 26, 0xA06A3B)
    host.sprite("crop", px + 14, py + 6, stages[i])
  end

  -- HUD: coin icon at scale 2 (water drop while splash_ms),
  -- title clear of the core Exit button (top-right).
  host.sprite("icon", 8, 6, splash_ms > 0 and 2 or 1, false, 2)
  host.text(46, 14, "x " .. coins, 0x333333, 2)
  host.text(118, 10, "Tiny Farm", 0x2E6B2E, 2)
  host.text(122, 56, "Tap crops to grow", 0x2E6B2E, 1)
end
