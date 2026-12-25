local T = require("vise_test")
local HP, SIG = "ENTITY::SET_ENTITY_HEALTH", "h,i32,h,b,b"
local AIM, ARMOR, HEALTH = "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "PED::_GET_PED_TOTAL_ARMOUR", "ENTITY::GET_ENTITY_HEALTH"
local CHEST = 0xFA0CC6E4
local first = 100
-- Shoots n people once each and returns the share that dies.
local function share(o, n)
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(25000)
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", o.gun)
	T.fake(AIM, "b", true)
	T.fake("ENTITY::IS_ENTITY_A_PED", "b", true)
	T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	T.fake("PED::GET_PED_LAST_DAMAGE_BONE", "b", true)
	T.fake_out_buf("PED::GET_PED_LAST_DAMAGE_BONE", 3, "u32", o.bone or CHEST)
	T.fake("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "b", o.mission == true)
	first += 1000
	local seen, dead = {}, 0
	local function count() -- the simulator keeps only the last 64 calls
		for _, c in T.calls(HP, SIG) do
			T.equal(c[2], 0)
			if not seen[c[1]] then
				seen[c[1]] = true
				dead += 1
			end
		end
	end
	for i = 1, n do
		T.fake(HEALTH, "i32", o.from)
		T.fake(ARMOR, "f32", o.armor or 0)
		T.fake_out_buf(AIM, 2, "u64", first + i)
		T.wait(700)
		T.fake("PED::IS_PED_SHOOTING", "b", true)
		T.wait(40)
		T.fake("PED::IS_PED_SHOOTING", "b", false)
		if o.armor then T.fake(ARMOR, "f32", o.armor - 20) end
		if o.late then T.wait(40) end
		T.fake(HEALTH, "i32", o.to)
		T.wait(40)
		if o.extra then T.fake(HEALTH, "i32", o.to - o.extra) end
		T.wait(160)
		count()
	end
	for _ = 1, 92 do
		T.wait(1000)
		count()
	end
	return dead / n
end
local function rate(name, want, o, n)
	T.test(name, function()
		local got = share(o, n or 160)
		vise.log(string.format("%s: %.0f%%, want %.0f%%", name, got * 100, want * 100))
		T.near(got, want, if want == 0 or want == 1 then 0.001 else 0.12)
	end)
end
local MM9, P45, AE, NATO, SG, LR = 0x5875B5DC, 0x63701876, 0x7F0243FE, 0x298D4E30, 0xE33BF980, 0x5694B416
local FRONT, LOWER = 0xEBAC0423, 0x12908A23 -- what the game names when a vest is hit
rate(".308 on a vest always kills", 1, { gun = 0xD20C3144, from = 150, to = 79, armor = 83, extra = 20, bone = FRONT }, 60)
rate("5.56 on a vest", 0.75, { gun = NATO, from = 150, to = 126, armor = 83, extra = 27, bone = FRONT })
rate(".308 low on a vest", 0.5, { gun = 0xD20C3144, from = 150, to = 79, armor = 83, extra = 20, bone = LOWER })
rate("unknown part, no vest", 0, { gun = 0xD20C3144, from = 150, to = 79, bone = 0x11111111 }, 60)
rate("vest part that is used up: a chest hit", 1, { gun = 0xD20C3144, from = 150, to = 79, bone = FRONT }, 60)
rate(".45 on a vest", 0, { gun = P45, from = 150, to = 139, armor = 83, extra = 6, bone = FRONT }, 60)
rate("5.7 mm on a vest", 0.2, { gun = 0x78F78BAD, from = 150, to = 106, armor = 83, bone = FRONT })
