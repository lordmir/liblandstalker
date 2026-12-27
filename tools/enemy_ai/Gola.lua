-- ai_api: 14
-- Gola: the AI of SPR_GOLA (code/gamelogic/ai/enemies/gola.asm). The canonical body
-- (liblandstalker's): its values are Gola.yaml's, P. The last boss flies: its height (Z) picks its
-- moves. Each tick in its ready state (0 or $10) it tries, in turn: low (below triple.below) a triple
-- fireball on a roll; high (from quake.from) a quake on a roll; at the top (from swoop.from) a swoop
-- down at one of the room's two edges (swoop.x, swoop.y: random(sides)), facing in; a fire breath on
-- a roll; low, an advance on a roll (no tick); low, a rise (random(odds) below its reach less the
-- player's distance from the room's corner). The quake thuds and swaps the floor's tiles twice
-- (DoTileSwap: quake.start_swap, quake.shake_swap), at shake_at stuns a player on the floor, not hurt
-- (PlaybackInput of the stun sequence), then the screen shakes (ScreenShake: its 128 VBlanks inside
-- the call); the tick after, still stunned (g_ControllerPlayback), it dives at them: the cell
-- dive.back_x or back_y behind their centre, facing them (CalcSpriteHitbox's carry is always clear:
-- _diveFail never runs), then breathes fire on landing; not stunned, it resets. The breath and the
-- casts load the flames (LoadMagicSwordEffect), the glows (LoadProjectilePalette, LoadPal3Low) and
-- flash the backdrop and line 0's colour 15 (CRAM's own: the palettes in RAM keep theirs) red then
-- back, then throw its fireballs (FindFreeSpriteSlot: $1A pixels ahead of its centre, at its Z, no
-- gravity). The advance steers along the player's row or column while it throws. Its B routine
-- (RunSpecialAI: its entrance) resets it and rises. The state codes ($10, $21 to $27), the masks, the
-- directions, CRAM's entries (0 and 15) and the sounds ($77, SND_Slash1; $71, SND_Fireball1; $6E,
-- SND_Thud) are the code's, not values.
local P = ...

-- _reset: its normal bank and its vulnerability back, the idle script, the ready state ($10), the
-- hurt flag cleared, the backdrop and colour 15 (CRAM) back
local function reset_state(e)
    e.alt_anim_bank = false
    e.invulnerable = false
    e:load_behaviour(P.reset.behaviour)
    e.ai_state = 0x10
    e.hurt = false
    ai.write_cram(0, P.reset.backdrop)
    ai.write_cram(15, P.reset.colour_15)
end

-- A move: the state, its script, its count (AICounter) from 0
local function take(e, state, behaviour)
    e.ai_state = state
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    return true
end

-- _startRise: the backdrop (CRAM), the rise (state $25)
local function start_rise(e)
    ai.write_cram(0, P.rise.backdrop)
    return take(e, 0x25, P.rise.behaviour)
end

-- _tryTriple: below its height, random(odds) below split: the triple (state $27), the slash's sound
local function try_triple(e)
    local t = P.triple
    if e.z >= t.below then return false end
    if ai.random(t.odds) >= t.split then return false end
    take(e, 0x27, t.behaviour)
    ai.sound(0x77)
    return true
end

-- _tryQuake: from its height, random(odds) at most max_roll: the quake (state $21)
local function try_quake(e)
    local q = P.quake
    if e.z < q.from then return false end
    if ai.random(q.odds) > q.max_roll then return false end
    return take(e, 0x21, q.behaviour)
end

-- _trySwoop: from its height, random(sides): 0 at the west edge (X swoop.x, the player's row),
-- facing SE, its tiles mirrored; else at the south edge (the player's column, Y swoop.y), facing
-- SW; its sub-cells 0, its layout redrawn, its box worked out; then the descent (state $24)
local function try_swoop(e)
    local s = P.swoop
    if e.z < s.from then return false end
    if ai.random(s.sides) == 0 then
        e:set_position(s.x * 16, (player.y & 0xFF) * 16)
        e:set_facing("SE")
        e.hflip = true
    else
        e:set_position((player.x & 0xFF) * 16, s.y * 16)
        e:set_facing("SW")
        e.hflip = false
    end
    e.layout_dirty = true
    e:calc_hitbox()
    return take(e, 0x24, s.behaviour)
end

-- _startBreath: the breath (state $22) in the script given, the fireball's sound
local function start_breath(e, behaviour)
    take(e, 0x22, behaviour)
    ai.sound(0x71)
    return true
end

-- _tryBreath: random(odds) at most max_roll
local function try_breath(e)
    local b = P.breath
    if ai.random(b.odds) > b.max_roll then return false end
    return start_breath(e, b.behaviour)
end

-- _tryAdvance: below its height, random(odds) below split: the advance (state $23), the slash's sound
local function try_advance(e)
    local a = P.advance
    if e.z >= a.below then return false end
    if ai.random(a.odds) >= a.split then return false end
    take(e, 0x23, a.behaviour)
    ai.sound(0x77)
    return true
end

-- _tryRise: below its height, random(odds) below reach less the player's distance from the room's
-- corner (cells, bytes: X - corner_x + Y - corner_y)
local function try_rise(e)
    local r = P.rise
    if e.z >= r.below then return false end
    local roll = ai.random(r.odds)
    local distance = (player.x - r.corner_x + player.y - r.corner_y) & 0xFF
    if roll & 0xFF >= (r.reach - distance) & 0xFF then return false end
    return start_rise(e)
end

-- _think (states 0 and $10): the moves in turn; this tick's OnTick but after the advance
local function think(e)
    if try_triple(e) or try_quake(e) or try_swoop(e) or try_breath(e) then
        e:on_tick()
        return
    end
    if try_advance(e) then return end
    try_rise(e)
    e:on_tick()
end

-- _quakeDive: the player not stunned (g_ControllerPlayback 0), reset; else the cell back_x or back_y
-- behind their centre (random(sides)), facing SE or SW, its layout and pose redrawn, its box worked
-- out, the dive (state $26), lower by drop
local function quake_dive(e)
    local d = P.dive
    if ai.playback() == 0 then
        reset_state(e)
        return
    end
    local x, y = player.centre_x, player.centre_y
    local way
    if ai.random(d.sides) ~= 0 then
        x = (x - d.back_x) & 0xFFFF
        way = "SE"
    else
        y = (y - d.back_y) & 0xFFFF
        way = "SW"
    end
    e:set_position(x, y)
    e:set_facing(way)
    e.layout_dirty = true
    e.anim_ctrl = e.anim_ctrl | 0x80
    e:calc_hitbox()
    take(e, 0x26, d.behaviour)
    e.z = (e.z - d.drop) & 0xFFFF
    e.z_end = (e.z_end - d.drop_end) & 0xFFFF
end

-- _tailSwap: the thud, the floor's tiles swapped
local function tail_swap(swap)
    ai.sound(0x6E)
    ai.tile_swap(swap)
end

-- _quake (state $21): the count on; at start_at the first swap; at shake_at the stun (a player on
-- the floor, not hurt), the second swap and the shake; at dive_at the dive. No tick.
local function quake(e)
    local q = P.quake
    local count = (e.ai_counter + q.step) & 0xFF
    e.ai_counter = count
    if count == q.start_at then
        tail_swap(q.start_swap)
        return
    end
    if count == q.shake_at then
        if player.on_floor and player.hurt_timer == 0 then
            e:play_input(q.stun)
        end
        tail_swap(q.shake_swap)
        ai.screen_shake()
        return
    end
    if count == q.dive_at then
        quake_dive(e)
    end
end

-- _spawnFireball: a free slot (none: false) made the fireball with the behaviour, $1A pixels ahead
-- of its centre (spawn.<way>), facing its way, at its Z, no gravity (FallRate $80), invulnerable and
-- hostile. The steps' signs are the code's (subi, addi).
local function spawn_fireball(e, behaviour)
    local s = P.spawn
    local way = e.facing
    local x, y = e.centre_x, e.centre_y
    if way == "NE" then
        y = (y - s.ne) & 0xFFFF
    elseif way == "SE" then
        x = (x + s.se) & 0xFFFF
    elseif way == "SW" then
        y = (y + s.sw) & 0xFFFF
    else
        x = (x - s.nw) & 0xFFFF
    end
    return e:spawn_sprite{
        type = s.type, fine_x = x, fine_y = y, facing = way, strength = s.strength, z = e.z, tiles = s.tiles,
        behaviour = behaviour, speed = s.speed, gravity = false,
    }
end

-- _breath (state $22): the breath pose, the count on; at flash_at the flames, the glows and the red
-- flash (CRAM); at dark_at the glows again, dark; at spawn_at the fireball, the count from 0; the
-- tick
local function breath(e)
    local b = P.breath
    e.action = b.action
    local count = (e.ai_counter + b.step) & 0xFF
    e.ai_counter = count
    if count == b.flash_at then
        ai.load_sword_effect(0x9880, b.effect_sword)
        ai.load_projectile_palette(b.palette)
        ai.load_pal3_low()
        ai.write_cram(0, b.flash_backdrop)
        ai.write_cram(15, b.flash_colour_15)
    elseif count == b.dark_at then
        ai.load_projectile_palette(b.dark_palette)
        ai.load_pal3_low()
        ai.write_cram(0, b.dark_backdrop)
        ai.write_cram(15, b.dark_colour_15)
    elseif count == b.spawn_at then
        spawn_fireball(e, b.fireball)
        e.ai_counter = 0
    end
    e:on_tick()
end

-- _advance's _advSteer: turned (for its tick alone) along the player's column (facing SW: X) or row
-- (else: Y), towards them; level with them, no tick
local function steer(e)
    local saved = e.facing
    local way
    if saved == "SW" then
        local x, px = e.x & 0xFF, player.x & 0xFF
        if x == px then return end
        way = x > px and "NW" or "SE"
    else
        local y, py = e.y & 0xFF, player.y & 0xFF
        if y == py then return end
        way = y > py and "NE" or "SW"
    end
    e:set_facing(way)
    e:on_tick()
    e:set_facing(saved)
end

-- _advDone: its facing free again, the count 0, reset
local function advance_done(e)
    e.no_rotate = false
    e.ai_counter = 0
    reset_state(e)
end

-- _advance (state $23): the windup pose, the count on; at effect_at the flames, at palette_at the
-- glows; until throw_at steering; at it the throw pose and a fireball (none: done), steering; past
-- it the recover pose, at end_at done, else steering
local function advance(e)
    local a = P.advance
    e.action = a.windup_action
    local count = (e.ai_counter + a.step) & 0xFF
    e.ai_counter = count
    if count == a.effect_at then
        ai.load_sword_effect(0x9880, a.effect_sword)
    elseif count == a.palette_at then
        ai.load_projectile_palette(a.palette)
        ai.load_pal3_low()
    elseif count == a.throw_at then
        e.action = a.throw_action
        if not spawn_fireball(e, a.fireball) then
            advance_done(e)
            return
        end
    elseif count > a.throw_at then
        e.action = a.recover_action
        if count == a.end_at then
            advance_done(e)
            return
        end
    end
    steer(e)
end

-- _glide (states $24, $25): the tick; its script done (BehavCmd 0), reset
local function glide(e)
    e:on_tick()
    if e.behaviour_command == 0 then
        reset_state(e)
    end
end

-- _dive (state $26): the tick; its script done, the breath (its short pause)
local function dive(e)
    e:on_tick()
    if e.behaviour_command == 0 then
        start_breath(e, P.dive.breath_behaviour)
    end
end

-- _tripleFireball (state $27): the windup pose, the count on; at effect_at the flames, at
-- palette_at the glows; at throw_at the throw pose and its three fireballs (a full table at the
-- first or the second, done; the third thrown or not, bsr then rts); past it the recover pose, at
-- end_at done. No tick.
local function triple(e)
    local t = P.triple
    e.action = t.windup_action
    local count = (e.ai_counter + t.step) & 0xFF
    e.ai_counter = count
    if count == t.effect_at then
        ai.load_sword_effect(0x9880, t.effect_sword)
        return
    end
    if count == t.palette_at then
        ai.load_projectile_palette(t.palette)
        ai.load_pal3_low()
        return
    end
    if count < t.throw_at then return end
    if count == t.throw_at then
        e.action = t.throw_action
        for i, behaviour in ipairs({t.straight, t.right, t.left}) do
            if not spawn_fireball(e, behaviour) and i < 3 then
                e.ai_counter = 0
                reset_state(e)
                return
            end
        end
        return
    end
    e.action = t.recover_action
    if count == t.end_at then
        e.ai_counter = 0
        reset_state(e)
    end
end

-- EnemyAI_Gola_A, each tick: its speed first
local function tick(e)
    e.speed = P.speed
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 or state == 0x10 then
        think(e)
        return
    end
    local sub = state & 0x0F
    if sub == 0 then
        return
    elseif sub == 1 then
        quake(e)
    elseif sub == 2 then
        breath(e)
    elseif sub == 3 then
        advance(e)
    elseif sub <= 5 then
        glide(e)
    elseif sub == 6 then
        dive(e)
    else
        triple(e)
    end
end

-- EnemyAI_Gola_B (RunSpecialAI): reset, then the rise
local function reset(e)
    reset_state(e)
    start_rise(e)
end

return ai.define("Gola", {tick = tick, reset = reset})
