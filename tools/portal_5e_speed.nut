// Single-player ssv1 after portal_5e_setup. One invocation per sequence.
// Direct use runs G/H/I. The two wrappers select the 600 or 2100/3500 series.
local extreme = ("P5EExtreme" in this) && this.P5EExtreme
local hopping = extreme || (("P5EHop" in this) && this.P5EHop)
local runs = [
    { name = "G_block",  y = "-1472.25", speed = 975, box = -740 },
    { name = "H_clear",  y = "-1472.25", speed = 975 },
    { name = "I_split",  y = "-1449",    speed = 975 },
    { name = "J_blue",   y = "-1440",    speed = 600 },
    { name = "K_orange", y = "-1407",    speed = 600 },
    // Two full steps to land and jump again, leaving ~25 units to blue.
    { name = "L_2100",   y = "-1356",    speed = 2100 },
    { name = "M_block",  y = "-1262.625",speed = 3500, box = -677 },
    { name = "N_3500",   y = "-1262.625",speed = 3500 }
]
if (!("P5ESpeed" in getroottable())) ::P5ESpeed <- null

local function prepare(s)
{
    local run = runs[s.round]
    s.name <- run.name
    s.speed <- run.speed
    s.reverse <- s.round == 4
    s.file <- "portal_5e_speed_" + s.name + "_" + GetFrameCount() + ".csv"
    s.rows <- "frame,seconds,x,y,z,vx,vy,vz\n"
    local cap = Convars.GetFloat("sv_maxvelocity")
    s.rows += "# sv_maxvelocity," + (cap == null ? "unknown" : cap) + "\n"
    s.start <- Time()
    s.launch <- null
    s.jump <- null
    s.held <- false
    s.falling <- false
    s.rejump <- false
    s.fast <- false
    s.exited <- false
    s.atWall <- false
    s.braked <- false
    s.blockedTest <- "box" in run
    if (s.blockedTest)
    {
        s.box = SpawnEntityFromTable("prop_physics", {
            model = "models/props_junk/wood_crate001a.mdl", origin = Vector(run.box,-1400,-99), spawnflags = 8
        })
        if (s.box != null) s.boxId = s.box.GetEntityIndex()
    }
    local x = s.reverse ? "-709.25" : "-534"
    local y = run.y
    local yaw = s.reverse ? "180" : "-90"
    s.from <- Vector(x.tofloat(),y.tofloat(),-119.96875)
    // J still had 30 u/s at the end of the last capture. Clear carry-over
    // only while positioning, before the next measured motion begins.
    if (s.player.GetVelocity().Length() > 1) s.player.SetVelocity(Vector(0,0,0))
    SendToConsole("setpos " + x + " " + y + " -119; setang 0 " + yaw + " 0;")
    printl("[P5E] " + s.name + " starting")
}

local function releaseJump(s)
{
    if (s.held) SendToConsole("-jump 5519;")
    s.held = false
}

local function finish(s, reason)
{
    releaseJump(s)
    if (s.box != null && EntIndexToHScript(s.boxId) == s.box) s.box.Kill()
    s.box = null
    if (s.hop) s.rows += "# second-jump," + (s.rejump ? 1 : 0) + "\n"
    local saved = StringToFile(s.file, s.rows + "# end," + reason + "\n")
    printl("[P5E] " + s.name + " " + reason + " saved=" + saved + " " + s.file)
    if (reason == "done" && s.round < s.last)
    {
        ++s.round
        prepare(s)
        return 0.03
    }
    ::P5ESpeed = null
    if (EntIndexToHScript(s.id) == s.timer) s.timer.Kill()
    return 30.0
}

local function step()
{
    local s = ::P5ESpeed
    if (s == null || self != s.timer) return 30.0
    if (PlayerInstanceFromIndex(1) != s.player || s.player.GetHealth() <= 0)
        return finish(s, "player-lost")
    if (s.blockedTest && s.box == null) return finish(s, "no-box")
    if (s.box != null && EntIndexToHScript(s.boxId) != s.box)
        return finish(s, "box-lost")
    local now = Time()
    local pos = s.player.GetOrigin()
    if (s.launch == null && s.jump == null)
    {
        if (now < s.start + 1.5) return 0.03
        if ((pos - s.from).Length() > 0.25 || s.player.GetVelocity().Length() > 1)
        {
            if (now < s.start + 4.0) return 0.03
            s.rows += "# start," + pos.x + "," + pos.y + "," + pos.z + "," + s.player.GetVelocity().Length() + "\n"
            return finish(s, "start-position-timeout")
        }
        if (s.box != null)
        {
            local b = s.box.GetOrigin()
            s.rows += "# box," + s.boxId + "," + b.x + "," + b.y + "," + b.z + "\n"
        }
        if (s.hop)
        {
            s.jump = now
            s.held = true
            SendToConsole("+jump 5519;")
            return 0.03
        }
        // The optimized movement path clears ground above 250. At 220
        // both G and H lost their vertical speed and ran through WalkMove.
        s.launch = now
        s.player.SetVelocity(Vector(0,-975,260))
    }
    if (s.launch == null)
    {
        // At high speed launch just before landing (J, frame 8968).
        // The plugin must preserve the impulse through the next takeoff.
        if (now - s.jump > (s.extreme ? 1.6 : 0.7)) return finish(s, "jump-not-seen")
        local vz = s.player.GetVelocity().z
        if (s.extreme)
        {
            if (vz > -150 || pos.z > s.from.z + 12 || pos.z < s.from.z + 1) return 0.03
        }
        else if (vz <= 0 || pos.z <= s.from.z + 1) return 0.03
        s.launch = now
        s.player.SetVelocity(s.reverse ? Vector(-s.speed,0,vz) : Vector(0,-s.speed,vz))
    }
    local v = s.player.GetVelocity()
    local elapsed = now - s.launch
    s.rows += GetFrameCount() + "," + elapsed + "," + pos.x + "," + pos.y +
              "," + pos.z + "," + v.x + "," + v.y + "," + v.z + "\n"
    // Never count the SetVelocity sample itself as evidence of motion.
    if (elapsed > 0 && elapsed < 0.25)
    {
        local incoming = s.reverse ? -v.x : -v.y
        local outgoing = s.reverse ? v.y : v.x
        if (s.reverse ? pos.y < -1450 : (pos.x < -630 || (v.x > 0 && pos.y > -1405 && pos.y < -1395)))
            s.exited = true
        if (incoming > s.speed - 20 || (s.exited && outgoing > s.speed - 20)) s.fast = true
        // G 1441: two movement commands can run before the next Think.
        // At the wall the crate has already killed the horizontal speed.
        // Log this separately. Only the actual movement sweep proves speed.
        if (s.blockedTest && pos.y < -1504.25 && pos.y > -1505.25 && pos.z > s.from.z + 1)
            s.atWall = true
    }
    if (s.held)
    {
        if (v.z < -50) s.falling = true
        if (s.falling && v.z > 100) s.rejump = true
        if (s.rejump || elapsed > 0.85) releaseJump(s)
    }
    // After the crossing and six further simulation steps, stop the long
    // run-out. Leave the measured interval and vertical motion untouched.
    if (s.extreme && !s.braked && elapsed >= 0.30)
    {
        s.braked = true
        releaseJump(s)
        s.rows += "# coast-end," + GetFrameCount() + "\n"
        if (s.exited) s.player.SetVelocity(Vector(0,0,v.z))
    }
    if (elapsed < 1.65) return 0.03
    if (s.blockedTest && s.exited) return finish(s, "crossed-with-box")
    if (s.extreme && !s.rejump) return finish(s, "second-jump-not-seen")
    if (!s.fast && !s.atWall) return finish(s, "speed-not-reached")
    if (!s.fast) s.rows += "# contact-before-sample,check-entry-open\n"
    if (s.blockedTest && !s.atWall) return finish(s, "block-not-seen")
    if (!s.blockedTest && !s.exited) return finish(s, "exit-not-seen")
    if (pos.y < -1505.25 || pos.x < -765.25) return finish(s, "walk-clear")
    return finish(s, "done")
}

local function start()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1 ||
        !("P5ESetup" in getroottable()) || ::P5ESetup != null)
    { printl("[P5E] Wait for portal_5e_setup and [PortalEntry] ready."); return }
    foreach (key in ["P5ESpeed", "P5EReturn", "P5EDescent", "P5EActor", "P5EImpact", "P5EWall", "P5EReuse"])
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
    ::P5ESpeed = {
        timer = timer, id = timer.GetEntityIndex(), player = p, hop = hopping,
        extreme = extreme, round = extreme ? 5 : (hopping ? 3 : 0),
        last = extreme ? 7 : (hopping ? 4 : 2), box = null, boxId = -1
    }
    local scope = timer.GetScriptScope()
    scope.P5ESpeedThink <- step
    prepare(::P5ESpeed)
    AddThinkToEnt(timer, "P5ESpeedThink")
    printl("[P5E] Close the console. Keep still until " + runs[::P5ESpeed.last].name + " done.")
}

start()
