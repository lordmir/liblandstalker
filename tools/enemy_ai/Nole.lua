-- ai_api: 14
-- Nole: the AI of SPR_NOLE (code/gamelogic/ai/enemies/nole.asm). The canonical body
-- (liblandstalker's): its values are Nole.yaml's, P. It waits for the player in its detection box,
-- then chases; each chase tick it tries, in turn: while hidden (IF_NO_DRAW) and once its wait is up,
-- a reappearance beside the player (a roll, then TeleportBesidePlayer: enemyteleport.asm, its values
-- combat.yaml's teleport); a vanishing (a rare roll); in view, an axe thrown from its box (a roll:
-- SpawnSmallProjectile, then the axe's own tiles and speed), a leaping swing from its box (a roll)
-- and a swing at close range. Vanishing it sinks (invulnerable) and goes: out of sight at Z $100, no
-- gravity; reappearing it rises, gravity and its vulnerability back. The swings count in AnimPhase,
-- the hit box live from sound_at (the swing's sound there). Its B routine (RunSpecialAI: its
-- entrance) chases and vanishes. The state codes ($10, $20 to $25), the masks and the sounds ($5C,
-- SND_GhostAbsorbHP; $51, SND_SwordSwing) are the code's, not values.
local P = ...
local common = ai.common

local function in_box(e, x, y, b)
    return e:player_in_range(x, y, b.ahead, b.behind, b.side)
end

-- A move: the state, its script, its count (AICounter) from 0
local function take(e, state, behaviour)
    e.ai_state = state
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    return true
end

-- _startVanish (state $20)
local function start_vanish(e)
    return take(e, 0x20, P.vanish.behaviour)
end

-- _tryReappear: hidden, random(odds) at most max_roll, then TeleportBesidePlayer at height; placed,
-- the reappearance (state $25)
local function try_reappear(e)
    local r = P.reappear
    if not e.no_draw then return false end
    if ai.random(r.odds) > r.max_roll then return false end
    if not e:teleport_beside_player(r.height) then return false end
    return take(e, 0x25, r.behaviour)
end

-- _tryVanish: random(odds) at most max_roll
local function try_vanish(e)
    local v = P.vanish
    if ai.random(v.odds) > v.max_roll then return false end
    return start_vanish(e)
end

-- _tryProjectile, _tryLeapSwing: in view, in the box, random(odds) at most max_roll
local function try_band(e, x, y, m, state)
    if e.no_draw then return false end
    if not in_box(e, x, y, m.box) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    return take(e, state, m.behaviour)
end

-- _trySwing: in view, in the box: the swing (state $23), its count (AnimPhase) from 0
local function try_swing(e, x, y)
    local s = P.swing
    if e.no_draw then return false end
    if not in_box(e, x, y, s.box) then return false end
    e.ai_state = 0x23
    e:load_behaviour(s.behaviour)
    e.anim_phase = 0
    return true
end

-- _chase: hidden, the count on until wait (ticking alone meanwhile; held one short after); then the
-- moves in turn; this tick's OnTick either way
local function chase(e)
    if e.no_draw then
        local h = P.hidden
        local count = (e.ai_counter + h.step) & 0xFF
        e.ai_counter = count
        if count < h.wait then
            e:on_tick()
            return
        end
        e.ai_counter = (count - h.back) & 0xFF
    end
    local x, y = e.centre_x, e.centre_y
    local _ = try_reappear(e) or try_vanish(e) or try_band(e, x, y, P.projectile, 0x21)
        or try_band(e, x, y, P.leap, 0x22) or try_swing(e, x, y)
    e:on_tick()
end

-- _vanish (state $20): invulnerable, the sink pose, the count on; from sink_end the gone pose; at
-- end_at hidden, out of sight (Z, HitBoxZEnd), no gravity, the count 0, the chase. No tick.
local function vanish(e)
    local v = P.vanish
    e.invulnerable = true
    e.action = v.sink_action
    local count = (e.ai_counter + v.step) & 0xFF
    e.ai_counter = count
    if count < v.sink_end then return end
    e.action = v.gone_action
    if count < v.end_at then return end
    e.no_draw = true
    e.z = v.z
    e.z_end = v.z_end
    e.gravity = false
    e.ai_counter = 0
    common.start_chase(e)
end

-- _reappear (state $25): in view, the rise pose, the count on; from rise_end the stand pose; at
-- end_at vulnerable, gravity back, the chase. No tick.
local function reappear(e)
    local r = P.reappear
    e.no_draw = false
    e.action = r.rise_action
    local count = (e.ai_counter + r.step) & 0xFF
    e.ai_counter = count
    if count < r.rise_end then return end
    e.action = r.stand_action
    if count < r.end_at then return end
    e.invulnerable = false
    e.gravity = true
    common.start_chase(e)
end

-- _projectile (state $21): the windup, raise and throw poses on the count; at throw_at the sound
-- and the axe (SpawnSmallProjectile of kind at strength, then its tiles and speed; no slot, the
-- chase); past it the recover pose, at end_at the chase. No tick.
local function projectile(e)
    local p = P.projectile
    e.action = p.windup_action
    local count = (e.ai_counter + p.step) & 0xFF
    e.ai_counter = count
    if count < p.windup_end then return end
    e.action = p.raise_action
    if count < p.raise_end then return end
    e.action = p.throw_action
    if count < p.throw_at then return end
    if count == p.throw_at then
        ai.sound(0x5C)
        local ok, axe = e:spawn_projectile(p.kind, p.strength)
        if not ok then
            e.ai_counter = 0
            common.start_chase(e)
            return
        end
        axe.tile_source = p.tiles
        axe.speed = p.speed
        return
    end
    e.action = p.recover_action
    if count == p.end_at then
        e.ai_counter = 0
        common.start_chase(e)
    end
end

-- _swing (states $22 to $24): the windup pose, its count (AnimPhase) on; from windup_end the raise
-- pose; at sound_at the swing's sound; from it the hit box live and the strike pose; from
-- follow_at the follow-through; at end_at the chase (no tick), past it the count runs on
local function swing(e)
    local s = P.swing
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase < s.windup_end then return e:on_tick() end
    e.action = s.raise_action
    if phase < s.sound_at then return e:on_tick() end
    if phase == s.sound_at then ai.sound(0x51) end
    e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
    e.action = s.strike_action
    if phase < s.follow_at then return e:on_tick() end
    e.action = s.follow_action
    if phase < s.end_at then return e:on_tick() end
    if phase == s.end_at then
        common.start_chase(e)
        return
    end
    e:on_tick()
end

-- EnemyAI_Nole_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        -- _idle: the tick, then the detection box (the chase)
        e:on_tick()
        local d = P.detect
        if e:player_in_range(e.centre_x, e.centre_y, d.ahead, d.behind, d.side) then
            common.start_chase(e)
        end
        return
    end
    if state == 0x10 then
        chase(e)
        return
    end
    local sub = state & 0x0F
    if sub == 0 then
        vanish(e)
    elseif sub == 1 then
        projectile(e)
    elseif sub <= 4 then
        swing(e)
    else
        reappear(e)
    end
end

-- EnemyAI_Nole_B (RunSpecialAI): the chase, then the vanishing
local function reset(e)
    common.start_chase(e)
    start_vanish(e)
end

return ai.define("Nole", {tick = tick, reset = reset})
