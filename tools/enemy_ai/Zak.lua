-- ai_api: 14
-- Zak: the AI of SPR_ZAK (code/gamelogic/ai/enemies/zak.asm). The canonical body (liblandstalker's): its
-- values are Zak.yaml's, P; the chase idioms ai_common's. He waits on his placed script until the
-- player enters his detection box, then chases (FallRate bit 0 set: a bset #8 on memory, its bit number
-- taken mod 8). Each chase tick (the player not already hurt: then ai_common's run_chase) he tries the
-- boomerang (state $25), the fly-up (state $20: in the outer box, not the inner), the leaping slash
-- ($21), the advancing slash ($22) and point-blank the slash, standing ($23) or leaping ($24) on a
-- split roll. The fly-up rises with gravity off for its count (Z and HitBoxZEnd up each tick), cycling
-- the action words ((AICounter & $E) << 7), turned to the player, a wing beat each tick (SND_Slash1);
-- then the drop: gravity back on, on its first tick the fall sound and the commit height rolled (kept in
-- RepeatPtr's high word, as the game keeps it); while higher than the player by more than it he snaps
-- onto the player's X and Y (Player_X's long: X, Y, SubX, SubY) and his box follows, below it the dive
-- pose; landed (Action1's airborne bits clear), a thud (SND_LadderClimb) and the chase again. The
-- slashes count AnimPhase, their box live from strike_at to end (the standing one runs no tick); the
-- boomerang counts AICounter: at its throw the sound (SND_Slash2), the projectile (SpawnSmallProjectile)
-- with its own tiles, speed and script. His B routine chases, then flies up. The state codes ($10, $20
-- to $25), the masks, the action cycle's shift and the sounds are the code's, not values.
local P = ...
local common = ai.common

-- _startChase: FallRate's bit 0, then StartEnemyChase (ai_common's)
local function start_chase(e)
    e.fall_rate = e.fall_rate | 0x01
    common.start_chase(e)
end

-- _startFlyUp: state $20 on its script, the count from 0
local function start_fly_up(e)
    e.ai_state = 0x20
    e:load_behaviour(P.fly_up.behaviour)
    e.ai_counter = 0
    return true
end

-- EnemyAI_Zak (the B routine)
local function reset(e)
    start_chase(e)
    start_fly_up(e)
end

local function in_box(e, x, y, b)
    return e:player_in_range(x, y, b.ahead, b.behind, b.side)
end

-- A roll of odds no more than max_roll (cmpi.w #max,d7; bhi: a miss)
local function roll(t)
    return ai.random(t.odds) <= t.max_roll
end

-- _tryBoomerang (state $25, its count from 0)
local function try_boomerang(e, x, y)
    local b = P.boomerang
    if not in_box(e, x, y, b.box) or not roll(b) then return false end
    e.ai_state = 0x25
    e:load_behaviour(b.behaviour)
    e.ai_counter = 0
    return true
end

-- _tryFlyUp: in the outer box, not in the inner
local function try_fly_up(e, x, y)
    local f = P.fly_up
    if not in_box(e, x, y, f.outer) or in_box(e, x, y, f.inner) or not roll(f) then return false end
    return start_fly_up(e)
end

-- _tryLeapSlash ($21), _tryAdvanceSlash ($22): the script alone
local function try_slash(e, x, y, t, state)
    if not in_box(e, x, y, t.box) or not roll(t) then return false end
    e.ai_state = state
    e:load_behaviour(t.behaviour)
    return true
end

-- _tryMelee: standing ($23) below the split, else leaping ($24); AnimPhase from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not in_box(e, x, y, m.box) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.stand_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.leap_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- _idle (state 0): its script ticks, then the detection box
local function idle(e)
    e:on_tick()
    local d = P.detect
    if e:player_in_range(e.centre_x, e.centre_y, d.ahead, d.behind, d.side) then
        start_chase(e)
    end
end

-- _chase (state $10)
local function chase(e)
    if player.hurt_timer ~= 0 then
        common.run_chase(e)
        return
    end
    local x, y = e.centre_x, e.centre_y
    local _ = try_boomerang(e, x, y) or try_fly_up(e, x, y) or try_slash(e, x, y, P.leap_slash, 0x21) or
                  try_slash(e, x, y, P.advance_slash, 0x22) or try_melee(e, x, y)
    e:on_tick()
end

-- _diveTrack: the count held, gravity on; landed, the thud and the chase; above the commit height,
-- onto the player's X and Y; below it, the dive pose. No tick.
local function dive_track(e)
    local d = P.dive
    e.ai_counter = (e.ai_counter - d.step_back) & 0xFF
    e.gravity = true
    if (e.action & 0x30) == 0 then
        ai.sound(0x5E)
        start_chase(e)
        return
    end
    if ((player.z + e.repeat_word) & 0xFFFF) >= e.z then
        e.action = d.commit_action
        return
    end
    e:set_position(player.fine_x, player.fine_y)
    e:calc_hitbox()
end

-- _dive: gravity on; its first tick the fall sound and the commit height (tst.b d7). No tick.
local function dive(e)
    local d = P.dive
    e.gravity = true
    if e.ai_counter ~= d.at then
        dive_track(e)
        return
    end
    ai.sound(0x54)
    local high = (ai.random(d.odds) & 0xFF) ~= 0
    e.repeat_word = high and d.high or d.low
end

-- _flyUp (state $20)
local function fly_up(e)
    local f = P.fly
    local count = (e.ai_counter + f.step) & 0xFF
    e.ai_counter = count
    if count > f.rise_end then
        dive(e)
        return
    end
    e.gravity = false
    e.z = (e.z + f.rise) & 0xFFFF
    e.z_end = (e.z_end + f.rise_top) & 0xFFFF
    e.action = (count & 0x0E) << 7
    e:set_facing(e:direction_to_player())
    ai.sound(0x77)
    e:on_tick()
end

-- _slashStand (no tick) and _slash (its script ticks): the windup, then the box live and the strike
-- pose from strike_at; at end the chase (no tick)
local function slash(e, s, ticks)
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase >= s.strike_at then
        local b = s.hit_box
        e:try_hit_player(b.reach, b.behind, b.side)
        e.action = s.strike_action
        if phase == s["end"] then
            start_chase(e)
            return
        end
    end
    if ticks then e:on_tick() end
end

-- _boomerang (state $25 and the codes past $24): no tick
local function boomerang(e)
    local t = P.throw
    e.action = t.windup_action
    local count = (e.ai_counter + t.step) & 0xFF
    e.ai_counter = count
    if count < t.at then return end
    if count > t.at then
        -- _boomerangRecover
        e.action = t.recover_action
        if count == t["end"] then start_chase(e) end
        return
    end
    e.action = t.action
    ai.sound(0x78)
    local thrown, boomerang_sprite = e:spawn_projectile(t.projectile, t.strength)
    if not thrown then return end
    boomerang_sprite.tile_source = t.tiles
    boomerang_sprite.speed = t.speed
    boomerang_sprite:load_behaviour(t.behaviour)
end

-- EnemyAI_Zak_A
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        idle(e)
        return
    end
    if state == 0x10 then
        chase(e)
        return
    end
    local sub = state & 0x0F
    if sub == 0 then
        fly_up(e)
    elseif sub == 1 or sub == 2 or sub == 4 then
        slash(e, P.slash, true)
    elseif sub == 3 then
        slash(e, P.stand_slash, false)
    else
        boomerang(e)
    end
end

return ai.define("Zak", {tick = tick, reset = reset})
