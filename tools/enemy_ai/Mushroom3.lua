-- ai_api: 13
-- Mushroom3: the AI of SPR_MUSHROOM3 (code/gamelogic/ai/enemies/mushroom3.asm). The canonical body
-- (liblandstalker's): its values are Mushroom3.yaml's, P. An ambusher: it waits until the player
-- enters its detection box, then chases; each chase tick it tries four moves in turn: a duck into
-- the ground from its box (CombatFlags' CF_ALT_ANIM_BANK set while it is down, its box flat; it
-- rises again at once, its box's top lifted if nothing is in the way), a wait, a spore cloud, each
-- on a roll (random(odds) at most max_roll), then a bite at point-blank range, standing
-- (random(odds) below split) or advancing. The spore cloud ends in a roll for a status: poison,
-- paralysis, confusion or the curse (each below its mark), else nothing. Each move is tried only
-- while it isn't in the air (PrevAction's low byte, AnimAction1, & $30). The poses are the pick-up
-- pose's (Action1 $FF, PrevAction the frame). The state codes ($10, $20 to $24), the masks and the
-- shift are the code's, not values.
local P = ...

-- EnemyAI_Mushroom3 (the B routine, and each move's end): shown, the chase script loaded, the chase
-- state ($10), the hurt flag cleared
local function start_chase(e)
    e.alt_anim_bank = false
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A move from a box: in it, then random(odds) at most max_roll
local function rolled(e, x, y, box, m)
    if not e:player_in_range(x, y, box.ahead, box.behind, box.side) then return false end
    return ai.random(m.odds) <= m.max_roll
end

-- _tryMorph: not in the air; shown, the box and the roll start the duck (state $20, its count from 0,
-- its box's top its z: flat); down (a $2B's B routine shows it again first), the reveal's box and roll
-- start the rise (state $20, the count at reveal.phase)
local function try_morph(e, x, y)
    if e.previous_action & 0x30 ~= 0 then return false end
    if not e.alt_anim_bank then
        local m = P.morph
        if not rolled(e, x, y, m.box, m) then return false end
        e.ai_state = 0x20
        e.anim_phase = 0
        e:load_behaviour(m.behaviour)
        e.alt_anim_bank = true
        e.z_end = e.z
        return true
    end
    local r = P.reveal
    if not rolled(e, x, y, r.box, r) then return false end
    e.ai_state = 0x20
    e:load_behaviour(r.behaviour)
    e.anim_phase = r.phase
    return true
end

-- _tryWait (shown only): the pause (state $21), its count from 0
local function try_wait(e, x, y)
    local w = P.wait
    if e.alt_anim_bank or not rolled(e, x, y, w.box, w) then return false end
    e.ai_state = 0x21
    e.anim_phase = 0
    e:load_behaviour(w.behaviour)
    return true
end

-- _trySpore (shown only): the spore cloud (state $22), its count from 0
local function try_spore(e, x, y)
    local s = P.spore
    if e.alt_anim_bank or not rolled(e, x, y, s.box, s) then return false end
    e.ai_state = 0x22
    e:load_behaviour(s.behaviour)
    e.anim_phase = 0
    return true
end

-- _tryMelee (shown only): standing (state $23) if random(odds) is below split, else advancing
-- (state $24); its count from 0
local function try_melee(e, x, y)
    local m = P.melee
    if e.alt_anim_bank or not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.stand_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- A pose: Action1 (the action word's low byte) $FF, PrevAction the frame
local function pose(e, frame)
    e.action = (e.action & 0xFF00) | 0xFF
    e.previous_action = frame
end

-- The duck and the rise (state $20): the count steps; at each of its marks a pose, on through the
-- shrunk pose (end_at) to the rise. At the rise's mark its box's top is lifted by lift - lift_less
-- (a byte); if a sprite or the floor is in the way (ValidateSpritePosition) the box goes flat again and
-- the count steps back, to try again next tick. Risen (end_at), shown and chasing.
local function morph(e)
    local s, r = P.shrinking, P.rising
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase == s.frame1_at then
        pose(e, s.frame1)
    elseif phase == s.frame2_at then
        pose(e, s.frame2)
    elseif phase == s.frame3_at then
        pose(e, s.frame3)
    elseif phase == s.end_at then
        pose(e, s.end_pose)
    elseif phase == r.at then
        e.z_end = (e.z_end + ((r.lift - r.lift_less) & 0xFF)) & 0xFFFF
        if not e:position_valid() then
            e.z_end = e.z
            e.anim_phase = (e.anim_phase - r.back) & 0xFF
            return
        end
        pose(e, r.frame1)
    elseif phase == r.frame2_at then
        pose(e, r.frame2)
    elseif phase == r.end_at then
        pose(e, r.end_pose)
        e.alt_anim_bank = false
        start_chase(e)
    end
end

-- An attack's pose: ((count & 4) << 6) + action, two frames flipping every 4 ticks
local function attack_pose(e, action)
    e.action = (((e.anim_phase & 4) << 6) + action) & 0xFFFF
end

-- The spore cloud (state $22): its count steps; at end_at a roll (a byte's compare) for the status the
-- player is given (AddStatusEffect: a ring may ward it off): below poison_below poison (0), below
-- paralysis_below paralysis (2), below confusion_below confusion (1), below curse_below the curse (3),
-- else none; then chasing
local function spore(e)
    local s = P.spore_attack
    e.anim_phase = (e.anim_phase + s.step) & 0xFF
    attack_pose(e, s.action)
    if e.anim_phase < s.end_at then return end
    local roll = ai.random(s.odds) & 0xFF
    local status = roll < s.poison_below and 0 or roll < s.paralysis_below and 2 or roll < s.confusion_below and 1
        or roll < s.curse_below and 3 or nil
    if status then ai.inflict(status) end
    start_chase(e)
end

-- The bite (states $23 and $24): its box hits each tick; to end_at, then chasing
local function melee(e)
    local m = P.melee_attack
    e.anim_phase = (e.anim_phase + m.step) & 0xFF
    e:try_hit_player(m.hit_box.reach, m.hit_box.behind, m.hit_box.side)
    attack_pose(e, m.action)
    if e.anim_phase >= m.end_at then start_chase(e) end
end

-- EnemyAI_Mushroom3_A, each tick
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
        local _ = try_morph(e, x, y) or try_wait(e, x, y) or try_spore(e, x, y) or try_melee(e, x, y)
        -- Shrunk, its script doesn't tick
        if not e.alt_anim_bank then e:on_tick() end
    else
        local sub = state & 0x0F
        if sub == 0 then
            morph(e)
        elseif sub == 2 then
            spore(e)
        elseif sub == 3 then
            melee(e)
        else
            e:on_tick()
        end
    end
end

-- EnemyAI_Mushroom3_B (behaviour command $2B): shown and chasing
return ai.define("Mushroom3", {tick = tick, reset = start_chase})
