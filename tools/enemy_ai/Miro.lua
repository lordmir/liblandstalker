-- ai_api: 11
-- Miro: the AI of SPR_MIRO and of SPR_NIGEL (code/gamelogic/ai/enemies/miro.asm: EnemyTable routes
-- both here, so the early fight is this AI wearing the player's sprite). The canonical body
-- (liblandstalker's): its values are Miro.yaml's, P. No idle: state 0 chases at once. Each chase tick
-- (the player not already hurt: then ai_common's run_chase) he tries the run-jump, the leap, the
-- pause, the dodge (the player mid-swing: a back leap), the standing slash, and point-blank the
-- stutter-chase (its roll drawn, its result unused: both branches start it; the stand-and-slash-once
-- state $25 it would set is unreachable but for a stray AIState, its code kept). The slash is a
-- four-pose flurry on the count (AICounter) whose hit box is live from strike_at, then cleared to
-- start over; the jumps slash once they fall (Action1's ACTB_FALL) or once begun; the stutter-chase
-- slashes during its pauses (its script's command 0) with the player close and not hurt, else chases
-- again once they get away. The state codes ($10, $20 to $26), the masks and the dead roll's compare
-- are the code's, not values.
local P = ...
local common = ai.common

-- EnemyAI_Miro (state 0, the end of a move, $2B): the chase script, the chase state ($10), the hurt
-- flag cleared; no tick
local function start_chase(e)
    e:load_behaviour(P.start_chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A move: the state set, its script loaded, its count (AICounter) from 0
local function take(e, state, behaviour)
    e.ai_state = state
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    return true
end

local function in_box(e, x, y, b)
    return e:player_in_range(x, y, b.ahead, b.behind, b.side)
end

-- A band move: the player in its box, then random(odds) at most max_roll
local function try_band(e, x, y, m, state)
    if not in_box(e, x, y, m.box) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    return take(e, state, m.behaviour)
end

-- _tryDodge: the player in its box mid-swing (the attack number of their action's high byte), then
-- random(odds) at most max_roll: a back leap (state $23)
local function try_dodge(e, x, y)
    local d = P.dodge
    if not in_box(e, x, y, d.box) then return false end
    if (player.action >> 8) & 0x07 == 0 then return false end
    if ai.random(d.odds) > d.max_roll then return false end
    return take(e, 0x23, d.behaviour)
end

-- _tryStutter: the player in its box; a roll drawn whose result no branch reads; the stutter-chase
-- (state $26)
local function try_stutter(e, x, y)
    local s = P.stutter
    if not in_box(e, x, y, s.box) then return false end
    ai.random(s.odds)
    return take(e, 0x26, s.behaviour)
end

-- _slash: the windup pose, the count on; from strike_at the hit box live and the strike pose, the
-- third pose from third_at, the fourth from fourth_at; at end_at (or past it) the pose and the count
-- cleared to start over; this tick's OnTick
local function slash(e)
    local s = P.slash
    e.action = s.windup_action
    local count = (e.ai_counter + s.step) & 0xFF
    e.ai_counter = count
    if count >= s.strike_at then
        e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
        e.action = s.strike_action
        if count >= s.third_at then
            e.action = s.third_action
            if count >= s.fourth_at then
                e.action = s.fourth_action
                if count >= s.end_at then
                    e.action = 0
                    e.ai_counter = 0
                end
            end
        end
    end
    e:on_tick()
end

-- _stutterSlash: while the script walks (its command not 0) the slash cleared and a tick; in a pause,
-- slashing on once begun; else the player in its box and not hurt, a slash; not in its box, back to
-- chasing; hurt, nothing (no tick)
local function stutter_slash(e)
    if e.behaviour_command ~= 0 then
        e.action = 0
        e.ai_counter = 0
        e:on_tick()
        return
    end
    if e.ai_counter ~= 0 then
        slash(e)
        return
    end
    if not in_box(e, e.centre_x, e.centre_y, P.stutter_slash.box) then
        start_chase(e)
        return
    end
    if player.hurt_timer == 0 then slash(e) end
end

-- State $10: the player hurt, ai_common's run_chase; else the moves in turn, then this tick's OnTick
local function chase(e)
    if player.hurt_timer ~= 0 then
        common.run_chase(e)
        return
    end
    local x, y = e.centre_x, e.centre_y
    local _ = try_band(e, x, y, P.run_jump, 0x20) or try_band(e, x, y, P.leap, 0x21)
        or try_band(e, x, y, P.pause, 0x22) or try_dodge(e, x, y)
        or try_band(e, x, y, P.stand, 0x24) or try_stutter(e, x, y)
    e:on_tick()
end

-- EnemyAI_Miro_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        start_chase(e)
        return
    end
    if state == 0x10 then
        chase(e)
        return
    end
    local sub = state & 0x0F
    if sub <= 1 then
        -- _jumpSlash: slashing once begun or falling, else the jump's script
        if e.ai_counter ~= 0 or e.action & 0x10 ~= 0 then
            slash(e)
        else
            e:on_tick()
        end
    elseif sub <= 3 then
        e:on_tick()
    elseif sub == 4 then
        slash(e)
    elseif sub == 5 then
        -- _slashOnce: one flurry, back to chasing as the loop wraps (its pose cleared)
        slash(e)
        if e.action == 0 then start_chase(e) end
    else
        stutter_slash(e)
    end
end

-- EnemyAI_Miro_B (behaviour command $2B): back to chasing
return ai.define("Miro", {tick = tick, reset = start_chase})
