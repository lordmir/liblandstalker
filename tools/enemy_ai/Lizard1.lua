-- ai_api: 10
-- Lizard1: the AI of SPR_LIZARD1 (code/gamelogic/ai/enemies/lizard1.asm). The canonical body
-- (liblandstalker's): its values are Lizard1.yaml's, P. A sword fighter: it waits until the player
-- enters its detection box, then chases; each chase tick it tries a menacing pause, a pounce and an
-- advance with the deep slash, each when the player is in a band ahead of it (a box whose behind is
-- negative: the band's near edge), then point-blank the deep slash or the second, shorter one, both
-- standing. The state codes ($10, $20 to $24) and the masks are the code's, not values.
local P = ...
local common = ai.common

-- A band move: the player in its box, then random(odds) at most max_roll. True when taken (the
-- state set and the move's script loaded).
local function try_band(e, x, y, m, state)
    local b = m.box
    if not e:player_in_range(x, y, b.ahead, b.behind, b.side) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    e.ai_state = state
    e:load_behaviour(m.behaviour)
    return true
end

-- Point-blank: the deep slash (state $23) if random(odds) is below split, else the second slash
-- (state $24); the slash's count (AnimPhase) starts from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.slash_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.slash2_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- A slash (s: advance_slash, slash or slash2): the windup pose until windup_end, then the hit box
-- live with the strike pose each tick; true once it is over (swing_end or past it)
local function slash(e, s)
    e.action = s.windup_action
    local phase = (e.anim_phase + s.step) & 0xFF
    e.anim_phase = phase
    if phase < s.windup_end then return false end
    e:try_hit_player(s.hit_box.reach, s.hit_box.behind, s.hit_box.side)
    e.action = s.strike_action
    return phase >= s.swing_end
end

-- EnemyAI_Lizard1_A, each tick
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
        local _ = try_band(e, x, y, P.pause, 0x20) or try_band(e, x, y, P.pounce, 0x21)
            or try_band(e, x, y, P.advance, 0x22) or try_melee(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            -- The pause: its script ticks
            e:on_tick()
        elseif sub == 1 then
            -- The pounce: back to chasing once it is no longer in the air (contact does the damage)
            if e.action & 0x30 == 0 then
                common.start_chase(e)
                return
            end
            e:on_tick()
        elseif sub == 2 then
            -- The advancing deep slash: the advance's script walks it on
            if slash(e, P.advance_slash) then
                common.start_chase(e)
                return
            end
            e:on_tick()
        elseif sub == 3 then
            -- The deep slash, standing: no script tick
            if slash(e, P.slash) then common.start_chase(e) end
        else
            -- The second slash (4 and the rest), standing
            if slash(e, P.slash2) then common.start_chase(e) end
        end
    end
end

-- EnemyAI_Lizard1_B (behaviour command $2B): back to chasing
return ai.define("Lizard1", {tick = tick, reset = common.start_chase})
