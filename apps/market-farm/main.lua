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
local WORLD = 2620  -- v0.19.8 spread layout, lot past lake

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
    villager = {  -- legacy lines; pack below wins when present
      ana  = "ANA: TRY PUMPKIN + PEACH!",
      girl = "GIRL: YOUR STALL LOOKS GREAT!",
    },
    -- daily dialogue pack override shape (v0.18): per character
    -- id, per tier, up to 3 lines + one recipe hint. Placeholders
    -- {buys} {gifts} {orders} {gift} {room} {tier} are filled
    -- from villager memory. A plan response may carry the same
    -- shape as dialogue_pack; game sanitizes length/count.
    pack = nil,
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
  pumpkin={name="PUMPKIN", price=100, col=0xF7A04A},
  carrot={name="CARROT", price=45, col=0xF28C28},
  strawberry={name="BERRY", price=80, col=0xF26076},
  peach={name="PEACH", price=70, col=0xF9A8B8},
  fish={name="FISH", price=50, col=0x8ED8F2},
  pie={name="PIE", price=300, col=0xF7A84E},
  jam={name="JAM", price=240, col=0xE84A6A},
  soup={name="SOUP", price=200, col=0xF28C28},
  stew={name="STEW", price=220, col=0xC98A5A},
  dubious={name="DUBIOUS", price=20, col=0x9AB86A},
  banana={name="BANANA", price=60, col=0xF7D93A},
  -- v0.18 appended AFTER banana: every old index stays valid.
  -- Code-drawn pixel icons (sprite cap 24 is full, no new files).
  apple={name="APPLE", price=50, col=0xE84A4A},
  orange={name="ORANGE", price=50, col=0xF28C28},
  lemon={name="LEMON", price=45, col=0xF7D93A},
  melon={name="MELON", price=90, col=0x4E9A52},
  grape={name="GRAPE", price=70, col=0x8A5AC8},
  tomato={name="TOMATO", price=45, col=0xE84A3A},
  corn={name="CORN", price=55, col=0xF7C93A},
  eggplant={name="EGGPLANT", price=60, col=0x6A3A9A},
  milk={name="MILK", price=40, col=0xFFF6E3},
  juice={name="JUICE", price=35, col=0xF7A04A},
  soda={name="SODA", price=30, col=0x2EB8A8},
}
local ITEM_ORDER = {"pumpkin","carrot","strawberry","peach","fish",
  "pie","jam","soup","stew","dubious","banana",
  "apple","orange","lemon","melon","grape","tomato","corn",
  "eggplant","milk","juice","soda"}
local CROPS = {"pumpkin","carrot","strawberry","banana"}
-- crop identity: carrot fast/cheap, berry medium + bunny magnet,
-- pumpkin slow/rich. stage_s = seconds per stage when watered.
-- v0.19.3 balance (Expert): net coins/min within ~10% across
-- crops (was pumpkin 24.5 vs carrot 15 / banana 14): pumpkin
-- 100-30 over 220s=19.1, carrot 45-15/100s=18.0, berry
-- 80-35/150s=18.0, banana 60-15/150s=18.0. Identity stays
-- speed/ticket/bunny, not a strictly-best crop.
local CROP_INFO = {
  pumpkin={seed=30, stage_s=110}, carrot={seed=15, stage_s=50},
  strawberry={seed=35, stage_s=75}, banana={seed=15, stage_s=75},
}
local RECIPES = {
  {a="pumpkin", b="peach", out="pie"},
  {a="carrot", b="strawberry", out="soup"},
  {a="strawberry", b="peach", out="jam"},
  {a="fish", b="carrot", out="stew"},
  {a="pumpkin", b="carrot", out="soup"},
  {a="tomato", b="corn", out="soup"},
  {a="eggplant", b="tomato", out="stew"},
  {a="grape", b="apple", out="jam"},
  {a="banana", b="milk", out="juice"},
}
local GRADE_MUL = {0.5, 1, 2}          -- C, B, A
local GRADE_COL = {0xB8B8B8, 0x4A90D9, 0xFFD93A}
local GRADE_CH = {"C", "B", "A"}
local PERS = {"COLLECTOR", "FOODIE", "BARGAIN", "PROUD"}
local PERS_ICON = {"*", "H", "$", "!"}

-- world layout (x positions). v0.19.8 (Lin): buildings
-- spread so no two fronts are within ~40px (actual gaps
-- 54-82px street/village); character + bubble fit between.
-- fronts: stall +-52, snack +-44, round +-40, aframe +-44,
-- wide +-61, mushroom +-59, lot +-72, lake water x-24..
local X_HOUSE, X_FARM, X_TREE = 90, 215, 990
local X_BTREE = 900  -- banana tree, wide house / peach gap
local X_STALL, X_SEED, X_DECOR, X_SNACK = 1130, 1300, 1470, 1620
local X_VHOUSE, X_AFRAME, X_LAKE = 1770, 1910, 2060
local X_LOT = 2480  -- first wasteland lot, past the lake shore

G = {
  screen="title", auto=false, t=0, cam=0, px=140, face=1,
  moving=false, act_t=0, coins=200, bucket=4, can_tier=0, rod_tier=0,
  anim={name="", t=0, dur=0}, fish_cast_t=0,
  tool_fx={kind="", t=0, plot=0}, rating=0, sales=0,
  toast="", toast_t=0, hour=10, market_open=true,
  inv={}, seeds={pumpkin=4, carrot=4, strawberry=4, banana=1},
  plots={}, stall={{},{}}, recipes={},  -- max 2 goods/stall (Lin): NPC stays visible
  cust=nil, cust_t=8, bunny=nil, bunny_t=90, tree_t=0,
  btree_planted=false, btree_t=0,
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
  mood=50, mood_work_t=0, spend_day=-1, spend_today=0, treat_next=5,
  spend_log={}, treat={kind="", t=0},
  gift_frame=0, gift_who="", gift_n=0, gift_day=-1,
  gift_pending=nil, fish_phase="", fish_species={}, last_fish="", last_fish_t=0,
  grade_fx_t=0, downgraded=0, grade_toast_pending=false,
  first_coin=false, first_stall=false,
  request=nil, stall_hint_t=0, friend={},
  -- v0.18 first lot: state 0 wasteland 1 reclaimed 2 scaffold 3 done
  lot={state=0, house="", resident="", decor_mask=0, decor_n=0,
       scaffold_day=-1, finish_day=-1, last_decor_day=-1,
       proposal_day=-1, save_goal=0},
  build=nil, chat_n={}, dialogue_pack=nil, last_dialogue=nil,
  last_friend_gift="", lot_note="", lot_toast="",
  trend_item="", weather_name="sunny", weather_code=0,
  morning_toast=false, day_seen=-1, cook_page=0,
  seed_qty=1, list_price=0, orders_page=0, room_mode="floor",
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
  {name="CRUCIAN CARP", icon="carp", rarity="COMMON", w=45, price=70, size="18CM", col=0xC8A878},
  {name="BLACK BASS", icon="bass", rarity="COMMON", w=30, price=110, size="32CM", col=0x5A7A4A},
  {name="CATFISH", icon="catfish", rarity="UNCOMMON", w=15, price=170, size="55CM", col=0x5E6E7E},
  {name="GOLDFISH", icon="goldfish", rarity="RARE", w=7, price=320, size="12CM", col=0xF28C28},
  {name="KOI", icon="koi", rarity="RARE", w=3, price=520, size="48CM", col=0xF2E3BC},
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
G.qa_mood = MOOD  -- sim/QA assertions (lot/memory/trend)
function MOOD.ensure_spend_day()
  local d = math.floor((G.now_s or 0) / 86400)
  if G.spend_day ~= d then
    G.spend_day, G.spend_today, G.spend_log = d, 0, {}
  end
end
function MOOD.spend_cap()
  -- Expert: gift must be reachable day 1 (cheapest gift 35);
  -- cap floor 35, ceiling 60, plan may raise within ceiling
  if G.plan_active and G.plan and G.plan.spend_cap then
    return clamp(math.max(35, math.floor(G.plan.spend_cap)), 0, 60)
  end
  return clamp(math.max(35, math.floor(G.coins * 0.10)), 0, 60)
end
function MOOD.savings_reserve()
  local reserve = G.lot.save_goal or 0  -- SAVE INSTEAD goal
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
  -- "player" is the hero slot, never its own twin (seller mark bug)
  return id ~= nil and string.lower(id) ~= "player"
    and MOOD.player_id() == string.lower(id)
end
function MOOD.npc_name(id)
  local name = string.upper(id or "")
  if MOOD.is_twin(id) then return name .. " II" end
  return name
end
local daily_pick, day_number  -- fwd (defined with orders)
function MOOD.friend_entry(id)
  id = string.lower(id or "")
  if not G.friend[id] then
    G.friend[id] = {buys=0, gifts=0, orders=0, room=0,
                    last_gift="", gift_day=-1}
  end
  local f = G.friend[id]
  f.room = f.room or 0; f.last_gift = f.last_gift or ""
  f.gift_day = f.gift_day or -1
  return f
end
function MOOD.friend_tier(id)
  local f = MOOD.friend_entry(id)
  local n = f.buys + f.orders + f.gifts * 2
    + (f.room >= 3 and 1 or 0)
  if n >= 6 then return "friend" end
  if n >= 2 then return "regular" end
  return "stranger"
end
function MOOD.save_friend()
  -- mf_friend v2: id:buys,gifts,orders,room,last_gift,gift_day
  -- (old 3-field entries still load; "-" = no gift yet)
  local parts = {}
  for id, f in pairs(G.friend) do
    MOOD.friend_entry(id)
    parts[#parts + 1] = id .. ":" .. f.buys .. ","
      .. f.gifts .. "," .. f.orders .. "," .. f.room .. ","
      .. (f.last_gift ~= "" and f.last_gift or "-")
      .. "," .. f.gift_day
  end
  table.sort(parts)
  host.kv_set("mf_friend", table.concat(parts, ";"))
end
function MOOD.load_friend()
  G.friend = {}
  local raw = host.kv_get("mf_friend") or ""
  for entry in string.gmatch(raw, "[^;]+") do
    local id, rest = string.match(entry, "^([%a_]+):(.*)$")
    if id then
      local f = {}
      for v in string.gmatch(rest, "[^,]+") do f[#f + 1] = v end
      G.friend[id] = {buys=tonumber(f[1]) or 0,
        gifts=tonumber(f[2]) or 0, orders=tonumber(f[3]) or 0,
        room=tonumber(f[4]) or 0,
        last_gift=(f[5] and f[5] ~= "-") and f[5] or "",
        gift_day=tonumber(f[6]) or -1}
    end
  end
end
function MOOD.friend_add(id, kind, extra)
  local f = MOOD.friend_entry(id)
  f[kind] = (f[kind] or 0) + 1
  if kind == "gifts" and extra then f.last_gift = extra end
  MOOD.save_friend()
end
function MOOD.record_room(id, stars)
  local f = MOOD.friend_entry(id)
  if stars > f.room then f.room = stars; MOOD.save_friend() end
  return f.room
end
-- Villager memory dialogue (v0.18): tier lines carry memory
-- codes; recipe hints are regular+ only; friends occasionally
-- gift back. Daily pack = fallback table, overridden by
-- MUSE_CONFIG.dialogue.pack or a plan dialogue_pack.
local DIALOGUE_FALLBACK = {
  ana={stranger={"ANA: HI! NEW FACE AROUND HERE?"},
       regular={"ANA: BOUGHT {buys} FROM YOU SO FAR!",
                "ANA: {buys} BUYS - REGULAR NOW!"},
       friend={"ANA: MY FRIEND! LOVED THE {gift}.",
               "ANA: {buys} BUYS AND COUNTING, FRIEND!"},
       hint="ANA: TRY PUMPKIN + PEACH = PIE!"},
  girl={stranger={"GIRL: OH! HELLO THERE."},
        regular={"GIRL: YOUR STALL LOOKS GREAT!",
                 "GIRL: {orders} ORDERS DONE, THANKS!"},
        friend={"GIRL: BEST FRIEND PRICES FOR ME?",
                "GIRL: THE {gift} STILL MAKES ME SMILE."},
        hint="GIRL: BERRY + PEACH MAKES JAM!"},
  mapupu={stranger={"MAPUPU: ...HI. SNACKS?"},
          regular={"MAPUPU: BOUGHT {buys} THINGS. YUM.",
                   "MAPUPU: ROOM {room} STARS, COZY."},
          friend={"MAPUPU: FRIEND! {gift} WAS BEST.",
                  "MAPUPU: YOU, ME, SNACKS FOREVER."},
          hint="MAPUPU: FISH + CARROT = STEW!"},
}
function MOOD.sanitize_dialogue_pack(p)
  if type(p) ~= "table" then return nil end
  local out = {}
  for _, who in ipairs({"ana", "girl", "mapupu"}) do
    local src = p[who]
    if type(src) == "table" then
      local e = {}
      for _, tier in ipairs({"stranger", "regular", "friend"}) do
        if type(src[tier]) == "table" then
          local lines = {}
          for _, l in ipairs(src[tier]) do
            if type(l) == "string" and l ~= "" then
              lines[#lines + 1] = string.sub(l, 1, 40)
            end
            if #lines >= 3 then break end
          end
          if #lines > 0 then e[tier] = lines end
        end
      end
      if type(src.hint) == "string" and src.hint ~= "" then
        e.hint = string.sub(src.hint, 1, 40)
      end
      if next(e) then out[who] = e end
    end
  end
  return next(out) and out or nil
end
function MOOD.dialogue_for(who)
  who = string.lower(who or "ana")
  local base = DIALOGUE_FALLBACK[who] or DIALOGUE_FALLBACK.ana
  local over = (G.dialogue_pack and G.dialogue_pack[who])
    or (muse_on() and MUSE_CONFIG.dialogue
        and MUSE_CONFIG.dialogue.pack
        and MUSE_CONFIG.dialogue.pack[who]) or nil
  if not over then return base end
  return {stranger=over.stranger or base.stranger,
          regular=over.regular or base.regular,
          friend=over.friend or base.friend,
          hint=over.hint or base.hint}
end
function MOOD.villager_line(who)
  who = string.lower(who or "ana")
  local f = MOOD.friend_entry(who)
  local tier = MOOD.friend_tier(who)
  G.chat_n[who] = (G.chat_n[who] or 0) + 1
  local n = G.chat_n[who]
  local pack = MOOD.dialogue_for(who)
  local line, is_hint = nil, false
  if G.lot.state == 3 and G.lot.resident == who
      and G.lot.decor_n > 0 and n % 4 == 3 then
    line = MOOD.npc_name(who) .. ": I ADDED "
      .. MOOD.LOT_DECOR[G.lot.decor_n].name .. "!"
  elseif tier ~= "stranger" and n % 3 == 2 and pack.hint then
    line, is_hint = pack.hint, true  -- hints gated regular+
  else
    local lines = pack[tier] or pack.stranger
    line = lines[(n - 1) % #lines + 1]
  end
  line = string.gsub(line, "{buys}", tostring(f.buys))
  line = string.gsub(line, "{gifts}", tostring(f.gifts))
  line = string.gsub(line, "{orders}", tostring(f.orders))
  line = string.gsub(line, "{room}", tostring(f.room))
  line = string.gsub(line, "{tier}", string.upper(tier))
  line = string.gsub(line, "{gift}",
    f.last_gift ~= "" and f.last_gift or "GIFT")
  G.last_dialogue = {who=who, tier=tier, buys=f.buys,
    gifts=f.gifts, orders=f.orders, room=f.room,
    last_gift=f.last_gift, hint=is_hint and 1 or 0, line=line}
  return line
end
function MOOD.friend_gift_due(who, day)
  -- occasional: deterministic ~1 day in 3, friends only
  if MOOD.friend_tier(who) ~= "friend" then return false end
  local h = 0
  for i = 1, #who do h = h + string.byte(who, i) * i end
  return daily_pick(day, 300 + h, 3) == 1
end
function MOOD.maybe_friend_gift(who)
  who = string.lower(who or "ana")
  local f = MOOD.friend_entry(who)
  local day = day_number()
  G.last_friend_gift = ""
  if f.gift_day == day then return nil end
  if not MOOD.friend_gift_due(who, day) then return nil end
  local items = {"apple", "peach", "juice", "grape"}
  local item = items[daily_pick(day, 340, #items)]
  f.gift_day = day; MOOD.save_friend()
  add_inv(item, 2, 1)
  G.last_friend_gift = item
  return item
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
function MOOD.perk_next()
  if G.rating < 3 then return 3, "CUSTOMERS+" end
  if G.rating < 4 then return 4, "TIP+10% FAST" end
  if G.rating < 4.5 then return 4.5, "ORDER+ DECOR-" end
  return 5, "MAX PERK"
end
function MOOD.perk_progress()
  local nxt, name = MOOD.perk_next()
  local prev = nxt == 3 and 0 or nxt == 4 and 3 or nxt == 4.5 and 4 or 4.5
  local frac = clamp((G.rating - prev) / math.max(0.1, nxt - prev), 0, 1)
  return nxt, name, frac
end
function MOOD.rating_label()
  if (G.sales or 0) <= 0 then return "NEW" end
  return string.format("%.1f", G.rating)
end
local function perk_label()
  local nxt, name = MOOD.perk_next()
  if G.rating >= 4.5 then return "PERK ORDER+ DECOR- MAX"
  else return string.format("PERK RATING %s NEXT %.1f %s",
    MOOD.rating_label(), nxt, name) end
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
day_number = function() return math.floor((G.now_s or 0) / 86400) end
daily_pick = function(day, salt, n)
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
-- Daily trend + weather (v0.18): deterministic per day, no
-- reroll on reopen. Trend item: customers prefer it (slot
-- attraction x1.8) and haggle willingness +12. Rain auto-
-- waters every planted plot; cloudy is visual + hint only.
local TREND_POOL = {"pumpkin","carrot","strawberry","peach","fish",
  "banana","apple","orange","lemon","melon","grape","tomato",
  "corn","eggplant","juice","soda","milk","pie","jam","soup","stew"}
function MOOD.day_info(day)
  local trend = TREND_POOL[daily_pick(day, 107, #TREND_POOL)]
  local w = daily_pick(day, 214, 10)
  local weather = w <= 5 and "sunny" or w <= 8 and "cloudy" or "rain"
  return trend, weather, weather == "rain" and 2
    or weather == "cloudy" and 1 or 0
end
function MOOD.refresh_day()
  local trend, weather, code = MOOD.day_info(day_number())
  G.trend_item, G.weather_name, G.weather_code = trend, weather, code
  return trend, weather
end
function MOOD.planning_hint()
  local t = ITEMS[G.trend_item] and ITEMS[G.trend_item].name or "?"
  if G.weather_name == "rain" then
    return "RAIN WATERS PLOTS - LIST " .. t
  elseif G.weather_name == "cloudy" then
    return "CLOUDY - FISH? LIST " .. t
  end
  return "WATER EARLY - LIST " .. t
end
function MOOD.morning_line()
  return "TREND " .. ITEMS[G.trend_item].name .. " - "
    .. string.upper(G.weather_name) .. " TODAY"
end
-- First lot (v0.18): reclaim 400 -> build house 800 -> scaffold
-- -> finished next open/day. Resident self-decorates exterior
-- slots, one piece every 2-3 days on open, cap 5, announced.
MOOD.LOT_HOUSES = {
  {id="round", name="ROUND", sprite="house_round"},
  {id="wide", name="WIDE", sprite="house_wide"},
  {id="aframe", name="AFRAME", sprite="house_aframe"},
  {id="mushroom", name="MUSHROOM", sprite="house_mushroom"},
}
MOOD.LOT_RESIDENTS = {"ana", "girl", "mapupu"}
MOOD.LOT_DECOR = {
  {id="flower", name="FLOWER BOX"}, {id="lamp", name="LAMP"},
  {id="fence", name="FENCE"}, {id="banner", name="BANNER"},
  {id="gnome", name="GNOME"},
}
MOOD.RECLAIM_COST, MOOD.BUILD_COST = 400, 800
function MOOD.lot_house(id)
  for _, h in ipairs(MOOD.LOT_HOUSES) do
    if h.id == id then return h end
  end
  return nil
end
function MOOD.save_lot()
  local l = G.lot
  host.kv_set("mf_lot", table.concat({l.state,
    l.house ~= "" and l.house or "-", 
    l.resident ~= "" and l.resident or "-",
    l.decor_mask, l.decor_n, l.scaffold_day, l.finish_day,
    l.last_decor_day, l.proposal_day, l.save_goal}, ","))
end
function MOOD.load_lot()
  local raw = host.kv_get("mf_lot") or ""
  local f = {}
  for v in string.gmatch(raw, "[^,]+") do f[#f + 1] = v end
  if #f < 1 then return end
  local l = G.lot
  l.state = clamp(tonumber(f[1]) or 0, 0, 3)
  l.house = (f[2] and f[2] ~= "-") and f[2] or ""
  l.resident = (f[3] and f[3] ~= "-") and f[3] or ""
  l.decor_mask = tonumber(f[4]) or 0
  l.decor_n = clamp(tonumber(f[5]) or 0, 0, 5)
  l.scaffold_day = tonumber(f[6]) or -1
  l.finish_day = tonumber(f[7]) or -1
  l.last_decor_day = tonumber(f[8]) or -1
  l.proposal_day = tonumber(f[9]) or -1
  l.save_goal = tonumber(f[10]) or 0
  if l.state >= 2 and not MOOD.lot_house(l.house) then
    l.state, l.house, l.resident = 1, "", ""
  end
end
function MOOD.lot_cost()
  if G.lot.state == 0 then
    return MOOD.RECLAIM_COST + MOOD.BUILD_COST end
  if G.lot.state == 1 then return MOOD.BUILD_COST end
  return 0
end
function MOOD.validate_build_proposal(p)
  -- Muse proposes, game validates: lot, house, resident,
  -- coins, and catalog cost (Muse never sets prices).
  if type(p) ~= "table" then return nil end
  if G.lot.state > 1 then return nil end
  if not MOOD.lot_house(p.house or "") then return nil end
  local resident = string.lower(p.resident or "")
  local ok_res = false
  for _, r in ipairs(MOOD.LOT_RESIDENTS) do
    if r == resident then ok_res = true end
  end
  if not ok_res then return nil end
  local cost = MOOD.lot_cost()
  if p.cost ~= nil and tonumber(p.cost) ~= cost then return nil end
  if G.coins < cost then return nil end
  return {lot=1, house=p.house, resident=resident, cost=cost,
          reclaim=G.lot.state == 0 and 1 or 0}
end
function MOOD.make_build_proposal()
  if G.lot.state > 1 then return nil end
  if G.lot.proposal_day == day_number() then return nil end
  return MOOD.validate_build_proposal(
    {house="round", resident="ana", cost=MOOD.lot_cost()})
end
function MOOD.execute_build(house, resident)
  local p = MOOD.validate_build_proposal(
    {house=house, resident=resident})
  if not p then return false end
  G.coins = G.coins - p.cost
  G.lot.state, G.lot.house, G.lot.resident = 2, p.house, p.resident
  G.lot.scaffold_day = day_number()
  G.lot.save_goal = 0
  G.lot_note = MOOD.npc_name(p.resident) .. "'S HOUSE BUILDING"
  toast("SCAFFOLD UP! DONE TOMORROW")
  host.tone(880, 120); save(); MOOD.save_lot()
  G.snapshot_dirty = true
  return true
end
function MOOD.reclaim_lot()
  if G.lot.state ~= 0 then return false end
  if G.coins < MOOD.RECLAIM_COST then
    toast("NEED " .. MOOD.RECLAIM_COST .. " TO RECLAIM")
    host.tone(300, 90); return false
  end
  G.coins = G.coins - MOOD.RECLAIM_COST
  G.lot.state = 1
  G.lot_note = "LOT RECLAIMED - BUILD A HOUSE!"
  toast("LOT RECLAIMED! TAP BUILD")
  host.tone(880, 110); save(); MOOD.save_lot()
  G.snapshot_dirty = true
  return true
end
function MOOD.lot_on_open()
  -- finished next open/day; self-decor one piece per open
  -- when 2-3 days have passed, cap 5, announced board+toast.
  local day, l = day_number(), G.lot
  if l.state == 2 and day > l.scaffold_day then
    l.state, l.finish_day, l.last_decor_day = 3, day, day
    G.lot_note = MOOD.npc_name(l.resident) .. " MOVED IN!"
    G.lot_toast = G.lot_note
    MOOD.save_lot(); G.snapshot_dirty = true
    return "finished"
  end
  if l.state == 3 and l.decor_n < 5 then
    local gap = 2 + (l.decor_n % 2)  -- 2,3,2,3,2 days
    if day - l.last_decor_day >= gap then
      l.decor_n = l.decor_n + 1
      l.decor_mask = l.decor_mask + 2 ^ (l.decor_n - 1)
      l.last_decor_day = day
      G.lot_note = MOOD.npc_name(l.resident) .. " ADDED "
        .. MOOD.LOT_DECOR[l.decor_n].name .. "!"
      G.lot_toast = G.lot_note
      MOOD.save_lot(); G.snapshot_dirty = true
      return "decor"
    end
  end
  return nil
end
local ORDER_POOL = {"pumpkin","carrot","strawberry","peach","fish",
                    "pie","soup","jam","stew","banana",
                    "apple","orange","lemon","melon","grape",
                    "tomato","corn","eggplant","milk","juice","soda"}
local ORDER_WHO = {"ANA", "GIRL", "MAPUPU"}
local function gen_orders(day)
  G.orders = {}; G.order_day = day
  local trend = MOOD.day_info(day)
  for i = 1, 3 do
    local id = i == 1 and trend
      or ORDER_POOL[daily_pick(day, i * 31, #ORDER_POOL)]
    local grade = daily_pick(day, i * 47, 3)
    local qty = daily_pick(day, i * 59, 2)
    local prem = 1.5 + (daily_pick(day, i * 71, 3) - 1) * 0.25
    local who = ORDER_WHO[daily_pick(day, i * 83, 3)]
    if MOOD.friend_tier(who) == "friend" then
      prem = prem + 0.5  -- friends place better orders
    end
    G.orders[i] = {who=who,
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
  local p = {G.coins, G.bucket, math.floor(G.rating * 10 + 0.5), G.sales}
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
    G.can_tier .. "," .. G.rod_tier .. ";" ..
    (G.btree_planted and 1 or 0) .. "," ..
    math.floor(math.max(0, G.btree_t)))
  MOOD.save_lot()  -- compact mf_lot segment (v0.18)
end
local function load_save()
  local s = host.kv_get("mf1")
  if not s then
    -- Expert first-coin fix: brand-new game only. One ripe
    -- pumpkin waiting + guaranteed first customer after listing,
    -- so first coin lands <90s. Existing saves never get this.
    G.first_coin = true; G.first_stall = true
    host.kv_set("mf_first", "1")
    G.plots[1] = {crop="pumpkin", stage=2, timer=0,
                  watered=true, care=2}
    G.inv.banana[2] = 1  -- ripe banana Ana asks to buy first
    apply_muse_interior(); ensure_orders(); sync_batches(); return false
  end
  -- existing save: unchanged, unless it is our own new game
  -- that quit before the first sale (mf_first marker present)
  G.first_coin = host.kv_get("mf_first") == "1"
  G.first_stall = G.first_coin or host.kv_get("mf_first") == "2"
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
  -- mf1 length tells the era: 61=10 items/3 seeds (pre-banana),
  -- 64=11/3, 65=11/4 (v0.17), 98=22/4 (v0.18 appended items).
  -- Appended items default 0; every old index keeps its meaning.
  local item_n = #nums >= 98 and 22 or #nums >= 64 and 11 or 10
  for i, id in ipairs(ITEM_ORDER) do
    if i > item_n then
      G.inv[id] = {0, 0, 0}
    else
      for g = 1, 3 do k = k + 1; G.inv[id][g] = nums[k] or 0 end
    end
  end
  local seed_n = (#nums >= 65) and 4 or 3
  for i, id in ipairs(CROPS) do
    if i <= seed_n then k = k + 1; G.seeds[id] = nums[k] or 0
    else G.seeds[id] = 0 end
  end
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
    local bt = nums(msegs[5])  -- v0.17 banana tree; absent old
    if bt[1] then G.btree_planted = bt[1] == 1 end
    if bt[2] then G.btree_t = math.max(0, bt[2]) end
  end
  G.bucket = clamp(G.bucket, 0, can_cap())
  -- saved room wins: Muse interior config applies on new game
  -- only, never overwrites player furniture placement on reload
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
-- outlined rounded rect: edge strokes + inset fill, so the
-- ink layer does not double-charge the pixel budget (v0.19.6
-- scale-2 bubbles/toast pushed worst frame over cap)
local function rrect_o(x, y, w, h, r, fill, ink)
  rrect(x + 2, y + 2, w - 4, h - 4, r - 2, fill)
  host.rect(x + 6, y, w - 12, 2, ink)
  host.rect(x + 6, y + h - 2, w - 12, 2, ink)
  host.rect(x, y + 6, 2, h - 12, ink)
  host.rect(x + w - 2, y + 6, 2, h - 12, ink)
  host.circle(x + 6, y + 6, 3, ink)
  host.circle(x + w - 6, y + 6, 3, ink)
  host.circle(x + 6, y + h - 6, 3, ink)
  host.circle(x + w - 6, y + h - 6, 3, ink)
end
local function capsule(x, y, w, h, col)
  local r = math.floor(h / 2)
  host.rect(x + r, y, w - 2 * r, h, col)
  host.circle(x + r, y + r, r, col); host.circle(x + w - r, y + r, r, col)
end
local function text_c(cx, y, s, col, scale)
  host.text(math.floor(cx - #s * 3 * scale), y, s, col, scale)
end
-- small decision text: bitmap font has no bold, double-strike
-- at +1px for ink weight at native size (Expert readability)
local function text_bold_c(cx, y, s, col, scale)
  text_c(cx, y, s, col, scale); text_c(cx + 1, y, s, col, scale)
  G.small_text_bold = true
end
-- v0.19.7 bubble geometry QA: every text-bearing bubble/pill
-- registers {kind,x,y,w,h,tx,ty,tw,th}; sim asserts the text
-- rect sits inside the bubble rect with >=4px margin and is
-- vertically centred (device finding: text sat high, top
-- cropped). Glyph height = 7*scale (scale 2 -> 14px).
function MOOD.qa_bubble(kind, x, y, w, h, tx, ty, tw, th)
  G.qa_bubbles = G.qa_bubbles or {}
  G.qa_bubbles[#G.qa_bubbles + 1] = {kind=kind, x=x, y=y, w=w,
    h=h, tx=tx, ty=ty, tw=tw, th=th}
end
local function pill(x, y, w, s, col, bg)
  x = clamp(x, 4, W - w - 4)  -- bubble/sign safe zone: no edge clip
  -- validation HUD pill: cream, 2px ink outline, h18, no gloss
  rrect(x - 2, y - 2, w + 4, 22, 10, C.ink)
  rrect(x, y, w, 18, 9, bg or C.cream)
  text_c(x + w / 2, y + 5, s, col or C.ink, 1)  -- centred: 5/6 pad
  if s ~= "" then
    MOOD.qa_bubble("pill", x, y, w, 18,
      x + w / 2 - #s * 3, y + 5, #s * 6, 7)
  end
end
-- v0.19.8 (Lin): landmark sign pill -- NO edge clamp, so
-- labels scroll off with the world instead of sticking to
-- the screen edge; drawn only while centre on screen, near
-- the player, max 2 signs at once (less on-screen text).
function MOOD.sign_pill(cx, y, w, s)
  if cx < 0 or cx > W then return end
  if (G.signs_shown or 0) >= 2 then return end
  G.signs_shown = (G.signs_shown or 0) + 1
  G.sign_labels = (G.sign_labels or "") .. s .. ","
  local x = cx - w / 2
  rrect(x - 2, y - 2, w + 4, 22, 10, C.ink)
  rrect(x, y, w, 18, 9, C.cream)
  text_c(cx, y + 5, s, C.ink, 1)
end
-- v0.19.6 min-font: scale-2 pill for must-read short labels
local function pill2(x, y, w, s, col, bg)
  x = clamp(x, 4, W - w - 4)
  rrect_o(x - 2, y - 2, w + 4, 30, 13, bg or C.cream, C.ink)
  text_c(x + w / 2, y + 6, s, col or C.ink, 2)  -- centred: 8/8 pad
  MOOD.qa_bubble("pill2", x - 2, y - 2, w + 4, 30,
    x + w / 2 - #s * 6, y + 6, #s * 12, 14)
end
-- word-wrap for scale-2 dialogue (say bubble / toast box)
local function wrap_lines(str, maxn)
  local lines, cur = {}, ""
  for w0 in string.gmatch(str, "%S+") do
    local word = w0
    while #word > maxn do
      if cur ~= "" then lines[#lines + 1] = cur; cur = "" end
      lines[#lines + 1] = string.sub(word, 1, maxn)
      word = string.sub(word, maxn + 1)
    end
    if cur == "" then cur = word
    elseif #cur + 1 + #word <= maxn then cur = cur .. " " .. word
    else lines[#lines + 1] = cur; cur = word end
  end
  if cur ~= "" then lines[#lines + 1] = cur end
  if #lines == 0 then lines[1] = "" end
  return lines
end
-- items.mspr frames are NOT ITEM_ORDER (player eval 0.19):
-- pumpkin/carrot/strawberry/fish/pie/jam/soup/stew/seed/coinbag.
-- Peach/dubious have no frame: code-drawn ICON_MAPS below.
local ITEM_FRAME = {pumpkin=1, carrot=2, strawberry=3, fish=4,
  pie=5, jam=6, soup=7, stew=8}
G.qa_item_frame = ITEM_FRAME  -- sim/QA icon-frame assertion
local function spr(name, x, y, frame, flip)
  return host.sprite(name, math.floor(x), math.floor(y), frame or 1, flip or false)
end
-- juice: coin fly / sparkles / hearts (screen-space particles)
local function spawn_fx(kind, x, y, tx, ty, frame)
  G.fx[#G.fx + 1] = {kind=kind, x=x, y=y, tx=tx, ty=ty, t=0,
                     life=kind == "coin" and 0.8
                       or kind == "ripple" and 0.45 or 0.9,
                     frame=frame or 2}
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
  MOOD.friend_add(who, "gifts", gift.name)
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
    -- banana direct sale does NOT clear first-stall accelerator
    G.first_coin = false; G.first_stall = true
    host.kv_set("mf_first", "2")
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
  toast("FIND " .. ITEMS[r.item].name .. ": TREE/FARM/MARKET")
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
    and (G.px < 260 and G.px + 64 or 260) or X_VHOUSE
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
  MOOD.load_lot()
  MOOD.refresh_day()
  G.day_seen = day_number()
  G.morning_toast = true
  MOOD.lot_on_open()  -- scaffold finish / self-decor on open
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
    elseif f.kind == "ripple" then
      -- expanding dotted ring: every world tap answers visibly.
      -- v0.19.4: world-only -- a bubble tap that opens a panel
      -- left the ring drawn over panel subtitles (BUILD
      -- RESIDENT / DECOR SHOP) for its 0.45s life.
      if G.screen == "world" then
        local r = 4 + k * 18
        for i = 0, 11 do
          local a = i * math.pi / 6
          host.circle(f.x + math.cos(a) * r, f.y + math.sin(a) * r,
            k < 0.6 and 3 or 2, i % 2 == 0 and C.white or 0xB07A2A)
        end
        host.circle(f.x, f.y, 3, C.white)
      end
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
  if not disabled and h >= 32 then
    capsule(x + 10, y + dy + h - dy - 6, w - 20, 3, 0xE8D9B8)
    capsule(x + 8, y + dy + 3, math.floor(w * 0.42), 6, 0xFFF3D8)
  end
  text_c(x + w / 2, y + dy + h / 2 - 3.5 * (tscale or 1), label,
         disabled and C.disabled_t or tcol or C.white, tscale or 1)
end
-- v0.18 code-drawn pixel icons: sprite cap 24 is full, so new
-- fruit/veg/drink + fish species are 16px cluster maps (bold
-- selective outline, NW highlight, SE shade; reference traits
-- only, no copied assets). Unit 2 = 32px item, unit 1 = 16px.
-- Rows are run-length drawn: one rect per colour run.
local ICON_MAPS = {
  peach={rows={
    ".......BB.GGG...",
    "......BB.GGLGG..",
    ".....KBBKGGGG...",
    "...KKPPPPKKKK...",
    "..KPPLLPPPPDDK..",
    ".KPLPPPPPPDDDDK.",
    "KPPPPPPDDDDDDDK.",
    ".KPPDDDDDDDDDK..",
    "...KKKKKKKKK....",
  }, cols={B=0x7A5228, G=0x4E9A52, L=0xFFE3EC, P=0xF9A8B8, D=0xE87A96, K=0x5A3A28}},
  dubious={rows={
    ".......KK.......",
    ".....KKGGKK.....",
    "....KGGGGGGK....",
    "...KGGLGGGDDK...",
    "..KGGKGGKGGDDK..",
    ".KGGGGGGGGDDDdk.",
    ".KGGGGKKGDDDdk..",
    "..KGGGGGDDDdk...",
    "...KKKKKKKK.....",
  }, cols={G=0x9AB86A, L=0xD8E8A8, D=0x6A8A4A, d=0x4E6B35, K=0x5A3A28}},
  apple={rows={
    ".......BB.GGG...",
    "......BB.GGLGG..",
    ".....KBBKGGGG...",
    "...KKRRRKKKK....",
    "..KRRRLRRRRRK...",
    ".KRLLRRRRRRRDK..",
    ".KRLRRRRRRRDDK..",
    ".KRRRRRRRRDDDK..",
    "..KRRRRRRDDDK...",
    "..KRRRRRDDDK....",
    "...KRRRDDDK.....",
    "....KKKKKK......",
  }, cols={B=0x7A5228, G=0x4E9A52, L=0xFFF3D8, R=0xE84A4A, D=0xB02838, K=0x5A3A28}},
  orange={rows={
    ".......GGGG.....",
    "......GLGGGG....",
    ".....KKKKKK.....",
    "...KKOOOOOOKK...",
    "..KOOLLOOOOODK..",
    ".KOLLOOdOOOODDK.",
    ".KOOOdOOOdODDDK.",
    ".KOOdOOOdOODDDK.",
    "..KOOOOOOODDDK..",
    "..KOdOOOODDDK...",
    "...KKOOODDKK....",
    ".....KKKKKK.....",
  }, cols={G=0x4E9A52, L=0xFFE9A8, O=0xF28C28, D=0xD96A14, d=0xD96A14, K=0x5A3A28}},
  lemon={rows={
    "......GGGG......",
    ".....GLGGGG.....",
    "....KKKKKKKK....",
    "..KKYYYYYYYYKK..",
    ".KYLLYYYYYYDDYK.",
    "KYLLYYYYYYYDDDYK",
    "KYLYYYYYYYYDDDYK",
    ".KYYYYYYYYDDDYK.",
    "..KKYYYYYDDDKK..",
    "....KKKKKKKK....",
  }, cols={G=0x4E9A52, L=0xFFFAC8, Y=0xF7D93A, D=0xD9A420, K=0x5A3A28}},
  melon={rows={
    ".......GG.......",
    "......G..G......",
    ".....KKKKKK.....",
    "...KKMMMMMMKK...",
    "..KMdMMLMMMdMK..",
    ".KMdMMLMMMMdMDK.",
    ".KMdMMMMMMMdMDK.",
    ".KMdMMMMMMMdMDK.",
    "..KMdMMMMMdMDK..",
    "..KMMdMMMdMDK...",
    "...KKMMMMDKK....",
    ".....KKKKKK.....",
  }, cols={G=0x35704A, L=0xC8F0A8, M=0x5FAE4E, D=0x35704A, d=0x2E6B3E, K=0x5A3A28}},
  grape={rows={
    ".......B..GGG...",
    "......KB.GGLGG..",
    ".....KKKGGGGG...",
    "....KKPPKKPPK...",
    "...KPLPPKPLPPK..",
    "...KPPPPKPPPPK..",
    "..KKPPKKPPKKKK..",
    ".KPLPPKPLPPK....",
    ".KPPPPKPPPPK....",
    "..KKPPKKPPK.....",
    "...KPLPPK.......",
    "...KPPPPK.......",
    "....KKKK........",
  }, cols={B=0x7A5228, G=0x4E9A52, L=0xE8D8FF, P=0x8A5AC8, K=0x5A3A28}},
  tomato={rows={
    ".......GG.......",
    "....G..GG..G....",
    ".....GGGGGG.....",
    "...KKRRRRRRKK...",
    "..KRRLLRRRRRDK..",
    ".KRLLRRRRRRRDDK.",
    ".KRLRRRRRRRRDDK.",
    ".KRRRRRRRRRDDDK.",
    "..KRRRRRRRDDDK..",
    "..KRRRRRRDDDK...",
    "...KKRRRDDKK....",
    ".....KKKKKK.....",
  }, cols={G=0x35704A, L=0xFFD8C8, R=0xE84A3A, D=0xB02828, K=0x5A3A28}},
  corn={rows={
    ".......KK.......",
    "......KYYK......",
    ".....KYdYYK.....",
    ".....KYYdYK.....",
    "....KYdYYdYK....",
    ".GG.KYYdYYK.GG..",
    ".GGGKYdYYdKGGG..",
    "..GGKYYdYYKGG...",
    "..GGKYdYYdKGG...",
    "...GKYYdYYKG....",
    "....GGKKKKGG....",
    ".....GGGGGG.....",
  }, cols={Y=0xF7C93A, d=0xD9A420, G=0x4E9A52, K=0x5A3A28}},
  eggplant={rows={
    "......GGGG......",
    ".....GLGGGGG....",
    "....GGGGGGGG....",
    "....KKPPPPKK....",
    "...KPLPPPPPDK...",
    "...KPLPPPPDDK...",
    "..KPLPPPPPDDDK..",
    "..KPPPPPPPDDDK..",
    "..KPPPPPPDDDDK..",
    "...KPPPPDDDK....",
    "...KPPDDDDK.....",
    "....KKKKKK......",
  }, cols={G=0x4E9A52, L=0xD8B8FF, P=0x6A3A9A, D=0x452068, K=0x5A3A28}},
  milk={rows={
    ".....KKKKKK.....",
    ".....KBBBBK.....",
    ".....KKKKKK.....",
    "....KWWWWWWK....",
    "...KWLWWWWWDK...",
    "...KWLWWWWWDK...",
    "...KBBBBBBBDK...",
    "...KBWWWWBBDK...",
    "...KBWWWWBBDK...",
    "...KBBBBBBBDK...",
    "...KWLWWWWWDK...",
    "...KWWWWWWDDK...",
    "...KKKKKKKKKK...",
  }, cols={B=0x4A90D9, W=0xFFF6E3, L=0xFFFFFF, D=0xD8C8A8, K=0x5A3A28}},
  juice={rows={
    "........RR......",
    ".......RR.......",
    "......RR........",
    "...KKKKKKKKK....",
    "...KOOOOOOOK....",
    "...KOLOOOOODK...",
    "...KOOOOOOODK...",
    "...KWWWWWWWDK...",
    "...KWWOOOWWDK...",
    "...KWWOOOWWDK...",
    "...KWWWWWWWDK...",
    "...KOOOOOOODK...",
    "...KKKKKKKKKK...",
  }, cols={R=0xE84A4A, O=0xF7A04A, L=0xFFE9A8, W=0xFFF6E3, D=0xD96A14, K=0x5A3A28}},
  soda={rows={
    "....KKKKKKKK....",
    "....KSSSSSSK....",
    "....KKKKKKKK....",
    "....KTLTTTTK....",
    "....KTLRRRRK....",
    "....KTLRWWRK....",
    "....KTLRRRRK....",
    "....KTLTTTTK....",
    "....KTLTWTTK....",
    "....KTLTTTTK....",
    "....KTTTTDDK....",
    "....KKKKKKKK....",
  }, cols={S=0xC8D8E0, T=0x2EB8A8, L=0xC8FFF3, W=0xFFF6E3, R=0xE84A4A, D=0x1E7A6E, K=0x5A3A28}},
}
local FISH_MAPS = {
  carp={rows={
    "......KKKK......",
    "....KKCCCCKK....",
    "..KKCLCCCCCDK.K.",
    ".KCLCCdCdCDDKFFK",
    "KCEWCCdCdCDDDFFK",
    "KCCCCdCdCDDDDFFK",
    ".KWWWWWWWWDDKFFK",
    "..KWWWWWWDDK.K..",
    "....KKKKKK......",
  }, cols={C=0xC8A878, L=0xF2E3BC, D=0x9A7A48, d=0x9A7A48, F=0xB08A58, E=0x2E2A26, W=0xF2E3BC, K=0x5A3A28}},
  bass={rows={
    ".....KKKKK......",
    "...KKGGGGGKK....",
    "..KGLGGGGGGDK.K.",
    ".KGEWGGGGGGDKFFK",
    "KGGGGDDDDDDDDFFK",
    "KGGGGGGGGGGDDFFK",
    ".KWWWWWWWWWDDKFK",
    "..KWWWWWWDDK....",
    "....KKKKKK......",
  }, cols={G=0x5A7A4A, L=0xA8C898, D=0x33482A, F=0x4A6A3E, W=0xE8E0C0, E=0x2E2A26, K=0x5A3A28}},
  catfish={rows={
    "....KKKKKK......",
    "..KKSSSSSSKK....",
    ".KSLSSSSSSSDKK..",
    "KKEWSSSSSSSDDFFK",
    "WWSSSSSSSSSDDFFK",
    ".KWWWWWWWWDDKFFK",
    "..KWWWWWWDDKK...",
    "....KKKKKK......",
  }, cols={S=0x5E6E7E, L=0xA8B8C8, D=0x3E4A56, F=0x4A5A68, W=0xD8DEE4, E=0x2E2A26, K=0x5A3A28}},
  goldfish={rows={
    "......KKK.......",
    "....KKOOOKK..KK.",
    "..KKOLOOOODKKFFK",
    ".KEWOOOOOODKFFFK",
    "KOOOOOOOOODDKFFK",
    ".KWWWWWWWWDDKFFK",
    "..KWWWWDDDK.KK..",
    "....KKKKK.......",
  }, cols={O=0xF28C28, L=0xFFD8A8, D=0xD96A14, F=0xF7A84E, W=0xFFE9C8, E=0x2E2A26, K=0x5A3A28}},
  koi={rows={
    "......KKKK......",
    "....KKWWWWKK....",
    "..KKWLWRRRWDK.K.",
    ".KEWWRRRWWDDKFFK",
    "KWWWWWWWRRDDDFFK",
    ".KWRRWWWWWDDKFFK",
    "..KWWWWWWDDK.K..",
    "....KKKKKK......",
  }, cols={W=0xFFF6E3, L=0xFFFFFF, R=0xE84A3A, D=0xD8C8A8, F=0xF2E3BC, E=0x2E2A26, K=0x5A3A28}},
}
local function draw_pixel_map(map, x, y, s)
  local u = (s and s >= 7) and 2 or 1
  local rows = map.rows
  local ox, oy = x - 8 * u, y - math.floor(#rows / 2) * u
  for ry = 1, #rows do
    local row, rx = rows[ry], 1
    while rx <= #row do
      local c = map.cols[row:sub(rx, rx)]
      local run = 1
      while rx + run <= #row
          and row:sub(rx + run, rx + run) == row:sub(rx, rx) do
        run = run + 1
      end
      if c then
        host.rect(ox + (rx - 1) * u, oy + (ry - 1) * u,
                  run * u, u, c)
      end
      rx = rx + run
    end
  end
end
function MOOD.fish_icon_key(sp)
  if not sp then return nil end
  for _, f in ipairs(MOOD.fish_species) do
    if f.name == sp then return f.icon end
  end
  return FISH_MAPS[string.lower(sp)] and string.lower(sp) or nil
end
local function item_icon(id, grade, x, y, s, sp)
  if id == "banana" then  -- pixel banana: contour-fitted arc
    -- 16x16 cluster map; unit 2 = 32x32 item, unit 1 = tree.
    -- Contour-fit (Lin 2027-01-01): silhouette spans traced from
    -- the top pixel-banana reference (right column, rounded
    -- inner concave arc bending into the bottom sweep, outer
    -- convex arc, low left tip, high stem), then flat layers
    -- redrawn inside that fitted outline. No copied pixels:
    -- outline/highlight/ridge/shade are ours, the ARC is fitted.
    -- Overlay proof: sim/banana_contour_fit_compare.png.
    local rows = {
      ".........KK.....",
      "........KBBK....",
      "........KLLYYK..",
      ".........KLLYYK.",
      "..........KLYDK.",
      "..........KLYYDK",
      "..........KLYYDK",
      "..........KLYYDK",
      ".........KLYYYDK",
      ".......KKLYYYYDK",
      "....KKKKLYYYYYDK",
      ".BKKLLLLLYYYYYDK",
      "BKYYYYYYYYYYYDK.",
      "KYYYYYDDDDDDDK..",
      ".KKYYDDDDDKKK...",
      "....KKKKKK......",
    }
    local cols = {K=0x3A2618, D=0xD9A420, Y=0xF7D93A,
                  L=0xFFF096, B=0x7A5228}
    local u = (s and s >= 7) and 2 or 1
    local ox, oy = x - 8 * u, y - 8 * u
    for ry = 1, #rows do
      local row = rows[ry]
      for rx = 1, #row do
        local c = cols[row:sub(rx, rx)]
        if c then host.rect(ox + (rx - 1) * u, oy + (ry - 1) * u, u, u, c) end
      end
    end
  elseif id == "fish" and MOOD.fish_icon_key(sp) then
    draw_pixel_map(FISH_MAPS[MOOD.fish_icon_key(sp)], x, y, s)
  elseif ICON_MAPS[id] then
    draw_pixel_map(ICON_MAPS[id], x, y, s)
  else
    spr("items", x - 15, y - 15, ITEM_FRAME[id])
  end
  if grade then spr("badges", x + 3, y - 24, grade) end
end
G.qa_item_icon = item_icon  -- sim/QA icon contact sheet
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
                  reclaim=3, build=3, building=3, cart=1,
                  cook=7, shake=8, fetch=1, list=6, seeds=2, haggle=6,
                  home=6, orders=6, decor=3, tools=1, drink=1, snack=3, gift=3}
local function thought_bubble(cx, cy, label, act, owner_x)
  -- v0.19.7 ownership: bubble anchors near its owner (the
  -- player), tail dots lead to the owner's head, owner gets a
  -- pulsing foot ring (drawn by caller). Bubble top stays
  -- below HUD and clear of the core Exit reserve (y>=48 or
  -- right edge <=236). Label scale 2, text centred (pad>=17).
  G.bubble_safe = true
  local bob = math.sin(G.t * 3) * 2
  cy = cy + bob
  local icon = act and ACT_ICON[act]
  local w = label ~= "" and (#label * 12 + 52) or 64
  cx = clamp(cx, w / 2 + 4, W - w / 2 - 4)
  if cy - 24 < 48 then cx = math.min(cx, 236 - w / 2) end
  rrect_o(cx - w / 2 - 2, cy - 24, w + 4, 48, 20, C.cream, C.ink)
  host.circle(cx - w / 2 + 12, cy - 16, 4, C.white)
  -- tail: leader dots from bubble bottom toward owner head
  local ox = owner_x or cx
  for i = 1, 3 do
    local k = i / 4
    local tx = cx + (ox - cx) * k
    local ty = cy + 24 + 34 * k
    host.circle(tx, ty, 6 - i, C.ink)
    host.circle(tx, ty, 5 - i, C.cream)
  end
  G.bubble_tail = true
  G.bubble_anchor_dx = math.abs(cx - ox)
  local tier = (act == "water" or act == "fetch") and G.can_tier
    or act == "fish" and G.rod_tier or 0
  for i = 1, tier do
    host.circle(cx - 10 + i * 7, cy + 14, 2, C.blueD)
  end
  if icon and label ~= "" then
    spr("icons", cx - w / 2 + 8, cy - 13, icon)
    text_c(cx + 13, cy - 7, label, C.ink, 2)
    MOOD.qa_bubble("thought", cx - w / 2 - 2, cy - 24, w + 4, 48,
      cx + 13 - #label * 6, cy - 7, #label * 12, 14)
  elseif icon then
    spr("icons", cx - 13, cy - 13, icon)
  else
    text_c(cx, cy - 7, label, C.ink, 2)
    MOOD.qa_bubble("thought", cx - w / 2 - 2, cy - 24, w + 4, 48,
      cx - #label * 6, cy - 7, #label * 12, 14)
  end
  return cx, cy
end
-- pulsing owner ring under feet while their bubble is shown
function MOOD.owner_ring(x, feet)
  local r = 26 + math.sin(G.t * 5) * 3
  capsule(x - r, feet - 4, r * 2, 9, 0xFFD93A)
  capsule(x - r + 5, feet - 2, r * 2 - 10, 5, 0x5FAE4E)
  G.bubble_owner_ring = true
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

-- twin/hero readability (Expert): twin NPC gets teal bow+scarf
-- + name plate above head; player gold triangle only while
-- the twin is on screen (v0.19.8, Lin).
function MOOD.twin_mark(who, x, feet, h)
  if not MOOD.is_twin(who) then return end
  G.twin_shown = MOOD.npc_name(who)
  G.twin_mark_big = true  -- cap+bow+scarf+plate, native-size read
  -- teal cap over hair: silhouette change, not just a dot
  host.circle(x, feet - h + 12, 16, 0x145A52)
  host.circle(x, feet - h + 10, 15, 0x2EB8A8)
  capsule(x - 18, feet - h + 16, 36, 7, 0x145A52)  -- cap brim
  host.circle(x + 14, feet - h + 2, 8, 0x2EB8A8)   -- bow L
  host.circle(x + 24, feet - h - 2, 7, 0x2EB8A8)   -- bow R
  host.circle(x + 19, feet - h, 3, C.white)         -- bow knot
  host.rect(x - 18, feet - h + 26, 36, 9, 0x2EB8A8) -- scarf
  host.rect(x - 18, feet - h + 29, 36, 3, C.white)  -- scarf stripe
  host.rect(x + 10, feet - h + 35, 8, 12, 0x2EB8A8) -- scarf tail
  local label = MOOD.npc_name(who)
  local scale = (h >= 56 and #label <= 7) and 2 or 1
  local w = #label * 6 * scale + 20
  local cx = clamp(x, w / 2 + 4, W - w / 2 - 4)
  local py = feet - h - (scale == 2 and 38 or 28)
  rrect(cx - w / 2 - 2, py - 2, w + 4, scale == 2 and 26 or 20, 8, C.cream)
  rrect(cx - w / 2, py, w, scale == 2 and 22 or 16, 7, 0x145A52)
  text_bold_c(cx, py + (scale == 2 and 4 or 4), label, C.white, scale)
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
      or G.weather_name == "rain"
        and {0x3A4A66, 0x52688A, 0x7288A8, 0x9AB0C4}
      or G.weather_name == "cloudy"
        and {0x5A7A9A, 0x7A9AB8, 0xA8C0D4, 0xCCE0EC}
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
  if G.weather_name == "rain" and not night then
    -- v0.19.5 irregular drizzle (Lin: uniform streaks fake):
    -- per-drop hash varies length/speed/drift/shade/cluster,
    -- deterministic, no allocation; fine short drops 3-7px.
    local shades = {0xD6EAF5, 0xB9D4E6, 0x9FBFD4}
    for i = 1, 64 do
      local h1 = (i * 2654435761) % 997
      local h2 = (i * 40503 + 12345) % 991
      local h3 = (i * 65599 + 777) % 983
      if h3 % 5 ~= 0 then  -- uneven density: gaps/clusters
        local speed = 120 + (h2 % 90)        -- 120-209 px/s
        local drift = 14 + (h1 % 26)         -- slant variance
        local len = 3 + (h3 % 5)             -- 3-7 px
        local rx = (h1 * 3 + math.floor(h2 / 7) * 41
          + G.t * drift) % 344 - 12
        local ry = (h2 * 2 + G.t * speed) % 232 - 6
        host.line(rx, ry, rx - math.floor(len * drift / speed + 0.5),
          ry + len, shades[1 + h1 % 3])
      end
    end
    -- tiny ground splashes, sparse (pixel budget)
    for i = 1, 10 do
      local h1 = (i * 2246822519) % 977
      local ph = (G.t * (1.6 + (h1 % 7) * 0.23) + h1 * 0.37) % 1
      if ph < 0.4 then
        local sxp = (h1 * 7) % 316 + 2
        local syp = 196 + (h1 % 34)
        local r = 1 + math.floor(ph * 6)
        host.line(sxp - r, syp, sxp - r + 2, syp - 1, 0xCFE6F2)
        host.line(sxp + r - 2, syp - 1, sxp + r, syp, 0xCFE6F2)
      end
    end
  end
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
  if who then
    draw_avatar(who, x, 166, 44, "idle", false, 1)
    MOOD.twin_mark(who, x, 166, 44)
    G.sellers_drawn = (G.sellers_drawn or "") .. who .. ","
  end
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
        item_icon(s.id, s.grade, cx, 168, 8, s.sp)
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
  if label and label ~= "" then
    local lw = math.max(68, #label * 6 + 18)
    if not G.bubble then MOOD.sign_pill(x, 60, lw, label) end
  end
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
  if not fruit then MOOD.sign_pill(sx(wx), 70, 52, "...") end
end
local function camphor_draw(wx)
  if not visible(wx, 66) then return end
  spr("tree_peach", sx(wx) - 48, 76, 3 + math.floor(G.t / 1.1) % 2)
end
function MOOD.banana_tree_draw()
  if not visible(X_BTREE, 66) then return end
  local x = sx(X_BTREE)
  if not G.btree_planted then
    -- plantable spot: mound + sign, sapling from seed stall
    host.circle(x, 202, 20, 0x8A5A3B); host.circle(x, 198, 14, 0xA8764A)
    host.rect(x - 2, 164, 4, 34, 0x8A5A3B)
    MOOD.paper(x - 34, 140, 68, 22, true)
    text_c(x, 147, "BANANA?", 0x4A3220, 1)
    return
  end
  -- reuse tree_peach frames (camphor frames) + banana bunches
  spr("tree_peach", x - 48, 76, 3 + math.floor(G.t / 1.1) % 2)
  if G.btree_t <= 0 then
    for _, o in ipairs({{-30, 126}, {26, 118}, {-2, 144}}) do
      item_icon("banana", nil, x + o[1], o[2], 6)
    end
  else
    host.circle(x + 16, 118, 5, 0x84CC68)
    host.circle(x - 18, 128, 4, 0x84CC68)
  end
  if not G.bubble then MOOD.sign_pill(x, 58, 80, "BANANA TREE") end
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
        if pl.crop == "banana" then
          -- pixel banana plant: stem, broad leaves, bunch at ripe
          host.rect(x - 2, fy - 30 - bounce, 4, 18, 0x35704A)
          for _, o in ipairs({{-14,-34},{12,-36},{-8,-42},{8,-44}}) do
            host.rect(x + o[1], fy + o[2] - bounce, 14, 5, 0x4E9A52)
            host.rect(x + o[1] + 2, fy + o[2] - 2 - bounce, 10, 3, 0x84CC68)
          end
          if pl.stage >= 1 then
            item_icon("banana", nil, x + 8, fy - 24 - bounce, 8)
          end
          if pl.stage >= 2 then
            item_icon("banana", nil, x - 10, fy - 20 - bounce, 8)
          end
        else
          spr(CROP_SPR[pl.crop], x - 17, fy - 32 - bounce, pl.stage + 1)
        end
        if pl.watered and pl.stage < 2 then
          host.circle(x - 8, fy - 30, 2, 0xA8E2F0)
          host.circle(x + 7, fy - 34, 2, 0xA8E2F0)
        end
      end
    end
  end
  if visible(X_FARM + 209, 60) and not G.bubble then MOOD.sign_pill(sx(X_FARM + 209), 112, 68, "FARM") end
end
function MOOD.lot_decor_draw(x)
  local mask = G.lot.decor_mask
  local function has(i) return math.floor(mask / 2 ^ (i - 1)) % 2 == 1 end
  if has(3) then  -- fence, left
    for i = 0, 4 do
      host.rect(x - 90 + i * 9, 188, 5, 24, 0xFFF3D8)
      host.rect(x - 90 + i * 9, 185, 5, 4, 0xE8D3A8)
    end
    host.rect(x - 92, 196, 46, 4, 0xE8D3A8)
  end
  if has(2) then  -- lamp, left of door
    host.rect(x - 70, 162, 4, 50, 0x3A4A56)
    host.circle(x - 68, 156, 9, 0xFFE9A8)
    host.circle(x - 68, 156, 5, 0xFFF6C8)
    host.rect(x - 76, 146, 16, 4, 0x3A4A56)
  end
  if has(1) then  -- flower box, front centre
    host.rect(x - 24, 198, 48, 10, 0x8A5A3B)
    for i = 0, 5 do
      host.circle(x - 18 + i * 8, 194, 4,
        i % 2 == 0 and 0xF26076 or 0xFFD93A)
      host.rect(x - 19 + i * 8, 196, 3, 4, 0x35704A)
    end
  end
  if has(4) then  -- banner, right
    host.rect(x + 76, 140, 4, 72, 0x8A5A3B)
    host.rect(x + 80, 144, 24, 14, 0xE86A8A)
    host.rect(x + 80, 151, 24, 3, 0xFFF3D8)
    host.rect(x + 100, 144, 5, 14, 0xC84A6A)
  end
  if has(5) then  -- gnome-class prop, right front
    host.rect(x + 44, 188, 12, 8, 0xE84A4A)
    host.rect(x + 47, 182, 6, 7, 0xE84A4A)
    host.circle(x + 50, 198, 6, 0xF2C9A0)
    host.rect(x + 45, 200, 10, 10, 0xFFF6E3)
    host.rect(x + 44, 208, 12, 5, 0x4A90D9)
  end
end
function MOOD.lot_draw()
  if not visible(X_LOT, 110) then return end
  local x, l = sx(X_LOT), G.lot
  if l.state == 0 then  -- wasteland: dirt, weeds, rocks, stump
    host.rect(x - 72, 180, 144, 34, 0xB89868)
    host.rect(x - 72, 180, 144, 5, 0x9A7A4E)
    for i = 0, 9 do
      local wx = x - 64 + i * 14
      host.rect(wx, 192 + (i * 7) % 14, 3, 9, 0x7A8A4A)
      host.rect(wx + 4, 196 + (i * 5) % 10, 3, 7, 0x8A9A5A)
    end
    host.circle(x - 44, 204, 8, 0x8A9AAA); host.circle(x + 48, 200, 6, 0x7A8A96)
    host.rect(x + 28, 192, 14, 12, 0x8A5A3B)  -- stump
    host.circle(x + 35, 192, 7, 0xC8A878)
    for i = 0, 3 do host.rect(x - 70 + i * 46, 178, 4, 22, 0x8A5A3B) end
    host.rect(x - 70, 184, 140, 3, 0xA8764A)
    host.rect(x - 59, 150, 6, 38, 0x8A5A3B)
    MOOD.paper(x - 96, 122, 80, 30, true)
    text_c(x - 56, 128, "LOT FOR SALE", 0x4A3220, 1)
    text_c(x - 56, 140, "400", 0x8A2020, 2)
  elseif l.state == 1 then  -- reclaimed: cleared, ready to build
    host.rect(x - 72, 190, 144, 24, 0xC8A878)
    host.rect(x - 72, 190, 144, 4, 0xA8845C)
    for i = 0, 5 do host.circle(x - 55 + i * 22, 202, 3, 0xA8845C) end
    host.rect(x - 59, 150, 6, 40, 0x8A5A3B)
    MOOD.paper(x - 96, 122, 80, 30, true)
    text_c(x - 56, 128, "YOUR LOT", 0x4A3220, 1)
    text_c(x - 56, 140, "BUILD?", 0x35704A, 2)
  elseif l.state == 2 then  -- scaffold, resident watching
    host.rect(x - 66, 196, 132, 18, 0xC8A878)
    for _, dx in ipairs({-52, -18, 18, 52}) do
      host.rect(x + dx, 118, 5, 82, 0x8A5A3B)
    end
    for _, yy in ipairs({118, 146, 174}) do
      host.rect(x - 56, yy, 116, 5, 0xA8764A)
    end
    host.line(x - 56, 118, x, 92, 0x8A5A3B)
    host.line(x + 56, 118, x, 92, 0x8A5A3B)
    host.line(x - 52, 196, x - 18, 150, 0xA8764A)
    host.line(x + 52, 196, x + 18, 150, 0xA8764A)
    for i = 0, 4 do host.rect(x + 30, 196 - i * 14, 18, 3, 0xC89868) end
    MOOD.paper(x - 108, 96, 88, 22, true)
    text_c(x - 64, 103, "BUILDING...", 0x4A3220, 1)
    draw_avatar(l.resident, x + 78, 214, 56, "wave", true, 1)
    MOOD.twin_mark(l.resident, x + 78, 214, 56)
  else  -- finished house (locked sprite proportions) + decor
    local h = MOOD.lot_house(l.house)
    if h.id == "round" then house_round(X_LOT)
    elseif h.id == "wide" then house_wide(X_LOT)
    elseif h.id == "aframe" then house_aframe(X_LOT)
    else spr("house_mushroom", x - 59, 88, 1) end
    MOOD.lot_decor_draw(x)
    draw_avatar(l.resident, x + 66, 214, 56, "idle", true, 1)
    MOOD.twin_mark(l.resident, x + 66, 214, 56)
    if not G.bubble then
      MOOD.sign_pill(x, 52, 104,
        MOOD.npc_name(l.resident) .. "'S HOUSE")
    end
  end
end
local function lake_draw()
  if not visible(X_LAKE + 80, 190) then return end
  local x = sx(X_LAKE)
  local fr = 1 + math.floor(G.t / 0.7) % 2
  for tx = x - 24, x + 172, 64 do  -- shore ends before lot
    spr("water_tile", tx, 150, fr); spr("water_tile", tx, 186, 3 - fr)
    spr("water_tile", tx, 222, fr)
  end
  -- v0.19.5 diagonal shoreline (Lin: vertical edge abrupt):
  -- stepped grass/sand wedge descending into the water on the
  -- dock shore, mirrored wedge on the lot shore; foam edge.
  for i = 0, 11 do
    local yy = 142 + i * 8
    local edge = x - 82 + i * 8          -- diagonal down-right
    host.rect(x - 110, yy, edge - (x - 110), 8,
      i % 2 == 0 and 0x5FA84A or 0x54963F)
    host.rect(edge, yy, 7, 8, 0xE4CE9E)  -- sand lip
    host.rect(edge + 7, yy + 2, 3, 4, 0xEAF6FA)  -- foam
    local redge = x + 246 - i * 8        -- lot-side diagonal
    host.rect(redge + 7, yy, 110, 8,
      i % 2 == 0 and 0x5FA84A or 0x54963F)
    host.rect(redge, yy, 7, 8, 0xE4CE9E)
    host.rect(redge - 3, yy + 2, 3, 4, 0xEAF6FA)
  end
  -- wooden dock platform physically meets the bank: plank
  -- bridge overlaps grass wedge and dock sprite, posts in water
  host.rect(x - 78, 166, 118, 9, 0x9A6B42)
  host.rect(x - 78, 166, 118, 3, 0xB98A58)
  for px = x - 72, x + 34, 14 do
    host.rect(px, 166, 2, 9, 0x7A5230)  -- plank seams
  end
  host.rect(x - 44, 175, 6, 30, 0x6E4A2C)  -- support posts
  host.rect(x + 24, 175, 6, 30, 0x6E4A2C)
  host.rect(x - 46, 202, 10, 3, 0xEAF6FA)  -- post foam
  host.rect(x + 22, 202, 10, 3, 0xEAF6FA)
  spr("dock", x - 16, 138)
  if not G.bubble then MOOD.sign_pill(x + 162, 116, 68, "LAKE") end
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
  -- v0.19.7: 2 pills, all clear of core Exit reserve
  -- (x>=236, y<48); market status is the coloured dot
  -- (green OPEN / red SHUT / blue AUTO), rating scale 2.
  G.hud_pills = 2; G.perk_on_street = false
  pill(8, 8, 112, "", C.ink)
  spr("coin", 13, 7, 1 + math.floor(G.t * 6) % 4)
  host.text(40, 11, tostring(G.coins), C.ink, 2)
  host.text(88, 14, string.format("%02d:00", G.hour), C.muted, 1)
  -- v0.19.8 (Lin): no permanent rating in HUD; rating lives
  -- on home board/report + change-making seller moment.
  pill(128, 8, 76, "", C.ink)
  host.circle(140, 17, 5, C.water); host.circle(138, 15, 2, C.white)
  host.text(150, 11, G.bucket .. "/" .. can_cap(), C.ink2, 2)
  for i = 1, G.can_tier do host.circle(128 + i * 7, 24, 2, C.blueD) end
  G.rating_shown = nil
  G.market_status = G.auto and "AUTO"
    or G.market_open and "OPEN" or "SHUT"
  host.circle(194, 17, 5, G.auto and C.blueD
    or G.market_open and 0x35704A or C.red)
  if G.say_t > 0 and G.screen == "world" then
    -- dialogue scale 2, wrapped <=18 chars/line (v0.19.6)
    local lines = wrap_lines(G.say, 18)
    local lw = 0
    for _, l in ipairs(lines) do lw = math.max(lw, #l) end
    local w = math.max(96, lw * 12 + 28)
    local h = 14 + #lines * 16
    local cx = clamp(sx(G.px), w / 2 + 4, W - w / 2 - 4)
    local bob = math.sin(G.t * 3) * 2
    local top = 140 - h + bob
    rrect_o(cx - w / 2 - 2, top - 2, w + 4, h + 4, 13, C.cream, C.ink)
    for i, l in ipairs(lines) do
      text_c(cx, top + 7 + (i - 1) * 16, l, C.ink, 2)
    end
    MOOD.qa_bubble("say", cx - w / 2 - 2, top - 2, w + 4, h + 4,
      cx - lw * 6, top + 7, lw * 12, #lines * 16 - 2)
    host.circle(cx - 8, 144 + bob, 4, C.cream)
    host.circle(cx - 14, 150 + bob, 3, C.cream)
  end
  if G.auto and G.gift_pending and G.screen == "world" then
    btn(8, 150, 104, 40, C.pink,
      "GIFT? " .. G.gift_pending.price, C.white, 2) -- cell 112x48
  end
  if G.auto and G.screen == "world" then
    -- PLAN bottom-right: clear of Exit reserve, bubbles
    -- (top half), toast/dialogue (bottom edge y202+)
    rrect(244, 154, 72, 44, 10, C.ink)
    btn(248, 158, 64, 36, C.orange, "PLAN", C.ink, 2) -- cell 68x48
    G.plan_btn_y = 176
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
        local hw = #G.hint * 12 + 16
      pill2(sxv < 20 and 6 or 314 - hw, 144, hw, G.hint, C.ink2, 0xF3E2BC)
      end
    end
  end
  if G.screen == "world" and not G.auto and not G.cust and (G.stall[1].id or G.stall[2].id)
      and G.market_open and math.abs(G.px - X_STALL) < 130 then
    pill2(math.min(sx(X_STALL) - 62, 112), 34, 124, "CUSTOMER!", C.ink)
    G.cust_hint = true
  else G.cust_hint = false end
  if G.toast_t > 0 then
    -- dialogue box scale 2, wrapped <=24 chars/line (v0.19.6);
    -- box grows upward, bottom edge fixed at 236
    local lines = wrap_lines(G.toast, 24)
    local h = 16 + #lines * 16
    local top = 236 - h
    rrect_o(8, top, 304, h, 10, C.cream, C.ink)
    rrect(16, top - 18, 76, 24, 8, C.ink)
    rrect(18, top - 16, 72, 20, 7, 0xE86A8A)
    text_c(54, top - 13, "FARM", C.white, 2)
    local tlw = 0
    for i, l in ipairs(lines) do
      tlw = math.max(tlw, #l)
      host.text(22, top + 9 + (i - 1) * 16, l, C.ink, 2)
    end
    MOOD.qa_bubble("toast", 8, top, 304, h,
      22, top + 9, tlw * 12, #lines * 16 - 2)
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
  if math.abs(G.px - X_BTREE) < 50 then
    if not G.btree_planted then
      return {label="PLANT TREE", act="planttree"}
    elseif G.btree_t <= 0 then
      return {label="SHAKE", act="shakebanana"}
    else
      return {label="GROWING...", act="btreewait"}
    end
  end
  if math.abs(G.px - X_TREE) < 50 then return {label="SHAKE", act="shake"} end
  if math.abs(G.px - X_STALL) < 56 then
    return {label="LIST", act="list", label2="ORDERS", act2="orders"}
  end
  if math.abs(G.px - X_SEED) < 56 then
    return {label="SEEDS", act="seeds", label2="TOOLS", act2="tools"}
  end
  if math.abs(G.px - X_DECOR) < 56 then
    return {label="DECOR", act="decor", label2="CHAT", act2="chat",
            who="girl"}
  end
  if math.abs(G.px - X_SNACK) < 34 then
    if G.request and G.request.item == "banana"
        and not MOOD.request_has() then
      -- source the requested banana at the market cart
      return {label="BANANA 40", act="buybanana",
              label2="SNACK 15", act2="snack"}
    end
    return {label="DRINKS", act="cart",
            label2="SNACK 15", act2="snack"}
  end
  if math.abs(G.px - X_VHOUSE) < 56 then
    return {label="GIFT", act="gift", label2="CHAT", act2="chat",
            who="ana"}
  end
  if math.abs(G.px - X_LOT) < 70 then
    local l = G.lot
    if l.state == 0 then
      return {label="RECLAIM 400", act="reclaim"}
    elseif l.state == 1 then
      return {label="BUILD", act="build"}
    elseif l.state == 2 then
      return {label="BUILDING", act="building"}
    end
    return {label="CHAT", act="chat", who=l.resident}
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
    order[#order + 1] = CROPS[(pi - 1) % #CROPS + 1]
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
  if G.plan_stats then
    G.plan_stats.picked = (G.plan_stats.picked or 0) + 1 end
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
function MOOD.do_plant_btree()
  if G.btree_planted then return end
  if (G.seeds.banana or 0) <= 0 then
    toast("BUY BANANA SAPLING AT SEEDS"); return
  end
  G.seeds.banana = G.seeds.banana - 1
  G.btree_planted, G.btree_t = true, 120
  if G.snapshot then G.snapshot.banana_tree =
    {planted=1, timer=120} end
  set_anim("plant", 1.2); toast("BANANA TREE PLANTED!")
  host.tone(660, 90); save()
end
function MOOD.do_shake_banana()
  if not G.btree_planted then MOOD.do_plant_btree(); return end
  if G.btree_t > 0 then toast("BANANAS GROWING..."); return end
  G.btree_t = 180
  local g = roll_grade(1)
  add_inv("banana", g, 2)
  set_anim("shake", 1.0)
  if G.snapshot then G.snapshot.banana_tree =
    {planted=1, timer=180} end
  toast("2 " .. GRADE_CH[g] .. " BANANAS!"); host.tone(760, 90); save()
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
  local a = 1 / mul  -- revenue-rate neutral tiers (0.19.1)
  local name = PERS[pers]
  if name == "COLLECTOR" then a = a * ({0.5, 1, 1.7})[sl.grade]
  elseif name == "BARGAIN" then a = a * ({1.7, 1, 0.55})[sl.grade]
  elseif name == "FOODIE" then
    a = a * ({0.8, 1, 1.25})[sl.grade]
    if sl.id == "pie" or sl.id == "soup" or sl.id == "jam"
        or sl.id == "stew" then a = a * 1.5 end
  elseif name == "PROUD" then a = a * ({0.7, 1, 1.35})[sl.grade] end
  if sl.id == G.trend_item then a = a * 1.8 end  -- daily trend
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
  if G.auto then iv = iv * (2.4 + laziness() * 0.8) end
  return iv
end
local function first_stall_sale()
  return G.first_stall and true or false
end
G.qa_first_stall_sale = first_stall_sale
local function spawn_customer()
  if not stall_has_items() then return end
  local pers = (G.first_coin or first_stall_sale()) and 2
    or host.rand(4)  -- FOODIE first stall customer
  local w1 = slot_attract(pers, G.stall[1])
  local w2 = slot_attract(pers, G.stall[2])
  local slot
  if w1 <= 0 then slot = 2
  elseif w2 <= 0 then slot = 1
  else slot = host.rand(100) <= w1 / (w1 + w2) * 100 and 1 or 2 end
  local first = G.first_coin or first_stall_sale()
  G.cust = {x=X_STALL + (first and 120 or 190),
            state="walk", slot=slot, pers=pers,
            who=({"ana", "girl", "mapupu"})[host.rand(3)],
            wait=first and 60 or 25,
            auto_t=4 + laziness() * 4}
end
local function start_haggle()
  local s = G.stall[G.cust.slot]
  local will = 70 - ((s.mul or 1) - 1) * 30
  local name = PERS[G.cust.pers]
  if (name == "COLLECTOR" and s.grade == 3)
      or (name == "BARGAIN" and s.grade == 1) then will = will + 12
  elseif (name == "COLLECTOR" and s.grade == 1)
      or (name == "BARGAIN" and s.grade == 3) then will = will - 15 end
  if s.id == G.trend_item then will = will + 12 end
  will = clamp(math.floor(will + 0.5), 35, 90)
  G.hag = {price=s.price, base=s.price, will=will, will_disp=will,
           moves=0, used={0,0,0,0}, flash=0, msg=""}
  G.screen = "haggle"
end
-- v0.19.3 balance (Expert): STORY was safe-positive in 3 of 4
-- personalities (dead choice). Now STORY is the collector play
-- with a real will cost, FOODIE wants SWEET, BARGAIN only
-- DISCOUNT, PROUD wants SWEET and PUSH is the mine. No button
-- is best price+will for more than one personality.
local HAG_FX = {  -- [pers][button] = {price%, will}
  COLLECTOR={{20,-12},{5,10},{15,-35},{-10,-15}},
  FOODIE={{8,5},{5,20},{10,-30},{-8,8}},
  BARGAIN={{5,-30},{0,-5},{10,-45},{-15,30}},
  PROUD={{5,-10},{5,25},{15,-50},{-10,-15}},
}
local HAG_BTNS = {"STORY", "SWEET", "PUSH", "DISCOUNT"}
MOOD.HAG_FX, MOOD.HAG_DIM = HAG_FX, HAG_DIM  -- eval surface
G.eval_balance = {hag_fx=HAG_FX, hag_dim=HAG_DIM, crop_econ={}}
MOOD.CROP_ECON = G.eval_balance.crop_econ
for _, id in ipairs(CROPS) do
  MOOD.CROP_ECON[id] = {price=ITEMS[id].price,
    seed=CROP_INFO[id].seed, stage_s=CROP_INFO[id].stage_s}
end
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
  G.hag.msg = fx[2] >= 10 and "LOVES!" or fx[2] >= 0 and "OK!" or "OUCH"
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
  if G.first_coin or G.first_stall then
    G.first_coin = false; G.first_stall = false
    host.kv_set("mf_first", "0")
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
    G.chg.errors = G.chg.errors + 1
    G.chg.reject_t = 0.9; G.chg.reject_v = v
    toast("TOO MUCH - LEFT " .. (G.chg.due - G.chg.given))
    host.tone(240, 120); return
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
  G.cook_page = 0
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
-- Beta.50 wiring (v0.19.3): host.muse_trigger fires the
-- firmware-compiled fixed command farm_avatar_today with
-- integer-coded params (season, weather, coins bucket,
-- rating, ripe) and host.state_report publishes the typed
-- snapshot below. Both are guarded: absent on pre-beta.50
-- firmware / in sim, the game runs the local fallback plan
-- and never blocks. HONEST LIMIT: beta.50 has NO reply route
-- back to the app (no host.muse_result), so a live Muse plan
-- cannot replace the fallback yet; the trigger tells Muse to
-- read the snapshot and act outside the app. Plan source
-- stays "fallback" until a reply route ships -- never label
-- a local plan as Muse's. MUSE_CONFIG.plan (pushed config)
-- still applies via sanitize_plan below.
local function ext_host(name)
  if name == "muse_trigger" then return host.muse_trigger end
  if name == "state_report" then return host.state_report end
  return nil  -- muse_result: does not exist in beta.50
end
local function coins_bucket(c)
  if c < 100 then return 0 elseif c < 300 then return 1
  elseif c < 600 then return 2 elseif c < 1200 then return 3
  elseif c < 2500 then return 4 end return 5
end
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
      if G.inv[id][g] > 0 and #inv < 32 then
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
    mode=G.auto and "auto" or G.screen, auto=G.auto and 1 or 0,
    coins=G.coins,
    rating_x10=math.floor(G.rating * 10 + 0.5),
    weather=G.weather_code, season=0, plots=plots,
    inventory=inv, stall=stall,
    trend={item=G.trend_item, day=day_number()},
    weather_name=G.weather_name,
    planning_hint=MOOD.planning_hint(),
    lot={state=G.lot.state, house=G.lot.house,
      resident=G.lot.resident, decor_n=G.lot.decor_n,
      decor_mask=G.lot.decor_mask,
      scaffold_day=G.lot.scaffold_day,
      finish_day=G.lot.finish_day, note=G.lot_note,
      cost=MOOD.lot_cost(), save_goal=G.lot.save_goal},
    villagers=(function()
      local v = {}
      for _, id in ipairs({"ana", "girl", "mapupu"}) do
        local f = MOOD.friend_entry(id)
        v[id] = {tier=MOOD.friend_tier(id), buys=f.buys,
          gifts=f.gifts, orders=f.orders, room=f.room,
          last_gift=f.last_gift}
      end
      return v
    end)(),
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
    plan_goals=G.plan and G.plan.goals or {},
    sales=G.sales, perk_next=MOOD.perk_next(),
    seeds={pumpkin=G.seeds.pumpkin, carrot=G.seeds.carrot,
      strawberry=G.seeds.strawberry, banana=G.seeds.banana or 0},
    banana_tree={planted=G.btree_planted and 1 or 0,
      timer=math.floor(math.max(0, G.btree_t))},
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
-- Typed snapshot for host.state_report: exactly the manifest
-- state_schema fields, codes/ints/bools only, <=2048 B.
-- G.snapshot above stays the rich internal shape for sim/eval;
-- only this compact table crosses to the core.
local function typed_snapshot()
  local snap = G.snapshot
  local plots, inv, stall, orders = {}, {}, {}, {}
  for i, pl in ipairs(snap.plots) do
    plots[i] = {crop=pl.crop ~= "" and pl.crop or "none",
      stage=pl.stage, watered=pl.watered == 1}
  end
  for i, e in ipairs(snap.inventory) do
    if i <= 16 then
      inv[#inv + 1] = {item=e.item, grade=e.grade, n=e.n} end
  end
  for i, sl in ipairs(snap.stall) do
    stall[i] = {item=sl.item ~= "" and sl.item or "none",
      grade=sl.grade, price=sl.price}
  end
  for i, o in ipairs(snap.orders) do
    orders[i] = {villager=string.lower(o.villager), item=o.item,
      grade=o.grade, n=o.n, reward=o.reward, done=o.done == 1}
  end
  local furn = {}
  for i, id in ipairs(snap.room.furniture) do
    if i <= 8 then furn[#furn + 1] = id end
  end
  return {
    coins=snap.coins, rating_x10=snap.rating_x10, day=snap.day,
    hour=snap.hour, mode=snap.auto == 1 and "auto"
      or (snap.mode == "world" and "play" or snap.mode),
    weather=snap.weather_name, trend=snap.trend.item,
    mood=snap.mood, sales=snap.sales,
    plan_source=snap.plan_source ~= "" and snap.plan_source
      or "none",
    plots=plots, inventory=inv, stall=stall, orders=orders,
    tools={can_tier=snap.tools.can, rod_tier=snap.tools.rod,
      water=snap.tools.water, capacity=snap.tools.capacity},
    room={stars=snap.room.stars, furniture=furn},
    lot={state=snap.lot.state,
      house=snap.lot.house ~= "" and snap.lot.house or "none",
      resident=snap.lot.resident ~= "" and snap.lot.resident
        or "none",
      decor_n=snap.lot.decor_n},
    spend_today=snap.spend.today, spend_cap=snap.spend.cap,
    gift_n=snap.gift.n,
  }
end
local function report_state(reason)
  G.snapshot = state_snapshot(reason)
  local fn = ext_host("state_report")
  G.state_report_ok = nil
  if fn then
    local ok, why, dropped = fn(typed_snapshot())
    G.state_report_ok, G.state_report_why = ok, why
    G.state_report_dropped = dropped
  end
  return G.snapshot
end
-- Fire farm_avatar_today once per day (firmware cooldown 1 h,
-- global caps in core). Integer codes only; result recorded
-- for eval, never blocks, fallback plan already in hand.
local function fire_avatar_today(snap)
  local fn = ext_host("muse_trigger")
  G.trigger_ok, G.trigger_why = nil, "unavailable"
  if not fn then return false end
  local ripe = 0
  for _, pl in ipairs(snap.plots) do
    if pl.crop ~= "" and pl.stage >= 2 then ripe = ripe + 1 end
  end
  local ok, why = fn("farm_avatar_today", snap.season or 0,
    snap.weather or 0, coins_bucket(snap.coins),
    clamp(math.floor(snap.rating_x10 / 10 + 0.5), 0, 5),
    math.min(ripe, 99))
  G.trigger_ok, G.trigger_why = ok, why
  return ok and true or false
end
-- Stretch joke goals: Muse batch-generates these in the daily
-- pack / avatar_today response (stretch_goals list); game picks
-- one per day, crosses it out after half a day. Local fallback
-- batch until firmware trigger ships. Never counted as failure.
local STRETCH_FALLBACK = {
  "EARN 1,000,000 COINS", "BECOME MAYOR TODAY",
  "TEACH BUNNY TO WATER", "SELL MOON A PUMPKIN",
  "NAP LIKE A CHAMPION", "WIN MARKET AND WORLD",
  "PUMPKIN BIG AS HOUSE",
}
local function pick_stretch(list, day)
  if not list or #list == 0 then list = STRETCH_FALLBACK end
  return list[day % #list + 1]
end
function MOOD.order_sourceable(id)
  if inv_count(id) > 0 then return true end
  if id == "peach" or id == "fish" or id == "banana" then
    return true end
  for _, c in ipairs(CROPS) do if c == id then return true end end
  if MOOD.cart_goods then
    for _, g in ipairs(MOOD.cart_goods()) do
      if g.id == id then return true end
    end
    for _, d in ipairs(MOOD.CART_DRINKS or {}) do
      if d.id == id then return true end
    end
  end
  for _, r in ipairs(RECIPES) do
    if r.out == id and inv_count(r.a) > 0
        and inv_count(r.b) > 0 then return true end
  end
  return false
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
    if o.done == 0 and MOOD.order_sourceable(o.item) then
      open_order = o; break end
  end
  local goals, headline = {}, ""
  -- state-sized concrete goals (Expert): numbers/items from snap
  if ripe > 0 then
    goals[#goals + 1] = "PICK " .. ripe .. " RIPE CROPS"
    headline = "HARVEST FIRST!"
  end
  if open_order then
    goals[#goals + 1] = "ORDER " .. open_order.villager .. " "
      .. open_order.n .. "X " .. GRADE_CH[open_order.grade] .. " "
      .. ITEMS[open_order.item].name .. " +" .. open_order.reward
    if focus_item == "" then focus_item = open_order.item end
    if headline == "" then headline = "ORDER DAY!" end
  end
  if inv_n > 0 or snap.stall[1].item ~= "" or snap.stall[2].item ~= "" then
    goals[#goals + 1] = "SELL " .. math.max(inv_n, 1)
      .. " GOODS, COINS " .. snap.coins
    if headline == "" then headline = "MARKET DAY!" end
  end
  if snap.coins >= 90 then
    goals[#goals + 1] = "GIFT ANA PLANT 35, MOOD "
      .. math.floor(snap.mood or 50)
  end
  local next_can = CAN_PRICE[G.can_tier]
  if dry > 0 and #goals < 3 then
    goals[#goals + 1] = "WATER " .. dry .. " DRY PLOTS"
  elseif empty > 0 and #goals < 3 then
    goals[#goals + 1] = "PLANT " .. empty .. " EMPTY PLOTS"
  elseif next_can and G.coins < next_can and #goals < 3 then
    goals[#goals + 1] = "SAVE " .. next_can .. " FOR "
      .. CAN[G.can_tier + 1].name
  end
  if #goals < 3 then
    goals[#goals + 1] = "TREND " .. ITEMS[G.trend_item].name
      .. " " .. string.upper(G.weather_name)
  end
  if #goals == 0 then
    goals[1] = "FISH + GREET, COINS " .. snap.coins
  end
  while #goals > 3 do table.remove(goals) end
  if headline == "" then headline = "EASY DAY!" end
  -- pricing intent stays inside the manual 0.5x..2.0x band:
  -- A goods premium, C goods move fast, Muse never sets rules
  local mul = focus_grade >= 3 and 1.10
    or focus_grade == 1 and 0.90 or 1.0
  return {
    build_proposal=MOOD.make_build_proposal(),
    day=snap.day, source="fallback", headline=headline,
    stretch_goals=STRETCH_FALLBACK,
    stretch=pick_stretch(STRETCH_FALLBACK, snap.day),
    say=headline, goals=goals, focus_item=focus_item,
    spend_cap=clamp(math.max(35, math.floor(G.coins * 0.10)), 0, 60),
    gift_goal=snap.coins >= 90 and 35 or nil,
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
  local concrete = false
  for _, g in ipairs(goals) do
    if string.find(g, "%d") then concrete = true end
  end
  if not concrete then
    local fb = fallback_plan(snap)
    goals = fb.goals
    if pricing.item == "" then pricing = fb.pricing end
  end
  local bp = MOOD.validate_build_proposal(r.build_proposal)
  if bp and G.lot.proposal_day == snap.day then bp = nil end
  return {day=snap.day, source="muse",
    build_proposal=bp,
    dialogue_pack=MOOD.sanitize_dialogue_pack(r.dialogue_pack),
    stretch_goals=stretch, stretch=pick_stretch(stretch, snap.day),
    headline=type(r.headline) == "string"
      and string.sub(r.headline, 1, 24) or "MUSE PLAN!",
    say=type(r.say) == "string" and string.sub(r.say, 1, 24) or "",
    goals=goals, focus_item=pricing.item, pricing=pricing,
    spend_cap=clamp(math.max(35, math.floor(r.spend_cap
      or math.floor(G.coins * 0.10))), 0, 60),
    -- AUTO strategy comes from Muse's daily plan only
    price_mul_all=type(r.price_mul_all) == "number"
      and clamp(r.price_mul_all, 0.5, 2.0) or nil,
    break_mul=type(r.break_mul) == "number"
      and clamp(r.break_mul, 0.5, 2.0) or nil,
    gift_goal=type(r.gift_goal) == "number"
      and clamp(math.floor(r.gift_goal), 0, 200)
      or (snap.coins >= 90 and 35 or nil),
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
    if clean then
      G.plan = clean
      if clean.dialogue_pack then
        G.dialogue_pack = clean.dialogue_pack end
    end
  end
  if G.plan_requested_day ~= snap.day then
    G.plan_requested_day = snap.day
    fire_avatar_today(snap)  -- beta.50 fixed command, guarded
  end
  report_state(trigger)  -- snapshot carries plan_source
  return G.plan
end
local function poll_plan_response()
  -- Beta.50 has no host.muse_result: this stays a no-op and
  -- the fallback plan stands. Kept as the single wire point
  -- for when a reply route ships.
  if not G.plan or G.plan.source ~= "fallback" or G.plan_decided then
    return
  end
  local fn = ext_host("muse_result")
  if not fn then return end
  local r = fn("avatar_today")
  local clean = r and sanitize_plan(r, G.snapshot or state_snapshot("auto"))
  if clean then
    G.plan = clean
    if clean.dialogue_pack then
      G.dialogue_pack = clean.dialogue_pack end
    report_state("auto")
    toast("MUSE SENT TODAY'S PLAN")
  end
end
local function start_auto_session()
  G.screen, G.auto = "world", true
  G.plan_stats = {earned=0, sold=0, list_value=0, drops=0,
    picked=0, gift0=G.gift_n,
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
    -- AUTO got 70% of list, no haggle premium/tip/rating;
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
  {kind="bench", x=1840,         say="SO COMFY..."},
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
    -- lazy auto-sell: 70% of list, no rating/orders. v0.19.5
    -- (Lin: AUTO stuck at talking spot): never freeze in place
    -- for the whole notice timer -- walk back to the stall
    -- while it counts, sale lands on arrival or timer end.
    G.cust.auto_t = (G.cust.auto_t or 6) - dt
    local dx = (X_STALL + 30) - G.px
    if math.abs(dx) > 14 and G.cust.auto_t > 0 then
      G.face = dx > 0 and 1 or -1
      G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      if not G.cust.noticed then
        G.cust.noticed = true; muse_say("COMING! ONE SEC")
      end
      return
    end
    G.moving = false
    if G.cust.auto_t <= 0 then
      local s = G.stall[G.cust.slot]
      G.auto_sale_mul = 0.70  -- Expert: manual haggle must win
      G.chg = {price=math.floor(s.price * G.auto_sale_mul), will=50}
      finish_sale(0)
    end
    return
  end
  -- bunny first: AUTO must not watch a crop being eaten
  if G.bunny then
    local bx = plot_xy(G.bunny.plot)
    ai.job = {x=bx, act="bonk"}
    local dx = bx - G.px
    if math.abs(dx) > 14 then
      G.face = dx > 0 and 1 or -1
      G.px = G.px + G.face * ai_speed() * dt; G.moving = true
    else
      G.moving = false; ai.wait = 1.2; do_bonk()
    end
    return
  end
  -- starter stock listed before breaks/planting in first AUTO
  -- session: headline loop visible in first 15 minutes
  local needs_list = false
  if not (G.stall[1].id and G.stall[2].id) and G.market_open then
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 then needs_list = true; break end
    end
  end
  if needs_list then G.lazy.t = 0 end
  -- frequent breaks: nap / bench / snack / chat / long fishing
  if G.lazy.t > 0 and not needs_list then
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
  if lazy > 0.05 and not needs_list then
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
    if not needs_list and G.mood >= 46
        and G.gift_day ~= day_number() and G.coins >= 90
        and (not G.plan_active or gift_goal) then
      ai.job = {x=X_VHOUSE, act="gift"}
      local dx = X_VHOUSE - G.px
      if math.abs(dx) > 14 then
        G.face = dx > 0 and 1 or -1
        G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      else
        G.moving = false; ai.wait = 2.5
        MOOD.buy_gift(MOOD.gifts[1], "ANA", true)  -- cheapest: day1 sink
        G.gift_day = day_number(); MOOD.save_mood()
        G.treat_next = 180
      end
      return
    elseif G.mood < 46 then
      local kind = G.mood < 35 and "snack" or "drink"
      local ok, why = MOOD.auto_can_spend(MOOD.treats[kind].price)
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
        muse_say(why == "reserve"
          and "SAVING... NO TREAT" or "TREAT BUDGET DONE")
        G.treat_next = 180
      end
    end
  end
  -- Muse schedule first: go to the scheduled place and do the
  -- scheduled action; farm/sell still use the priority brain
  -- below once there. No entry -> default autopilot.
  local entry = not needs_list and sched_entry() or nil
  if entry then
    local key = entry.from .. ":" .. entry.action
    if G.sched_key ~= key then
      G.sched_key = key; muse_say(entry.say)
    end
  end
  if ai.wait > 0 then return end
  if entry then
    local tx = place_x(entry.place)
    if entry.action == "sleep"
       or ((entry.action == "greet" or entry.action == "stroll")
           and G.greeted_key ~= key) then
      ai.job = {x=tx, act=entry.action, say=entry.say}
      local dx = tx - G.px
      if math.abs(dx) > 14 then
        G.face = dx > 0 and 1 or -1
        G.px = G.px + G.face * ai_speed() * dt; G.moving = true
      else
        G.moving = false; ai.wait = 4 + lazy * 3
        if entry.action ~= "sleep" then G.greeted_key = key end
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
  if not (G.stall[1].id and G.stall[2].id) and G.market_open then
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 then job = {x=X_STALL, act="list"}; break end
    end
  end
  if not job and entry and entry.action == "sell"
     and not (G.stall[1].id and G.stall[2].id) then
    for _, id in ipairs(ITEM_ORDER) do
      if inv_count(id) > 0 then job = {x=X_STALL, act="list"}; break end
    end
  end
  if not job then for i = 1, 12 do
    local pl = G.plots[i]
    if pl.crop and pl.stage >= 2 then job = {x=plot_xy(i), act="pick", plot=i}; break end
  end end
  if not job and G.btree_planted and G.btree_t <= 0 then
    job = {x=X_BTREE, act="shakebanana"}
  end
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
    if job.act == "shakebanana" then MOOD.do_shake_banana()
    elseif job.act == "pick" then do_pick(job.plot)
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
          if G.trend_item ~= other and G.batches[G.trend_item] then
            for _, b in ipairs(G.batches[G.trend_item]) do
              if b.n > 0 and (not best_b or b.g > best_b.g) then
                best_id, best_b = G.trend_item, b
              end
            end
          end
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
      if first_stall_sale() then
        G.cust_t = math.min(G.cust_t, 6)
      else G.cust_t = math.min(G.cust_t, 8) end
      toast("CUSTOMER COMING!"); save()
    end
  end
end


-- ---------- button density: touch-cell registry ----------
-- Lin 2027-01-01: the limit is DENSITY, not visual size. One
-- button per unit area: hit cell >=56x48 (primary >=112x52),
-- centres >=64px apart, hitboxes never overlap, max 8 cells
-- per screen incl. core Exit reserve (world 2, minigames 5).
-- Visuals may be small but centred in their cell. Draw and
-- handle_tap share these centres; sim enumerates MOOD.ui_cells
-- per screen and fails closed on any violation.
MOOD.UI = {
  done={cx=196,cy=54,w=64,h=48},        -- panel DONE/BACK (Exit-safe)
  help={cx=32,cy=32,w=56,h=48}, play={cx=96,cy=168,w=120,h=48},
  auto={cx=224,cy=168,w=120,h=48}, start={cx=160,cy=192,w=128,h=48},
  approve={cx=98,cy=192,w=156,h=52}, skip={cx=236,cy=192,w=104,h=48},
  bp1={cx=58,cy=190,w=100,h=52}, bp2={cx=160,cy=190,w=100,h=52},
  bp3={cx=262,cy=190,w=100,h=52},
  close={cx=160,cy=216,w=128,h=48}, report_close={cx=160,cy=212,w=128,h=48},
  plan_btn={cx=280,cy=176,w=68,h=48}, giftq={cx=60,cy=170,w=112,h=48},
  haggle={{cx=140,cy=104,w=104,h=48},{cx=244,cy=104,w=104,h=48},
          {cx=140,cy=168,w=104,h=48},{cx=244,cy=168,w=104,h=48}},
  settle={cx=192,cy=216,w=160,h=48},
  coins={{cx=176,cy=144,w=56,h=56},{cx=248,cy=144,w=56,h=56},
         {cx=288,cy=208,w=56,h=56},{cx=216,cy=208,w=56,h=56},
         {cx=144,cy=208,w=56,h=56}},
  cook_back={cx=196,cy=54,w=64,h=48}, cook_more={cx=64,cy=54,w=80,h=48},
  cook_go={cx=272,cy=128,w=88,h=52},
  cook_chips={{cx=88,cy=196,w=144,h=56},{cx=232,cy=196,w=144,h=56}},
  list_more={cx=88,cy=54,w=80,h=48},
  list_slots={{cx=104,cy=116,w=112,h=56},{cx=216,cy=116,w=112,h=56}},
  list_chips={{cx=88,cy=196,w=144,h=56},{cx=232,cy=196,w=144,h=56}},
  price_tiers={{cx=64,cy=168,w=96,h=56},{cx=160,cy=168,w=96,h=56},
               {cx=256,cy=168,w=96,h=56}},
  seed_qty={cx=88,cy=54,w=112,h=48},
  seed_cards={{cx=88,cy=118,w=128,h=64},{cx=232,cy=118,w=128,h=64},
              {cx=88,cy=198,w=128,h=64},{cx=232,cy=198,w=128,h=64}},
  tool_can={cx=92,cy=176,w=92,h=48}, tool_rod={cx=228,cy=176,w=92,h=48},
  plant_cards={{cx=88,cy=116,w=144,h=76},{cx=232,cy=116,w=144,h=76},
               {cx=88,cy=196,w=144,h=76},{cx=232,cy=196,w=144,h=76}},
  orders_more={cx=88,cy=54,w=96,h=48},
  order_fills={{cx=232,cy=122,w=76,h=48},{cx=232,cy=186,w=76,h=48}},
  decor_buys={{cx=92,cy=180,w=76,h=48},{cx=228,cy=180,w=76,h=48}},
  gift_buys={{cx=70,cy=178,w=76,h=48},{cx=162,cy=178,w=76,h=48},
             {cx=254,cy=178,w=76,h=48}},
  cart_drinks={{cx=68,cy=116,w=80,h=48},{cx=160,cy=116,w=80,h=48},
               {cx=252,cy=116,w=80,h=48}},
  cart_goods={{cx=88,cy=196,w=96,h=48},{cx=232,cy=196,w=96,h=48}},
  build_houses={{cx=88,cy=118,w=144,h=56},{cx=232,cy=118,w=144,h=56},
                {cx=88,cy=182,w=144,h=56},{cx=232,cy=182,w=144,h=56}},
  build_residents={{cx=64,cy=140,w=96,h=96},{cx=160,cy=140,w=96,h=96},
                   {cx=256,cy=140,w=96,h=96}},
  build_resident_go={cx=160,cy=216,w=160,h=48},
  build_go={cx=232,cy=144,w=120,h=52}, build_change={cx=232,cy=208,w=120,h=52},
  room_exit={cx=64,cy=216,w=64,h=48}, room_mode={cx=160,cy=216,w=96,h=48},
  room_look={cx=256,cy=216,w=96,h=48},
  room_wall={{cx=56,cy=108,w=76,h=56},{cx=160,cy=108,w=76,h=56},
             {cx=264,cy=108,w=76,h=56}},
  room_floor={{cx=44,cy=152,w=64,h=56},{cx=122,cy=152,w=64,h=56},
              {cx=200,cy=152,w=64,h=56},{cx=278,cy=152,w=64,h=56}},
}
-- v0.19.7: haggle 2x2 wide cards (scale-2 names), settle
-- primary below; core Exit reserve x>=236,y<48 stays empty.
function MOOD.cell_hit(c, x, y)
  return x >= c.cx - c.w / 2 and x < c.cx + c.w / 2
     and y >= c.cy - c.h / 2 and y < c.cy + c.h / 2
end
-- worst-case simultaneous clickable cells per screen (sim QA)
function MOOD.ui_cells(screen)
  local U, t = MOOD.UI, {}
  local function add(name, c)
    t[#t + 1] = {name=name, cx=c.cx, cy=c.cy, w=c.w, h=c.h}
  end
  local function adds(name, list)
    for i, c in ipairs(list) do add(name .. i, c) end
  end
  if screen == "title" then
    add("help", U.help); add("play", U.play); add("auto", U.auto)
  elseif screen == "howto" then add("start", U.start)
  elseif screen == "plan" then
    if G.plan and G.plan.build_proposal then
      add("approve", U.bp1); add("not_today", U.bp2); add("save", U.bp3)
    else add("approve", U.approve); add("skip", U.skip) end
  elseif screen == "planview" then add("close", U.close)
  elseif screen == "report" then add("close", U.report_close)
  elseif screen == "world_auto" then
    add("plan", U.plan_btn); add("giftq", U.giftq)
  elseif screen == "haggle" then adds("card", U.haggle); add("settle", U.settle)
  elseif screen == "change" then adds("coin", U.coins)
  elseif screen == "cook" then
    add("back", U.cook_back); add("more", U.cook_more)
    add("cook", U.cook_go); adds("chip", U.cook_chips)
  elseif screen == "list" then
    add("done", U.done)
    if G.list_price and G.list_price > 0 then adds("tier", U.price_tiers)
    else
      add("more", U.list_more); adds("slot", U.list_slots)
      adds("chip", U.list_chips)
    end
  elseif screen == "seeds" then
    add("done", U.done); add("qty", U.seed_qty); adds("card", U.seed_cards)
  elseif screen == "tools" then
    add("done", U.done); add("can", U.tool_can); add("rod", U.tool_rod)
  elseif screen == "plant" then
    add("done", U.done); adds("card", U.plant_cards)
  elseif screen == "orders" then
    add("done", U.done); add("more", U.orders_more)
    adds("fill", U.order_fills)
  elseif screen == "decor" then
    add("done", U.done); adds("buy", U.decor_buys)
  elseif screen == "gift" then
    add("done", U.done); adds("gift", U.gift_buys)
  elseif screen == "cart" then
    add("done", U.done); adds("drink", U.cart_drinks)
    adds("good", U.cart_goods)
  elseif screen == "build_house" then
    add("done", U.done); adds("house", U.build_houses)
  elseif screen == "build_resident" then
    add("done", U.done); adds("resident", U.build_residents)
    add("build", U.build_resident_go)
  elseif screen == "build_confirm" then
    add("done", U.done); add("build", U.build_go)
    add("change", U.build_change)
  elseif screen == "interior_floor" then
    add("exit", U.room_exit); add("mode", U.room_mode)
    add("look", U.room_look); adds("slot", U.room_floor)
  elseif screen == "interior_wall" then
    add("exit", U.room_exit); add("mode", U.room_mode)
    add("look", U.room_look); adds("slot", U.room_wall)
  end
  return t
end
G.qa_ui_cells = MOOD.ui_cells  -- sim/QA density assertion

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
  host.rect(0, 158, W, 20, night and 0x46684F or 0x6FB86A)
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
-- Button density (Lin 2027-01-01): see MOOD.UI registry.
-- Panel DONE visual centred in its 64x48 cell at (272,54).
function MOOD.panel(title)
  cream_card(16, 24, 288, 208, 0xFFF3D8)
  spr("sparkle", 26, 38, 1)
  host.text(48, 42, title, C.ink, 2)  -- <=9 chars: ends <=156
  -- DONE left of the core Exit reserve (x>=236, y<48)
  btn(164, 36, 64, 36, C.mintD, "DONE", C.white, 2)
end
local function draw_title()
  draw_sky(); house_mushroom(90 + G.cam); tree_draw(560, true)
  stall_draw(700, player_stall_sprite(), nil, player_stall_sign(), G.stall)
  draw_avatar("player", 160, 146, 64, "wave", false, 1)
  cream_card(52, 16, 180, 52, C.orange)  -- clear of Exit reserve
  G.display_name = "Muse Village"  -- app id stays market-farm (save/Store upgrade)
  text_c(160, 26, "MUSE VILLAGE", C.ink, 2)
  text_c(160, 50, "MARKET FARM - GROW COOK SELL", C.muted, 1)
  btn(40, 146, 112, 44, C.mintD, "PLAY", C.white, 2)  -- cell 120x48
  spr("sparkle", 130, 156, 1)
  btn(168, 146, 112, 44, C.blue, "AUTO", C.white, 2)  -- cell 120x48
  spr("coin", 256, 154, 1 + math.floor(G.t * 6) % 4)
  -- re-view how-to anytime; visual 44x40 centred in 56x48 cell
  btn(10, 12, 44, 40, C.orange, "?", C.ink, 2)
end
-- how-to in-app (Lin 2026-12-31): core page consent only;
-- shown on first PLAY, AUTO goes straight in, ? re-views anytime
function MOOD.draw_howto()
  draw_sky(); house_mushroom(90 + G.cam); tree_draw(560, true)
  stall_draw(700, player_stall_sprite(), nil, player_stall_sign(), G.stall)
  cream_card(32, 40, 204, 112, C.orange)  -- clear of Exit reserve
  text_c(134, 50, "HOW TO PLAY", C.ink, 2)
  text_c(134, 78, "Hold edge: walk", C.ink, 2)
  text_c(134, 100, "Tap bubbles", C.ink, 2)
  text_c(134, 122, "Haggle + change", C.ink, 2)
  btn(100, 170, 120, 44, C.mintD,
      G.howto_enter and "START" or "CLOSE", C.white, 2)  -- hit 128x48
end

-- daily plan approval card: morning / first AUTO entry
-- (device-initiated request while on; fallback if Muse quiet).
-- Parchment (Lin 2026-12-31) matching AUTO PLAN panel + home
-- board summary: aged paper on wood, ink text, ribbon + wax
-- seal, quill strokes. Bitmap font has no cursive; ink-brown
-- text + per-line offsets carry the handwriting feel.

-- Minimum font (Lin 2027-01-01): must-read text scale >= 2.
-- Plan strings shortened for display so scale 2 fits 320 wide
-- (12px/char -> ~20 chars with checkbox); full goal text kept
-- in plan.goals for state/checks, only display is trimmed.
function MOOD.plan_short(g, maxn)
  g = string.gsub(g, ", MOOD %d+", "")
  g = string.gsub(g, ", COINS %d+", "")
  g = string.gsub(g, "^ORDER (%w+) ", "%1: ")
  g = string.gsub(g, " RIPE CROPS", " RIPE")
  g = string.gsub(g, " DRY PLOTS", " DRY")
  g = string.gsub(g, " EMPTY PLOTS", " EMPTY")
  if #g > (maxn or 20) then
    g = string.sub(g, 1, maxn or 20)
    g = string.gsub(g, "%s+%S*$", "")
  end
  return g
end
function MOOD.plan_trend_short()
  return "TREND " .. ITEMS[G.trend_item].name .. " "
    .. string.upper(G.weather_name)
end
function MOOD.draw_plan()
  host.rect(0, 0, W, H, 0x4A3220)  -- dark wood table
  for x = 0, 320, 64 do host.rect(x, 0, 3, H, 0x3A2818) end
  -- v0.19.5 min-font: bigger paper, every line scale 2,
  -- pitch 19; strings shortened, nothing shrunk to fit.
  MOOD.paper(20, 6, 280, 156, false)
  host.rect(22, 8, 276, 4, 0x8A5A3B)  -- burnt top edge
  -- ribbon + wax seal top-right, clear of title/goals
  host.rect(241, 48, 14, 10, 0xA83232)  -- seal below Exit reserve
  host.circle(248, 68, 13, 0x8A2020)
  host.circle(248, 68, 9, 0xB03A3A)
  text_c(248, 61, "M", 0xF3E2BC, 2)
  text_c(130, 14, "TODAY'S PLAN", 0x4A3220, 2)
  local plan = G.plan or {}
  local hl = MOOD.plan_short(plan.headline or "EASY DAY!", 17)
  text_bold_c(130, 34, hl, 0x8A2020, 2)
  for i, g in ipairs(plan.goals or {}) do
    if i > 3 then break end
    local y = 52 + (i - 1) * 18
    host.rect(34, y, 13, 13, 0xC8B090)  -- empty ink box
    host.rect(36, y + 2, 9, 9, 0xF3E2BC)
    host.text(54, y, MOOD.plan_short(g), 0x4A3220, 2)
  end
  local bp = plan.build_proposal
  G.plan_footer = (plan.source == "muse" and "FROM YOUR MUSE"
    or "LOCAL PLAN")
  if bp then
    text_bold_c(160, 107, "BUILD " .. string.upper(bp.house)
      .. " FOR " .. MOOD.npc_name(bp.resident) .. "?", 0x8A2020, 2)
    text_bold_c(160, 124, bp.cost .. " COINS TOMORROW", C.ink2, 2)
    -- trend + source one scale-2 line (both must-read)
    text_bold_c(160, 141, MOOD.plan_short(
      ITEMS[G.trend_item].name .. " "
      .. string.upper(G.weather_name) .. " - "
      .. (plan.source == "muse" and "MUSE" or "LOCAL"), 22),
      0x4A3220, 2)
  else
    text_c(160, 107, "TREATS " .. (plan.spend_cap or 0)
      .. (plan.gift_goal and (" GIFT " .. plan.gift_goal) or ""),
      0x8A2020, 2)
    text_bold_c(160, 124, MOOD.plan_trend_short(), 0x4A3220, 2)
    text_bold_c(160, 141, G.plan_footer, 0x8A2020, 2)
  end
  if bp then  -- 3 large targets, AUTO never big-spends unasked
    btn(12, 168, 92, 44, C.mintD, "BUILD", C.white, 2)
    btn(114, 168, 92, 44, 0x8A5A3B, "SKIP", 0xF3E2BC, 2)
    btn(216, 168, 92, 44, C.blue, "SAVE", C.white, 2)
  else
    btn(24, 168, 148, 48, C.mintD, "APPROVE", C.white, 2) -- cell 156x52 primary
    btn(188, 172, 96, 40, 0x8A5A3B, "SKIP", 0xF3E2BC, 2) -- cell 104x48
  end
end
-- AUTO plan progress: goals/schedule with ink checkmarks.
-- Parchment panel (Lin art direction): aged paper, torn/burnt
-- edges, wax seal + ribbon, hand-drawn check strokes. Firmware
-- text is a fixed bitmap font (no cursive), so handwriting feel
-- = ink-brown text, per-line offsets, quill strokes; labelled
-- honestly in README, true handwriting font is not on device.
function MOOD.plan_checks()
  local plan, goals, sched = G.plan or {}, {}, {}
  local ripe = 0
  for _, pl in ipairs(G.plots) do
    if pl.crop and pl.stage >= 2 then ripe = ripe + 1 end
  end
  for _, g in ipairs(plan.goals or {}) do
    local done = false
    local qty = tonumber(string.match(g, "(%d+)")) or 1
    local st = G.plan_stats
    if string.find(g, "RIPE") or string.find(g, "PICK") then
      done = st ~= nil and (st.picked or 0) >= qty
    elseif string.find(g, "ORDER") then
      local n = tonumber(string.match(g, "(%d+)X")) or 1
      done = st ~= nil and orders_done_n() - (st.orders0 or 0) >= 1
        and n >= 1 and orders_done_n() > (st.orders0 or 0)
    elseif string.find(g, "SELL") then
      done = st ~= nil and st.sold >= qty
    elseif string.find(g, "GIFT") then
      done = st ~= nil and G.gift_n - (st.gift0 or 0) >= 1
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
function MOOD.ink_check(x, y, done, now)
  if done then  -- hand-drawn tick: two ink strokes
    host.line(x, y + 7, x + 6, y + 13, 0x3A6B35)
    host.line(x + 6, y + 13, x + 16, y - 2, 0x3A6B35)
    host.line(x, y + 9, x + 6, y + 15, 0x3A6B35)
  elseif now then
    host.circle(x + 7, y + 7, 6, 0xB07A2A)
  else
    host.rect(x, y, 14, 14, 0xC8B090)
    host.rect(x + 2, y + 2, 10, 10, 0xF3E2BC)
  end
end
function MOOD.draw_planview()
  host.rect(0, 0, W, H, 0x4A3220)  -- dark wood table
  -- v0.19.5 min-font: all scale 2, single column; schedule
  -- shows NOW + NEXT only instead of 6 tiny 2-column rows.
  MOOD.paper(16, 8, 288, 184, false)
  host.rect(18, 10, 284, 4, 0x8A5A3B)  -- burnt top edge
  host.rect(241, 48, 14, 10, 0xA83232)  -- seal below Exit reserve
  host.circle(248, 68, 13, 0x8A2020)
  host.circle(248, 68, 9, 0xB03A3A)
  text_c(248, 61, "M", 0xF3E2BC, 2)
  text_c(130, 16, "TODAY'S PLAN", 0x4A3220, 2)
  local plan = G.plan or {}
  local goals, sched = MOOD.plan_checks()
  G.planview_goals, G.planview_sched = goals, sched  -- sim/QA
  local y = 52  -- goal rows below Exit reserve (y>=48)
  for i, g in ipairs(goals) do
    if i > 3 then break end
    MOOD.ink_check(32, y, g.done, false)
    host.text(54, y, MOOD.plan_short(g.text), 0x4A3220, 2)
    y = y + 20
  end
  -- stretch joke goal: crossed out after half a day
  local crossed = G.hour >= 15
  G.planview_stretch = {text=plan.stretch or "", crossed=crossed}
  if plan.stretch then
    local st = MOOD.plan_short(plan.stretch, 20)
    host.text(54, y, st, C.muted, 2)
    if crossed then  -- hand-drawn strikethrough, two strokes
      host.line(52, y + 7, 56 + #st * 12, y + 5, 0xA83232)
      host.line(52, y + 10, 56 + #st * 12, y + 8, 0xA83232)
    end
    y = y + 22
  end
  -- NOW + NEXT schedule rows (scale 2, single column)
  local rows = {}
  for i, e in ipairs(sched) do
    if e.now then rows[#rows + 1] = {"NOW", e}
      if sched[i + 1] then rows[#rows + 1] = {"NEXT", sched[i + 1]} end
      if sched[i + 2] then rows[#rows + 1] = {"THEN", sched[i + 2]} end
      break
    end
  end
  if #rows == 0 and sched[1] then
    rows = {{"NEXT", sched[1]}}
    if sched[2] then rows[#rows + 1] = {"THEN", sched[2]} end
  end
  G.planview_rows = #rows
  for _, r in ipairs(rows) do
    if y > 176 then break end
    MOOD.ink_check(32, y, r[2].done, r[2].now)
    host.text(54, y, MOOD.plan_short(r[1] .. " " .. r[2].text, 20),
      r[2].now and 0x8A2020 or 0x4A3220, 2)
    y = y + 20
  end
  btn(100, 196, 120, 40, 0x8A5A3B, "CLOSE", 0xF3E2BC, 2) -- cell 128x48
end
-- summary card: only from home message board bubble
function MOOD.draw_report()
  host.rect(0, 0, W, H, 0x4A3220)  -- wood board
  for x = 0, 320, 64 do host.rect(x, 0, 3, H, 0x3A2818) end
  MOOD.paper(20, 6, 280, 178, true)
  -- v0.19.6 min-font: every row scale 2, strings shortened to
  -- <=22 chars; perk/hint rows dropped (perk in list panel,
  -- trend kept here), spend detail trimmed to first item.
  text_c(130, 14, "HOME BOARD", 0x4A3220, 2)
  local r = G.report or {}
  text_c(130, 32, MOOD.plan_short(G.report and (r.line or "")
    or "NO NOTE - RUN AUTO", 17), C.muted, 2)
  G.board_text_scale = 2
  text_c(160, 50, "EARNED +" .. (r.earned or 0)
    .. " COINS " .. G.coins, C.ink, 2)
  text_c(160, 68, "SOLD " .. (r.sold or 0)
    .. " ORDERS " .. (r.orders or 0), C.ink, 2)
  text_c(160, 86, MOOD.plan_short("DROPS " .. (r.drops or 0)
    .. " BREAKS " .. (r.breaks or 0)
    .. " OOPS " .. (r.mistakes or 0), 22), C.ink, 2)
  local spend1 = string.match(r.spend_log or "", "^%S+") or ""
  text_c(160, 104, MOOD.plan_short("TREATS -" .. (r.spend or 0)
    .. (spend1 ~= "" and " " .. spend1 or ""), 22), C.ink, 2)
  text_c(160, 122, G.request
    and ("REQ " .. ITEMS[G.request.item].name .. " "
      .. G.request.price)
    or (r.extra or 0) > 0
    and ("MANUAL EST +" .. r.extra)
    or "MANUAL EST SAME", C.ink, 2)
  host.line(48, 140, 272, 139, 0xC8B090)  -- ink rule
  text_c(160, 146, "RATING " .. MOOD.rating_label()
    .. " MOOD " .. math.floor(G.mood), C.ink2, 2)
  text_c(160, 164, MOOD.plan_trend_short(), 0x4A3220, 2)
  btn(100, 190, 120, 44, C.mintD, "CLOSE", C.white, 2) -- cell 128x48
end
-- Snack cart (v0.18): drinks to take home (sell/cook/order)
-- + 2 rotating market goods/day. AUTO treat drink stays the
-- small consumed juice in buy_treat; this is manual shopping.
MOOD.CART_DRINKS = {{id="juice", price=20}, {id="soda", price=18},
                    {id="milk", price=24}}
MOOD.MARKET_GOODS = {"apple","orange","lemon","melon","grape",
                     "tomato","corn","eggplant"}
function MOOD.cart_goods()
  local day = day_number()
  local a = MOOD.MARKET_GOODS[daily_pick(day, 401, #MOOD.MARKET_GOODS)]
  local b = MOOD.MARKET_GOODS[daily_pick(day, 409, #MOOD.MARKET_GOODS)]
  if b == a then
    b = MOOD.MARKET_GOODS[daily_pick(day, 409, #MOOD.MARKET_GOODS)
      % #MOOD.MARKET_GOODS + 1]
  end
  local function good(id)
    return {id=id, price=math.floor(ITEMS[id].price * 0.6 + 0.5)}
  end
  return {good(a), good(b)}
end
function MOOD.buy_cart(id, price)
  if G.coins < price then
    toast("NOT ENOUGH COINS"); host.tone(300, 90); return false
  end
  G.coins = G.coins - price
  add_inv(id, 2, 1)
  G.mood = clamp(G.mood + 6, 0, 100)
  MOOD.record_spend(ITEMS[id].name, price)
  toast(ITEMS[id].name .. " -" .. price .. "  MOOD+6")
  host.tone(880, 80); save(); MOOD.save_mood()
  return true
end
function MOOD.draw_cart()
  scene_bg(true); MOOD.panel("CART")
  text_c(92, 62, "DRINKS+GOODS", C.ink, 2)
  -- density: whole card is the cell (pitch 92 / 144, rows 80)
  for i, d in ipairs(MOOD.CART_DRINKS) do
    local c = MOOD.UI.cart_drinks[i]
    cream_card(c.cx - 42, 78, 84, 76, 0xBCE8F7)
    item_icon(d.id, nil, c.cx, 96, 10)
    text_c(c.cx, 112, ITEMS[d.id].name, C.ink, 2)
    btn(c.cx - 40, 128, 80, 24, C.blue, "BUY " .. d.price,
      C.white, 2, G.coins < d.price)
  end
  for i, g in ipairs(MOOD.cart_goods()) do
    local c = MOOD.UI.cart_goods[i]
    cream_card(c.cx - 64, 164, 128, 64, 0xD8F0C8)
    text_c(c.cx, 170, ITEMS[g.id].name, C.ink, 2)
    item_icon(g.id, nil, c.cx - 36, 204, 10)
    btn(c.cx - 12, 192, 72, 26, C.mintD, "BUY " .. g.price,
      C.white, 2, G.coins < g.price)
  end
end
-- Build card (v0.18): house choices with ghost preview ->
-- resident picker (twin rule) -> confirm 800 -> scaffold.
function MOOD.draw_build()
  scene_bg(true)
  local b = G.build or {step="house", house="round", resident="ana"}
  MOOD.panel(b.step == "house" and "HOUSE"
    or b.step == "resident" and "RESIDENT" or "BUILD?")
  local h = MOOD.lot_house(b.house)
  if b.step == "house" then
    -- v0.19.7: 2x2 wide cards, house names scale 2
    -- (MUSHROOM fits); ghost preview moves to confirm step
    text_c(160, 76, "PICK A HOUSE", C.ink, 2)
    for i, hh in ipairs(MOOD.LOT_HOUSES) do
      local c = MOOD.UI.build_houses[i]
      btn(c.cx - 64, c.cy - 26, 128, 52,
        hh.id == b.house and C.mintD or C.blue, hh.name, C.white, 2)
    end
    return
  end
  if b.step == "resident" then
    -- resident cards across (pitch 96) + BUILD on same screen:
    -- resident/confirm merged, only BUILD is green confirm
    text_c(160, 76, h.name .. ": PICK ONE", C.ink, 2)
    local tier_name = {stranger="NEW", regular="REGULAR",
                       friend="FRIEND"}
    for i, r in ipairs(MOOD.LOT_RESIDENTS) do
      local c = MOOD.UI.build_residents[i]
      cream_card(c.cx - 46, 92, 92, 96,
        r == b.resident and 0xD8F0C8 or 0xF7C9C9)
      draw_avatar(r, c.cx, 154, 52, "idle", false, 1)
      MOOD.twin_mark(r, c.cx, 154, 52)
      text_c(c.cx, 158, MOOD.npc_name(r), C.ink, 2)
      text_c(c.cx, 174, tier_name[MOOD.friend_tier(r)], C.muted, 2)
    end
    btn(88, 196, 144, 40, C.mintD, "BUILD 800", C.white, 2,
      G.coins < MOOD.BUILD_COST)
    return
  end
  -- confirm: ghost preview left, resident + actions right
  host.rect(28, 182, 140, 12, 0xC8A878)
  host.rect(28, 182, 140, 3, 0xA8845C)
  if h.id == "round" then spr("house_round", 98 - 40, 75)
  elseif h.id == "wide" then spr("house_wide", 98 - 61, 101)
  elseif h.id == "aframe" then spr("house_aframe", 98 - 44, 69)
  else spr("house_mushroom", 98 - 59, 70, 1) end
  for i = 0, 6 do
    host.rect(30 + i * 20, 70, 11, 3, 0x8A2020)
    host.rect(30 + i * 20, 196, 11, 3, 0x8A2020)
  end
  pill2(34, 202, 128, "PREVIEW", 0x8A2020)
  draw_avatar(b.resident, 252, 88, 44, "wave", true, 1)
  MOOD.twin_mark(b.resident, 252, 88, 44)
  text_c(252, 92, MOOD.npc_name(b.resident), C.ink, 2)
  text_c(252, 108, h.name, C.ink2, 2)
  local c = MOOD.UI.build_go
  btn(c.cx - 58, c.cy - 22, 116, 44, C.mintD, "BUILD 800",
    C.white, 2, G.coins < MOOD.BUILD_COST)
  c = MOOD.UI.build_change
  btn(c.cx - 58, c.cy - 22, 116, 44, 0x8A5A3B, "CHANGE",
    0xF3E2BC, 2)
end
function MOOD.draw_gift()
  scene_bg(true); MOOD.panel("GIFT")
  text_c(104, 62, "FOR ANA", C.ink, 2)
  for i, g in ipairs(MOOD.gifts) do
    local c = MOOD.UI.gift_buys[i]
    cream_card(c.cx - 44, 82, 88, 104, i == 2 and 0xF7C9C9 or 0xBCE8F7)
    spr("decor", c.cx - 32, 88, g.frame)
    text_c(c.cx, 140, g.name, C.ink, 2)
    btn(c.cx - 42, 158, 84, 40, C.pink, "GIFT " .. g.price,
      C.white, 2, G.coins < g.price)  -- cell 76x48
  end
  pill2(52, 198, 216, "MOOD +8 ANA LOVES", C.ink)
end
-- v0.19.8 (Lin): gold hero triangle only while the twin NPC
-- is actually drawn in this viewport; mirror every world
-- twin draw condition (stall sellers, snack, lot resident,
-- customer, request) so marker == twin on screen.
function MOOD.twin_on_screen()
  if visible(X_SEED, 70)
      and not (G.request and G.request.state == "ask")
      and MOOD.is_twin("ana") then return true end
  if visible(X_DECOR, 70)
      and MOOD.is_twin("girl") then return true end
  if visible(X_SNACK, 56)
      and MOOD.is_twin("mapupu") then return true end
  if visible(X_LOT, 110) and G.lot and G.lot.state >= 2
      and MOOD.is_twin(G.lot.resident) then return true end
  if G.cust and visible(G.cust.x, 60)
      and MOOD.is_twin(G.cust.who) then return true end
  if G.request and visible(G.request.x, 50)
      and MOOD.is_twin(G.request.who) then return true end
  return false
end
local function draw_world()
  G.signs_shown = 0; G.sign_labels = ""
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
    if not G.bubble then MOOD.sign_pill(x, 126, 52, "POT") end
  end
  if visible(196, 30) then spr("decor", sx(196) - 32, 160, 2) end
  farm_draw()
  house_wide(760)  -- wide house, farm/street gap
  if visible(680, 44) then spr("decor", sx(680) - 32, 158, 4) end
  MOOD.banana_tree_draw()
  tree_draw(X_TREE, G.tree_t <= 0)
  if visible(1055, 30) then spr("decor", sx(1055) - 32, 160, 3) end
  local selling = G.cust and G.cust.state == "wait"
    and math.abs(G.px - X_STALL) < 90
  G.seller_open = selling and true or false
  stall_draw(X_STALL, player_stall_sprite(),
    selling and "player" or nil, player_stall_sign(), G.stall)
  -- v0.19.8 (Lin device): booth NPCs render whenever the
  -- booth is on screen, not only when player is close;
  -- interaction/bubble proximity rules unchanged. Ana
  -- leaves seed booth only while she is the requester.
  G.sellers_drawn = ""
  stall_draw(X_SEED, "stall_purple",
    (not (G.request and G.request.state == "ask"))
      and "ana" or nil,
    (math.abs(G.px - X_SEED) < 110 and math.abs(G.px - X_SEED) <= math.abs(G.px - X_DECOR)) and "SEEDS" or "", SEED_GOODS)
  stall_draw(X_DECOR, "stall_green", "girl",
    (math.abs(G.px - X_DECOR) < 110 and math.abs(G.px - X_DECOR) < math.abs(G.px - X_SEED)) and "DECOR" or "", decor_goods())
  if visible(X_SNACK, 56) then  -- drinks/snack cart, pixel prop
    local x = sx(X_SNACK)
    draw_avatar("mapupu", x, 176, 44, "idle", false, 1)
    MOOD.twin_mark("mapupu", x, 176, 44)
    G.sellers_drawn = G.sellers_drawn .. "mapupu,"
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
    MOOD.sign_pill(x, 182, 80, "SNACKS")
  end
  -- gap fillers (v0.19.8): fence rails + path stones in the
  -- widened gaps so spacing reads as street, not emptiness
  for _, gx in ipairs({1215, 1385, 1545, 1695, 1840}) do
    if visible(gx, 40) then
      local x = sx(gx)
      host.rect(x - 26, 186, 52, 4, 0xA8764A)
      host.rect(x - 26, 196, 52, 4, 0xA8764A)
      for i = -1, 1 do host.rect(x + i * 22 - 2, 180, 5, 26, 0x8A5A3B) end
      host.circle(x - 14, 216, 5, 0xC8B898)
      host.circle(x + 12, 220, 6, 0xB8A888)
    end
  end
  house_round(X_VHOUSE)
  if G.gift_frame > 0 and visible(X_VHOUSE, 60) then
    -- gifted decor on villager house exterior slot
    spr("decor", sx(X_VHOUSE) + 18, 158, G.gift_frame)
    spr("sparkle", sx(X_VHOUSE) + 42, 146, 3)
  end
  house_aframe(X_AFRAME)
  if visible(1840, 40) then  -- bench for lazy breaks
    local bx = sx(1840)
    capsule(bx - 26, 190, 52, 8, 0xA8764A)
    capsule(bx - 26, 178, 52, 7, 0xC89868)
    host.rect(bx - 22, 198, 6, 14, 0x8A5A3B)
    host.rect(bx + 16, 198, 6, 14, 0x8A5A3B)
  end
  camphor_draw(1995)
  if visible(1700, 30) then spr("decor", sx(1700) - 32, 160, 3) end
  lake_draw()
  MOOD.lot_draw()
  bunny_draw()
  if G.cust and visible(G.cust.x, 60) then
    local x = sx(G.cust.x)
    draw_avatar(G.cust.who, x, 214, 64,
      G.cust.state == "walk" and "walk" or "idle", true, 1)
    MOOD.twin_mark(G.cust.who, x, 214, 64)
    if G.cust.state == "wait" then
      local bob = math.sin(G.t * 3) * 2
      local bx = clamp(x, 84, 236)  -- anchored to customer
      G.cust_bubble_y = 72
      MOOD.owner_ring(x, 214)
      rrect(bx - 80, 62 + bob, 160, 56, 12, C.ink)
      rrect(bx - 78, 64 + bob, 156, 52, 10, C.cream)
      capsule(bx - 74, 58 + bob, 62, 14, C.pink)
      text_bold_c(bx - 43, 62 + bob, PERS[G.cust.pers], C.white, 1)
      text_c(bx, 75 + bob, "IS THIS", C.ink, 2)
      text_c(bx, 91 + bob, "AVAILABLE?", C.ink, 2)
      MOOD.qa_bubble("customer", bx - 80, 62 + bob, 160, 56,
        bx - 60, 75 + bob, 120, 30)
      G.bubble_tail = true
      G.bubble_anchor_dx = math.abs(bx - x)
      host.circle(x + 10, 124 + bob, 5, C.cream)
      host.circle(x + 5, 136 + bob, 3, C.cream)
      host.circle(bx + 64, 78 + bob, 11, 0xFFF3C4)
      text_c(bx + 64, 72 + bob, PERS_ICON[G.cust.pers], C.red, 2)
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
  -- hero marker: gold triangle only with twin on screen (Lin)
  G.hero_marker = (not G.seller_open) and MOOD.twin_on_screen()
  if G.hero_marker then
    local mx, my = sx(G.px), p_feet - 82 + math.sin(G.t * 4) * 2
    host.rect(mx - 8, my, 16, 5, 0xFFD93A)
    host.rect(mx - 5, my + 5, 10, 5, 0xFFD93A)
    host.rect(mx - 2, my + 10, 5, 5, 0xB07A2A)
  end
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
    host.circle(px + 46, 150, 17, C.cream)
    if G.last_fish_t > 0 and G.last_fish then
      item_icon("fish", nil, px + 46, 150, 8, G.last_fish.name)
    else
      item_icon("fish", nil, px + 46, 150, 8, "CATFISH")
    end
    if G.fish_phase == "struggle" then
      pill2(px + 10, 114, 72, "TAP!", C.red)
    else
      pill2(px - 18, 114, math.min(160, #G.last_fish.name * 12 + 20),
        G.last_fish.name, 0x4A3220)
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
    MOOD.twin_mark(G.request.who, rx, 200, 56)
    if not (G.bubble and G.bubble.act == "request") then
      item_icon(G.request.item, G.request.grade, rx + 26, 132, 8)
    end
    if G.bubble and G.bubble.act == "request"
        and G.request.state == "waiting" then
      local cx = clamp(rx, 84, 236)
      local bob = math.sin(G.t * 3) * 2
      local rlines = wrap_lines(G.bubble.label, 12)
      local rh = 22 + #rlines * 16
      MOOD.owner_ring(rx, 200)
      rrect(cx - 80, 118 - rh + bob, 160, rh, 12, C.ink)
      rrect(cx - 78, 120 - rh + bob, 156, rh - 4, 10, C.cream)
      capsule(cx - 74, 112 - rh + bob, 62, 14, C.pink)
      text_bold_c(cx - 43, 116 - rh + bob,
        MOOD.npc_name(G.request.who), C.white, 1)
      for i, l in ipairs(rlines) do
        text_c(cx, 130 - rh + (i - 1) * 16 + bob, l, C.ink, 2)
      end
      MOOD.qa_bubble("request", cx - 80, 118 - rh + bob, 160, rh,
        cx - 72, 130 - rh + bob, 144, #rlines * 16 - 2)
      G.bubble_tail = true
      G.bubble_anchor_dx = math.abs(cx - rx)
      host.circle(rx + 10, 124 + bob, 5, C.cream)
      host.circle(rx + 5, 136 + bob, 3, C.cream)
    elseif not G.bubble then
      pill2(rx - 62, 100, 124,
        ITEMS[G.request.item].name .. " " .. G.request.price,
        C.ink)
    end
  end
  foreground()
  if G.bubble then
    local b = G.bubble
    local px = sx(G.px)
    if b.wide then
      -- hit rect centred on the visible customer dialogue bubble
      b.x, b.y, b.w, b.h = clamp(sx(G.cust and G.cust.x
        or (G.request and G.request.x) or G.px), 84, 236),
        91, 184, 68
    elseif b.label2 then
      -- dual action bubbles flank the player, staggered
      -- heights, both tails lead back to the player
      MOOD.owner_ring(px, 214)
      local x1, y1 = thought_bubble(px - 78, 66, b.label, b.act, px)
      local x2, y2 = thought_bubble(px + 88, 84, b.label2, b.act2, px)
      b.x, b.y, b.r = x1, y1, 46; b.x2, b.y2 = x2, y2
    else
      MOOD.owner_ring(px, 214)
      local x1, y1 = thought_bubble(px, 72, b.label, b.act, px)
      b.x, b.y, b.r = x1, y1, 46  -- 92px diameter hit circle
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
  capsule(6, 202, 60, 9, C.grassD)
  local hop = G.hag.flash > 0 and math.abs(math.sin(G.t * 10)) * 4 or 0
  draw_avatar(G.cust.who, 44, 192 - hop, 96,
    G.hag.flash > 0 and "idle" or "talk", true, 1)
  host.circle(70, 52, 13, C.cream); host.circle(60, 66, 6, C.cream)
  host.circle(56, 76, 4, C.cream)
  text_c(70, 45, PERS_ICON[G.cust.pers], C.red, 2)
  if G.hag.flash > 0 then
    local rise = (0.9 - G.hag.flash) * 18
    pill2(2, 96 - rise, 84, G.hag.msg, C.red)
  end
  -- item mini card at customer's feet: icon + name scale 2
  cream_card(4, 194, 104, 44, nil)
  item_icon(slot.id, slot.grade, 56, 206, 8, slot.sp)
  text_c(56, 220, ITEMS[slot.id].name, C.ink, 2)
  -- willingness card clear of Exit reserve (x>=236, y<48)
  cream_card(96, 4, 136, 34, 0xF7C9C9)
  host.text(98, 7, "WILLINGNESS", C.ink, 2)
  glossy_bar(104, 24, 120, 10, clamp(G.hag.will_disp, 0, 100) / 100,
             0xF76A8A)
  -- price strip: icon, base -> current, moves left pill
  cream_card(96, 42, 136, 30, 0xFFF3D8)
  item_icon(slot.id, slot.grade, 112, 57, 8, slot.sp)
  host.text(128, 50, tostring(G.hag.base) .. ">"
    .. tostring(G.hag.price),
    G.hag.price >= G.hag.base and C.mintD or C.red, 2)
  pill2(238, 50, 76, "LEFT " .. (4 - G.hag.moves), C.ink2)
  -- v0.19.7: 2x2 wide move cards, name + effect scale 2
  for i = 1, 4 do
    local c = MOOD.UI.haggle[i]
    local p = G.press
    local down = p and MOOD.cell_hit(c, p.x, p.y)
    local dy = down and 2 or 0
    cream_card(c.cx - 50, c.cy - 26 + dy, 100, 52 - dy, HAG_COL[i])
    text_c(c.cx, c.cy - 20 + dy, HAG_BTNS[i], C.ink, 2)
    text_c(c.cx, c.cy + 2 + dy, HAG_SUB[i], 0x4A3220, 2)
    G.haggle_label_w = #HAG_BTNS[i] * 12  -- DISCOUNT 96 in 100 card
  end
  rrect(112, 194, 160, 46, 12, C.ink)  -- primary outline
  btn(116, 198, 152, 38, C.orange, "SETTLE " .. G.hag.price,
    C.white, 2)  -- cell 160x48 primary, not grass-green
  G.settle_visual = "orange-outline"
end

-- ---------- make change: rich scene (change_minigame mock) ----------
local COIN_VALS = {50, 20, 10, 5, 1}
function MOOD.coin_pos(i)  -- density pitch 72: 50/20 top, 1/5/10 bottom
  local c = MOOD.UI.coins[i]
  return c.cx, c.cy
end
function MOOD.coin_draw(x, y, r, v, pressed)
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
    item_icon(slot.id, slot.grade, 24, 171, 8, slot.sp)
    rrect(6, 190, 36, 18, 8, C.cream)
    text_c(24, 192, tostring(ch.price), C.ink, 2)
  end
  pill(24, 52, 68, player_stall_sign(), C.ink)
  -- customer drawn after tray (density tray is wider/higher)
  capsule(80, 208, 54, 9, C.grassD)
  local bob = ch.phase == "done" and math.abs(math.sin(G.t * 9)) * 6
    or math.sin(G.t * 3) * 2
  -- dialogue card: price / paid / change due
  cream_card(96, 6, 136, 64, 0xF7C9C9)  -- clear of Exit reserve
  capsule(100, 0, 68, 14, C.pink)
  text_c(134, 4, PERS[G.cust.pers], C.white, 1)
  if ch.phase == "done" then
    text_c(164, 18, "THANK YOU!", C.ink, 2)
    text_c(164, 40, "SOLD " .. ch.price, C.mintD, 2)
  else
    -- PRICE/PAID/LEFT all scale 2, three rows (v0.19.7)
    text_c(164, 12, "PRICE " .. ch.price, C.ink, 2)
    text_c(164, 30, "PAID " .. ch.pay, C.ink2, 2)
    text_c(164, 48, "LEFT " .. (ch.due - ch.given), C.red, 2)
  end
  host.circle(120, 76, 6, C.cream); host.circle(114, 86, 4, C.cream)
  if ch.phase == "done" then
    cream_card(142, 92, 170, 62, 0xFFF3D8)
    text_c(227, 98, "SELLER RATING", C.ink, 2)
    star_row(227, 126, ch.stars, 5)
    pill2(142, 158, 170, "TAP TO FINISH", C.ink)
    draw_avatar(G.cust.who, 104, 212 - bob, 72, "wave", true, 1)
  else
    -- patience hearts + glossy timer
    hearts_row(144, 76, math.ceil(clamp(ch.t / 20, 0, 1) * 3))
    glossy_bar(208, 78, 104, 14, clamp(ch.t / 20, 0, 1),
               ch.t > 6 and C.mint or C.red, 0xF7C9C9)
    -- given coins pile
    for i, v in ipairs(ch.given_coins) do
      MOOD.coin_draw(152 + (i - 1) * 30, 104, 13, v, false)
    end
    if #ch.given_coins == 0 then
      text_c(227, 94, "TAP A COIN", C.ink, 2)
    end
    if ch.reject_t and ch.reject_t > 0 then
      rrect(162, 90, 130, 24, 9, C.cream)
      text_c(227, 95, "TOO MUCH!", C.red, 2)
    end
    -- coin tray: density pitch 72, hit cell 56x56, visual d44
    cream_card(112, 112, 204, 124, 0xFFE9A8)
    for i, v in ipairs(COIN_VALS) do
      local cx, cy = MOOD.coin_pos(i)
      local p = G.press
      local pressed = p and MOOD.cell_hit(MOOD.UI.coins[i], p.x, p.y)
      MOOD.coin_draw(cx, cy + (pressed and 3 or 0), pressed and 21 or 22, v, pressed)
    end
    draw_avatar(G.cust.who, 104, 212 - bob, 72, "talk", true, 1)
    -- flying coin to the customer
    if ch.fly then
      local k = clamp(ch.fly.t / 0.55, 0, 1)
      local idx = 1
      for i, v in ipairs(COIN_VALS) do if v == ch.fly.v then idx = i end end
      local x0, y0 = MOOD.coin_pos(idx)
      local x = x0 + (104 - x0) * k
      local y = y0 - 52 * k - math.sin(k * math.pi) * 44
      MOOD.coin_draw(x, y, 16, ch.fly.v, true)
    end
  end
end

-- ---------- cooking: rich scene (cooking_minigame mock) ----------
function MOOD.big_pot(cx, top, lid_dy, steam)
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
local SLOT_X = {76, 116, 156}
local function draw_cook()
  scene_bg()
  local ck = G.cook
  if ck.phase == "pick" then
    text_c(132, 20, "COOK", C.ink, 2)
    -- BACK left of Exit reserve (x>=236, y<48)
    btn(164, 36, 64, 36, C.mintD, "BACK", C.white, 2)  -- cell 64x48
  end
  -- player by the pot
  capsule(6, 140, 48, 8, C.grassD)
  local cook_act, cook_t = "idle", nil
  if ck.phase == "throw" then
    cook_act, cook_t = "throw", math.min(ck.t, 0.8)
  elseif ck.phase == "timing" then cook_act = "stir"
  elseif ck.phase == "result" then cook_act = "cheer" end
  draw_avatar("player", 28, 142, 62, cook_act, false, 1, nil, cook_t)
  if ck.phase == "pick" or ck.phase == "throw" then
    -- ingredient slots over the pot with dotted arcs
    for i = 1, 3 do
      local x = SLOT_X[i]
      host.circle(x, 63, 16, 0xD9C9A8)
      host.circle(x, 60, 16, C.cream)
      host.circle(x - 6, 53, 3, C.white)
      if ck.picked[i] and ck.phase == "pick" then
        item_icon(ck.picked[i], nil, x, 60, 9)
      elseif ck.phase == "pick" then
        text_c(x, 53, "?", 0xB07A2A, 2)
      end
      if i < 3 then text_c(x + 20, 53, "+", C.ink, 2) end
    end
  end
  local shake = ck.phase == "timing" and math.sin(G.t * 30) * 1.5 or 0
  local lid = 0
  if ck.phase == "throw" then lid = -math.abs(math.sin(ck.t * 9)) * 7
  elseif ck.phase == "timing" then lid = -math.abs(math.sin(G.t * 14)) * 5
  elseif ck.phase == "result" then lid = -10 end
  MOOD.big_pot((ck.phase == "pick" and 132 or 160) + shake,
    ck.phase == "pick" and 74 or 88,
    lid, ck.phase ~= "pick")
  if ck.phase == "throw" then
    -- ingredients arc into the pot one by one
    for i, id in ipairs(ck.picked) do
      local k = clamp((ck.t - (i - 1) * 0.35) / 0.55, 0, 1)
      if k < 1 then
        local x = SLOT_X[i] + (160 - SLOT_X[i]) * k
        local y = 60 + (96 - 60) * k - math.sin(k * math.pi) * 34
        host.circle(x, y, 17, C.cream)
        item_icon(id, nil, x, y, 8)
      end
    end
    pill2(104, 196, 112, "COOKING", C.ink)
  elseif ck.phase == "pick" then
    -- v0.19.7: 2 wide ingredient cards/page, names scale 2
    local items = MOOD.cook_items()
    local pages = math.max(1, math.ceil(#items / 2))
    if G.cook_page >= pages then G.cook_page = pages - 1 end
    if #items > 2 then
      btn(28, 36, 72, 36, C.blue, "MORE", C.white, 2)  -- cell 80x48
    end
    for n = 1, 2 do
      local id = items[G.cook_page * 2 + n]
      if id then
        local c = MOOD.UI.cook_chips[n]
        local p = G.press
        local down = p and MOOD.cell_hit(c, p.x, p.y)
        local dy = down and 2 or 0
        cream_card(c.cx - 64, c.cy - 24 + dy, 128, 48, 0xFFF3D8)
        item_icon(id, next_grade(id, false), c.cx - 46, c.cy + dy, 9)
        host.text(c.cx - 28, c.cy - 16 + dy, ITEMS[id].name, C.ink, 2)
        host.text(c.cx - 28, c.cy + 2 + dy,
          "x" .. inv_count(id), C.muted, 2)
      end
    end
    if #ck.picked >= 2 then
      btn(232, 106, 80, 44, C.red, "COOK!", C.white, 2)  -- cell 88x52
    else
      pill2(224, 98, 92, "PICK 2+", C.ink)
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
    local label = (ck.newr and "NEW! " or ck.crit and "CRIT! " or "")
      .. GRADE_CH[ck.grade] .. " " .. ITEMS[ck.out].name
    cream_card(52, 190, 216, 42, 0xFFF3D8)
    text_c(160, 202, label, C.ink, 2)
    G.cook_label = label  -- sim/QA
  end
end

-- ---------- listing / seed panels ----------
function MOOD.cook_items()
  local t = {}
  for _, id in ipairs(ITEM_ORDER) do
    if inv_count(id) > 0 and id ~= "dubious" then t[#t + 1] = id end
  end
  return t
end
function MOOD.list_items()
  local t = {}
  for _, id in ipairs(ITEM_ORDER) do
    if inv_count(id) > 0 then t[#t + 1] = id end
  end
  return t
end
local function draw_list()
  scene_bg(true)
  local list_items0 = MOOD.list_items()
  MOOD.panel(#list_items0 > 2 and "" or player_stall_sign())
  G.perk_shown = perk_label()  -- NEXT PERK off street, in panel
  if G.list_price and G.list_price > 0 then
    -- price preset sheet: CHEAP/NORMAL/PREMIUM (no steppers)
    local sl = G.stall[G.list_price]
    text_c(160, 78, "PRICE " .. (sl.id and ITEMS[sl.id].name or ""),
      C.ink, 2)
    if sl.id then
      item_icon(sl.id, sl.grade, 160, 110, 12, sl.sp)
      text_c(160, 132, tostring(sl.price) .. "  "
        .. string.format("%.1fX", sl.mul or 1), C.ink, 2)
    end
    local tiers = {{"CHEAP", 0.85, C.blue},
                   {"NORMAL", 1.0, C.mintD},
                   {"PREMIUM", 1.3, C.orange}}
    for i, t in ipairs(tiers) do
      local c = MOOD.UI.price_tiers[i]
      local sel = sl.id and math.abs((sl.mul or 1) - t[2]) < 0.01
      btn(c.cx - 44, c.cy - 24, 88, 48, sel and C.red or t[3],
        sel and "REMOVE" or t[1], C.white, 2, not sl.id)
    end
    text_c(160, 210, "RED = BACK TO BAG", C.red, 2)
    return
  end
  local items = MOOD.list_items()
  local pages = math.max(1, math.ceil(#items / 2))
  if G.list_page >= pages then G.list_page = pages - 1 end
  if pages > 1 then
    btn(52, 36, 72, 36, C.blue, "MORE", C.white, 2)  -- cell 80x48
  end
  for i = 1, 2 do
    local c = MOOD.UI.list_slots[i]
    local x, sl = c.cx, G.stall[i]
    MOOD.paper(x - 52, 88, 104, 56, true)
    if sl.id then
      text_c(x, 92, ITEMS[sl.id].name, 0x4A3220, 2)
      host.circle(x - 30, 124, 16, 0xFFF3D8)
      item_icon(sl.id, sl.grade, x - 30, 124, 9, sl.sp)
      host.text(x - 6, 110, tostring(sl.price), 0x4A3220, 2)
      host.text(x - 6, 126, string.format("%.1fX", sl.mul or 1),
        C.muted, 2)
    else
      text_c(x, 98, "+", 0xB07A2A, 3)
      text_c(x, 124, "EMPTY", C.ink, 2)
    end
  end
  -- perk + instruction scale 2, shortened (v0.19.6)
  local nxt, pname = MOOD.perk_next()
  text_c(160, 146, G.rating >= 4.5 and "PERK MAX"
    or string.format("PERK %.1f %s", nxt, pname), 0x4A3220, 2)
  text_c(160, 160, "TAP ITEM - SLOT=PRICE", 0x4A3220, 2)
  -- 2 wide item cards/page so names fit scale 2 (v0.19.6)
  for j = 1, 2 do
    local id = items[G.list_page * 2 + j]
    if id then
      local c = MOOD.UI.list_chips[j]
      MOOD.paper(c.cx - 64, c.cy - 24, 128, 48, true)
      item_icon(id, next_grade(id, true), c.cx - 40, c.cy, 9)
      host.text(c.cx - 18, c.cy - 14, ITEMS[id].name, C.ink, 2)
      host.text(c.cx - 18, c.cy + 4, "x" .. inv_count(id), C.muted, 2)
    end
  end
end
local function draw_seeds()
  scene_bg(2)
  MOOD.panel("")  -- qty selector is the header
  -- qty selector: one cell cycles x1/x4/x12 (density)
  btn(36, 36, 104, 36, C.blue, "BUY X" .. (G.seed_qty or 1),
    C.white, 2)  -- cell 112x48
  for i, id in ipairs(CROPS) do
    local c = MOOD.UI.seed_cards[i]
    local price = CROP_INFO[id].seed * (G.seed_qty or 1)
    cream_card(c.cx - 62, c.cy - 32, 124, 64, 0xD8F0C8)
    if id == "banana" then item_icon("banana", nil, c.cx - 42, c.cy - 6, 8)
    else spr(CROP_SPR[id], c.cx - 60, c.cy - 25, 3) end
    host.text(c.cx - 20, c.cy - 28, ITEMS[id].name, C.ink, 2)
    host.text(c.cx - 20, c.cy - 12, "x" .. (G.seeds[id] or 0)
      .. " " .. math.floor(CROP_INFO[id].stage_s * 2 / 60 + 0.5)
      .. "MIN", C.mintD, 2)
    btn(c.cx - 20, c.cy + 4, 80, 24, C.mintD, "BUY " .. price,
      C.white, 2, G.coins < price)
  end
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
  MOOD.panel("TOOL SHOP")
  text_c(100, 62, "AUTO-EQUIP", C.ink, 2)
  -- watering can card
  cream_card(28, 76, 128, 116, 0xBCE8F7)
  draw_tool_icon("can", G.can_tier, 92, 104)
  text_c(92, 126, CAN[G.can_tier].name, C.ink, 2)
  text_c(92, 142, "HOLDS " .. can_cap(), C.mintD, 2)
  if CAN_PRICE[G.can_tier] then
    btn(48, 158, 88, 30, C.mintD, "BUY " .. CAN_PRICE[G.can_tier],
        C.white, 2, G.coins < CAN_PRICE[G.can_tier])  -- cell 92x48
  else
    pill2(50, 158, 84, "MAXED!", C.mintD)
  end
  -- fishing rod card
  cream_card(164, 76, 128, 116, 0xF7C9C9)
  draw_tool_icon("rod", G.rod_tier, 228, 104)
  text_c(228, 126, ROD[G.rod_tier].name, C.ink, 2)
  text_c(228, 142, "RARE+" .. G.rod_tier
    .. " FAST", C.mintD, 2)
  if ROD_PRICE[G.rod_tier] then
    btn(184, 158, 88, 30, C.mintD, "BUY " .. ROD_PRICE[G.rod_tier],
        C.white, 2, G.coins < ROD_PRICE[G.rod_tier])  -- cell 92x48
  else
    pill2(186, 158, 84, "MAXED!", C.mintD)
  end
  pill2(52, 198, 216, "SPRAY WATERS ALL", C.ink)
end
local function draw_plant()
  scene_bg(2)
  MOOD.panel("PLANT")
  text_c(98, 62, "SELLS FOR", C.ink, 2)
  -- 2x2 wide cards so name/SEEDS/SELLS fit scale 2 (v0.19.6)
  for i, id in ipairs(CROPS) do
    local c = MOOD.UI.plant_cards[i]
    cream_card(c.cx - 64, c.cy - 36, 128, 72, 0xD8F0C8)
    if id == "banana" then item_icon("banana", nil, c.cx - 42, c.cy - 8, 8)
    else spr(CROP_SPR[id], c.cx - 60, c.cy - 27, 3) end
    host.text(c.cx - 20, c.cy - 30, ITEMS[id].name, C.ink, 2)
    host.text(c.cx - 20, c.cy - 14, "x" .. G.seeds[id] .. " "
      .. math.floor(CROP_INFO[id].stage_s * 2 / 60 + 0.5) .. "MIN",
      C.mintD, 2)
    spr("coin", c.cx - 20, c.cy + 2, 1)
    host.text(c.cx + 6, c.cy + 6, tostring(ITEMS[id].price), C.ink, 2)
  end
end
function MOOD.order_source(id)
  if id == "fish" then return "LAKE" end
  if id == "peach" then return "TREE" end
  if id == "banana" then return "TREE/CART" end
  for _, c in ipairs(CROPS) do if c == id then return "FARM" end end
  for _, r in ipairs(RECIPES) do if r.out == id then return "POT" end end
  return "CART"
end
function MOOD.order_have(o)
  local n = 0
  for g = o.grade, 3 do n = n + G.inv[o.id][g] end
  return n
end
local function draw_orders()
  scene_bg(2)
  MOOD.panel("")
  ensure_orders()
  if #G.orders > 2 then
    btn(48, 36, 80, 36, C.blue, "MORE", C.white, 2)  -- cell 96x48
  end
  -- header below MORE/DONE row (Exit reserve): request/ORDERS
  local req = G.request and (ITEMS[G.request.item].name
    .. " " .. G.request.price) or "ORDERS"
  text_c(140, 76, req, C.ink, 2)
  G.orders_request_y = 76
  local pages = math.max(1, math.ceil(#G.orders / 2))
  if G.orders_page >= pages then G.orders_page = pages - 1 end
  for j = 1, 2 do
    local i = G.orders_page * 2 + j
    local o = G.orders[i]
    if o then
      local c = MOOD.UI.order_fills[j]
      local y = c.cy - 32
      cream_card(28, y, 264, 64, o.done and 0xD8F0C8 or 0xFFF3D8)
      item_icon(o.id, o.grade, 54, c.cy, 10)
      G.order_text_scale = 2
      host.text(76, y + 4, MOOD.npc_name(o.who) .. " x" .. o.qty,
        C.ink, 2)
      host.text(76, y + 22, GRADE_CH[o.grade] .. " "
        .. ITEMS[o.id].name, C.ink2, 2)
      host.text(76, y + 40, "+" .. o.reward
        .. " HAVE " .. MOOD.order_have(o), C.ink2, 2)
      if o.done then
        pill2(c.cx - 36, c.cy - 13, 72, "DONE!", C.mintD)
      else
        local can_fill = MOOD.order_have(o) >= o.qty
        G.ui_disabled = G.ui_disabled or {}
        G.ui_disabled.fill = not can_fill
        G.ui_disabled["fill" .. i] = not can_fill
        btn(c.cx - 36, c.cy - 20, 72, 40, C.orange,
            can_fill and "FILL" or "NEED", C.white, 2,
            not can_fill)  -- label+grey tell truth, cell 76x48
      end
    end
  end
  text_c(268, 78, (G.orders_page + 1) .. "/" .. pages, C.muted, 2)
end
local function draw_decor()
  scene_bg(true)
  MOOD.panel("DECOR")
  local rot = decor_rotation()
  host.text(44, 62, "NEW TODAY", C.ink, 2)
  for i, f in ipairs(rot) do
    local x = 92 + (i - 1) * 136
    cream_card(x - 66, 80, 132, 118, i == 1 and 0xBCE8F7 or 0xF7C9C9)
    spr("decor", x - 32, 84, f.frame)
    text_c(x, 132, f.name, C.ink, 2)
    local theme = f.theme == "seaside" and "SEA"
      or f.theme == "nature" and "LEAF" or f.theme:upper()
    text_c(x, 146, f.kind:upper() .. " " .. theme, C.muted, 2)
    if G.owned[f.id] then
      pill2(x - 36, 164, 72, "OWNED", C.mintD)
    else
      btn(x - 42, 162, 84, 34, C.mintD,
          "BUY " .. furn_price(f), C.white, 2,
          G.coins < furn_price(f))  -- cell 76x48
    end
  end
  pill2(52, 202, 216, "DECORATE AT HOME!", C.ink)
end
local WALL_COLS = {0xF7E8C8, 0xD8EEF8, 0xE8F0D8}
local FLOOR_COLS = {0xC89868, 0xA8764A, 0xE0C8A0}
local ACCENT = {0xF7A8B8, 0x8ED8F2, 0xFFD93A}
local function draw_interior()
  -- AC-inspired side-view room. Density: wall/floor EDIT MODES,
  -- only the active row's slots are clickable (floor 7 cells,
  -- wall 6); the other row renders display-only, dimmed.
  local mode = G.room_mode or "floor"
  local wall = WALL_COLS[G.room.wallpaper]
  local floor = FLOOR_COLS[G.room.floor]
  host.rect(0, 0, W, 148, wall)
  for y = 8, 140, 16 do for x = (y % 32 == 8) and 8 or 16, 312, 16 do
    host.rect(x, y, 4, 4, ACCENT[G.room.wallpaper]) end end
  host.rect(0, 148, W, 92, floor)
  for y = 164, 232, 16 do host.rect(0, y, W, 3, 0xA8764A) end
  for x = 0, 320, 40 do host.line(x, 148, x - 18, 240, 0xB88858) end
  host.rect(0, 144, W, 6, 0xA8764A)
  -- window with cumulus
  host.rect(128, 14, 64, 62, 0x7AC4EE)
  for x = 128, 184, 8 do host.rect(x, 44 + ((x / 8) % 2) * 4, 4, 4, 0xAEE0F8) end
  host.rect(136, 34, 34, 10, C.white); host.rect(142, 27, 22, 8, C.white)
  host.rect(138, 42, 30, 4, 0xC8E2F2); host.rect(172, 18, 12, 12, 0xFFE9A8)
  host.rect(174, 16, 8, 16, 0xFFE9A8)
  host.rect(157, 14, 5, 62, C.cream); host.rect(128, 42, 64, 5, C.cream)
  capsule(122, 8, 76, 10, 0xE88A7A)
  for i = 0, 10 do
    local lx = 18 + i * 29
    local ly = 86 + math.floor(math.sin(i * 1.1) * 4)
    host.line(lx, ly - 6, lx + 29, 86 + math.floor(math.sin((i + 1) * 1.1) * 4) - 6, 0x8A6A45)
    host.circle(lx + 14, ly + 2, 4, i % 2 == 0 and 0xFFD93A or 0xF7A8B8)
  end
  capsule(96, 204, 128, 16, 0xE88A7A); capsule(112, 208, 96, 9, 0xF7C9C9)
  local stars, placed = room_rating()
  pill2(6, 6, 140, "MY ROOM " .. stars .. "/5", C.ink)
  -- PIECES below the core Exit reserve (x>=236, y<48)
  pill2(196, 52, 118, placed .. " PIECES", C.ink)
  -- wall slots (clickable only in wall mode)
  for i = 1, 3 do
    local cx = MOOD.UI.room_wall[i].cx
    local id = G.room.wall[i]
    local sel = mode == "wall" and G.room.sel == "wall"
      and G.room.sel_i == i
    if sel then rrect(cx - 38, 82, 76, 56, 10, 0xFFE9A8) end
    if id ~= "" and FURN_BY_ID[id] then
      capsule(cx - 34, 128, 68, 7, ACCENT[G.room.wall_col[i] + 1])
      spr("decor", cx - 32, 86, FURN_BY_ID[id].frame)
    elseif mode == "wall" then
      rrect(cx - 34, 86, 68, 48, 10, 0xFFF3D8)
      text_c(cx, 100, "+", 0xB07A2A, 2)
    end
  end
  -- floor slots (clickable only in floor mode)
  for i = 1, 4 do
    local cx = MOOD.UI.room_floor[i].cx
    local id = G.room.floor_slots[i]
    local sel = mode == "floor" and G.room.sel == "floor"
      and G.room.sel_i == i
    if sel then capsule(cx - 34, 184, 68, 12, 0xFFE9A8) end
    if id ~= "" and FURN_BY_ID[id] then
      capsule(cx - 34, 186, 68, 9, ACCENT[G.room.floor_col[i] + 1])
      spr("decor", cx - 32, 124, FURN_BY_ID[id].frame)
    elseif mode == "floor" then
      capsule(cx - 30, 186, 60, 10, 0xFFF3D8)
      host.circle(cx, 164, 13, 0xFFF3D8)
      text_c(cx, 157, "+", 0x8A5A2A, 2)
    end
  end
  if G.room.visit_msg ~= "" then
    local vw = #G.room.visit_msg * 12 + 16
    pill2(160 - vw / 2, 130, vw, G.room.visit_msg, C.ink)
  end
  local sel_id = G.room.sel == "wall"
    and G.room.wall[G.room.sel_i]
    or G.room.floor_slots[G.room.sel_i]
  G.ui_disabled = G.ui_disabled or {}
  G.ui_disabled.color = sel_id == ""
  G.ui_disabled.change = false  -- tap slot cycles piece (no CHANGE btn)
  -- bottom row: EXIT / mode toggle / COLOR-or-STYLE (density)
  btn(32, 196, 64, 40, C.blue, "EXIT", C.white, 2)
  btn(112, 196, 96, 40, C.purple,
    mode == "floor" and "WALL >" or "FLOOR >", C.white, 2)
  btn(208, 196, 96, 40, C.orange,
    sel_id ~= "" and "COLOR" or "STYLE", C.white, 2)
end
function MOOD.enter_interior()
  G.screen = "interior"
  G.room_mode = G.room.sel or "floor"
  -- villager visit once a day: compliment + occasional gift
  local day = day_number()
  if G.room.visit_day ~= day then
    G.room.visit_day = day
    local stars = room_rating()
    MOOD.record_room("ana", stars)
    G.snapshot_dirty = true
    if stars >= 3 then
      G.room.visit_msg = "ANA: SO COZY! +PEACH"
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
function MOOD.in_rect(x, y, rx, ry, w, h)
  return x >= rx and x < rx + w and y >= ry and y < ry + h
end
local function handle_tap(x, y)
  G.press = {x=x, y=y, t=0.14}
  if G.screen == "world" then
    spawn_fx("ripple", x, y)
    G.tap_ripple_n = (G.tap_ripple_n or 0) + 1
    G.tap_ripple_xy = x .. "," .. y
  end
  if G.screen == "plan" then
    local bp = G.plan and G.plan.build_proposal
    if bp then  -- APPROVE / NOT TODAY / SAVE INSTEAD
      local choice = nil
      if MOOD.cell_hit(MOOD.UI.bp1, x, y) then choice = "approve"
      elseif MOOD.cell_hit(MOOD.UI.bp2, x, y) then choice = "not_today"
      elseif MOOD.cell_hit(MOOD.UI.bp3, x, y) then choice = "save" end
      if not choice then return end
      G.build_choice = choice
      G.lot.proposal_day = day_number()  -- no nagging today
      G.plan_decided, G.plan_active, G.plan_pending = true, true, false
      if choice == "approve" then
        MOOD.execute_build(bp.house, bp.resident)
      elseif choice == "save" then
        G.lot.save_goal = bp.cost
        toast("SAVING " .. bp.cost .. " FOR THE HOUSE")
        MOOD.save_lot()
      else
        toast("NOT TODAY - NO BUILD")
        MOOD.save_lot()
      end
      muse_say(G.plan.say)
      start_auto_session(); return
    end
    if MOOD.cell_hit(MOOD.UI.approve, x, y) then  -- APPROVE primary
      G.plan_decided, G.plan_active, G.plan_pending = true, true, false
      muse_say(G.plan.say)
      start_auto_session(); return
    elseif MOOD.cell_hit(MOOD.UI.skip, x, y) then  -- SKIP
      G.plan_decided, G.plan_active, G.plan_pending = true, false, false
      toast("NO PLAN - FREE AUTO")
      start_auto_session(); return
    end
    return
  end
  if G.screen == "report" then  -- summary only, no choices
    if MOOD.cell_hit(MOOD.UI.report_close, x, y) then  -- CLOSE
      G.screen, G.auto = "world", false
      G.board_new = false; save_report(); return
    end
    return
  end
  if G.screen == "planview" then
    if MOOD.cell_hit(MOOD.UI.close, x, y) then
      G.screen = "world"  -- AUTO never stopped
    end
    return
  end
  if G.screen == "cart" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; return end
    for i, d in ipairs(MOOD.CART_DRINKS) do
      if MOOD.cell_hit(MOOD.UI.cart_drinks[i], x, y) then
        MOOD.buy_cart(d.id, d.price); return
      end
    end
    for i, g in ipairs(MOOD.cart_goods()) do
      if MOOD.cell_hit(MOOD.UI.cart_goods[i], x, y) then
        MOOD.buy_cart(g.id, g.price); return
      end
    end
    return
  end
  if G.screen == "build" then
    local b = G.build or {step="house", house="round", resident="ana"}
    G.build = b
    if MOOD.cell_hit(MOOD.UI.done, x, y) then
      G.screen = "world"; G.build = nil; return
    end
    if b.step == "house" then
      for i, hh in ipairs(MOOD.LOT_HOUSES) do
        if MOOD.cell_hit(MOOD.UI.build_houses[i], x, y) then
          b.house, b.step = hh.id, "resident"
          host.tone(760, 70); return
        end
      end
    elseif b.step == "resident" then
      -- merged confirm: pick resident card, BUILD on same screen
      for i, r in ipairs(MOOD.LOT_RESIDENTS) do
        if MOOD.cell_hit(MOOD.UI.build_residents[i], x, y) then
          b.resident = r; host.tone(760, 70); return
        end
      end
      if MOOD.cell_hit(MOOD.UI.build_resident_go, x, y) then
        if G.coins < MOOD.BUILD_COST then
          toast("NEED 800 TO BUILD"); host.tone(300, 90); return
        end
        if MOOD.execute_build(b.house, b.resident) then
          G.screen = "world"; G.build = nil
        end
        return
      end
    else
      if MOOD.cell_hit(MOOD.UI.build_go, x, y) then
        if G.coins < MOOD.BUILD_COST then
          toast("NEED 800 TO BUILD"); host.tone(300, 90); return
        end
        if MOOD.execute_build(b.house, b.resident) then
          G.screen = "world"; G.build = nil
        end
        return
      elseif MOOD.cell_hit(MOOD.UI.build_change, x, y) then
        b.step = "house"; return
      end
    end
    return
  end
  if G.screen == "gift" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; return end
    for i, g in ipairs(MOOD.gifts) do
      if MOOD.cell_hit(MOOD.UI.gift_buys[i], x, y) then
        if MOOD.buy_gift(g, "ANA", false) then G.screen = "world" end
        return
      end
    end
    return
  end
  if G.auto and G.gift_pending and G.screen == "world"
      and MOOD.cell_hit(MOOD.UI.giftq, x, y) then
    local gp = G.gift_pending
    MOOD.buy_gift({frame=gp.frame, price=gp.price, name=gp.name},
      gp.who, true, true)
    return  -- approved, AUTO keeps running
  end
  if G.auto and G.screen == "world"
      and MOOD.cell_hit(MOOD.UI.plan_btn, x, y) then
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
    if MOOD.cell_hit(MOOD.UI.start, x, y) then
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
    if MOOD.cell_hit(MOOD.UI.help, x, y) then
      G.howto_enter = false; G.screen = "howto"; return
    elseif MOOD.cell_hit(MOOD.UI.play, x, y) and not G.howto_seen then
      G.howto_enter = true; G.screen = "howto"; return
    elseif MOOD.cell_hit(MOOD.UI.play, x, y) then G.screen = "world"; G.auto = false
      if G.first_coin then toast("ANA WANTS YOUR BANANA!")
      elseif muse_on() then muse_say(MUSE_CONFIG.dialogue.greeting) end
    elseif MOOD.cell_hit(MOOD.UI.auto, x, y) then
      enter_auto("auto")  -- daily plan card on first AUTO entry
    end
    if G.screen == "world" and G.grade_toast_pending then
      G.grade_toast_pending = false; G.grade_fx_t = 2.6
      toast("SOME FRUIT DROPPED A GRADE")
    end
    return
  end
  if G.screen == "haggle" then
    for i = 1, 4 do  -- density pitch 64, cell 56x80
      if MOOD.cell_hit(MOOD.UI.haggle[i], x, y) then haggle_move(i); return end
    end
    if MOOD.cell_hit(MOOD.UI.settle, x, y) then settle() end
    return
  end
  if G.screen == "change" then
    if G.chg.phase == "done" then finish_sale(G.chg.stars); return end
    for i, v in ipairs(COIN_VALS) do  -- density cell 56x56 pitch 72
      if MOOD.cell_hit(MOOD.UI.coins[i], x, y) then change_coin(v); return end
    end
    return
  end
  if G.screen == "cook" then
    if G.cook.phase == "result" then finish_cook(); return end
    if G.cook.phase == "throw" then return end
    if G.cook.phase == "timing" then cook_result(); return end  -- tap anywhere
    if MOOD.cell_hit(MOOD.UI.cook_back, x, y) then G.cook = nil; G.screen = "world"; return end
    if #G.cook.picked >= 2 and MOOD.cell_hit(MOOD.UI.cook_go, x, y) then
      G.cook.phase = "throw"; G.cook.t = 0; set_anim("throw", 0.8)
      host.tone(520, 90); return
    end
    if MOOD.cell_hit(MOOD.UI.cook_more, x, y)
        and #MOOD.cook_items() > 2 then
      G.cook_page = (G.cook_page + 1)
        % math.ceil(#MOOD.cook_items() / 2)
      host.tone(700, 50); return
    end
    if #G.cook.picked < 3 then
      local items = MOOD.cook_items()
      for n = 1, 2 do
        local id = items[G.cook_page * 2 + n]
        if id then
          local used = 0
          for _, p in ipairs(G.cook.picked) do if p == id then used = used + 1 end end
          if MOOD.cell_hit(MOOD.UI.cook_chips[n], x, y)
              and inv_count(id) > used then
            G.cook.picked[#G.cook.picked + 1] = id; host.tone(700, 60); return
          end
        end
      end
    end
    return
  end
  if G.screen == "list" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then
      G.list_price = 0; G.screen = "world"; save(); return
    end
    if G.list_price and G.list_price > 0 then
      -- price preset sheet; tap selected tier again removes item
      local sl = G.stall[G.list_price]
      local tiers = {0.85, 1.0, 1.3}
      for i, mul in ipairs(tiers) do
        if MOOD.cell_hit(MOOD.UI.price_tiers[i], x, y) and sl.id then
          if math.abs((sl.mul or 1) - mul) < 0.01 then
            add_inv(sl.id, sl.grade, 1, sl.due, sl.val, sl.sp)
            G.stall[G.list_price] = {}
            toast("REMOVED - BACK IN BAG")
            host.tone(420, 90)
          else
            sl.mul = mul
            sl.price = math.floor(
              price_of(sl.id, sl.grade, sl.val) * mul + 0.5)
            toast("PRICE " .. sl.price)
          end
          G.list_price = 0; host.tone(760, 70); save(); return
        end
      end
      return
    end
    local items0 = MOOD.list_items()
    if #items0 > 2 and MOOD.cell_hit(MOOD.UI.list_more, x, y) then
      G.list_page = (G.list_page + 1) % math.ceil(#items0 / 2)
      host.tone(700, 50); return
    end
    for i = 1, 2 do  -- tap slot = price preset sheet
      if MOOD.cell_hit(MOOD.UI.list_slots[i], x, y)
          and G.stall[i].id then
        G.list_price = i; host.tone(700, 50); return
      end
    end
    local items = MOOD.list_items()
    for j = 1, 2 do  -- wide item cards, cell 144x56 (v0.19.6)
      local id = items[G.list_page * 2 + j]
      if id and MOOD.cell_hit(MOOD.UI.list_chips[j], x, y) then
        for i = 1, 2 do
          if not G.stall[i].id then
            local g, due, val, sp = take_sell_inv(id)
            G.stall[i] = {id=id, grade=g, due=due, mul=1,
                          val=val, sp=sp, price=price_of(id, g, val)}
            G.cust_t = math.min(G.cust_t,
              first_stall_sale() and 6 or 8)
            toast("CUSTOMER COMING!")
            host.tone(760, 70); save(); return
          end
        end
        toast("STALL FULL (MAX 2)")
      end
    end
    return
  end
  if G.screen == "seeds" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; save(); return end
    if MOOD.cell_hit(MOOD.UI.seed_qty, x, y) then
      G.seed_qty = G.seed_qty == 1 and 4
        or G.seed_qty == 4 and 12 or 1
      host.tone(700, 50); return
    end
    for i, id in ipairs(CROPS) do
      if MOOD.cell_hit(MOOD.UI.seed_cards[i], x, y) then
        local qty = G.seed_qty or 1
        local price = CROP_INFO[id].seed * qty
        if G.coins >= price then
          G.coins = G.coins - price
          G.seeds[id] = G.seeds[id] + qty
          toast(ITEMS[id].name .. " SEED X" .. qty)
          host.tone(880, 70); save()
        else toast("NOT ENOUGH COINS") end
        return
      end
    end
    return
  end
  if G.screen == "tools" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; save(); return end
    if CAN_PRICE[G.can_tier] and MOOD.cell_hit(MOOD.UI.tool_can, x, y) then
      local price = CAN_PRICE[G.can_tier]
      if G.coins >= price then
        G.coins = G.coins - price; G.can_tier = G.can_tier + 1
        G.bucket = can_cap()
        toast(CAN[G.can_tier].name .. " GET!"); host.tone(980, 110); save()
      else toast("NOT ENOUGH COINS") end
      return
    end
    if ROD_PRICE[G.rod_tier] and MOOD.cell_hit(MOOD.UI.tool_rod, x, y) then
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
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; return end
    for i, id in ipairs(CROPS) do
      if MOOD.cell_hit(MOOD.UI.plant_cards[i], x, y) then
        if G.seeds[id] > 0 then
          do_plant(G.plant_plot or 1, id); G.screen = "world"
        else toast("NO " .. ITEMS[id].name .. " SEEDS") end
        return
      end
    end
    return
  end
  if G.screen == "orders" then
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; save(); return end
    ensure_orders()
    if #G.orders > 2 and MOOD.cell_hit(MOOD.UI.orders_more, x, y) then
      G.orders_page = (G.orders_page + 1)
        % math.ceil(#G.orders / 2)
      host.tone(700, 50); return
    end
    for j = 1, 2 do
      local o = G.orders[G.orders_page * 2 + j]
      if o and not o.done
          and MOOD.cell_hit(MOOD.UI.order_fills[j], x, y) then
        if MOOD.order_have(o) >= o.qty then
          for _ = 1, o.qty do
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
    if MOOD.cell_hit(MOOD.UI.done, x, y) then G.screen = "world"; save(); return end
    local rot = decor_rotation()
    for i, f in ipairs(rot) do
      if not G.owned[f.id]
          and MOOD.cell_hit(MOOD.UI.decor_buys[i], x, y) then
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
    local function cycle_slot(kind, idx)
      G.room.sel, G.room.sel_i = kind, idx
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
    if MOOD.cell_hit(MOOD.UI.room_exit, x, y) then
      G.screen = "world"; G.room.visit_msg = ""; save(); return
    elseif MOOD.cell_hit(MOOD.UI.room_mode, x, y) then
      G.room_mode = G.room_mode == "floor" and "wall" or "floor"
      G.room.sel = G.room_mode
      G.room.sel_i = math.min(G.room.sel_i,
        G.room_mode == "wall" and 3 or 4)
      toast(G.room_mode == "wall" and "EDIT WALL" or "EDIT FLOOR")
      host.tone(700, 60); return
    elseif MOOD.cell_hit(MOOD.UI.room_look, x, y) then
      -- COLOR when selected slot occupied, STYLE when empty
      local sel_id = G.room.sel == "wall"
        and G.room.wall[G.room.sel_i]
        or G.room.floor_slots[G.room.sel_i]
      if sel_id ~= "" then
        if G.room.sel == "wall" then
          local i = G.room.sel_i
          G.room.wall_col[i] = (G.room.wall_col[i] + 1) % 3
        else
          local i = G.room.sel_i
          G.room.floor_col[i] = (G.room.floor_col[i] + 1) % 3
        end
        toast("COLOR " .. ((G.room.sel == "wall"
          and G.room.wall_col[G.room.sel_i]
          or G.room.floor_col[G.room.sel_i]) + 1))
      elseif G.room.sel == "wall" then
        G.room.wallpaper = G.room.wallpaper % 3 + 1
        toast("WALLPAPER " .. G.room.wallpaper)
      else
        G.room.floor = G.room.floor % 3 + 1
        toast("FLOOR " .. G.room.floor)
      end
      host.tone(700, 60); save(); return
    end
    if G.room_mode == "wall" then
      for i = 1, 3 do
        if MOOD.cell_hit(MOOD.UI.room_wall[i], x, y) then
          cycle_slot("wall", i); return
        end
      end
    else
      for i = 1, 4 do
        if MOOD.cell_hit(MOOD.UI.room_floor[i], x, y) then
          cycle_slot("floor", i); return
        end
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
      if MOOD.in_rect(x, y, b.x - b.w / 2, b.y - b.h / 2, b.w, b.h) then act = b.act end
    elseif (x - b.x)^2 + (y - b.y)^2 < b.r^2 then act = b.act
    elseif b.x2 and (x - b.x2)^2 + (y - b.y2)^2 < b.r^2 then act = b.act2 end
    if act == "plant" then G.plant_plot = b.plot; G.screen = "plant"
    elseif act == "water" then do_water(b.plot)
    elseif act == "pick" then do_pick(b.plot)
    elseif act == "bonk" then do_bonk()
    elseif act == "shake" then do_shake()
    elseif act == "planttree" then MOOD.do_plant_btree()
    elseif act == "shakebanana" then MOOD.do_shake_banana()
    elseif act == "btreewait" then toast("BANANAS GROWING...")
    elseif act == "cook" then start_cook()
    elseif act == "board" then G.screen = "report"
    elseif act == "home" then MOOD.enter_interior()
    elseif act == "orders" then ensure_orders(); G.screen = "orders"
    elseif act == "decor" then G.screen = "decor"
    elseif act == "request" then MOOD.tap_request()
    elseif act == "buybanana" then
      if G.coins >= 40 then
        G.coins = G.coins - 40; add_inv("banana", 2, 1)
        toast("BOUGHT BANANA -40"); host.tone(880, 80); save()
      else toast("NOT ENOUGH COINS") end
    elseif act == "reclaim" then MOOD.reclaim_lot()
    elseif act == "build" then
      G.build = {step="house", house="round", resident="ana"}
      G.screen = "build"
    elseif act == "building" then
      toast("DONE TOMORROW - " .. MOOD.npc_name(G.lot.resident))
    elseif act == "cart" then G.screen = "cart"
    elseif act == "drink" then MOOD.buy_treat("drink", false)
    elseif act == "snack" then MOOD.buy_treat("snack", false)
    elseif act == "gift" then G.screen = "gift"
    elseif act == "list" then G.screen = "list"
    elseif act == "seeds" then G.screen = "seeds"
    elseif act == "haggle" then start_haggle()
    elseif act == "chat" then
      set_anim("talk", 2.2)
      local who = b.who or "ana"
      local line = MOOD.villager_line(who)
      local gift = MOOD.maybe_friend_gift(who)
      if gift then
        muse_say("FOR YOU: " .. ITEMS[gift].name .. "!")
        burst(160, 120, 3, 6)
      end
      toast(line); host.tone(700, 80)
      G.snapshot_dirty = true  -- villager memory codes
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
  MOOD.refresh_day()
  if G.day_seen ~= day_number() then
    G.day_seen = day_number()
    G.morning_toast = true
    MOOD.lot_on_open()  -- next-day finish / self-decor while on
  end
  if G.weather_name == "rain" then
    for i = 1, 12 do  -- rain auto-waters planted plots
      if G.plots[i].crop then G.plots[i].watered = true end
    end
  end
  G.market_open = G.hour >= 8 and G.hour < 20
end
local function update(dt)
  G.t = G.t + dt; G.act_t = G.act_t + dt; update_fx(dt)
  if G.toast_t > 0 then G.toast_t = G.toast_t - dt end
  if G.screen == "world" and G.toast_t <= 0 then
    if G.lot_toast ~= "" then
      toast(G.lot_toast); G.lot_toast = ""
    elseif G.morning_toast then
      G.morning_toast = false; toast(MOOD.morning_line())
    end
  end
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
      if G.plan and G.plan.build_proposal then
        G.lot.proposal_day = day_number(); MOOD.save_lot()
      end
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
  if G.btree_t > 0 then G.btree_t = G.btree_t - dt end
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
      if stall_has_items() and (G.market_open or G.first_coin) then
        G.cust_t = G.cust_t - dt
        if G.cust_t <= 0 then
          spawn_customer(); G.cust_t = cust_interval()
        end
      else
        -- empty stall: timer held, never reset at demand-floor
        -- penalty (52s first-sale wait, player eval 0.19)
        G.cust_t = math.min(G.cust_t, 8)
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
    if G.chg.reject_t and G.chg.reject_t > 0 then
      G.chg.reject_t = G.chg.reject_t - dt end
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
  G.qa_bubbles = {}; G.bubble_tail = false
  G.bubble_owner_ring = false; G.bubble_anchor_dx = nil
  local dt = math.min(dt_ms, 100) / 1000
  local tx, ty = host.tap()
  if tx then handle_tap(tx, ty) end
  update(dt)
  if G.screen == "title" then draw_title()
  elseif G.screen == "howto" then MOOD.draw_howto()
  elseif G.screen == "plan" then MOOD.draw_plan()
  elseif G.screen == "planview" then MOOD.draw_planview()
  elseif G.screen == "report" then MOOD.draw_report()
  elseif G.screen == "haggle" then draw_haggle()
  elseif G.screen == "change" then draw_change()
  elseif G.screen == "cook" then draw_cook()
  elseif G.screen == "list" then draw_list()
  elseif G.screen == "seeds" then draw_seeds()
  elseif G.screen == "tools" then draw_tools()
  elseif G.screen == "plant" then draw_plant()
  elseif G.screen == "orders" then draw_orders()
  elseif G.screen == "decor" then draw_decor()
  elseif G.screen == "gift" then MOOD.draw_gift()
  elseif G.screen == "cart" then MOOD.draw_cart()
  elseif G.screen == "build" then MOOD.draw_build()
  elseif G.screen == "interior" then draw_interior()
  else draw_world() end
  if G.screen ~= "world" then draw_fx() end
end
