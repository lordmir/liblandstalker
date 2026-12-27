-- ai_api: 10
-- $ROUTINE: the AI of an unused harpy (code/gamelogic/ai/enemies/harpy1.asm, SPR_UNUSEDBIRD1's
-- Harpy1; harpy2.asm, Harpy2; harpy3.asm, Harpy3: the same code, each with its own values). The
-- canonical body (liblandstalker's): its values are $ROUTINE.yaml's, P. It never wakes by itself: its
-- idle tick tests its detection box and drops the result, so only a hit or its placed script's
-- RunSpecialAI starts it. Then it wanders (homing in, the chase's script, while the player is hurt),
-- and each tick tries four moves in turn: a pounce, a hover and a retreat, each from a ring (in the
-- outer box, not the inner one) on a roll (random(odds) at most max_roll), then a claw at point-blank
-- range, standing (random(odds) below split) or with a hop. The state codes ($10, $20 to $24) and the
-- masks are the code's, not values.
local P = ...
local common = ai.common

-- EnemyAI_$ROUTINE (the B routine, an attack's end): the wander's script loaded, the wander state
-- ($10), the hurt flag cleared; no tick
local function reset(e)
    e:load_behaviour(P.wander.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A ring move: in the outer box, not in the inner one, then random(odds) at most max_roll. True
-- when taken (the state set and the move's script loaded).
local function try_ring(e, x, y, m, state)
    local o, i = m.outer, m.inner
    if not e:player_in_range(x, y, o.ahead, o.behind, o.side) then return false end
    if e:player_in_range(x, y, i.ahead, i.behind, i.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- _tryClaw: standing (state $23) if random(odds) is below split, else with a hop (state $24); the
-- claw's count (AnimPhase) starts from 0
local function try_claw(e, x, y)
    local c = P.claw
    if not e:player_in_range(x, y, c.box.ahead, c.box.behind, c.box.side) then return false end
    if ai.random(c.odds) < c.split then
        e.ai_state = 0x23
        e:load_behaviour(c.stand_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(c.hop_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The claw (states $23 and $24): the windup pose until windup_end, then the hit box live with the
-- strike pose each tick; back to wandering at claw_end exactly (past it, it counts on). No tick: both
-- claws swing in place.
local function claw(e)
    local c = P.claw
    e.action = c.windup_action
    local phase = (e.anim_phase + c.step) & 0xFF
    e.anim_phase = phase
    if phase < c.windup_end then return end
    e:try_hit_player(c.hit_box.reach, c.hit_box.behind, c.hit_box.side)
    e.action = c.strike_action
    if phase == c.claw_end then reset(e) end
end

-- EnemyAI_$ROUTINE_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        e:on_tick()
        -- The detection box tested, its result dropped (no branch follows)
        e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side)
    elseif state == 0x10 then
        if player.hurt_timer ~= 0 then
            common.run_chase(e)
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_ring(e, x, y, P.pounce, 0x20) or try_ring(e, x, y, P.hover, 0x21)
            or try_ring(e, x, y, P.retreat, 0x22) or try_claw(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            -- The pounce: back to wandering once it is no longer in the air
            if e.action & 0x30 == 0 then
                reset(e)
                return
            end
            e:on_tick()
        elseif sub == 1 or sub == 2 then
            e:on_tick()
        else
            claw(e)
        end
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B): back to wandering
return ai.define("$ROUTINE", {tick = tick, reset = reset})
