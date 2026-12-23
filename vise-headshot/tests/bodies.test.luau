local T = require("vise_test")
local DEAD, SRC = "PED::IS_PED_DEAD_OR_DYING", "PED::GET_PED_SOURCE_OF_DEATH"
local AIM = "PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT"
local id = 950000
local function near(dead)
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(25000)
	id += 1
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", 0xD20C3144)
	T.fake("ENTITY::IS_ENTITY_A_PED", "b", true)
	T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 150)
	T.fake(DEAD, "b", dead)
	T.fake(AIM, "b", true)
	T.fake_out_buf(AIM, 2, "u64", id)
	T.wait(3000)
end
T.test("a body that still shows health is never counted as a new death", function()
	near(true)
	T.equal(#T.calls(SRC, "h"), 0)
end)
T.test("someone seen alive who dies is counted once", function()
	near(false)
	T.equal(#T.calls(SRC, "h"), 0)
	T.fake(DEAD, "b", true)
	T.wait(3000)
	T.equal(#T.calls(SRC, "h"), 1)
end)
