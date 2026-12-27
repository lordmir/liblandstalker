-- ai_api: 14
-- Mir: the AI of SPR_MIR (code/gamelogic/ai/enemies/mir.asm). The canonical body (liblandstalker's):
-- its values are Mir.yaml's, P. Mir hovers at a ring around the player, always turned to him (his pose
-- for the way to the player, GetDirToPlayer, drawn frozen: AnimCtrl 0): beyond the far window on
-- either axis he closes in, within the near window on both he slips away, and from the band between he
-- starts to cast (state $20, its count from 0, no tick). Any state but the hover ($10) casts, so he
-- opens with a fireball: turned to the player in the cast pose (AnimationIndex's camera bit kept, the
-- cast's animation added; AnimCtrl 1, shown), the count on AICounter, at effect_at the flames' tiles
-- (LoadMagicSwordEffect, at $9880), at palette_at their colours (LoadProjectilePalette), at throw_at
-- the fireball (SpawnSmallProjectile) thrown with his facing pointed at the player for the throw (with
-- no slot free he hovers again), past it the recovery frame until end, when he hovers. Each tick holds
-- IF_NO_ROTATE (cleared only for the pose) and clears CF_WALK_BACKWARDS. The state codes ($10, $20),
-- the masks, the AnimCtrl values and the VRAM address are the code's, not values.
local P = ...

-- EnemyAI_Mir (the B routine, a cast's end, a throw with no slot): the hover state ($10) on its
-- script, the hurt flag cleared; no tick
local function hover(e)
    e:load_behaviour(P.hover.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- Outside the window of half-width d around the player's centre on an axis (subi.w #d,d0; sub.w
-- d0,d1; cmpi.w #span,d1; bcc: an unsigned word compare)
local function outside(mine, theirs, d, span)
    return ((mine - ((theirs - d) & 0xFFFF)) & 0xFFFF) >= span
end

-- Turned to the player: his pose for the way (SetSpriteRotationAnimFlags with IF_NO_ROTATE clear)
local function face(e, way)
    e.no_rotate = false
    e:rotation_pose(way)
end

-- _hover (state $10)
local function hover_tick(e)
    face(e, e:direction_to_player())
    e.layout_dirty = true
    e.anim_ctrl = 0
    local x, y = e.centre_x, e.centre_y
    local far, near = P.far, P.near
    if outside(x, player.centre_x, far.x, far.x_span) or outside(y, player.centre_y, far.y, far.y_span) then
        -- _approach
        e:load_behaviour(P.approach.behaviour)
        e:on_tick()
        return
    end
    if outside(x, player.centre_x, near.x, near.x_span) or outside(y, player.centre_y, near.y, near.y_span) then
        -- _startCast: no tick
        e.ai_counter = 0
        e.ai_state = 0x20
        return
    end
    e:load_behaviour(P.flee.behaviour)
    e:on_tick()
end

-- _cast (every state but $10): no tick
local function cast(e)
    local c = P.cast
    e.layout_dirty = true
    face(e, e:direction_to_player())
    e.no_rotate = true
    e.animation = ((e.animation & 4) + c.animation) & 0xFFFF
    e.anim_ctrl = 1
    e.no_draw = false
    local count = (e.ai_counter + c.step) & 0xFF
    e.ai_counter = count
    e.animation_frame = c.frame
    e.action = c.windup_action
    if count == c.effect_at then
        ai.load_sword_effect(0x9880, c.effect_sword)
        return
    end
    if count == c.palette_at then
        ai.load_projectile_palette(c.palette)
        return
    end
    if count < c.throw_at then return end
    if count == c.throw_at then
        -- RotationAndSize pointed at the player for the throw, then put back
        local facing = e.facing
        e:set_facing(e:direction_to_player())
        local thrown = e:spawn_projectile(c.projectile, c.strength)
        e:set_facing(facing)
        if not thrown then hover(e) end
        return
    end
    -- _castRecover
    e.animation_frame = c.recover_frame
    e.action = c.recover_action
    if count == c["end"] then hover(e) end
end

-- EnemyAI_Mir_A
local function tick(e)
    e.no_rotate = true
    e.walk_backwards = false
    if e.hurt then
        e:on_tick()
        return
    end
    if e.ai_state == 0x10 then
        hover_tick(e)
    else
        cast(e)
    end
end

return ai.define("Mir", {tick = tick, reset = hover})
