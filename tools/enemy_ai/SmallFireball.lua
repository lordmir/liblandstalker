-- ai_api: 13
-- SmallFireball: the AI of SPR_SMLFIREBALL (code/gamelogic/ai/enemies/fireball.asm), the casters'
-- fireball (SpawnSmallProjectile's first kind). The canonical body (liblandstalker's); it has no
-- values. Each tick it is made invulnerable (CombatFlags' CF_INVINCIBLE: the sword clinks off it)
-- and its script ticks (the projectile's flight, ProjectileMove). Its B routine is a nop that falls
-- into the A routine: the same.
local function tick(e)
    e.invulnerable = true
    e:on_tick()
end

-- EnemyAI_SmallFireball_B (behaviour command $2B): nop, then the A routine
return ai.define("SmallFireball", {tick = tick, reset = tick})
