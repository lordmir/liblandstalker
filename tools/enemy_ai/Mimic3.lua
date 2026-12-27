-- ai_api: 13
-- Mimic3: the AI of SPR_MIMIC3 (code/gamelogic/ai/enemies/mimic3.asm). The canonical body
-- (liblandstalker's): its values are Mimic3.yaml's, P. A drainer: it waits until the player enters its
-- detection box, then chases; each chase tick it tries four moves in turn: a disguise once the player
-- is out of its box (on a roll: random(odds) at most max_roll; disguised, CombatFlags'
-- CF_ALT_ANIM_BANK set, its script doesn't tick), a flee from a nearer box (a roll), a reveal
-- (disguised, the player in its box), then a drain at point-blank range, the player's feet level with
-- its top (a byte's difference): random(odds) at most max_roll grabs, else it flees fast. The grab
-- lifts it onto the player (if nothing is in the way: ValidateSpritePosition) and holds them (their
-- hurt timer kept from 0) while they stay in its box, taking amount from their health every wait + 1
-- ticks; their health gone, they faint (PlayerDeath). The disguise and the reveal are tried only while
-- it isn't in the air (PrevAction's low byte, AnimAction1, & $30). The poses are the pick-up pose's
-- (Action1 $FF, PrevAction the frame). The state codes ($10, $20 to $24) and the masks are the code's,
-- not values.
local P = ...

-- EnemyAI_Mimic3 (the B routine, and each move's end): shown, the chase script loaded, the chase
-- state ($10), the hurt flag cleared
local function start_chase(e)
    e.alt_anim_bank = false
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- _tryDisguise (shown, not in the air): the player out of its box, then the roll; disguised (state
-- $20), its count from 0
local function try_disguise(e, x, y)
    local d = P.disguise
    if e.previous_action & 0x30 ~= 0 or e.alt_anim_bank then return false end
    if e:player_in_range(x, y, d.box.ahead, d.box.behind, d.box.side) then return false end
    if ai.random(d.odds) > d.max_roll then return false end
    e.ai_state = 0x20
    e.anim_phase = 0
    e:load_behaviour(d.behaviour)
    e.alt_anim_bank = true
    return true
end

-- _tryFlee (shown): the box, then the roll; fleeing (state $21), its count from 0
local function try_flee(e, x, y)
    local f = P.flee
    if e.alt_anim_bank or not e:player_in_range(x, y, f.box.ahead, f.box.behind, f.box.side) then return false end
    if ai.random(f.odds) > f.max_roll then return false end
    e.ai_state = 0x21
    e.anim_phase = 0
    e:load_behaviour(f.behaviour)
    return true
end

-- _tryReveal (disguised, not in the air): the box; revealing (state $22), its count from 0, shown
local function try_reveal(e, x, y)
    local r = P.reveal
    if e.previous_action & 0x30 ~= 0 or not e.alt_anim_bank then return false end
    if not e:player_in_range(x, y, r.box.ahead, r.box.behind, r.box.side) then return false end
    e.ai_state = 0x22
    e:load_behaviour(r.behaviour)
    e.anim_phase = 0
    e.alt_anim_bank = false
    return true
end

-- _tryDrain (shown): the box, and the player's feet level with its top: (HitBoxSubZEnd - reach -
-- the player's HitBoxZEnd's low byte), a byte, below height; then the roll: the grab (state $23, its
-- count from 0), else a fast flee (state $24)
local function try_drain(e, x, y)
    local d = P.drain
    if e.alt_anim_bank or not e:player_in_range(x, y, d.box.ahead, d.box.behind, d.box.side) then return false end
    if ((e.z_end & 0xFF) - d.reach - (player.z_end & 0xFF)) & 0xFF >= d.height then return false end
    if ai.random(d.odds) > d.max_roll then
        e.ai_state = 0x24
        e:load_behaviour(d.flee_behaviour)
        return true
    end
    e.ai_state = 0x23
    e:load_behaviour(d.behaviour)
    e.anim_phase = 0
    return true
end

-- A pose: Action1 (the action word's low byte) $FF, PrevAction the frame
local function pose(e, frame)
    e.action = (e.action & 0xFF00) | 0xFF
    e.previous_action = frame
end

-- The disguise (state $20): the count steps, a pose at each mark; at the last, back to the chase
-- state, still disguised
local function morph(e)
    local m = P.morphing
    local phase = (e.anim_phase + m.step) & 0xFF
    e.anim_phase = phase
    if phase == m.frame1_at then
        pose(e, m.frame1)
    elseif phase == m.frame2_at then
        pose(e, m.frame2)
    elseif phase == m.frame3_at then
        pose(e, m.frame3)
    elseif phase == m.frame4_at then
        pose(e, m.frame4)
    elseif phase == m.frame5_at then
        pose(e, m.frame5)
    elseif phase == m.frame6_at then
        pose(e, m.frame6)
    elseif phase == m.frame7_at then
        pose(e, m.frame7)
        e.ai_state = 0x10
    end
end

-- The reveal (state $22): the count steps, a pose at each mark; at the last, chasing
local function reveal(e)
    local m = P.revealing
    local phase = (e.anim_phase + m.step) & 0xFF
    e.anim_phase = phase
    if phase == m.frame1_at then
        pose(e, m.frame1)
    elseif phase == m.frame2_at then
        pose(e, m.frame2)
    elseif phase == m.frame3_at then
        pose(e, m.frame3)
    elseif phase == m.frame4_at then
        pose(e, m.frame4)
    elseif phase == m.frame5_at then
        pose(e, m.frame5)
    elseif phase == m.frame6_at then
        pose(e, m.frame6)
    elseif phase == m.frame7_at then
        pose(e, m.frame7)
        start_chase(e)
    end
end

-- The grab (state $23): the drain's pose; lifted onto the player (its top the high byte of theirs,
-- read as a byte into the low byte of its own z's word, + lift; its z the top less its Height, plus
-- rise); in the way, back where it was and chasing. Lifted (and kept
-- there), it lets go if the player is collapsing (g_PlayerAnimation) or leaves its box; else it holds
-- them (their hurt timer 1 if it was 0), and at each count of 0 drains them (a sound, RemoveHealth of
-- amount: their health gone, shown and fainting, PlayerDeath). The count steps; at wait or past it,
-- from 0 again. (After a drain the wait is compared with the amount's low byte, the player's struct
-- in a5: a count of the player's AnimPhase cleared, if that byte reaches the wait.)
local function drain(e)
    local d = P.draining
    e.action = d.action
    local z, z_end = e.z, e.z_end
    local top = (((z & 0xFF00) | (player.z_end >> 8)) + d.lift) & 0xFFFF
    e.z_end = top
    e.z = (top - e.height + d.rise) & 0xFFFF
    if not e:position_valid() then
        e.z = z
        e.z_end = z_end
        start_chase(e)
        return
    end
    if player.special_animation ~= 0 then
        start_chase(e)
        return
    end
    if player.hurt_timer == 0 then player.hurt_timer = 1 end
    local b = d.hold_box
    if not e:player_in_range(e.centre_x, e.centre_y, b.ahead, b.behind, b.side) then
        start_chase(e)
        return
    end
    local count = e.anim_phase
    e.anim_phase = (count + d.step) & 0xFF
    local held = e
    if count == 0 then
        ai.sound(0x56) -- SND_Throw
        held = player
        count = d.amount & 0xFF
        if ai.remove_health(d.amount) == 0 then
            player.no_draw = false
            player.faint()
            return
        end
    end
    if count >= d.wait then held.anim_phase = 0 end
end

-- _attackStates, by AIState's low nibble: the disguise, a flee's tick, the reveal, the grab; any other
-- a flee's tick
local function attack(e, sub)
    if sub == 0 then
        morph(e)
    elseif sub == 2 then
        reveal(e)
    elseif sub == 3 then
        drain(e)
    else
        e:on_tick()
    end
end

-- EnemyAI_Mimic3_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        e:on_tick()
        if e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side) then
            start_chase(e)
        end
    elseif state == 0x10 then
        local x, y = e.centre_x, e.centre_y
        local _ = try_disguise(e, x, y) or try_flee(e, x, y) or try_reveal(e, x, y) or try_drain(e, x, y)
        -- Disguised, its script doesn't tick
        if not e.alt_anim_bank then e:on_tick() end
    else
        attack(e, state & 0x0F)
    end
end

-- EnemyAI_Mimic3_B (behaviour command $2B): shown and chasing
return ai.define("Mimic3", {tick = tick, reset = start_chase})
