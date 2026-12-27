-- ai_api: 10
-- Giant1: the AI of SPR_GIANT1 (code/gamelogic/ai/enemies/giant1.asm). The canonical body
-- (liblandstalker's): its values are Giant1.yaml's, P. It waits until the player enters its
-- detection box, then chases; each chase tick it tries four moves in turn: a threat (it stops, club
-- raised), a pounce, an advance, then a swing of its club at close range (a quick one or a heavy
-- one). Each of the first three is a box (its behind past $7FFF reaching in front: a band ahead),
-- then a roll. The state codes ($10, $20 to $24) and the masks are the code's, not values.
local P = ...
local common = ai.common

-- A move: the player in the box, then random(odds) at most max_roll. True when taken (the state set
-- and the move's script loaded).
local function try_move(e, x, y, m, state)
    local b = m.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- The close swing: the quick one (state $23) if random(odds) is below split, else the heavy one
-- (state $24); the swing's count (AnimPhase) starts from 0
local function try_swing(e, x, y)
    local s = P.swing
    if not e:player_in_range(x, y, s.box.ahead, s.box.behind, s.box.side) then return false end
    if ai.random(s.odds) < s.split then
        e.ai_state = 0x23
        e:load_behaviour(s.quick_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(s.heavy_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- A club's swing: the windup pose until windup_end, then the hit box live with the strike pose each
-- tick; back to chasing from swing_end. The quick swing (ticks) runs OnTick while it goes on, the
-- heavy one doesn't.
local function club(e, c, ticks)
    e.action = c.windup_action
    local phase = (e.anim_phase + c.step) & 0xFF
    e.anim_phase = phase
    if phase >= c.windup_end then
        e:try_hit_player(c.hit_box.reach, c.hit_box.behind, c.hit_box.side)
        e.action = c.strike_action
        if phase >= c.swing_end then
            common.start_chase(e)
            return
        end
    end
    if ticks then e:on_tick() end
end

-- EnemyAI_Giant1_A, each tick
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
        local _ = try_move(e, x, y, P.threaten, 0x20) or try_move(e, x, y, P.pounce, 0x21)
            or try_move(e, x, y, P.advance, 0x22) or try_swing(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            -- The threat: the raised club's pose while the pause runs
            e.action = P.threaten.pose
            e:on_tick()
        elseif sub == 1 then
            -- The pounce: back to chasing once it is no longer in the air
            if e.action & 0x30 == 0 then
                common.start_chase(e)
                return
            end
            e:on_tick()
        elseif sub == 2 or sub == 3 then
            club(e, P.club, true)
        else
            club(e, P.heavy_club, false)
        end
    end
end

-- EnemyAI_Giant1_B (behaviour command $2B): back to chasing
return ai.define("Giant1", {tick = tick, reset = common.start_chase})
