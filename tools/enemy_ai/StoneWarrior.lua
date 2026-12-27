-- ai_api: 14
-- StoneWarrior: the AI of SPR_STONEWARRIOR1 and SPR_STONEWARRIOR2, the stone and the gold warrior
-- (code/gamelogic/ai/enemies/stonewarrior.asm: both types' entries route here). The canonical body
-- (liblandstalker's): its values are StoneWarrior.yaml's, P. It waits for the player in its
-- detection box, then chases; each chase tick (unless the player is still hurt: the chase script
-- again) it may start the far quake (the player in the outer box but not the inner one, then a
-- rare roll), else close in (the melee box) it pounces or quakes, by a roll. The pounce (its
-- script, invulnerable while airborne) lands with a thud, then the screen shakes. The quake raises
-- the hammer, swings it down (its count stepping twice a tick from raise_end), the hit box live
-- from thud_at, and at shake_at the screen shakes (ScreenShake: its 128 VBlanks inside the call)
-- and a player standing on the floor, not hurt, is stunned (PlaybackInput of the stun sequence).
-- Its B routine (RunSpecialAI: the gold warrior's entrance) turns it round and pounces. The state
-- codes ($10, $20, $23, $24), the masks and the thud's sound ($58, SND_DoorLock) are the code's.
local P = ...
local common = ai.common

-- Facings turned round (eori.b #DIR_FLIP,RotationAndSize(a5))
local FLIP = {NE = "SW", SE = "NW", SW = "NE", NW = "SE"}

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

-- _startPounce: the pounce (state $23)
local function start_pounce(e)
    return take(e, 0x23, P.pounce.behaviour)
end

-- _tryQuakeFar: in the outer box, outside the inner one, then random(odds) at most max_roll: the
-- quake (state $24)
local function try_far_quake(e, x, y)
    local q = P.far_quake
    if not in_box(e, x, y, q.outer) then return false end
    if in_box(e, x, y, q.inner) then return false end
    if ai.random(q.odds) > q.max_roll then return false end
    return take(e, 0x24, q.behaviour)
end

-- _tryMelee: in the melee box, random(odds) below split the pounce, else the quake
local function try_melee(e, x, y)
    local m = P.melee
    if not in_box(e, x, y, m.box) then return false end
    if ai.random(m.odds) < m.split then
        return start_pounce(e)
    end
    return take(e, 0x24, m.quake_behaviour)
end

-- _chase: the player hurt, the chase script again (RunChaseBehaviour); else the far quake, the
-- melee; this tick's OnTick either way
local function chase(e)
    if player.hurt_timer ~= 0 then
        common.run_chase(e)
        return
    end
    local x, y = e.centre_x, e.centre_y
    if not try_far_quake(e, x, y) then
        try_melee(e, x, y)
    end
    e:on_tick()
end

-- _slam (state $23): invulnerable while airborne (Action1's jump or fall bit), ticking; landed, the
-- count on, at thud_at the thud and the landing pose (no tick), after it the screen shakes and the
-- chase again
local function slam(e)
    e.invulnerable = false
    if e.action & 0x30 ~= 0 then
        e.invulnerable = true
        e:on_tick()
        return
    end
    local s = P.slam
    local count = (e.ai_counter + s.step) & 0xFF
    e.ai_counter = count
    if count == s.thud_at then
        ai.sound(0x58)
        e.action = s.pose
        return
    end
    ai.screen_shake()
    common.start_chase(e)
end

-- _quake (state $24): the raise pose, the count on; from raise_end the swing pose and the count on
-- again; at thud_at the thud; from it the hit box live and the down pose; at shake_at the screen
-- shakes and a player on the floor, not hurt, is stunned; past end the chase. No tick.
local function quake(e)
    local q = P.quake
    e.action = q.raise_action
    local count = (e.ai_counter + q.step) & 0xFF
    e.ai_counter = count
    if count < q.raise_end then return end
    e.action = q.swing_action
    count = (count + q.swing_step) & 0xFF
    e.ai_counter = count
    if count < q.thud_at then return end
    if count == q.thud_at then ai.sound(0x58) end
    e:try_hit_player(q.hit_box.reach, q.hit_box.behind, q.hit_box.side)
    e.action = q.down_action
    if count == q.shake_at then
        ai.screen_shake()
        if player.on_floor and player.hurt_timer == 0 then
            e:play_input(q.stun)
        end
        return
    end
    if count >= q.end_at then
        common.start_chase(e)
    end
end

-- EnemyAI_StoneWarrior_A, each tick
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
        -- _pounceLand: landed, the chase; else the tick
        if e.action & 0x30 == 0 then
            common.start_chase(e)
            return
        end
        e:on_tick()
    elseif sub <= 2 then
        e:on_tick()
    elseif sub == 3 then
        slam(e)
    else
        quake(e)
    end
end

-- EnemyAI_StoneWarrior_B (RunSpecialAI): the chase, turned round, then the pounce
local function reset(e)
    common.start_chase(e)
    e:set_facing(FLIP[e.facing])
    start_pounce(e)
end

return ai.define("StoneWarrior", {tick = tick, reset = reset})
