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
rate(".22 to the chest", 0.10, { gun = LR, from = 150, to = 128 })
rate("9 mm to the chest", 0.20, { gun = MM9, from = 150, to = 108 })
rate(".45 to the chest", 0.35, { gun = P45, from = 150, to = 106 })
rate(".50 AE to the chest", 0.50, { gun = AE, from = 150, to = 68 })
rate("5.56 to the chest", 0.75, { gun = NATO, from = 150, to = 72 })
rate("5.56 through a vest, with the vest mod's share: one roll", 0.75, { gun = NATO, from = 150, to = 103, armor = 83, extra = 25 })
rate("12 gauge, 3 pellets", 0.49, { gun = SG, from = 150, to = 54 })
rate("9 mm on someone Euphoria handles: only the rest", 0.11, { gun = MM9, from = 100150, to = 100116 })
rate(".22 on someone Euphoria handles: nothing extra", 0, { gun = LR, from = 100150, to = 100132 }, 60)
rate(".45 stopped by a vest", 0, { gun = P45, from = 150, to = 130, armor = 83 }, 60)
rate(".45 stopped by a vest, health falls late", 0, { gun = P45, from = 150, to = 130, armor = 83, late = true }, 60)
rate(".45 graze", 0, { gun = P45, from = 150, to = 141 }, 60)
rate("story person", 0, { gun = NATO, from = 150, to = 72, mission = true }, 60)
rate(".308 to the chest still always kills", 1, { gun = 0xD20C3144, from = 150, to = 79, armor = 83, extra = 20 }, 60)
