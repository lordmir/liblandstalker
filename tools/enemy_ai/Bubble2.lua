-- ai_api: 11
-- Bubble2: the AI of SPR_BUBBLE2 (code/gamelogic/ai/enemies/bubble2.asm). The canonical body
-- (liblandstalker's): its values are Bubble2.yaml's, P. As Bubble1, but its moves are hops: while its
-- script has stopped (its BehavParam word 0), each tick it rolls random(odds) and tests the roll's low
-- byte (cmpi.b): below hop_below it hops (a second roll's low byte below split the hop's script, else
-- the brief one's), below wobble_below it wobbles in place (state $10); and while it is in the air
-- (Action1's jump or fall bit) its pose is the rise's or the fall's. The state codes (0, $10), the bit
-- numbers and the masks are the code's, not values.
local P = ...

-- EnemyAI_Bubble2 (the B routine): back to idle (the idle script, state 0, the hurt flag cleared)
local function reset(e)
    e:load_behaviour(P.idle.behaviour)
    e.ai_state = 0x00
    e.hurt = false
end

-- _airPose: the script ticks; rising (ACT_JUMP, Action1 bit 5) or falling (ACT_FALL, bit 4), the
-- air's pose after it
local function air_pose(e)
    local action = e.action
    e:on_tick()
    if action & 0x20 ~= 0 then
        e.action = P.air.rise_action
    elseif action & 0x10 ~= 0 then
        e.action = P.air.fall_action
    end
end

-- The wobble (state $10): the count (AnimPhase) steps; the pose for its bit 2 (pose, or the pose
-- after it); at stop_at the action cleared, PrevAction set (the pose reset next frame) and back to
-- idle; no tick
local function wobble(e)
    local w = P.wobble
    local phase = (e.anim_phase + w.step) & 0xFF
    e.anim_phase = phase
    e.action = (((phase & 0x04) << 6) + w.pose) & 0xFFFF
    if phase < w.stop_at then return end
    e.action = 0
    e.previous_action = w.previous_action
    e.ai_state = 0x00
end

-- EnemyAI_Bubble2_A, each tick
local function tick(e)
    if not e.hurt then
        local state = e.ai_state
        if state == 0 then
            if e.behaviour_param == 0 and e.behaviour_command == 0 then
                local i = P.idle
                local roll = ai.random(i.odds) & 0xFF
                if roll < i.hop_below then
                    -- _pickHop: the hop's script, or the brief one's
                    local h = P.hop
                    local behaviour = h.behaviour
                    if ai.random(h.odds) & 0xFF >= h.split then
                        behaviour = h.brief_behaviour
                    end
                    e:load_behaviour(behaviour)
                elseif roll < i.wobble_below then
                    e.ai_state = 0x10
                    e.anim_phase = 0
                    return
                else
                    return
                end
            end
            return air_pose(e)
        elseif state == 0x10 then
            return wobble(e)
        end
    end
    e:on_tick()
end

-- EnemyAI_Bubble2_B (behaviour command $2B): back to idle
return ai.define("Bubble2", {tick = tick, reset = reset})
