-- ai_api: 14
-- Ifrit: the AI of SPR_IFRIT (code/gamelogic/ai/enemies/ifrit.asm). The canonical body
-- (liblandstalker's): its values are Ifrit.yaml's, P. A boss that lives in four lava pits (the
-- IfritCoordinates table: teleport.pit_0 to pit_3, X:Y cells) and never walks: each tick in its ready
-- state ($10) it drops its invulnerability and rolls for a dash (to the pit beside the one it is in
-- that its facing points at, in its dash script, invulnerable, a hop on the way), a teleport (it
-- sinks, vanishes, comes up in another pit facing the player), a single fireball or a triple one
-- (each turned to face the player first). The casts load the flames (LoadMagicSwordEffect) and the
-- glow (LoadProjectilePalette), then throw its own fireballs (FindFreeSpriteSlot: one cell ahead, the
-- diagonals a cell aside, no gravity). Hurt, it stands (its speed 0) and ticks. Its B routine resets
-- it and teleports. The state codes ($10, $21 to $24), the masks and the directions are the code's,
-- not values. (The triple's box loads, d5-d7, are dead: nothing tests them.)
local P = ...

-- _reset: its normal bank and its vulnerability back, the idle script, the ready state ($10), the
-- hurt flag cleared
local function reset_state(e)
    e.alt_anim_bank = false
    e.invulnerable = false
    e:load_behaviour(P.reset.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- _facePlayer: GetDirToPlayer's facing
local function face_player(e)
    e:set_facing(e:direction_to_player())
end

-- The X:Y word (move.w X(a5): the cells)
local function cells(e)
    return ((e.x & 0xFF) << 8) | (e.y & 0xFF)
end

-- _tryDash: random(odds) at most max_roll; from the pit it is in, the dash its facing names (none:
-- no dash)
local function try_dash(e)
    local d = P.dash
    if ai.random(d.odds) > d.max_roll then return false end
    local way = e.facing
    local at = cells(e)
    local behaviour
    if at == d.north_pit then
        behaviour = way == "SE" and d.north_se or way == "SW" and d.north_sw or nil
    elseif at == d.east_pit then
        behaviour = way == "SW" and d.east_sw or way == "NW" and d.east_nw or nil
    elseif at == d.west_pit then
        behaviour = way == "SE" and d.west_se or way == "NE" and d.west_ne or nil
    else
        behaviour = way == "NE" and d.south_ne or way == "NW" and d.south_nw or nil
    end
    if not behaviour then return false end
    e.ai_state = 0x21
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    e.invulnerable = true
    e.alt_anim_bank = true
    return true
end

-- _startTeleport (state $22, invulnerable)
local function start_teleport(e)
    e.ai_state = 0x22
    e:load_behaviour(P.teleport.behaviour)
    e.ai_counter = 0
    e.invulnerable = true
    return true
end

-- A cast (state $23 one, $24 three): its script, its count from 0, facing the player
local function start_cast(e, state, behaviour)
    e.ai_state = state
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    face_player(e)
    return true
end

-- _chooseMove: the dash, the teleport, the fireball (random(odds) below split), else the triple;
-- this tick's OnTick
local function choose_move(e)
    e.invulnerable = false
    local _ = try_dash(e)
        or (ai.random(P.teleport.odds) <= P.teleport.max_roll and start_teleport(e))
        or (ai.random(P.fireball.odds) < P.fireball.split and start_cast(e, 0x23, P.fireball.behaviour))
        or start_cast(e, 0x24, P.triple.behaviour)
    e:on_tick()
end

-- _dash (state $21): invulnerable in its second bank, the glide pose; at hop_at the hop (Z up), from
-- glide_end the mid pose, from mid_end no pose, at land_at down again (Z), then the down pose, from
-- down_end the settle pose, at end_at ready again (no tick). The tick drops AC_FRAME_DIRTY (AnimCtrl bit 7).
local function dash(e)
    local d = P.dash
    e.invulnerable = true
    e.alt_anim_bank = true
    e.action = d.glide_action
    local count = (e.ai_counter + d.step) & 0xFF
    e.ai_counter = count
    if count >= d.glide_end then
        if count == d.hop_at then
            e.action = d.hop_action
            e.z = (e.z + d.hop) & 0xFFFF
        else
            e.action = d.mid_action
            if count >= d.mid_end then
                e.action = 0
                if count >= d.land_at then
                    if count == d.land_at then
                        e.z = (e.z - d.land) & 0xFFFF
                    end
                    e.action = d.down_action
                    if count >= d.down_end then
                        e.action = d.settle_action
                        if count >= d.end_at then
                            reset_state(e)
                            return
                        end
                    end
                end
            end
        end
    end
    e:on_tick()
    e.anim_ctrl = e.anim_ctrl & 0x7F
end

-- _teleport (state $22): invulnerable, the sink pose, the count on; from sink_end the under pose;
-- at vanish_at hidden, in another pit (random(pits): the one it is in, the next), the cell's middle;
-- at surface_at facing the player, in view; past it the rise pose, at end_at ready again. No tick.
local function teleport(e)
    local t = P.teleport
    e.invulnerable = true
    e.action = t.sink_action
    local count = (e.ai_counter + t.step) & 0xFF
    e.ai_counter = count
    if count < t.sink_end then return end
    e.action = t.under_action
    if count < t.vanish_at then return end
    if count == t.vanish_at then
        e.no_draw = true
        local pits = {t.pit_0, t.pit_1, t.pit_2, t.pit_3}
        local n = ai.random(t.pits) * 2 & 0xFF
        local pit = pits[(n >> 1) + 1]
        if pit == cells(e) then
            n = (n + 2) & 0x06
            pit = pits[(n >> 1) + 1]
        end
        -- (move.w #$0808,SubX(a5): the cell's middle, the code's own)
        e:set_position((pit >> 8) * 16 + 8, (pit & 0xFF) * 16 + 8)
        e:calc_hitbox()
        return
    end
    if count < t.surface_at then return end
    if count == t.surface_at then
        face_player(e)
        e.no_draw = false
        return
    end
    e.action = t.rise_action
    if count == t.end_at then
        reset_state(e)
    end
end

-- _spawnFireball: a free slot (none: false) made the fireball with the behaviour: one cell ahead (NE
-- and SW on the Y byte alone: subq.b, addq.b), the diagonals the right then the left step from there,
-- each direction's steps its own (spawn.<way>); its sub-cell Ifrit's, facing its way, Z above
-- Ifrit's, no gravity (FallRate $80), invulnerable and hostile. The steps' signs are the code's (subi,
-- addi).
local SIGNS = {NE = {-1, 1, -1}, SE = {1, 1, -1}, SW = {1, -1, 1}, NW = {-1, -1, 1}}
local function spawn_fireball(e, behaviour)
    local s = P.spawn
    local way = e.facing
    local o = s[way:lower()]
    local sign = SIGNS[way]
    local at = cells(e)
    if way == "NE" or way == "SW" then
        at = (at & 0xFF00) | (((at & 0xFF) + sign[1] * o.ahead) & 0xFF)
    else
        at = (at + sign[1] * o.ahead) & 0xFFFF
    end
    if behaviour ~= o.straight then
        at = (at + sign[2] * o.right) & 0xFFFF
        if behaviour ~= o.right_behaviour then
            at = (at + sign[3] * o.left) & 0xFFFF
        end
    end
    return e:spawn_sprite{
        type = s.type, fine_x = (at >> 8) * 16 + (e.fine_x & 0x0F), fine_y = (at & 0xFF) * 16 + (e.fine_y & 0x0F),
        facing = way, strength = s.strength, z = (e.z + s.z) & 0xFFFF, tiles = s.tiles, behaviour = behaviour,
        speed = s.speed, gravity = false,
    }
end

-- A cast (castOne, castThree): the windup pose, the count on; at effect_at the flames' tiles
-- (LoadMagicSwordEffect, VRAM $9880); at palette_at the glow (LoadProjectilePalette); at throw_at the
-- throw pose and its fireballs (a full table, done: the single cast's one, the triple's first two;
-- the triple's third is thrown or not, bsr then rts); past it the recover pose, at end_at done. No
-- tick.
local function cast(e, c, throws, checked)
    e.action = c.windup_action
    local count = (e.ai_counter + c.step) & 0xFF
    e.ai_counter = count
    if count == c.effect_at then
        ai.load_sword_effect(0x9880, c.effect_sword)
        return
    end
    if count == c.palette_at then
        ai.load_projectile_palette(c.palette)
        return
    end
    if count < c.throw_at then return end
    local done = false
    if count == c.throw_at then
        e.action = c.throw_action
        for i, behaviour in ipairs(throws) do
            if not spawn_fireball(e, behaviour) and i <= checked then
                done = true
                break
            end
        end
        if not done then return end
    else
        e.action = c.recover_action
        done = count == c.end_at
    end
    if done then
        e.ai_counter = 0
        reset_state(e)
    end
end

-- EnemyAI_Ifrit_A, each tick
local function tick(e)
    if e.hurt then
        e.speed = 0
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        reset_state(e)
        start_teleport(e)
        return
    end
    if state == 0x10 then
        choose_move(e)
        return
    end
    local sub = state & 0x0F
    if sub == 0 then
        return
    elseif sub == 1 then
        dash(e)
    elseif sub == 2 then
        teleport(e)
    elseif sub == 3 then
        cast(e, P.cast_one, {P.cast_one.behaviour}, 1)
    else
        local c = P.cast_three
        cast(e, c, {c.straight, c.right, c.left}, 2)
    end
end

-- EnemyAI_Ifrit_B (and its first tick, state 0): reset, then the teleport
local function reset(e)
    reset_state(e)
    start_teleport(e)
end

return ai.define("Ifrit", {tick = tick, reset = reset})
