-- ai_api: 13
-- Spinner: the AI of SPR_SPINNER1 and SPR_SPINNER2 (code/gamelogic/ai/enemies/spinner.asm). The
-- canonical body (liblandstalker's): its values are Spinner.yaml's, P. An armoured boss with no idle:
-- any state but the chase ($10) is an attack state, the first (0) the roll, so it opens the fight with
-- it. The roll winds up (the crouch pose, then the tuck) on its count (AICounter), then turns
-- invulnerable in its ball form (CF_ALT_ANIM_BANK) and charges until its script's wall (whose $2B
-- resets it). The claw slash (standing, rushing or leaping) is invulnerable throughout, its swing's
-- sound once, the hit box live from strike_at. With the player mid-swing close in, it leaps back.
-- Each chase tick it drops CF_INVINCIBLE and tries the roll (always taken in its box: the two facing
-- compares after the box test are dead, no branch follows them), the rush, the leap, the stand, the
-- back leap. The state codes ($10, $20 to $24), the masks and the swing's sound ($51) are the code's,
-- not values.
local P = ...

-- EnemyAI_Spinner (the B routine, the end of a move): the ball form and the invulnerability dropped,
-- the chase script, the chase state ($10), the hurt flag cleared; no tick
local function start_chase(e)
    e.alt_anim_bank = false
    e.invulnerable = false
    e:load_behaviour(P.start_chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- A move in its box: the state set, its script loaded, its count (AICounter) from 0
local function take(e, state, behaviour)
    e.ai_state = state
    e:load_behaviour(behaviour)
    e.ai_counter = 0
    return true
end

local function in_box(e, x, y, b)
    return e:player_in_range(x, y, b.ahead, b.behind, b.side)
end

-- A band move: the player in its box, then random(odds) at most max_roll
local function try_band(e, x, y, m, state)
    if not in_box(e, x, y, m.box) then return false end
    if ai.random(m.odds) > m.max_roll then return false end
    return take(e, state, m.behaviour)
end

-- _tryBackLeap: the player in its box mid-swing (the attack number of their action's high byte)
local function try_back_leap(e, x, y)
    if not in_box(e, x, y, P.back_leap.box) then return false end
    if (player.action >> 8) & 0x07 == 0 then return false end
    return take(e, 0x24, P.back_leap.behaviour)
end

-- State $10: invulnerability dropped, then the roll (always, in its box), the rush, the leap, the
-- stand and the back leap in turn; this tick's OnTick either way
local function chase(e)
    e.invulnerable = false
    local x, y = e.centre_x, e.centre_y
    local _ = (in_box(e, x, y, P.roll.box) and take(e, 0x20, P.roll.behaviour))
        or try_band(e, x, y, P.rush, 0x21) or try_band(e, x, y, P.leap, 0x22)
        or (in_box(e, x, y, P.stand.box) and take(e, 0x23, P.stand.behaviour))
        or try_back_leap(e, x, y)
    e:on_tick()
end

-- _roll: past rolling_past its script does the rolling (a tick alone); else the crouch pose, the
-- count on, from crouch_end the tuck pose, and at tuck_end the ball form, invulnerable, and the
-- charge's script; this tick's OnTick
local function roll(e)
    local w = P.wind
    if e.ai_counter > w.rolling_past then
        e:on_tick()
        return
    end
    e.action = w.crouch_action
    local count = (e.ai_counter + w.step) & 0xFF
    e.ai_counter = count
    if count >= w.crouch_end then
        e.action = w.tuck_action
        if count >= w.tuck_end then
            e.alt_anim_bank = true
            e.invulnerable = true
            e:load_behaviour(w.charge_behaviour)
        end
    end
    e:on_tick()
end

-- _slash: invulnerable, the windup pose, the count on; at sound_at exactly the swing's sound; from
-- sound_at the raise pose, from strike_at the hit box live and the strike pose, from follow_at the
-- follow-through pose; at end_at exactly back to chasing (no tick), past it the count runs on
local function slash(e)
    local c = P.claw
    e.invulnerable = true
    e.action = c.windup_action
    local count = (e.ai_counter + c.step) & 0xFF
    e.ai_counter = count
    if count < c.sound_at then return e:on_tick() end
    if count == c.sound_at then ai.sound(0x51) end
    e.action = c.raise_action
    if count < c.strike_at then return e:on_tick() end
    e:try_hit_player(c.hit_box.reach, c.hit_box.behind, c.hit_box.side)
    e.action = c.strike_action
    if count < c.follow_at then return e:on_tick() end
    e.action = c.follow_action
    if count < c.end_at then return e:on_tick() end
    if count == c.end_at then
        start_chase(e)
        return
    end
    e:on_tick()
end

-- EnemyAI_Spinner_A, each tick
local function tick(e)
    if e.hurt then
        e:on_tick()
        return
    end
    local state = e.ai_state
    if state == 0x10 then
        chase(e)
        return
    end
    local sub = state & 0x0F
    if sub == 0 then
        roll(e)
    elseif sub <= 3 then
        slash(e)
    else
        e:on_tick()
    end
end

-- EnemyAI_Spinner_B (behaviour command $2B): back to chasing
return ai.define("Spinner", {tick = tick, reset = start_chase})
