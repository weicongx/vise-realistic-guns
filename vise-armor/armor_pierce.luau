-- Armor Pierce 0.2.1: your bullets still wear a vest down, but part of what the vest takes also
-- reaches the person: the part of the bullet that goes through, plus the blow of the energy the
-- vest stops. A solid shotgun blast also puts them on the ground. A VISE Luau script for GTA VI 1.0.2.1.
--
-- Real soft police vests (NIJ level IIIA) stop common handgun bullets, but the blow behind the
-- vest still hurts. Rifle bullets go through them. The exact numbers below are estimates.
-- Only your own guns count. vise.log lines start with "armor pierce: ".

local SETTINGS = {
	enabled = true,
	strength = 1.0, -- scales every share below (0 = off, 2 = double; a share never passes 100%)
	blast_knockdown = true, -- a solid shotgun blast to a vest puts them on the ground
	blast_damage = 80, -- vest damage in one blast that counts as solid (or half of the vest)
	blast_blow = 36, -- health a full shotgun blast takes through a vest (2400 J x 0.006 x your_bullets 2.5)
	blast_full = 50, -- vest damage that counts as a full blast: one body part's armor holds no more
	blast_down_s = { 5, 9 }, -- how long they lie there, seconds
	log_hits = 60, -- armor hits written to vise.log each session
}

-- Muzzle energy in joules, how much of the bullet goes through a soft vest (0 = stopped, 1 = as if
-- the vest was not there), and the gun's damage per shot before multipliers (vise-caliber's numbers;
-- a shotgun: the whole blast, 8 pellets of 21).
local AMMO: { [string]: { number } } = {
	lr22 = { 159, 0, 11 }, -- .22 LR
	acp380 = { 275, 0, 15 }, -- .380 ACP
	sp38 = { 420, 0, 19 }, -- .38 Special
	mm9 = { 519, 0, 21 }, -- 9 mm
	carbine9 = { 675, 0, 24 }, -- 9 mm from a long barrel
	acp45 = { 564, 0, 22 }, -- .45 ACP
	mag357 = { 750, 0, 25 }, -- .357 Magnum
	fn57 = { 515, 0.15, 21 }, -- 5.7x28
	mag44 = { 1400, 0, 34 }, -- .44 Magnum
	ae50 = { 2000, 0, 41 }, -- .50 AE
	buckshot = { 2400, 0, 168 }, -- 12 gauge 00 buckshot
	nato556 = { 1796, 0.80, 42 }, -- 5.56x45
	r762x39 = { 2070, 0.85, 42 }, -- 7.62x39
	r308 = { 3799, 0.90, 57 }, -- .308 / 7.62x51
	cm65 = { 3095, 0.90, 51 }, -- 6.5 Creedmoor
	lapua338 = { 6871, 1, 77 }, -- .338 Lapua
	bmg50 = { 15037, 1, 113 }, -- .50 BMG
}
-- The blow of a stopped bullet: damage per joule, before multipliers. The same for every gun, so
-- twice the energy hurts twice as much (9 mm about 3, a shotgun blast about 14).
local BLOW_PER_J = 0.006

local SHARE: { [string]: number } = {}
for name, a in AMMO do
	SHARE[name] = a[2] + (1 - a[2]) * math.min(1, a[1] * BLOW_PER_J / a[3])
end

local GUNS: { [number]: { any } } = {
	[0xA0F6D6A7] = { "Scorpio Nipper .38", "acp380" },
	[0x7F0243FE] = { "Pistol (.50)", "ae50" },
	[0x29EB8AE0] = { "Fairview Kalinga .50", "ae50" },
	[0xB46F4EFE] = { "Girardi ES18", "mm9" },
	[0x362C337E] = { "Girardi ES9", "mm9" },
	[0x58A6DAA2] = { "Klose K17 MCD", "mm9" },
	[0x5875B5DC] = { "Klose K17", "mm9" },
	[0x63701876] = { "Duke 1922", "acp45" },
	[0x9FCAD864] = { "Schlamm DRX", "mm9" },
	[0xB0942FB7] = { "Hawk & Little .38", "sp38" },
	[0x40C2BFB8] = { "Wortham WCR1", "sp38" },
	[0xA96D4140] = { "Scorpio Akulus", "mag44" },
	[0x796A1F2A] = { "Hawk & Little Morgan", "mag44" },
	[0x63900E61] = { "Duke Mustang .357", "mag357" },
	[0x5DD5E66D] = { "Kozlov KZ-59", "r762x39" },
	[0x01B42DD9] = { "Kozlov Hind", "r762x39" },
	[0xD20C3144] = { "AdB FRA", "r308" },
	[0x1CDD313E] = { "Hillinger Heathen", "nato556" },
	[0x298D4E30] = { "Duke 556", "nato556" },
	[0xA13BCF8E] = { "Assault Rifle", "nato556" },
	[0xB371B958] = { "Vom Feuer VF-G1", "nato556" },
	[0xE685E32F] = { "Hawk & Little Mediator", "carbine9" },
	[0x77080F3E] = { "Wortham W-14", "nato556" },
	[0xCF339C0D] = { "Hillinger M306 TMR", "r308" },
	[0xACBF3E81] = { "Hillinger M306", "r308" },
	[0x5694B416] = { "Wortham W-22", "lr22" },
	[0xD1882243] = { "AdB M350", "nato556" },
	[0xF2FB85F4] = { "Goodwin LMG 6", "r308" },
	[0x78F78BAD] = { "AdB PD-90", "fn57" },
	[0x42A2194A] = { "Schlamm DW-9", "mm9" },
	[0x9B877501] = { "Vom Feuer VF5", "mm9" },
	[0xEDDA1BF8] = { "Vom Feuer VF5C", "mm9" },
	[0x5EA6E528] = { "BZI Vatra", "mm9" },
	[0x817F229B] = { "Zhang Wu Type 9", "mm9" },
	[0x241C85A2] = { "Wortham W-10", "mm9" },
	[0x3B209582] = { "Deever Tech DSG", "mm9" },
	[0x13A8DC79] = { "Fortune & Son Laird 350", "cm65" },
	[0xF6F083A9] = { "Fairview FF-50", "bmg50" },
	[0xC4E9D4ED] = { "Shrewsbury SMS-01", "r308" },
	[0x3DB03763] = { "Shrewsbury SM-69", "r308" },
	[0x2F824957] = { "Fairview FF-SR", "lapua338" },
}
for _, w in { 0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC, 0xDD26FA33, 0xF238661C, 0x73C0E6BD,
	0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D } do
	GUNS[w] = { "shotgun", "buckshot" }
end

local ZERO = string.rep("\0", 16)
local SHOT_WINDOW_S = 0.6 -- armor lost this soon after you fire can be your shot
local KEEP_S = 20 -- how long someone out of your sights stays watched
local RECHECK_S = 3 -- how often someone without a vest is looked at again
local MAX_WATCHED = 24
local MIN_LOSS = 0.5 -- smaller armor changes are ignored
local RAYS = { 3, 6, 9, 12, 16, 21, 28, 38, 50 } -- meters along the crosshair
local AIM = { "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "PLAYER::GET_PLAYER_TARGET_ENTITY" }

type Person = { armor: number, seen: number, aimed: number, blast: number, blast_t: number, full: number, floored: boolean, paid: number }
local watched: { [string]: Person } = {}
local bare: { [string]: number } = {} -- no vest: when to look again
local count = 0
local now, shot_t, next_weapon, step = 0.0, -99.0, 0.0, 0
local gun: { any }? = nil
local player: string? = nil
local buf = buffer.create(32)
local hits, people = 0, 0

local function log(msg: string)
	vise.log("armor pierce: " .. msg)
end

local function call(name: string, sig: string, ...: any): (boolean, ...any)
	return pcall(vise.native.call, name, sig, ...)
end

local function flag(name: string, sig: string, ...: any): boolean
	local ok, r = call(name, sig, ...)
	return ok and r == true
end

local function armor_of(h: string): number
	local ok, a = call("PED::_GET_PED_TOTAL_ARMOUR", "h->f32", h)
	return if ok and type(a) == "number" and a == a and a > 0 and a < 1e6 then a else 0
end

local function forget(h: string)
	if watched[h] then
		watched[h] = nil
		count -= 1
	end
end

local function look_at(h: string, aimed: boolean)
	if h == ZERO or h == player then
		return
	end
	local p = watched[h]
	if p then
		p.seen = now
		if aimed then p.aimed = now end
		return
	end
	if now < (bare[h] or 0) or count >= MAX_WATCHED then
		return
	end
	if not flag("ENTITY::IS_ENTITY_A_PED", "h->b", h) then
		return
	end
	local a = armor_of(h)
	if a < MIN_LOSS then
		bare[h] = now + RECHECK_S
		return
	end
	watched[h] = { armor = a, seen = now, aimed = if aimed then now else -99,
		blast = 0, blast_t = -99, full = a, floored = false, paid = 0 }
	count += 1
	people += 1
	if people <= 12 then
		local parts = {}
		for zone = 0, 5 do
			local ok, v = call("PED::_GET_PED_ARMOUR_ON_BODY_PART", "h,i32->f32", h, zone)
			table.insert(parts, if ok and type(v) == "number" then string.format("%.0f", v) else "?")
		end
		local ok, hp = call("ENTITY::GET_ENTITY_HEALTH", "h->i32", h)
		log(string.format("someone with a vest: armor %.0f (by body part %s), health %s", a,
			table.concat(parts, " "), if ok then tostring(hp) else "?"))
	end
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

-- Adds up the pellets of one blast. The vest can only lose what one body part holds, so the blow
-- comes from the blast's energy and not from the armor lost. Returns the health this part takes.
local function pellets(p: Person, loss: number, before: number): number
	if now - p.blast_t > 0.25 then
		p.blast, p.full, p.floored, p.paid = 0, before, false, 0
		p.blast_t = now
	end
	p.blast += loss
	local part = math.min(1, p.blast / math.min(SETTINGS.blast_full, p.full))
	local due = math.floor(SETTINGS.blast_blow * SETTINGS.strength * part + 0.5) - p.paid
	p.paid += due
	return due
end

-- A solid blast: they go down, once per blast.
local function blast(h: string, p: Person)
	if p.floored or not SETTINGS.blast_knockdown or p.blast < math.min(SETTINGS.blast_damage, p.full * 0.5)
		or flag("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", h, false, false, false) then
		return
	end
	p.floored = true
	local req = buffer.create(128)
	buffer.writeu32(req, 0, 0x4349E22B) -- a limp fall
	buffer.writei32(req, 4, SETTINGS.blast_down_s[1] * 1000)
	buffer.writei32(req, 8, SETTINGS.blast_down_s[2] * 1000)
	local down = flag("PED::_REQUEST_RAGDOLL_FOR_PED", "h,buf->b", h, req)
	if hits <= SETTINGS.log_hits then
		log(string.format("shotgun blast took %.0f from the vest: %s", p.blast,
			if down then "they go down" else "the game refused the fall"))
	end
end

-- The vest lost armor: is it your bullet, and how much of it reaches the person?
local function check(h: string, p: Person)
	local a = armor_of(h)
	local before = p.armor
	local loss = before - a
	p.armor = a
	if loss < MIN_LOSS or gun == nil or now - shot_t > SHOT_WINDOW_S then
		return
	end
	if now - p.aimed > SHOT_WINDOW_S
		and not flag("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", h, player, true, true) then
		return
	end
	local ok, hp = call("ENTITY::GET_ENTITY_HEALTH", "h->i32", h)
	if not ok or type(hp) ~= "number" or hp <= 0 then
		return
	end
	local shotgun = gun[2] == "buckshot"
	local extra = if shotgun then pellets(p, loss, before)
		else math.floor(loss * math.clamp(SHARE[gun[2]] * SETTINGS.strength, 0, 1) + 0.5)
	local left = hp
	if extra > 0 then
		left = math.max(0, hp - extra)
		call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, left, player, false, false)
		hits += 1
		if hits <= SETTINGS.log_hits then
			log(string.format("%s: vest took %.0f (%.0f left), %d got through, health %d -> %d", gun[1], loss, a,
				extra, hp, left))
		end
	end
	if left > 0 and shotgun then
		blast(h, p)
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
		table.clear(bare)
		count, gun, next_weapon = 0, nil, 0
	end
	if now >= next_weapon then
		next_weapon = now + 0.2
		local okw, w = call("WEAPON::GET_SELECTED_PED_WEAPON", "h->u32", ped)
		local g = if okw and type(w) == "number" then GUNS[w] else nil
		if g ~= gun then
			gun, shot_t = g, -99
		end
	end
	if gun == nil and count == 0 then
		return
	end
	if gun ~= nil and flag("PED::IS_PED_SHOOTING", "h->b", ped) then
		shot_t = now
	end
	local gone = {}
	for h, p in watched do
		if now - p.seen > KEEP_S or not flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h)
			or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
			table.insert(gone, h)
		else
			check(h, p)
			if p.armor < MIN_LOSS then
				table.insert(gone, h)
			end
		end
	end
	for _, h in gone do
		forget(h)
	end
	if gun ~= nil then
		find()
	end
	if next(bare) ~= nil then
		for h, t in bare do
			if now > t + 10 then bare[h] = nil end
		end
	end
end)

log(string.format("loaded 0.2.1, %s, strength %.2f", if SETTINGS.enabled then "on" else "off", SETTINGS.strength))
