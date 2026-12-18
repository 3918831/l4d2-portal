// Local ssv1, after portal_5e_setup and [PortalEntry] ready.
// Execute once per crossing. The player supplies W. Cancel with script P5EActorsStop();
if (!("P5EActor" in getroottable())) ::P5EActor <- null
if (!("P5ERound" in getroottable())) ::P5ERound <- 0

local cases = [
    { name = "Witch", type = 7, classname = "witch" },
    { name = "Charger", type = 6, classname = "player" },
    { name = "Tank", type = 8, classname = "player" }
]

local function owned(s)
{
    if (s.bot == null || EntIndexToHScript(s.index) != s.bot) return false
    return s.kind.classname == "witch" ||
        (IsPlayerABot(s.bot) && s.bot.GetZombieType() == s.kind.type)
}

local function finish(s, reason)
{
    if (::P5EActor != s) return
    ::P5EActor = null
    if (s.paused) Convars.SetValue("nb_stop", 0)
    if (EntIndexToHScript(s.timerId) == s.timer) s.timer.Kill()
    if (owned(s)) s.bot.Kill()
    if (reason == "release") ::P5ERound = (::P5ERound + 1) % cases.len()
    local log = s.rows + "# end," + GetFrameCount() + "," + reason + "\n"
    local saved = StringToFile(s.file, log)
    printl("[P5E] " + s.kind.name + " " + reason + " slot=" + s.index + " saved=" + saved + " " + s.file)
}

local function spawn(s)
{
    // ZSpawn returns a boolean. Identify the single new entity of the requested
    // class synchronously. Do not borrow a nearby actor or an occupied slot.
    local prior = {}
    local e = null
    while ((e = Entities.FindByClassname(e, s.kind.classname)) != null)
        prior[e.GetEntityIndex()] <- true
    if (!ZSpawn({ type = s.kind.type, pos = s.target })) return false
    local added = null
    while ((e = Entities.FindByClassname(e, s.kind.classname)) != null)
    {
        if (e.GetEntityIndex() in prior) continue
        if (added != null) return false
        added = e
    }
    if (added == null) return false
    if (s.kind.classname == "player" &&
        (!IsPlayerABot(added) || added.GetZombieType() != s.kind.type)) return false
    s.index = added.GetEntityIndex()
    s.bot = added
    return owned(s)
}

local function sample(s)
{
    local now = Time()
    if (PlayerInstanceFromIndex(1) != s.player || s.player.GetHealth() <= 0)
        return "player-lost"
    local p = s.player.GetOrigin()
    if (s.index < 0)
    {
        if (now - s.start > 5.0) return "start-position-timeout"
        if (now - s.start < 0.4 || (p - s.from).Length() > 0.25) return null
        local previous = Convars.GetFloat("nb_stop")
        if (previous == null) return "nb_stop-unavailable"
        if (previous == 0)
        {
            s.paused = true
            Convars.SetValue("nb_stop", 1)
            if (Convars.GetFloat("nb_stop") != 1) return "nb_stop-unavailable"
        }
        if (!spawn(s)) return "spawn-unconfirmed"
        printl("[P5E] " + s.kind.name + " slot=" + s.index + " ready. Hold W through blue.")
    }
    if (!owned(s) || s.bot.GetHealth() <= 0) return "actor-lost"
    local pos = s.bot.GetOrigin()
    local depth = p.y + 1520.96875
    if (s.near != null || depth < 32 || now >= s.next)
    {
        s.rows += GetFrameCount() + "," + s.index + "," + pos.x + "," + pos.y + "," +
            pos.z + "," + p.x + "," + p.y + "," + p.z + "\n"
        s.next = now + 1.0
    }
    if ((pos - s.target).Length() > 4.0) return "actor-moved"
    if (depth < 15.5 || p.x < -600) return "passed-before-release"
    if (depth > 17 || fabs(p.x + 534) > 2) s.near = null
    else if (s.near == null) s.near = now
    else if (now - s.near >= 2.0) return "release"
    if (now - s.start >= 90.0) return "approach-timeout"
    return null
}

local function step()
{
    local s = ::P5EActor
    if (s == null || s.timer != self) return 30.0
    local reason = null
    try { reason = sample(s) }
    catch (err) { reason = "error " + err }
    if (reason == null) return 0.03
    finish(s, reason)
    return 30.0
}

local function start()
{
    if (Director.GetMapName() != "ssv1" || Convars.GetFloat("sv_cheats") != 1 ||
        !("P5ESetup" in getroottable()) || ::P5ESetup != null)
    { printl("[P5E] Wait for portal_5e_setup and [PortalEntry] ready."); return }
    foreach (key in ["P5EActor", "P5EImpact", "P5EWall", "P5EReuse"])
        if (key in getroottable() && getroottable()[key] != null)
        { printl("[P5E] Another fixture is running."); return }
    local player = PlayerInstanceFromIndex(1)
    if (player == null || IsPlayerABot(player) || !player.IsSurvivor())
    { printl("[P5E] Wait for the local survivor."); return }
    local pos = player.GetOrigin()
    if ((pos - Vector(-534,-1520.96875,-119.96875)).Length() < 28 ||
        (pos - Vector(-780.96875,-1400,-119.96875)).Length() < 28)
    { printl("[P5E] Walk clear before the next round."); return }
    local other = null
    while ((other = Entities.FindByClassname(other, "player")) != null)
        if (other != player && !IsPlayerABot(other))
        { printl("[P5E] Single-player only."); return }
    local timer = SpawnEntityFromTable("info_target", { origin = Vector(-480,-1260,-40) })
    if (timer == null) { printl("[P5E] Timer unavailable."); return }
    if (!timer.ValidateScriptScope()) { timer.Kill(); printl("[P5E] No script scope."); return }
    local kind = cases[::P5ERound]
    local s = {
        player = player, timer = timer, timerId = timer.GetEntityIndex(), kind = kind,
        from = Vector(-534,-1400,-119.96875), target = Vector(-745.96875,-1400,-119),
        bot = null, index = -1, start = Time(), next = 0, near = null, paused = false,
        file = "portal_5e_actor_" + kind.name + "_" + GetFrameCount() + ".csv",
        rows = "frame,slot,actorX,actorY,actorZ,playerX,playerY,playerZ\n"
    }
    local scope = timer.GetScriptScope()
    scope.P5EActorThink <- step
    ::P5EActor = s
    ::P5EActorsStop <- function()
    {
        local current = ::P5EActor
        if (current != null && "kind" in current) finish(current, "manual")
    }
    SendToConsole("setpos -534 -1400 -119; setang 0 -90 0;")
    AddThinkToEnt(timer, "P5EActorThink")
    printl("[P5E] " + kind.name + " setup. Close console, wait one second, then hold W.")
}

start()
