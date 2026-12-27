-- ai_api: 10
-- Orc2: the AI of SPR_ORC2, the Orc King (code/gamelogic/ai/enemies/orc2.asm). The canonical body
-- (liblandstalker's): its values are Orc2.yaml's, P. Orc1's kind: it waits until the player enters
-- its detection box, then chases; each chase tick it tries a pounce from afar, an advance (state
-- $21, swinging its club as it walks), a retreat, then a point-blank swing, standing or advancing.
-- The state codes ($10, $20 to $24) and the masks are the code's, not values.
local P = ...
local common = ai.common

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

-- The point-blank swing: standing (state $23) if random(odds) is below split, else advancing
-- (state $24); the swing's count (AnimPhase) starts from 0
local function try_swing(e, x, y)
    local s = P.swing
    if not e:player_in_range(x, y, s.box.ahead, s.box.behind, s.box.side) then return false end
    if ai.random(s.odds) < s.split then
        e.ai_state = 0x23
        e:load_behaviour(s.stand_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(s.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- A club's swing (c: club, or moving_club): the windup pose until windup_end, then the hit box live
-- with the strike pose each tick. "windup" while it winds up, "end" at swing_end exactly (back to
-- chasing), else "strike" (past swing_end it counts on).
local function club(e, c)
    e.action = c.windup_action
    local phase = (e.anim_phase + c.step) & 0xFF
    e.anim_phase = phase
    if phase < c.windup_end then return "windup" end
    e:try_hit_player(c.hit_box.reach, c.hit_box.behind, c.hit_box.side)
    e.action = c.strike_action
    if phase < c.swing_end then return "strike" end
    if phase == c.swing_end then return "end" end
    return "strike"
end

-- EnemyAI_Orc2_A, each tick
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
        local _ = try_ring(e, x, y, P.pounce, 0x20) or try_ring(e, x, y, P.advance, 0x21)
            or try_ring(e, x, y, P.retreat, 0x22) or try_swing(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            -- The pounce: back to chasing once it is no longer in the air
            if e.action & 0x30 == 0 then
                common.start_chase(e)
                return
            end
            e:on_tick()
        elseif sub == 2 then
            e:on_tick()
        elseif sub == 3 then
            -- The standing swing: no script tick
            if club(e, P.club) == "end" then common.start_chase(e) end
        else
            -- The advance (1) and the advancing swing (4 and the rest): the swing while the script
            -- walks it on
            if club(e, P.moving_club) == "end" then
                common.start_chase(e)
                return
            end
            e:on_tick()
        end
    end
end

-- EnemyAI_Orc2_B (behaviour command $2B): back to chasing
return ai.define("Orc2", {tick = tick, reset = common.start_chase})
