local T = require("vise_test")
local HP = "ENTITY::SET_ENTITY_HEALTH"
local SIG = "h,i32,h,b,b"
local function setup(weapon, armor)
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(4000) -- nobody exists: the script forgets the last test's person
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", weapon)
	T.fake("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "b", true)
	T.fake_out_buf("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", 2, "u64", 7) -- 16-byte handle, the rest stays zero
	T.fake("ENTITY::IS_ENTITY_A_PED", "b", true)
	T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 200)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", armor)
	T.wait(400)
end
local function shoot(armor, health)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(60)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", armor)
	if health then T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", health) end
	T.wait(100)
end
T.test("5.56 mostly goes through", function()
	setup(0x298D4E30, 200)
	shoot(100)
	local c = T.calls(HP, SIG)
	T.equal(#c, 1)
	T.equal(c[1][1], 7)
	T.equal(c[1][2], 76) -- 0.855 x 1.45 x 100
	T.equal(c[1][3], 1)
end)
T.test(".45 is mostly stopped, second hit counts too", function()
	setup(0x63701876, 90)
	shoot(50)
	shoot(10)
	local c = T.calls(HP, SIG)
	T.equal(#c, 2)
	T.equal(c[1][2], 190)
end)
T.test("one close hit: .45 lets 7 through, .50 lets 23, .38 Special 4", function()
	for _, r in { { 0x63701876, 27, 7 }, { 0x29EB8AE0, 50, 23 }, { 0xB0942FB7, 20, 4 } } do
		setup(r[1], 60)
		shoot(60 - r[2])
		local c = T.calls(HP, SIG)
		T.equal(#c, 1)
		T.equal(c[1][2], 200 - r[3])
	end
end)
T.test("armor lost without you firing does nothing", function()
	setup(0x298D4E30, 95)
	T.wait(1000)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 20)
	T.wait(200)
	T.equal(#T.calls(HP, SIG), 0)
end)
T.test("no vest: never touched", function()
	setup(0x298D4E30, 0)
	T.wait(4000)
	shoot(0)
	T.equal(#T.calls(HP, SIG), 0)
end)
T.test("unlisted weapon: never touched", function()
	setup(0x12345678, 100)
	shoot(20)
	T.equal(#T.calls(HP, SIG), 0)
end)
T.test("health never goes below zero", function()
	setup(0xF6F083A9, 400)
	shoot(100)
	T.equal(T.calls(HP, SIG)[1][2], 0)
end)
T.test("someone else you did not aim at or damage", function()
	setup(0x298D4E30, 100)
	T.fake("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "b", false)
	T.wait(1000)
	shoot(30)
	T.equal(#T.calls(HP, SIG), 0)
	T.fake("ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY", "b", true)
	shoot(10)
	T.equal(#T.calls(HP, SIG), 1)
end)
local RAG = "PED::_REQUEST_RAGDOLL_FOR_PED"
T.test("a full shotgun blast hurts and floors them once", function()
	setup(0xA4C51AAE, 300)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(30)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	for _, a in { 250, 200, 150, 100 } do
		T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", a)
		T.wait(30)
	end
	T.wait(100)
	local paid = 0
	for _, c in T.calls(HP, SIG) do
		paid += 200 - c[2]
	end
	T.equal(paid, 36) -- four vest parts used up: never more than the 8 pellets of a shell
	T.equal(#T.calls(RAG, "h,buf"), 1)
end)
T.test("one stray pellet does not floor them", function()
	setup(0xA4C51AAE, 300)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	shoot(295)
	T.equal(#T.calls(HP, SIG), 1)
	T.equal(T.calls(HP, SIG)[1][2], 199) -- far away, a pellet has little left
	T.equal(#T.calls(RAG, "h,buf"), 0)
end)
T.test("a pistol never floors them", function()
	setup(0x63701876, 100)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	shoot(10)
	T.equal(#T.calls(RAG, "h,buf"), 0)
end)
T.test("pellets of one blast add up, a second blast keeps them down", function()
	setup(0xA4C51AAE, 83)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(30)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 75)
	T.wait(40)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 33)
	T.wait(100)
	local c = T.calls(HP, SIG)
	T.equal(#c, 2)
	T.equal(c[1][2], 198)
	T.equal(c[2][2], 191) -- 50 armor = two or three pellets, 11 health in all
	T.wait(1000)
	shoot(0)
	c = T.calls(HP, SIG)
	T.equal(#c, 3)
	T.equal(c[3][2], 193) -- 33 armor
end)
local FORCE = "PED::_FORCE_AI_INCAPACITATION"
local nobody = 100
-- A new person takes one blast (cost: health the game takes). Returns whether they stay down.
local function blast_someone(from, to, cost)
	nobody += 1
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(9000) -- nobody exists: the script lets go of the people it held down
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.fake("WEAPON::GET_SELECTED_PED_WEAPON", "u32", 0x62315124)
	T.fake("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "b", true)
	T.fake_out_buf("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", 2, "u64", nobody)
	T.fake("ENTITY::IS_ENTITY_A_PED", "b", true)
	T.fake("ENTITY::DOES_ENTITY_EXIST", "b", true)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 200)
	T.fake("PED::_REQUEST_RAGDOLL_FOR_PED", "b", true)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", from)
	T.wait(300)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(60)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", to)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 200 - (cost or 0))
	T.wait(250)
	return #T.calls(FORCE, "h") > 0
end
local function someone_who(stays)
	for _ = 1, 40 do
		if blast_someone(83, 33, 70) == stays then return end
	end
	error("nobody in 40 people")
end
T.test("one weakened or one close pellet: they stay up", function()
	blast_someone(83, 69)
	T.equal(T.calls(HP, SIG)[1][2], 197)
	T.equal(#T.calls(RAG, "h,buf"), 0)
	blast_someone(83, 62.75) -- exactly one close pellet
	T.equal(T.calls(HP, SIG)[1][2], 195)
	T.equal(#T.calls(RAG, "h,buf"), 0)
end)
T.test("fewer than five pellets: they stay up", function()
	for _, c in { { 53, 0 }, { 43, 0 }, { 33, 0 }, { 33, 27 }, { 58, 29 } } do -- { vest left, health the game took }
		T.equal(blast_someone(83, c[1], c[2]), false)
		T.equal(#T.calls(RAG, "h,buf"), 0)
	end
end)
T.test("five or six pellets: always a knockdown they recover from", function()
	for i = 1, 12 do
		T.equal(blast_someone(83, 33, if i > 6 then 45 else 35), false)
		T.equal(#T.calls(RAG, "h,buf"), 1)
	end
	T.wait(12000)
	T.equal(#T.calls(RAG, "h,buf"), 1)
	T.equal(#T.calls(FORCE, "h"), 0)
end)
T.test("a full blast keeps about half of them down", function()
	local stayed = 0
	for _ = 1, 100 do
		if blast_someone(83, 33, 70) then stayed += 1 end
		T.equal(T.calls(HP, SIG)[1][2], 119)
		T.equal(#T.calls(RAG, "h,buf"), 1)
	end
	vise.log("stayed down: " .. stayed .. " of 100")
	T.equal(stayed >= 35 and stayed <= 65, true)
end)
T.test("they got up: the second blast keeps them down", function()
	someone_who(false)
	T.wait(12000)
	T.equal(#T.calls(RAG, "h,buf"), 1)
	T.equal(#T.calls(FORCE, "h"), 0)
	shoot(3, 70) -- 30 armor and 60 health: about six pellets
	T.wait(200) -- the script judges a blast 0.15 s after it lands
	T.equal(#T.calls(FORCE, "h"), 1)
end)
T.test("the game's own incapacitated state is left alone", function()
	someone_who(true)
	T.fake("PED::IS_PED_INCAPACITATED", "b", true)
	T.wait(20000)
	T.equal(#T.calls(FORCE, "h"), 1)
	T.equal(#T.calls(RAG, "h,buf"), 1)
end)
T.test("if the game refuses, the mod keeps them down until they die", function()
	someone_who(true)
	T.wait(18500)
	T.equal(#T.calls(RAG, "h,buf"), 4)
	T.fake("PED::IS_PED_DEAD_OR_DYING", "b", true)
	T.wait(20000)
	T.equal(#T.calls(RAG, "h,buf"), 4)
end)
T.test("a graze never keeps them down", function()
	T.equal(blast_someone(83, 76), false)
	T.wait(3000)
	T.equal(#T.calls(FORCE, "h"), 0)
end)

-- the game already takes health when a rifle hits a vest: { gun, armor lost, taken by the game, added }
T.test("rifles: only what is missing, never more than without a vest", function()
	for _, r in { { 0x298D4E30, 50, 24, 59 }, { 0xD20C3144, 50, 71, 64 }, { 0xD20C3144, 50, 47, 65 }, { 0xF6F083A9, 50, 210, 73 } } do
		setup(r[1], 60)
		T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 500)
		T.wait(100)
		T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 500 - r[3])
		shoot(60 - r[2])
		local c = T.calls(HP, SIG)
		local added = if #c == 0 then 0 else 500 - r[3] - c[1][2]
		T.equal(added, r[4])
		T.equal(added + r[3] <= r[3] + 1.45 * r[2] + 0.5, true)
	end
end)
T.test("rifle headshot: left to the headshot rules", function()
	setup(0x298D4E30, 60)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 100150)
	T.wait(100)
	T.fake("ENTITY::GET_ENTITY_HEALTH", "i32", 33000)
	shoot(30)
	T.equal(#T.calls(HP, SIG), 0)
end)
-- log only: a hit that kills at once is logged with the part, bone and model
T.test("killed at once: no damage added, nothing looked up for the log while it is off", function()
	local MODEL = "ENTITY::GET_ENTITY_MODEL"
	setup(0x298D4E30, 83)
	T.equal(#T.calls(MODEL, "h"), 0)
	T.fake("PED::IS_PED_SHOOTING", "b", true)
	T.wait(60)
	T.fake("PED::IS_PED_SHOOTING", "b", false)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 50)
	T.fake("PED::IS_PED_DEAD_OR_DYING", "b", true)
	T.wait(100)
	T.equal(#T.calls(MODEL, "h"), 0) -- 1 with log_hits on
	T.equal(#T.calls(HP, SIG), 0)
end)
T.test("5.7 mm mostly goes through", function()
	setup(0x78F78BAD, 83)
	shoot(50)
	local c = T.calls(HP, SIG)
	T.equal(#c, 1)
	T.equal(c[1][2], 156) -- 0.83 x 1.6 x 33 = 44
end)
-- vest wear: the game empties the part a handgun bullet hits, the script puts it back until the 6th hit
local PART, REFILL = "PED::_GET_PED_ARMOUR_ON_BODY_PART", "PED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART"
local function refills()
	return #T.calls(REFILL, "h,f32,i32,b")
end
-- a new person, a full vest (33 + 50) the game has not named the parts of yet
local function vest_on(weapon)
	nobody += 1
	T.reset()
	T.fake("PLAYER::PLAYER_PED_ID", "h", 1)
	T.wait(4000)
	setup(weapon, 83)
	T.fake_out_buf("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", 2, "u64", nobody)
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 83)
	T.fake(PART, "f32", -1)
	T.wait(500)
end
local function hit_vest()
	T.fake(PART, "f32", 0)
	shoot(0)
	T.wait(60)
	local n = refills()
	T.fake("PED::_GET_PED_TOTAL_ARMOUR", "f32", 83) -- the game took the refill
	T.wait(700)
	return n
end
T.test("a vest stops six 9 mm hits, each does the same damage", function()
	vest_on(0x9FCAD864)
	for i = 1, 5 do
		T.equal(hit_vest(), 2 * i) -- both parts were hit in this test
	end
	T.equal(hit_vest(), 10) -- used up: not put back
	local c = T.calls(HP, SIG)
	T.equal(#c, 6)
	for i = 2, 6 do T.equal(c[i][2], c[1][2]) end
end)
T.test("rifles and shotguns wear a vest as the game does it", function()
	for _, w in { 0x298D4E30, 0x62315124, 0x78F78BAD } do
		vest_on(w)
		T.equal(hit_vest(), 0)
	end
end)
T.test("parts that do not add up are left alone", function()
	vest_on(0x9FCAD864)
	T.fake(PART, "f32", 20)
	shoot(0)
	T.wait(300)
	T.equal(refills(), 0)
end)
T.test("last: the game refuses the refill, the script stops trying", function()
	vest_on(0x9FCAD864)
	T.fake(PART, "f32", 0)
	shoot(0)
	T.wait(1500)
	T.equal(refills(), 2)
	vest_on(0x9FCAD864)
	T.equal(hit_vest(), 0)
end)
