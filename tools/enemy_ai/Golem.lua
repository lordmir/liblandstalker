-- ai_api: 10
-- $ROUTINE: the AI of a golem (code/gamelogic/ai/enemies/golem1.asm, SPR_GOLEM1's Golem1, and
-- golem2.asm, Golem2: the same code, each with its own values). The canonical body (liblandstalker's):
-- its values are $ROUTINE.yaml's, P. It waits until the player enters its detection box, then chases;
-- each chase tick it tries two moves in turn: an approach (a box, its behind past $7FFF reaching in
-- front: a band ahead; then random(odds) below below) and, once the player is close, a smash of its
-- fist, always. The state codes ($10, $22, $23, below 3) are the code's, not values.
local P = ...
local common = ai.common

-- The approach (state $22): its count (AnimPhase) starts from 0
local function try_approach(e, x, y)
    local a = P.approach
    if not e:player_in_range(x, y, a.box.ahead, a.box.behind, a.box.side) then return false end
    if ai.random(a.odds) >= a.below then return false end
    e.ai_state = 0x22
    e:load_behaviour(a.behaviour)
    e.anim_phase = 0
    return true
end

-- The smash (state $23), whenever the player is in its box; its count starts from 0
local function try_smash(e, x, y)
    local s = P.smash
    if not e:player_in_range(x, y, s.box.ahead, s.box.behind, s.box.side) then return false end
    e.ai_state = 0x23
    e:load_behaviour(s.behaviour)
    e.anim_phase = 0
    return true
end

-- The fist's smash: raised until raise_end, then the hit box live with the strike pose each tick;
-- back to chasing at swing_end exactly (past it, it counts on)
local function smash(e)
    local s = P.smash
    e.action = s.raise_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase < s.raise_end then return end
    e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
    e.action = s.strike_action
    if phase == s.swing_end then common.start_chase(e) end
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
        if e:player_in_range(e.centre_x, e.centre_y, P.detect.ahead, P.detect.behind, P.detect.side) then
            common.start_chase(e)
        end
    elseif state == 0x10 then
        if player.hurt_timer ~= 0 then
            common.run_chase(e)
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_approach(e, x, y) or try_smash(e, x, y)
        e:on_tick()
    elseif state & 0x0F < 3 then
        e:on_tick()
    else
        smash(e)
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B): back to chasing
return ai.define("$ROUTINE", {tick = tick, reset = common.start_chase})
