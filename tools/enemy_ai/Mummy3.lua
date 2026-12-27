-- ai_api: 13
-- Mummy3: the AI of SPR_MUMMY3 (code/gamelogic/ai/enemies/mummy3.asm). The canonical body
-- (liblandstalker's): its values are Mummy3.yaml's, P. A drainer: it waits until the player enters its
-- detection box, then chases; each chase tick (the player not hurt) it tries three moves in turn: a
-- waiting rush and a rush, each from a box on a roll (random(odds) at most max_roll), then at
-- point-blank range, the player's feet below its top's reach, a slash (random(odds) below split) or a
-- grab. (The code has a pause move as Mummy1's, which nothing calls.) The grab holds them (their hurt
-- timer kept from 0) while they stay in its box, draining amount from their health (a sound) every wait
-- + 1 ticks; their health gone, they faint (PlayerDeath). (After a drain the wait is compared with the
-- amount's low byte, the player's struct in a5: with the stock values it reaches the wait, so the
-- grab's restart runs on the player.) Killed, it rises again in the game's _MummyRevive
-- (ProcessDeadEnemies), whose end runs its B routine. The state codes ($10, $20 to $24) and the masks
-- are the code's, not values.
local P = ...

-- EnemyAI_Mummy3 (the B routine, and each move's end): the chase script, the chase state ($10), the
-- hurt flag cleared, its count 0
local function start_chase(e)
    e:load_behaviour(P.chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
    e.anim_phase = 0
end

-- _restartDrain: the grab's script again, state $24, the hurt flag cleared, its count 0
local function restart_drain(e)
    e:load_behaviour(P.draining.restart_behaviour)
    e.ai_state = 0x24
    e.hurt = false
    e.anim_phase = 0
end

-- A move from a box on a roll (state, its script; the count left as it is)
local function try_move(e, x, y, m, state)
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- _tryMelee: the box, the player's feet (Player_Z) below its top (HitBoxZEnd) by at most reach
-- (words); random(odds) below split slashes (state $23), else grabs (state $24); the count from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if (e.z_end - player.z) & 0xFFFF > m.reach then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.slash_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.grab_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The grab (state $24 and any other): it lets go (chasing) if the player is collapsing
-- (g_PlayerAnimation) or leaves its box; else it holds them (their hurt timer 1 if it was 0), and at
-- each count of 0 drains them (a sound, RemoveHealth of amount: their health gone, the player shown and
-- fainting, PlayerDeath). The count steps; at wait or past it, the grab restarts (on the player, after
-- a drain whose amount's low byte reaches the wait)
local function drain(e)
    local d = P.draining
    if player.special_animation ~= 0 then
        start_chase(e)
        return
    end
    if player.hurt_timer == 0 then player.hurt_timer = 1 end
    if not e:player_in_range(e.centre_x, e.centre_y, d.hold_box.ahead, d.hold_box.behind, d.hold_box.side) then
        start_chase(e)
        return
    end
    local count = e.anim_phase
    e.anim_phase = (count + d.step) & 0xFF
    local held = e
    if count == 0 then
        ai.sound(0x56) -- SND_Throw
        held = player
        count = d.amount & 0xFF
        if ai.remove_health(d.amount) == 0 then
            player.no_draw = false
            player.faint()
            return
        end
    end
    if count >= d.wait then restart_drain(held) end
end

-- The slash (state $23): the windup pose to windup_end, then its box hits each tick with the strike's
-- pose; at end_at or past it, chasing
local function slash(e)
    local s = P.slashing
    e.action = s.windup_action
    e.anim_phase = (e.anim_phase + s.step) & 0xFF
    if e.anim_phase < s.windup_end then return end
    e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
    e.action = s.strike_action
    if e.anim_phase >= s.end_at then start_chase(e) end
end

-- EnemyAI_Mummy3_A, each tick
local function tick(e)
    if e.hurt then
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
            e:load_behaviour(P.chase_hurt.behaviour)
            e:on_tick()
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_move(e, x, y, P.wait_rush, 0x21) or try_move(e, x, y, P.rush, 0x22) or try_melee(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 or sub == 1 or sub == 2 then
            e:on_tick()
        elseif sub == 3 then
            slash(e)
        else
            drain(e)
        end
    end
end

-- EnemyAI_Mummy3_B (behaviour command $2B, and _MummyRevive's): chasing
return ai.define("Mummy3", {tick = tick, reset = start_chase})
