-- Tiny Village: the host.avatar sample (host_api 2, "avatar" +
-- "touch" + "text2" + "sprites"). The player is your selected
-- character; the villager is a built-in (Ana, or the Little Girl
-- when you already play as Ana) so the sample never assumes an
-- SD character exists. Tap the villager to chat, tap yourself
-- to cheer, tap anywhere else to advance the dialogue.
-- Sprites are the Tiny Farm house/tree/icon; dialogue glyphs
-- come from the per-app subset atlas (make_glyphs.py).
local page = 1
local t = 0            -- seconds, app-driven action clock
local act_t = 0        -- seconds since the current action started
local visits = tonumber(host.kv_get("visits") or "0") or 0
local villager = "ana"
local player_name = "you"
local cheer_until = 0

local pages = {
  { "你好！欢迎来到小村庄。" },
  { "农场的南瓜快熟了，", "明天一起去看看吧。" },
  { "点一点我，还能再聊哦！" },
}

function init()
  visits = visits + 1
  host.kv_set("visits", tostring(visits))
  -- avatar_list: player first, then built-ins, then SD
  -- characters (id/name/kind only). Pick a villager who is not
  -- already the player.
  local list = host.avatar_list()
  for i = 1, #list do
    if list[i].kind == "player" then
      player_name = list[i].name
    end
  end
  if player_name == "Ana Bear" then villager = "girl" end
end

local function advance()
  page = page % #pages + 1
  act_t = 0
end

function frame(dt)
  t = t + dt / 1000
  act_t = act_t + dt / 1000

  -- Tap zones: villager (right), player (left), else advance.
  local tx, ty = host.tap()
  local cheering = false
  if tx then
    if tx >= 175 and ty >= 40 and ty < 156 then
      advance()
      host.tone(760, 90)
    elseif tx < 150 and ty >= 40 and ty < 156 then
      cheering = true
      cheer_until = t + 1.2
      host.tone(980, 110)
    else
      advance()
    end
  end
  cheering = cheering or t < cheer_until

  -- Sky, sun (clear of the top-right Exit button), clouds, grass.
  host.clear(0x9ED8F2)
  host.circle(18, 58, 10, 0xFFD93D)  -- clear of HUD icon + house
  host.circle(120, 40, 11, 0xFFFFFF)
  host.circle(136, 44, 8, 0xFFFFFF)
  host.rect(0, 132, 320, 108, 0x6FCF6B)
  host.rect(0, 132, 320, 6, 0x57B84F)
  host.rect(0, 150, 320, 10, 0xE8D8A8)  -- village path

  -- House and tree sprites behind the characters (painter's
  -- order: later draws are in front).
  host.sprite("house", 8, 76)
  host.sprite("tree", 262, 82, 1, true)

  -- Player tiptoes in from the left, then idles (or cheers).
  local px = 70 + math.min(1, t / 1.6) * 38
  if cheering then
    host.avatar("player", px, 158, 104, "cheer", t, false, 1)
  elseif t < 1.6 then
    host.avatar("player", px, 158, 104, "tiptoe", t)
  else
    host.avatar("player", px, 158, 104, "idle", t)
  end

  -- Villager faces the player (flip_x) and acts per page.
  if page == 1 then
    host.avatar(villager, 218, 158, 104, "wave", act_t, true, 1)
  elseif page == 2 then
    host.avatar(villager, 218, 158, 104, "paw", act_t, true, 1)
  else
    host.avatar(villager, 218, 158, 104, "idle", t, true)
  end

  -- HUD: title + visit count, clear of Exit (top-right 84x48).
  host.sprite("icon", 8, 6, 1, false, 2)
  host.text(46, 12, "Tiny Village", 0x2E6B2E, 2)
  host.text(46, 30, "visits " .. visits, 0x2E6B2E, 1)

  -- Dialogue box (bottom), name tag, lines, tap hint.
  host.rect(8, 166, 304, 66, 0xFFF8E7)
  host.rect(8, 166, 304, 3, 0x203040)
  host.rect(16, 154, 72, 20, 0x203040)
  host.text2(24, 156, "村民", 0xFFFFFF, 1)
  local lines = pages[page]
  for i = 1, #lines do
    host.text2(20, 172 + i * 20, lines[i], 0x203040, 1)
  end
  local hint = "点一下"
  host.text2(304 - host.text_width(hint, 1), 210, hint, 0x68707A, 1)
end
