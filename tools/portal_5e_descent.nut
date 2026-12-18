// Single-player ssv1 after portal_5e_setup. Execute three times, hands off.
// A/B use the same falling arc. C starts on foot and jumps inside the opening.
// portal_5e_jump reuses the same launch, recorder and native jump input.
local outside = ("P5EFromOutside" in this) && this.P5EFromOutside
if (!("P5EDescent" in getroottable())) ::P5EDescent <- null
if (!("P5EDescentRound" in getroottable())) ::P5EDescentRound <- 0
if (!("P5EJumpRound" in getroottable())) ::P5EJumpRound <- 0

local function finish(s, reason)
{
    ::P5EDescent = null
    if (EntIndexToHScript(s.id) == s.timer) s.timer.Kill()
    if (reason == "done")
    {
        if (s.outside) ::P5EJumpRound = (::P5EJumpRound + 1) % 3
        else ::P5EDescentRound = (::P5EDescentRound + 1) % 3
    }
    local saved = StringToFile(s.file, s.rows + "# end," + reason + "\n")
    printl("[P5E] " + s.name + " " + reason + " saved=" + saved + " " + s.file)
}

local function step()
{
    local s = ::P5EDescent
    if (s == null || self != s.timer) return 30.0
    local now = Time()
    if (PlayerInstanceFromIndex(1) != s.player || s.player.GetHealth() <= 0)
    { finish(s, "player-lost"); return 30.0 }
    local pos = s.player.GetOrigin()
    if (s.launch == null)
    {
        if (now < s.start + 1.5) return 0.03
        if ((pos - s.from).Length() > 0.25 || s.player.GetVelocity().Length() > 1)
        {
            if (now < s.start + 4.0) return 0.03
            finish(s, "start-position-timeout")
            return 30.0
        }
        s.launch = now
        s.player.SetVelocity(Vector(0,-220,s.jump ? 0 : 260))
    }
    // After launch leave position and velocity to the host. The paired key
    // number sends one impulse without releasing the user's own jump key.
    local v = s.player.GetVelocity()
    local trigger = s.outside ? (pos.y < s.from.y - 1 && pos.y > -1504.96875) :
                                (pos.y < -1505.25 && pos.y > -1520.96875)
    if (s.jump && !s.sent && trigger &&
        pos.x > -550 && pos.x < -518 && pos.z > -120.09375 && pos.z < -119.84375 && v.y < 0)
    {
        s.sent = true
        s.rows += "# jump," + GetFrameCount() + "," + pos.y + "\n"
        SendToConsole("+jump 5505; -jump 5505;")
    }
    if (s.sent && v.z > 0) s.rose = true
    s.rows += GetFrameCount() + "," + (now - s.launch) + "," + pos.x + "," + pos.y + "," +
              pos.z + "," + v.x + "," + v.y + "," + v.z + "\n"
    if (now - s.launch < 1.5) return 0.03
    finish(s, s.jump && !s.rose ? (s.sent ? "jump-not-seen" : "entry-not-seen") : "done")
    return 30.0
}

local function start()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1 ||
        !("P5ESetup" in getroottable()) || ::P5ESetup != null)
    { printl("[P5E] Wait for portal_5e_setup and [PortalEntry] ready."); return }
    foreach (key in ["P5EDescent", "P5EActor", "P5EImpact", "P5EWall", "P5EReuse"])
        if (key in getroottable() && getroottable()[key] != null)
        { printl("[P5E] Another fixture is running."); return }
    local p = PlayerInstanceFromIndex(1)
    if (p == null || IsPlayerABot(p) || !p.IsSurvivor() || p.GetHealth() <= 0)
    { printl("[P5E] Wait for the local survivor."); return }
    if (p.GetOrigin().y < -1505.25 || p.GetOrigin().x < -765.25)
    { printl("[P5E] Walk clear before the next round."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-480,-1260,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    local name = ["A_high","B_fit","C_jump"][::P5EDescentRound]
    local y = [-1421,-1393,-1502][::P5EDescentRound]
    if (outside)
    {
        // Cmd 1177: 11.86 units on the ground, then ~5.51 per air step.
        // Target first wall contact near air steps 2, 9.5 and 13.6.
        name = ["D_rise","E_apex","F_fall"][::P5EJumpRound]
        y = [-1484,-1441,-1418][::P5EJumpRound]
    }
    ::P5EDescent = {
        timer = timer, id = timer.GetEntityIndex(), player = p, name = name,
        outside = outside, jump = outside || ::P5EDescentRound == 2, sent = false, rose = false,
        from = Vector(-534,y,-119.96875), start = Time(), launch = null,
        file = (outside ? "portal_5e_jump_" : "portal_5e_descent_") + name + "_" + GetFrameCount() + ".csv",
        rows = "frame,seconds,x,y,z,vx,vy,vz\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5EDescentThink <- step
    SendToConsole("setpos -534 " + y + " -119; setang 0 -90 0;")
    AddThinkToEnt(timer, "P5EDescentThink")
    printl("[P5E] " + name + " Close the console and release movement keys for four seconds.")
}

start()
