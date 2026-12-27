-- ai_api: 13
-- Worm3: the AI of SPR_WORM3 (code/gamelogic/ai/enemies/worm3.asm). The canonical body
-- (liblandstalker's): its values are Worm3.yaml's, P. A burrower: its box flat while it is under the
-- ground, it waits until the player enters its detection box, then chases; each chase tick (the player
-- not hurt) it tries four moves in turn: emerging from the ring (in the outer box, not the inner one,
-- on a roll: random(odds) at most max_roll), burrowing from another ring, a breath (a status on a hit)
-- from a nearer ring, then a bite at point-blank range. Up (CombatFlags' CF_ALT_ANIM_BANK set) it may
-- burrow, breathe or bite; down, each of those emerges instead. Emerging lifts its box's top (a byte's
-- add: if a sprite or the floor is in the way, ValidateSpritePosition, it stays down and tries again).
-- The emerge and burrow are tried only while it isn't in the air (PrevAction's low byte, AnimAction1, &
-- $30). The poses are the pick-up pose's (Action1 $FF, PrevAction the frame). The state codes ($10, $20
-- to $23), the masks and the dispatch's nibble are the code's, not values.
local P = ...

-- EnemyAI_Worm3 (the B routine, and each move's end): the chase script, the chase state ($10), the
-- hurt flag cleared
local function start_chase(e)
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- In the outer box, not the inner one, then the roll
local function ring(e, x, y, m)
    if not e:player_in_range(x, y, m.outer.ahead, m.outer.behind, m.outer.side) then return false end
    if e:player_in_range(x, y, m.inner.ahead, m.inner.behind, m.inner.side) then return false end
    return ai.random(m.odds) <= m.max_roll
end

-- _startEmerge (state $20): the emerge's pause, its count from 0. What LoadSpriteBehaviour leaves in
-- d0's low byte (its dbf count: $FF, or 0 for script 0) is the dispatch's nibble when _tryBurrow
-- falls into _attackStates through here
local function start_emerge(e)
    e.ai_state = 0x20
    e.anim_phase = 0
    e:load_behaviour(P.emerge.behaviour)
    return P.emerge.behaviour == 0 and 0 or 0x0F
end

-- _tryEmerge (down only, not in the air): the ring and the roll
local function try_emerge(e, x, y)
    if e.previous_action & 0x30 ~= 0 or e.alt_anim_bank then return false end
    if not ring(e, x, y, P.emerge) then return false end
    start_emerge(e)
    return true
end

-- _tryBurrow (not in the air): the ring and the roll; up, the burrow (state $21, its count from 0,
-- the nibble 1), down the emerge (the nibble start_emerge's). The nibble, or nil
local function try_burrow(e, x, y)
    if e.previous_action & 0x30 ~= 0 then return nil end
    if not ring(e, x, y, P.burrow) then return nil end
    if not e.alt_anim_bank then return start_emerge(e) end
    e.ai_state = 0x21
    e.anim_phase = 0
    e:load_behaviour(P.burrow.behaviour)
    return 1
end

-- _tryBreath: the ring and the roll; up, the breath (state $22, its count from 0), down the emerge
local function try_breath(e, x, y)
    if not ring(e, x, y, P.breath) then return false end
    if not e.alt_anim_bank then
        start_emerge(e)
        return true
    end
    e.ai_state = 0x22
    e:load_behaviour(P.breath.behaviour)
    e.anim_phase = 0
    return true
end

-- _tryBite: the box; up, the bite (state $23, its count from 0), down the emerge
local function try_bite(e, x, y)
    local b = P.bite.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if not e.alt_anim_bank then
        start_emerge(e)
        return true
    end
    e.ai_state = 0x23
    e:load_behaviour(P.bite.behaviour)
    e.anim_phase = 0
    return true
end

-- A pose: Action1 (the action word's low byte) $FF, PrevAction the frame
local function pose(e, frame)
    e.action = (e.action & 0xFF00) | 0xFF
    e.previous_action = frame
end

-- The emerge (state $20): at count 0 its box's top is lifted (HitBoxSubZEnd, a byte, by lift -
-- lift_less); in the way, it goes flat again and the count stays at 0; else it is up. Then the count
-- steps, a pose at each mark, chasing at end_at
local function emerge(e)
    local m = P.emerging
    if e.anim_phase == 0 then
        local z_end = e.z_end
        e.z_end = (z_end & 0xFF00) | ((z_end + m.lift - m.lift_less) & 0xFF)
        if not e:position_valid() then
            e.z_end = e.z
            return
        end
        e.alt_anim_bank = true
    end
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
    elseif phase == m.end_at then
        start_chase(e)
    end
end

-- The burrow (state $21): down at once (CF_ALT_ANIM_BANK cleared at the first mark), a pose at each
-- mark; at end_at its box flat again, chasing
local function burrow(e)
    local m = P.burrowing
    local phase = (e.anim_phase + m.step) & 0xFF
    e.anim_phase = phase
    if phase == m.frame1_at then
        e.alt_anim_bank = false
        pose(e, m.frame1)
    elseif phase == m.frame2_at then
        pose(e, m.frame2)
    elseif phase == m.frame3_at then
        pose(e, m.frame3)
    elseif phase == m.frame4_at then
        pose(e, m.frame4)
    elseif phase == m.end_at then
        pose(e, m.end_pose)
        e.z_end = e.z
        start_chase(e)
    end
end

-- _attackEnd: the actions cleared, up, chasing
local function attack_end(e)
    e.action = 0
    e.previous_action = 0
    e.alt_anim_bank = true
    start_chase(e)
end

-- The breath (state $22; down, it emerges first): the windup pose to windup_end, then the blow, its
-- box hitting each tick; a hit at exactly windup_end rolls (a byte's compare) for the status the
-- player is given (AddStatusEffect: a ring may ward it off): below poison_below poison (0), below
-- paralysis_below paralysis (2: the same mark as poison's in the stock code, so never), else
-- confusion (1); from tail_at the tail pose, and at end_at up and chasing
local function breath(e)
    local b = P.breathing
    if not e.alt_anim_bank then
        start_emerge(e)
        emerge(e)
        return
    end
    e.action = b.windup_action
    e.anim_phase = (e.anim_phase + b.step) & 0xFF
    if e.anim_phase < b.windup_end then return end
    e.action = b.blow_action
    if e:try_hit_player(b.hit_box.reach, b.hit_box.behind, b.hit_box.side) and e.anim_phase == b.status_at then
        local roll = ai.random(b.odds) & 0xFF
        ai.inflict(roll < b.poison_below and 0 or roll < b.paralysis_below and 2 or 1)
        return
    end
    if e.anim_phase < b.tail_at then return end
    e.action = b.tail_action
    if e.anim_phase < b.end_at then return end
    attack_end(e)
end

-- The bite (state $23 and any other; down, it emerges first): the windup pose to windup_end, then the
-- strike, its box hitting each tick, to end_at; then up and chasing
local function bite(e)
    local b = P.biting
    if not e.alt_anim_bank then
        start_emerge(e)
        emerge(e)
        return
    end
    e.action = b.windup_action
    e.anim_phase = (e.anim_phase + b.step) & 0xFF
    if e.anim_phase < b.windup_end then return end
    e:try_hit_player(b.hit_box.reach, b.hit_box.behind, b.hit_box.side)
    e.action = b.strike_action
    if e.anim_phase < b.end_at then return end
    attack_end(e)
end

-- _attackStates, by the dispatch's nibble
local function attack(e, sub)
    if sub == 0 then
        emerge(e)
    elseif sub == 1 then
        burrow(e)
    elseif sub == 2 then
        breath(e)
    else
        bite(e)
    end
end

-- EnemyAI_Worm3_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        e.z_end = e.z
        e:on_tick()
        if e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side) then
            start_chase(e)
        end
    elseif state == 0x10 then
        if player.hurt_timer ~= 0 then
            e:load_behaviour(P.chase_hurt.behaviour)
            e:on_tick()
            return
        end
        local x, y = e.centre_x, e.centre_y
        if not try_emerge(e, x, y) then
            local sub = try_burrow(e, x, y)
            if sub then
                attack(e, sub)
                return
            end
            local _ = try_breath(e, x, y) or try_bite(e, x, y)
        end
        e:on_tick()
    else
        attack(e, state & 0x0F)
    end
end

-- EnemyAI_Worm3_B (behaviour command $2B): chasing
return ai.define("Worm3", {tick = tick, reset = start_chase})
