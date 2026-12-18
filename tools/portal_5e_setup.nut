// Loaded ssv1, single local survivor: sv_cheats 1; script_execute portal_5e_setup;
// Keep the player still. The mod checks the local eyes before each placement
// and the actual calibrated pair before it can start the movement trial.
if (!("P5ESetup" in getroottable())) ::P5ESetup <- null
local platform = ("P5FPlatform" in this) && this.P5FPlatform
local wallExit = platform && ("P5GWall" in this) && this.P5GWall
local overhead = platform && !wallExit && ("P5FLoop" in this) && this.P5FLoop
local capTest = overhead && ("P5FCap" in this) && this.P5FCap

local function finish(message)
{
    local s = ::P5ESetup
    ::P5ESetup = null
    if (s != null && EntIndexToHScript(s.id) == s.timer) s.timer.Kill()
    printl("[P5E] " + message)
}

local function step()
{
    local s = ::P5ESetup
    if (s == null || self != s.timer) return 30.0
    local now = Time()
    local player = PlayerInstanceFromIndex(1)
    if (player == null || player != s.player || now >= s.deadline)
    {
        if (wallExit && player == s.player)
            SendToConsole("portal_source_probe status; portal_entry_trial status;")
        finish("Setup stopped before step " + s.index + ". Check local player and console commands.")
        return 30.0
    }
    if (now < s.next) return 0.1
    local pose = s.poses[s.index]
    if (!s.moved)
    {
        if (pose.move != null) SendToConsole(pose.move)
        s.moved = true
        s.next = now + 0.6
        return 0.1
    }
    local p = player.GetOrigin()
    if (fabs(p.x - pose.x) > 0.1 || fabs(p.y - pose.y) > 0.1 || fabs(p.z + 119.96875) > 0.25)
        return 0.1

    if (wallExit && pose.action == null)
    {
        if (Convars.GetFloat("portal_5g_ready") != 1) return 0.1
        finish("5G ready. Run script P5FDrop();")
        return 30.0
    }
    SendToConsole(pose.action)
    s.index++
    if (s.index == s.poses.len())
    {
        finish("Requested the pair check. Wait for [PortalEntry] ready.")
        return 30.0
    }
    s.moved = false
    s.next = now + 0.6
    return 0.1
}

local function start()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1)
    { printl("[P5E] Requires local ssv1 and sv_cheats 1."); return }
    foreach (key in ["P5ESetup", "P5EImpact", "P5EWall", "P5EActor", "P5EReuse", "P5ESpeed", "P5FTrace"])
        if (key in getroottable() && getroottable()[key] != null)
        { printl("[P5E] Another fixture is running."); return }
    local p = PlayerInstanceFromIndex(1)
    if (p == null || IsPlayerABot(p))
    { printl("[P5E] Wait for the local survivor."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-480,-1260,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    local orangeWall = { x = -630, y = -1404, move = "setpos -630 -1404 -119; setang 0 180 0;", action = "portal_5e_place orange;" }
    local startDrop = wallExit ? null : capTest ? "portal_5e_place cap;" :
        overhead ? "portal_5e_place loop;" : "portal_5e_place drop;"
    ::P5ESetup = {
        player = p, timer = timer, id = timer.GetEntityIndex(),
        index = 0, moved = false, next = Time() + 0.3, deadline = Time() + (wallExit ? 20.0 : 12.0),
        poses = platform ? [
            { x = -118.929, y = 326, move = "setpos -118.929 326 -119; setang 45 0 0;", action = "portal_5e_place floor;" },
            wallExit ? orangeWall : overhead ? { x = 129.009, y = 318, move = "setpos 129.009 318 -119; setang -45 180 0;", action = "portal_5e_place overhead;" }
                     : { x = -1.009, y = 326, move = "setpos -1.009 326 -119; setang -45 0 0;", action = "portal_5e_place ceiling;" },
            { x = -345, y = 322, move = "setpos -345 322 -119; setang -12 0 0;", action = startDrop }
        ] : [
            { x = -530, y = -1380, move = "setpos -530 -1380 -119; setang 0 -90 0;", action = "portal_5e_place blue;" },
            orangeWall,
            { x = -480, y = -1260, move = "setpos -480 -1260 -119; setang 0 -130 0;", action = "portal_5e_place ready;" }
        ]
    }
    if (wallExit)
    {
        // Arm while still looking at orange. Both main-view poses must be
        // observed after watch starts. The final stance sees only blue.
        ::P5ESetup.poses.insert(2, {
            x = orangeWall.x, y = orangeWall.y, move = null, action = "portal_5e_place turn;"
        })
    }
    local scope = timer.GetScriptScope()
    scope.P5ESetupThink <- step
    SendToConsole("director_stop; sb_stop 1; host_timescale 1;")
    SendToConsole("portal_bsp_phase1 0; portal_placement_floorsnap 1;")
    AddThinkToEnt(timer, "P5ESetupThink")
    printl("[P5E] Setting up ssv1. Close the console and keep still.")
}

start()
