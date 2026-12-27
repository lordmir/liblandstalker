-- ai_api: 13
-- $ROUTINE: the AI of the spectres (code/gamelogic/ai/enemies/spectre1.asm, spectre2.asm and
-- spectre3.asm: one code, their values differ). The canonical body (liblandstalker's): its values
-- are $ROUTINE.yaml's, P. A floating caster: its gravity is off every tick (FallRate's
-- FALLR_NO_GRAVITY). It waits until the player enters its detection box, then chases; each chase
-- tick, hidden (IF_NO_DRAW: vanished, lifted out of reach) it waits a count first, then tries to
-- materialise; then it tries four moves in turn: vanish (a roll in its box), reappear, a fireball cast
-- and a swing, each materialising first (TeleportBesidePlayer beside the player, if hidden). The cast
-- (states $20 to $22) loads the fireball's flames and colours and throws one (SpawnSmallProjectile);
-- the swing (state $23 on) is the sword fighters'. The state codes ($10, $22, $23) and the bit
-- numbers are the code's, not values.
local P = ...
local common = ai.common

-- _tryMaterialise: visible, done; hidden, TeleportBesidePlayer (its height P.materialise.height) and,
-- placed, visible. True when it is visible (the carry).
local function try_materialise(e)
    if e.no_draw then
        if not e:teleport_beside_player(P.materialise.height) then return false end
    end
    e.no_draw = false
    return true
end

-- _tryVanish: in its box, then random(odds) at most max_roll: hidden (IF_NO_DRAW), Z and
-- HitBoxZEnd out of reach, its count from 0
local function try_vanish(e, x, y)
    local v = P.vanish
    if not e:player_in_range(x, y, v.box.ahead, v.box.behind, v.box.side) then return false end
    if ai.random(v.odds) > v.max_roll then return false end
    e.no_draw = true
    e.z = v.z
    e.z_end = v.z_end
    e.ai_counter = 0
    return true
end

-- _tryReappear: in its box, the roll, then materialised (whether or not it was hidden)
local function try_reappear(e, x, y)
    local r = P.reappear
    if not e:player_in_range(x, y, r.box.ahead, r.box.behind, r.box.side) then return false end
    if ai.random(r.odds) > r.max_roll then return false end
    return try_materialise(e)
end

-- _tryFireball: in its box, the roll, materialised: the cast (state $22) with its count from 0
local function try_fireball(e, x, y)
    local f = P.fireball
    if not e:player_in_range(x, y, f.box.ahead, f.box.behind, f.box.side) then return false end
    if ai.random(f.odds) > f.max_roll then return false end
    if not try_materialise(e) then return false end
    e.ai_state = 0x22
    e:load_behaviour(f.behaviour)
    e.ai_counter = 0
    return true
end

-- _trySwing: in its box, random(odds) below below, materialised: the swing (state $23), its count
-- (AnimPhase) from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) >= m.below then return false end
    if not try_materialise(e) then return false end
    e.ai_state = 0x23
    e:load_behaviour(m.behaviour)
    e.anim_phase = 0
    return true
end

-- _castFireball (states $20 to $22): no tick. Its count (AICounter) steps; at effect_at the windup
-- pose and the fireball's flames loaded at VRAM $9880 (LoadMagicSwordEffect, the code's address);
-- at palette_at the fireball's colours (LoadProjectilePalette); at throw_at exactly the throw pose
-- and the fireball (SpawnSmallProjectile): with no slot free, the cast ends at once; past it the
-- recovery pose until end, when it chases again
local function cast(e)
    local c = P.cast
    local count = (e.ai_counter + c.step) & 0xFF
    e.ai_counter = count
    if count == c.effect_at then
        e.action = c.windup_action
        ai.load_sword_effect(0x9880, c.effect_sword)
        return
    end
    if count == c.palette_at then
        ai.load_projectile_palette(c.palette)
        return
    end
    if count < c.throw_at then return end
    if count == c.throw_at then
        e.action = c.throw_action
        if e:spawn_projectile(c.projectile, c.strength) then return end
    else
        e.action = c.recover_action
        if count ~= c["end"] then return end
    end
    -- _castDone
    e.ai_counter = 0
    common.start_chase(e)
end

-- _swing (state $23 on): the windup pose until windup_end, then the hit box live with the strike
-- pose each tick; back to chasing at swing_end exactly (past it, it counts on). No tick.
local function swing(e)
    local s = P.swing
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase < s.windup_end then return end
    e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
    e.action = s.strike_action
    if phase == s.swing_end then common.start_chase(e) end
end

-- The chase (state $10)
local function chase(e)
    if player.hurt_timer ~= 0 then
        common.run_chase(e)
        return
    end
    if e.no_draw then
        -- Hidden: its count steps; until wait, only the tick; then back one, and materialised if it
        -- can (whether or not, the moves follow)
        local h = P.hidden
        local count = (e.ai_counter + h.step) & 0xFF
        e.ai_counter = count
        if count < h.wait then
            e:on_tick()
            return
        end
        e.ai_counter = (count - h.back) & 0xFF
        try_materialise(e)
    end
    local x, y = e.centre_x, e.centre_y
    local _ = try_vanish(e, x, y) or try_reappear(e, x, y) or try_fireball(e, x, y) or try_melee(e, x, y)
    e:on_tick()
end

-- EnemyAI_$ROUTINE_A, each tick
local function tick(e)
    e.gravity = false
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
        chase(e)
    elseif state & 0x0F <= 2 then
        cast(e)
    else
        swing(e)
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B): back to chasing
return ai.define("$ROUTINE", {tick = tick, reset = common.start_chase})
