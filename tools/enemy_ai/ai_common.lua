-- ai_api: 10
-- ai_common: the chase idioms the enemy AI bank's routines share (enemyaicommon.asm's
-- RunChaseBehaviour and StartEnemyChase). The canonical body (liblandstalker's): its values are
-- ai_common.yaml's, P; the routines reach it as ai.common.
local P = ...
local M = {}

-- StartEnemyChase: the chase script loaded, the chase state ($10), the hurt flag cleared; no tick.
-- Every B routine and the end of an attack come here.
function M.start_chase(e)
    e:load_behaviour(P.start_chase.behaviour)
    e.ai_state = 0x10
    e.hurt = false
end

-- RunChaseBehaviour: the chase script loaded again, then this tick's OnTick
function M.run_chase(e)
    e:load_behaviour(P.run_chase.behaviour)
    e:on_tick()
end

return M
