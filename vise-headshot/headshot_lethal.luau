-- Headshot Lethal 0.5.2: your gunshots to the head always kill, and so does one chest hit from a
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
-- that a vest stops do not count. Story people are left out of all of this except headshots.
-- An arm or leg hit costs 60% of a body hit, and can open an artery. A neck hit is as deadly as the chest.
-- Whoever lives through a wound limps and can't sprint; most of those who were fighting you back off first.
-- Only your own guns count. vise.log lines start with "headshot: ".

local SETTINGS = {
	enabled = true,
	chest = true, -- one chest hit from a full-power rifle is fatal
	quick_chance = 0.5, -- chest hit: chance that they die within quick_s, otherwise within bleed_s
	quick_s = { 0, 4 },
	bleed_s = { 10, 30 },
	chest_min = 20, -- a chest hit that costs less health than this does not count
	bleed = true, -- the other calibers: a chest hit can be fatal, see CALIBER
	handgun_down_s = { 10, 40 }, -- they collapse this long after a fatal hit
	rifle_down_s = { 5, 30 },
	fade_s = { 5, 20 }, -- and die this long after that
	unnamed_hp = 10, -- a headshot can leave them this much health and name no body part (the game does this)
	belly = 0.5, -- a belly hit: this share of the chest chance
	belly_s = { 30, 90 }, -- they die this long after it, and collapse halfway
	limb = 0.6, -- an arm or leg hit costs this share of a body hit
	pellet = 3, -- a shotgun pellet that no vest stops: times what the game takes (13.5 -> 40, about a .380)
	artery = 0.15, -- a thigh hit: chance that it opens an artery (calf 0.4, upper arm 0.7, forearm 0.3 times that)
	artery_s = { 40, 120 }, -- they die this long after it, and collapse halfway
	wounded = true, -- survivors limp, can't sprint, and may back off
	retreat = 0.65, -- a wounded fighter: chance to back off, per hit
	retreat_s = { 6, 12 }, -- for this long, then they fight again
	weak_hp = 0.4, -- below this share of their health they always back off
	log_hits = 0, -- lines written to vise.log each session (0 = off, 150 for testing)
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
caliber("5.7 mm", 0.20, 14, "pdw", { 0x78F78BAD }) -- handgun wounds, but it goes through a soft vest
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
caliber("12 gauge", 0.20, 7, "shotgun", { 0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC,
	0xDD26FA33, 0xF238661C, 0x73C0E6BD, 0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D })
local PELLET_HP = 13.5 -- what one pellet costs, measured in game
-- SKEL_Spine2..5, the collarbones and a chest bone with no known name
local CHEST: { [number]: boolean } = {}
for _, b in { 0xF242374F, 0x2B3FA955, 0xFA0CC6E4, 0xA54D1D66, 0xFB61FBB5, 0xB13045DC, 0x8BABE5A3,
	-- vest parts at chest height (measured in game): once such a part is used up, the hit is a chest hit
	0xA7DFAB62, 0xDD55D570, 0x3F84E40B, 0x5B481BCD, 0xA89E02A9, 0xA78F21EA, 0xEBAC0423, 0x26B87FFF } do
	CHEST[b] = true
end
local BELLY: { [number]: boolean } = {}
-- from the sixth on: vest parts at belly height (measured in game)
for _, b in { 0xE07293B0, 0x41E5D6A1, 0x9E0FB7AF, 0x6686685C, 0x8133DE19, 0x12908A23,
	0x25172F30, 0xECE1B31F, 0x4FE93649, 0x0A88FA14, 0xF7B787D4 } do
	BELLY[b] = true
end
local NECK: { [number]: boolean } = {}
for _, b in { 0x912C4DB2, 0x9ABA60CE, 0x216B0232, 0x5F057D66, 0x4F97DE8B, 0x7A873469 } do
	NECK[b] = true
end
-- the body itself, not a part of a vest
local BARE_TORSO: { [number]: boolean } = {}
for _, b in { 0xF242374F, 0x2B3FA955, 0xFA0CC6E4, 0xA54D1D66, 0xFB61FBB5, 0xB13045DC, 0x8BABE5A3,
	0xE07293B0, 0x41E5D6A1, 0x9E0FB7AF, 0x6686685C, 0x8133DE19 } do
	BARE_TORSO[b] = true
end
for b in NECK do
	BARE_TORSO[b] = true
end
-- arms and legs: how likely an artery is, next to a thigh hit
local LIMB: { [number]: number } = {}
local LEG: { [number]: boolean } = {}
for part, list in {
	[1.0] = { 0x3314F242, 0x364E7F26, 0x5F097801, 0x3A4CDB89 }, -- thighs
	[0.4] = { 0xAF6F89C0, 0xD1BD2D01, 0xE0F536E8, 0x613868BD, 0x3EC3BB37, 0xAFCE3373, 0x7E92B994, 0xC5AE0503 }, -- knees down
	[0.7] = { 0x3363E579, 0x0295D8F8, 0x00180D63, 0x1C4C0081 }, -- upper arms
	[0.3] = { 0x052EA8FA, 0xB409B89D, 0x01F59E40, 0xE20B1327, 0xA49BBD43, 0xB35ABA83, 0xDCDEB1D9, 0xD70D3104 }, -- forearms, hands
} do
	for _, b in list do
		LIMB[b] = part
		LEG[b] = part == 1.0 or part == 0.4
	end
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

type Pending = { at: number, before: number, hp: number, cal: Caliber, bone: number }
-- a shotgun blast that a vest caught part of: armor and health it cost
type Mix = { loss: number, cost: number, bone: number, due: number }
type Person = { hp: number, seen: number, aimed: number, armor: number, armor_t: number, rolled: number, wait: { Pending }, set: number?, mix: Mix? }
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
	-- bleeding out has no shooter
	local by = if d.why == "headshot" or d.why == "blast" then player else ZERO
	call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, 0, by, false, false)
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
				fall(h)
			end
		end
	end
end

-- Rolls whether a hit is fatal. The first hit that is decides; later ones can only make it sooner.
local function bleed(h: string, before: number, hp: number, c: Caliber, bone: number)
	local belly, limb = BELLY[bone] == true, LIMB[bone]
	local chance = c.chance * (if belly then SETTINGS.belly else 1)
	if limb ~= nil then
		chance = SETTINGS.artery * limb -- whether it meets the artery matters more than the caliber
	elseif c.kind == "shotgun" then
		chance = 1 - (1 - chance) ^ math.clamp(math.floor((before - hp) / PELLET_HP + 0.5), 1, 8)
	end
	if roll() >= chance then
		return
	end
	local down = between(if c.kind == "rifle" then SETTINGS.rifle_down_s else SETTINGS.handgun_down_s)
	local fade = between(SETTINGS.fade_s)
	if belly or limb ~= nil then
		down = between(if belly then SETTINGS.belly_s else SETTINGS.artery_s) / 2
		fade = down
	end
	local where = if belly then "belly" elseif limb ~= nil then "limb (artery)" elseif NECK[bone] then "neck" else "chest"
	log(string.format("%s to the %s (health %d -> %d): fatal, collapses in %.0f s, dies in %.0f s",
		c.name, where, before, hp, down, down + fade))
	doom(h, down + fade, now + down, if limb ~= nil then "limb hit" else "chest hit")
end

-- Survivors of a wound. Limping and slower for as long as they are near you; fighters may back off.
type Hurt = { pace: number, n: number, next: number, back: number, asked: number, sent: number, hit: number, new: boolean }
local hurt: { [string]: Hurt } = {}
local HURT_FAR = 70 -- meters: past this they are left alone

local function place(h: string): (number?, number, number)
	local ok, x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", h, true)
	if ok and type(x) == "number" and type(y) == "number" and type(z) == "number" then
		return x, y, z
	end
	return nil, 0, 0
end

local function upright(h: string): boolean
	return not flag("PED::IS_PED_RAGDOLL", "h->b", h) and not flag("PED::IS_PED_INCAPACITATED", "h->b", h)
		and not flag("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", h, false, false, false)
end

local function wound(h: string, bone: number)
	if not SETTINGS.wounded or not flag("PED::IS_PED_HUMAN", "h->b", h) then
		return
	end
	local w = hurt[h]
	if w == nil then
		w = { pace = 2.1, n = 0, next = now + 0.4, back = 0, asked = -99, sent = 0, hit = now, new = true }
		hurt[h] = w
	end
	w.n += 1
	-- the most they manage: 1 = walk, 2 = run, 3 = sprint
	w.pace = math.min(w.pace, if LEG[bone] then 1.2 elseif LIMB[bone] ~= nil then 2.1 else 1.6)
	w.hit, w.new = now, true
end

-- Away from you, a few meters to one side, at a pace a wounded person can manage.
local function back_off(h: string, x: number, y: number, z: number, px: number, py: number, pace: number)
	local dx, dy = x - px, y - py
	local len = math.sqrt(dx * dx + dy * dy)
	if len < 0.1 then
		dx, dy, len = 1, 0, 1
	end
	local a = between({ -0.6, 0.6 })
	local ux, uy = dx / len, dy / len
	call("TASK::TASK_GO_TO_COORD_ANY_MEANS", "h,v3,f32,h,b,u32,f32->", h, x + (ux * math.cos(a) - uy * math.sin(a)) * 30,
		y + (ux * math.sin(a) + uy * math.cos(a)) * 30, z, pace, ZERO, false, 0, 0.0)
end

local function limp(h: string, w: Hurt, on: boolean)
	call("PED::_FAKE_SET_PED_LOCO_INJURED", "h,b,f32->", h, on, if not on then 0.0 elseif w.pace < 1.5 then 0.9 else math.min(0.8, 0.25 + 0.15 * w.n))
	call("PED::SET_PED_MAX_MOVE_BLEND_RATIO", "h,f32->", h, if on then w.pace else 3.0)
end

local function wounded()
	local px, py = nil, 0
	for h, w in hurt do
		if now < w.next then
			continue
		end
		w.next = now + 0.3
		if not flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h) or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
			hurt[h] = nil
			continue
		end
		if px == nil then
			px, py = place(player :: string)
			if px == nil then
				return
			end
		end
		local x, y, z = place(h)
		if x == nil or (x - px) ^ 2 + (y - py) ^ 2 > HURT_FAR ^ 2 then
			limp(h, w, false)
			hurt[h] = nil
			continue
		end
		if not upright(h) then
			w.back = 0 -- a fall drops what they were doing
			continue
		end
		limp(h, w, true) -- the game forgets it with every new task
		local fights = flag("PED::IS_PED_IN_COMBAT", "h,h->b", h, player)
		if w.new then
			w.new = false
			local okm, most = call("ENTITY::GET_ENTITY_MAX_HEALTH", "h,b->i32", h, false)
			local weak = okm and type(most) == "number" and (health_of(h) or 0) < most * SETTINGS.weak_hp
			if fights and (weak or roll() < SETTINGS.retreat) then
				w.back = now + between(SETTINGS.retreat_s) * (if weak then 2 else 1)
				w.asked = now
				back_off(h, x, y, z, px, py, w.pace)
				log(string.format("wounded (%d hits): they back off for %.0f s", w.n, w.back - now))
			end
		elseif w.back > 0 and now >= w.back then
			w.back = 0
			call("TASK::TASK_COMBAT_PED", "h,h,u32,i32,i32,i32->", h, player, 0, 16, 0, 0)
		elseif w.back > 0 and now - w.asked > 4 then
			w.asked = now -- still going, or stopped short: on from where they are
			back_off(h, x, y, z, px, py, w.pace)
		elseif w.back == 0 and not fights and w.sent < 3 and now - w.hit > 1.5 and now - w.asked > 4
			and not flag("PED::IS_PED_FLEEING", "h->b", h) then
			w.asked, w.sent = now, w.sent + 1 -- hurt and just standing around: they get away from you
			back_off(h, x, y, z, px, py, w.pace)
		end
	end
end

-- Part of a blast hit a vest. The pellets that missed it cost as much as without a vest. The vest mod's own
-- share comes off first. A vest that lost this much took the blast itself: the rest went into the vest too.
-- Waits until the vest mod has counted its pellets, so this does not look like more of them.
local VEST_BLAST = 35
local function missed(h: string, m: Mix, hp: number): number?
	local cost = m.cost - math.floor(m.loss * 0.222 + 0.5)
	if m.loss >= VEST_BLAST or cost < 7 or doomed[h] ~= nil then
		return nil
	end
	-- a vest covers the chest, so they hit arms and legs unless the game names a bare body part
	local limb = not BARE_TORSO[m.bone]
	local left = math.max(0, hp - math.floor(cost * (SETTINGS.pellet * (if limb then SETTINGS.limb else 1) - 1) + 0.5))
	log(string.format("pellets past the vest (it lost %.0f): health %d -> %d", m.loss, hp, left))
	if left <= 0 then
		doom(h, 0, now + 99, "blast")
	else
		call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, left, player, false, false)
		wound(h, m.bone)
	end
	return left
end

-- Did your shot just hit this person in the head (or the chest, with a big rifle), and are they still alive?
local function check(h: string, p: Person)
	local hp = health_of(h)
	if hp == nil then
		return
	end
	local before = p.hp
	p.hp = hp
	if p.set == hp and before > hp then -- our own change, applied late: not another hit
		before, p.set = hp, nil
	end
	if hp <= 0 then
		return
	end
	local a = armor_of(h)
	if a < p.armor - 0.5 then
		p.armor_t = now
		if cal ~= nil and cal.kind == "shotgun" and now - shot_t <= SHOT_WINDOW_S then
			local m = p.mix or { loss = 0, cost = 0, bone = 0, due = now + 0.35 }
			m.loss += p.armor - a
			p.mix = m
		end
	end
	p.armor = a
	while p.wait[1] ~= nil and now >= p.wait[1].at do
		local w = table.remove(p.wait, 1) :: Pending
		if now - p.armor_t > 0.25 then -- no vest stopped it
			if w.cal.kind == "shotgun" and doomed[h] == nil then
				local want = SETTINGS.pellet * (if LIMB[w.bone] ~= nil then SETTINGS.limb else 1)
				local left = math.max(0, hp - math.floor((w.before - w.hp) * (want - 1) + 0.5))
				log(string.format("pellets: health %d -> %d instead of %d", w.before, left, w.hp))
				if left <= 0 then
					doom(h, 0, now + 99, "blast")
					return
				end
				call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, left, player, false, false)
				before, hp, p.hp, p.set = left, left, left, left -- not another hit
			end
			if LIMB[w.bone] ~= nil and w.cal.kind ~= "shotgun" and doomed[h] == nil and not flag("PED::IS_PED_INCAPACITATED", "h->b", h) then
				local back = math.floor((w.before - w.hp) * (1 - SETTINGS.limb) + 0.5)
				if back > 0 then -- never for someone who is down: health must not bring them back
					call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, hp + back, ZERO, false, false)
					log(string.format("%s to an arm or leg: health %d -> %d instead of %d", w.cal.name, w.before, w.hp + back, w.hp))
					-- p.hp stays: if the game applies this late, the difference must not look like another hit
				end
			end
			bleed(h, w.before, w.hp, w.cal, w.bone)
			wound(h, w.bone)
		elseif w.cal.kind == "shotgun" and p.mix ~= nil then
			p.mix.cost += w.before - w.hp
			if p.mix.bone == 0 or LIMB[p.mix.bone] == nil then
				p.mix.bone = w.bone
			end
		end
	end
	local mix = p.mix
	if mix ~= nil and now >= mix.due then
		p.mix = nil
		local left = missed(h, mix, hp)
		if left ~= nil then
			if left <= 0 then
				return
			end
			before, hp, p.hp, p.set = left, left, left, left -- not another hit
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
		local c = cal
		local head = HEAD[bone]
			or (bone == 0 and hp <= SETTINGS.unnamed_hp and drop >= 20
				-- a shotgun blast that a vest stopped belongs to the vest mod
				and not (c ~= nil and c.kind == "shotgun" and now - p.armor_t < 0.15))
		local vest = not head and now - p.armor_t < 0.15 and (c ~= nil and (c.kind == "rifle" or c.kind == "pdw"))
		local limb = LIMB[bone] ~= nil
		local torso = CHEST[bone] or NECK[bone] or (vest and not BELLY[bone])
		local chest = SETTINGS.chest and full_power and torso and drop >= (if vest then VEST_MIN else SETTINGS.chest_min)
		local other = SETTINGS.bleed and c ~= nil and (torso or limb or BELLY[bone]) and drop >= (if vest then VEST_MIN else c.min)
		if not head and not chest and not other or flag("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "h->b", h) then
			return -- story people only when the game itself did a headshot's damage
		end
		if not head and now - p.armor_t < 0.15 and now - p.rolled < 0.15 then
			return -- the vest mod's share of a hit that was counted already
		end
		if not head and not chest and c ~= nil then
			if (c.kind == "rifle" or c.kind == "pdw") and (vest or not limb) then -- goes through a soft vest
				p.rolled = now
				bleed(h, before, hp, c, if limb then 0 else bone)
				wound(h, bone)
			else -- wait a moment to see whether a vest took it
				table.insert(p.wait, { at = now + 0.1, before = before, hp = hp, cal = c, bone = bone })
			end
			return
		end
		if not head then
			p.rolled = now
			local quick = roll() < SETTINGS.quick_chance
			local wait_s = between(if quick then SETTINGS.quick_s else SETTINGS.bleed_s)
			log(string.format("rifle hit to the chest (health %d -> %d): dies in %.1f s", before, hp, wait_s))
			doom(h, math.max(0.05, wait_s), now, "chest hit")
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
		table.clear(hurt)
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
	wounded()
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
vise.log("headshot: loaded 0.5.2, " .. (if SETTINGS.enabled then "on" else "off") .. ", " .. #GUN_LIST .. " guns")
