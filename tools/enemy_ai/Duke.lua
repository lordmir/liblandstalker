-- ai_api: 13
-- Duke: the AI of SPR_DUKE (code/gamelogic/ai/enemies/duke.asm), Duke Mercator's sword fight. The
-- canonical body (liblandstalker's): its values are Duke.yaml's, P. Skeleton3's kit: each chase tick
-- (the player not already hurt) he tries the rush, the block, the jab, then point-blank a close-in,
-- leaping or advancing. The rush, the leap and the advance walk on with the jab's pose and its hit box
-- live once their walk has fewer than below ticks left (BehavParam); any attack state but the block
-- and the jab does so (the dispatch's default, a bra.w *+4, falls into it). The block holds the guard
-- pose, invulnerable, without its script ticking; the jab's box is live every tick from the first.
-- His second animation bank (CF_ALT_ANIM_BANK: his special poses) is set every tick, hurt or not; being
-- hurt drops the block. The state codes ($10, $20 to $24) and the masks are the code's, not values.
local P = ...

-- EnemyAI_Duke (aggro, the end of a move, $2B): the block dropped, the chase script, the chase state
-- ($10), the hurt flag cleared; no tick
local function start_chase(e)
    e.invulnerable = false
    e:load_behaviour(P.start_chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A move: the player in its box, then random(odds) at most max_roll; the state set, its script loaded
-- and, with clear, its count (AnimPhase) from 0
local function try_band(e, x, y, m, state, clear)
    local b = m.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    if clear then e.anim_phase = 0 end
    return true
end

-- _tryClose: the player point-blank; leaping (state $23) if random(odds) is below split, else
-- advancing (state $24); the count from 0
local function try_close(e, x, y)
    local c = P.close
    if not e:player_in_range(x, y, c.box.ahead, c.box.behind, c.box.side) then return false end
    if ai.random(c.odds) < c.split then
        e.ai_state = 0x23
        e:load_behaviour(c.leap_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(c.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- _walkJab (the rush, the leap, the advance and any other attack state): once the walk has fewer
-- than below ticks left, the jab's pose and its hit box; the script ticks either way
local function walk_jab(e)
    local w = P.walk_jab
    if e.behaviour_param < w.below then
        e.action = w.action
        e:try_hit_player(w.hit_box.reach, w.hit_box.behind, w.hit_box.side)
    end
    e:on_tick()
end

-- _block: invulnerable, the guard pose, the count on; at hold_end (or past it) back to chasing; no
-- script tick
local function block_hold(e)
    local h = P.block_hold
    e.invulnerable = true
    e.action = h.action
    local phase = (e.anim_phase + h.step) & 0xFF
    e.anim_phase = phase
    if phase >= h.hold_end then start_chase(e) end
end

-- _jab: the hit box live, the jab pose, the count on; the script ticks until thrust_end, then back to
-- chasing (no tick)
local function jab(e)
    local j = P.jab_thrust
    e:try_hit_player(j.hit_box.reach, j.hit_box.behind, j.hit_box.side)
    e.action = j.action
    local phase = (e.anim_phase + j.step) & 0xFF
    e.anim_phase = phase
    if phase < j.thrust_end then
        e:on_tick()
        return
    end
    start_chase(e)
end

-- EnemyAI_Duke_A, each tick
local function tick(e)
    e.alt_anim_bank = true
    if e.hurt then
        e.invulnerable = false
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
        if player.hurt_timer ~= 0 then
            -- _playerHurt: the chase script loaded again, then this tick's OnTick
            e:load_behaviour(P.run_chase.behaviour)
            e:on_tick()
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_band(e, x, y, P.rush, 0x20, false) or try_band(e, x, y, P.block, 0x21, true)
            or try_band(e, x, y, P.jab, 0x22, true) or try_close(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 1 then
            block_hold(e)
        elseif sub == 2 then
            jab(e)
        else
            walk_jab(e)
        end
    end
end

-- EnemyAI_Duke_B (behaviour command $2B): back to chasing
return ai.define("Duke", {tick = tick, reset = start_chase})
