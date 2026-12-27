-- ai_api: 13
-- Ninja3: the AI of SPR_NINJA3 (code/gamelogic/ai/enemies/ninja3.asm). The canonical body
-- (liblandstalker's): its values are Ninja3.yaml's, P. Ninja2's sword fighter with two teleports for
-- its retreat and its leap: each chase tick it tries a stance from a band ahead, a teleport behind the
-- player and one in front of them (each from a nearer band), each on a roll (random(odds) at most
-- max_roll), then a slash at close range, leaping (random(odds) below split) or advancing. A teleport
-- (states $21, $22) puts it the spot's distance from the player's centre, behind them facing as they
-- do or in front facing them, if it fits (ValidateSpritePosition), and slashes (state $23); else it
-- goes back and chases again. The state codes ($10, $20 to $24), the masks and the facing turns ($80)
-- are the code's, not values.
local P = ...
local common = ai.common
local FACINGS = {"NE", "SE", "SW", "NW"}
local FACING = {NE = 0, SE = 1, SW = 2, NW = 3}

-- A banded move: in the box, then random(odds) at most max_roll; the state set and the move's
-- script loaded. True when taken.
local function try_band(e, x, y, m, state)
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- _tryStance (state $20): its count (AnimPhase) from 0
local function try_stance(e, x, y)
    if not try_band(e, x, y, P.stance, 0x20) then return false end
    e.anim_phase = 0
    return true
end

-- _tryTeleportBehind (state $21), _tryTeleportFront (state $22, AnimPhase from 0): banded moves
local function try_front(e, x, y)
    if not try_band(e, x, y, P.front, 0x22) then return false end
    e.anim_phase = 0
    return true
end

-- _tryMelee: leaping (state $23) if random(odds) is below split, else advancing (state $24); the
-- slash's count from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.leap_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- The stance (state $20): no tick. Ninja1's: back to chasing once the player leaves its band or the
-- count reaches give_up; each time the count's low four bits come to flip_at, Action1 the hold's
-- action and PrevAction the pose's frame
local function stance(e)
    local h = P.hold
    if not e:player_in_range(e.centre_x, e.centre_y, h.box.ahead, h.box.behind, h.box.side) then
        return common.start_chase(e)
    end
    local phase = (e.anim_phase + h.step) & 0xFF
    e.anim_phase = phase
    if phase == h.give_up then return common.start_chase(e) end
    if phase & 0x0F ~= h.flip_at then return end
    e.action = (e.action & 0xFF00) | h.action
    e.previous_action = ((((phase & 0x10) + h.pose) & 0xFF) << 2) & 0xFF
end

-- _teleportPlace (states $21, $22): no tick. X, Y and their subs kept; the spot the distance from
-- the player's centre along `towards` (X, SubX, Y, SubY from it), the box worked out
-- (CalcSpriteHitbox), then ValidateSpritePosition. Blocked: X, Y and the subs back, the box again,
-- and the chase again. Placed: Action1's jump bit (ACTB_JUMP), the facing alone the player's turned
-- by turn quarters (eor.b d1: $80, two, or none), the slash (state $23).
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
    e:calc_hitbox()
    if not e:position_valid() then
        e:set_position(old_x, old_y)
        e:calc_hitbox()
        return common.start_chase(e)
    end
    e.action = e.action | 0x20
    e:set_facing(FACINGS[((FACING[player.facing] + turn) & 3) + 1])
    e.ai_state = 0x23
end

-- The slash (states $23 on): Ninja1's. The windup pose until windup_end, then the hit box live
-- with the strike pose each tick; back to chasing at slash_end exactly. Its script ticks but on the
-- tick it ends.
local function slash(e)
    local s = P.slash
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase >= s.windup_end then
        e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
        e.action = s.strike_action
        if phase == s.slash_end then return common.start_chase(e) end
    end
    e:on_tick()
end

-- EnemyAI_Ninja3_A, each tick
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
        if player.hurt_timer ~= 0 then
            common.run_chase(e)
            return
        end
        local x, y = e.centre_x, e.centre_y
        local _ = try_stance(e, x, y) or try_band(e, x, y, P.behind, 0x21) or try_front(e, x, y) or try_melee(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            stance(e)
        elseif sub == 1 then
            -- behind: towards the player's facing turned (eori.b #DIR_FLIP), facing as they do
            teleport_place(e, (FACING[player.facing] + 2) & 3, 0)
        elseif sub == 2 then
            -- in front: towards their facing, facing them (d1 $80)
            teleport_place(e, FACING[player.facing], 2)
        else
            slash(e)
        end
    end
end

-- EnemyAI_Ninja3_B (behaviour command $2B): back to chasing
return ai.define("Ninja3", {tick = tick, reset = common.start_chase})
