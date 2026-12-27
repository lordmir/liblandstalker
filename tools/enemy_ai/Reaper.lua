-- ai_api: 13
-- $ROUTINE: the AI of the reapers (code/gamelogic/ai/enemies/reaper1.asm, reaper2.asm and
-- reaper3.asm: one code, their values differ). The canonical body (liblandstalker's): its values are
-- $ROUTINE.yaml's, P. A caster that stays hidden (IF_NO_DRAW, lifted out of reach) while it chases:
-- it waits until the player enters its detection box, then each chase tick counts to its wait; at
-- the wait it casts where it stands if the player is in its cast box, else, hidden, rolls to
-- teleport behind the player (facing their back) or in front of them (facing them): its spot a
-- distance from the player's centre along their facing, on its floor, kept if it fits
-- (ValidateSpritePosition), else it goes back and chases again. The cast (state $20) shows it on its
-- floor, loads the fireball's flames and colours and throws one (SpawnSmallProjectile). The state
-- codes ($10, $20 to $22), the facing masks and turns ($C0, $80) and the bit numbers are the code's,
-- not values.
local P = ...
local common = ai.common
-- The facings as the fields have them, and as RotationAndSize's top bits count them (0-3)
local FACINGS = {"NE", "SE", "SW", "NW"}
local FACING = {NE = 0, SE = 1, SW = 2, NW = 3}

-- Hidden: IF_NO_DRAW, Z and HitBoxZEnd out of reach
local function hide(e, h)
    e.no_draw = true
    e.z = h.z
    e.z_end = h.z_end
end

-- _tryCastInPlace: in its box, the cast (state $20), its count from 0
local function try_cast_in_place(e, x, y)
    local c = P.cast_in_place
    if not e:player_in_range(x, y, c.box.ahead, c.box.behind, c.box.side) then return false end
    e.ai_state = 0x20
    e:load_behaviour(c.behaviour)
    e.ai_counter = 0
    return true
end

-- _tryTeleportBehind (state $21), _tryTeleportFront (state $22, AnimPhase from 0): a roll each
local function try_teleport(e, t, state)
    if ai.random(t.odds) > t.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(t.behaviour)
    if state == 0x22 then e.anim_phase = 0 end
    return true
end

-- _teleportPlace: the spot the distance from the player's centre along `towards` (a facing 0-3),
-- its X and Y and their sub-positions, Z on its floor (HitBoxZEnd z_end above it, which the box's
-- CalcSpriteHitbox works out again), then ValidateSpritePosition. Blocked: X, Y and the subs back,
-- hidden, the box worked out again, and the chase again. Placed: Action1's jump bit (ACTB_JUMP), the
-- facing alone the player's turned by turn quarters (eor.b d1: $80, two, or none), the cast (state
-- $20) from 0.
local function teleport_place(e, towards, turn)
    local s = P.spot
    local old_x, old_y = e.fine_x, e.fine_y
    local x, y = player.centre_x, player.centre_y
    if towards == 0 then
        y = (y - s.ne) & 0xFFFF
    elseif towards == 1 then
        x = (x + s.se) & 0xFFFF
    elseif towards == 2 then
        y = (y + s.sw) & 0xFFFF
    else
        x = (x - s.nw) & 0xFFFF
    end
    e:set_position(x, y)
    local floor = e.floor
    e.z = floor
    e.z_end = (floor + s.z_end) & 0xFFFF
    e:calc_hitbox()
    if not e:position_valid() then
        e:set_position(old_x, old_y)
        e.z = P.fail.z
        e.z_end = P.fail.z_end
        e:calc_hitbox()
        common.start_chase(e)
        return
    end
    e.action = e.action | 0x20
    e:set_facing(FACINGS[((FACING[player.facing] + turn) & 3) + 1])
    e.ai_state = 0x20
    e.ai_counter = 0
end

-- _cast (state $20): shown on its floor, then no tick. Its count steps; at effect_at the windup
-- pose and the fireball's flames loaded at VRAM $9880 (LoadMagicSwordEffect, the code's address);
-- at palette_at the fireball's colours (LoadProjectilePalette); at throw_at exactly the throw pose
-- and the fireball (SpawnSmallProjectile): with no slot free, the cast ends at once; past it the
-- recovery pose until end, when it chases again
local function cast(e)
    local c = P.cast
    e.no_draw = false
    local floor = e.floor
    e.z = floor
    e.z_end = (floor + c.z_end) & 0xFFFF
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

-- The chase (state $10)
local function chase(e)
    if player.hurt_timer ~= 0 then
        common.run_chase(e)
        return
    end
    local x, y = e.centre_x, e.centre_y
    local h = P.hide
    local count = (e.ai_counter + h.step) & 0xFF
    e.ai_counter = count
    if count < h.wait then
        -- _stayHidden: no tick
        hide(e, P.wait)
        return
    end
    e.ai_counter = 0
    if not try_cast_in_place(e, x, y) then
        hide(e, h)
        local _ = try_teleport(e, P.behind, 0x21) or try_teleport(e, P.front, 0x22)
    end
    e:on_tick()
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
        chase(e)
    else
        -- _attackStates: AnimPhase cleared, then the cast, or the teleport behind or in front
        e.anim_phase = 0
        local sub = state & 0x0F
        if sub == 0 then
            cast(e)
        elseif sub == 1 then
            -- behind: towards the player's facing turned (eori.b #DIR_FLIP), facing as they do
            teleport_place(e, (FACING[player.facing] + 2) & 3, 0)
        else
            -- in front: towards their facing, facing them (d1 $80)
            teleport_place(e, FACING[player.facing], 2)
        end
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B): back to chasing
return ai.define("$ROUTINE", {tick = tick, reset = common.start_chase})
