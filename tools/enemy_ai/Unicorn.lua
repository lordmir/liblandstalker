-- ai_api: 11
-- $ROUTINE: the AI of a unicorn (code/gamelogic/ai/enemies/unicorn1.asm, SPR_UNICORN1's Unicorn1;
-- unicorn2.asm, Unicorn2; unicorn3.asm, Unicorn3: the same code, each with its own values). The
-- canonical body (liblandstalker's): its values are $ROUTINE.yaml's, P. A duellist: it waits until
-- the player enters its detection box, then chases; each chase tick it tries three moves in turn: a
-- confrontation from the ring (in the outer box, not the inner one, the two facing each other
-- head-on: random(odds) at most charge_max charges, else a stare-down), a dodge of the player's swing
-- (walking backwards, still facing them) or, unswung, an advance, then a thrust at point-blank range.
-- Its walk-backwards flag (CombatFlags' CF_WALK_BACKWARDS) holds only while a dodge sets it each
-- tick. The state codes ($10, $20 to $24), the facing masks and the swing mask ($07 of the player's
-- PrevAction's high byte) are the code's, not values.
local P = ...

-- The two facing each other head-on (RotationAndSize & DIR_MASK, one's flipped: DIR_FLIP)
local FLIP = {NE = "SW", SE = "NW", SW = "NE", NW = "SE"}
local function head_on(e)
    return FLIP[e.facing] == player.facing
end

-- EnemyAI_$ROUTINE (the B routine, an attack's end, a stare-down broken): the chase script loaded,
-- the chase state ($10), the hurt and walk-backwards flags cleared; no tick
local function reset(e)
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
    e.walk_backwards = false
end

-- _startCharge (state $21): the charge's script runs it; contact does the damage
local function start_charge(e)
    e.ai_state = 0x21
    e:load_behaviour(P.charge.behaviour)
end

-- _tryConfront: true when taken. Not head-on in the ring, it re-aims (reset) and goes on to the
-- next move.
local function try_confront(e, x, y)
    local c = P.confront
    if not e:player_in_range(x, y, c.outer.ahead, c.outer.behind, c.outer.side) then return false end
    if e:player_in_range(x, y, c.inner.ahead, c.inner.behind, c.inner.side) then return false end
    if not head_on(e) then
        reset(e)
        return false
    end
    if ai.random(c.odds) <= c.charge_max then
        start_charge(e)
        return true
    end
    e.ai_state = 0x20
    e:load_behaviour(c.stare_behaviour)
    return true
end

-- _tryDodge: head-on in its box, the player unswung (their PrevAction's high byte & $07) advances
-- (state $23); swinging, random(odds) at most max_roll dodges (state $22, walking backwards)
local function try_dodge(e, x, y)
    local d = P.dodge
    if not e:player_in_range(x, y, d.box.ahead, d.box.behind, d.box.side) then return false end
    if not head_on(e) then return false end
    if (player.previous_action >> 8) & 0x07 == 0 then
        e.ai_state = 0x23
        e:load_behaviour(d.advance_behaviour)
        return true
    end
    if ai.random(d.odds) > d.max_roll then return false end
    e.walk_backwards = true
    e.ai_state = 0x22
    e:load_behaviour(d.behaviour)
    return true
end

-- _tryThrust: the point-blank thrust (state $24)
local function try_thrust(e, x, y)
    local t = P.thrust
    if not e:player_in_range(x, y, t.box.ahead, t.box.behind, t.box.side) then return false end
    e.ai_state = 0x24
    e:load_behaviour(t.behaviour)
    return true
end

-- The stare-down (state $20): held while the player stays in the ring head-on (else reset); its count
-- (AnimPhase) steps, and each time its low four bits come round to 0, random(odds) below charge_below
-- charges; else the threat pose for the count's bit 4 (pose, or the pose after it)
local function stare_down(e)
    local s = P.stare
    local x, y = e.centre_x, e.centre_y
    if not e:player_in_range(x, y, s.outer.ahead, s.outer.behind, s.outer.side) then return reset(e) end
    if e:player_in_range(x, y, s.inner.ahead, s.inner.behind, s.inner.side) then return reset(e) end
    if not head_on(e) then return reset(e) end
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase & 0x0F == 0 and ai.random(s.odds) < s.charge_below then
        return start_charge(e)
    end
    e.action = (((phase & 0x10) << 4) + s.pose) & 0xFFFF
end

-- The thrust (states $23 and $24): the hit box live from the first tick with the thrust pose, until
-- the count (not cleared as it starts: a leftover count cuts it short) reaches stop_at; the advance's
-- script keeps it moving
local function thrust(e)
    local t = P.thrust
    local phase = (e.anim_phase + t.step) & 0xFF
    e.anim_phase = phase
    e:try_hit_player(t.hit_box.reach, t.hit_box.behind, t.hit_box.side)
    e.action = t.action
    if phase >= t.stop_at then return reset(e) end
    e:on_tick()
end

-- EnemyAI_$ROUTINE_A, each tick
local function tick(e)
    e.walk_backwards = false
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        e:on_tick()
        if e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side) then
            reset(e)
        end
    elseif state == 0x10 then
        if player.hurt_timer ~= 0 then
            e:load_behaviour(P.chase.hurt_behaviour)
            e:on_tick()
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_confront(e, x, y) or try_dodge(e, x, y) or try_thrust(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            stare_down(e)
        elseif sub == 1 then
            e:on_tick()
        elseif sub == 2 then
            -- The dodge: its walk-backwards flag set again (the tick's start cleared it)
            e.walk_backwards = true
            e:on_tick()
        else
            thrust(e)
        end
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B): back to chasing
return ai.define("$ROUTINE", {tick = tick, reset = reset})
