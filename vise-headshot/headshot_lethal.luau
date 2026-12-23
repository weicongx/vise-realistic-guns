-- Headshot Lethal 0.4.4: your gunshots to the head always kill, and so does one chest hit from a
-- full-power rifle (.308 and up). Other chest hits can be fatal too, by caliber. A VISE Luau script for GTA VI 1.0.2.1.
--
-- Other mods can give people hidden health, enough to survive the game's own headshot damage. This
-- script watches the people you aim at and finishes anyone you hit in the head who is still alive.
-- A chest hit from a .308, 6.5 Creedmoor, .338 or .50 BMG kills with or without a soft vest: about
-- half die within seconds, the rest go down and bleed out. The game does not tell heart from lung,
-- so that is a roll. The times are gameplay choices.
-- A belly hit has half the chest chance (.308 and up: 50%) and kills slower.
-- Any other chest hit has a chance to bleed them out: they fight on, collapse, then die. The handgun
-- chances follow the odds of death in Braga & Cook 2018 (small : medium : large caliber = 1 : 2.25 :
-- 4.54) from 10% for a .22; .44, .50 AE and the rifles are estimates. Handgun bullets and pellets
-- that a vest stops do not count. Story people are left out of the chest rule.
-- Only your own guns count. vise.log lines start with "headshot: ".

local SETTINGS = {
	enabled = true,
	chest = true, -- one chest hit from a full-power rifle is fatal
	quick_chance = 0.5, -- chest hit: chance that they die within quick_s, otherwise within bleed_s
	quick_s = { 0, 4 },
	bleed_s = { 10, 30 },
	chest_min = 20, -- a chest hit that costs less health than this does not count
	bleed = true, -- the other calibers: a chest hit can be fatal, see CALIBER
	euphoria_heart = 0.10, -- Euphoria's own "Chest: heart" chance; people it handles only get the rest
	handgun_down_s = { 10, 40 }, -- they collapse this long after a fatal hit
	rifle_down_s = { 5, 30 },
	fade_s = { 5, 20 }, -- and die this long after that
	belly = 0.5, -- a belly hit: this share of the chest chance
	belly_s = { 30, 90 }, -- they die this long after it, and collapse halfway
	log_hits = 150, -- lines written to vise.log each session
}

local GUN_LIST = {
	0x01B42DD9, 0x13A8DC79, 0x1CDD313E, 0x241C85A2, 0x298D4E30, 0x29EB8AE0, 0x2F824957, 0x362C337E,
	0x3B209582, 0x3DB03763, 0x40C2BFB8, 0x42A2194A, 0x5694B416, 0x5875B5DC, 0x58A6DAA2, 0x5DD5E66D,
	0x5EA6E528, 0x63701876, 0x63900E61, 0x77080F3E, 0x78F78BAD, 0x796A1F2A, 0x7F0243FE, 0x817F229B,
	0x9B877501, 0x9FCAD864, 0xA0F6D6A7, 0xA13BCF8E, 0xA96D4140, 0xACBF3E81, 0xB0942FB7, 0xB371B958,
	0xB46F4EFE, 0xC4E9D4ED, 0xCF339C0D, 0xD1882243, 0xD20C3144, 0xE685E32F, 0xEDDA1BF8, 0xF2FB85F4,
	0xF6F083A9, 0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC, 0xDD26FA33, 0xF238661C,
	0x73C0E6BD, 0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D,
}
local GUNS: { [number]: boolean } = {}
for _, w in GUN_LIST do
	GUNS[w] = true
end
-- .308: AdB FRA, Hillinger M306 and M306 TMR, Goodwin LMG 6, Shrewsbury SMS-01 and SM-69;
-- 6.5 Creedmoor: Laird 350; .50 BMG: FF-50; .338: FF-SR
local FULL_POWER: { [number]: boolean } = {}
for _, w in { 0xD20C3144, 0xCF339C0D, 0xACBF3E81, 0xF2FB85F4, 0xC4E9D4ED, 0x3DB03763, 0x13A8DC79, 0xF6F083A9, 0x2F824957 } do
	FULL_POWER[w] = true
end
type Caliber = { name: string, chance: number, min: number, kind: string }
local CALIBER: { [number]: Caliber } = {}
local function caliber(name: string, chance: number, min: number, kind: string, guns: { number })
	for _, w in guns do
		CALIBER[w] = { name = name, chance = chance, min = min, kind = kind }
	end
end
-- name, chance that a chest hit is fatal, least health it must cost, kind, guns
caliber(".22", 0.10, 10, "handgun", { 0x5694B416 })
caliber(".380", 0.20, 14, "handgun", { 0xA0F6D6A7 })
caliber(".38 Special", 0.20, 14, "handgun", { 0xB0942FB7, 0x40C2BFB8 })
caliber("9 mm", 0.20, 14, "handgun", { 0xB46F4EFE, 0x362C337E, 0x58A6DAA2, 0x5875B5DC, 0x9FCAD864,
	0xE685E32F, 0x42A2194A, 0x9B877501, 0xEDDA1BF8, 0x5EA6E528, 0x817F229B, 0x241C85A2, 0x3B209582 })
caliber("5.7 mm", 0.20, 14, "handgun", { 0x78F78BAD })
caliber(".45", 0.35, 14, "handgun", { 0x63701876 })
caliber(".357", 0.35, 14, "handgun", { 0x63900E61 })
caliber(".44 Magnum", 0.50, 20, "handgun", { 0xA96D4140, 0x796A1F2A })
caliber(".50 AE", 0.50, 20, "handgun", { 0x7F0243FE, 0x29EB8AE0 })
caliber("5.56", 0.75, 20, "rifle", { 0x1CDD313E, 0x298D4E30, 0xA13BCF8E, 0xB371B958, 0x77080F3E, 0xD1882243 })
caliber("7.62x39", 0.75, 20, "rifle", { 0x5DD5E66D, 0x01B42DD9 })
-- chest hits from these always kill; the chance is for the belly
caliber("full-power rifle", 1, 20, "rifle", { 0xD20C3144, 0xCF339C0D, 0xACBF3E81, 0xF2FB85F4, 0xC4E9D4ED,
	0x3DB03763, 0x13A8DC79, 0xF6F083A9, 0x2F824957 })
-- 12 gauge: the chance is per pellet, and a pellet has about the energy of a .380
caliber("12 gauge", 0.20, 14, "shotgun", { 0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC,
	0xDD26FA33, 0xF238661C, 0x73C0E6BD, 0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D })
local PELLET_HP = 29 -- one pellet costs 32, or 26 on people Euphoria handles
-- SKEL_Spine2..5, the collarbones and a chest bone with no known name
local CHEST: { [number]: boolean } = {}
for _, b in { 0xF242374F, 0x2B3FA955, 0xFA0CC6E4, 0xA54D1D66, 0xFB61FBB5, 0xB13045DC, 0x8BABE5A3 } do
	CHEST[b] = true
end
local BELLY: { [number]: boolean } = {}
-- the last one is the lower front of a vest (seen in game)
for _, b in { 0xE07293B0, 0x41E5D6A1, 0x9E0FB7AF, 0x6686685C, 0x8133DE19, 0x12908A23 } do
	BELLY[b] = true
end
-- A hit on a vest names a part of the vest instead of a bone (seen: 0xEBAC0423, 0x12908A23). Vests only
-- cover the torso, so any part not listed here counts as the chest when the vest lost armor with the hit.
local VEST_MIN = 10 -- least health such a hit must cost: the vest took the rest
-- head bones (joaat of the bone names)
local HEAD: { [number]: boolean } = {}
for _, b in { 0x34C53E77, 0x97978081, 0xBD848D90, 0xD8B2E004, 0xEC73084C, 0x6FFC153C } do
	HEAD[b] = true
end

local ZERO = string.rep("\0", 16)
local SHOT_WINDOW_S = 0.6 -- health lost this soon after you fire can be your shot
local KEEP_S = 20 -- how long someone out of your sights stays watched
local MAX_WATCHED = 32
local BIG = 1000 -- only a headshot does this much
local RAYS = { 3, 6, 9, 12, 16, 21, 28, 38, 50, 70 } -- meters along the crosshair
local AIM = { "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "PLAYER::GET_PLAYER_TARGET_ENTITY" }

type Pending = { at: number, before: number, hp: number, cal: Caliber, belly: boolean }
type Person = { hp: number, seen: number, aimed: number, armor: number, armor_t: number, rolled: number, wait: { Pending } }
local watched: { [string]: Person } = {}
type Doom = { at: number, tries: number, floor: number, dead: number?, why: string, hit: number }
local doomed: { [string]: Doom } = {} -- who dies, and when
local skip: { [string]: number } = {}
local count, step, lines = 0, 0, 0
local now, shot_t, next_weapon = 0.0, -99.0, 0.0
local armed, full_power = false, false
local cal: Caliber? = nil
local seed = 20261223
local player: string? = nil
local buf = buffer.create(32)

local function log(msg: string)
	lines += 1
	if lines <= SETTINGS.log_hits then
		vise.log("headshot: " .. msg)
	end
end

local function call(name: string, sig: string, ...: any): (boolean, ...any)
	return pcall(vise.native.call, name, sig, ...)
end

local function flag(name: string, sig: string, ...: any): boolean
	local ok, r = call(name, sig, ...)
	return ok and r == true
end

local function health_of(h: string): number?
	local ok, hp = call("ENTITY::GET_ENTITY_HEALTH", "h->i32", h)
	return if ok and type(hp) == "number" then hp else nil
end

local function armor_of(h: string): number
	local ok, a = call("PED::_GET_PED_TOTAL_ARMOUR", "h->f32", h)
	return if ok and type(a) == "number" and a == a and a > 0 and a < 1e6 then a else 0
end

local function look_at(h: string, aimed: boolean)
	if h == ZERO or h == player or now < (skip[h] or 0) then
		return
	end
	local p = watched[h]
	if p then
		p.seen = now
		if aimed then p.aimed = now end
		return
	end
	if count >= MAX_WATCHED then
		return
	end
	local hp = health_of(h)
	if not flag("ENTITY::IS_ENTITY_A_PED", "h->b", h) or flag("PED::IS_PED_A_PLAYER", "h->b", h)
		or hp == nil or hp <= 0 or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then -- bodies can still show health
		skip[h] = now + 3
		return
	end
	watched[h] = { hp = hp, seen = now, aimed = if aimed then now else -99,
		armor = armor_of(h), armor_t = -99, rolled = -99, wait = {} }
	count += 1
end

local function find()
	local okp, pid = call("PLAYER::PLAYER_ID", "->u64")
	if okp then
		for _, name in AIM do
			buffer.fill(buf, 0, 0)
			if flag(name, "u64,buf->b", pid, buf) then
				look_at(buffer.readstring(buf, 0, 16), true)
				break
			end
		end
	end
	local okc, cx, cy, cz = call("CAMERA::GET_GAMEPLAY_CAM_COORD", "->v3")
	local okr, rx, _, rz = call("CAMERA::GET_GAMEPLAY_CAM_ROT", "i32->v3", 2)
	if not okc or not okr or type(cx) ~= "number" or type(rx) ~= "number" then
		return
	end
	-- 1.0.2.1 gives the camera rotation in radians
	local fx, fy, fz = -math.sin(rz) * math.cos(rx), math.cos(rz) * math.cos(rx), math.sin(rx)
	for _ = 1, 2 do
		step = step % #RAYS + 1
		local d = RAYS[step]
		buffer.fill(buf, 0, 0)
		if flag("PED::GET_CLOSEST_PED", "v3,f32,b,b,buf,b,b,b,b->b", cx + fx * d, cy + fy * d, cz + fz * d,
			math.max(1.5, d * 0.12), true, true, buf, false, false, false, false) then
			look_at(buffer.readstring(buf, 0, 16), false)
		end
	end
end

local function roll(): number
	seed = (seed * 48271 + 11) % 2147483647
	return seed / 2147483647
end

local function between(r: { number }): number
	return r[1] + (r[2] - r[1]) * roll()
end

local function fall(h: string)
	if flag("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", h, false, false, false) or flag("PED::IS_PED_RAGDOLL", "h->b", h) then
		return
	end
	local req = buffer.create(128)
	buffer.writeu32(req, 0, 0x4349E22B)
	buffer.writei32(req, 4, 6000)
	buffer.writei32(req, 8, 9000)
	flag("PED::_REQUEST_RAGDOLL_FOR_PED", "h,buf->b", h, req)
end

local function kill(h: string, d: Doom)
	d.tries += 1
	d.at = now + 0.25
	-- bleeding out has no shooter: Euphoria's revive catch brings back people your shot just killed
	local by = if d.why == "headshot" then player else ZERO
	call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, 0, by, false, false)
end

-- Tells the reaction mod when this person goes down and dies, so that they don't get up and fight in between.
local function tell(h: string, d: Doom)
	if d.why ~= "headshot" and d.at > now then
		local hex = string.gsub(h, ".", function(c) return string.format("%02X", string.byte(c)) end)
		pcall(vise.events.emit, "realistic_guns:dying", { ped = hex, down = math.max(0, d.floor - now), dies = d.at - now })
	end
end

local function doom(h: string, wait_s: number, floor: number, why: string)
	local d = { at = now + wait_s, tries = 0, floor = floor, dead = nil, why = why, hit = now } :: Doom
	local old = doomed[h]
	if old ~= nil and old.tries == 0 then -- hit again: whichever comes first
		d.at, d.floor = math.min(d.at, old.at), math.min(d.floor, old.floor)
	end
	doomed[h] = d
	if wait_s <= 0 then
		kill(h, d)
	else
		tell(h, d)
	end
end

-- Kills whoever's time is up, and again if another mod brings them back.
local function finish()
	for h, d in doomed do
		if not flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h) then
			doomed[h] = nil
		elseif (health_of(h) or 0) <= 0 or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
			if d.dead == nil and d.why ~= "headshot" then
				log(string.format("%s: dead %.0f s after it (%s)", d.why, now - d.hit,
					if d.tries > 0 then "time was up" else "sooner than planned"))
			end
			d.dead = d.dead or now
			if now - (d.dead :: number) > 3 then
				doomed[h] = nil
			end
		else
			d.dead = nil
			if now >= d.at then
				if d.tries >= 4 then
					log(string.format("%s: still alive after %d tries: the game protects them", d.why, d.tries))
					doomed[h] = nil
				else
					kill(h, d)
				end
			elseif now >= d.floor then
				d.floor = now + 3
				tell(h, d)
				fall(h)
			end
		end
	end
end

-- Rolls whether a chest or belly hit is fatal. The first hit that is decides; later ones can only make it sooner.
local function bleed(h: string, before: number, hp: number, c: Caliber, belly: boolean)
	local chance = c.chance * (if belly then SETTINGS.belly else 1)
	if c.kind == "shotgun" then
		chance = 1 - (1 - chance) ^ math.clamp(math.floor((before - hp) / PELLET_HP + 0.5), 1, 8)
	end
	if hp > BIG and not belly then -- Euphoria rolls its own heart hits for these
		chance = math.max(0, 1 - (1 - chance) / (1 - SETTINGS.euphoria_heart))
	end
	if roll() >= chance then
		return
	end
	local down = between(if c.kind == "rifle" then SETTINGS.rifle_down_s else SETTINGS.handgun_down_s)
	local fade = between(SETTINGS.fade_s)
	if belly then
		down = between(SETTINGS.belly_s) / 2
		fade = down
	end
	log(string.format("%s to the %s (health %d -> %d): fatal, collapses in %.0f s, dies in %.0f s",
		c.name, if belly then "belly" else "chest", before, hp, down, down + fade))
	doom(h, down + fade, now + down, "chest hit")
end

-- Did your shot just hit this person in the head (or the chest, with a big rifle), and are they still alive?
local function check(h: string, p: Person)
	local hp = health_of(h)
	if hp == nil then
		return
	end
	local before = p.hp
	p.hp = hp
	if hp <= 0 then
		return
	end
	local a = armor_of(h)
	if a < p.armor - 0.5 then
		p.armor_t = now
	end
	p.armor = a
	while p.wait[1] ~= nil and now >= p.wait[1].at do
		local w = table.remove(p.wait, 1) :: Pending
		if now - p.armor_t > 0.25 then -- no vest stopped it
			bleed(h, w.before, w.hp, w.cal, w.belly)
		end
	end
	local d = doomed[h]
	if d ~= nil and d.tries > 0 then
		return
	end
	local drop = before - hp
	if drop <= 0 or not armed or now - shot_t > SHOT_WINDOW_S then
		return
	end
	if before > BIG and hp <= BIG then
		return -- another mod took its hidden health back
	end
	if now - p.aimed > SHOT_WINDOW_S
		and not flag("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", h, player, true, true) then
		return
	end
	buffer.fill(buf, 0, 0)
	local bone = if flag("PED::GET_PED_LAST_DAMAGE_BONE", "h,buf->b", h, buf) then buffer.readu32(buf, 0) else 0
	if drop < BIG then
		local head = HEAD[bone]
		local c = cal
		local vest = not head and now - p.armor_t < 0.15 and (c ~= nil and c.kind == "rifle")
		local torso = CHEST[bone] or (vest and not BELLY[bone])
		local chest = SETTINGS.chest and full_power and torso and drop >= (if vest then VEST_MIN else SETTINGS.chest_min)
		local other = SETTINGS.bleed and c ~= nil and (torso or BELLY[bone]) and drop >= (if vest then VEST_MIN else c.min)
		if not head and not chest and not other or flag("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "h->b", h) then
			return -- story people only when the game itself did a headshot's damage
		end
		if not head and now - p.armor_t < 0.15 and now - p.rolled < 0.15 then
			return -- the vest mod's share of a hit that was counted already
		end
		if not head and not chest and c ~= nil then
			if c.kind == "rifle" then -- goes through a soft vest
				p.rolled = now
				bleed(h, before, hp, c, BELLY[bone] == true)
			else -- wait a moment to see whether a vest took it
				table.insert(p.wait, { at = now + 0.1, before = before, hp = hp, cal = c, belly = BELLY[bone] == true })
			end
			return
		end
		if not head then
			p.rolled = now
			local quick = roll() < SETTINGS.quick_chance
			local wait_s = between(if quick then SETTINGS.quick_s else SETTINGS.bleed_s)
			log(string.format("rifle hit to the chest (health %d -> %d): dies in %.1f s", before, hp, wait_s))
			-- people with hidden health belong to another mod's reactions: give those a moment first
			doom(h, math.max(0.05, wait_s), now + (if hp > BIG then 1.5 else 0), "chest hit")
			return
		end
	end
	log(string.format("they lived through it (health %d -> %d, bone 0x%08X): killed", before, hp, bone))
	doom(h, 0, now + 99, "headshot")
end

-- Everyone within about 50 m, from the game's own list: the native writes the address of a list with the
-- count at +8, the entry size at +16 and 16-byte handles from +40.
local next_list = 0.0
local function find_near()
	if now < next_list then
		return
	end
	next_list = now + 0.5
	buffer.fill(buf, 0, 0)
	if not call("PED::GET_PED_NEARBY_PEDS", "h,buf,i32->", player, buf, -1) then
		next_list = now + 30
		return
	end
	local at = buffer.readu32(buf, 0) + buffer.readu32(buf, 4) * 4294967296
	local b = if at > 65536 then vise.memory.read(at, 40 + 32 * 16) else nil
	if b == nil or buffer.readu32(b, 16) ~= 16 or buffer.readu32(b, 8) > 32 then
		return
	end
	for i = 0, buffer.readu32(b, 8) - 1 do
		look_at(buffer.readstring(b, 40 + i * 16, 16), false)
	end
end

-- Euphoria clears the game's record of who shot someone, so it tells us about each of your hits.
vise.events.on("realistic_guns:hit", function(m: any)
	if type(m) ~= "table" or type(m.ped) ~= "string" then
		return
	end
	local h = string.gsub(m.ped, "%x%x", function(x) return string.char(tonumber(x, 16) :: number) end)
	local p = watched[h]
	if p ~= nil then
		p.aimed = now
	end
end)

vise.on_tick(function(dt)
	if not SETTINGS.enabled then
		return
	end
	now += dt
	local ok, ped = call("PLAYER::PLAYER_PED_ID", "->h")
	if not ok or type(ped) ~= "string" or #ped ~= 16 or ped == ZERO then
		return
	end
	if ped ~= player then
		player = ped
		table.clear(watched)
		table.clear(skip)
		table.clear(doomed)
		count, armed, next_weapon = 0, false, 0
	end
	if now >= next_weapon then
		next_weapon = now + 0.2
		local okw, w = call("WEAPON::GET_SELECTED_PED_WEAPON", "h->u32", ped)
		armed = okw and GUNS[w] == true
		full_power = okw and FULL_POWER[w] == true
		cal = if okw then CALIBER[w] else nil
	end
	seed = (seed * 48271 + math.floor(dt * 1e7)) % 2147483647
	finish()
	if not armed and count == 0 then
		return
	end
	if armed and flag("PED::IS_PED_SHOOTING", "h->b", ped) then
		shot_t = now
	end
	local gone = {}
	for h, p in watched do
		if now - p.seen > KEEP_S or not flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h)
			or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
			table.insert(gone, h)
			if doomed[h] == nil and flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
				local oks, by = call("PED::GET_PED_SOURCE_OF_DEATH", "h->h", h)
				if oks and by ~= player then
					log(string.format("someone died and not from your shot (last health %d, %s)", p.hp,
						if by == ZERO or type(by) ~= "string" then "no one did it" elseif by == h then "by themselves" else "killed by someone or something else"))
				end
			end
		else
			check(h, p)
		end
	end
	for _, h in gone do
		watched[h] = nil
		count -= 1
	end
	if armed then
		find()
		find_near()
	end
	for h, t in skip do
		if now > t + 10 then skip[h] = nil end
	end
end)

for _, w in GUN_LIST do
	if CALIBER[w] == nil then
		vise.log(string.format("headshot: no caliber for gun 0x%08X", w))
	end
end
vise.log("headshot: loaded 0.4.4, " .. (if SETTINGS.enabled then "on" else "off") .. ", " .. #GUN_LIST .. " guns")
