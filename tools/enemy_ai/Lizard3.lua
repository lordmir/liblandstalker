-- ai_api: 11
-- Lizard3: the AI of SPR_LIZARD3 (code/gamelogic/ai/enemies/lizard3.asm). The canonical body
-- (liblandstalker's): its values are Lizard3.yaml's, P. The strongest lizard fights like Skeleton3:
-- it waits until the player enters its detection box, then chases; each chase tick it tries a rush
-- that ends in a slash, a pounce that slashes in the air and a lunge (the deep box live from its
-- first tick), each when the player is in a band ahead of it (a box whose behind is negative: the
-- band's near edge), then point-blank the second slash standing or the deep slash advancing. The
-- state codes ($10, $20 to $24) and the masks are the code's, not values.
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

-- Point-blank: the second slash standing (state $23) if random(odds) is below split, else the deep
-- slash advancing (state $24); the slash's count (AnimPhase) starts from 0
local function try_melee(e, x, y)
    local m = P.melee
    if not e:player_in_range(x, y, m.box.ahead, m.box.behind, m.box.side) then return false end
    if ai.random(m.odds) < m.split then
        e.ai_state = 0x23
        e:load_behaviour(m.stand_behaviour)
    else
        e.ai_state = 0x24
        e:load_behaviour(m.advance_behaviour)
    end
    e.anim_phase = 0
    return true
end

-- A slash (s: slash or slash2): the windup pose until windup_end, then the hit box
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

-- The rush: once its walk has fewer than below ticks left (the script's count, BehavParam), the
-- deep hit box is live with the strike pose; its script ticks either way
local function rush_slash(e)
    local r = P.rush_slash
    if e.behaviour_param < r.below then
        e:try_hit_player(r.hit_box.reach, r.hit_box.behind, r.hit_box.side)
        e.action = r.strike_action
    end
    e:on_tick()
end

-- The lunge: the deep hit box live with the strike pose from its first tick, while the advance's
-- script walks it on; back to chasing at lunge_end (or past it)
local function lunge(e)
    local l = P.lunge_slash
    e:try_hit_player(l.hit_box.reach, l.hit_box.behind, l.hit_box.side)
    e.action = l.strike_action
    local phase = (e.anim_phase + l.step) & 0xFF
    e.anim_phase = phase
    if phase >= l.lunge_end then
        common.start_chase(e)
        return
    end
    e:on_tick()
end

-- EnemyAI_Lizard3_A, each tick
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
        local _ = try_band(e, x, y, P.rush, 0x20) or try_band(e, x, y, P.pounce, 0x21)
            or try_band(e, x, y, P.lunge, 0x22) or try_melee(e, x, y)
        e:on_tick()
    else
        local sub = state & 0x0F
        if sub == 0 then
            rush_slash(e)
        elseif sub == 2 then
            lunge(e)
        elseif sub == 3 then
            -- The second slash, standing: no script tick
            if slash(e, P.slash2) then common.start_chase(e) end
        else
            -- The deep slash (1: out of the pounce, in the air; 4 and the rest: advancing), the
            -- script moving it on
            if slash(e, P.slash) then
                common.start_chase(e)
                return
            end
            e:on_tick()
        end
    end
end

-- EnemyAI_Lizard3_B (behaviour command $2B): back to chasing
return ai.define("Lizard3", {tick = tick, reset = common.start_chase})
