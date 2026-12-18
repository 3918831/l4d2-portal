// Single-player ssv1 after portal_5e_setup. Cross from blue, turn twice
// inside the pair, then coast clear of orange. Only the initial setup moves
// the player by position. Each turn uses one stop and one velocity change.
if (!("P5EReturn" in getroottable())) ::P5EReturn <- null

local function finish(s, reason)
{
    ::P5EReturn = null
    if (EntIndexToHScript(s.id) == s.timer) s.timer.Kill()
    local saved = StringToFile(s.file, s.rows + "# end," + reason + "," + s.turns + "\n")
    printl("[P5E] return " + reason + " turns=" + s.turns + " saved=" + saved + " " + s.file)
    return 30.0
}

local function step()
{
    local s = ::P5EReturn
    if (s == null || self != s.timer) return 30.0
    if (PlayerInstanceFromIndex(1) != s.player || s.player.GetHealth() <= 0)
        return finish(s, "player-lost")
    local now = Time()
    local pos = s.player.GetOrigin()
    if (s.launch == null)
    {
        if (now < s.start + 1.5) return 0.03
        if ((pos - Vector(-534,-1502,-119.96875)).Length() > 0.25 || s.player.GetVelocity().Length() > 1)
        {
            if (now < s.start + 4.0) return 0.03
            return finish(s, "start-position-timeout")
        }
        s.launch = now
        s.player.SetVelocity(Vector(0,-220,0))
    }

    local v = s.player.GetVelocity()
    local orange = s.turns != 1
    local depth = orange ? pos.x + 780.96875 : pos.y + 1520.96875
    local lateral = orange ? pos.y + 1400 : pos.x + 534
    local aligned = lateral > -15 && lateral < 15
    local inside = aligned && depth >= 0 && depth < 16
    s.rows += GetFrameCount() + "," + (now - s.launch) + "," + pos.x + "," + pos.y + "," +
              pos.z + "," + v.x + "," + v.y + "," + v.z + "," + s.turns + "\n"
    if (now - s.launch > 4.0) return finish(s, "passage-timeout")
    if (s.turns == 2)
    {
        if (aligned && depth > 24 && depth < 100) return finish(s, "done")
    }
    else if (s.holdUntil != null)
    {
        if (!inside) return finish(s, "left-opening")
        if (now >= s.holdUntil)
        {
            s.rows += "# turn," + GetFrameCount() + "," + depth + "\n"
            s.player.SetVelocity(orange ? Vector(-220,0,0) : Vector(0,-220,0))
            ++s.turns
            s.holdUntil = null
        }
    }
    else if (inside)
    {
        s.rows += "# hold," + GetFrameCount() + "," + depth + "\n"
        s.player.SetVelocity(Vector(0,0,0))
        s.holdUntil = now + 0.6
    }
    return 0.03
}

local function start()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1 ||
        !("P5ESetup" in getroottable()) || ::P5ESetup != null)
    { printl("[P5E] Wait for portal_5e_setup and [PortalEntry] ready."); return }
    foreach (key in ["P5EReturn", "P5EDescent", "P5EActor", "P5EImpact", "P5EWall", "P5EReuse"])
        if (key in getroottable() && getroottable()[key] != null)
        { printl("[P5E] Another fixture is running."); return }
    local p = PlayerInstanceFromIndex(1)
    if (p == null || IsPlayerABot(p) || !p.IsSurvivor() || p.GetHealth() <= 0)
    { printl("[P5E] Wait for the local survivor."); return }
    if (p.GetOrigin().y < -1505.25 || p.GetOrigin().x < -765.25)
    { printl("[P5E] Walk clear before the return test."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-480,-1260,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    ::P5EReturn = {
        timer = timer, id = timer.GetEntityIndex(), player = p, turns = 0,
        start = Time(), launch = null, holdUntil = null,
        file = "portal_5e_return_" + GetFrameCount() + ".csv",
        rows = "frame,seconds,x,y,z,vx,vy,vz,turns\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5EReturnThink <- step
    SendToConsole("setpos -534 -1502 -119; setang 0 -90 0;")
    AddThinkToEnt(timer, "P5EReturnThink")
    printl("[P5E] Close the console. Two short stops are intentional. Keep still for six seconds.")
}

start()
