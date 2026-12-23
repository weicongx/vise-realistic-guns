-- Armor Pierce 0.4.8: your bullets still wear a vest down, but part of what the vest takes also
-- reaches the person: the part of the bullet that goes through, plus the blow of the energy the
-- vest stops. A shotgun blast also knocks them down, sometimes for good. A VISE Luau script for GTA VI 1.0.2.1.
--
-- Real soft police vests (NIJ level IIIA) stop common handgun bullets, but the blow behind the
-- vest still hurts. Rifle bullets go through them. The exact numbers below are estimates.
-- Only your own guns count. vise.log lines start with "armor pierce: ".

local SETTINGS = {
	enabled = true,
	strength = 1.0, -- scales every share below (0 = off, 2 = double; never more than a hit without a vest)
	blast_knockdown = true, -- shotgun blasts to a vest knock people down (one pellet never does)
	stay_chance = 0.5, -- a full blast: chance that they stay down. Otherwise they get up again
	fall_ms = { 5000, 9000 }, -- how long a knockdown they recover from lasts
	pellets = 8, -- pellets in a shell
	bullet_scale = 2.5, -- your_bullets in vise-lethal.ini
	vest_scale = 1.45, -- rifles: health one lost point of vest saves (from logs: 5.56 takes 98 without a vest, 24 + 50 points with one)
	bare_scale = 1.6, -- a hit without a vest, per point of armor the same hit costs (for rounds a vest mostly stops)
	blast_scale = 1.25, -- vest damage of one close pellet per point of its damage (half of your_bullets 2.5)
	blast_down_s = 300, -- how long the mod keeps them down, seconds
	log_hits = 150, -- armor hits written to vise.log each session
}

-- Muzzle energy in joules, how much of the bullet goes through a soft vest (0 = stopped, 1 = as if
-- the vest was not there), and the gun's damage per shot before multipliers (vise-caliber's numbers;
-- not used for shotguns).
local AMMO: { [string]: { number } } = {
	lr22 = { 159, 0, 11 }, -- .22 LR
	acp380 = { 275, 0, 15 }, -- .380 ACP
	sp38 = { 300, 0, 16 }, -- .38 Special
	mm9 = { 519, 0, 21 }, -- 9 mm
	carbine9 = { 675, 0, 24 }, -- 9 mm from a long barrel
	acp45 = { 564, 0, 22 }, -- .45 ACP
	mag357 = { 750, 0, 25 }, -- .357 Magnum
	fn57 = { 515, 0.80, 21 }, -- 5.7x28: the energy of the armor-piercing SS190 from a P90, made to go through soft vests
	mag44 = { 1400, 0, 34 }, -- .44 Magnum
	ae50 = { 2000, 0, 41 }, -- .50 AE
	buckshot = { 300, 0, 16.2 }, -- one 12 gauge 00 pellet; a soft vest stops it
	nato556 = { 1796, 0.80, 39 }, -- 5.56x45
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
	-- A vest loses less armor than the bullet would cost in health, so the share counts from the bare hit.
	-- Not for rifles: the game itself already takes health when they hit a vest, see check(). Pellets are counted in pellets().
	if a[2] < 0.5 and name ~= "buckshot" then
		SHARE[name] *= SETTINGS.bare_scale
	end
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
-- Shotguns: vise-caliber sets every pellet to 16.2 base damage (12 gauge, about 300 J a pellet).
for _, w in { 0xE33BF980, 0x8A47693C, 0x62315124, 0xA4C51AAE, 0x6EE185AC, 0xDD26FA33, 0xF238661C, 0x73C0E6BD,
	0x3A7F4DE1, 0xF6A49C8C, 0x2E40179C, 0x218CBD7D } do
	GUNS[w] = { "shotgun", "buckshot", 16.2 }
end

local ZERO = string.rep("\0", 16)
local SHOT_WINDOW_S = 0.6 -- armor lost this soon after you fire can be your shot
local KEEP_S = 20 -- how long someone out of your sights stays watched
local RECHECK_S = 3 -- how often someone without a vest is looked at again
local MAX_WATCHED = 24
local MIN_LOSS = 0.5 -- smaller armor changes are ignored
local RAYS = { 3, 6, 9, 12, 16, 21, 28, 38, 50 } -- meters along the crosshair
local AIM = { "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "PLAYER::GET_PLAYER_TARGET_ENTITY" }

type Person = { hp: number, took: number, took_t: number, armor: number, seen: number, aimed: number, blast: number, blast_t: number, n: number, stage: number, paid: number, bone: number }
local watched: { [string]: Person } = {}
local bare: { [string]: number } = {} -- no vest: when to look again
local downed: { [string]: { since: number, next: number, logged: boolean } } = {}
local struck: { [string]: number } = {} -- who already took a full blast, and when
local count = 0
local seed = 20261222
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

local function health_of(h: string): number
	local ok, hp = call("ENTITY::GET_ENTITY_HEALTH", "h->i32", h)
	return if ok and type(hp) == "number" then hp else 0
end

-- For the log: which vest parts are left, what the bullet hit, and who it is.
local function where(h: string, p: Person): string
	local parts = {}
	for zone = 0, 5 do
		local ok, v = call("PED::_GET_PED_ARMOUR_ON_BODY_PART", "h,i32->f32", h, zone)
		table.insert(parts, if ok and type(v) == "number" then string.format("%.0f", v) else "?")
	end
	buffer.fill(buf, 0, 0)
	local bone = if flag("PED::GET_PED_LAST_DAMAGE_BONE", "h,buf->b", h, buf) then buffer.readu32(buf, 0) else 0
	if bone == 0 then
		bone = p.bone -- Euphoria may have cleared the game's record
	end
	local ok, model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", h)
	return string.format("parts left %s, bone 0x%08X, model %s", table.concat(parts, " "), bone, if ok then tostring(model) else "?")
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
	watched[h] = { hp = health_of(h), took = 0, took_t = -99, armor = a, seen = now, aimed = if aimed then now else -99,
		blast = 0, blast_t = -99, n = 0, stage = 0, paid = 0, bone = 0 }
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

-- Adds up the pellets of one blast and returns the health this part takes. The game does not tell how
-- many pellets hit; the armor they took does, up to a point: a vest part holds 50 at most.
local function pellets(p: Person, loss: number, damage: number): number
	if now - p.blast_t > 0.15 then
		p.blast, p.stage, p.paid = 0, 0, 0
		p.blast_t = now
	end
	p.blast += loss
	-- 40 armor or more = at least two close pellets, and the vest part is nearly empty: take it as all of them
	local one = damage * SETTINGS.blast_scale
	local n = if p.blast >= math.min(40, one * 2) then SETTINGS.pellets else math.ceil(p.blast / one - 0.05)
	p.n = math.clamp(n, 1, SETTINGS.pellets)
	-- through one pellet: its damage x (penetration + the blow of its stopped energy)
	local each = damage * SETTINGS.bullet_scale * SHARE.buckshot * SETTINGS.strength
	local due = math.floor(p.n * each + 0.5) - p.paid
	p.paid += due
	return due
end

-- The script sandbox has no math.random: a small generator, stirred with every frame time.
local function chance(part: number): boolean
	seed = (seed * 48271 + 11) % 2147483647
	return seed / 2147483647 < part
end

-- A limp fall that lasts between the two times.
local function fall(h: string, min_ms: number, max_ms: number): boolean
	local req = buffer.create(128)
	buffer.writeu32(req, 0, 0x4349E22B)
	buffer.writei32(req, 4, min_ms)
	buffer.writei32(req, 8, max_ms)
	return flag("PED::_REQUEST_RAGDOLL_FOR_PED", "h,buf->b", h, req)
end

-- The game's own incapacitated state (alive, out of the fight); a limp fall covers the time until it
-- takes over, and holds them down if the game refuses it.
local function put_down(h: string): boolean
	call("PED::SET_PED_CAN_BE_INCAPACITATED", "h,b->", h, true)
	call("PED::_FORCE_AI_INCAPACITATION", "h->b", h)
	return fall(h, 10000, 12000)
end

local function keep_down()
	for h, d in downed do
		if now < d.next then
			continue
		end
		if now - d.since > SETTINGS.blast_down_s
			or not flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h)
			or flag("PED::IS_PED_DEAD_OR_DYING", "h,b->b", h, true) then
			downed[h] = nil
			continue
		end
		local out = flag("PED::IS_PED_INCAPACITATED", "h->b", h)
		if not d.logged then
			d.logged = true
			log(if out then "they are incapacitated (the game's own state)"
				else "the game did not incapacitate them: the mod holds them down")
		end
		if out then
			d.next = now + 2
		else
			put_down(h)
			d.next = now + 8
		end
	end
end

-- One pellet: they stay up. Two or more: knocked down, then they get up. A full blast (broken ribs,
-- winded): some stay down. After a full blast, the next knockdown always keeps them down; the first
-- one empties most of the vest, so the second can hardly take 40 armor again.
local function blast(h: string, p: Person)
	if not SETTINGS.blast_knockdown or p.n < 2 or p.stage == 2 or downed[h] ~= nil
		or flag("PED::IS_PED_IN_ANY_VEHICLE", "h,b,b,b->b", h, false, false, false) then
		return
	end
	local again = struck[h] ~= nil and now - struck[h] < SETTINGS.blast_down_s
	local full = p.n >= SETTINGS.pellets
	if p.stage == 1 and not full then
		return
	end
	local first = p.stage == 0
	p.stage = if full or again then 2 else 1
	if full then
		struck[h] = now
	end
	local stay = again or (full and chance(SETTINGS.stay_chance))
	local down = true
	if stay then
		down = put_down(h)
		downed[h] = { since = now, next = now + 1.5, logged = false }
	elseif first then
		down = fall(h, SETTINGS.fall_ms[1], SETTINGS.fall_ms[2])
	end
	if hits <= SETTINGS.log_hits then
		log(string.format("shotgun blast took %.0f from the vest (%s%s): %s", p.blast,
			if full then "full" else p.n .. " pellets", if again then ", hit before" else "",
			if not down then "the game refused the fall" elseif stay then "they go down for good"
			else "knocked down, they can get up"))
	end
end

-- The vest lost armor: is it your bullet, and how much of it reaches the person?
local function check(h: string, p: Person)
	local a = armor_of(h)
	local before = p.armor
	local loss = before - a
	local hp = health_of(h)
	-- what the game itself took: health and armor may not drop in the same frame
	if now - p.took_t > 0.1 then
		p.took = 0
	end
	if p.hp > hp then
		p.took += p.hp - hp
		p.took_t = now
	end
	p.armor, p.hp = a, hp
	if loss < MIN_LOSS or gun == nil or now - shot_t > SHOT_WINDOW_S then
		return
	end
	if now - p.aimed > SHOT_WINDOW_S
		and not flag("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "h,h,b,b->b", h, player, true, true) then
		return
	end
	if hp <= 0 then
		return
	end
	local shotgun = gun[2] == "buckshot"
	local extra
	if shotgun then
		extra = pellets(p, loss, gun[3])
	elseif AMMO[gun[2]][2] >= 0.5 then
		-- Rifles: a vest part takes 50 at most and the game lets the rest through. Only add what is
		-- missing, so a hit on a vest never costs more than one without it.
		if p.took > 1000 then
			return -- a headshot, or another mod changed their health
		end
		local share = math.clamp(SHARE[gun[2]] * SETTINGS.strength, 0, 1)
		-- a 5.7 costs too little to fill a vest part, so its points count like a handgun's
		local point = if gun[2] == "fn57" then SETTINGS.bare_scale else SETTINGS.vest_scale
		extra = math.max(0, math.floor(share * (p.took + loss * point) - p.took + 0.5))
	else
		extra = math.floor(loss * math.clamp(SHARE[gun[2]] * SETTINGS.strength, 0, SETTINGS.bare_scale) + 0.5)
	end
	local left = hp
	if extra > 0 then
		left = math.max(0, hp - extra)
		p.hp = left
		call("ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b->", h, left, player, false, false)
		if p.took > 0 and left > 0 then
			-- Euphoria counted this hit already: tell it that this is not another one
			local hex = string.gsub(h, ".", function(c) return string.format("%02X", string.byte(c)) end)
			pcall(vise.events.emit, "realistic_guns:vest_damage", { ped = hex, damage = extra })
		end
		hits += 1
		if hits <= SETTINGS.log_hits then
			log(string.format("%s: vest took %.0f (%.0f left), the game took %d, %d got through, health %d -> %d (%s)", gun[1],
				loss, a, p.took, extra, hp, left, where(h, p)))
		end
	end
	p.took = 0
	if left > 0 and shotgun then
		blast(h, p)
	end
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
		p.bone = if type(m.bone) == "number" then m.bone else 0
	end
end)

vise.on_tick(function(dt)
	if not SETTINGS.enabled then
		return
	end
	now += dt
	seed = (seed * 48271 + math.floor(dt * 1e7)) % 2147483647
	local ok, ped = call("PLAYER::PLAYER_PED_ID", "->h")
	if not ok or type(ped) ~= "string" or #ped ~= 16 or ped == ZERO then
		return
	end
	if ped ~= player then
		player = ped
		table.clear(watched)
		table.clear(bare)
		table.clear(downed)
		table.clear(struck)
		count, gun, next_weapon = 0, nil, 0
	end
	keep_down()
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
			-- killed by the same hit, a helmet hit for example: check() never sees it
			if gun ~= nil and now - shot_t <= SHOT_WINDOW_S and flag("ENTITY::DOES_ENTITY_EXIST", "h->b", h) then
				local loss = p.armor - armor_of(h)
				if loss >= MIN_LOSS then
					hits += 1
					if hits <= SETTINGS.log_hits then
						log(string.format("%s: killed at once, vest lost %.0f (%s)", gun[1], loss, where(h, p)))
					end
				end
			end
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
		find_near()
	end
	if next(bare) ~= nil then
		for h, t in bare do
			if now > t + 10 then bare[h] = nil end
		end
	end
end)

log(string.format("loaded 0.4.8, %s, strength %.2f", if SETTINGS.enabled then "on" else "off", SETTINGS.strength))
