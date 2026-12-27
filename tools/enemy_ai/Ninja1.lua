-- ai_api: 11
-- Ninja1: the AI of SPR_NINJA1 (code/gamelogic/ai/enemies/ninja1.asm). The canonical body
-- (liblandstalker's): its values are Ninja1.yaml's, P. A sword fighter: it waits until the player
-- enters its detection box, then chases; each chase tick it tries four moves in turn: a stance from
-- a band ahead (a box whose behind, past $7FFF, reaches in front), a retreat from a nearer band, a
-- leaping slash from the ring (in the outer box, not the inner one), each on a roll (random(odds) at
-- most max_roll), then a slash at point-blank range, advancing (random(odds) below split) or standing.
-- The stance holds while the player stays in its band, its two forced frames (the pick-up pose:
-- Action1 the hold's action, PrevAction the pose's frame) flipping every $10 ticks. The state codes
-- ($10, $20 to $24) and the masks are the code's, not values.
local P = ...
local common = ai.common

-- A banded move: in the box, then random(odds) at most max_roll. True when taken (the state set
-- and the move's script loaded).
local function try_band(e, x, y, m, state)
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- _tryStance (state $20): its count (AnimPhase) starts from 0
local function try_stance(e, x, y)
    if not try_band(e, x, y, P.stance, 0x20) then return false end
    e.anim_phase = 0
    return true
end

-- _tryLeapSlash (state $22): the ring, then the roll
local function try_leap(e, x, y)
    local l = P.leap
    if not e:player_in_range(x, y, l.outer.ahead, l.outer.behind, l.outer.side) then return false end
    if e:player_in_range(x, y, l.inner.ahead, l.inner.behind, l.inner.side) then return false end
    if ai.random(l.odds) > l.max_roll then return false end
    e.ai_state = 0x22
    e:load_behaviour(l.behaviour)
    return true
end

-- _tryMelee: advancing (state $23) if random(odds) is below split, else standing (state $24); the
-- slash's count starts from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.advance_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.stand_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The stance (state $20): no tick. Back to chasing once the player leaves its band or the count
-- reaches give_up; each time the count's low four bits come to flip_at, Action1 (the action word's low
-- byte) the hold's action and PrevAction the pose's frame: ((count & $10) + pose) << 2, as bytes
local function stance(e)
    local h = P.hold
    if not e:player_in_range(e.centre_x, e.centre_y, h.box.ahead, h.box.behind, h.box.side) then
        return common.start_chase(e)
    end
    local phase = (e.anim_phase + h.step) & 0xFF
    e.anim_phase = phase
    if phase == h.give_up then return common.start_chase(e) end
    if phase & 0x0F ~= h.flip_at then return end
    e.action = (e.action & 0xFF00) | h.action
    e.previous_action = ((((phase & 0x10) + h.pose) & 0xFF) << 2) & 0xFF
end

-- The slash (states $22 to $24): the windup pose until windup_end, then the hit box live with the
-- strike pose each tick; back to chasing at slash_end exactly (past it, it counts on). Its script
-- ticks (the leap and the advance keep moving) but on the tick it ends.
local function slash(e)
    local s = P.slash
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase >= s.windup_end then
        e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
        e.action = s.strike_action
        if phase == s.slash_end then return common.start_chase(e) end
    end
    e:on_tick()
end

-- EnemyAI_Ninja1_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        e:on_tick()
        if e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side) then
            common.start_chase(e)
        end
    elseif state == 0x10 then
        if player.hurt_timer ~= 0 then
            common.run_chase(e)
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_stance(e, x, y) or try_band(e, x, y, P.retreat, 0x21) or try_leap(e, x, y) or try_melee(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            stance(e)
        elseif sub == 1 then
            e:on_tick()
        else
            slash(e)
        end
    end
end

-- EnemyAI_Ninja1_B (behaviour command $2B): back to chasing
return ai.define("Ninja1", {tick = tick, reset = common.start_chase})
