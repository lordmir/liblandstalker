-- ai_api: 11
-- Knight3: the AI of SPR_KNIGHT3 (code/gamelogic/ai/enemies/knight3.asm). The canonical body
-- (liblandstalker's): its values are Knight3.yaml's, P. It waits until the player enters its
-- detection box, then chases; each chase tick it tries four moves in turn: a leap, a counter (only
-- while the player swings: a leap, then a guard), an advance and a thrust of its spear at close
-- range. Each of the first three is a box (its behind past $7FFF reaching in front: a band ahead),
-- then a roll (the counter's drawn and not looked at). While it guards its shield blocks (invulnerable:
-- CombatFlags' CF_INVINCIBLE). The state codes ($10, $20 to $24), the bit and the masks are the
-- code's, not values.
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

-- The counter: the player in the box, then a roll whose draw is taken and whose result isn't
-- looked at (cmpi.w #max_roll,d7 and no branch on it); taken only while the player swings
-- (Player_Action's attack number, its high byte's low 3 bits)
local function try_counter(e, x, y)
    local c = P.counter
    if not e:player_in_range(x, y, c.box.ahead, c.box.behind, c.box.side) then return false end
    ai.random(c.odds)
    if (player.action >> 8) & 0x07 == 0 then return false end
    e.ai_state = 0x21
    e:load_behaviour(c.behaviour)
    return true
end

-- The advance: a move as the others; its count (AnimPhase) starts from 0
local function try_advance(e, x, y)
    if not try_move(e, x, y, P.advance, 0x22) then return false end
    e.anim_phase = 0
    return true
end

-- The close thrust: with a hop (state $23) if random(odds) is below split, else standing (state
-- $24); the thrust's count (AnimPhase) starts from 0
local function try_thrust(e, x, y)
    local t = P.thrust
    if not e:player_in_range(x, y, t.box.ahead, t.box.behind, t.box.side) then return false end
    if ai.random(t.odds) < t.split then
        e.ai_state = 0x23
        e:load_behaviour(t.hop_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(t.stand_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- Guarding (the counter, state $21): the shield raised until raise_end, then held until hold_end,
-- invulnerable all along and ticking; then the block dropped and back to chasing
local function guard(e)
    local g = P.guard
    e.action = g.raise_action
    local phase = (e.anim_phase + g.step) & 0xFF
    e.anim_phase = phase
    if phase >= g.raise_end then
        e.action = g.hold_action
        if phase >= g.hold_end then
            e.invulnerable = false
            common.start_chase(e)
            return
        end
    end
    e.invulnerable = true
    e:on_tick()
end

-- The spear's thrust: the windup pose until windup_end, then the hit box live with the strike pose
-- each tick; back to chasing from swing_end, OnTick while it goes on
local function spear(e)
    local s = P.spear
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase >= s.windup_end then
        e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
        e.action = s.strike_action
        if phase >= s.swing_end then
            common.start_chase(e)
            return
        end
    end
    e:on_tick()
end

-- EnemyAI_Knight3_A, each tick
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
        local _ = try_move(e, x, y, P.leap, 0x20) or try_counter(e, x, y) or try_advance(e, x, y)
            or try_thrust(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 1 then
            guard(e)
        else
            -- The leap ($20) and the advance ($22) thrust too
            spear(e)
        end
    end
end

-- EnemyAI_Knight3_B (behaviour command $2B): back to chasing
return ai.define("Knight3", {tick = tick, reset = common.start_chase})
