-- ai_api: 11
-- Bubble1: the AI of SPR_BUBBLE1 (code/gamelogic/ai/enemies/bubble1.asm). The canonical body
-- (liblandstalker's): its values are Bubble1.yaml's, P. It mostly sits: while its script has stopped
-- (its BehavParam word 0), each tick it rolls random(odds) and tests the roll's low byte (cmpi.b): below
-- move_below it starts a short move, below wobble_below a wobble in place (state $10), alternating two
-- poses every four ticks until its count (AnimPhase) reaches wobble.stop_at. The state codes (0, $10)
-- and the masks are the code's, not values.
local P = ...

-- EnemyAI_Bubble1 (the B routine): back to idle (the idle script, state 0, the hurt flag cleared)
local function reset(e)
    e:load_behaviour(P.idle.behaviour)
    e.ai_state = 0x00
    e.hurt = false
end

-- The wobble (state $10): the count steps; the pose for its bit 2 (pose, or the pose after it); at
-- stop_at the action cleared, PrevAction set (the pose reset next frame) and back to idle; no tick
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

-- EnemyAI_Bubble1_A, each tick
local function tick(e)
    if not e.hurt then
        local state = e.ai_state
        if state == 0 then
            if e.behaviour_param == 0 and e.behaviour_command == 0 then
                local i = P.idle
                local roll = ai.random(i.odds) & 0xFF
                if roll < i.move_below then
                    e:load_behaviour(i.move_behaviour)
                elseif roll < i.wobble_below then
                    e.ai_state = 0x10
                    e.anim_phase = 0
                    return
                else
                    return
                end
            end
            e:on_tick()
            return
        elseif state == 0x10 then
            return wobble(e)
        end
    end
    e:on_tick()
end

-- EnemyAI_Bubble1_B (behaviour command $2B): back to idle
return ai.define("Bubble1", {tick = tick, reset = reset})
