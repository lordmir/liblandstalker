-- ai_api: 13
-- $ROUTINE: the AI of a ghost (code/gamelogic/ai/enemies/ghost2.asm, SPR_GHOST2's Ghost2; ghost3.asm,
-- Ghost3: the same code, each with its own values). The canonical body (liblandstalker's): its values
-- are $ROUTINE.yaml's, P. A drainer: it materialises where it spawned (its attack poses in turn), then
-- chases; each chase tick, the player in its box and their feet below its top's reach, it grabs them
-- (random(odds) below grab_below) or strikes and vanishes. The grab holds them (their hurt timer kept
-- from 0) while they stay in its box, drains amount from their health at its first tick (a sound), and
-- lets go wait ticks later; their health gone, they faint (PlayerDeath). The vanish's box hits each
-- tick until it is gone (MoveSpriteOffscreen: parked at $7F; a ghost generator in the room brings it
-- back, CheckRespawnGhost, the engine's). Its B routine materialises it again if its pose is to be
-- reset (AnimCtrl's AC_FRAME_DIRTY: a respawn's), else it chases. The state codes ($10, $20 to $22) and
-- the masks are the code's, not values.
local P = ...

-- _startChase: the chase script, the chase state ($10), the hurt flag cleared, its count 0
local function start_chase(e)
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
    e.anim_phase = 0
end

-- _startMaterialise: the materialise's script, state $20, the hurt flag cleared, its count from 0
local function start_materialise(e)
    e:load_behaviour(P.materialise.behaviour)
    e.ai_state = 0x20
    e.hurt = false
    e.anim_phase = 0
end

-- EnemyAI_$ROUTINE (the B routine, and a stray state): materialising if its pose is to be reset, else
-- chasing
local function reset(e)
    if e.frame_dirty then
        start_materialise(e)
    else
        start_chase(e)
    end
end

-- _tryGrab: the player in the box, their feet (Player_Z) below its top (HitBoxZEnd) by less than
-- reach (words); random(odds) below grab_below grabs (state $21, the count and the drain's counter from
-- 0), else the vanish (state $22, its count from 0)
local function try_grab(e, x, y)
    local g = P.grab
    if not e:player_in_range(x, y, g.box.ahead, g.box.behind, g.box.side) then return end
    if (e.z_end - player.z) & 0xFFFF >= g.reach then return end
    if ai.random(g.odds) < g.grab_below then
        e.ai_state = 0x21
        e:load_behaviour(g.behaviour)
        e.anim_phase = 0
        e.ai_counter = 0
        return
    end
    e.ai_state = 0x22
    e:load_behaviour(g.vanish_behaviour)
    e.anim_phase = 0
end

-- The materialise (state $20): its count steps, its poses in turn at each mark; at the last, chasing
-- (no tick)
local function materialise(e)
    local m = P.materialising
    e.action = m.action1
    e.anim_phase = (e.anim_phase + m.step) & 0xFF
    if e.anim_phase < m.action2_at then return end
    e.action = m.action2
    if e.anim_phase < m.action3_at then return end
    e.action = m.action3
    if e.anim_phase < m.action4_at then return end
    e.action = m.action4
    if e.anim_phase < m.end_at then return end
    e:load_behaviour(m.chase_behaviour)
    e.ai_state = 0x10
end

-- The grab (state $21): it lets go (chasing) if the player is collapsing (g_PlayerAnimation) or leaves
-- its box; else it holds them (their hurt timer 1 if it was 0), and at its counter's 0 drains them (a
-- sound, RemoveHealth of amount: their health gone, the player shown and fainting, PlayerDeath). The
-- counter steps; at wait or past it, chasing. (After a drain the wait is compared with the amount's low
-- byte, the player's struct in a5: if that byte reaches the wait, _startChase runs on the player.)
local function drain(e)
    local d = P.draining
    if player.special_animation ~= 0 then
        reset(e)
        return
    end
    if player.hurt_timer == 0 then player.hurt_timer = 1 end
    if not e:player_in_range(e.centre_x, e.centre_y, d.hold_box.ahead, d.hold_box.behind, d.hold_box.side) then
        start_chase(e)
        return
    end
    local count = e.ai_counter
    e.ai_counter = (count + d.step) & 0xFF
    local held = e
    if count == 0 then
        ai.sound(0x5C) -- SND_GhostAbsorbHP
        held = player
        count = d.amount & 0xFF
        if ai.remove_health(d.amount) == 0 then
            player.no_draw = false
            player.faint()
            return
        end
    end
    if count >= d.wait then start_chase(held) end
end

-- The vanish (state $22): its box hits each tick, the vanish's pose; its count steps; at fade_at the
-- sound; at gone_at or past it, it goes (MoveSpriteOffscreen), then the B routine's choice
local function vanish(e)
    local v = P.vanishing
    e:try_hit_player(v.hit_box.reach, v.hit_box.behind, v.hit_box.side)
    e.action = v.action
    e.anim_phase = (e.anim_phase + v.step) & 0xFF
    if e.anim_phase >= v.gone_at then
        e:move_offscreen()
        reset(e)
        return
    end
    if e.anim_phase == v.fade_at then ai.sound(0x66) end -- SND_EnemyDie1
end

-- EnemyAI_$ROUTINE_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0 then
        start_materialise(e)
    elseif state == 0x10 then
        try_grab(e, e.centre_x, e.centre_y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            materialise(e)
        elseif sub == 1 then
            drain(e)
        elseif sub == 2 then
            vanish(e)
        else
            reset(e)
        end
    end
end

-- EnemyAI_$ROUTINE_B (behaviour command $2B)
return ai.define("$ROUTINE", {tick = tick, reset = reset})
