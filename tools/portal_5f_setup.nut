// One release on ssv1. After the host confirms the measured pair, run
// script P5FDrop();  Neither the takeoff nor the exit receives an impulse.
if (!("P5FTrace" in getroottable())) ::P5FTrace <- null
local wallExit = ("P5GWall" in this) && this.P5GWall
local paired = !wallExit && ("P5FLoop" in this) && this.P5FLoop
local capTest = paired && ("P5FCap" in this) && this.P5FCap
local passes = capTest ? 34 : paired ? 2 : 1

local function sample()
{
    local s = ::P5FTrace
    if (s == null || self != s.timer) return 30.0
    local elapsed = Time() - s.start
    local reason = "player-lost"
    if (PlayerInstanceFromIndex(1) == s.player && s.player.GetHealth() > 0)
    {
        if (elapsed < 0) return 0.03
        if (!s.sent)
        {
            if (wallExit && Convars.GetFloat("portal_5g_ready") != 1)
                reason = "trial-stopped-before-release"
            else if ((s.player.GetOrigin() - s.from).Length() < 0.5 && s.player.GetVelocity().Length() < 1)
            {
                // A slightly lower start keeps the cap trial away from the two-unit
                // support check on the tick before the tenth approach.
                SendToConsole(wallExit ? "setpos -64 322 23.25; setang 80 180 0;" :
                    capTest ? "setpos -64 322 16.5; setang 60 -90 0;" : "setpos -64 322 18; setang 60 -90 0;")
                s.sent = true
                s.start = Time()
                return 0.03
            }
            else reason = "start-moved"
        }
        else
        {
            local p = s.player.GetOrigin()
            local v = s.player.GetVelocity()
            s.rows += GetFrameCount() + "," + elapsed + "," + p.x + "," + p.y + "," + p.z +
                "," + v.x + "," + v.y + "," + v.z + "\n"
            if (wallExit)
            {
                local atWall = p.x > -781 && fabs(p.y + 1400) < 4
                if (atWall && v.x > 400) s.emerged = true
                if (elapsed < 2.0) return 0.03
                local landed = atWall && fabs(p.z + 119.96875) < 1 && fabs(v.z) < 1
                reason = s.emerged && landed ? "wall-exit-landed" : "check-position"
            }
            else
            {
                // At 3500 the net rise in a crossing tick is only 131 units.
                // Ignore the initial setpos from the staging area.
                if (s.lastZ != null && p.z - s.lastZ > 100 && v.z < 0) ++s.wraps
                s.lastZ = fabs(p.x + 64) < 2 ? p.z : null
                if (elapsed < (capTest ? 6.0 : 2.0)) return 0.03
                s.rows += "# upward-position-steps," + s.wraps + "\n"
                local landed = (p - Vector(paired ? -64 : 192,322,-119.96875)).Length() < 3 && v.Length() < 1
                reason = landed && s.wraps == passes ?
                    (capTest ? "34-drops-landed" : paired ? "two-drops-landed" : "landed-at-exit") : "check-position"
            }
        }
    }
    local saved = StringToFile(s.file, s.rows + "# end," + reason + "\n")
    printl("[P5F] " + reason + " saved=" + saved + " " + s.file)
    ::P5FTrace = null
    if (EntIndexToHScript(s.id) == s.timer) s.timer.Kill()
    return 30.0
}

::P5FDrop <- function()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1 ||
        ::P5FTrace != null || !("P5ESetup" in getroottable()) || ::P5ESetup != null)
    { printl("[P5F] Wait for setup."); return }
    if (wallExit && Convars.GetFloat("portal_5g_ready") != 1)
    { printl("[P5F] No active floor-to-wall trial. No release."); return }
    if ((capTest || wallExit) && (Convars.GetFloat("sv_gravity") != 800 || Convars.GetFloat("sv_maxvelocity") != 3500))
    { printl("[P5F] Need sv_gravity 800 and sv_maxvelocity 3500. No release."); return }
    local p = PlayerInstanceFromIndex(1)
    local from = Vector(-345,322,-119.96875)
    if (p == null || IsPlayerABot(p) || !p.IsSurvivor() || p.GetHealth() <= 0 ||
        (p.GetOrigin() - from).Length() >= 0.5 || p.GetVelocity().Length() >= 1)
    { printl("[P5F] Local survivor must be still at the setup position."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = from })
    if (timer == null) { printl("[P5F] No timer."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5F] No script scope."); return }
    ::P5FTrace = {
        timer = timer, id = timer.GetEntityIndex(), player = p, from = from,
        start = Time() + 1.5, sent = false, lastZ = null, wraps = 0, emerged = false,
        file = (wallExit ? "portal_5g_wall_" : capTest ? "portal_5f_cap_" : paired ? "portal_5f_loop_" : "portal_5f_drop_") + GetFrameCount() + ".csv",
        rows = "frame,seconds,x,y,z,vx,vy,vz\n# sv_gravity," + Convars.GetFloat("sv_gravity") +
            "\n# sv_maxvelocity," + Convars.GetFloat("sv_maxvelocity") + "\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5FSample <- sample
    AddThinkToEnt(timer, "P5FSample")
    printl(capTest ? "[P5F] Close the console. Keep still for eight seconds." :
        "[P5F] Close the console. Keep still for four seconds.")
}

IncludeScript("portal_5e_setup", { P5FPlatform = true, P5FLoop = paired, P5FCap = capTest, P5GWall = wallExit })
