-- ai_api: 11
-- Skeleton2: the AI of SPR_SKELETON2 (code/gamelogic/ai/enemies/skeleton2.asm). The canonical body
-- (liblandstalker's): its values are Skeleton2.yaml's, P. Skeleton1's kind with the skeletons'
-- block: facing the player head-on it holds the block pose, invulnerable (CombatFlags'
-- CF_INVINCIBLE), until hold_end; being hurt or the end of any move drops it. Each chase tick it
-- tries a run-and-jump that swings on the way down, the block, the lunge (the deep box live from its
-- first tick), then point-blank a swing, leaping or advancing. Its chase is its own code, not
-- ai_common's (its own values). The state codes ($10, $20 to $24), the facing bits and the masks
-- are the code's, not values.
local P = ...

-- EnemyAI_Skeleton2 (aggro, the end of a move, $2B): the block dropped, the chase script loaded,
-- the chase state ($10), the hurt flag cleared; no tick
local function start_chase(e)
    e.invulnerable = false
    e:load_behaviour(P.start_chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A band move: the player in its box, then random(odds) at most max_roll. True when taken (the
-- state set, the move's script loaded and, with clear, the move's count (AnimPhase) from 0).
local function try_band(e, x, y, m, state, clear)
    local b = m.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    if clear then e.anim_phase = 0 end
    return true
end

-- Facings turned round (RotationAndSize & DIR_MASK, eori.b #DIR_FLIP)
local FLIP = {NE = "SW", SE = "NW", SW = "NE", NW = "SE"}

-- The block (state $21): the player in its box and facing it head-on (its own facing turned round
-- is theirs), then random(odds) at most max_roll; the hold's count (AnimPhase) starts from 0
local function try_block(e, x, y)
    local m = P.block
    local b = m.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if FLIP[e.facing] ~= player.facing then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = 0x21
    e:load_behaviour(m.behaviour)
    e.anim_phase = 0
    return true
end

-- Point-blank: a swing leaping (state $23) if random(odds) is below split, else advancing (state
-- $24); the swing's count (AnimPhase) starts from 0
local function try_swing(e, x, y)
    local s = P.swing
    if not e:player_in_range(x, y, s.box.ahead, s.box.behind, s.box.side) then return false end
    if ai.random(s.odds) < s.split then
        e.ai_state = 0x23
        e:load_behaviour(s.leap_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(s.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The swing (states $23, $24 and the rest): the windup pose until windup_end, then the hit box live
-- with the strike pose each tick; back to chasing at swing_end exactly (past it, it counts on); the
-- script ticks otherwise, so the leap and the advance move it on
local function blade(e)
    local b = P.blade
    e.action = b.windup_action
    local phase = (e.anim_phase + b.step) & 0xFF
    e.anim_phase = phase
    if phase >= b.windup_end then
        e:try_hit_player(b.hit_box.reach, b.hit_box.behind, b.hit_box.side)
        e.action = b.strike_action
        if phase == b.swing_end then
            start_chase(e)
            return
        end
    end
    e:on_tick()
end

-- The lunge (state $22): the deep hit box live with the lunge pose every tick while the advance's
-- script walks it on; back to chasing at thrust_end (or past it)
local function lunge(e)
    local l = P.lunge_thrust
    e:try_hit_player(l.hit_box.reach, l.hit_box.behind, l.hit_box.side)
    e.action = l.action
    local phase = (e.anim_phase + l.step) & 0xFF
    e.anim_phase = phase
    if phase >= l.thrust_end then
        start_chase(e)
        return
    end
    e:on_tick()
end

-- The run-and-jump (state $20): the sword raised (rise_action) while it rises (ACT_JUMP), the hit box
-- live with the strike pose while it falls (ACT_FALL); its script ticks
local function run_jump(e)
    local j = P.jump_slash
    if e.action & 0x20 ~= 0 then
        e.action = j.rise_action
    elseif e.action & 0x10 ~= 0 then
        e:try_hit_player(j.hit_box.reach, j.hit_box.behind, j.hit_box.side)
        e.action = j.strike_action
    end
    e:on_tick()
end

-- The block's hold (state $21): invulnerable, the block pose, until hold_end (then back to chasing,
-- which drops it); no script tick
local function block_hold(e)
    local h = P.block_hold
    e.invulnerable = true
    e.action = h.action
    local phase = (e.anim_phase + h.step) & 0xFF
    e.anim_phase = phase
    if phase >= h.hold_end then start_chase(e) end
end

-- EnemyAI_Skeleton2_A, each tick; being hurt drops the block
local function tick(e)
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
            -- The chase script loaded again, then this tick's OnTick
            e:load_behaviour(P.run_chase.behaviour)
            e:on_tick()
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_band(e, x, y, P.run_jump, 0x20, false) or try_block(e, x, y)
            or try_band(e, x, y, P.lunge, 0x22, true) or try_swing(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            run_jump(e)
        elseif sub == 1 then
            block_hold(e)
        elseif sub == 2 then
            lunge(e)
        else
            blade(e)
        end
    end
end

-- EnemyAI_Skeleton2_B (behaviour command $2B): back to chasing
return ai.define("Skeleton2", {tick = tick, reset = start_chase})
