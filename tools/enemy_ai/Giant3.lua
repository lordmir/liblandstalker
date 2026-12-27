-- ai_api: 10
-- Giant3: the AI of SPR_GIANT3 (code/gamelogic/ai/enemies/giant3.asm). The canonical body
-- (liblandstalker's): its values are Giant3.yaml's, P. It waits until the player enters its
-- detection box, then chases; each chase tick it tries four moves in turn: a rush, a pounce
-- (swinging as it comes down), an advance (swinging), then a swing of its club at close range (a
-- heavy one or a flurry). Each of the first three is a box (its behind past $7FFF reaching in front:
-- a band ahead), then a roll. The state codes ($10, $20 to $24), the masks and the flurry's shift are
-- the code's, not values.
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

-- The close swing: the heavy one (state $23) if random(odds) is below split, else the flurry (state
-- $24); the swing's count (AnimPhase) starts from 0
local function try_swing(e, x, y)
    local s = P.swing
    if not e:player_in_range(x, y, s.box.ahead, s.box.behind, s.box.side) then return false end
    if ai.random(s.odds) < s.split then
        e.ai_state = 0x23
        e:load_behaviour(s.heavy_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(s.flurry_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The pounce's swing: the windup pose; while it rises (Action1's jump bit, as it was) it only ticks;
-- else the hit box live and the strike pose, ticking while it falls, back to chasing once landed
local function pounce_swing(e)
    local p = P.pounce
    local air = e.action & 0xFF
    e.action = p.windup_action
    if air & 0x20 ~= 0 then
        e:on_tick()
        return
    end
    e:try_hit_player(p.hit_box.reach, p.hit_box.behind, p.hit_box.side)
    e.action = p.strike_action
    if air & 0x10 ~= 0 then
        e:on_tick()
        return
    end
    common.start_chase(e)
end

-- A club's swing: the windup pose until windup_end, then the hit box live with the strike pose each
-- tick; back to chasing from swing_end. The swing (ticks) runs OnTick while it goes on, the heavy
-- one doesn't.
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

-- The flurry: the count on, the pose action while its bit 3 is clear and the next pose while it is
-- set (andi.w #$0008, lsl.w #5, addi.w), the hit box live whenever the pose isn't windup_action; back
-- to chasing from swing_end
local function flurry(e)
    local f = P.flurry
    local phase = (e.anim_phase + f.step) & 0xFF
    e.anim_phase = phase
    local action = (((phase & 0x08) << 5) + f.action) & 0xFFFF
    e.action = action
    if action ~= f.windup_action then
        e:try_hit_player(f.hit_box.reach, f.hit_box.behind, f.hit_box.side)
    end
    if phase >= f.swing_end then common.start_chase(e) end
end

-- EnemyAI_Giant3_A, each tick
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
        local _ = try_move(e, x, y, P.rush, 0x20) or try_move(e, x, y, P.pounce, 0x21)
            or try_move(e, x, y, P.advance, 0x22) or try_swing(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            e:on_tick()
        elseif sub == 1 then
            pounce_swing(e)
        elseif sub == 2 then
            club(e, P.club, true)
        elseif sub == 3 then
            club(e, P.heavy_club, false)
        else
            flurry(e)
        end
    end
end

-- EnemyAI_Giant3_B (behaviour command $2B): back to chasing
return ai.define("Giant3", {tick = tick, reset = common.start_chase})
