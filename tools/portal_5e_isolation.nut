// Local ssv1 wall control. Run 0 before enabling floor blue, 1 with it active.
// The label records the requested run only. Check actual state in the entry log.
if (!("P5EWall" in getroottable())) ::P5EWall <- null

local function current(e, slot)
{
    return e != null && EntIndexToHScript(slot) == e
}

::P5EWallStop <- function(reason = "manual")
{
    local s = ::P5EWall
    if (s == null) return
    ::P5EWall = null
    if (current(s.box, s.slot)) s.box.Kill()
    if (current(s.timer, s.id)) s.timer.Kill()
    local saved = StringToFile(s.file, s.rows + "# end," + GetFrameCount() + "," + reason + "\n")
    printl("[P5E] wall " + s.run + " " + reason + " saved=" + saved + " " + s.file)
}

local function step()
{
    local s = ::P5EWall
    if (s == null || s.timer != self) return 30.0
    local p = PlayerInstanceFromIndex(1)
    if (p == null || p != s.player) { ::P5EWallStop("host-changed"); return 30.0 }
    local a = p.GetOrigin()
    local v = p.GetVelocity()
    local now = Time()
    if (s.start == null)
    {
        if (now > s.deadline) { ::P5EWallStop("start-timeout"); return 30.0 }
        // Wait for the setpos and a stationary sample. Never move the player.
        if ((a - Vector(-470,-1400,-119.96875)).Length() < 0.5 && v.Length() < 1.0)
        {
            s.rest = GetFrameCount() + "," + now + "," + (a.y + 1521.0) + "\n"
            return 0.03
        }
        if (s.rest == null || v.y >= -1) return 0.03
        if (a.x < -471 || a.x > -469 || a.y < -1420)
        { ::P5EWallStop("off-start"); return 30.0 }
        s.start = now
        // An unfrozen crate approaches the centre, one lane away from the host.
        // It gets a single initial velocity. The host physics owns every step.
        s.box = SpawnEntityFromTable("prop_physics", {
            model = "models/props_junk/wood_crate001a.mdl", origin = Vector(-534,-1464,-52)
        })
        if (s.box == null) { ::P5EWallStop("spawn-failed"); return 30.0 }
        s.slot = s.box.GetEntityIndex()
        s.rows += "# rest," + s.rest + "# box," + s.slot + "\n"
        try { s.box.ApplyAbsVelocityImpulse(Vector(0,-160,0)) }
        catch (err) { ::P5EWallStop("impulse-unavailable"); return 30.0 }
    }
    if (!current(s.box, s.slot)) { ::P5EWallStop("box-lost"); return 30.0 }
    local b = s.box.GetOrigin()
    local w = s.box.GetVelocity()
    // Report signed distances to brush 6, so the small contact gap survives
    // Squirrel's default float formatting even at large world coordinates.
    s.rows += GetFrameCount() + "," + now + "," + (a.x + 470.0) + "," + (a.y + 1521.0) +
        "," + a.z + "," + v.x + "," + v.y + "," + v.z + "," + (b.x + 534.0) +
        "," + (b.y + 1521.0) + "," + b.z + "," + w.y + "\n"
    if (now - s.start >= 1.5)
    {
        ::P5EWallStop("recorded")
        return 30.0
    }
    return 0.03
}

::P5EWallRun <- function(run)
{
    if (::P5EWall != null || ("P5EReuse" in getroottable() && ::P5EReuse != null)
        || ("P5EActor" in getroottable() && ::P5EActor != null))
    { printl("[P5E] Another fixture is running."); return }
    local p = PlayerInstanceFromIndex(1)
    if (p == null || (run != 0 && run != 1)) return
    local file = "portal_5e_wall_" + run + "_" + GetFrameCount() + ".csv"
    if (FileToString(file) != null) { printl("[P5E] Existing file, retry next frame."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-470,-1400,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    ::P5EWall = {
        player = p, timer = timer, id = timer.GetEntityIndex(), box = null, slot = -1,
        run = run, file = file, rest = null, start = null, deadline = Time() + 60.0,
        rows = "frame,time,dx,wallDist,feet,vx,vy,vz,boxDx,boxDist,boxZ,boxVy\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5EWallThink <- step
    AddThinkToEnt(timer, "P5EWallThink")
    printl("[P5E] wall " + run + " ready. Stand still for a second then hold W for two seconds.")
}

::P5EWallRun(0)
