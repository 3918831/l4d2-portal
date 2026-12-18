// ssv1, blue (-534,-1520.96875), orange (-780.96875,-1400).
// The native control translates the unfolded walk and the crate by +256 X.
// Run 0 on load, then P5EImpactRun(1) after enabling floor blue.
if (!("P5EImpact" in getroottable())) ::P5EImpact <- null

local function removeOwned(e, slot)
{
    if (e != null && EntIndexToHScript(slot) == e) e.Kill()
}

::P5EImpactStop <- function(reason = "manual")
{
    local s = ::P5EImpact
    if (s == null) return
    ::P5EImpact = null
    removeOwned(s.box, s.slot)
    removeOwned(s.timer, s.id)
    local saved = StringToFile(s.file, s.rows + "# end," + GetFrameCount() + "," + reason + "\n")
    printl("[P5E] impact " + s.run + " " + reason + " saved=" + saved + " " + s.file)
}

local function step()
{
    local s = ::P5EImpact
    if (s == null || s.timer != self) return 30.0
    local p = PlayerInstanceFromIndex(1)
    if (p == null || p != s.player) { ::P5EImpactStop("host-changed"); return 30.0 }
    local a = p.GetOrigin()
    local v = p.GetVelocity()
    local now = Time()
    if (s.start == null && now > s.deadline) { ::P5EImpactStop("timeout"); return 30.0 }
    if (s.slot == -1)
    {
        // Wait for the host to reach the start. Let a normal movable box settle.
        if ((a - s.origin).Length() > 0.5 || v.Length() > 1) return 0.03
        s.box = SpawnEntityFromTable("prop_physics", {
            model = "models/props_junk/wood_crate001a.mdl", origin = Vector(s.x,-1400,-99)
        })
        if (s.box == null) { ::P5EImpactStop("spawn-failed"); return 30.0 }
        s.slot = s.box.GetEntityIndex()
        s.rows += "# spawn," + GetFrameCount() + "," + now + "," + s.slot + "," + s.x + "\n"
    }
    if (s.box != null && EntIndexToHScript(s.slot) != s.box)
    { ::P5EImpactStop("box-lost"); return 30.0 }
    if (s.start == null)
    {
        if ((s.run == 0 ? v.x : -v.y) < 1) return 0.03
        if ((a - s.origin).Length() > 16) { ::P5EImpactStop("off-start"); return 30.0 }
        s.start = now
    }
    // Capture relative coordinates before string conversion. The physics
    // object's actual displacement is visible even when GetVelocity is zero.
    local row = GetFrameCount() + "," + now + "," + (a.x - s.x) + "," + (a.y + 1400) +
        "," + (a.z + 120) + "," + v.x + "," + v.y + "," + v.z
    if (s.box != null)
    {
        local b = s.box.GetOrigin()
        s.rows += row + "," + (b.x - s.x) + "," + (b.y + 1400) + "," + (b.z + 120) + "\n"
        if (now - s.start >= 2.0)
        {
            s.rows += "# release," + GetFrameCount() + "," + now + "\n"
            removeOwned(s.box, s.slot)
            s.box = null
        }
    }
    else s.rows += row + ",,,\n"
    if (now - s.start >= 2.6) { ::P5EImpactStop("recorded"); return 30.0 }
    return 0.03
}

::P5EImpactRun <- function(run)
{
    if (run != 0 && run != 1) return
    foreach (key in ["P5EImpact", "P5EWall", "P5EActor", "P5EReuse"])
        if (key in getroottable() && getroottable()[key] != null)
        { printl("[P5E] Another fixture is running."); return }
    local p = PlayerInstanceFromIndex(1)
    if (p == null) return
    local file = "portal_5e_impact_" + run + "_" + GetFrameCount() + ".csv"
    if (FileToString(file) != null) { printl("[P5E] Existing file, retry next frame."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-470,-1400,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    ::P5EImpact = {
        player = p, timer = timer, id = timer.GetEntityIndex(), box = null, slot = -1,
        run = run, file = file, start = null, deadline = Time() + 60.0,
        origin = Vector(run == 0 ? -645.9375 : -534,-1400,-119.96875),
        x = run == 0 ? -470.71875 : -726.71875,
        rows = "frame,time,dx,dy,feet,vx,vy,vz,boxDx,boxDy,boxZ\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5EImpactThink <- step
    AddThinkToEnt(timer, "P5EImpactThink")
    printl("[P5E] impact " + run + " ready. Stand still for two seconds then hold W for three seconds.")
}

::P5EImpactRun(0)
