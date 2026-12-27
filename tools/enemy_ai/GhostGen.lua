-- ai_api: 13
-- GhostGen: the AI of the ghost generators (code/gamelogic/ai/enemies/ghostgen.asm, SPR_GHOSTGEN1 to
-- SPR_GHOSTGEN3). The canonical body (liblandstalker's): its values are GhostGen.yaml's, P. It stands
-- (its speed 0, its script ticking); hurt, it stands again. While one is in the room (its SpriteGraphic
-- respawn.generator_graphic, not parked), a vanished ghost (InitSpriteGraphic respawn.ghost_graphic,
-- parked at $7F) comes back where it spawned: CheckRespawnGhost, which the engine runs for a parked
-- hostile slot with these values (it isn't a routine of its own).
local P = ...

-- EnemyAI_GhostGen (the B routine): the standing script, the hurt flag cleared
local function reset(e)
    e:load_behaviour(P.stand.behaviour)
    e.hurt = false
end

-- EnemyAI_GhostGen_A, each tick
local function tick(e)
    e.speed = 0
    e:on_tick()
end

return ai.define("GhostGen", {tick = tick, reset = reset})
