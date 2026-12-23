"""Make Agii's Euphoria 7.5.4 take its headshot, knockdown and bleeding bonuses from the caliber, not the gun type.
Also makes it work with Armor Pierce and Headshot Lethal: see the README.

    python apply.py <folder that holds agiis_euphoria.luau> [output folder]

Run it again after every Euphoria update. It changes nothing if any of the places it edits is not found exactly once.
"""
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
MAIN, LIB = "agiis_euphoria.luau", "lib/agiis_euphoria_reactions.luau"
MARK = "-- [caliber patch]"


def guns():
    """weapon hash -> (name, joules), from the armor mod, so both mods use one list."""
    s = (HERE.parent / "vise-armor" / "armor_pierce.luau").read_text(encoding="utf-8")
    joules = {k: int(j) for k, j in re.findall(r"^\t(\w+) = \{ (\d+), [\d.]+, [\d.]+ \}", s, re.M)}
    out = [(h, n, joules[c]) for h, n, c in re.findall(r'^\t\[(0x[0-9A-F]{8})\] = \{ "([^"]+)", "(\w+)" \}', s, re.M)
           if c != "buckshot"]
    assert len(out) >= 41, f"only {len(out)} guns found"
    return out


def block():
    rows = "\n".join(f"\t[{h}] = {j}, -- {n}" for h, n, j in guns())
    return f"""{MARK} muzzle energy in joules of the gun in your hand. Shotguns and unknown guns keep the Guns tab.
Wp.JOULES = {{
{rows}
}} :: {{ [number]: number }}

{MARK} the curve runs through the pistol values at 9 mm (519 J) and the rifle values at 5.56 (1796 J)
function Wp.by_caliber(j: number): (number, number, number)
	local e = j / 519
	return math.min(3, 0.8 * e ^ 0.3266), math.min(3, 0.8 * e ^ 0.2565), math.min(3, 0.9 * e ^ 0.2317)
end

{MARK} full-power rifle rounds (.308 and up) wound the "Sniper wounds" way from any gun
function Wp.big(gt: number?): boolean
	if not cfg.sn_on or gt == nil then
		return false
	end
	local j = Wp.JOULES[S.weapon]
	if j == nil then
		return gt == 5
	end
	return j >= 3000
end

"""


HEAD_OLD = '''		if raw >= K.HEADSHOT_RAW and (hit.bone == nil or hit.bone == 0) then
			hit.zone, hit.how = "head", "headshot damage"
		end
'''
HEAD_NEW = f'''		{MARK} only a headshot does this much, whatever bone the game names
		if raw >= 10000 and S.weapon_cls == "gun" and hit.gun ~= 6 and hit.zone ~= "head" then
			hit.zone, hit.how = "head", "headshot damage, the game said " .. hit.zone
			hit.bone, hit.spine = K.HEAD_BONE, false
		end
'''
GRACE_OLD = '''(if st == "watch" or t.mount then 0 elseif st == "downed" or st == "ko" then 2 else 1) and S.now >= t.grace_until then
'''
GRACE_NEW = f'''(if st == "watch" or t.mount then 0 elseif st == "downed" or st == "ko" then 2 else 1)
			{MARK} a shot that kills counts at once, also just after they got up
			and (S.now >= t.grace_until or (S.now - S.shot_t < 0.6
				and (drop >= 10000 or (t.last_hp > t.buffer and hp <= t.buffer)))) then
'''

# Headshots always kill (menu: Head survivors off), in every state, not only while standing.
HIT_OLD = """				local f = U.HIT[st]
				if f ~= nil then
"""
HIT_NEW = f"""				local f = U.HIT[st]
				{MARK} Head survivors off: a gunshot to the head kills, whatever state they are in
				if hit.zone == "head" and hit.cls == "gun" and not cfg.head_survive and st ~= "car"
					and not (hit.sn and st == "watch") then
					S.stats.headshots += 1
					W.collapse(t, 0.3, "headshot")
				elseif f ~= nil then
"""
TOUGH_OLD = """		local accepted, changed = T.try_buffer(h, mx, hp, extra)
		if changed then
			T.hold(h, true)
"""
TOUGH_NEW = f"""		local accepted, changed = T.try_buffer(h, mx, hp, extra)
		if changed and (T.again[h] or 0) < 2 then
			{MARK} their health moved at a bad moment: try again soon instead of never
			T.again[h] = (T.again[h] or 0) + 1
			T.why(h, "not watched yet: health moved while extra health was added", true)
			S.reject[h] = S.now + 2
			return
		elseif changed then
			T.hold(h, true)
"""
REVIVE_OLD = "	local head = okh and by_head == true\n"
REVIVE_NEW = f"""	{MARK} the bone counts too, so a headshot is never brought back as a body shot
	local bone = N.last_bone(h)
	local head = (okh and by_head == true) or (bone ~= nil and BONE_ZONE[bone] == "head")
	if not head and bone ~= nil and BONE_ZONE[bone] == "chest" and Wp.big(S.gun) then
		return false -- .308 and up through the chest: nobody comes back
	end
"""
# People the mod lets go kept its 100,000 hidden health: nearly impossible to kill. Take it back,
# watch them again (twice at most), and write to vise.log why they were let go.
FORGET_OLD = """	if external then
		T.hold(h, true)
		log_once("health_handoff","""
FORGET_NEW = f"""	{MARK} no leftover hidden health, and another try
	if external and reason ~= "zone" and T.take_back(t) and (T.again[h] or 0) < 2 then
		T.again[h] = (T.again[h] or 0) + 1
		T.clear_pending(h)
		S.reject[h] = S.now + 2
	elseif external then
		T.hold(h, true)
		log_once("health_handoff","""
TAKE_BACK = f"""{MARK}
T.again = {{}} :: {{ [string]: number }}
T.why_n = 0
T.why_seen = {{}} :: {{ [string]: boolean }}
function T.vest(h: string): number
	local ok, a = call("PED::_GET_PED_TOTAL_ARMOUR", "h->f32", h)
	return if ok and type(a) == "number" and a == a and a > 0 and a < 1e6 then a else 0
end
-- why someone is (not) watched, for people with a vest; once per person and reason
function T.why(h: string, msg: string, always: boolean?)
	if not cfg.log_hits or T.why_n >= 80 or T.why_seen[h .. msg] then return end
	T.why_seen[h .. msg] = true
	local a = T.vest(h)
	if a <= 0 and not always then return end
	T.why_n += 1
	log(string.format("tracking: %s (vest %.0f, health %s, max %s)", msg, a, tostring(N.health(h)), tostring(N.max_health(h))))
end
function T.take_back(t: {{ [string]: any }}): boolean
	local h = t.handle
	if not N.exists(h) or N.is_dead(h) then return false end
	local hp, mx = N.health(h), N.max_health(h)
	if not finite(hp) or not finite(mx) or hp <= 0 then return false end
	T.why(h, string.format("let go: health or maximum changed from outside (ours: max %d, own max %d, hidden %d)",
		t.owned_max, t.base_max, t.buffer), true)
	local own = t.base_max + t.extra
	local b = math.max(t.buffer, t.buf_want or 0)
	if b < 1000 or t.base_max > 1000 or hp <= math.max(1000, own) or hp > b + own + 1 then
		return hp <= own -- nothing of ours left in their health
	end
	-- below the hidden part: the last hit was already deadly
	local real = math.max(1, hp - b)
	if mx > 1000 then N.set_max_health(h, t.base_max, mx) end
	N.set_health(h, real)
	log_once("take_back", string.format("hidden health taken back from someone let go: %d -> %d", hp, real))
	return true
end

"""


# The game's list of people nearby is an address to a list, not the list itself, so Euphoria never could
# read it and mostly watched people only once you aimed at them.
NEAR_OLD = """	local lay = Scan.nb_layout
	local people
	if lay then
"""
NEAR_NEW = f"""	local lay = Scan.nb_layout
	local people = Scan.game_list() {MARK}
	if people then
		if not lay then
			lay = Scan.NB_LAYOUTS[1]
			Scan.nb_layout = lay
			log(string.format("finding people: the game's list of people nearby works (%d people)", #people))
		end
	elseif lay then
"""
GAME_LIST = f"""{MARK} the native writes the address of a list: count at +8, entry size at +16, 16-byte handles from +40
Scan.gl_bad = false
function Scan.game_list(): {{ string }}?
	local at = buffer.readu32(Scan.nb, 0) + buffer.readu32(Scan.nb, 4) * 4294967296
	local b = if at > 65536 then (vise :: any).memory.read(at, 40 + 32 * 16) else nil
	if b == nil or buffer.readu32(b, 16) ~= 16 or buffer.readu32(b, 8) > 32 then
		Scan.gl_bad = true
		return nil
	end
	local out = Scan.neighbours
	table.clear(out)
	for i = 0, buffer.readu32(b, 8) - 1 do
		local h = buffer.readstring(b, 40 + i * 16, 16)
		if h ~= ZERO_HANDLE then
			table.insert(out, h)
		end
	end
	return out
end

{MARK} Armor Pierce took this much more for a hit already counted here: not a second hit
vise.events.on("realistic_guns:vest_damage", function(p: any)
	if type(p) ~= "table" or type(p.ped) ~= "string" or type(p.damage) ~= "number" then return end
	local h = string.gsub(p.ped, "%x%x", function(x) return string.char(tonumber(x, 16) :: number) end)
	local t = S.tracked[h]
	if t and type(t.last_hp) == "number" then
		t.last_hp = math.max(1, t.last_hp - p.damage)
	end
end)

"""


# Health that trickles away without a wound (the game bleeds out people who are down, and drains health
# above someone's own maximum) was read as one hit after another: bystanders fell over and died.
TRICKLE_OLD = "\t\tlocal drop = t.last_hp - hp\n"
TRICKLE_NEW = f"""		local drop = t.last_hp - hp
		{MARK} a point or two without a bone or a punch is not a hit
		if drop > 0 and drop <= 3 and S.now - S.melee_t > 1 and (N.last_bone(h) or 0) == 0 then
			t.last_hp = hp
			drop = 0
		end
"""
# The game sets the maximum health of new people a moment late. Without health of ours in them that is no
# reason to let them go.
MAX_OLD = "\tif mx ~= t.owned_max then\n\t\treturn true\n"
MAX_NEW = f"""	if mx ~= t.owned_max and t.buffer <= 0 and t.extra <= 0 then {MARK}
		t.owned_max, t.base_max = mx, mx
		t.last_hp = math.max(t.last_hp, hp)
	elseif mx ~= t.owned_max then
		return true
"""
# Euphoria clears the game's record of who shot someone before our own scripts can read it.
TELL_OLD = "\thit.zone, hit.how = T.classify(t, hit.bone, not hit.down)\n"
TELL_NEW = TELL_OLD + f"""	if hit.player_contact and S.now - S.shot_t < 0.6 then {MARK}
		local hex = string.gsub(h, ".", function(c) return string.format("%02X", string.byte(c)) end)
		pcall(vise.events.emit, "realistic_guns:hit", {{ ped = hex, bone = hit.bone or 0 }})
	end
"""


# Headshot Lethal decides who dies of a chest or belly hit, and when. Euphoria did not know: people it had
# down got back up, fought on and then dropped dead. Now they limp, go down in time, stay down and die there.
DYING_OLD = "\t\t-- a shot through the heart\n"
DYING_NEW = f"""		{MARK} Headshot Lethal said when they go down and die
		if t.rg_dies ~= nil and not t.mount then
			local left = t.rg_dies - S.now
			if left < -2 then
				t.rg_dies = nil -- the game protects them
			elseif t.state == "downed" then
				if not t.fatal or t.end_t > t.rg_dies then
					t.fatal, t.live, t.fall_stay, t.after = true, false, false, ""
					t.end_t = t.rg_dies
				end
			elseif S.now >= t.rg_down and left > 0 and t.state ~= "ko" and t.state ~= "dying" and t.state ~= "head"
				and t.state ~= "car" then
				W.start_downed(t, "bleed", nil, true, true, left)
				t.end_t = t.rg_dies
			end
		end
""" + DYING_OLD
DYING_EVENT_OLD = "function Scan.nearby(): boolean\n"
DYING_EVENT_NEW = f"""{MARK} Headshot Lethal: a hit that will kill them, and when
vise.events.on("realistic_guns:dying", function(p: any)
	if type(p) ~= "table" or type(p.ped) ~= "string" or type(p.down) ~= "number" or type(p.dies) ~= "number" then return end
	local h = string.gsub(p.ped, "%x%x", function(x) return string.char(tonumber(x, 16) :: number) end)
	local t = S.tracked[h]
	if t == nil then return end
	t.rg_dies = S.now + math.max(0.1, p.dies)
	t.rg_down = S.now + math.max(1.0, p.down)
	if cfg.wounded_walk and t.state == "watch" then
		t.limp = 1.0
		N.injured_walk(h, true, 1.0)
	end
end)

""" + DYING_EVENT_OLD


def edits():
    old_ret = ('\treturn { head = cfg[k .. "_head"], body = cfg[k .. "_body"], '
               'down = cfg[k .. "_down"], bleed = cfg[k .. "_bleed"] }\n')
    head = "-- head: how deadly a headshot is, body: damage, down: knockdown, bleed: bleeding (1 = normal)\n"
    return {
        MAIN: [
            (head, block() + head),
            (old_ret, "\tlocal j = Wp.JOULES[S.weapon]\n\tif j ~= nil then\n"
                      "\t\tlocal head, down, bleed = Wp.by_caliber(j)\n"
                      '\t\treturn { head = head, body = cfg[k .. "_body"], down = down, bleed = bleed }\n\tend\n' + old_ret),
            ("local sn = cfg.sn_on and S.gun == 5 -- a sniper", "local sn = Wp.big(S.gun) -- a sniper"),
            ("hit.sn = cfg.sn_on and hit.gun == 5 --", "hit.sn = Wp.big(hit.gun) --"),
            # headshots the game puts on another body part (seen: 66586 damage logged as "chest", and they lived)
            (HEAD_OLD, HEAD_NEW),
            (REVIVE_OLD, REVIVE_NEW),
            (NEAR_OLD, NEAR_NEW),
            (MAX_OLD, MAX_NEW),
            (TELL_OLD, TELL_NEW),
            (DYING_EVENT_OLD, DYING_EVENT_NEW),
            ("function Scan.nearby(): boolean\n", GAME_LIST + "function Scan.nearby(): boolean\n"),
            ("\tif Scan.nb_layout == nil and S.count < 2 then\n", f"\tif Scan.nb_layout == nil and S.count < 2 and Scan.gl_bad then {MARK}\n"),
            (TOUGH_OLD, TOUGH_NEW),
            (FORGET_OLD, FORGET_NEW),
            ("function T.forget(t: { [string]: any }, restore: boolean, reason: string?)\n",
             TAKE_BACK + "function T.forget(t: { [string]: any }, restore: boolean, reason: string?)\n"),
            ("\tif not cfg.enabled or h == S.player or T.holds[h] or T.cleanup[h] or S.corpse_set[h] then return end\n",
             "\tif cfg.enabled and T.holds[h] then T.why(h, \"not watched: given up on earlier\") end\n"
             "\tif not cfg.enabled or h == S.player or T.holds[h] or T.cleanup[h] or S.corpse_set[h] then return end\n"),
            ("\tif C.blocked(h) then\n\t\tif existing then T.forget(existing, true, \"zone\") end\n",
             "\tif C.blocked(h) then\n\t\tT.why(h, \"not watched: in a protected area\")\n\t\tif existing then T.forget(existing, true, \"zone\") end\n"),
            ("\tif not ok_h or human ~= true then\n", "\tif not ok_h or human ~= true then\n\t\tT.why(h, \"not watched: not a human\")\n"),
            ("\tif ok_v and in_veh == true then\n\t\tS.reject[h] = S.now + 3\n",
             "\tif ok_v and in_veh == true then\n\t\tT.why(h, \"not watched yet: in a vehicle\")\n\t\tS.reject[h] = S.now + 3\n"),
            ("\t-- fresh damage records, so the first hit we read is really new\n",
             "\tT.why(h, \"watched from now on\")\n\t-- fresh damage records, so the first hit we read is really new\n"),
        ],
        LIB: [
            ("local sn = cfg.sn_on and S.gun == 5 and S.now", "local sn = Wp.big(S.gun) and S.now"),
            # shots in the moment after someone gets up were ignored, deadly ones too
            (TRICKLE_OLD, TRICKLE_NEW),
            (DYING_OLD, DYING_NEW),
            (GRACE_OLD, GRACE_NEW),
            (HIT_OLD, HIT_NEW),
        ],
    }


def main():
    src = pathlib.Path(sys.argv[1])
    dst = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else src
    done = {}
    for name, pairs in edits().items():
        s = (src / name).read_bytes().decode("utf-8")
        crlf = "\r\n" in s
        s = s.replace("\r\n", "\n")
        if MARK in s:
            sys.exit(f"{name}: already patched")
        for old, new in pairs:
            if s.count(old) != 1:
                sys.exit(f"{name}: expected once, found {s.count(old)} times: {old.strip()[:80]}")
            s = s.replace(old, new)
        done[name] = (s.replace("\n", "\r\n") if crlf else s).encode("utf-8")
    for name, data in done.items():
        (dst / name).parent.mkdir(parents=True, exist_ok=True)
        (dst / name).write_bytes(data)
    print("patched", ", ".join(done))


main()
