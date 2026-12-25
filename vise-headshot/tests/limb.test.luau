-- Arm and leg hits cost 60%, can open an artery; neck hits count like the chest; survivors limp and may back off.
local T = require("vise_test")
local AIM, HEALTH, SET = "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "ENTITY::GET_ENTITY_HEALTH", "ENTITY::SET_ENTITY_HEALTH"
local LIMP, PACE = "PED::_FAKE_SET_PED_LOCO_INJURED", "PED::SET_PED_MAX_MOVE_BLEND_RATIO"
local GO, FIGHT, FALL = "TASK::TASK_GO_TO_COORD_ANY_MEANS", "TASK::TASK_COMBAT_PED", "PED::_REQUEST_RAGDOLL_FOR_PED"
local GO_SIG, FIGHT_SIG = "h,v3,f32,h,b,u32,f32", "h,h,u32,i32,i32,i32"
local MM9, R556, THIGH, ARM, CHEST, NECK = 0x9FCAD864, 0x298D4E30, 0x3314F242, 0x3363E579, 0xFA0CC6E4, 0x5F057D66
local id = 700000
local function shoot(gun, bone, from, to, o)
	o = o or {}
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(25000)
	id += 1
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", gun)
	T.fake(AIM, "b", true)
	T.fake_out_buf(AIM, 2, "u64", id)
	T.fake("ENTITY::IS_ENTITY_A_PED", "b", true)
	T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
	T.fake("PED::IS_PED_HUMAN", "b", o.animal ~= true)
	T.fake("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "b", o.story == true)
	T.fake("PED::IS_PED_IN_COMBAT", "b", o.fights == true)
	T.fake("PED::IS_PED_INCAPACITATED", "b", o.out == true)
	T.fake("PED::IS_PED_FLEEING", "b", o.flees == true)
	T.fake("ENTITY::GET_ENTITY_MAX_HEALTH", "i32", 150)
	T.fake(FALL, "b", true)
	T.fake("PED::GET_PED_LAST_DAMAGE_BONE", "b", true)
	T.fake_out_buf("PED::GET_PED_LAST_DAMAGE_BONE", 3, "u32", bone)
	T.fake(HEALTH, "i32", from)
	if o.vest then T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 50) end
	T.wait(700)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(40)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake(HEALTH, "i32", to)
	if o.vest then T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 20) end
	T.wait(o.wait or 1200)
end
local function sets(v)
	local n = 0
	for _, c in T.calls(SET, "h,i32,h,b,b") do if c[2] == v then n += 1 end end
	return n
end
T.test("9 mm to the arm: 32 health instead of 53", function()
	shoot(MM9, ARM, 150, 97) T.equal(sets(118), 1)
end)
T.test("5.56 to the thigh: 59 instead of 98", function()
	shoot(R556, THIGH, 150, 52) T.equal(sets(91), 1)
end)
T.test("chest hits are not softened", function()
	shoot(MM9, CHEST, 150, 97) T.equal(sets(118), 0)
end)
T.test("someone who is down gets no health back", function()
	shoot(MM9, ARM, 150, 97, { out = true }) T.equal(sets(118), 0)
end)
T.test("story people are left alone", function()
	shoot(MM9, ARM, 150, 97, { story = true, fights = true })
	T.equal(sets(118), 0) T.equal(#T.calls(LIMP, "h,b,f32"), 0) T.equal(#T.calls(GO, GO_SIG), 0)
end)
T.test("a hit that a vest took changes nothing", function()
	shoot(MM9, ARM, 150, 140, { vest = true, fights = true })
	T.equal(#T.calls(LIMP, "h,b,f32"), 0) T.equal(#T.calls(GO, GO_SIG), 0)
end)
T.test("a leg wound limps harder than an arm wound", function()
	shoot(MM9, THIGH, 150, 97) local c = T.calls(PACE, "h,f32") T.truthy(#c > 0 and math.abs(c[1][2] - 1.2) < 0.01)
	shoot(MM9, ARM, 150, 97) c = T.calls(PACE, "h,f32") T.truthy(#c > 0 and math.abs(c[1][2] - 2.1) < 0.01)
end)
T.test("animals do not limp or back off", function()
	shoot(MM9, THIGH, 150, 97, { animal = true, fights = true }) T.equal(#T.calls(LIMP, "h,b,f32"), 0) T.equal(#T.calls(GO, GO_SIG), 0)
end)
T.test("about 65% of wounded fighters back off, and they fight again after it", function()
	local back, again = 0, 0
	for _ = 1, 60 do
		shoot(MM9, ARM, 150, 97, { fights = true, wait = 16000 })
		if #T.calls(GO, GO_SIG) > 0 then
			back += 1
			if #T.calls(FIGHT, FIGHT_SIG) > 0 then again += 1 end
		end
	end
	T.truthy(back >= 28 and back <= 50) T.truthy(again >= back - 3)
end)
T.test("badly hurt fighters always back off", function()
	for _ = 1, 12 do shoot(MM9, CHEST, 95, 42, { fights = true }) T.truthy(#T.calls(GO, GO_SIG) > 0) end
end)
T.test("bystanders who run by themselves are not steered; those who just stand there are sent away", function()
	shoot(MM9, ARM, 150, 97, { flees = true, wait = 5000 }) T.equal(#T.calls(GO, GO_SIG), 0)
	shoot(MM9, ARM, 150, 97, { wait = 5000 }) T.truthy(#T.calls(GO, GO_SIG) > 0)
end)
T.test("buckshot without a vest: 40 health a pellet, 24 to a leg, nothing extra through a vest", function()
	local SG = 0x62315124
	shoot(SG, CHEST, 150, 137) T.equal(sets(111), 1) T.equal(#T.calls(SET, "h,i32,h,b,b"), 1)
	shoot(SG, THIGH, 150, 137) T.equal(sets(127), 1)
	shoot(SG, CHEST, 150, 42) T.truthy(sets(0) > 0)
	shoot(SG, CHEST, 150, 137, { vest = true }) T.equal(#T.calls(SET, "h,i32,h,b,b"), 0)
end)
