-- A shotgun blast that a vest caught only part of: the pellets that missed it do full damage.
local T = require("vise_test")
local AIM, HEALTH, SET = "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "ENTITY::GET_ENTITY_HEALTH", "ENTITY::SET_ENTITY_HEALTH"
local BONE, ARMOR = "PED::GET_PED_LAST_DAMAGE_BONE", "PED::_GET_PED_TOTAL_ARMOUR"
local SHOTGUN, MM9, ARM, CHEST = 0xE33BF980, 0x9FCAD864, 0x3363E579, 0xFA0CC6E4
local id = 800000
local function shoot(gun, bone, to, armor)
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(25000)
	id += 1
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", gun)
	T.fake(AIM, "b", true) T.fake_out_buf(AIM, 2, "u64", id)
	for _, n in { "ENTITY::IS_ENTITY_A_PED", "ENTITY::DOES_ENTITY_EXIST", "PED::IS_PED_HUMAN", BONE } do T.fake(n, "b", true) end
	T.fake("ENTITY::GET_ENTITY_MAX_HEALTH", "i32", 150)
	T.fake_out_buf(BONE, 3, "u32", bone)
	T.fake(HEALTH, "i32", 150) T.fake(ARMOR, "f32", 50)
	T.wait(700)
	T.fake("PED::IS_PED_SHOOTING", "b", true) T.wait(40) T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake(HEALTH, "i32", to) T.fake(ARMOR, "f32", armor)
	T.wait(200)
	T.equal(#T.calls(SET, "h,i32"), 0, "waits for the vest mod")
	T.wait(1000)
	local c = T.calls(SET, "h,i32")
	return #c, if c[1] then c[1][2] else nil
end
T.test("grazed vest, arm: the pellets that missed cost 24 each", function()
	local n, hp = shoot(SHOTGUN, ARM, 97, 45) T.equal(n, 1) T.equal(hp, 55)
end)
T.test("grazed vest, bare body: 40 each, that kills", function()
	local n, hp = shoot(SHOTGUN, CHEST, 97, 45) T.equal(hp, 0) assert(n >= 1)
end)
T.test("the vest took the blast: nothing extra", function()
	T.equal((shoot(SHOTGUN, ARM, 69, 10)), 0)
end)
T.test("a 9 mm that a vest stopped: nothing extra", function()
	T.equal((shoot(MM9, ARM, 135, 17)), 0)
end)
