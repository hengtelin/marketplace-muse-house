-- Muse Village (Market Farm) prototype v7 (beta.28 avatar actions + props) (2026-12-25 design, GAME_DESIGN.md).
-- Side-scrolling farm + MP-house market stall for the Muse gadget.
-- Grow crops (ABC grades; freshness IS the grade: A->B->C,
-- one step per day, C is the floor and never disappears),
-- cook by guessing, list goods at your
-- stall, haggle with customers who ask "IS THIS AVAILABLE?",
-- make change, earn seller-rating stars. PLAY or AUTO PILOT.
-- Original art drawn with host primitives; characters are the
-- native avatar (player = your selected character).
--
-- Controls: hold left/right screen edge to walk, tap thought
-- bubbles to act, tap buttons in panels. AUTO PILOT: tap to
-- take over. Exit is the core button, as always.

local W, H = 320, 240
local WORLD = 1875  -- lengthened for single-row farm (Lin 2026-12-27)

-- ============================================================
-- MUSE CONFIG  --  your Muse edits ONLY this block.
-- Design your house/stall, write the idle schedule, pricing
-- and dialogue, then push the app again (see FOR_MUSE.md).
-- enabled=false restores the default game exactly.
-- No token / network ever goes in here: the game is offline,
-- Muse thinks outside and packages the result in.
-- ============================================================
local MUSE_CONFIG = {
  enabled = true,
  -- house: "mushroom" (default) or "seaside" (Muse-designed
  -- sprite, frame 2 of house_mushroom; replace that frame
  -- with your own design, same 118x112 canvas)
  house = "mushroom",  -- validation cottage (seaside frame kept)
  stall = {sprite = "stall_green", sign = "LIN'S FARM"},  -- sign <=10 chars
  -- idle schedule for AUTO PILOT, by real clock hour [from,to).
  -- place: house farm tree stall seeds decor village lake
  -- action: farm list sell fish greet stroll sleep cook shake
  -- No matching entry -> default priority autopilot.
  schedule = {
    {from=6,  to=11, place="farm",    action="farm",   say="MORNING FARM!"},
    {from=11, to=15, place="stall",   action="sell",   say="MARKET TIME!"},
    {from=15, to=18, place="village", action="greet",  say="HI NEIGHBORS!"},
    {from=18, to=21, place="lake",    action="fish",   say="SUNSET FISHING"},
    {from=21, to=24, place="house",   action="sleep",  say="GOOD NIGHT..."},
    {from=0,  to=6,  place="house",   action="sleep",  say="ZZZ..."},
  },
  -- pricing rules applied when listing (manual + autopilot):
  -- mul multiplies the suggested price; grade 1=C 2=B 3=A,
  -- omit grade to match all grades. First match wins.
  pricing = {
    {item="pumpkin", grade=3, mul=1.10},  -- A pumpkin premium
    {item="pie",               mul=1.15},  -- dishes are special
    {item="fish",              mul=0.90},  -- move fish fast
  },
  plan = nil,  -- optional avatar_today response packaged by Muse:
               -- {headline, say, goals, pricing, schedule} codes
  -- cast identity: player_id = selected character id if known;
  -- NPC ids are stable character ids (friendship/orders follow
  -- the character, house is just a slot). If player_id equals
  -- an NPC id, that NPC is a twin (name suffix + accessory),
  -- never evicted/replaced. Guarded host query overrides this.
  cast = {player_id = "player", npcs = {"ana", "girl", "mapupu"}},
  laziness = 0.7,  -- autopilot personality 0..1: breaks, slow
                   -- work, charming mistakes (still progresses)
  interior = {     -- Muse-designed room (owned furniture only)
    theme = "seaside", wallpaper = 2, floor = 1, apply = true,
    wall = {"picture", "", ""},
    floor_slots = {"plant", "rug", "", ""},
  },
  dialogue = {
    greeting = "WELCOME TO LIN'S FARM!",
    idle = {"NICE DAY!", "GROW, COOK, SELL!", "MY MUSE PLANNED THIS"},
    villager = {  -- shown when chatting at the decor stall
      ana  = "ANA: TRY PUMPKIN + PEACH!",
      girl = "GIRL: YOUR STALL LOOKS GREAT!",
    },
  },
}
local function muse_on() return MUSE_CONFIG.enabled end

-- palette (AC-closer cream pastel)
local C = {
  sky1=0x8ED8F2, sky2=0xA8E2F0, sky3=0xD0F0E4, cream=0xFFF8E7,
  wall=0xFFF6E3, ink=0x5A3A28, grass=0x5FAE4E, grassD=0x35704A,
  grassL=0x8ED95E, hill=0x6FB86A, road=0xE0C090, soil=0xA8764A,
  soilD=0x8A5A3B, red=0xF26076, pink=0xF7A8B8, orange=0xF7A04A,
  gold=0xFFD93A, blue=0x4A90D9, blueD=0x2E6FB8, purple=0x9B7ED9,
  mint=0x84CC68, mintD=0x5FAE4E, water=0x6FC8E8, waterD=0x5AB8DC,
  grey=0x8A9AAA, white=0xFFFFFF, black=0x2E2A26, night=0x2E3A5E,
  muted=0x6B4A2F, disabled=0xB8AFA0, disabled_t=0x6E6258, ink2=0x4A3220,
}

local ITEMS = {
  pumpkin={name="PUMPKIN", price=120, col=0xF7A04A},
  carrot={name="CARROT", price=40, col=0xF28C28},
  strawberry={name="BERRY", price=80, col=0xF26076},
  peach={name="PEACH", price=70, col=0xF9A8B8},
  fish={name="FISH", price=50, col=0x8ED8F2},
  pie={name="PIE", price=300, col=0xF7A84E},
  jam={name="JAM", price=240, col=0xE84A6A},
  soup={name="SOUP", price=200, col=0xF28C28},
  stew={name="STEW", price=220, col=0xC98A5A},
  dubious={name="DUBIOUS", price=20, col=0x9AB86A},
  banana={name="BANANA", price=60, col=0xF7D93A},
}
-- banana appended LAST: old save item indices stay valid
local ITEM_ORDER = {"pumpkin","carrot","strawberry","peach","fish",
  "pie","jam","soup","stew","dubious","banana"}
local CROPS = {"pumpkin","carrot","strawberry"}
-- crop identity: carrot fast/cheap, berry medium + bunny magnet,
-- pumpkin slow/rich. stage_s = seconds per stage when watered.
local CROP_INFO = {
  pumpkin={seed=30, stage_s=110}, carrot={seed=15, stage_s=50},
  strawberry={seed=25, stage_s=75},
}
local RECIPES = {
  {a="pumpkin", b="peach", out="pie"},
  {a="carrot", b="strawberry", out="soup"},
  {a="strawberry", b="peach", out="jam"},
  {a="fish", b="carrot", out="stew"},
  {a="pumpkin", b="carrot", out="soup"},
}
local GRADE_MUL = {0.5, 1, 2}          -- C, B, A
local GRADE_COL = {0xB8B8B8, 0x4A90D9, 0xFFD93A}
local GRADE_CH = {"C", "B", "A"}
local PERS = {"COLLECTOR", "FOODIE", "BARGAIN", "PROUD"}
local PERS_ICON = {"*", "H", "$", "!"}

-- world layout (x positions)
local X_HOUSE, X_FARM, X_TREE = 90, 215, 845
local X_STALL, X_SEED, X_DECOR, X_SNACK = 975, 1105, 1235, 1295
local X_VHOUSE, X_AFRAME, X_LAKE = 1355, 1465, 1595

G = {
  screen="title", auto=false, t=0, cam=0, px=140, face=1,
  moving=false, act_t=0, coins=200, bucket=4, can_tier=0, rod_tier=0,
  anim={name="", t=0, dur=0}, fish_cast_t=0,
  tool_fx={kind="", t=0, plot=0}, rating=0, sales=0,
  toast="", toast_t=0, hour=10, market_open=true,
  inv={}, seeds={pumpkin=4, carrot=4, strawberry=4},
  plots={}, stall={{},{}}, recipes={},  -- max 2 goods/stall (Lin): NPC stays visible
  cust=nil, cust_t=8, bunny=nil, bunny_t=90, tree_t=0,
  hag=nil, chg=nil, cook=nil, ai={target=nil, wait=0, job=nil},
  prev_btn=0, bubble=nil, stars_fx=0, fish_t=0, fx={}, press=nil, list_page=0,
  say="", say_t=0, sched_key=nil,
  orders={}, order_day=-1, room={wallpaper=1, floor=1,
    wall={"picture","",""}, floor_slots={"plant","rug","",""},
    wall_col={0,0,0}, floor_col={0,0,0,0}, sel="floor", sel_i=2,
    visit_day=-1, visit_msg="", visit_t=0},
  owned={picture=true, rug=true, plant=true},
  lazy={breaks=0, mistakes=0, kind="", t=0, next=22, list_n=0,
        water_n=0, forgot=false},
  batches={}, now_s=nil, clock_real=false,
  plan=nil, plan_day=-1, plan_decided=false, plan_active=false, plan_card_t=0,
  plan_pending=false, plan_requested_day=-1, plan_stats=nil,
  report=nil, board_new=false, prev_hour=10,
  mood=50, mood_work_t=0, spend_day=-1, spend_today=0,
  spend_log={}, treat={kind="", t=0}, treat_next=20,
  gift_frame=0, gift_who="", gift_n=0, gift_day=-1,
  gift_pending=nil, fish_phase="", fish_species={}, last_fish="", last_fish_t=0,
  grade_fx_t=0, downgraded=0, grade_toast_pending=false,
  first_coin=false,
  request=nil, stall_hint_t=0, friend={},
}
for _, id in ipairs(ITEM_ORDER) do
  G.inv[id] = {0, 0, 0}; G.batches[id] = {}
end
for i = 1, 12 do
  G.plots[i] = {crop=nil, stage=0, timer=0, watered=false, care=0}
end
-- starter stock so the market loop is reachable in minute one
G.inv.pumpkin[2] = 1; G.inv.peach[2] = 2; G.inv.carrot[2] = 2

local function clamp(v, a, b) if v < a then return a end
  if v > b then return b end return v end
local function toast(s) G.toast = s; G.toast_t = 2.6 end
local function price_of(id, grade, val)
  local mul = 1
  if muse_on() then
    for _, r in ipairs(MUSE_CONFIG.pricing) do
      if r.item == id and (not r.grade or r.grade == grade) then
        mul = r.mul or 1; break
      end
    end
  end
  -- fish species carry their own sell value (koi 520): grade is
  -- freshness/badge, species price is the actual stall value
  local base = val or ITEMS[id].price
  local gm = val and 1 or GRADE_MUL[grade]
  return math.max(1, math.floor(base * gm * mul + 0.5))
end
local function muse_say(s) if s and s ~= "" then G.say = s; G.say_t = 3.2 end end
local function laziness()
  if muse_on() and MUSE_CONFIG.laziness then
    return clamp(MUSE_CONFIG.laziness, 0, 1)
  end
  return 0.45
end
-- mood + AUTO spending (Lin phase1 city building): mood is
-- character, not a second energy system. 0-100, middle 50.
-- Work drains slowly, treats/gifts lift, rest drifts back to
-- middle only. No income multiplier; manual play unpenalised.
local save, roll_grade, add_inv  -- fwd (MOOD catch uses)
local MOOD = {treats={drink={price=10, mood=10, label="JUICE"},
                snack={price=15, mood=15, label="SNACK"}},
gifts={{frame=9, price=35, name="PLANT"},
               {frame=11, price=45, name="LAMP"},
               {frame=5, price=55, name="PICTURE"}}}
MOOD.fish_species = {
  {name="CRUCIAN CARP", rarity="COMMON", w=45, price=70, size="18CM", col=0xC8A878},
  {name="BLACK BASS", rarity="COMMON", w=30, price=110, size="32CM", col=0x5A7A4A},
  {name="CATFISH", rarity="UNCOMMON", w=15, price=170, size="55CM", col=0x5E6E7E},
  {name="GOLDFISH", rarity="RARE", w=7, price=320, size="12CM", col=0xF28C28},
  {name="KOI", rarity="RARE", w=3, price=520, size="48CM", col=0xF2E3BC},
}
function MOOD.roll_fish()
  local r, acc = host.rand(100), 0
  for _, f in ipairs(MOOD.fish_species) do
    acc = acc + f.w
    if r <= acc then return f end
  end
  return MOOD.fish_species[1]
end
function MOOD.catch_fish(forced)
  local f = forced or MOOD.roll_fish()
  -- rod care wired: better rod = better grade odds, rare species
  -- adds care; species price itself is the sell value
  local care = ({0,1,2})[G.rod_tier + 1]
    + (f.rarity == "RARE" and 2 or f.rarity == "UNCOMMON" and 1 or 0)
  local grade = roll_grade(care)
  add_inv("fish", grade, 1, nil, f.price, f.name)
  G.fish_species[f.name] = (G.fish_species[f.name] or 0) + 1
  G.last_fish, G.last_fish_t = f, 3
  toast(f.rarity .. " " .. f.name .. " " .. f.size .. "!")
  muse_say(f.name .. "!")
  return f
end
G.qa_catch_fish = MOOD.catch_fish  -- sim/QA species value
function MOOD.ensure_spend_day()
  local d = math.floor((G.now_s or 0) / 86400)
  if G.spend_day ~= d then
    G.spend_day, G.spend_today, G.spend_log = d, 0, {}
  end
end
function MOOD.spend_cap()
  if G.plan_active and G.plan and G.plan.spend_cap then
    return clamp(math.floor(G.plan.spend_cap), 0, 60)
  end
  return math.min(math.floor(G.coins * 0.10), 60)
end
function MOOD.savings_reserve()
  local reserve = 0
  if G.plan_active and G.plan then
    for _, g in ipairs(G.plan.goals or {}) do
      local n = string.match(g, "SAVE (%d+)")
      if n then reserve = math.max(reserve, tonumber(n)) end
    end
    -- board decision "save for gift": keep the gift price aside
    -- from treats; the gift itself may spend the reserve
    if G.plan.gift_goal then
      reserve = math.max(reserve, G.plan.gift_goal)
    end
  end
  return reserve
end
function MOOD.auto_can_spend(price, spend_reserve)
  MOOD.ensure_spend_day()
  if G.coins < price then return false, "coins" end
  if G.spend_today + price > MOOD.spend_cap() then return false, "cap" end
  local reserve = MOOD.savings_reserve()
  if not spend_reserve and reserve > 0
      and G.coins - price < reserve then
    return false, "reserve"
  end
  return true, ""
end
function MOOD.record_spend(label, price)
  MOOD.ensure_spend_day()
  G.spend_today = G.spend_today + price
  G.spend_log[#G.spend_log + 1] = label .. " -" .. price
  if G.plan_stats then
    G.plan_stats.spend = (G.plan_stats.spend or 0) + price
    G.plan_stats.spend_log = G.plan_stats.spend_log or {}
    local l = G.plan_stats.spend_log
    l[#l + 1] = label .. " -" .. price
  end
end
function MOOD.save_mood()
  host.kv_set("mf_mood", table.concat({math.floor(G.mood),
    G.spend_day, G.spend_today, G.gift_frame, G.gift_n,
    G.gift_day, G.gift_who}, ","))
end
function MOOD.load_mood()
  local raw = host.kv_get("mf_mood")
  if not raw then return end
  local f = {}
  for v in string.gmatch(raw, "[^,]+") do f[#f + 1] = v end
  G.mood = clamp(tonumber(f[1]) or 50, 0, 100)
  G.spend_day = tonumber(f[2]) or -1
  G.spend_today = tonumber(f[3]) or 0
  G.gift_frame = tonumber(f[4]) or 0
  G.gift_n = tonumber(f[5]) or 0
  G.gift_day = tonumber(f[6]) or -1
  G.gift_who = f[7] or ""
  MOOD.ensure_spend_day()
end
function MOOD.mood_face()
  if G.mood >= 70 then return "^_^" end
  if G.mood < 30 then return "-_-" end
  return "o_o"
end

-- NPC identity (Lin): friendship follows character id; a new
-- character recultivates, switching back retains the old.
-- Twin default: player == NPC id -> NPC stays, name suffix +
-- different accessory color, house slot unchanged, no eviction.
function MOOD.player_id()
  if host.avatar_list then  -- guarded selected-character query
    local list = host.avatar_list()
    if type(list) == "table" then
      for _, e in ipairs(list) do
        if type(e) == "table" and e.id and e.id ~= "player"
            and (e.kind == "player" or e.selected) then
          return e.id
        end
      end
    end
  end
  if muse_on() and MUSE_CONFIG.cast
      and MUSE_CONFIG.cast.player_id then
    return MUSE_CONFIG.cast.player_id
  end
  return "player"
end
function MOOD.is_twin(id)
  return id ~= nil and MOOD.player_id() == string.lower(id)
end
function MOOD.npc_name(id)
  local name = string.upper(id or "")
  if MOOD.is_twin(id) then return name .. " II" end
  return name
end
function MOOD.friend_entry(id)
  id = string.lower(id or "")
  if not G.friend[id] then
    G.friend[id] = {buys=0, gifts=0, orders=0}
  end
  return G.friend[id]
end
function MOOD.friend_tier(id)
  local f = MOOD.friend_entry(id)
  local n = f.buys + f.orders + f.gifts * 2
  if n >= 6 then return "friend" end
  if n >= 2 then return "regular" end
  return "stranger"
end
function MOOD.save_friend()
  local parts = {}
  for id, f in pairs(G.friend) do
    parts[#parts + 1] = id .. ":" .. f.buys .. ","
      .. f.gifts .. "," .. f.orders
  end
  table.sort(parts)
  host.kv_set("mf_friend", table.concat(parts, ";"))
end
function MOOD.load_friend()
  G.friend = {}
  local raw = host.kv_get("mf_friend") or ""
  for id, b, g, o in string.gmatch(raw,
      "([%a_]+):(%d+),(%d+),(%d+)") do
    G.friend[id] = {buys=tonumber(b), gifts=tonumber(g),
                    orders=tonumber(o)}
  end
end
function MOOD.friend_add(id, kind)
  local f = MOOD.friend_entry(id)
  f[kind] = (f[kind] or 0) + 1
  MOOD.save_friend()
end
function MOOD.paper(x, y, w, h, pin)
  -- aged paper, pixel-budget safe: ONE inner fill + thin border
  -- strips (layered full rects triple-charged the frame budget)
  host.rect(x + 2, y + 2, w - 4, h - 4, 0xF3E2BC)
  host.rect(x, y, w, 3, 0x8A5A3B); host.rect(x, y + h - 3, w, 3, 0x8A5A3B)
  host.rect(x, y, 3, h, 0x8A5A3B); host.rect(x + w - 3, y, 3, h, 0x8A5A3B)
  host.rect(x + 3, y + 3, w - 6, 2, 0xE8D3A8)
  host.rect(x + 3, y + h - 5, w - 6, 2, 0xE8D3A8)
  for i = 0, 3 do
    host.circle(x + 12 + (i * 37) % math.max(13, w - 20),
      y + 10 + (i * 23) % math.max(11, h - 16), 2, 0xE0C896)
  end
  if pin then
    host.line(x + w / 2 - 14, y - 6, x + w / 2, y + 4, 0x8A6A45)
    host.line(x + w / 2 + 14, y - 6, x + w / 2, y + 4, 0x8A6A45)
    host.circle(x + w / 2, y + 5, 4, 0xB03A3A)
    host.circle(x + w / 2 - 1, y + 4, 1, 0xF3E2BC)
  end
end
-- rating perks: rating must buy something (expert review)
local function perk_spawn_mul()  -- customer cadence multiplier
  if G.rating >= 4 then return 1.6 elseif G.rating >= 3 then return 1.25 end
  return 1
end
local function perk_tip() return G.rating >= 4 and 0.10 or 0 end
local function perk_order_mul() return G.rating >= 4.5 and 1.25 or 1 end
local function perk_decor_mul() return G.rating >= 4.5 and 0.80 or 1 end
local function perk_label()
  if G.rating >= 4.5 then return "PERK ORDER+ DECOR-"
  elseif G.rating >= 4 then return "PERK TIP+10% FAST"
  elseif G.rating >= 3 then return "PERK CUSTOMERS+"
  else return "NEXT PERK AT 3.0" end
end
-- furniture catalog: decor sprite frames 5-12 (merged, cap-safe)
local FURN = {
  {id="picture", name="PICTURE", kind="wall", frame=5, price=180, theme="nature"},
  {id="clock", name="CLOCK", kind="wall", frame=6, price=240, theme="cozy"},
  {id="shelf", name="SHELF", kind="wall", frame=7, price=320, theme="cozy"},
  {id="rug", name="RUG", kind="floor", frame=8, price=160, theme="cozy"},
  {id="plant", name="PLANT", kind="floor", frame=9, price=140, theme="nature"},
  {id="table", name="TABLE", kind="floor", frame=10, price=260, theme="cozy"},
  {id="lamp", name="LAMP", kind="floor", frame=11, price=220, theme="seaside"},
  {id="bed", name="BED", kind="floor", frame=12, price=520, theme="seaside"},
}
local FURN_BY_ID = {}
for _, f in ipairs(FURN) do FURN_BY_ID[f.id] = f end
local function furn_price(f)
  return math.floor(f.price * perk_decor_mul() + 0.5)
end
local request_daily_plan  -- forward: init asks on app open
local load_report  -- forward: init loads board summary
-- tools (Lin v6): only watering can + fishing rod upgrade lines.
-- No basket (harvest clicks are low), no hammer upgrade, and no
-- inventory management: thought bubbles auto-equip the owned tool.
local CAN = {
  [0]={name="BUCKET", cap=4}, [1]={name="CAN", cap=8},
  [2]={name="BIG CAN", cap=14}, [3]={name="SPRINKLER", cap=14},
}
local CAN_PRICE = {[0]=200, [1]=450, [2]=900}  -- price of next tier
local ROD = {
  [0]={name="BAMBOO ROD", bite=12, catch=55, care=0},
  [1]={name="GOOD ROD", bite=9, catch=70, care=1},
  [2]={name="PRO ROD", bite=7, catch=85, care=2},
}
local ROD_PRICE = {[0]=250, [1]=600}
local function can_cap() return CAN[G.can_tier].cap end
local function fill_bucket()
  G.bucket = can_cap(); toast(CAN[G.can_tier].name .. " FULL"); save()
end
local function fish_grade() return roll_grade(ROD[G.rod_tier].care) end
local function day_number() return math.floor((G.now_s or 0) / 86400) end
local function daily_pick(day, salt, n)
  -- deterministic per-day pick (no reroll on reopen)
  local x = (day * 1103515245 + salt * 12345 + 6789) % 2147483648
  x = (x * 1103515245 + 12345) % 2147483648
  return x % n + 1
end
local function decor_rotation()
  -- 2 furniture goods/day at the decor stall, unowned first
  local day = day_number()
  local pool = {}
  for _, f in ipairs(FURN) do if not G.owned[f.id] then pool[#pool+1] = f end end
  if #pool == 0 then pool = FURN end
  local a = pool[daily_pick(day, 7, #pool)]
  local b = pool[daily_pick(day, 13, #pool)]
  if b == a and #pool > 1 then
    b = pool[daily_pick(day, 13, #pool) % #pool + 1]
  end
  return {a, b}
end
local ORDER_POOL = {"pumpkin","carrot","strawberry","peach","fish",
                    "pie","soup","jam","stew"}
local ORDER_WHO = {"ANA", "GIRL", "MAPUPU"}
local function gen_orders(day)
  G.orders = {}; G.order_day = day
  for i = 1, 3 do
    local id = ORDER_POOL[daily_pick(day, i * 31, #ORDER_POOL)]
    local grade = daily_pick(day, i * 47, 3)
    local qty = daily_pick(day, i * 59, 2)
    local prem = 1.5 + (daily_pick(day, i * 71, 3) - 1) * 0.25
    G.orders[i] = {who=ORDER_WHO[daily_pick(day, i * 83, 3)],
      id=id, grade=grade, qty=qty, done=false,
      reward=math.floor(price_of(id, grade) * qty * prem
        * perk_order_mul() + 0.5)}
  end
end
local function ensure_orders()
  local day = day_number()
  if G.order_day ~= day then
    local expired = false
    for _, o in ipairs(G.orders) do if not o.done then expired = true end end
    gen_orders(day)
    if expired and G.screen ~= "title" and G.grade_fx_t <= 0 then
      toast("NEW ORDERS TODAY!")
    end
  end
end
local function room_rating()
  local placed, themes, seen = 0, 0, {}
  local function scan(slots)
    for _, id in ipairs(slots) do
      local f = FURN_BY_ID[id]
      if f then
        placed = placed + 1
        if not seen[f.theme] then seen[f.theme] = true; themes = themes + 1 end
      end
    end
  end
  scan(G.room.wall); scan(G.room.floor_slots)
  local stars = 0
  if placed >= 2 then stars = 1 end
  if placed >= 4 then stars = 2 end
  if placed >= 5 and themes >= 2 then stars = 3 end
  if placed >= 6 and themes >= 2 then stars = 4 end
  if placed >= 7 and themes >= 3 then stars = 5 end
  return stars, placed, themes
end
local function apply_muse_interior()
  if not muse_on() or not MUSE_CONFIG.interior then return end
  local cfg = MUSE_CONFIG.interior
  G.room.wallpaper = clamp(cfg.wallpaper or 1, 1, 3)
  G.room.floor = clamp(cfg.floor or 1, 1, 3)
  for i = 1, 3 do
    local id = cfg.wall and cfg.wall[i] or ""
    if G.owned[id] then G.room.wall[i] = id end
  end
  for i = 1, 4 do
    local id = cfg.floor_slots and cfg.floor_slots[i] or ""
    if G.owned[id] then G.room.floor_slots[i] = id end
  end
end
-- ---------- freshness = grade downgrade (Lin, 2026-12-26) ----------
-- No separate expiry UI: quality itself drops A->B after a day,
-- B->C after another, C stays C forever (cook/compost value, no
-- death). Age is tracked per item+grade batch: {g, n, due} where
-- due is the absolute second (host.clock days*86400+sec, or the
-- game-time fallback scale) at which the batch drops a grade.
-- G.inv counts mirror the batches for UI; stall slots carry due.
local DAY_S = 86400
local function read_clock()
  local days, sec, _, _, _, hh = host.clock()
  if days then return days * DAY_S + sec, true, hh end
  -- no wall clock: game time, 1 real second = 1 game minute,
  -- so a freshness day is 24 real minutes of play
  return math.floor(G.t * 60), false, 8 + math.floor(G.t / 60) % 14
end
G.now_s, G.clock_real, G.hour = read_clock()
local function fresh_due(grade)
  if grade <= 1 then return 0 end  -- C never drops further
  -- bucket to the hour so same-hour harvests merge into one batch
  return (math.floor((G.now_s or 0) / 3600) + 24) * 3600
end
local function batch_add(id, grade, n, due, val, sp)
  if not n or n <= 0 then return end
  due = grade <= 1 and 0 or (due or fresh_due(grade))
  for _, b in ipairs(G.batches[id]) do
    if b.g == grade and b.due == due and b.val == val and b.sp == sp
      then b.n = b.n + n; return end
  end
  G.batches[id][#G.batches[id] + 1] =
    {g=grade, n=n, due=due, val=val, sp=sp}
end
local function sync_batches()
  -- reconcile batches with G.inv counts (old saves, direct edits):
  -- missing units start fresh today, excess trims newest first
  for _, id in ipairs(ITEM_ORDER) do
    for g = 1, 3 do
      local total = 0
      for _, b in ipairs(G.batches[id]) do
        if b.g == g then total = total + b.n end
      end
      local diff = G.inv[id][g] - total
      if diff > 0 then batch_add(id, g, diff)
      elseif diff < 0 then
        local bs = {}
        for _, b in ipairs(G.batches[id]) do
          if b.g == g then bs[#bs + 1] = b end
        end
        table.sort(bs, function(a, b) return a.due > b.due end)
        for _, b in ipairs(bs) do
          if diff >= 0 then break end
          local cut = math.min(b.n, -diff)
          b.n = b.n - cut; diff = diff + cut
        end
        for i = #G.batches[id], 1, -1 do
          if G.batches[id][i].n <= 0 then table.remove(G.batches[id], i) end
        end
      end
    end
  end
end
local function inv_count(id)
  local t = G.inv[id]; return t[1] + t[2] + t[3]
end
add_inv = function(id, grade, n, due, val, sp)
  G.inv[id][grade] = G.inv[id][grade] + n
  batch_add(id, grade, n, due, val, sp)
end
local function take_batch(id, sell)
  -- sell: highest grade first, oldest batch within the grade
  -- (sell A before it drops); cook: lowest grade, oldest first
  sync_batches()
  local best = nil
  for _, b in ipairs(G.batches[id]) do
    if b.n > 0 then
      if not best then best = b
      elseif sell and (b.g > best.g
          or (b.g == best.g and (b.val or 0) > (best.val or 0))
          or (b.g == best.g and (b.val or 0) == (best.val or 0)
              and b.due < best.due)) then best = b
      elseif not sell and (b.g < best.g
          or (b.g == best.g and b.due < best.due)) then best = b end
    end
  end
  if not best then return nil end
  local bg, bdue, bval, bsp = best.g, best.due, best.val, best.sp
  best.n = best.n - 1
  G.inv[id][best.g] = G.inv[id][best.g] - 1
  if best.n <= 0 then
    for i, b in ipairs(G.batches[id]) do
      if b == best then table.remove(G.batches[id], i); break end
    end
  end
  return bg, bdue, bval, bsp
end
local function take_inv(id) return take_batch(id, false) end
local function take_sell_inv(id) return take_batch(id, true) end
local function next_grade(id, sell)
  local t = G.inv[id]
  if sell then
    for g = 3, 1, -1 do if t[g] > 0 then return g end end
  else
    for g = 1, 3 do if t[g] > 0 then return g end end
  end
  return nil
end
roll_grade = function(care)
  local r = host.rand(100)
  local a = 10 + care * 12
  if r <= a then return 3 elseif r <= a + 55 then return 2 end
  return 1
end

-- ---------- save / load (kv) ----------
save = function()
  local p = {G.coins, G.bucket, math.floor(G.rating * 10), G.sales}
  for _, id in ipairs(ITEM_ORDER) do
    for g = 1, 3 do p[#p+1] = G.inv[id][g] end
  end
  for _, id in ipairs(CROPS) do p[#p+1] = G.seeds[id] end
  for i = 1, 12 do
    local pl = G.plots[i]
    local ci = 0
    for j, id in ipairs(CROPS) do if pl.crop == id then ci = j end end
    p[#p+1] = ci; p[#p+1] = pl.stage
  end
  local r = ""
  for i = 1, #RECIPES do r = r .. (G.recipes[i] and "1" or "0") end
  local st = {}
  for i = 1, 2 do
    local sl = G.stall[i]
    local idx = 0
    if sl and sl.id then
      for j, id in ipairs(ITEM_ORDER) do if sl.id == id then idx = j end end
    end
    st[#st+1] = idx; st[#st+1] = sl and sl.grade or 0
    st[#st+1] = sl and sl.price or 0
    st[#st+1] = math.floor(((sl and sl.mul) or 1) * 10 + 0.5)
  end
  host.kv_set("mf1", table.concat(p, ",") .. ";" .. r .. ";" ..
    table.concat(st, ","))
  -- freshness batches in mf2 (mf1 stays byte-compatible with old
  -- saves): header version,clock_real,save_now ; batch entries
  -- item,grade,n,due_offset_s ; stall due offsets for slots 1,2
  sync_batches()
  local fb = {}
  for i, id in ipairs(ITEM_ORDER) do
    for _, b in ipairs(G.batches[id]) do
      if b.n > 0 then
        local off = b.g <= 1 and 0
          or clamp(b.due - (G.now_s or 0), 0, DAY_S)
        fb[#fb + 1] = i; fb[#fb + 1] = b.g
        fb[#fb + 1] = b.n; fb[#fb + 1] = math.floor(off)
        fb[#fb + 1] = b.val or 0
      end
    end
  end
  local sd = {}
  for i = 1, 2 do
    local sl = G.stall[i]
    sd[#sd + 1] = (sl and sl.id and sl.grade > 1)
      and math.floor(clamp((sl.due or fresh_due(sl.grade))
        - (G.now_s or 0), 0, DAY_S)) or 0
    sd[#sd + 1] = (sl and sl.val) or 0
  end
  host.kv_set("mf2", "2," .. (G.clock_real and 1 or 0) .. "," ..
    math.floor(G.now_s or 0) .. ";" .. table.concat(fb, ",") ..
    ";" .. table.concat(sd, ","))
  -- mf3: orders + interior/furniture (absent in old saves)
  ensure_orders()
  local od = {G.order_day}
  for i = 1, 3 do od[#od + 1] = G.orders[i].done and 1 or 0 end
  local own = {}
  for _, f in ipairs(FURN) do own[#own + 1] = G.owned[f.id] and 1 or 0 end
  local function slot_idx(id)
    for i, f in ipairs(FURN) do if f.id == id then return i end end
    return 0
  end
  local rm = {G.room.wallpaper, G.room.floor, G.room.visit_day}
  for i = 1, 3 do rm[#rm + 1] = slot_idx(G.room.wall[i]) end
  for i = 1, 4 do rm[#rm + 1] = slot_idx(G.room.floor_slots[i]) end
  for i = 1, 3 do rm[#rm + 1] = G.room.wall_col[i] end
  for i = 1, 4 do rm[#rm + 1] = G.room.floor_col[i] end
  host.kv_set("mf3", table.concat(od, ",") .. ";" ..
    table.concat(own, ",") .. ";" .. table.concat(rm, ",") .. ";" ..
    G.can_tier .. "," .. G.rod_tier)
end
local function load_save()
  local s = host.kv_get("mf1")
  if not s then
    -- Expert first-coin fix: brand-new game only. One ripe
    -- pumpkin waiting + guaranteed first customer after listing,
    -- so first coin lands <90s. Existing saves never get this.
    G.first_coin = true
    host.kv_set("mf_first", "1")
    G.plots[1] = {crop="pumpkin", stage=2, timer=0,
                  watered=true, care=2}
    G.inv.banana[2] = 1  -- ripe banana Ana asks to buy first
    apply_muse_interior(); ensure_orders(); sync_batches(); return false
  end
  -- existing save: unchanged, unless it is our own new game
  -- that quit before the first sale (mf_first marker present)
  G.first_coin = host.kv_get("mf_first") == "1"
  for _, id in ipairs(ITEM_ORDER) do G.batches[id] = {} end
  local segs = {}
  for seg in (s .. ";"):gmatch("([^;]*);") do segs[#segs+1] = seg end
  local body, r = segs[1] or "", segs[2]
  local nums = {}
  for n in body:gmatch("[^,]+") do nums[#nums+1] = tonumber(n) or 0 end
  if #nums < 4 then sync_batches(); return false end
  G.coins, G.bucket = nums[1], nums[2]
  G.rating, G.sales = nums[3] / 10, nums[4]
  local k = 4
  local old_items = #nums < 64  -- pre-banana save: 10 items
  for _, id in ipairs(ITEM_ORDER) do
    if id == "banana" and old_items then
      G.inv[id] = {0, 0, 0}
    else
      for g = 1, 3 do k = k + 1; G.inv[id][g] = nums[k] or 0 end
    end
  end
  for _, id in ipairs(CROPS) do k = k + 1; G.seeds[id] = nums[k] or 0 end
  for i = 1, 12 do
    k = k + 1; local ci = nums[k] or 0
    k = k + 1
    if ci > 0 then G.plots[i].crop = CROPS[ci]; G.plots[i].stage = nums[k] or 0 end
  end
  if r then
    for i = 1, #RECIPES do G.recipes[i] = r:sub(i, i) == "1" end
  end
  -- stall segment (absent in old saves): keep first 2 slots;
  -- any extra listed item (old 3-slot save) returns to inventory
  G.stall = {{}, {}}
  if segs[3] then
    local sn = {}
    for n in segs[3]:gmatch("[^,]+") do sn[#sn+1] = tonumber(n) or 0 end
    local per = (#sn == 8) and 4 or 3
    for i = 1, math.floor(#sn / per) do
      local idx = sn[(i-1)*per+1]
      local grade, price = sn[(i-1)*per+2], sn[(i-1)*per+3]
      local mul = per == 4 and clamp((sn[(i-1)*per+4] or 10) / 10, 0.5, 2) or 1
      local id = ITEM_ORDER[idx]
      if id and grade >= 1 and grade <= 3 then
        if i <= 2 then
          G.stall[i] = {id=id, grade=grade, due=fresh_due(grade), mul=mul,
                        price=price > 0 and price
                          or math.floor(price_of(id, grade) * mul + 0.5)}
        else
          add_inv(id, grade, 1)
        end
      end
    end
  end
  -- freshness batches (mf2 absent in pre-v4.3 saves: everything
  -- in the old save starts fresh today, nothing is punished)
  local fs = host.kv_get("mf2")
  if fs then
    local fsegs = {}
    for seg in (fs .. ";"):gmatch("([^;]*);") do fsegs[#fsegs + 1] = seg end
    local head = {}
    for n in (fsegs[1] or ""):gmatch("[^,]+") do
      head[#head + 1] = tonumber(n) or 0
    end
    if head[1] == 1 or head[1] == 2 then
      local saved_real = head[2] == 1
      local saved_now = head[3] or 0
      local function due_from(off)
        if saved_real == G.clock_real then return saved_now + off end
        -- clock source changed: keep the remaining time, re-based
        return (G.now_s or 0) + clamp(off, 0, DAY_S)
      end
      local bn = {}
      for n in (fsegs[2] or ""):gmatch("[^,]+") do
        bn[#bn + 1] = tonumber(n) or 0
      end
      local per = head[1] == 2 and 5 or 4
      for i = 1, math.floor(#bn / per) do
        local idx, grade, n, off = bn[(i - 1) * per + 1],
          bn[(i - 1) * per + 2], bn[(i - 1) * per + 3],
          bn[(i - 1) * per + 4]
        local val = per == 5 and bn[(i - 1) * per + 5] or 0
        local id = ITEM_ORDER[idx]
        if id and grade >= 1 and grade <= 3 and n > 0 then
          batch_add(id, grade, n, grade <= 1 and 0 or due_from(off),
            val > 0 and val or nil)
        end
      end
      local sn2 = {}
      for n in (fsegs[3] or ""):gmatch("[^,]+") do
        sn2[#sn2 + 1] = tonumber(n) or 0
      end
      for i = 1, 2 do
        local sl = G.stall[i]
        local off = head[1] == 2 and sn2[(i - 1) * 2 + 1] or sn2[i]
        local val = head[1] == 2 and sn2[(i - 1) * 2 + 2] or 0
        if sl and sl.id and sl.grade > 1 and off then
          sl.due = due_from(off)
        end
        if sl and sl.id and val and val > 0 then sl.val = val end
      end
    end
  end
  local ms = host.kv_get("mf3")
  if ms then
    local msegs = {}
    for seg in (ms .. ";"):gmatch("([^;]*);") do msegs[#msegs + 1] = seg end
    local function nums(seg)
      local t = {}
      for n in (seg or ""):gmatch("[^,]+") do t[#t + 1] = tonumber(n) or 0 end
      return t
    end
    local od, own, rm = nums(msegs[1]), nums(msegs[2]), nums(msegs[3])
    if od[1] then
      gen_orders(od[1])
      for i = 1, 3 do if G.orders[i] then G.orders[i].done = od[i + 1] == 1 end end
    end
    for i, f in ipairs(FURN) do
      if own[i] == 1 then G.owned[f.id] = true end
    end
    if #rm >= 17 then
      G.room.wallpaper = clamp(rm[1], 1, 3)
      G.room.floor = clamp(rm[2], 1, 3)
      G.room.visit_day = rm[3]
      for i = 1, 3 do
        local f = FURN[rm[3 + i]]
        G.room.wall[i] = (f and G.owned[f.id]) and f.id or ""
      end
      for i = 1, 4 do
        local f = FURN[rm[6 + i]]
        G.room.floor_slots[i] = (f and G.owned[f.id]) and f.id or ""
      end
      for i = 1, 3 do G.room.wall_col[i] = clamp(rm[10 + i], 0, 2) end
      for i = 1, 4 do G.room.floor_col[i] = clamp(rm[13 + i], 0, 2) end
    end
    local tl = nums(msegs[4])  -- v6 tools; absent in old saves
    if tl[1] then G.can_tier = clamp(math.floor(tl[1]), 0, 3) end
    if tl[2] then G.rod_tier = clamp(math.floor(tl[2]), 0, 2) end
  end
  G.bucket = clamp(G.bucket, 0, can_cap())
  if muse_on() and MUSE_CONFIG.interior
      and MUSE_CONFIG.interior.apply then apply_muse_interior() end
  ensure_orders()
  sync_batches()
  return true
end

-- ---------- drawing helpers ----------
local function rrect(x, y, w, h, r, col)
  -- non-overlapping decomposition: overlapping rects double-charge
  -- the per-frame pixel budget (panel rrect alone was ~89k)
  r = math.min(r, math.floor(w / 2), math.floor(h / 2))
  host.rect(x + r, y, w - 2 * r, h, col)
  host.rect(x, y + r, r, h - 2 * r, col)
  host.rect(x + w - r, y + r, r, h - 2 * r, col)
  host.circle(x + r, y + r, r, col); host.circle(x + w - r, y + r, r, col)
  host.circle(x + r, y + h - r, r, col); host.circle(x + w - r, y + h - r, r, col)
end
local function capsule(x, y, w, h, col)
  local r = math.floor(h / 2)
  host.rect(x + r, y, w - 2 * r, h, col)
  host.circle(x + r, y + r, r, col); host.circle(x + w - r, y + r, r, col)
end
local function text_c(cx, y, s, col, scale)
  host.text(math.floor(cx - #s * 3 * scale), y, s, col, scale)
end
local function pill(x, y, w, s, col, bg)
  x = clamp(x, 4, W - w - 4)  -- bubble/sign safe zone: no edge clip
  -- validation HUD pill: cream, 2px ink outline, h18, no gloss
  rrect(x - 2, y - 2, w + 4, 22, 10, C.ink)
  rrect(x, y, w, 18, 9, bg or C.cream)
  text_c(x + w / 2, y + 5, s, col or C.ink, 1)
end
local ITEM_FRAME = {}
for i, id in ipairs(ITEM_ORDER) do ITEM_FRAME[id] = i end
local function spr(name, x, y, frame, flip)
  return host.sprite(name, math.floor(x), math.floor(y), frame or 1, flip or false)
end
-- juice: coin fly / sparkles / hearts (screen-space particles)
local function spawn_fx(kind, x, y, tx, ty, frame)
  G.fx[#G.fx + 1] = {kind=kind, x=x, y=y, tx=tx, ty=ty, t=0,
                     life=kind == "coin" and 0.8 or 0.9, frame=frame or 2}
end
local function burst(x, y, frame, n)
  for i = 1, n or 5 do
    spawn_fx("spark", x + (i - 3) * 9, y - (i % 3) * 8, nil, nil, frame)
  end
end
function MOOD.buy_treat(kind, is_auto)
  local t = MOOD.treats[kind]
  if not t then return false end
  if is_auto then
    local ok, why = MOOD.auto_can_spend(t.price)
    if not ok then
      if why == "reserve" then muse_say("SAVING... NO TREAT")
      elseif why == "cap" then muse_say("TREAT BUDGET DONE") end
      return false
    end
  elseif G.coins < t.price then
    toast("NOT ENOUGH COINS"); return false
  end
  G.coins = G.coins - t.price
  G.mood = clamp(G.mood + t.mood, 0, 100)
  MOOD.record_spend(t.label, t.price)
  G.treat = {kind=kind, t=2.2}
  -- eat/drink action if firmware advertises it, else paw
  -- fallback + prop bubble/hearts; never invisible
  G.anim = {name=kind == "drink" and "drink" or "eat", t=0, dur=1.6}
  muse_say(kind == "drink" and "JUICE! +MOOD" or "YUM! +MOOD")
  toast(t.label .. " -" .. t.price .. "  MOOD " .. math.floor(G.mood))
  burst(160, 150, 3, 5); host.tone(880, 90)
  save(); MOOD.save_mood(); return true
end
function MOOD.buy_gift(gift, who, is_auto, approved)
  who = who or "ANA"
  if is_auto and not approved then
    local ok, why = MOOD.auto_can_spend(gift.price, true)
    if not ok then
      if why == "cap" then
        -- over-budget gift needs a player tap (guardrail)
        G.gift_pending = {frame=gift.frame, price=gift.price,
          name=gift.name, who=who}
        muse_say("GIFT FOR " .. who .. "?")
        toast("TAP GIFT? TO APPROVE")
      elseif why == "reserve" then
        muse_say("SAVING... GIFT LATER")
      end
      return false
    end
  elseif G.coins < gift.price then
    toast("NOT ENOUGH COINS"); return false
  end
  G.coins = G.coins - gift.price
  G.mood = clamp(G.mood + 8, 0, 100)
  MOOD.record_spend(gift.name .. " FOR " .. who, gift.price)
  G.gift_frame, G.gift_who = gift.frame, who
  MOOD.friend_add(who, "gifts")
  G.gift_n = G.gift_n + 1; G.gift_day = day_number()
  G.gift_pending = nil
  G.treat = {kind="gift", t=2.2}
  G.anim = {name="gift", t=0, dur=1.6}  -- fallback talk + hearts
  muse_say(who .. ": LOVE IT!")
  toast("GIFT " .. gift.name .. " -" .. gift.price)
  burst(160, 150, 3, 6); host.tone(980, 110)
  save(); MOOD.save_mood(); return true
end
-- NPC direct request (Lin): NPC comes and asks to buy an item.
-- Have it -> sell direct. Missing -> request waits same day at
-- NPC home (board/orders record), player sources it from farm
-- or market stalls, finds NPC (direction hint), SELL bubble.
-- First customer: Ana buys the ripe starting banana, then
-- suggests selling future goods at the marketplace stall.
function MOOD.save_request()
  local r = G.request
  host.kv_set("mf_request", r and table.concat(
    {r.who, r.item, r.grade, r.price, r.day, r.state}, ",") or "")
end
function MOOD.load_request()
  local raw = host.kv_get("mf_request") or ""
  local who, item, grade, price, day, state = string.match(raw,
    "^(%a+),(%a+),(%d+),(%d+),(%d+),(%a+)$")
  if who and ITEMS[item] then
    G.request = {who=who, item=item, grade=tonumber(grade),
      price=tonumber(price), day=tonumber(day), state=state,
      x=state == "ask" and 260 or X_VHOUSE}
  else G.request = nil end
end
function MOOD.new_request(item, who)
  local price = math.floor(ITEMS[item].price * 1.5 + 0.5)
  G.request = {who=who or "ana", item=item, grade=2,
    price=price, day=day_number(), state="ask", x=G.px + 120}
  MOOD.save_request()
  return G.request
end
function MOOD.request_has()
  return G.request and inv_count(G.request.item) > 0
end
function MOOD.complete_request()
  local r = G.request
  if not r or not MOOD.request_has() then return false end
  take_sell_inv(r.item)
  G.coins = G.coins + r.price
  if G.auto then
    if G.plan_stats then
      G.plan_stats.earned = G.plan_stats.earned + r.price
      G.plan_stats.sold = G.plan_stats.sold + 1
      G.plan_stats.list_value = G.plan_stats.list_value + r.price
    end
  else
    G.rating = (G.rating * G.sales + 5) / (G.sales + 1)
    G.sales = G.sales + 1
  end
  MOOD.friend_add(r.who, "buys")
  toast("SOLD " .. ITEMS[r.item].name .. " +" .. r.price)
  host.tone(980, 120); burst(160, 110, 1, 6)
  if G.first_coin then
    G.first_coin = false; host.kv_set("mf_first", "0")
    muse_say("SELL MORE AT MP STALL >")
    G.stall_hint_t = 25
  else
    muse_say("THANK YOU!")
  end
  G.request = nil; MOOD.save_request(); save()
  G.snapshot_dirty = true
  return true
end
function MOOD.tap_request()
  local r = G.request
  if not r then return end
  if MOOD.request_has() then MOOD.complete_request(); return end
  r.state = "waiting"; MOOD.save_request()
  G.snapshot_dirty = true
  toast("FIND " .. ITEMS[r.item].name .. ": FARM/MARKET")
  muse_say("I'LL WAIT AT HOME TODAY")
end
function MOOD.update_request(dt)
  local r = G.request
  if G.stall_hint_t > 0 then G.stall_hint_t = G.stall_hint_t - dt end
  if not r then return end
  if day_number() > r.day then  -- same-day expiry
    if G.toast_t <= 0 then
      toast("REQUEST EXPIRED: " .. ITEMS[r.item].name)
    end
    G.request = nil; MOOD.save_request(); return
  end
  if G.screen ~= "world" then return end
  if r.state == "ask" and (G.auto or G.px > 400) then
    r.state = "waiting"; MOOD.save_request()
  G.snapshot_dirty = true  -- find her at home
  end
  local tx = r.state == "ask"
    and (G.px < 260 and G.px + 52 or 260) or X_VHOUSE
  local dx = tx - r.x
  if math.abs(dx) > 6 then
    r.x = r.x + (dx > 0 and 1 or -1)
      * math.min(math.abs(dx), 160 * dt)
  end
  -- AUTO sells direct when it has the item and NPC is near
  if G.auto and MOOD.request_has()
      and math.abs(G.px - r.x) < 70 then
    MOOD.complete_request()
  end
end
local function apply_aging()
  -- drop every batch / stall slot whose day has passed; multiple
  -- elapsed days step A->B->C, C is the floor. Price follows the
  -- new grade (pricing rules included). Toast + falling grey
  -- sparkle on the badge = the visible downgrade moment.
  if not G.now_s then return end
  sync_batches()
  local changed = 0
  for _, id in ipairs(ITEM_ORDER) do
    local dropped = false
    for _, b in ipairs(G.batches[id]) do
      local stepped = false
      while b.g > 1 and b.due > 0 and G.now_s >= b.due do
        G.inv[id][b.g] = G.inv[id][b.g] - b.n
        b.g = b.g - 1
        G.inv[id][b.g] = G.inv[id][b.g] + b.n
        b.due = b.g > 1 and b.due + DAY_S or 0
        stepped = true; dropped = true
      end
      if stepped then changed = changed + b.n end
    end
    if dropped then  -- merge batches that landed on the same due
      local merged = {}
      for _, b in ipairs(G.batches[id]) do
        local hit = nil
        for _, m in ipairs(merged) do
          if m.g == b.g and m.due == b.due and m.val == b.val
            and m.sp == b.sp then hit = m; break end
        end
        if hit then hit.n = hit.n + b.n
        else merged[#merged + 1] =
          {g=b.g, n=b.n, due=b.due, val=b.val, sp=b.sp} end
      end
      G.batches[id] = merged
    end
  end
  for i = 1, 2 do
    local sl = G.stall[i]
    -- never reprice under a customer mid-haggle/change
    local busy = G.cust and G.cust.slot == i
      and (G.screen == "haggle" or G.screen == "change")
    if sl and sl.id and not busy then
      local stepped = false
      while sl.grade > 1 and sl.due and sl.due > 0
          and G.now_s >= sl.due do
        sl.grade = sl.grade - 1
        sl.due = sl.grade > 1 and sl.due + DAY_S or 0
        stepped = true
      end
      if stepped then
        sl.price = math.floor(price_of(sl.id, sl.grade, sl.val) * (sl.mul or 1) + 0.5)
        changed = changed + 1
      end
    end
  end
  if changed > 0 then
    if G.plan_stats then
      G.plan_stats.drops = G.plan_stats.drops + changed
    end
    G.downgraded = changed
    G.grade_fx_t = 2.6
    if G.screen == "title" then
      G.grade_toast_pending = true  -- morning toast on entering
    else
      toast("SOME FRUIT DROPPED A GRADE")
    end
    host.tone(420, 110)
    save()
  end
end
function init()
  -- fresh start every load: title screen, no stale customer/panels
  G.screen = "title"; G.auto = false; G.cust = nil; G.hag = nil
  G.lazy = {breaks=0, mistakes=0, kind="", t=0, next=22, list_n=0,
            water_n=0, forgot=false}
  G.ai = {target=nil, wait=0, job=nil}
  G.chg = nil; G.cook = nil; G.bunny = nil; G.toast = ""; G.toast_t = 0
  G.now_s, G.clock_real, G.hour = read_clock()
  G.howto_seen = host.kv_get("mf_howto") == "1"
  G.howto_enter = false
  G.plan, G.plan_active, G.plan_pending = nil, false, false
  G.plan_day, G.plan_decided, G.plan_stats = -1, false, nil
  load_report()  -- board summary persists across loads
  host.kv_set("mf_board_choice", "")  -- legacy 0.15.0 key: ignored/cleared
  MOOD.load_mood()
  MOOD.load_friend()
  G.prev_hour = G.hour
  load_save()
  MOOD.load_request()
  if G.first_coin and not G.request then
    MOOD.new_request("banana", "ana")
  end
  apply_aging()  -- downgrade what aged while the app was closed
  save()         -- persist migrated batches / fresh dues
  request_daily_plan("open")  -- device asks Muse; fallback ready
end
local function update_fx(dt)
  for i = #G.fx, 1, -1 do
    local f = G.fx[i]; f.t = f.t + dt
    if f.t >= f.life then table.remove(G.fx, i) end
  end
  if G.press then
    G.press.t = G.press.t - dt
    if G.press.t <= 0 then G.press = nil end
  end
end
local function draw_fx()
  for _, f in ipairs(G.fx) do
    local k = f.t / f.life
    if f.kind == "coin" then
      local e = 1 - (1 - k) * (1 - k)
      local x = f.x + (f.tx - f.x) * e
      local y = f.y + (f.ty - f.y) * e - math.sin(k * math.pi) * 34
      spr("coin", x - 11, y - 11, 1 + math.floor(G.t * 10) % 4)
    else
      spr("sparkle", f.x - 9, f.y - 9 - k * 16, f.frame)
    end
  end
end
-- button with shadow + press squash (press set in handle_tap)
local function btn(x, y, w, h, col, label, tcol, tscale, disabled)
  local p = G.press
  local down = p and p.x >= x and p.x < x + w and p.y >= y and p.y < y + h
  local dy = (down and not disabled) and 2 or 0
  host.rect(x + 5, y + h - 1, w - 10, 4, 0xB89A6A)
  rrect(x, y + dy, w, h - dy, 10, disabled and C.disabled or col)
  if not disabled then
    capsule(x + 10, y + dy + h - dy - 6, w - 20, 3, 0xE8D9B8)
    capsule(x + 8, y + dy + 3, math.floor(w * 0.42), 6, 0xFFF3D8)
  end
  text_c(x + w / 2, y + dy + h / 2 - 4 * (tscale or 1), label,
         disabled and C.disabled_t or tcol or C.white, tscale or 1)
end
local function item_icon(id, grade, x, y, s)
  if id == "banana" then  -- pixel banana crescent clusters
    for i = 0, 6 do
      local bx = x - 12 + i * 4
      local by = y - 8 + i * 3 - math.floor(i * i / 3)
      host.circle(bx, by, 5, 0x8A6A1A)
      host.circle(bx, by - 1, 4, 0xF7D93A)
    end
    host.rect(x + 10, y - 16, 4, 7, 0x6B8A3A)  -- stem
    host.circle(x - 12, y - 8, 2, 0x5A3A28)
  else
    spr("items", x - 15, y - 15, ITEM_FRAME[id])
  end
  if grade then spr("badges", x + 3, y - 24, grade) end
end
-- detailed cream UI helpers (Lin: interface like the earlier mocks)
local function cream_card(x, y, w, h, header)
  -- paper family (Expert visual): every panel/minigame card is
  -- aged paper like plan/board/price tags, not flat vector cream.
  -- Header colour survives only as a thin inked top strip.
  G.paper_panels = true
  host.rect(x + 8, y + h - 2, w - 16, 5, 0xD9C9A8)
  MOOD.paper(x, y, w, h, false)
  if header then
    host.rect(x + 4, y + 4, w - 8, 5, header)
    host.rect(x + 4, y + 9, w - 8, 2, 0xC8B090)
  end
  host.line(x + 10, y + h - 5, x + w - 10, y + h - 6, 0xC8B090)
end
local function glossy_bar(x, y, w, h, frac, col, track)
  capsule(x, y, w, h, track or 0xF7C9C9)
  local fw = math.floor(w * clamp(frac, 0, 1))
  if fw >= h then
    capsule(x, y, fw, h, col)
    capsule(x + 4, y + 2, math.max(8, fw - 14), math.max(3, h - 8), 0xFFF3D8)
    host.circle(x + fw - math.floor(h / 2), y + math.floor(h / 2),
                math.floor(h / 2) - 1, col)
    host.circle(x + fw - math.floor(h / 2) - 2, y + math.floor(h / 2) - 2, 2, C.white)
  end
end
local function star_row(cx, y, n, total)
  for i = 1, total or 5 do
    local x = cx + (i - ((total or 5) + 1) / 2) * 26
    local pop = i <= n and math.abs(math.sin(G.t * 5 + i)) * 3 or 0
    host.circle(x, y - pop, 11, i <= n and 0xFFF3C4 or 0xE8DFC8)
    if i <= n then spr("sparkle", x - 9, y - 9 - pop, 1)
    else text_c(x, y - 4, "*", 0xC9B896, 2) end
  end
end
local function hearts_row(x, y, n)
  for i = 1, 3 do
    if i <= n then spr("sparkle", x + (i - 1) * 20, y, 3)
    else host.circle(x + (i - 1) * 20 + 9, y + 9, 6, 0xE8DFC8) end
  end
end
local ACT_ICON = {water=1, plant=2, pick=3, bonk=4, fish=5, chat=6,
                  cook=7, shake=8, fetch=1, list=6, seeds=2, haggle=6,
                  home=6, orders=6, decor=3, tools=1, drink=1, snack=3, gift=3}
local function thought_bubble(cx, cy, label, act)
  -- safe zone: visual ellipse inside screen, below HUD pills,
  -- above face (feet214/h64) and price tags (y180)
  cx = clamp(cx, 52, 268); cy = clamp(cy, 58, 70)
  G.bubble_safe = true
  -- validation bubble: white/cream ellipse, ink outline, tail dots
  local bob = math.sin(G.t * 3) * 2
  cy = cy + bob
  host.circle(cx - 18, cy - 2, 16, C.ink); host.circle(cx + 18, cy - 2, 16, C.ink)
  host.circle(cx, cy + 4, 18, C.ink)
  host.circle(cx - 18, cy - 2, 14, C.white); host.circle(cx + 18, cy - 2, 14, C.white)
  host.circle(cx, cy + 4, 16, C.cream)
  host.circle(cx - 12, cy - 11, 4, C.white)
  host.circle(cx + 16, cy + 20, 5, C.ink); host.circle(cx + 16, cy + 20, 4, C.cream)
  host.circle(cx + 21, cy + 28, 3, C.ink); host.circle(cx + 21, cy + 28, 2, C.cream)
  local icon = act and ACT_ICON[act]
  local tier = (act == "water" or act == "fetch") and G.can_tier
    or act == "fish" and G.rod_tier or 0
  for i = 1, tier do host.circle(cx - 10 + i * 7, cy + 15, 2, C.blueD) end
  if icon and label ~= "" then
    spr("icons", cx - 13, cy - 30, icon)
    text_c(cx, cy + 7, label, C.ink2, 1)
  elseif icon then
    spr("icons", cx - 13, cy - 13, icon)
  else
    text_c(cx, cy - 4, label, C.ink, 1)
  end
  return cx, cy
end
-- beta.28 avatar actions: MUST guard host.avatar_actions.
-- On <=beta.27 it is nil and beta.28 actions draw NOTHING
-- (invisible player), so fall back to beta.27 actions.
local ACTS = {}
if host.avatar_actions then
  for _, a in ipairs(host.avatar_actions()) do ACTS[a] = true end
end
local ACT_FALLBACK = {water="paw", pick="paw", plant="paw",
  shake="wave", bonk="paw", throw="paw", stir="paw", cast="point",
  fish="idle", sit="idle", carry="walk", talk="wave",
  eat="paw", drink="paw", gift="talk"}
local function act_ok(a) return ACTS[a] or ACT_FALLBACK[a] == nil end
local function set_anim(name, dur)
  G.anim = {name=name, t=0, dur=dur or 1}
end
-- returns anchor_x, anchor_y (prop tip) or nil on fallback shape
local function draw_avatar(who, sx, feet, h, action, flip, mood, prop, t)
  local a = action
  if ACT_FALLBACK[a] and not ACTS[a] then a = ACT_FALLBACK[a] end
  local w, hh, ax, ay = host.avatar(who, sx, feet, h, a,
    t or G.act_t, flip, mood or 0, prop)
  if w then return ax, ay end
  -- fallback shape character (avatar unavailable)
  capsule(sx - 16, feet - 4, 32, 7, C.grassD)
  rrect(sx - 14, feet - h + 18, 28, h - 18, 10, C.blue)
  host.circle(sx, feet - h + 14, 15, 0xF2C9A0)
  host.circle(sx - 5, feet - h + 12, 2, C.black)
  host.circle(sx + 5, feet - h + 12, 2, C.black)
  host.circle(sx - 10, feet - h + 18, 3, C.pink)
  host.circle(sx + 10, feet - h + 18, 3, C.pink)
  if prop and prop ~= "" then
    host.circle(sx + (flip and -20 or 20), feet - h / 2, 6, C.orange)
  end
  return sx + (flip and -20 or 20), feet - h / 2
end

-- ---------- world drawing ----------
local function sx(wx) return wx - G.cam end
local function visible(wx, m) local x = sx(wx); return x > -m and x < W + m end

local function draw_sky()
  -- validation scene as source of truth: sky bands + dither seams,
  -- cumulus, sine hills (base 150/164), grass 178, stone path 214
  local night = G.hour < 6 or G.hour >= 19
  local dusk = G.hour >= 17 and G.hour < 19
  if night then
    host.rect(0, 0, W, 150, C.night)
    host.circle(282, 34, 14, 0xF2E3BC); host.circle(276, 30, 12, C.night)
    for i = 1, 24 do host.circle((i * 53) % 320, (i * 29) % 90 + 6, 1, C.white) end
  else
    local bands = dusk and {0xF9C98A, 0xFBD9A0, 0xFDE8BC, 0xE8F0D8}
      or {0x2E6EA8, 0x4A9AD8, 0x7AC4EE, 0xAEE0F8}
    host.rect(0, 0, W, 34, bands[1]); host.rect(0, 34, W, 30, bands[2])
    host.rect(0, 64, W, 28, bands[3]); host.rect(0, 92, W, 86, bands[4])
    for _, seam in ipairs({{32, bands[2]}, {62, bands[3]}, {90, bands[4]}}) do
      for x = 0, 316, 4 do
        if (x / 4) % 2 == 0 then host.rect(x, seam[1], 4, 2, seam[2]) end
      end
    end
    for k = 0, 2 do  -- validation cumulus, slow drift
      local x = ((k * 210 - G.cam / 6 - G.t * 3) % 630) - 140
      spr("cloud", x, 6 + (k % 2) * 26, 1 + math.floor(G.t / 1.6 + k) % 2)
    end
  end
  -- sine hills, stepped 8px columns, tree-dot clusters
  for layer = 0, 1 do
    local base = layer == 0 and 150 or 164
    local amp = layer == 0 and 26 or 20
    local col = night and (layer == 0 and 0x3E5E4E or 0x46684F)
      or (layer == 0 and 0x6FB86A or 0x4E9A52)
    local par = layer == 0 and G.cam / 3 or G.cam / 2
    for cx = 0, 19 do
      local wx = cx * 16 + par
      local y = math.floor(base - amp * math.abs(math.sin(wx / 90 + layer * 1.7))
        - 8 * math.sin(wx / 37 + layer))
      host.rect(cx * 16, y, 16, 178 - y, col)
      host.rect(cx * 16, y, 16, 2, layer == 0 and 0x8ED95E or 0x6FB86A)
      if (cx * 7 + layer * 3) % 5 == 0 then
        host.rect(cx * 16 + 4, y + 8 + (cx * 11) % 16, 4, 4, 0x35704A)
      end
    end
  end
  host.rect(0, 178, W, 36, night and 0x4E7E4E or 0x5FAE4E)
  for x = 0, 316, 4 do
    if (x / 4) % 2 == 0 then host.rect(x, 178, 4, 3, 0x8ED95E) end
  end
  for x = 2, 316, 16 do  -- grass tuft / flower clusters
    local gx = (x - math.floor(G.cam) % 16 + 320) % 320
    host.rect(gx, 184 + (x * 7) % 24, 5, 3, 0x8ED95E)
    host.rect((gx + 9) % 320, 192 + (x * 5) % 18, 5, 3, 0x478F47)
    if x % 48 == 2 then host.circle(gx + 4, 190 + (x * 3) % 16, 2, 0xF7A8B8) end
  end
  local sway = 4 + math.floor(G.t / 0.55) % 2
  for k = 0, 4 do
    local x = ((k * 86 - G.cam * 0.85) % 688) - 60
    spr("grass_fg", x, 176 + (k % 3) * 10, sway)
  end
  -- stone path (validation y214) + foreground fringe
  host.rect(0, 214, W, 26, C.road)
  for x = -20, 330, 26 do
    local px = x - G.cam % 26
    host.circle(px + 10, 226, 7, 0xC8A878); host.circle(px + 9, 224, 5, C.road)
    host.rect(px + 3, 231, 12, 2, 0xA8845C)
  end
  for x = 0, 316, 5 do host.rect(x, 234 + (x * 7) % 4, 2, 6, 0x35704A) end
end

local function house_mushroom(wx)
  if visible(wx, 70) then
    local fr = (muse_on() and MUSE_CONFIG.house == "seaside") and 2 or 1
    spr("house_mushroom", sx(wx) - 59, 88, fr)
  end
end
local function player_stall_sprite()
  return muse_on() and MUSE_CONFIG.stall.sprite or "stall_blue"
end
local function player_stall_sign()
  return muse_on() and MUSE_CONFIG.stall.sign or "YOUR STALL"
end
local function house_wide(wx)
  if visible(wx, 74) then spr("house_wide", sx(wx) - 61, 119) end
end
local function house_round(wx)
  if visible(wx, 54) then spr("house_round", sx(wx) - 40, 93) end
end
local function house_aframe(wx)
  if visible(wx, 59) then spr("house_aframe", sx(wx) - 44, 87) end
end
local function stall_draw(wx, sprite, who, label, slots)
  if not visible(wx, 70) then return end
  local x = sx(wx)
  -- validation layering: stall, villager upper body in screen,
  -- MP panel redrawn over lower body, 2 items on counter
  spr(sprite, x - 52, 82)  -- validation MP stall 104x118, feet 200
  -- seller only inside when stall is open/selling (Lin board
  -- finding): closed stall is empty, no duplicate character
  if who then draw_avatar(who, x, 166, 44, "idle", false, 1) end
  local panel_col = sprite == "stall_green" and 0x2EB872
    or sprite == "stall_purple" and 0x8A7AE8 or 0x3A7EC8
  host.rect(x - 24, 164, 48, 24, panel_col)
  host.rect(x - 24, 164, 48, 4, 0x6AB8E0)
  text_c(x, 172, "MP", C.white, 2)
  if slots then
    for i = 1, 2 do
      local cx = x + (i == 1 and -34 or 34)
      local s = slots[i]
      if s and s.id then
        item_icon(s.id, s.grade, cx, 168, 8)
        if G.grade_fx_t > 0 then
          local k = 1 - G.grade_fx_t / 2.6
          spr("sparkle", cx + 12, 142 + k * 22, 2)
        end
      elseif s and s.decor then
        spr("decor", cx - 32, 150, s.decor)
      else
        text_c(cx, 167, "+", C.ink, 2)
      end
      G.price_tag_y = 180  -- price band ends 198, dialogue 202+
      MOOD.paper(cx - 22, 180, 44, 18, true)
      text_c(cx, 183, s and s.price and tostring(s.price) or "+",
             0x4A3220, 2)
    end
  end
  local lw = math.max(68, #label * 6 + 18)
  if not G.bubble then pill(x - lw / 2, 60, lw, label, C.ink) end
end
local SEED_GOODS = {{id="pumpkin", grade=2, price=20},
                    {id="carrot", grade=2, price=20}}
local function decor_goods()
  local rot = decor_rotation()
  return {{decor=rot[1].frame, price=furn_price(rot[1])},
          {decor=rot[2].frame, price=furn_price(rot[2])}}
end
local function tree_draw(wx, fruit)
  if not visible(wx, 66) then return end
  spr("tree_peach", sx(wx) - 48, 76, 1 + math.floor(G.t / 0.9) % 2)
  if not fruit then pill(sx(wx) - 26, 70, 52, "...", C.ink) end
end
local function camphor_draw(wx)
  if not visible(wx, 66) then return end
  spr("tree_peach", sx(wx) - 48, 76, 3 + math.floor(G.t / 1.1) % 2)
end
local function plot_xy(i)
  -- single row of 12 plots (Lin 2026-12-27): unambiguous bubbles/taps
  return X_FARM + (i - 1) * 38, 202
end
local CROP_SPR = {pumpkin="crop_pumpkin", carrot="crop_carrot",
                  strawberry="crop_berry"}
local function farm_draw()
  for i = 1, 12 do
    local wx, fy = plot_xy(i)
    if visible(wx, 40) then
      local x = sx(wx); local pl = G.plots[i]
      spr("soil", x - 17, fy - 14, pl.watered and 2 or 1)
      if pl.crop then
        local bounce = pl.stage >= 2 and math.abs(math.sin(G.t * 3 + i)) * 2 or 0
        spr(CROP_SPR[pl.crop], x - 17, fy - 32 - bounce, pl.stage + 1)
        if pl.watered and pl.stage < 2 then
          host.circle(x - 8, fy - 30, 2, 0xA8E2F0)
          host.circle(x + 7, fy - 34, 2, 0xA8E2F0)
        end
      end
    end
  end
  if visible(X_FARM + 209, 60) and not G.bubble then pill(sx(X_FARM + 209) - 34, 112, 68, "FARM", C.ink) end
end
local function lake_draw()
  if not visible(X_LAKE + 80, 190) then return end
  local x = sx(X_LAKE)
  local fr = 1 + math.floor(G.t / 0.7) % 2
  for tx = x - 24, x + 300, 64 do
    spr("water_tile", tx, 150, fr); spr("water_tile", tx, 186, 3 - fr)
    spr("water_tile", tx, 222, fr)
  end
  spr("dock", x - 16, 138)
  if not G.bubble then pill(x + 128, 116, 68, "LAKE", C.ink) end
end
local function bunny_draw()
  if not G.bunny then return end
  local wx, fy = plot_xy(G.bunny.plot)
  if not visible(wx, 50) then return end
  local x = sx(wx) + 8
  spr("bunny", x - 21, fy - 56, 1 + math.floor(G.t * 4) % 2)
  item_icon(G.plots[G.bunny.plot].crop or "pumpkin", nil, x, fy - 6, 8)
  if math.floor(G.t * 2) % 2 == 0 then text_c(x + 30, fy - 44, "NOM", C.ink, 1) end
end
local function foreground()
  for k = 0, 5 do
    local x = ((k * 68 - G.cam * 1.5) % 544) - 70
    spr("grass_fg", x, 212, 1 + (k + math.floor(G.t / 0.5)) % 3)
  end
  for k = 1, 8 do
    local x = (k * 47 + G.t * 14) % 340 - 10
    local y = 40 + (k * 31 + G.t * 9) % 130
    host.circle(x, y, 3, 0xFBC9D8)
  end
end
local function hud()
  -- Expert visual: street HUD max 3 pills (coins+clock /
  -- bucket+mood / rating+open-or-auto). NEXT PERK lives in the
  -- listing panel, not on the street crowding the hero.
  G.hud_pills = 3; G.perk_on_street = false
  pill(8, 8, 112, "", C.ink)
  spr("coin", 13, 7, 1 + math.floor(G.t * 6) % 4)
  host.text(40, 11, tostring(G.coins), C.ink, 2)
  host.text(88, 14, string.format("%02d:00", G.hour), C.muted, 1)
  pill(128, 8, 80, "", C.ink)
  host.circle(140, 17, 5, C.water); host.circle(138, 15, 2, C.white)
  host.text(150, 14, G.bucket .. "/" .. can_cap()
    .. " " .. MOOD.mood_face(), C.ink2, 1)
  for i = 1, G.can_tier do host.circle(128 + i * 7, 24, 2, C.blueD) end
  pill(216, 8, 96, "", C.ink)
  spr("sparkle", 220, 9, 1)
  host.text(242, 11, string.format("%.1f", G.rating), C.ink, 2)
  host.text(280, 14, G.auto and "AUTO"
    or G.market_open and "OPEN" or "SHUT",
    G.auto and C.blueD or G.market_open and 0x35704A or C.red, 1)
  if G.say_t > 0 and G.screen == "world" then
    local w = math.max(84, #G.say * 6 + 24)
    local cx = clamp(sx(G.px), w / 2 + 4, W - w / 2 - 4)
    local bob = math.sin(G.t * 3) * 2
    rrect(cx - w / 2, 116 + bob, w, 24, 11, C.cream)
    capsule(cx - w / 2 + 8, 109 + bob, math.floor(w * 0.4), 5, 0xFFF3D8)
    text_c(cx, 115 + bob, G.say, C.ink, 1)
    host.circle(cx - 8, 134 + bob, 4, C.cream)
    host.circle(cx - 14, 140 + bob, 3, C.cream)
  end
  if G.auto and G.gift_pending and G.screen == "world" then
    btn(8, 150, 84, 40, C.pink,
      "GIFT? " .. G.gift_pending.price, C.white, 1) -- hit 88x44
  end
  if G.auto and G.screen == "world" then
    btn(248, 150, 64, 40, C.orange, "PLAN", C.ink, 1) -- hit 68x44
  end
  -- direction hints: waiting customer / bunny offscreen is
  -- never silent (eval: silent customer loss far away)
  G.hint = nil
  if G.screen == "world" and not G.auto then
    local hx, label = nil, nil
    if G.cust and G.cust.state == "wait" then
      hx, label = G.cust.x, "CUSTOMER"
    elseif G.bunny then
      hx, label = plot_xy(G.bunny.plot), "BUNNY"
    elseif G.request and G.request.state == "waiting"
        and MOOD.request_has() then
      hx, label = G.request.x, "SELL"
    elseif G.stall_hint_t > 0 and G.px < X_STALL - 90 then
      hx, label = X_STALL, "STALL"
    end
    if hx then
      local sxv = sx(hx)
      if sxv < 20 then G.hint = "< " .. label
      elseif sxv > 300 then G.hint = label .. " >" end
      if G.hint then
        pill(sxv < 20 and 6 or 226, 148, 88, G.hint, C.ink2, 0xF3E2BC)
      end
    end
  end
  if G.toast_t > 0 then
    -- validation dialogue: full-width cream box, pink FARM tag
    rrect(8, 202, 304, 34, 10, C.ink)
    rrect(10, 204, 300, 30, 10, C.cream)
    rrect(16, 196, 60, 16, 7, C.ink)
    rrect(18, 198, 56, 14, 6, 0xE86A8A)
    text_c(46, 201, "FARM", C.white, 1)
    host.text(22, 216, G.toast, C.ink, 1)
  end
end

-- ---------- interactions ----------
local function nearest_plot()
  local best, bd = nil, 34
  for i = 1, 12 do
    local wx = plot_xy(i)
    local d = math.abs(wx - G.px)
    if d < bd then bd = d; best = i end
  end
  return best
end
local function current_bubble()
  if G.auto or G.screen ~= "world" then return nil end
  if G.cust and G.cust.state == "wait" and math.abs(G.px - X_STALL) < 90 then
    return {label="IS THIS AVAILABLE?", act="haggle", wide=true}
  end
  if G.request and math.abs(G.px - G.request.x) < 70
      and (G.request.state == "waiting" or G.px < 250) then
    local r = G.request
    if r.state == "ask" then
      -- dual bubbles at home: sell request + COOK stays reachable
      return {label=(MOOD.request_has() and "SELL " or "WANT ")
        .. r.price, act="request",
        label2="COOK", act2="cook"}
    end
    return {label=(MOOD.request_has() and "SELL " or "WANT ")
      .. ITEMS[r.item].name .. " " .. r.price,
      act="request", wide=true}
  end
  if G.bunny then
    local wx = plot_xy(G.bunny.plot)
    if math.abs(wx - G.px) < 60 then return {label="", act="bonk", hammer=true} end
  end
  local pi = nearest_plot()
  if pi then
    local pl = G.plots[pi]
    if not pl.crop then return {label="PLANT", act="plant", plot=pi} end
    if pl.stage >= 2 then return {label="PICK", act="pick", plot=pi} end
    if not pl.watered then return {label="WATER", act="water", plot=pi} end
    return nil
  end
  if G.px < 78 then  -- message board left of cottage door
    return {label="BOARD", act="board"}
  end
  if math.abs(G.px - (X_HOUSE + 20)) < 70 then
    return {label="HOME", act="home", label2="COOK", act2="cook"}
  end
  if math.abs(G.px - X_TREE) < 50 then return {label="SHAKE", act="shake"} end
  if math.abs(G.px - X_STALL) < 56 then
    return {label="LIST", act="list", label2="ORDERS", act2="orders"}
  end
  if math.abs(G.px - X_SEED) < 56 then
    return {label="SEEDS", act="seeds", label2="TOOLS", act2="tools"}
  end
  if math.abs(G.px - X_DECOR) < 56 then
    return {label="DECOR", act="decor", label2="CHAT", act2="chat"}
  end
  if math.abs(G.px - X_SNACK) < 34 then
    if G.request and G.request.item == "banana"
        and not MOOD.request_has() then
      -- source the requested banana at the market cart
      return {label="BANANA 40", act="buybanana",
              label2="SNACK 15", act2="snack"}
    end
    return {label="DRINK 10", act="drink",
            label2="SNACK 15", act2="snack"}
  end
  if math.abs(G.px - X_VHOUSE) < 56 then
    return {label="GIFT", act="gift", label2="CHAT", act2="chat"}
  end
  if math.abs(G.px - (X_LAKE + 30)) < 70 then
    return {label="FISH", act="fish", label2="WATER", act2="fetch"}
  end
  return nil
end

local function do_plant(pi, forced)
  local order = {}
  if forced then order = {forced}
  else
    -- autopilot: plant what today's orders want, else rotate crops
    ensure_orders()
    for _, o in ipairs(G.orders) do
      if not o.done and CROP_INFO[o.id] then order[#order + 1] = o.id end
    end
    order[#order + 1] = CROPS[(pi - 1) % 3 + 1]
    for _, id in ipairs(CROPS) do order[#order + 1] = id end
  end
  for _, id in ipairs(order) do
    if G.seeds[id] > 0 then
      G.seeds[id] = G.seeds[id] - 1
      G.plots[pi] = {crop=id, stage=0, timer=0, watered=false, care=0}
      set_anim("plant", 1.2); host.tone(660, 70)
      toast("PLANTED " .. ITEMS[id].name); save(); return
    end
  end
  toast("NO SEEDS - BUY AT MARKET")
end
local function do_water(pi)
  if G.bucket <= 0 then toast("BUCKET EMPTY - LAKE!"); return end
  G.bucket = G.bucket - 1
  local targets = {pi}
  if G.can_tier >= 3 then  -- sprinkler: single-row neighbours +-1,+-2
    for _, d in ipairs({-2, -1, 1, 2}) do
      if pi + d >= 1 and pi + d <= 12 then targets[#targets + 1] = pi + d end
    end
  end
  local n = 0
  for _, i in ipairs(targets) do
    local pl = G.plots[i]
    if pl.crop and not pl.watered then
      pl.watered = true; pl.care = pl.care + 1; n = n + 1
    end
  end
  if n == 0 then  -- target itself (autopilot wet-plot mistake path)
    G.plots[pi].watered = true
    G.plots[pi].care = G.plots[pi].care + 1; n = 1
  end
  G.tool_fx = {kind="water", t=0.9, plot=pi}; set_anim("water", 0.9)
  if G.can_tier >= 3 and n > 1 then toast("SPRINKLER x" .. n .. "!") end
  host.tone(520, 80); save()
  return n
end
local function do_pick(pi)
  local pl = G.plots[pi]
  local g = roll_grade(pl.care)
  add_inv(pl.crop, g, 1)
  toast(GRADE_CH[g] .. " " .. ITEMS[pl.crop].name .. "!")
  if G.first_coin then toast("LIST IT AT MP STALL >") end
  set_anim("pick", 1.4); host.tone(880, 90)
  burst(sx(plot_xy(pi)), 150, g == 3 and 1 or 2, 5)
  G.plots[pi] = {crop=nil, stage=0, timer=0, watered=false, care=0}
  if G.bunny and G.bunny.plot == pi then G.bunny = nil end
  save()
end
local function do_shake()
  if G.tree_t > 0 then toast("NO PEACHES YET"); return end
  G.tree_t = 180
  local g = roll_grade(1)
  add_inv("peach", g, 2)
  set_anim("shake", 1.0)
  toast("2 " .. GRADE_CH[g] .. " PEACHES!"); host.tone(760, 90); save()
end
local function do_bonk()
  set_anim("bonk", 0.7); toast("BUNNY SHOOED!"); host.tone(300, 120)
  burst(sx(G.px) + 24, 140, 1, 5)
  if host.rand(3) == 1 then add_inv("carrot", 2, 1); toast("DROPPED A CARROT!") end
  G.bunny = nil; G.bunny_t = 120 + host.rand(60); save()
end

-- ---------- selling ----------
local function stall_has_items()
  for i = 1, 2 do if G.stall[i].id then return true end end
  return false
end
local function slot_attract(pers, sl)
  -- demand elasticity: price vs suggested, grade/personality match
  if not sl or not sl.id then return 0 end
  local mul = sl.mul or 1
  local a = 1 / (mul ^ 1.5)
  local name = PERS[pers]
  if name == "COLLECTOR" then a = a * ({0.5, 1, 1.7})[sl.grade]
  elseif name == "BARGAIN" then a = a * ({1.7, 1, 0.55})[sl.grade]
  elseif name == "FOODIE" then
    a = a * ({0.8, 1, 1.25})[sl.grade]
    if sl.id == "pie" or sl.id == "soup" or sl.id == "jam"
        or sl.id == "stew" then a = a * 1.5 end
  elseif name == "PROUD" then a = a * ({0.7, 1, 1.35})[sl.grade] end
  return a
end
local function demand_factor()
  local best = 0
  for pers = 1, 4 do
    for i = 1, 2 do best = math.max(best, slot_attract(pers, G.stall[i])) end
  end
  return best
end
local function cust_interval()
  -- manual: rating perk speeds customers, high prices slow them;
  -- autopilot: much slower cadence (lazy, low skill)
  local base = 15 + host.rand(10)
  local d = math.max(0.25, demand_factor())
  local iv = base / d / perk_spawn_mul()
  if G.auto then iv = iv * (1.7 + laziness() * 0.6) end
  return iv
end
local function spawn_customer()
  if not stall_has_items() then return end
  local pers = G.first_coin and 2 or host.rand(4)  -- FOODIE first
  local w1 = slot_attract(pers, G.stall[1])
  local w2 = slot_attract(pers, G.stall[2])
  local slot
  if w1 <= 0 then slot = 2
  elseif w2 <= 0 then slot = 1
  else slot = host.rand(100) <= w1 / (w1 + w2) * 100 and 1 or 2 end
  G.cust = {x=X_STALL + (G.first_coin and 120 or 190),
            state="walk", slot=slot, pers=pers,
            who=({"ana", "girl", "mapupu"})[host.rand(3)],
            wait=G.first_coin and 60 or 25,
            auto_t=4 + laziness() * 8}
end
local function start_haggle()
  local s = G.stall[G.cust.slot]
  local will = 70 - ((s.mul or 1) - 1) * 45
  local name = PERS[G.cust.pers]
  if (name == "COLLECTOR" and s.grade == 3)
      or (name == "BARGAIN" and s.grade == 1) then will = will + 12
  elseif (name == "COLLECTOR" and s.grade == 1)
      or (name == "BARGAIN" and s.grade == 3) then will = will - 15 end
  will = clamp(math.floor(will + 0.5), 35, 90)
  G.hag = {price=s.price, base=s.price, will=will, will_disp=will,
           moves=0, used={0,0,0,0}, flash=0, msg=""}
  G.screen = "haggle"
end
local HAG_FX = {  -- [pers][button] = {price%, will}
  COLLECTOR={{25,-5},{5,10},{15,-35},{-10,-10}},
  FOODIE={{10,15},{5,20},{10,-30},{-10,5}},
  BARGAIN={{5,-25},{0,-5},{10,-45},{-15,30}},
  PROUD={{5,0},{5,25},{15,-50},{-10,-15}},
}
local HAG_BTNS = {"STORY", "SWEET", "PUSH", "DISCOUNT"}
local HAG_DIM = {1, 0.5, 0.25, 0.1}  -- diminishing per repeat
local function haggle_move(b)
  if G.hag.moves >= 4 then  -- hard cap: no infinite exploit
    toast("SETTLE NOW!"); host.tone(300, 90); return
  end
  local fx = HAG_FX[PERS[G.cust.pers]][b]
  G.hag.used = G.hag.used or {0, 0, 0, 0}
  G.hag.used[b] = G.hag.used[b] + 1
  local dim = HAG_DIM[math.min(G.hag.used[b], 4)]
  local pct = fx[1] * dim
  local cap = math.floor(G.hag.base * 1.6)  -- price cap +60%
  local floor_p = math.max(5, math.ceil(G.hag.base * 0.5))
  G.hag.price = clamp(math.floor(G.hag.price * (100 + pct) / 100 + 0.5),
                      floor_p, cap)
  local dw = fx[2] > 0 and fx[2] * dim or fx[2]  -- risk stays full
  G.hag.will = clamp(G.hag.will + dw, 0, 100)
  G.hag.moves = G.hag.moves + 1
  host.tone(fx[2] >= 0 and 760 or 300, 80)
  G.hag.flash = 0.9
  G.hag.msg = fx[2] >= 10 and "LOVES IT!" or fx[2] >= 0 and "OK!" or "OUCH..."
  burst(52, 86, fx[2] >= 10 and 3 or 2, 5)
  if G.hag.will <= 0 then
    toast("CUSTOMER WALKED AWAY"); G.cust = nil; G.screen = "world"
    G.cust_t = cust_interval()
  end
end
local function settle()
  local price = G.hag.price
  local pay = math.ceil(price / 50) * 50
  if pay == price then pay = price + 50 end
  if pay - price < 50 and host.rand(3) == 1 then pay = pay + 50 end
  G.chg = {price=price, pay=pay, due=pay - price, given=0,
           errors=0, t=20, will=G.hag.will, base=G.hag.base,
           phase="play",
           fly=nil, given_coins={}, stars=0, done_t=0}
  G.screen = "change"
end
local function finish_sale(stars)
  local s = G.stall[G.cust.slot]
  local tip = (not G.auto) and math.floor(G.chg.price * perk_tip()) or 0
  G.coins = G.coins + G.chg.price + tip
  G.stall[G.cust.slot] = {}
  if not G.auto then
    G.rating = (G.rating * G.sales + stars) / (G.sales + 1)
    G.sales = G.sales + 1
    toast(string.format("SOLD! +%d%s %d STARS", G.chg.price,
      tip > 0 and ("+" .. tip .. " TIP") or "", stars))
  else
    toast("AUTO SOLD +" .. G.chg.price)
    if G.plan_stats then
      G.plan_stats.earned = G.plan_stats.earned + G.chg.price
      G.plan_stats.sold = G.plan_stats.sold + 1
      G.plan_stats.list_value = G.plan_stats.list_value + s.price
    end
  end
  if G.first_coin then
    G.first_coin = false; host.kv_set("mf_first", "0")
    -- cooking/fishing guidance only AFTER first sale (Expert)
    muse_say("NOW TRY COOK + FISH!")
  end
  host.tone(980, 120)
  for i = 1, 5 do spawn_fx("coin", 150 + i * 8, 150, 21, 16) end
  burst(160, 110, 1, 6)
  G.cust = nil; G.cust_t = cust_interval(); G.screen = "world"
  save()
end
local function change_coin(v)
  if G.chg.given + v > G.chg.due then
    G.chg.errors = G.chg.errors + 1; host.tone(240, 120); return
  end
  G.chg.given = G.chg.given + v; host.tone(880, 60)
  G.chg.given_coins[#G.chg.given_coins + 1] = v
  G.chg.fly = {v=v, t=0}
  if G.chg.given == G.chg.due then
    local stars = 2
    if G.chg.will >= 85 then stars = stars + 1 end
    if G.chg.errors == 0 and G.chg.t > 12 then stars = stars + 1 end
    if G.chg.base and G.chg.price >= G.chg.base * 1.2 then
      stars = stars + 1
    end
    if G.chg.errors >= 2 then stars = stars - 1 end
    G.chg.stars = clamp(stars, 1, 5)
    G.chg.phase = "done"; G.chg.done_t = 2.0
    burst(128, 104, 3, 6); burst(128, 84, 1, 5)
  end
end

-- ---------- cooking ----------
local function start_cook()
  G.cook = {picked={}, phase="pick", needle=0, dir=1, t=0}
  G.screen = "cook"
end
local function cook_result()
  local p = G.cook.picked
  local out, recipe_i = "dubious", nil
  for i, r in ipairs(RECIPES) do
    local has_a, has_b = false, false
    for _, id in ipairs(p) do
      if id == r.a then has_a = true end
      if id == r.b then has_b = true end
    end
    if has_a and has_b then out = r.out; recipe_i = i; break end
  end
  local pos = G.cook.needle  -- 0..100, green 44..58
  local crit = pos >= 44 and pos <= 58
  local grade = crit and 3 or (pos >= 32 and pos <= 70) and 2 or 1
  if out == "dubious" then grade = 1 end
  for _, id in ipairs(p) do take_inv(id) end
  add_inv(out, grade, 1)
  local is_new = recipe_i and not G.recipes[recipe_i]
  if is_new then
    G.recipes[recipe_i] = true
    toast("NEW RECIPE: " .. ITEMS[out].name .. "!")
  else
    toast((crit and "CRIT! " or "") .. GRADE_CH[grade] .. " " .. ITEMS[out].name)
  end
  host.tone(crit and 1180 or 660, 140)
  burst(160, 70, crit and 1 or 2, crit and 7 or 4)
  G.cook.phase = "result"; G.cook.t = 2.2
  G.cook.out, G.cook.grade, G.cook.crit = out, grade, crit
  G.cook.newr = is_new or false
  save()
end

local function finish_cook()
  G.cook = nil; G.screen = "world"
end


-- Muse schedule: current entry by real-clock hour (G.hour is
-- host.clock when synced, game-time fallback otherwise).
local function sched_entry()
  if G.plan_active and G.plan then
    for _, e in ipairs(G.plan.schedule) do
      if G.hour >= e.from and G.hour < e.to then return e end
    end
    return nil
  end
  if not muse_on() then return nil end
  for _, e in ipairs(MUSE_CONFIG.schedule) do
    if G.hour >= e.from and G.hour < e.to then return e end
  end
  return nil
end
local function place_x(place)
  local t = {house=X_HOUSE + 20, farm=X_FARM + 209, tree=X_TREE,
             stall=X_STALL, seeds=X_SEED, decor=X_DECOR,
             village=X_VHOUSE - 60, lake=X_LAKE + 30}
  return t[place] or X_STALL
end


-- ---------- Muse daily plan + report card (Lin 2026-12-31) ----------
-- Device-initiated ONLY while the machine is on: the fixed
-- avatar_today command is sent on app open / AUTO entry /
-- morning while on; Muse responds with plan codes. No server
-- push while off, no offline plan or earnings. If the device
-- was off in the morning, the plan is requested on next open
-- that day. No response/timeout -> local fallback planner
-- below, same plan shape, so a Muse response simply replaces it.
-- Firmware trigger/state-report calls are NOT whitelisted yet
-- (validator rejects unknown/dynamic host access), so this
-- adapter returns nil today: fallback plan, snapshot prepared
-- in G.snapshot, game never blocks. When firmware ships
-- host.muse / host.muse_result / host.state_report, wire them
-- here only; plan shape and sanitize below stay unchanged.
local function ext_host(name) return nil end
local function orders_done_n()
  local n = 0
  for _, o in ipairs(G.orders) do if o.done then n = n + 1 end end
  return n
end
local function state_snapshot(reason)
  ensure_orders()
  local plots, inv, stall, orders = {}, {}, {}, {}
  for i = 1, 12 do
    local pl = G.plots[i]
    plots[i] = {crop=pl.crop or "", stage=pl.stage, grade=0,
                watered=pl.watered and 1 or 0}
  end
  for _, id in ipairs(ITEM_ORDER) do
    for g = 1, 3 do
      if G.inv[id][g] > 0 and #inv < 16 then
        inv[#inv + 1] = {item=id, grade=g, n=G.inv[id][g]}
      end
    end
  end
  for i = 1, 2 do
    local sl = G.stall[i]
    stall[i] = sl.id and {item=sl.id, grade=sl.grade, price=sl.price}
      or {item="", grade=0, price=0}
  end
  for i, o in ipairs(G.orders) do
    orders[i] = {villager=o.who, item=o.id, grade=o.grade,
                 n=o.qty, reward=o.reward, done=o.done and 1 or 0}
  end
  local furn = {}
  for _, id in ipairs(G.room.wall) do if id ~= "" then furn[#furn+1]=id end end
  for _, id in ipairs(G.room.floor_slots) do if id ~= "" then furn[#furn+1]=id end end
  return {
    schema=1, reason=reason or "auto", day=day_number(), hour=G.hour,
    mode=G.auto and "auto" or G.screen, coins=G.coins,
    rating_x10=math.floor(G.rating * 10 + 0.5),
    weather=0, season=0, plots=plots, inventory=inv, stall=stall,
    orders=orders, tools={can=G.can_tier, rod=G.rod_tier,
      water=G.bucket, capacity=can_cap()},
    room={stars=room_rating(), furniture=furn},
    muse_config=muse_on() and 1 or 0,
    mood=math.floor(G.mood),
    spend={today=G.spend_today, cap=MOOD.spend_cap(),
      reserve=MOOD.savings_reserve(), log=G.spend_log},
    gift={frame=G.gift_frame, who=G.gift_who, n=G.gift_n},
    first_coin=G.first_coin and 1 or 0,
    request=G.request and {who=G.request.who,
      item=G.request.item, price=G.request.price,
      day=G.request.day, state=G.request.state,
      have=MOOD.request_has() and 1 or 0}
      or {who="", item="", price=0, day=0, state="", have=0},
    player_id=MOOD.player_id(), friendship=G.friend,
    board_choice="", board_choice_day=0,  -- deprecated 0.15.1
    plan_board_choice="",  -- deprecated: strategy via Muse plan
    plan_source=(G.plan and G.plan.source) or "",
    fish_species=G.fish_species,
    summary=G.report and {day=G.report.day or 0,
      earned=G.report.earned, sold=G.report.sold,
      orders=G.report.orders, drops=G.report.drops,
      breaks=G.report.breaks, mistakes=G.report.mistakes,
      manual_est=G.report.manual_est, extra=G.report.extra,
      source=G.report.source, line=G.report.line,
      new=G.board_new and 1 or 0, choice="",
      choice_day=0}  -- choice deprecated 0.15.1
      or {day=0, earned=0, sold=0, orders=0, drops=0, breaks=0,
          mistakes=0, manual_est=0, extra=0, source="none",
          line="", new=0, choice="", choice_day=0},
  }
end
local function report_state(reason)
  G.snapshot = state_snapshot(reason)
  local fn = ext_host("state_report")
  if fn then fn(G.snapshot) end  -- guarded: absent on old firmware
  return G.snapshot
end
-- Stretch joke goals: Muse batch-generates these in the daily
-- pack / avatar_today response (stretch_goals list); game picks
-- one per day, crosses it out after half a day. Local fallback
-- batch until firmware trigger ships. Never counted as failure.
local STRETCH_FALLBACK = {
  "EARN 1,000,000 COINS", "BECOME MAYOR BY LUNCH",
  "TEACH BUNNY TO WATER CROPS", "SELL THE MOON A PUMPKIN",
  "NAP SO WELL IT COUNTS AS WORK", "WIN MARKET, THEN THE WORLD",
  "GROW A PUMPKIN BIG AS HOUSE",
}
local function pick_stretch(list, day)
  if not list or #list == 0 then list = STRETCH_FALLBACK end
  return list[day % #list + 1]
end
local function fallback_plan(snap)
  -- Same codes a Muse avatar_today response returns:
  -- schedule {from,to,place,action,say} + goals + pricing intent.
  local ripe, dry, empty, inv_n = 0, 0, 0, 0
  for _, pl in ipairs(snap.plots) do
    if pl.crop ~= "" and pl.stage >= 2 then ripe = ripe + 1
    elseif pl.crop ~= "" and pl.watered == 0 then dry = dry + 1
    elseif pl.crop == "" then empty = empty + 1 end
  end
  local focus_item, focus_grade = "", 0
  for _, e in ipairs(snap.inventory) do
    inv_n = inv_n + e.n
    if e.grade > focus_grade then focus_item, focus_grade = e.item, e.grade end
  end
  local open_order = nil
  for _, o in ipairs(snap.orders) do
    if o.done == 0 then open_order = o; break end
  end
  local goals, headline = {}, ""
  if ripe > 0 then
    goals[#goals + 1] = "PICK " .. ripe .. " RIPE CROPS"
    headline = "HARVEST FIRST!"
  end
  if open_order then
    goals[#goals + 1] = "ORDER: " .. open_order.n .. " "
      .. GRADE_CH[open_order.grade] .. " "
      .. ITEMS[open_order.item].name
    if focus_item == "" then focus_item = open_order.item end
    if headline == "" then headline = "ORDER DAY!" end
  end
  if inv_n > 0 or snap.stall[1].item ~= "" or snap.stall[2].item ~= "" then
    goals[#goals + 1] = "SELL AT THE MP STALL"
    if headline == "" then headline = "MARKET DAY!" end
  end
  local next_can = CAN_PRICE[G.can_tier]
  if next_can and G.coins < next_can then
    goals[#goals + 1] = "SAVE " .. next_can .. " FOR "
      .. CAN[G.can_tier + 1].name
  elseif dry > 0 then
    goals[#goals + 1] = "WATER " .. dry .. " DRY PLOTS"
  elseif empty > 0 then
    goals[#goals + 1] = "PLANT THE EMPTY ROW"
  end
  if #goals == 0 then goals[1] = "FISH + GREET NEIGHBORS" end
  while #goals > 3 do table.remove(goals) end
  if headline == "" then headline = "EASY DAY!" end
  -- pricing intent stays inside the manual 0.5x..2.0x band:
  -- A goods premium, C goods move fast, Muse never sets rules
  local mul = focus_grade >= 3 and 1.10
    or focus_grade == 1 and 0.90 or 1.0
  return {
    day=snap.day, source="fallback", headline=headline,
    stretch_goals=STRETCH_FALLBACK,
    stretch=pick_stretch(STRETCH_FALLBACK, snap.day),
    say=headline, goals=goals, focus_item=focus_item,
    spend_cap=math.min(math.floor(G.coins * 0.10), 60),
    pricing={item=focus_item, grade=focus_grade, mul=mul},
    schedule={
      {from=6,  to=11, place="farm",    action="farm",  say="PLAN: FARM!"},
      {from=11, to=15, place="stall",   action="sell",  say="PLAN: SELL!"},
      {from=15, to=18, place="village", action="greet", say="PLAN: VISIT!"},
      {from=18, to=21, place="lake",    action="fish",  say="PLAN: FISH!"},
      {from=21, to=24, place="house",   action="sleep", say="PLAN DONE."},
      {from=0,  to=6,  place="house",   action="sleep", say="ZZZ..."},
    },
  }
end
local PLAN_PLACES = {house=1, farm=1, tree=1, stall=1, seeds=1,
  decor=1, village=1, lake=1}
local PLAN_ACTIONS = {farm=1, list=1, sell=1, fish=1, greet=1,
  stroll=1, sleep=1, cook=1, shake=1}
local function sanitize_plan(r, snap)
  -- Core validates too; game re-checks codes before executing.
  if type(r) ~= "table" or type(r.schedule) ~= "table" then return nil end
  local sched = {}
  for _, e in ipairs(r.schedule) do
    if type(e) == "table" and PLAN_PLACES[e.place]
        and PLAN_ACTIONS[e.action]
        and type(e.from) == "number" and type(e.to) == "number" then
      sched[#sched + 1] = {from=clamp(math.floor(e.from), 0, 23),
        to=clamp(math.floor(e.to), 1, 24), place=e.place,
        action=e.action,
        say=type(e.say) == "string" and string.sub(e.say, 1, 24) or ""}
    end
    if #sched >= 6 then break end
  end
  if #sched == 0 then return nil end
  local goals = {}
  if type(r.goals) == "table" then
    for _, g in ipairs(r.goals) do
      if type(g) == "string" then
        goals[#goals + 1] = string.sub(g, 1, 30)
      end
      if #goals >= 3 then break end
    end
  end
  local pricing = {item="", grade=0, mul=1}
  if type(r.pricing) == "table" and ITEMS[r.pricing.item or ""] then
    pricing = {item=r.pricing.item,
      grade=clamp(math.floor(r.pricing.grade or 0), 0, 3),
      mul=clamp(r.pricing.mul or 1, 0.5, 2.0)}
  end
  local stretch = {}
  if type(r.stretch_goals) == "table" then
    for _, g in ipairs(r.stretch_goals) do
      if type(g) == "string" and g ~= "" then
        stretch[#stretch + 1] = string.sub(g, 1, 30)
      end
      if #stretch >= 7 then break end
    end
  end
  if #stretch == 0 then stretch = STRETCH_FALLBACK end
  return {day=snap.day, source="muse",
    stretch_goals=stretch, stretch=pick_stretch(stretch, snap.day),
    headline=type(r.headline) == "string"
      and string.sub(r.headline, 1, 24) or "MUSE PLAN!",
    say=type(r.say) == "string" and string.sub(r.say, 1, 24) or "",
    goals=goals, focus_item=pricing.item, pricing=pricing,
    spend_cap=clamp(math.floor(r.spend_cap
      or math.min(math.floor(G.coins * 0.10), 60)), 0, 60),
    -- AUTO strategy comes from Muse's daily plan only
    price_mul_all=type(r.price_mul_all) == "number"
      and clamp(r.price_mul_all, 0.5, 2.0) or nil,
    break_mul=type(r.break_mul) == "number"
      and clamp(r.break_mul, 0.5, 2.0) or nil,
    gift_goal=type(r.gift_goal) == "number"
      and clamp(math.floor(r.gift_goal), 0, 200) or nil,
    schedule=sched}
end
-- AUTO strategy: Muse daily avatar_today only (Lin 0.15.1).
-- No board decision buttons; fallback planner is labelled.
request_daily_plan = function(trigger)
  -- Device-initiated fixed command, only while on (this code
  -- only runs when the app is open). No offline push exists.
  local snap = report_state(trigger)
  if G.plan_day == snap.day and G.plan and G.plan_decided then
    return G.plan
  end
  -- not decided yet: refresh fallback from current state at
  -- AUTO entry (state may have changed since app open)
  if not (G.plan and G.plan.source == "muse"
      and G.plan_day == snap.day) then
    G.plan = fallback_plan(snap)
  end
  G.plan_day = snap.day
  G.plan_decided, G.plan_active = false, false
  if muse_on() and MUSE_CONFIG.plan then
    local clean = sanitize_plan(MUSE_CONFIG.plan, snap)
    if clean then G.plan = clean end
  end
  if G.plan_requested_day ~= snap.day then
    G.plan_requested_day = snap.day
    local fn = ext_host("muse")
    if fn then fn("avatar_today", snap) end  -- async; poll below
  end
  report_state(trigger)  -- snapshot carries plan_source
  return G.plan
end
local function poll_plan_response()
  if not G.plan or G.plan.source ~= "fallback" or G.plan_decided then
    return
  end
  local fn = ext_host("muse_result")
  if not fn then return end
  local r = fn("avatar_today")
  local clean = r and sanitize_plan(r, G.snapshot or state_snapshot("auto"))
  if clean then
    G.plan = clean
    report_state("auto")
    toast("MUSE SENT TODAY'S PLAN")
  end
end
local function start_auto_session()
  G.screen, G.auto = "world", true
  G.plan_stats = {earned=0, sold=0, list_value=0, drops=0,
    breaks0=G.lazy.breaks, mistakes0=G.lazy.mistakes,
    orders0=orders_done_n(), coins0=G.coins, t0=G.t}
  report_state("auto")
end
local function enter_auto(trigger)
  local was_auto = G.auto
  local plan = request_daily_plan(trigger or "auto")
  if G.plan_decided and plan.day == day_number() then
    start_auto_session()
  else
    G.plan_pending = true
    G.screen, G.auto = "plan", false
    -- Unattended AUTO must not halt all day on the approval card
    -- (eval FLAG 2026-12-31): morning card while AUTO was running
    -- times out to FREE auto (skip = no unapproved spend/build).
    -- Title entry has no timeout: user is present choosing.
    G.plan_card_t = (was_auto and trigger == "morning") and 45 or 0
  end
end
local function save_report()
  if not G.report then return end
  local r = G.report
  host.kv_set("mf_report", table.concat({r.day or 0, r.earned,
    r.sold, r.orders, r.drops, r.breaks, r.mistakes,
    r.manual_est, r.extra, r.source,
    string.gsub(r.line or "", "[|]", "/"), r.spend or 0,
    string.gsub(r.spend_log or "", "[|]", "/")}, "|"))
  host.kv_set("mf_report_new", G.board_new and "1" or "0")
end
load_report = function()
  local raw = host.kv_get("mf_report")
  G.board_new = host.kv_get("mf_report_new") == "1"
  if not raw then G.report = nil; return end
  local f = {}
  for v in string.gmatch(raw, "[^|]+") do f[#f + 1] = v end
  if #f < 11 then G.report = nil; return end
  G.report = {day=tonumber(f[1]) or 0, earned=tonumber(f[2]) or 0,
    sold=tonumber(f[3]) or 0, orders=tonumber(f[4]) or 0,
    drops=tonumber(f[5]) or 0, breaks=tonumber(f[6]) or 0,
    mistakes=tonumber(f[7]) or 0, manual_est=tonumber(f[8]) or 0,
    extra=tonumber(f[9]) or 0, source=f[10], line=f[11],
    spend=tonumber(f[12]) or 0, spend_log=f[13] or ""}
end
local function make_report()
  local st = G.plan_stats or {earned=0, sold=0, list_value=0,
    drops=0, breaks0=G.lazy.breaks, mistakes0=G.lazy.mistakes,
    orders0=orders_done_n(), coins0=G.coins, t0=G.t}
  local manual_est, extra = 0, 0
  if st.sold > 0 then
    -- AUTO got 85% of list, no haggle premium/tip/rating;
    -- manual counterfactual = list + ~15% haggle, labelled EST
    manual_est = math.floor(st.list_value * 1.15 + 0.5)
    extra = math.max(0, manual_est - st.earned)
  end
  local line = "LAZY, BUT IT WORKED."
  if st.earned >= 200 then line = "GREAT MARKET DAY!"
  elseif st.sold == 0 then line = "MOSTLY NAPS TODAY..."
  elseif st.drops > 0 then line = "SOME GRADES DROPPED." end
  if G.plan and G.plan.source == "muse" and G.plan.say ~= "" then
    line = G.plan.say
  end
  return {earned=st.earned, sold=st.sold, drops=st.drops,
    spend=st.spend or 0,
    spend_log=table.concat(st.spend_log or {}, ", "),
    orders=math.max(0, orders_done_n() - st.orders0),
    breaks=G.lazy.breaks - st.breaks0,
    mistakes=G.lazy.mistakes - st.mistakes0,
    manual_est=manual_est, extra=extra, line=line, day=day_number(),
    source=G.plan and G.plan.source or "fallback"}
end
-- Summary lives on the home message board (Lin 2026-12-31):
-- evening/end-of-AUTO only updates the board + toast, never a
-- forced card. Walk to the board by the cottage door, tap its
-- bubble to read, CLOSE returns to the street.
local function update_board()
  G.report = make_report()
  G.board_new = true
  save_report()
  toast("NOTE ON HOME BOARD")
  report_state("report")
end

-- ---------- autopilot (lazy, low skill, charming: Lin) ----------
local LAZY_BREAKS = {
  {kind="nap",   x=X_TREE,       say="FIVE MORE MINUTES..."},
  {kind="bench", x=1420,         say="SO COMFY..."},
  {kind="snack", x=X_FARM + 209,  say="SNACK BREAK!"},
  {kind="chat",  x=X_DECOR,      say="AND THEN I SAID..."},
  {kind="fish",  x=X_LAKE + 30,  say="JUST ONE MORE CAST"},
}
local function ai_speed()  -- manual 92; mood effect small
  local base = 40 - 16 * laziness()
  if G.mood < 30 then return base * 0.85 end
  if G.mood > 70 then return base * 1.10 end
  return base
end
local function ai_step(dt)
  local ai = G.ai
  local lazy = laziness()
  ai.wait = ai.wait - dt
  if G.cust and G.cust.state == "wait" then
    -- lazy auto-sell: slow to notice, 85% of list, no rating/orders
    G.cust.auto_t = (G.cust.auto_t or 8) - dt
    if G.cust.auto_t <= 0 then
      local s = G.stall[G.cust.slot]
      G.chg = {price=math.floor(s.price * 0.85), will=50}
      finish_sale(0)
    end
    return
  end
  -- frequent breaks: nap / bench / snack / chat / long fishing
  if G.lazy.t > 0 then
    local br = LAZY_BREAKS[G.lazy.breaks % #LAZY_BREAKS + 1]
    G.lazy.kind = br.kind
    local dx = br.x - G.px
    if math.abs(dx) > 14 then
      G.face = dx > 0 and 1 or -1
      G.px = G.px + G.face * ai_speed() * dt; G.moving = true
    else
      G.moving = false
      G.lazy.t = G.lazy.t - dt
      if math.floor(G.t * 2) % 6 == 0 then muse_say(br.say) end
      if br.kind == "fish" and G.lazy.t <= 0 and host.rand(3) == 1 then
        if host.rand(100) <= ROD[G.rod_tier].catch then
          MOOD.catch_fish(); save()
        else toast("FISH ESCAPED") end
      end
    end
    return
  end
  G.lazy.kind = ""
  if lazy > 0.05 then
    G.lazy.next = G.lazy.next - dt
    if G.lazy.next <= 0 then
      G.lazy.breaks = G.lazy.breaks + 1
      local break_mul = (G.plan_active and G.plan
        and G.plan.break_mul) or 1  -- Muse plan: rest strategy
      G.lazy.t = (7 + lazy * 9) * break_mul
      G.lazy.next = ((58 - 34 * lazy) + host.rand(30))
        * (G.mood < 30 and 0.7 or G.mood > 70 and 1.2 or 1)
        / break_mul
      local br = LAZY_BREAKS[G.lazy.breaks % #LAZY_BREAKS + 1]
      muse_say(br.say)
      return
    end
  end
  -- AUTO treats/gifts: character with appetites, inside the
  -- plan-approved budget + savings reserve guardrails
  if G.treat_next <= 0 and G.market_open then
    local gift_goal = G.plan_active and G.plan
      and G.plan.gift_goal
    if G.hour >= (gift_goal and 11 or 15) and G.hour < 18
        and G.gift_day ~= day_number()
        and G.coins > (gift_goal and 90 or 300) then
      ai.job = {x=X_VHOUSE, act="gift"}
      local dx = X_VHOUSE - G.px
      if math.abs(dx) > 14 then
        G.face = dx > 0 and 1 or -1
        G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      else
        G.moving = false; ai.wait = 2.5
        MOOD.buy_gift(MOOD.gifts[2], "ANA", true)  -- may pend for tap
        G.gift_day = day_number(); MOOD.save_mood()
        G.treat_next = 180
      end
      return
    elseif G.mood < 46 then
      local kind = G.mood < 35 and "snack" or "drink"
      local ok = MOOD.auto_can_spend(MOOD.treats[kind].price)
      if ok then
        ai.job = {x=X_SNACK, act="treat", kind=kind}
        local dx = X_SNACK - G.px
        if math.abs(dx) > 14 then
          G.face = dx > 0 and 1 or -1
          G.px = G.px + G.face * ai_speed() * dt; G.moving = true
        else
          G.moving = false; ai.wait = 2.5
          MOOD.buy_treat(kind, true); G.treat_next = 180
        end
        return
      else
        muse_say(MOOD.savings_reserve() > 0
          and "SAVING... NO TREAT" or "TREAT BUDGET DONE")
        G.treat_next = 180
      end
    end
  end
  -- Muse schedule first: go to the scheduled place and do the
  -- scheduled action; farm/sell still use the priority brain
  -- below once there. No entry -> default autopilot.
  local entry = sched_entry()
  if entry then
    local key = entry.from .. ":" .. entry.action
    if G.sched_key ~= key then
      G.sched_key = key; muse_say(entry.say)
    end
  end
  if ai.wait > 0 then return end
  if entry then
    local tx = place_x(entry.place)
    if entry.action == "sleep" or entry.action == "greet"
       or entry.action == "stroll" then
      ai.job = {x=tx, act=entry.action, say=entry.say}
      local dx = tx - G.px
      if math.abs(dx) > 14 then
        G.face = dx > 0 and 1 or -1
        G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      else
        G.moving = false; ai.wait = 5 + lazy * 5
        if entry.action == "greet" then
          local lines = MUSE_CONFIG.dialogue.idle
          if lines and #lines > 0 then
            muse_say(lines[host.rand(#lines)])
          end
        end
      end
      return
    end
    if math.abs(tx - G.px) > 220 and entry.action ~= "farm"
       and entry.action ~= "sell" then
      ai.job = {x=tx, act="goto"}
      G.face = tx > G.px and 1 or -1
      G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      return
    end
    if entry.action == "fish" and math.abs(tx - G.px) <= 90 then
      ai.job = {x=tx, act="fish"}
      local dx = tx - G.px
      if math.abs(dx) > 14 then
        G.face = dx > 0 and 1 or -1
        G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      else
        G.moving = false
        ai.wait = math.max(8, 14 + lazy * 8 - G.rod_tier * 2)
        if host.rand(100) <= ROD[G.rod_tier].catch - 35 then
          if host.rand(100) <= ROD[G.rod_tier].catch then
          MOOD.catch_fish(); save()
        else toast("FISH ESCAPED") end
        end
      end
      return
    end
    -- farm / sell / list / cook / shake: fall through to the
    -- priority brain (it already farms and lists/sells)
  end
  -- pick a job: pick > water > plant > list > fetch > stroll/fish
  -- scheduled sell time: listing beats farm chores, otherwise the
  -- goto-stall / farm-job pair oscillates and nothing ever sells
  local job = nil
  if entry and entry.action == "sell"
     and not (G.stall[1].id and G.stall[2].id) then
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 then job = {x=X_STALL, act="list"}; break end
    end
  end
  if not job then for i = 1, 12 do
    local pl = G.plots[i]
    if pl.crop and pl.stage >= 2 then job = {x=plot_xy(i), act="pick", plot=i}; break end
  end end
  if not job and G.bucket > 0 then
    for i = 1, 12 do
      local pl = G.plots[i]
      if pl.crop and not pl.watered then job = {x=plot_xy(i), act="water", plot=i}; break end
    end
  end
  if not job then
    for i = 1, 12 do
      if not G.plots[i].crop then
        for _, id in ipairs(CROPS) do
          if G.seeds[id] > 0 then job = {x=plot_xy(i), act="plant", plot=i}; break end
        end
      end
      if job then break end
    end
  end
  if not job and not (G.stall[1].id and G.stall[2].id) then
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 then job = {x=X_STALL, act="list"}; break end
    end
  end
  if not job and G.bucket == 0 then job = {x=X_LAKE + 30, act="fetch"} end
  if not job then
    job = {x=X_LAKE + 30, act="fish"}
    if host.rand(3) == 1 then job = {x=X_VHOUSE - 60, act="stroll"} end
  end
  -- charming mistakes (deterministic cadence, still progresses)
  if job.act == "fetch" and not G.lazy.forgot and lazy >= 0.4 then
    job = {x=X_STALL, act="forget"}
  end
  if job.act == "water" and ai.counted_plot ~= job.plot then
    ai.counted_plot = job.plot
    G.lazy.water_n = G.lazy.water_n + 1
    if G.lazy.water_n % 5 == 0 and lazy >= 0.4 then
      for i = 1, 12 do
        local pl = G.plots[i]
        if pl.crop and pl.watered and pl.stage < 2 then
          job = {x=plot_xy(i), act="water_wet", plot=i}; break
        end
      end
    end
  end
  ai.job = job
  local dx = job.x - G.px
  if math.abs(dx) > 14 then
    G.face = dx > 0 and 1 or -1
    G.px = G.px + G.face * ai_speed() * dt  -- half manual speed
    G.moving = true
  else
    G.moving = false
    ai.wait = 2 + lazy * 3
    if job.act == "pick" then do_pick(job.plot)
    elseif job.act == "forget" then
      G.lazy.forgot = true; G.lazy.mistakes = G.lazy.mistakes + 1
      muse_say("FORGOT THE BUCKET..."); toast("FORGOT BUCKET!")
    elseif job.act == "water_wet" then
      if G.bucket > 0 then G.bucket = G.bucket - 1 end
      G.lazy.mistakes = G.lazy.mistakes + 1
      muse_say("OOPS, ALREADY WET"); toast("ALREADY WET!"); save()
    elseif job.act == "water" then do_water(job.plot)
    elseif job.act == "plant" then do_plant(job.plot)
    elseif job.act == "fetch" then
      G.lazy.forgot = false; fill_bucket(); set_anim("carry", 1.6)
    elseif job.act == "fish" then
      if host.rand(100) <= ROD[G.rod_tier].catch - 35 then
        if host.rand(100) <= ROD[G.rod_tier].catch then
          MOOD.catch_fish(); save()
        else toast("FISH ESCAPED") end
      end
      ai.wait = math.max(8, 14 + lazy * 8 - G.rod_tier * 2)
    elseif job.act == "list" then
      G.lazy.list_n = G.lazy.list_n + 1
      local sloppy = lazy >= 0.4 and G.lazy.list_n % 4 == 0
      if sloppy then
        G.lazy.mistakes = G.lazy.mistakes + 1
        muse_say("THIS ONE FIRST?")
      end
      -- sell highest grade first (before it drops), oldest batch
      -- within the grade; C goods wait, they cannot drop further
      for i = 1, 2 do
        if not G.stall[i].id then
          sync_batches()
          -- prefer a different item than the other slot (a stall
          -- of two identical goods wastes a slot); fall back to
          -- duplicates only when nothing else is in stock
          local other = G.stall[3 - i].id
          local best_id, best_b = nil, nil
          if G.plan_active and G.plan.focus_item ~= ""
              and G.plan.focus_item ~= other then
            for _, b in ipairs(G.batches[G.plan.focus_item]) do
              if b.n > 0 and (not best_b or b.g > best_b.g) then
                best_id, best_b = G.plan.focus_item, b
              end
            end
          end
          for pass = 1, 2 do
            for _, id in ipairs(ITEM_ORDER) do
              if pass == 2 or id ~= other then
                for _, b in ipairs(G.batches[id]) do
                  if b.n > 0 and (not best_b
                      or (sloppy and b.g < best_b.g)
                      or (not sloppy and b.g > best_b.g)
                      or (b.g == best_b.g and b.due < best_b.due)) then
                    best_id, best_b = id, b
                  end
                end
              end
            end
            if best_id then break end
          end
          if best_id then
            local g, due, val, sp = take_sell_inv(best_id)
            local mul = 1
            if G.plan_active and G.plan.price_mul_all then
              mul = clamp(G.plan.price_mul_all, 0.5, 2.0)
            end
            if G.plan_active and G.plan.pricing.item == best_id
                and (G.plan.pricing.grade == 0
                     or G.plan.pricing.grade == g) then
              mul = clamp(G.plan.pricing.mul, 0.5, 2.0)
            end
            G.stall[i] = {id=best_id, grade=g, due=due, mul=mul,
                          val=val, sp=sp, price=math.floor(
                            price_of(best_id, g, val) * mul + 0.5)}
          end
        end
      end
      if G.first_coin then G.cust_t = math.min(G.cust_t, 1.5) end
      toast("LISTED AT STALL"); save()
    end
  end
end

-- ---------- panels / rich UI scenes ----------
local function scene_bg(lite)
  -- Ghibli-blend backdrop for minigames/panels: sky, cumulus,
  -- hills, grass, road, wind tufts, petals (like earlier mocks)
  local night = G.hour < 6 or G.hour >= 19
  local bands = night and {0x2E3A5E, 0x3A4A72, 0x4E5E84}
    or {0x2E6EA8, 0x4A9AD8, 0xAEE0F8}
  host.rect(0, 0, W, 54, bands[1]); host.rect(0, 54, W, 52, bands[2])
  host.rect(0, 106, W, 52, bands[3])
  -- true-pixel ordered dither at band seams (8px checker clusters)
  for _, seam in ipairs({{50, bands[1], bands[2]}, {102, bands[2], bands[3]}}) do
    for x = 0, 312, 8 do
      host.rect(x + ((x / 8) % 2) * 4, seam[1], 4, 4, seam[3])
      host.rect(x + (1 - (x / 8) % 2) * 4, seam[1] + 4, 4, 4, seam[2])
    end
  end
  if night then
    host.circle(286, 30, 13, 0xF2E3BC); host.circle(280, 26, 11, bands[1])
    for i = 1, 18 do host.circle((i * 53) % 320, (i * 29) % 80 + 6, 1, C.white) end
  else
    spr("cloud", -20 + math.sin(G.t * 0.3) * 4, 2, 1)
    spr("cloud", 196, 28, 2)
  end
  if lite == 2 then
    host.rect(0, 178, W, 62, night and 0x4E7E4E or C.grass)
    return
  end
  -- stepped pixel hills (no smooth capsules) + tree-dot clusters
  local far = night and 0x3E5E4E or 0x6FB86A
  local near = night and 0x46684F or 0x4E9A52
  for k = 0, 3 do
    local x = k * 110 - 60
    host.rect(x, 132, 150, 28, far); host.rect(x + 18, 120, 114, 14, far)
    host.rect(x + 40, 110, 70, 12, far); host.rect(x + 58, 102, 34, 10, far)
    for d = 0, 5 do host.rect(x + 24 + d * 20, 124 + (d % 3) * 8, 5, 5, 0x35704A) end
  end
  for k = 0, 3 do
    local x = k * 120 - 40
    host.rect(x, 144, 160, 18, near); host.rect(x + 26, 134, 108, 12, near)
    host.rect(x + 52, 126, 56, 10, near)
  end
  host.rect(0, 178, W, 62, night and 0x4E7E4E or C.grass)
  for x = 4, 316, 18 do  -- grass texture clusters
    host.rect(x, 166 + (x * 7) % 30, 5, 3, 0x8ED95E)
    host.rect(x + 8, 190 + (x * 5) % 24, 5, 3, 0x478F47)
  end
  host.rect(0, 214, W, 26, C.road)
  for x = 2, 318, 26 do host.circle(x + 10, 226, 7, 0xC8A878) end
  if lite then return end
  local sway = 4 + math.floor(G.t / 0.55) % 2
  for k = 0, 5 do spr("grass_fg", k * 62 - 18, 176 + (k % 3) * 16, sway) end
  for k = 1, 6 do
    local x = (k * 57 + G.t * 12) % 340 - 10
    host.circle(x, 36 + (k * 29 + G.t * 8) % 110, 3, 0xFBC9D8)
  end
end
-- Tap targets (Lin: small screen): every clickable hitbox is
-- >=44x40 px, adjacent hitboxes touch at most, never overlap.
-- Visuals may be smaller than hitboxes only where noted in README.
local function panel(title)
  cream_card(24, 30, 272, 200, 0xFFF3D8)
  spr("sparkle", 36, 40, 1)
  text_c(132, 46, title, C.ink, 2)
  btn(222, 36, 66, 38, C.mintD, "DONE", C.white, 2)  -- hit 74x44
end
local function draw_title()
  draw_sky(); house_mushroom(90 + G.cam); tree_draw(560, true)
  stall_draw(700, player_stall_sprite(), nil, player_stall_sign(), G.stall)
  draw_avatar("player", 160, 146, 64, "wave", false, 1)
  cream_card(52, 16, 216, 52, C.orange)
  G.display_name = "Muse Village"  -- app id stays market-farm (save/Store upgrade)
  text_c(160, 26, "MUSE VILLAGE", C.ink, 2)
  text_c(160, 50, "MARKET FARM - GROW COOK SELL", C.muted, 1)
  btn(40, 146, 112, 44, C.mintD, "PLAY", C.white, 2)  -- hit 120x48
  spr("sparkle", 130, 156, 1)
  btn(168, 146, 112, 44, C.blue, "AUTO", C.white, 2)  -- hit 120x48
  spr("coin", 256, 154, 1 + math.floor(G.t * 6) % 4)
  -- re-view how-to anytime (Lin 2026-12-31), top-left corner;
  -- visual 44x40, hit 48x44, touches title card edge, no overlap
  btn(6, 12, 44, 40, C.orange, "?", C.ink, 2)
end
-- how-to in-app (Lin 2026-12-31): core page consent only;
-- shown on first PLAY, AUTO goes straight in, ? re-views anytime
local function draw_howto()
  draw_sky(); house_mushroom(90 + G.cam); tree_draw(560, true)
  stall_draw(700, player_stall_sprite(), nil, player_stall_sign(), G.stall)
  cream_card(35, 40, 250, 112, C.orange)
  text_c(160, 50, "HOW TO PLAY", C.ink, 2)
  text_c(160, 82, "Hold edge to walk", C.ink, 1)
  text_c(160, 100, "Tap thought bubbles to act", C.ink, 1)
  text_c(160, 118, "Haggle, then make change", C.ink, 1)
  btn(100, 170, 120, 44, C.mintD,
      G.howto_enter and "START" or "CLOSE", C.white, 2)  -- hit 128x48
end

-- daily plan approval card: morning / first AUTO entry
-- (device-initiated request while on; fallback if Muse quiet).
-- Parchment (Lin 2026-12-31) matching AUTO PLAN panel + home
-- board summary: aged paper on wood, ink text, ribbon + wax
-- seal, quill strokes. Bitmap font has no cursive; ink-brown
-- text + per-line offsets carry the handwriting feel.
local function draw_plan()
  host.rect(0, 0, W, H, 0x4A3220)  -- dark wood table
  for x = 0, 320, 64 do host.rect(x, 0, 3, H, 0x3A2818) end
  MOOD.paper(36, 10, 248, 146, false)
  for i = 0, 10 do  -- torn/burnt edge bites
    host.circle(44 + i * 23, 11 + (i % 3), 3, 0x4A3220)
    host.circle(44 + i * 23, 154 - (i % 2), 3, 0x4A3220)
  end
  host.rect(38, 12, 244, 4, 0x8A5A3B)  -- burnt top edge
  -- ribbon + wax seal, clear of title/goals
  host.rect(252, 12, 14, 34, 0xA83232)
  host.circle(259, 52, 14, 0x8A2020)
  host.circle(259, 52, 10, 0xB03A3A)
  text_c(259, 46, "M", 0xF3E2BC, 2)
  -- quill strokes top-left
  host.line(52, 42, 74, 24, 0xFFFFFF)
  host.line(56, 44, 78, 28, 0xE8E0D0)
  host.line(52, 42, 48, 50, 0x5A3A28)
  text_c(150, 24, "TODAY'S PLAN", 0x4A3220, 2)
  local plan = G.plan or {}
  text_c(150, 50, plan.headline or "EASY DAY!", 0x8A2020, 1)
  for i, g in ipairs(plan.goals or {}) do
    if i > 3 then break end
    local y = 70 + (i - 1) * 17
    local off = (i % 2) * 3 - 1  -- handwritten line offsets
    host.rect(57 + off, y, 9, 9, 0xC8B090)  -- empty ink box
    host.rect(58 + off, y + 1, 7, 7, 0xF3E2BC)
    host.text(74 + off, y, g, 0x4A3220, 1)
  end
  text_c(160, 124, "TREAT BUDGET " .. (plan.spend_cap or 0),
    0x8A2020, 1)
  text_c(160, 140, plan.source == "muse"
    and "FROM YOUR MUSE" or "LOCAL PLAN - MUSE QUIET", C.muted, 1)
  btn(24, 166, 148, 48, C.mintD, "APPROVE", C.white, 2) -- hit 156x52 primary
  btn(188, 174, 96, 40, 0x8A5A3B, "SKIP", 0xF3E2BC, 1) -- hit 104x44 secondary
end
-- AUTO plan progress: goals/schedule with ink checkmarks.
-- Parchment panel (Lin art direction): aged paper, torn/burnt
-- edges, wax seal + ribbon, hand-drawn check strokes. Firmware
-- text is a fixed bitmap font (no cursive), so handwriting feel
-- = ink-brown text, per-line offsets, quill strokes; labelled
-- honestly in README, true handwriting font is not on device.
local function plan_checks()
  local plan, goals, sched = G.plan or {}, {}, {}
  local ripe = 0
  for _, pl in ipairs(G.plots) do
    if pl.crop and pl.stage >= 2 then ripe = ripe + 1 end
  end
  for _, g in ipairs(plan.goals or {}) do
    local done = false
    if string.find(g, "RIPE") then done = ripe == 0
    elseif string.find(g, "ORDER") then done = orders_done_n() > 0
    elseif string.find(g, "SELL") then
      done = G.plan_stats ~= nil and G.plan_stats.sold > 0
    elseif string.find(g, "WATER") then
      done = true
      for _, pl in ipairs(G.plots) do
        if pl.crop and not pl.watered then done = false end
      end
    end
    goals[#goals + 1] = {text=g, done=done}
  end
  for _, e in ipairs(plan.schedule or {}) do
    sched[#sched + 1] = {text=string.format("%02d-%02d %s %s",
      e.from, e.to, string.upper(e.place), string.upper(e.action)),
      done=G.hour >= e.to, now=G.hour >= e.from and G.hour < e.to}
  end
  return goals, sched
end
local function ink_check(x, y, done, now)
  if done then  -- hand-drawn tick: two ink strokes
    host.line(x, y + 4, x + 4, y + 8, 0x3A6B35)
    host.line(x + 4, y + 8, x + 11, y - 2, 0x3A6B35)
    host.line(x, y + 5, x + 4, y + 9, 0x3A6B35)
  elseif now then
    host.circle(x + 5, y + 4, 4, 0xB07A2A)
  else
    host.rect(x + 1, y, 9, 9, 0xC8B090)
    host.rect(x + 2, y + 1, 7, 7, 0xF3E2BC)
  end
end
local function draw_planview()
  host.rect(0, 0, W, H, 0x4A3220)  -- dark wood table
  -- parchment: aged paper, burnt/torn irregular edges
  host.rect(24, 14, 272, 182, 0x6B4423)
  host.rect(28, 18, 264, 174, 0xE8D3A8)
  host.rect(32, 22, 256, 166, 0xF3E2BC)
  for i = 0, 12 do  -- torn edge bites + age spots
    host.circle(28 + i * 22, 16 + (i % 3) * 2, 4, 0x4A3220)
    host.circle(28 + i * 22, 194 - (i % 2) * 2, 4, 0x4A3220)
    host.circle(52 + (i * 37) % 220, 40 + (i * 53) % 140, 3, 0xE0C896)
  end
  host.rect(28, 18, 264, 5, 0x8A5A3B)  -- burnt top edge
  -- ribbon + wax seal
  host.rect(252, 18, 14, 52, 0xA83232)
  host.circle(259, 76, 15, 0x8A2020)
  host.circle(259, 76, 11, 0xB03A3A)
  text_c(259, 70, "M", 0xF3E2BC, 2)
  -- quill strokes top-left
  host.line(44, 48, 66, 30, 0xFFFFFF)
  host.line(48, 50, 70, 34, 0xE8E0D0)
  host.line(44, 48, 40, 56, 0x5A3A28)
  text_c(160, 30, "TODAY'S PLAN", 0x4A3220, 2)
  local plan = G.plan or {}
  local goals, sched = plan_checks()
  G.planview_goals, G.planview_sched = goals, sched  -- sim/QA
  local y = 58
  for i, g in ipairs(goals) do
    local off = (i % 2) * 3 - 1  -- handwritten line offsets
    ink_check(48 + off, y, g.done, false)
    host.text(66 + off, y, g.text, 0x4A3220, 1)
    y = y + 17
  end
  -- stretch joke goal: crossed out after half a day, sheepish
  local crossed = G.hour >= 15
  G.planview_stretch = {text=plan.stretch or "", crossed=crossed}
  if plan.stretch then
    host.text(66, y, plan.stretch, C.muted, 1)
    text_c(228, y, crossed and "maybe tomorrow" or "dream big!",
      0xA83232, 1)
    if crossed then  -- hand-drawn strikethrough, two strokes
      local w = #plan.stretch * 6
      host.line(64, y + 5, 66 + w, y + 3, 0xA83232)
      host.line(64, y + 7, 66 + w, y + 5, 0xA83232)
    end
    y = y + 19
  end
  y = y + 6  -- clear gap: crossed line never touches schedule
  for i, e in ipairs(sched) do
    if i > 6 then break end
    local col = (i - 1) % 2
    local row = math.floor((i - 1) / 2)
    local x = 48 + col * 128 + (row % 2) * 2
    local yy = y + row * 16
    ink_check(x, yy, e.done, e.now)
    host.text(x + 16, yy, e.text, e.now and 0x8A2020 or 0x4A3220, 1)
  end
  btn(100, 202, 120, 34, 0x8A5A3B, "CLOSE", 0xF3E2BC, 2) -- hit 128x44
end
-- summary card: only from home message board bubble
local function draw_report()
  host.rect(0, 0, W, H, 0x4A3220)  -- wood board
  for x = 0, 320, 64 do host.rect(x, 0, 3, H, 0x3A2818) end
  MOOD.paper(36, 8, 248, 176, true)
  text_c(160, 18, "HOME BOARD", 0x4A3220, 2)
  local r = G.report or {}
  text_c(160, 40, G.report and (r.line or "")
    or "NO NOTE YET - RUN AUTO", C.muted, 1)
  text_c(160, 56, "EARNED +" .. (r.earned or 0)
    .. "  SOLD " .. (r.sold or 0)
    .. "  ORDERS " .. (r.orders or 0), C.ink, 1)
  text_c(160, 70, "DROPS " .. (r.drops or 0)
    .. "  BREAKS " .. (r.breaks or 0)
    .. "  OOPS " .. (r.mistakes or 0), C.ink, 1)
  text_c(160, 84, "TREATS -" .. (r.spend or 0) .. "  "
    .. string.sub(r.spend_log or "", 1, 24), C.ink, 1)
  text_c(160, 98, G.request
    and ("REQUEST: " .. ITEMS[G.request.item].name .. " "
      .. G.request.price .. " TODAY")
    or (r.extra or 0) > 0
    and ("MANUAL EST +" .. r.extra .. " MORE")
    or "MANUAL EST: SAME", C.ink, 1)
  host.line(64, 112, 256, 111, 0xC8B090)  -- ink rule, paper filled
  text_c(160, 120, string.format("RATING %.1f  MOOD %d  COINS %d",
    G.rating, math.floor(G.mood), G.coins), C.ink2, 1)
  text_c(160, 136, perk_label(), C.muted, 1)
  text_c(160, 154, "TOMORROW: YOUR MUSE PLANS IT", 0x4A3220, 1)
  text_c(160, 168, "ASK IN CHAT TO CHANGE AUTO", C.muted, 1)
  btn(100, 190, 120, 44, C.mintD, "CLOSE", C.white, 2) -- hit 128x48
end
local function draw_gift()
  scene_bg(true); panel("GIFT DECOR")
  text_c(160, 62, "FOR ANA - SHE DECORATES OUTSIDE", C.ink, 1)
  for i, g in ipairs(MOOD.gifts) do
    local x = 28 + (i - 1) * 92
    cream_card(x, 82, 84, 104, i == 2 and 0xF7C9C9 or 0xBCE8F7)
    spr("decor", x + 10, 88, g.frame)
    text_c(x + 42, 142, g.name, C.ink, 1)
    btn(x + 6, 158, 72, 40, C.pink, "GIFT " .. g.price,
      C.white, 1, G.coins < g.price)  -- hit 76x44
  end
  pill(52, 202, 216, "MOOD +8 - ANA LOVES IT", C.ink)
end
local function draw_world()
  G.bubble = current_bubble()  -- signs yield to bubbles (occlusion)
  draw_sky()
  house_mushroom(X_HOUSE)
  if visible(28, 40) then  -- home message board, pixel prop
    local bx = sx(28)
    host.rect(bx - 3, 176, 6, 38, 0x8A5A3B)
    host.rect(bx - 22, 140, 44, 38, 0x5A3A28)
    host.rect(bx - 19, 143, 38, 32, 0xFFF3D8)
    host.rect(bx - 19, 143, 38, 8, C.orange)
    host.rect(bx - 15, 155, 30, 3, 0xB09A80)
    host.rect(bx - 15, 161, 24, 3, 0xB09A80)
    host.rect(bx - 15, 167, 27, 3, 0xB09A80)
    if G.board_new then host.circle(bx + 16, 146, 5, C.red) end
  end
  if visible(X_HOUSE + 70, 50) then
    local x = sx(X_HOUSE + 70)
    spr("pot", x - 28, 158, 1 + math.floor(G.t / 0.6) % 2)
    if not G.bubble then pill(x - 26, 126, 52, "POT", C.ink) end
  end
  if visible(196, 30) then spr("decor", sx(196) - 32, 160, 2) end
  farm_draw()
  house_wide(X_FARM + 485)
  if visible(665, 44) then spr("decor", sx(665) - 32, 158, 4) end
  tree_draw(X_TREE, G.tree_t <= 0)
  if visible(915, 30) then spr("decor", sx(915) - 32, 160, 3) end
  local selling = G.cust and G.cust.state == "wait"
    and math.abs(G.px - X_STALL) < 90
  G.seller_open = selling and true or false
  stall_draw(X_STALL, player_stall_sprite(),
    selling and "player" or nil, player_stall_sign(), G.stall)
  -- NPC sellers appear only when player is there to ask/open
  stall_draw(X_SEED, "stall_purple",
    (math.abs(G.px - X_SEED) < 56
      and not (G.request and G.request.state == "ask"))
      and "ana" or nil, "SEEDS", SEED_GOODS)
  stall_draw(X_DECOR, "stall_green",
    math.abs(G.px - X_DECOR) < 56 and "girl" or nil, "DECOR", decor_goods())
  if visible(X_SNACK, 56) then  -- drinks/snack cart, pixel prop
    local x = sx(X_SNACK)
    if math.abs(G.px - X_SNACK) < 34 then
      draw_avatar("mapupu", x, 176, 44, "idle", false, 1)
    end
    for i = 0, 5 do
      host.rect(x - 42 + i * 14, 128, 14, 10,
        i % 2 == 0 and C.red or C.cream)
    end
    host.rect(x - 44, 138, 88, 5, 0x8A5A3B)
    host.rect(x - 40, 176, 80, 22, 0xC89868)
    host.rect(x - 40, 176, 80, 5, 0x8A5A3B)
    host.circle(x - 24, 204, 8, C.ink); host.circle(x + 24, 204, 8, C.ink)
    host.circle(x - 24, 204, 3, C.cream); host.circle(x + 24, 204, 3, C.cream)
    -- cup + snack on counter, price tags (max 2 goods)
    host.rect(x - 30, 158, 12, 16, C.blue); host.rect(x - 28, 154, 8, 5, C.white)
    host.line(x - 22, 154, x - 16, 144, C.red)
    host.circle(x + 22, 166, 10, 0xF7A84E)
    host.circle(x + 18, 162, 3, 0xC98A5A); host.circle(x + 26, 170, 3, 0xC98A5A)
    pill(x - 40, 182, 80, "SNACKS", C.ink) -- cart front, clear of bubbles
  end
  house_round(X_VHOUSE)
  if G.gift_frame > 0 and visible(X_VHOUSE, 60) then
    -- gifted decor on villager house exterior slot
    spr("decor", sx(X_VHOUSE) + 18, 158, G.gift_frame)
    spr("sparkle", sx(X_VHOUSE) + 42, 146, 3)
  end
  house_aframe(X_AFRAME)
  if visible(1420, 40) then  -- bench for lazy breaks
    local bx = sx(1420)
    capsule(bx - 26, 190, 52, 8, 0xA8764A)
    capsule(bx - 26, 178, 52, 7, 0xC89868)
    host.rect(bx - 22, 198, 6, 14, 0x8A5A3B)
    host.rect(bx + 16, 198, 6, 14, 0x8A5A3B)
  end
  camphor_draw(1543)
  if visible(1527, 30) then spr("decor", sx(1527) - 32, 160, 3) end
  lake_draw()
  bunny_draw()
  if G.cust and visible(G.cust.x, 60) then
    local x = sx(G.cust.x)
    draw_avatar(G.cust.who, x, 214, 64,
      G.cust.state == "walk" and "walk" or "idle", true, 1)
    if G.cust.state == "wait" then
      local bob = math.sin(G.t * 3) * 2
      rrect(x - 78, 88 + bob, 156, 38, 12, C.ink)
      rrect(x - 76, 90 + bob, 152, 34, 10, C.cream)
      capsule(x - 72, 84 + bob, 62, 14, C.pink)
      text_c(x - 41, 88 + bob, PERS[G.cust.pers], C.white, 1)
      text_c(x, 102 + bob, "IS THIS AVAILABLE?", C.ink, 1)
      host.circle(x + 34, 130 + bob, 5, C.cream)
      host.circle(x + 42, 138 + bob, 3, C.cream)
      host.circle(x + 62, 94 + bob, 11, 0xFFF3C4)
      text_c(x + 62, 88 + bob, PERS_ICON[G.cust.pers], C.red, 2)
    end
  end
  local bob = G.moving and math.abs(math.sin(G.t * 9)) * 3 or 0
  capsule(sx(G.px) - 20, 208, 40, 8, C.grassD)
  -- beta.28 action state machine (guarded fallbacks in draw_avatar)
  local p_act, p_t, p_feet = G.moving and "tiptoe" or "idle", nil, 214 - bob
  local entry = G.auto and sched_entry() or nil
  if G.anim.t < G.anim.dur then
    p_act, p_t = G.anim.name, G.anim.t
  elseif G.fish_t > 0 then
    p_act = G.fish_cast_t < 0.9 and "cast" or "fish"
    p_t = p_act == "cast" and G.fish_cast_t or G.act_t
    if p_act == "fish" then p_feet = 196 end  -- dock seat line
  elseif G.auto and not G.moving and G.lazy.kind == "nap" then
    p_act = "sleep"
  elseif G.auto and not G.moving and G.lazy.kind == "bench" then
    p_act, p_feet = "sit", 190  -- bench seat line
  elseif G.auto and not G.moving and G.lazy.kind == "chat" then
    p_act = "talk"
  elseif G.auto and not G.moving and G.lazy.kind == "fish" then
    p_act, p_feet = "fish", 196
  elseif G.auto and G.ai.job and G.ai.job.act == "fish"
      and not G.moving then
    p_act, p_feet = "fish", 196
  elseif G.auto and entry and not G.moving
      and entry.action == "sleep" then
    p_act = "sleep"
  elseif G.auto and entry and not G.moving
      and (entry.action == "greet" or entry.action == "stroll") then
    p_act = "talk"
  elseif G.auto and G.moving and G.ai.job
      and (G.ai.job.act == "fetch" or G.ai.job.act == "forget") then
    p_act = "carry"  -- bucket in paw on the lake trip
  elseif G.cust and G.cust.state == "wait"
      and math.abs(G.px - X_STALL) < 90 and not G.moving then
    p_act = "talk"
  end
  local p_ax, p_ay = nil, nil
  if not G.seller_open then
  p_ax, p_ay = draw_avatar("player", sx(G.px), p_feet, 64,
    p_act, (G.fish_t > 0 or G.fish_phase ~= "") and false or G.face < 0, G.mood >= 70 and 2 or G.mood < 30 and 0 or 1,
    nil, p_t)
  end
  G.player_act = p_act  -- sim/QA visibility
  -- auto-equipped tool prop in hand (no inventory management)
  local px = sx(G.px)
  if G.tool_fx.t > 0 and G.tool_fx.kind == "water" and act_ok("water")
      and p_ax then
    -- droplets fall from the can spout anchor
    for k = 0, 3 do
      host.circle(p_ax + (k - 1.5) * 5,
        p_ay + 6 + ((G.t * 46 + k * 6) % 20), 2, C.water)
    end
  elseif G.tool_fx.t > 0 and G.tool_fx.kind == "water" then
    local wx, fy = plot_xy(G.tool_fx.plot)
    local tx = sx(wx)
    if G.can_tier >= 3 then  -- sprinkler head + spray arcs
      host.rect(tx - 3, fy - 34, 6, 26, C.grey)
      host.circle(tx, fy - 36, 7, C.blue)
      for k = -2, 2 do
        host.line(tx, fy - 38, tx + k * 22, fy - 18 + math.abs(k) * 4, C.water)
        host.circle(tx + k * 22, fy - 14 + math.abs(k) * 4, 2, C.waterD)
      end
    else  -- can in hand, bigger + bluer per tier, droplets fall
      local r = 7 + G.can_tier * 2
      local hx = px + G.face * 24
      host.circle(hx, 184 - bob, r, ({0xB8AFA0, C.blue, C.blueD})[G.can_tier + 1])
      host.line(hx, 180 - bob, hx + G.face * 14, 172 - bob, C.grey)
      for k = 0, 2 do
        host.circle(hx + G.face * (12 + k * 4),
          178 - bob + ((G.t * 40 + k * 7) % 18), 2, C.water)
      end
    end
  elseif (G.fish_t > 0 or (G.auto and G.lazy.kind == "fish"
      and not G.moving)) and act_ok("fish") and p_ax then
    -- line + bobber from the rod-tip anchor
    host.line(p_ax, p_ay, p_ax, 198, C.white)
    host.circle(p_ax, 198 + math.sin(G.t * 4) * 2, 3, C.red)
  elseif G.fish_t > 0 or (G.auto and G.lazy.kind == "fish"
      and not G.moving) then
    -- rod in hand: longer + golden tip per tier, line + bobber
    local tipx = px + 34 + G.rod_tier * 10
    host.line(px + 14, 182 - bob, tipx, 146 - G.rod_tier * 6, 0x8A5A3B)
    host.circle(tipx, 146 - G.rod_tier * 6, 3,
      G.rod_tier >= 2 and 0xFFD93A or C.grey)
    host.line(tipx, 146 - G.rod_tier * 6, tipx, 198, C.white)
    host.circle(tipx, 198 + math.sin(G.t * 4) * 2, 3, C.red)
  end
  if G.auto and G.lazy.kind ~= "" and not G.moving then
    local px = sx(G.px)
    if G.lazy.kind == "nap" then
      text_c(px + 26, 146 - math.sin(G.t * 2) * 3, "Z Z Z", C.blueD, 2)
    elseif G.lazy.kind == "bench" and not act_ok("sit") then
      local sw = math.sin(G.t * 5) * 7  -- swinging legs
      host.line(px - 8, 206, px - 8 + sw, 222, C.ink)
      host.line(px + 8, 206, px + 8 - sw, 222, C.ink)
    elseif G.lazy.kind == "snack" then
      item_icon("peach", nil, px + 24, 176, 8)
      spr("sparkle", px + 28, 152, 3)
    elseif G.lazy.kind == "chat" then
      spr("sparkle", px + 24, 150, 3)
      text_c(px + 38, 138, "HA!", C.red, 1)
    elseif G.lazy.kind == "fish" and not act_ok("fish") then
      host.line(px + 18, 176, px + 52, 150, C.ink)
      host.line(px + 52, 150, px + 52, 196, C.white)
    end
  end
  if G.fish_phase == "struggle" or G.last_fish_t > 0 then
    local px = sx(G.px)
    local col = G.last_fish_t > 0 and G.last_fish.col or 0x5E6E7E
    host.circle(px + 46, 150, 15, C.cream)
    host.circle(px + 46, 150, 9, col)
    host.rect(px + 52, 144, 10, 12, col)
    host.circle(px + 42, 148, 2, C.black)
    if G.fish_phase == "struggle" then
      pill(px + 18, 118, 56, "TAP!", C.red)
    else
      pill(px + 6, 118, 80, G.last_fish.name, 0x4A3220)
    end
  end
  if G.treat.t > 0 then  -- prop bubble left of face, clear of say bubble
    local px = sx(G.px) - 62
    host.circle(px + 30, 138, 14, C.cream)
    host.circle(px + 44, 150, 5, C.cream)
    if G.treat.kind == "drink" then
      host.rect(px + 25, 130, 10, 14, C.blue)
      host.line(px + 32, 130, px + 37, 121, C.red)
    elseif G.treat.kind == "gift" then
      host.rect(px + 22, 131, 16, 13, C.pink)
      host.rect(px + 28, 131, 4, 13, C.cream)
      host.rect(px + 22, 136, 16, 3, C.cream)
    else
      host.circle(px + 30, 138, 8, 0xF7A84E)
      host.circle(px + 27, 135, 2, 0xC98A5A)
    end
    spr("sparkle", px + 48, 122 + math.sin(G.t * 5) * 3, 3)
  end
  if G.request and visible(G.request.x, 50) then
    local rx = sx(G.request.x)
    draw_avatar(G.request.who, rx, 200, 56,
      MOOD.request_has() and "wave" or "idle",
      G.px < G.request.x, 1)
    if MOOD.is_twin(G.request.who) then
      -- twin distinction: teal bow + scarf, same character
      host.circle(rx + 12, 146, 6, 0x2EB8A8)
      host.circle(rx + 20, 142, 5, 0x2EB8A8)
      host.rect(rx - 14, 162, 28, 6, 0x2EB8A8)
    end
    if not (G.bubble and G.bubble.act == "request") then
      item_icon(G.request.item, G.request.grade, rx + 26, 132, 8)
    end
    if G.bubble and G.bubble.act == "request"
        and G.request.state == "waiting" then
      local cx = clamp(rx, 92, 228)
      local bob = math.sin(G.t * 3) * 2
      rrect(cx - 78, 88 + bob, 156, 38, 12, C.ink)
      rrect(cx - 76, 90 + bob, 152, 34, 10, C.cream)
      capsule(cx - 72, 84 + bob, 62, 14, C.pink)
      text_c(cx - 41, 88 + bob,
        MOOD.npc_name(G.request.who), C.white, 1)
      text_c(cx, 102 + bob, G.bubble.label, C.ink, 1)
      host.circle(cx + 34, 130 + bob, 5, C.cream)
      host.circle(cx + 42, 138 + bob, 3, C.cream)
    elseif not G.bubble then
      pill(rx - 34, 104, 68,
        ITEMS[G.request.item].name .. " " .. G.request.price,
        C.ink)
    end
  end
  foreground()
  if G.bubble then
    local b = G.bubble
    if b.wide then
      -- hit rect centred on the visible customer dialogue bubble
      b.x, b.y, b.w, b.h = clamp(sx(G.cust and G.cust.x
        or (G.request and G.request.x) or G.px), 92, 228),
        107, 184, 68
    elseif b.label2 then
      thought_bubble(68, 64, b.label, b.act)
      thought_bubble(252, 64, b.label2, b.act2)
      b.x, b.y, b.r = 68, 64, 46; b.x2, b.y2 = 252, 64
    else
      thought_bubble(160, 64, b.label, b.act)
      b.x, b.y, b.r = 160, 64, 46  -- 92px diameter hit circle
    end
  end
  hud(); draw_fx()
end

-- ---------- haggle: rich scene (haggle_cards mock) ----------
local HAG_SUB = {"+PRICE", "+WILL", "+PRICE?", "-PRICE"}
local HAG_COL = {0x4A90D9, 0xF76A8A, 0xF26076, 0x5FAE4E}
local function draw_haggle()
  scene_bg()
  local slot = G.stall[G.cust.slot]
  -- customer big on the left, personality pill + thought icon
  pill(6, 10, 88, PERS[G.cust.pers], C.white, C.pink)
  capsule(18, 202, 68, 9, C.grassD)
  local hop = G.hag.flash > 0 and math.abs(math.sin(G.t * 10)) * 4 or 0
  draw_avatar(G.cust.who, 52, 206 - hop, 108,
    G.hag.flash > 0 and "idle" or "talk", true, 1)
  host.circle(84, 58, 14, C.cream); host.circle(74, 72, 6, C.cream)
  host.circle(70, 82, 4, C.cream)
  text_c(84, 51, PERS_ICON[G.cust.pers], C.red, 2)
  if G.hag.flash > 0 then
    local rise = (0.9 - G.hag.flash) * 18
    pill(10, 120 - rise, 84, G.hag.msg, C.red)
  end
  -- item card at customer's feet
  cream_card(6, 208, 88, 28, nil)
  item_icon(slot.id, slot.grade, 24, 222, 8)
  host.text(42, 218, ITEMS[slot.id].name, C.ink, 1)
  -- willingness card with hearts + glossy meter
  cream_card(100, 10, 212, 54, 0xF7C9C9)
  host.text(112, 18, "WILLINGNESS", C.ink, 1)
  hearts_row(244, 14, math.ceil(clamp(G.hag.will, 0, 100) / 34))
  glossy_bar(112, 38, 188, 16, clamp(G.hag.will_disp, 0, 100) / 100, 0xF76A8A)
  -- price card: item, coin, base -> current
  cream_card(100, 70, 212, 44, 0xFFF3D8)
  item_icon(slot.id, slot.grade, 122, 92, 8)
  spr("coin", 142, 81, 1 + math.floor(G.t * 6) % 4)
  host.text(262, 74, "MOVES " .. (4 - G.hag.moves), C.muted, 1)
  host.text(168, 84, tostring(G.hag.base) .. " -> " .. tostring(G.hag.price),
            G.hag.price >= G.hag.base and C.mintD or C.red, 2)
  -- four action cards with icons
  for i = 1, 4 do
    local x = 100 + (i - 1) * 54
    local p = G.press
    local down = p and p.x >= x and p.x < x + 50 and p.y >= 122 and p.y < 194
    local dy = down and 3 or 0
    cream_card(x, 122 + dy, 50, 72 - dy, HAG_COL[i])
    if i == 1 then spr("icons", x + 12, 140 + dy, 6)
    elseif i == 2 then spr("sparkle", x + 16, 144 + dy, 3)
    elseif i == 3 then text_c(x + 25, 138 + dy, "!", C.red, 4)
    else spr("coin", x + 14, 142 + dy, 1 + math.floor(G.t * 6) % 4) end
    text_c(x + 25, 168 + dy, HAG_BTNS[i], C.ink, 1)
    text_c(x + 25, 180 + dy, HAG_SUB[i], HAG_COL[i], 1)
  end
  btn(100, 200, 212, 38, C.mintD, "SETTLE " .. G.hag.price, C.white, 2)  -- hit 220x42
end

-- ---------- make change: rich scene (change_minigame mock) ----------
local COIN_VALS = {50, 20, 10, 5, 1}
local function coin_pos(i)  -- 50/20/10 top row, 5/1 bottom row
  if i <= 3 then return 176 + (i - 1) * 52, 156 end
  return 202 + (i - 4) * 52, 206
end
local function coin_draw(x, y, r, v, pressed)
  host.circle(x, y + 3, r, 0xB07A2A)
  host.circle(x, y, r, pressed and 0xFFE9A8 or C.gold)
  host.circle(x, y, r - 5, 0xF7C96B)
  host.circle(x - r / 3, y - r / 3, math.max(2, r / 5), 0xFFF3C4)
  text_c(x, y - 7, tostring(v), 0xB07A2A, 2)
end
local function draw_change()
  scene_bg()
  local ch = G.chg
  -- player in MP stall on the left, sold item on the counter
  local slot = G.stall[G.cust.slot]
  draw_avatar("player", 58, 161, 62,
    ch.phase == "done" and "talk" or "carry", false, 1,
    ch.phase == "done" and "" or "item")
  spr(player_stall_sprite(), 6, 82)
  if slot.id then
    host.circle(24, 171, 17, 0xFFF3D8)
    item_icon(slot.id, slot.grade, 24, 171, 8)
    rrect(6, 190, 36, 18, 8, C.cream)
    text_c(24, 192, tostring(ch.price), C.ink, 2)
  end
  pill(24, 52, 68, player_stall_sign(), C.ink)
  -- customer big, bobbing; waves on thank-you
  capsule(104, 208, 54, 9, C.grassD)
  local bob = ch.phase == "done" and math.abs(math.sin(G.t * 9)) * 6
    or math.sin(G.t * 3) * 2
  draw_avatar(G.cust.who, 128, 212 - bob, 84,
              ch.phase == "done" and "wave" or "talk", true, 1)
  -- dialogue card: price / paid / change due
  cream_card(142, 10, 170, 58, 0xF7C9C9)
  capsule(150, 4, 74, 14, C.pink)
  text_c(187, 8, PERS[G.cust.pers], C.white, 1)
  if ch.phase == "done" then
    text_c(227, 26, "THANK YOU!", C.ink, 2)
    text_c(227, 48, "SOLD FOR " .. ch.price, C.mintD, 1)
  else
    host.text(152, 24, "PRICE " .. ch.price .. "  PAID " .. ch.pay, C.ink, 1)
    host.text(152, 38, "CHANGE " .. ch.due, C.blueD, 2)
    host.text(256, 42, "GIVEN " .. ch.given, C.mintD, 1)
  end
  host.circle(150, 74, 6, C.cream); host.circle(146, 84, 4, C.cream)
  if ch.phase == "done" then
    cream_card(142, 92, 170, 62, 0xFFF3D8)
    text_c(227, 100, "SELLER RATING", C.ink, 1)
    star_row(227, 130, ch.stars, 5)
    pill(177, 164, 100, "TAP TO FINISH", C.ink)
  else
    -- patience hearts + glossy timer
    hearts_row(144, 76, math.ceil(clamp(ch.t / 20, 0, 1) * 3))
    glossy_bar(208, 78, 104, 14, clamp(ch.t / 20, 0, 1),
               ch.t > 6 and C.mint or C.red, 0xF7C9C9)
    -- given coins pile
    for i, v in ipairs(ch.given_coins) do
      coin_draw(160 + (i - 1) * 30, 112, 13, v, false)
    end
    if #ch.given_coins == 0 then
      host.text(172, 106, "TAP A COIN", C.ink, 1)
    end
    -- coin tray: two rows of big coins (Lin: small screen).
    -- Centres >=48px apart, hit circles r=23 never overlap.
    cream_card(140, 126, 174, 110, 0xFFE9A8)
    for i, v in ipairs(COIN_VALS) do
      local cx, cy = coin_pos(i)
      local p = G.press
      local pressed = p and (p.x - cx)^2 + (p.y - cy)^2 < 23^2
      coin_draw(cx, cy + (pressed and 3 or 0), pressed and 21 or 22, v, pressed)
    end
    -- flying coin to the customer
    if ch.fly then
      local k = clamp(ch.fly.t / 0.55, 0, 1)
      local idx = 1
      for i, v in ipairs(COIN_VALS) do if v == ch.fly.v then idx = i end end
      local x0, y0 = coin_pos(idx)
      local x = x0 + (128 - x0) * k
      local y = y0 - 52 * k - math.sin(k * math.pi) * 44
      coin_draw(x, y, 16, ch.fly.v, true)
    end
  end
end

-- ---------- cooking: rich scene (cooking_minigame mock) ----------
local function big_pot(cx, top, lid_dy, steam)
  if steam then
    for i = 0, 2 do
      local ph = (G.t * 0.7 + i / 3) % 1
      host.circle(cx - 24 + i * 24 + math.sin(G.t * 4 + i) * 4,
                  top - 6 - ph * 24, 3 + ph * 4, 0xEAF6FC)
    end
  end
  host.circle(cx - 68, top + 42, 10, 0x4E5E6E)
  host.circle(cx + 68, top + 42, 10, 0x4E5E6E)
  rrect(cx - 66, top + 26, 132, 52, 16, 0x5E6E7E)
  capsule(cx - 52, top + 34, 62, 9, 0x8A9AAA)
  host.line(cx - 42, top + 78, cx - 52, top + 94, 0xF28C28)
  host.line(cx - 38, top + 78, cx - 48, top + 94, 0xF28C28)
  host.line(cx + 42, top + 78, cx + 52, top + 94, 0xF28C28)
  host.line(cx + 38, top + 78, cx + 48, top + 94, 0xF28C28)
  capsule(cx - 72, top + 14, 144, 18, C.orange)
  capsule(cx - 60, top + lid_dy, 120, 16, 0xF7B05E)
  capsule(cx - 44, top + lid_dy + 3, 48, 5, 0xFFE9A8)
  host.circle(cx, top + lid_dy - 2, 7, 0x5E6E7E)
  host.circle(cx - 2, top + lid_dy - 4, 2, C.white)
end
local SLOT_X = {112, 160, 208}
local function draw_cook()
  scene_bg()
  local ck = G.cook
  pill(8, 8, 132, "COOK BY GUESSING", C.ink)
  if ck.phase == "pick" then btn(246, 30, 66, 40, C.mintD, "DONE", C.white, 2) end  -- hit 74x46
  -- player by the pot
  capsule(12, 138, 54, 8, C.grassD)
  local cook_act, cook_t = "idle", nil
  if ck.phase == "throw" then
    cook_act, cook_t = "throw", math.min(ck.t, 0.8)
  elseif ck.phase == "timing" then cook_act = "stir"
  elseif ck.phase == "result" then cook_act = "cheer" end
  draw_avatar("player", 38, 142, 82, cook_act, false, 1, nil, cook_t)
  if ck.phase == "pick" or ck.phase == "throw" then
    -- ingredient slots over the pot with dotted arcs
    for i = 1, 3 do
      local x = SLOT_X[i]
      host.circle(x, 60, 24, 0xD9C9A8)
      host.circle(x, 57, 24, C.cream)
      host.circle(x - 8, 48, 5, C.white)
      if ck.picked[i] and ck.phase == "pick" then
        item_icon(ck.picked[i], nil, x, 57, 10)
      elseif ck.phase == "pick" then
        text_c(x, 50, "?", 0xB07A2A, 2)
      end
      if i < 3 then text_c(x + 24, 50, "+", C.ink, 2) end
    end
  end
  local shake = ck.phase == "timing" and math.sin(G.t * 30) * 1.5 or 0
  local lid = 0
  if ck.phase == "throw" then lid = -math.abs(math.sin(ck.t * 9)) * 7
  elseif ck.phase == "timing" then lid = -math.abs(math.sin(G.t * 14)) * 5
  elseif ck.phase == "result" then lid = -10 end
  big_pot(160 + shake, 88, lid, ck.phase ~= "pick")
  if ck.phase == "throw" then
    -- ingredients arc into the pot one by one
    for i, id in ipairs(ck.picked) do
      local k = clamp((ck.t - (i - 1) * 0.35) / 0.55, 0, 1)
      if k < 1 then
        local x = SLOT_X[i] + (160 - SLOT_X[i]) * k
        local y = 57 + (96 - 57) * k - math.sin(k * math.pi) * 34
        host.circle(x, y, 17, C.cream)
        item_icon(id, nil, x, y, 8)
      end
    end
    pill(112, 196, 96, "COOKING...", C.ink)
  elseif ck.phase == "pick" then
    local n = 0
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 and id ~= "dubious" then
        n = n + 1
        local x = 52 + ((n - 1) % 5) * 54
        local y = 149 + math.floor((n - 1) / 5) * 46
        local p = G.press
        local down = p and p.x >= x - 24 and p.x < x + 24
          and p.y >= y - 18 and p.y < y + 20
        cream_card(x - 24, y - 18 + (down and 2 or 0), 48, 38, 0xFFF3D8)
        item_icon(id, next_grade(id, false), x, y - 2, 8)
        host.circle(x + 15, y + 11, 9, C.orange)
        text_c(x + 15, y + 7, "x" .. inv_count(id), C.white, 1)
      end
    end
    if #ck.picked >= 2 then
      btn(232, 84, 82, 42, C.red, "COOK!", C.white, 2)  -- hit 88x46
      spr("icons", 238, 92, 7)
    else
      pill(226, 92, 86, "PICK 2-3", C.ink)
    end
  elseif ck.phase == "timing" then
    cream_card(52, 168, 216, 62, 0xF7C9C9)
    text_c(160, 176, "TAP IN GREEN!", C.ink, 2)
    host.rect(72, 202, 176, 14, 0xF7A8B8)
    host.rect(72 + 176 * 0.32, 202, 176 * 0.38, 14, 0xFFE9A8)
    host.rect(72 + 176 * 0.44, 202, 176 * 0.14, 14, C.mint)
    capsule(76, 204, 60, 4, 0xFFF3D8)
    local nx = 72 + 176 * ck.needle / 100
    host.circle(nx, 196, 7, C.red); host.circle(nx - 2, 194, 2, C.white)
    host.line(nx, 196, nx, 218, C.red)
  elseif ck.phase == "result" then
    host.circle(160, 52, 30, 0xFFF3C4)
    host.circle(160, 52, 23, C.cream)
    item_icon(ck.out, ck.grade, 160, 52, 12)
    star_row(160, 172, ck.crit and 5 or ck.grade + 2, 5)
    local label = (ck.newr and "NEW RECIPE! " or ck.crit and "CRIT! " or "")
      .. GRADE_CH[ck.grade] .. " " .. ITEMS[ck.out].name
    cream_card(52, 190, 216, 42, 0xFFF3D8)
    text_c(160, 202, label, C.ink, 2)
    G.cook_label = label  -- sim/QA
  end
end

-- ---------- listing / seed panels ----------
local function list_items()
  local t = {}
  for _, id in ipairs(ITEM_ORDER) do
    if inv_count(id) > 0 then t[#t + 1] = id end
  end
  return t
end
local function draw_list()
  scene_bg(true)
  panel(player_stall_sign())
  G.perk_shown = perk_label()  -- NEXT PERK off street, in panel
  text_c(160, 60, perk_label(), C.muted, 1)
  local items = list_items()
  local pages = math.max(1, math.ceil(#items / 5))
  if G.list_page >= pages then G.list_page = pages - 1 end
  if pages > 1 then btn(140, 36, 72, 38, C.blue, "MORE", C.white, 1) end
  for i = 1, 2 do
    local x = 108 + (i - 1) * 104; local s = G.stall[i]
    MOOD.paper(x - 46, 76, 92, 52, true)
    if s.id then
      host.circle(x - 24, 98, 19, 0xFFF3D8)
      item_icon(s.id, s.grade, x - 24, 98, 10)
      host.text(x + 2, 88, ITEMS[s.id].name, 0x4A3220, 1)
      host.text(x + 2, 100, tostring(s.price), 0x4A3220, 2)
      host.line(x + 2, 114, x + 34, 113, 0xB07A2A)
      host.text(x + 2, 116, string.format("%.1fX", s.mul or 1), C.muted, 1)
    else
      text_c(x, 96, "+", 0xB07A2A, 3)
      text_c(x, 114, "EMPTY", C.ink, 1)
    end
    -- manual pricing: - / + steppers, 0.5x..2.0x suggested.
    -- Higher price = fewer/slower customers (demand elasticity).
    local mul = s.mul or 1
    btn(x - 46, 132, 44, 40, C.red, "-", C.white, 2,
        not s.id or mul <= 0.51)
    btn(x + 2, 132, 44, 40, C.mintD, "+", C.white, 2,
        not s.id or mul >= 1.99)
  end
  for j = 1, 5 do
    local id = items[G.list_page * 5 + j]
    if id then
      local x = 52 + (j - 1) * 54
      local y = 198
      MOOD.paper(x - 24, y - 18, 48, 38, true)
      item_icon(id, next_grade(id, true), x, y - 4, 8)
      host.circle(x + 15, y + 10, 9, C.orange)
      text_c(x + 15, y + 6, "x" .. inv_count(id), C.white, 1)
    end
  end
end
local function draw_seeds()
  scene_bg(2)
  panel("SEED STALL")
  for i, id in ipairs(CROPS) do
    local y = 100 + (i - 1) * 48
    cream_card(40, y - 21, 240, 42, 0xD8F0C8)
    spr(CROP_SPR[id], 48, y - 19, 3)
    host.text(92, y - 12, ITEMS[id].name .. " SEED", C.ink, 1)
    host.text(92, y + 2, "HAVE x" .. G.seeds[id] .. "  " ..
      math.floor(CROP_INFO[id].stage_s * 2 / 60 + 0.5) .. "MIN", C.mintD, 1)
    btn(212, y - 19, 66, 38, C.mintD,
        "BUY " .. CROP_INFO[id].seed, C.white, 1,
        G.coins < CROP_INFO[id].seed)  -- hit 72x44
  end
  text_c(160, 216, "CARROT FAST - PUMPKIN RICH", C.ink, 1)
end

local function draw_tool_icon(kind, tier, cx, cy)
  if kind == "can" then
    if tier >= 3 then
      host.rect(cx - 3, cy - 6, 6, 30, C.grey)
      host.circle(cx, cy - 12, 10, C.blue)
      for k = -2, 2 do
        host.line(cx, cy - 14, cx + k * 16, cy + 8, C.water)
        host.circle(cx + k * 16, cy + 12, 2, C.waterD)
      end
    else
      local r = 13 + tier * 4
      host.circle(cx, cy, r, ({0xB8AFA0, C.blue, C.blueD})[tier + 1])
      host.circle(cx - 5, cy - 6, 4, C.white)
      host.line(cx + r - 4, cy - 8, cx + r + 12, cy - 18, C.grey)
      host.line(cx - r + 2, cy - 10, cx - r - 6, cy + 8, C.grey)
      for k = 0, 2 do host.circle(cx + r + 10 + k * 5, cy - 8 + k * 8, 2, C.water) end
    end
  else
    local tipx = cx + 26 + tier * 8
    host.line(cx - 24, cy + 20, tipx, cy - 24 - tier * 4, 0x8A5A3B)
    host.circle(tipx, cy - 24 - tier * 4, 4,
      tier >= 2 and 0xFFD93A or C.grey)
    host.line(tipx, cy - 24 - tier * 4, tipx, cy + 16, C.white)
    host.circle(tipx, cy + 18, 4, C.red)
    item_icon("fish", tier >= 2 and 3 or tier >= 1 and 2 or 1,
              cx - 18, cy - 14, 7)
  end
end
local function draw_tools()
  scene_bg(2)
  panel("TOOL SHOP")
  text_c(160, 62, "AUTO-EQUIP - NO BACKPACK", C.ink, 1)
  -- watering can card
  cream_card(28, 76, 128, 116, 0xBCE8F7)
  draw_tool_icon("can", G.can_tier, 92, 112)
  text_c(92, 138, CAN[G.can_tier].name, C.ink, 1)
  text_c(92, 150, "HOLDS " .. can_cap()
    .. (G.can_tier >= 3 and " +SPRAY" or ""), C.mintD, 1)
  if CAN_PRICE[G.can_tier] then
    btn(48, 162, 88, 26, C.mintD,
        CAN[G.can_tier + 1].name .. " " .. CAN_PRICE[G.can_tier],
        C.white, 1, G.coins < CAN_PRICE[G.can_tier])
  else
    pill(56, 166, 72, "MAXED!", C.mintD)
  end
  -- fishing rod card
  cream_card(164, 76, 128, 116, 0xF7C9C9)
  draw_tool_icon("rod", G.rod_tier, 228, 112)
  text_c(228, 138, ROD[G.rod_tier].name, C.ink, 1)
  text_c(228, 150, "RARE+" .. G.rod_tier .. " FAST+" .. G.rod_tier,
         C.mintD, 1)
  if ROD_PRICE[G.rod_tier] then
    btn(184, 162, 88, 26, C.mintD,
        ROD[G.rod_tier + 1].name .. " " .. ROD_PRICE[G.rod_tier],
        C.white, 1, G.coins < ROD_PRICE[G.rod_tier])
  else
    pill(192, 166, 72, "MAXED!", C.mintD)
  end
  pill(52, 202, 216, "SPRINKLER WATERS NEIGHBOURS", C.ink)
end

local function draw_plant()
  scene_bg(2)
  panel("PLANT SEED")
  for i, id in ipairs(CROPS) do
    local x = 64 + (i - 1) * 96
    cream_card(x - 44, 76, 88, 112, 0xD8F0C8)
    spr(CROP_SPR[id], x - 19, 84, 3)
    text_c(x, 126, ITEMS[id].name, C.ink, 1)
    text_c(x, 140, "SEEDS x" .. G.seeds[id], C.mintD, 1)
    text_c(x, 154, math.floor(CROP_INFO[id].stage_s * 2 / 60 + 0.5)
      .. " MIN", C.muted, 1)
    text_c(x, 168, "SELLS " .. ITEMS[id].price, C.ink, 1)
  end
  pill(62, 202, 196, "CARROT FAST - PUMPKIN RICH", C.ink)
end
local function order_have(o)
  local n = 0
  for g = o.grade, 3 do n = n + G.inv[o.id][g] end
  return n
end
local function draw_orders()
  scene_bg(2)
  panel("ORDER BOARD")
  ensure_orders()
  text_c(160, 62, G.request
    and ("REQUEST: " .. ITEMS[G.request.item].name .. " "
      .. G.request.price .. " - FIND ANA")
    or "TODAY - PREMIUM PRICES", C.ink, 1)
  for i, o in ipairs(G.orders) do
    local y = 76 + (i - 1) * 52
    cream_card(36, y, 248, 48, o.done and 0xD8F0C8 or 0xFFF3D8)
    item_icon(o.id, o.grade, 62, y + 24, 10)
    host.text(84, y + 8, MOOD.npc_name(o.who) .. ": "
      .. o.qty .. " " .. GRADE_CH[o.grade] .. " "
      .. ITEMS[o.id].name, C.ink, 1)
    host.text(84, y + 24, "REWARD " .. o.reward ..
      " HAVE " .. order_have(o) .. " "
      .. (MOOD.friend_tier(o.who) == "stranger"
        and "new" or MOOD.friend_tier(o.who)), C.mintD, 1)
    if o.done then
      pill(204, y + 14, 72, "DONE!", C.mintD)
    else
      local can_fill = order_have(o) >= o.qty
      G.ui_disabled = G.ui_disabled or {}
      G.ui_disabled.fill = not can_fill
      btn(204, y + 4, 72, 40, C.orange, "FILL", C.white, 2,
          not can_fill)  -- grey when HAVE 0: button tells truth
    end
  end
end
local function draw_decor()
  scene_bg(true)
  panel("DECOR SHOP")
  local rot = decor_rotation()
  text_c(160, 62, "NEW FURNITURE DAILY", C.ink, 1)
  for i, f in ipairs(rot) do
    local x = 92 + (i - 1) * 136
    cream_card(x - 60, 80, 120, 104, i == 1 and 0xBCE8F7 or 0xF7C9C9)
    spr("decor", x - 32, 88, f.frame)
    text_c(x, 140, f.name, C.ink, 1)
    text_c(x, 152, f.kind:upper() .. " - " .. f.theme:upper(), C.muted, 1)
    if G.owned[f.id] then
      pill(x - 36, 164, 72, "OWNED", C.mintD)
    else
      btn(x - 36, 160, 72, 40, C.mintD,
          "BUY " .. furn_price(f), C.white, 1,
          G.coins < furn_price(f))  -- hit 76x44
    end
  end
  pill(62, 202, 196, "DECORATE AT HOME!", C.ink)
end
local WALL_COLS = {0xF7E8C8, 0xD8EEF8, 0xE8F0D8}
local FLOOR_COLS = {0xC89868, 0xA8764A, 0xE0C8A0}
local ACCENT = {0xF7A8B8, 0x8ED8F2, 0xFFD93A}
local function draw_interior()
  -- AC-inspired side-view room: wall row + floor row slots,
  -- Ghibli sky in the window, original furniture sprites
  local wall = WALL_COLS[G.room.wallpaper]
  local floor = FLOOR_COLS[G.room.floor]
  host.rect(0, 0, W, 148, wall)
  for y = 8, 140, 16 do for x = (y % 32 == 8) and 8 or 16, 312, 16 do
    host.rect(x, y, 4, 4, ACCENT[G.room.wallpaper]) end end  -- pixel wallpaper
  host.rect(0, 148, W, 92, floor)
  for y = 164, 232, 16 do host.rect(0, y, W, 3, 0xA8764A) end  -- pixel planks
  for x = 0, 320, 40 do host.line(x, 148, x - 18, 240, 0xB88858) end
  host.rect(0, 144, W, 6, 0xA8764A)
  -- window with cumulus
  host.rect(128, 14, 64, 62, 0x7AC4EE)
  for x = 128, 184, 8 do host.rect(x, 44 + ((x / 8) % 2) * 4, 4, 4, 0xAEE0F8) end
  -- stepped pixel cumulus in window
  host.rect(136, 34, 34, 10, C.white); host.rect(142, 27, 22, 8, C.white)
  host.rect(138, 42, 30, 4, 0xC8E2F2); host.rect(172, 18, 12, 12, 0xFFE9A8)
  host.rect(174, 16, 8, 16, 0xFFE9A8)
  host.rect(157, 14, 5, 62, C.cream); host.rect(128, 42, 64, 5, C.cream)
  capsule(122, 8, 76, 10, 0xE88A7A)
  -- cheap warmth: string lights + rug (interior emptiness note)
  for i = 0, 10 do
    local lx = 18 + i * 29
    local ly = 86 + math.floor(math.sin(i * 1.1) * 4)
    host.line(lx, ly - 6, lx + 29, 86 + math.floor(math.sin((i + 1) * 1.1) * 4) - 6, 0x8A6A45)
    host.circle(lx + 14, ly + 2, 4, i % 2 == 0 and 0xFFD93A or 0xF7A8B8)
  end
  capsule(96, 204, 128, 16, 0xE88A7A); capsule(112, 208, 96, 9, 0xF7C9C9)
  local stars, placed = room_rating()
  pill(6, 6, 118, "MY ROOM " .. stars .. "/5", C.ink)
  pill(204, 6, 110, placed .. " PIECES", C.ink)
  -- wall slots
  for i = 1, 3 do
    local cx = 56 + (i - 1) * 104
    if cx > 110 and cx < 210 then cx = cx end  -- window is decor
    local id = G.room.wall[i]
    local sel = G.room.sel == "wall" and G.room.sel_i == i
    if sel then rrect(cx - 38, 82, 76, 56, 10, 0xFFE9A8) end
    if id ~= "" and FURN_BY_ID[id] then
      capsule(cx - 34, 128, 68, 7, ACCENT[G.room.wall_col[i] + 1])
      spr("decor", cx - 32, 86, FURN_BY_ID[id].frame)
    else
      rrect(cx - 34, 86, 68, 48, 10, 0xFFF3D8)
      text_c(cx, 100, "+", 0xB07A2A, 2)
    end
  end
  -- floor slots
  for i = 1, 4 do
    local cx = 44 + (i - 1) * 78
    local id = G.room.floor_slots[i]
    local sel = G.room.sel == "floor" and G.room.sel_i == i
    if sel then capsule(cx - 38, 196, 76, 12, 0xFFE9A8) end
    if id ~= "" and FURN_BY_ID[id] then
      capsule(cx - 34, 198, 68, 9, ACCENT[G.room.floor_col[i] + 1])
      spr("decor", cx - 32, 152, FURN_BY_ID[id].frame)
    else
      capsule(cx - 30, 196, 60, 10, 0xFFF3D8)
      text_c(cx, 182, "+", 0xB07A2A, 2)
    end
  end
  draw_avatar("player", 160, 198, 54,
    G.room.visit_msg ~= "" and "talk" or "idle", false, 1)
  if G.room.visit_msg ~= "" then
    pill(52, 134, 216, G.room.visit_msg, C.ink)
  end
  btn(8, 196, 72, 40, C.blue, "EXIT", C.white, 2)      -- hit 76x44
  btn(88, 196, 72, 40, C.purple, "COLOR", C.white, 1)  -- hit 76x44
  btn(168, 196, 72, 40, C.orange, "STYLE", C.white, 1) -- hit 76x44
  btn(240, 196, 72, 40, C.mintD, "CHANGE", C.white, 1)
end
local function enter_interior()
  G.screen = "interior"
  -- villager visit once a day: compliment + occasional gift
  local day = day_number()
  if G.room.visit_day ~= day then
    G.room.visit_day = day
    local stars = room_rating()
    if stars >= 3 then
      G.room.visit_msg = "ANA: SO COZY! +PEACH GIFT"
      add_inv("peach", 2, 1)
    elseif stars >= 1 then
      G.room.visit_msg = "ANA: NICE ROOM!"
    else
      G.room.visit_msg = "ANA: NEEDS FURNITURE!"
    end
    G.room.visit_t = 4
    save()
  end
end

-- ---------- input ----------
local function in_rect(x, y, rx, ry, w, h)
  return x >= rx and x < rx + w and y >= ry and y < ry + h
end
local function handle_tap(x, y)
  G.press = {x=x, y=y, t=0.14}
  if G.screen == "plan" then
    if in_rect(x, y, 20, 164, 156, 52) then  -- APPROVE primary
      G.plan_decided, G.plan_active, G.plan_pending = true, true, false
      muse_say(G.plan.say)
      start_auto_session(); return
    elseif in_rect(x, y, 184, 172, 104, 44) then  -- SKIP secondary
      G.plan_decided, G.plan_active, G.plan_pending = true, false, false
      toast("NO PLAN - FREE AUTO")
      start_auto_session(); return
    end
    return
  end
  if G.screen == "report" then  -- summary only, no choices
    if in_rect(x, y, 96, 188, 128, 48) then  -- CLOSE to street
      G.screen, G.auto = "world", false
      G.board_new = false; save_report(); return
    end
    return
  end
  if G.screen == "planview" then
    if in_rect(x, y, 96, 198, 128, 44) then
      G.screen = "world"  -- AUTO never stopped
    end
    return
  end
  if G.screen == "gift" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; return end
    for i, g in ipairs(MOOD.gifts) do
      local gx = 28 + (i - 1) * 92
      if in_rect(x, y, gx + 4, 156, 76, 44) then
        if MOOD.buy_gift(g, "ANA", false) then G.screen = "world" end
        return
      end
    end
    return
  end
  if G.auto and G.gift_pending and G.screen == "world"
      and in_rect(x, y, 6, 148, 88, 44) then
    local gp = G.gift_pending
    MOOD.buy_gift({frame=gp.frame, price=gp.price, name=gp.name},
      gp.who, true, true)
    return  -- approved, AUTO keeps running
  end
  if G.auto and G.screen == "world"
      and in_rect(x, y, 246, 148, 68, 44) then
    G.screen = "planview"; return  -- PLAN button, AUTO keeps flag
  end
  if G.auto then
    local st = G.plan_stats
    if st and (st.sold > 0 or st.earned > 0
        or G.lazy.breaks > st.breaks0 or G.t - st.t0 > 60) then
      update_board()  -- summary to board, no forced card
    end
    G.auto, G.plan_stats = false, nil
    toast("YOU TAKE OVER")
    return
  end
  if G.screen == "howto" then
    if in_rect(x, y, 96, 168, 128, 48) then
      if G.howto_enter then
        G.howto_enter = false; G.howto_seen = true
        host.kv_set("mf_howto", "1")
        G.screen = "world"; G.auto = false
        if G.first_coin then toast("ANA WANTS YOUR BANANA!")
        elseif muse_on() then
          muse_say(MUSE_CONFIG.dialogue.greeting)
        end
        if G.grade_toast_pending then
          G.grade_toast_pending = false; G.grade_fx_t = 2.6
          toast("SOME FRUIT DROPPED A GRADE")
        end
      else G.screen = "title" end
    end
    return
  end
  if G.screen == "title" then
    if in_rect(x, y, 4, 10, 48, 44) then
      G.howto_enter = false; G.screen = "howto"; return
    elseif in_rect(x, y, 36, 144, 120, 48) and not G.howto_seen then
      G.howto_enter = true; G.screen = "howto"; return
    elseif in_rect(x, y, 36, 144, 120, 48) then G.screen = "world"; G.auto = false
      if G.first_coin then toast("ANA WANTS YOUR BANANA!")
      elseif muse_on() then muse_say(MUSE_CONFIG.dialogue.greeting) end
    elseif in_rect(x, y, 164, 144, 120, 48) then
      enter_auto("auto")  -- daily plan card on first AUTO entry
    end
    if G.screen == "world" and G.grade_toast_pending then
      G.grade_toast_pending = false; G.grade_fx_t = 2.6
      toast("SOME FRUIT DROPPED A GRADE")
    end
    return
  end
  if G.screen == "haggle" then
    for i = 1, 4 do  -- hit 54x80, cards touch but never overlap
      if in_rect(x, y, 98 + (i - 1) * 54, 118, 54, 80) then haggle_move(i); return end
    end
    if in_rect(x, y, 96, 198, 220, 42) then settle() end
    return
  end
  if G.screen == "change" then
    if G.chg.phase == "done" then finish_sale(G.chg.stars); return end
    for i, v in ipairs(COIN_VALS) do  -- hit circle r=23 (46px)
      local cx, cy = coin_pos(i)
      if (x - cx)^2 + (y - cy)^2 < 23^2 then change_coin(v); return end
    end
    return
  end
  if G.screen == "cook" then
    if G.cook.phase == "result" then finish_cook(); return end
    if G.cook.phase == "throw" then return end
    if G.cook.phase == "timing" then cook_result(); return end  -- tap anywhere
    if in_rect(x, y, 242, 27, 74, 46) then G.cook = nil; G.screen = "world"; return end
    if #G.cook.picked >= 2 and in_rect(x, y, 228, 81, 88, 46) then
      G.cook.phase = "throw"; G.cook.t = 0; set_anim("throw", 0.8)
      host.tone(520, 90); return
    end
    if #G.cook.picked < 3 then
      local n = 0
      for _, id in ipairs(ITEM_ORDER) do
        if inv_count(id) > 0 and id ~= "dubious" then
          n = n + 1
          local cx = 52 + ((n - 1) % 5) * 54
          local cy = 149 + math.floor((n - 1) / 5) * 46
          -- count picked-but-not-yet-consumed
          local used = 0
          for _, p in ipairs(G.cook.picked) do if p == id then used = used + 1 end end
          if in_rect(x, y, cx - 27, cy - 22, 54, 44) and inv_count(id) > used then  -- hit 54x44
            G.cook.picked[#G.cook.picked + 1] = id; host.tone(700, 60); return
          end
        end
      end
    end
    return
  end
  if G.screen == "list" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; save(); return end
    local items0 = list_items()
    if #items0 > 5 and in_rect(x, y, 138, 34, 76, 42) then
      G.list_page = (G.list_page + 1) % math.ceil(#items0 / 5)
      host.tone(700, 50); return
    end
    for i = 1, 2 do  -- price steppers hit 46x44 each
      local cx = 108 + (i - 1) * 104
      local sl = G.stall[i]
      if sl.id and in_rect(x, y, cx - 48, 130, 46, 44) then
        sl.mul = clamp(math.floor(((sl.mul or 1) - 0.1) * 10 + 0.5) / 10, 0.5, 2)
        sl.price = math.floor(price_of(sl.id, sl.grade, sl.val) * sl.mul + 0.5)
        host.tone(600, 60); save(); return
      end
      if sl.id and in_rect(x, y, cx + 2, 130, 46, 44) then
        sl.mul = clamp(math.floor(((sl.mul or 1) + 0.1) * 10 + 0.5) / 10, 0.5, 2)
        sl.price = math.floor(price_of(sl.id, sl.grade, sl.val) * sl.mul + 0.5)
        host.tone(800, 60); save(); return
      end
    end
    for i = 1, 2 do  -- slot hit 96x54 (remove)
      local cx = 108 + (i - 1) * 104
      if in_rect(x, y, cx - 48, 74, 96, 54) and G.stall[i].id then
        add_inv(G.stall[i].id, G.stall[i].grade, 1, G.stall[i].due,
          G.stall[i].val, G.stall[i].sp)
        G.stall[i] = {}
        save(); return
      end
    end
    local items = list_items()
    for j = 1, 5 do  -- item hit 54x44
      local id = items[G.list_page * 5 + j]
      local cx = 52 + (j - 1) * 54
      if id and in_rect(x, y, cx - 27, 176, 54, 44) then
        for i = 1, 2 do
          if not G.stall[i].id then
            local g, due, val, sp = take_sell_inv(id)
            G.stall[i] = {id=id, grade=g, due=due, mul=1,
                          val=val, sp=sp, price=price_of(id, g, val)}
            if G.first_coin then
              G.cust_t = math.min(G.cust_t, 1.5)
              toast("CUSTOMER COMING!")
            end
            host.tone(760, 70); save(); return
          end
        end
        toast("STALL FULL (MAX 2)")
      end
    end
    return
  end
  if G.screen == "seeds" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; save(); return end
    for i, id in ipairs(CROPS) do
      local yy = 100 + (i - 1) * 48
      if in_rect(x, y, 209, yy - 22, 72, 44) then  -- BUY hit 72x44
        if G.coins >= CROP_INFO[id].seed then
          G.coins = G.coins - CROP_INFO[id].seed
          G.seeds[id] = G.seeds[id] + 1
          host.tone(880, 70)
        else toast("NOT ENOUGH COINS") end
        return
      end
    end
    return
  end
  if G.screen == "tools" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; save(); return end
    if CAN_PRICE[G.can_tier] and in_rect(x, y, 46, 156, 92, 44) then
      local price = CAN_PRICE[G.can_tier]
      if G.coins >= price then
        G.coins = G.coins - price; G.can_tier = G.can_tier + 1
        G.bucket = can_cap()
        toast(CAN[G.can_tier].name .. " GET!"); host.tone(980, 110); save()
      else toast("NOT ENOUGH COINS") end
      return
    end
    if ROD_PRICE[G.rod_tier] and in_rect(x, y, 182, 156, 92, 44) then
      local price = ROD_PRICE[G.rod_tier]
      if G.coins >= price then
        G.coins = G.coins - price; G.rod_tier = G.rod_tier + 1
        toast(ROD[G.rod_tier].name .. " GET!"); host.tone(980, 110); save()
      else toast("NOT ENOUGH COINS") end
      return
    end
    return
  end
  if G.screen == "plant" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; return end
    for i, id in ipairs(CROPS) do
      local cx = 64 + (i - 1) * 96
      if in_rect(x, y, cx - 44, 74, 88, 116) then
        if G.seeds[id] > 0 then
          do_plant(G.plant_plot or 1, id); G.screen = "world"
        else toast("NO " .. ITEMS[id].name .. " SEEDS") end
        return
      end
    end
    return
  end
  if G.screen == "orders" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; save(); return end
    ensure_orders()
    for i, o in ipairs(G.orders) do
      local yy = 76 + (i - 1) * 52
      if not o.done and in_rect(x, y, 202, yy + 2, 76, 44) then
        if order_have(o) >= o.qty then
          for _ = 1, o.qty do
            -- consume lowest qualifying grade first
            for g = o.grade, 3 do
              if G.inv[o.id][g] > 0 then
                G.inv[o.id][g] = G.inv[o.id][g] - 1
                sync_batches(); break
              end
            end
          end
          o.done = true; G.coins = G.coins + o.reward
          MOOD.friend_add(o.who, "orders")
          toast("ORDER DONE +" .. o.reward); host.tone(980, 120)
          burst(160, 110, 1, 6); save()
        else
          toast("NEED " .. o.qty .. " " .. GRADE_CH[o.grade] ..
                " " .. ITEMS[o.id].name)
          host.tone(300, 90)
        end
        return
      end
    end
    return
  end
  if G.screen == "decor" then
    if in_rect(x, y, 218, 32, 74, 44) then G.screen = "world"; save(); return end
    local rot = decor_rotation()
    for i, f in ipairs(rot) do
      local cx = 92 + (i - 1) * 136
      if not G.owned[f.id] and in_rect(x, y, cx - 38, 158, 76, 44) then
        local price = furn_price(f)
        if G.coins >= price then
          G.coins = G.coins - price; G.owned[f.id] = true
          toast("BOUGHT " .. f.name .. "!"); host.tone(980, 110); save()
        else toast("NOT ENOUGH COINS") end
        return
      end
    end
    return
  end
  if G.screen == "interior" then
    local function cycle_slot()
      local kind, idx = G.room.sel, G.room.sel_i
      local slots = kind == "wall" and G.room.wall or G.room.floor_slots
      local options = {""}
      for _, f in ipairs(FURN) do
        if f.kind == kind and G.owned[f.id] then options[#options + 1] = f.id end
      end
      local cur = 1
      for i, id in ipairs(options) do if id == slots[idx] then cur = i end end
      slots[idx] = options[cur % #options + 1]
      toast(slots[idx] == "" and "SLOT EMPTY"
        or FURN_BY_ID[slots[idx]].name)
      host.tone(760, 70); save()
    end
    if in_rect(x, y, 6, 194, 76, 44) then
      G.screen = "world"; G.room.visit_msg = ""; save(); return
    elseif in_rect(x, y, 86, 194, 76, 44) then  -- COLOR
      if G.room.sel == "wall" then
        local i = G.room.sel_i
        G.room.wall_col[i] = (G.room.wall_col[i] + 1) % 3
      else
        local i = G.room.sel_i
        G.room.floor_col[i] = (G.room.floor_col[i] + 1) % 3
      end
      host.tone(700, 60); save(); return
    elseif in_rect(x, y, 166, 194, 76, 44) then  -- STYLE
      if G.room.sel == "wall" then
        G.room.wallpaper = G.room.wallpaper % 3 + 1
        toast("WALLPAPER " .. G.room.wallpaper)
      else
        G.room.floor = G.room.floor % 3 + 1
        toast("FLOOR " .. G.room.floor)
      end
      host.tone(700, 60); save(); return
    elseif in_rect(x, y, 238, 194, 76, 44) then  -- CHANGE
      cycle_slot(); return
    end
    for i = 1, 3 do  -- wall slot hit 76x56
      local cx = 56 + (i - 1) * 104
      if in_rect(x, y, cx - 38, 80, 76, 56) then
        G.room.sel, G.room.sel_i = "wall", i; cycle_slot(); return
      end
    end
    for i = 1, 4 do  -- floor slot hit 76x48 (above button bar)
      local cx = 44 + (i - 1) * 78
      if in_rect(x, y, cx - 38, 146, 76, 48) then
        G.room.sel, G.room.sel_i = "floor", i; cycle_slot(); return
      end
    end
    return
  end
  if G.screen == "world" and G.fish_phase == "struggle" then
    G.fish_phase, G.fish_t = "", 0
    if host.rand(100) <= ROD[G.rod_tier].catch then
      MOOD.catch_fish(); save()
    else
      toast("IT ESCAPED!"); muse_say("SO CLOSE...")
    end
    return
  end
  -- world: bubble tap
  local b = G.bubble
  if b then
    local act = nil
    if b.w then
      if in_rect(x, y, b.x - b.w / 2, b.y - b.h / 2, b.w, b.h) then act = b.act end
    elseif (x - b.x)^2 + (y - b.y)^2 < b.r^2 then act = b.act
    elseif b.x2 and (x - b.x2)^2 + (y - b.y2)^2 < b.r^2 then act = b.act2 end
    if act == "plant" then G.plant_plot = b.plot; G.screen = "plant"
    elseif act == "water" then do_water(b.plot)
    elseif act == "pick" then do_pick(b.plot)
    elseif act == "bonk" then do_bonk()
    elseif act == "shake" then do_shake()
    elseif act == "cook" then start_cook()
    elseif act == "board" then G.screen = "report"
    elseif act == "home" then enter_interior()
    elseif act == "orders" then ensure_orders(); G.screen = "orders"
    elseif act == "decor" then G.screen = "decor"
    elseif act == "request" then MOOD.tap_request()
    elseif act == "buybanana" then
      if G.coins >= 40 then
        G.coins = G.coins - 40; add_inv("banana", 2, 1)
        toast("BOUGHT BANANA -40"); host.tone(880, 80); save()
      else toast("NOT ENOUGH COINS") end
    elseif act == "drink" then MOOD.buy_treat("drink", false)
    elseif act == "snack" then MOOD.buy_treat("snack", false)
    elseif act == "gift" then G.screen = "gift"
    elseif act == "list" then G.screen = "list"
    elseif act == "seeds" then G.screen = "seeds"
    elseif act == "haggle" then start_haggle()
    elseif act == "chat" then
      set_anim("talk", 2.2)
      local line = "TRY PUMPKIN + PEACH..."
      if muse_on() then
        G.chat_i = (G.chat_i or 0) + 1
        local lines = {}
        for _, v in pairs(MUSE_CONFIG.dialogue.villager) do
          lines[#lines + 1] = v
        end
        table.sort(lines)
        if #lines > 0 then line = lines[(G.chat_i - 1) % #lines + 1] end
      end
      toast(line); host.tone(700, 80)
    elseif act == "fetch" then fill_bucket(); set_anim("carry", 1.6)
    elseif act == "tools" then G.screen = "tools"
    elseif act == "fish" then
      G.face = 1  -- face the water
      G.fish_phase = "wait"
      G.fish_t = ROD[G.rod_tier].bite + host.rand(6)
      G.fish_cast_t = 0
      toast("CAST... WAIT FOR A BITE")
    end
  end
end

-- ---------- main loop ----------
local function update_clock()
  local now, real, hh = read_clock()
  if G.now_s and real ~= G.clock_real then
    -- clock source appeared/vanished: re-base dues by remaining
    -- time so nothing instantly drops or freezes forever
    for _, id in ipairs(ITEM_ORDER) do
      for _, b in ipairs(G.batches[id]) do
        if b.g > 1 then
          b.due = now + clamp(b.due - G.now_s, 0, DAY_S)
        end
      end
    end
    for i = 1, 2 do
      local sl = G.stall[i]
      if sl and sl.id and sl.grade > 1 and sl.due then
        sl.due = now + clamp(sl.due - G.now_s, 0, DAY_S)
      end
    end
  end
  G.now_s, G.clock_real, G.hour = now, real, hh
  -- clock set backwards: cap remaining freshness at one day
  for _, id in ipairs(ITEM_ORDER) do
    for _, b in ipairs(G.batches[id]) do
      if b.g > 1 and b.due > now + DAY_S then b.due = now + DAY_S end
    end
  end
  for i = 1, 2 do
    local sl = G.stall[i]
    if sl and sl.id and sl.grade > 1 and sl.due
        and sl.due > now + DAY_S then sl.due = now + DAY_S end
  end
  apply_aging()
  ensure_orders()
  G.market_open = G.hour >= 8 and G.hour < 20
end
local function update(dt)
  G.t = G.t + dt; G.act_t = G.act_t + dt; update_fx(dt)
  if G.toast_t > 0 then G.toast_t = G.toast_t - dt end
  if G.say_t > 0 then G.say_t = G.say_t - dt end
  if G.grade_fx_t > 0 then G.grade_fx_t = G.grade_fx_t - dt end
  if G.tool_fx.t > 0 then G.tool_fx.t = G.tool_fx.t - dt end
  if G.anim.t < G.anim.dur then G.anim.t = G.anim.t + dt end
  if G.fish_t > 0 then G.fish_cast_t = G.fish_cast_t + dt end
  if G.room.visit_t > 0 then
    G.room.visit_t = G.room.visit_t - dt
    if G.room.visit_t <= 0 then G.room.visit_msg = "" end
  end
  update_clock()
  MOOD.update_request(dt)
  if G.snapshot_dirty then
    G.snapshot_dirty = false; report_state("request")
  end
  poll_plan_response()
  if G.screen == "plan" and G.plan_card_t > 0 then
    G.plan_card_t = G.plan_card_t - dt
    if G.plan_card_t <= 0 then
      G.plan_decided, G.plan_active, G.plan_pending = true, false, false
      toast("PLAN SKIPPED - FREE AUTO")
      start_auto_session()
    end
  end
  if G.treat.t > 0 then G.treat.t = G.treat.t - dt end
  if G.treat_next > 0 then G.treat_next = G.treat_next - dt end
  MOOD.ensure_spend_day()
  if G.screen == "world" and G.auto then
    local entry = sched_entry()
    local resting = G.lazy.t > 0 or (entry and
      (entry.action == "sleep" or entry.action == "greet"
       or entry.action == "fish" or entry.action == "stroll"))
      or (G.ai.job and (G.ai.job.act == "fish"
       or G.ai.job.act == "stroll" or G.ai.job.act == "treat"
       or G.ai.job.act == "gift"))
    if resting then
      -- rest drifts to middle only, never past it
      if G.mood < 50 then G.mood = math.min(50, G.mood + dt / 60)
      elseif G.mood > 50 then G.mood = math.max(50, G.mood - dt / 60) end
    elseif G.moving or G.ai.job then
      G.mood_work_t = G.mood_work_t + dt
      if G.mood_work_t >= 30 then  -- eval: 120s never reached treat threshold in a session
        G.mood_work_t = G.mood_work_t - 30
        G.mood = clamp(G.mood - 1, 0, 100)
      end
    end
  end
  if G.screen == "world" and G.auto then
    if G.prev_hour < 21 and G.hour >= 21 and G.plan_stats then
      update_board()  -- evening: board only, AUTO keeps running
      G.plan_stats = {earned=0, sold=0, list_value=0, drops=0,
        breaks0=G.lazy.breaks, mistakes0=G.lazy.mistakes,
        orders0=orders_done_n(), coins0=G.coins, t0=G.t}
    elseif G.hour >= 6 and G.plan_day ~= day_number() then
      enter_auto("morning")  -- morning while on: new day plan
    end
  end
  G.prev_hour = G.hour
  -- crops grow (watered = faster, care feeds grade odds)
  for i = 1, 12 do
    local pl = G.plots[i]
    if pl.crop and pl.stage < 2 then
      pl.timer = pl.timer + dt * (pl.watered and 1 or 0.35)
      if pl.timer > CROP_INFO[pl.crop].stage_s then
        pl.timer = 0; pl.stage = pl.stage + 1; pl.watered = false
      end
    end
  end
  if G.tree_t > 0 then G.tree_t = G.tree_t - dt end
  if G.last_fish_t > 0 then G.last_fish_t = G.last_fish_t - dt end
  if G.fish_t > 0 then
    G.face = 1
    G.fish_t = G.fish_t - dt
    if G.fish_t <= 0 then
      if G.fish_phase == "wait" then
        G.fish_phase, G.fish_t = "struggle", 3.5
        toast("IT'S BITING! TAP TO REEL!")
        muse_say("NOW!")
      elseif G.fish_phase == "struggle" then
        G.fish_phase = ""
        toast("IT ESCAPED..."); muse_say("TOO SLOW...")
      end
    end
  end
  -- bunny pest
  if not G.bunny then
    G.bunny_t = G.bunny_t - dt
    if G.bunny_t <= 0 then
      local ripe = {}
      for i = 1, 12 do
        if G.plots[i].crop and G.plots[i].stage >= 2 then
          ripe[#ripe + 1] = i
          if G.plots[i].crop == "strawberry" then
            ripe[#ripe + 1] = i  -- berry magnet
          end
        end
      end
      if #ripe > 0 then
        G.bunny = {plot=ripe[host.rand(#ripe)], t=45}
        toast("BUNNY IN THE FIELD!")
      end
      G.bunny_t = 75
    end
  else
    G.bunny.t = G.bunny.t - dt
    if G.bunny.t <= 0 then
      local pl = G.plots[G.bunny.plot]
      if pl.crop then pl.stage = 1; pl.care = 0 end
      toast("BUNNY ATE A CROP!"); G.bunny = nil; G.bunny_t = 150
    end
  end
  -- customer
  if G.screen == "world" then
    if not G.cust then
      G.cust_t = G.cust_t - dt
      if G.cust_t <= 0 then
        if (G.market_open or G.first_coin)
            and stall_has_items() then spawn_customer() end
        G.cust_t = cust_interval()
      end
    elseif G.cust.state == "walk" then
      G.cust.x = G.cust.x - 55 * dt
      if G.cust.x <= X_STALL + 64 then G.cust.state = "wait" end
    elseif G.cust.state == "wait" and not G.auto then
      G.cust.wait = G.cust.wait - dt
      if G.cust.wait <= 0 then G.cust = nil; G.cust_t = cust_interval(); toast("CUSTOMER LEFT") end
    end
  end
  if G.screen == "haggle" and G.hag then
    if G.hag.flash > 0 then G.hag.flash = G.hag.flash - dt end
    G.hag.will_disp = G.hag.will_disp
      + (clamp(G.hag.will, 0, 100) - G.hag.will_disp) * math.min(1, dt * 7)
  end
  if G.screen == "change" and G.chg then
    if G.chg.fly then
      G.chg.fly.t = G.chg.fly.t + dt
      if G.chg.fly.t > 0.55 then G.chg.fly = nil; burst(128, 138, 3, 3) end
    end
    if G.chg.phase == "done" then
      G.chg.done_t = G.chg.done_t - dt
      if G.chg.done_t <= 0 then finish_sale(G.chg.stars) end
    else
      G.chg.t = G.chg.t - dt
      if G.chg.t <= 0 then
        G.chg.stars = 2; G.chg.phase = "done"; G.chg.done_t = 2.0
      end
    end
  end
  if G.screen == "cook" and G.cook then
    if G.cook.phase == "throw" then
      G.cook.t = G.cook.t + dt
      if G.cook.t >= 1.35 then
        G.cook.phase = "timing"; G.cook.needle = 0; G.cook.dir = 1
      end
    elseif G.cook.phase == "timing" then
      G.cook.needle = G.cook.needle + G.cook.dir * dt * 85
      if G.cook.needle > 100 then G.cook.needle = 100; G.cook.dir = -1 end
      if G.cook.needle < 0 then G.cook.needle = 0; G.cook.dir = 1 end
    elseif G.cook.phase == "result" then
      G.cook.t = G.cook.t - dt
      if G.cook.t <= 0 then finish_cook() end
    end
  end
  -- movement: hold edge (touch) or LEFT/RIGHT zones (buttons)
  G.moving = false
  if G.screen == "world" and not G.auto then
    local tx, _, down = host.touch()
    local btn = host.buttons()
    local dir = 0
    if down and tx < 48 then dir = -1
    elseif down and tx > 272 then dir = 1
    elseif btn % 8 >= 4 then dir = -1       -- LEFT=4
    elseif math.floor(btn / 8) % 2 == 1 then dir = 1 end  -- RIGHT=8
    if dir ~= 0 then
      G.face = dir; G.moving = true
      G.px = clamp(G.px + dir * 92 * dt, 40, WORLD - 60)
    end
  elseif G.screen == "world" and G.auto then
    ai_step(dt)
  end
  local target = clamp(G.px - 150 + G.face * 24, 0, WORLD - W)
  G.cam = G.cam + (target - G.cam) * math.min(1, dt * 5)
end

function frame(dt_ms)
  local dt = math.min(dt_ms, 100) / 1000
  local tx, ty = host.tap()
  if tx then handle_tap(tx, ty) end
  update(dt)
  if G.screen == "title" then draw_title()
  elseif G.screen == "howto" then draw_howto()
  elseif G.screen == "plan" then draw_plan()
  elseif G.screen == "planview" then draw_planview()
  elseif G.screen == "report" then draw_report()
  elseif G.screen == "haggle" then draw_haggle()
  elseif G.screen == "change" then draw_change()
  elseif G.screen == "cook" then draw_cook()
  elseif G.screen == "list" then draw_list()
  elseif G.screen == "seeds" then draw_seeds()
  elseif G.screen == "tools" then draw_tools()
  elseif G.screen == "plant" then draw_plant()
  elseif G.screen == "orders" then draw_orders()
  elseif G.screen == "decor" then draw_decor()
  elseif G.screen == "gift" then draw_gift()
  elseif G.screen == "interior" then draw_interior()
  else draw_world() end
  if G.screen ~= "world" then draw_fx() end
end
