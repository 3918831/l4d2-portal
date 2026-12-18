// Single-player ssv1, run explicitly after copying the contact trial's p5e1 line.
// Keep the reference to this one actor. Never select an NPC by proximity or slot alone.
if (!("P5EActor" in getroottable())) ::P5EActor <- null

::P5EStop <- function(reason = "manual")
{
    local s = ::P5EActor
    if (s == null) return
    ::P5EActor = null
    local endFrame = GetFrameCount()
    if (EntIndexToHScript(s.index) == s.bot) s.bot.Kill()
    local saved = StringToFile(s.file, s.rows + "# end," + endFrame + "," + reason + "\n")
    printl("[P5E] " + reason + " slot=" + s.index + " saved=" + saved + " " + s.file)
}

local function start()
{
    if (::P5EActor != null || ("P5EReuse" in getroottable() && ::P5EReuse != null))
    { printl("[P5E] Another fixture is running."); return }
    if (!("p5e1" in getroottable()) || ::p5e1.len() != 5)
    {
        printl("[P5E] Copy the current p5e1 line first.")
        return
    }
    if (Convars.GetFloat("nb_stop") == 1)
    {
        printl("[P5E] nb_stop is on. No actor created.")
        return
    }
    local pair = ::p5e1
    local player = PlayerInstanceFromIndex(1)
    if (player == null || (player.GetOrigin() - pair[2]).Length() < 32)
    {
        printl("[P5E] Stand several steps back from blue.")
        return
    }
    // Crate origin is 21 above the calibrated floor. Start feet one unit above it.
    local centre = pair[1] - Vector(0, 0, 20)
    local side = (pair[0] - pair[1]) * (1.0 / 45.0)
    local bot = SpawnEntityFromTable("infected", { origin = centre })
    if (bot == null) { printl("[P5E] Spawn failed."); return }
    if (!bot.ValidateScriptScope()) { bot.Kill(); printl("[P5E] No script scope."); return }
    local id = bot.GetEntityIndex()
    if (EntIndexToHScript(id) != bot) { bot.Kill(); printl("[P5E] No matching actor."); return }
    ::P5EActor = {
        bot = bot, index = id, blue = pair[2], centre = centre, side = side,
        started = Time(), near = null, released = null, furthest = 0.0,
        file = "portal_5e_motion_" + pair[3] + "_" + pair[4] + "_" + GetFrameCount() + ".csv",
        rows = "# slot," + id + "\nframe,time,phase,x,y,z,side,playerDist\n"
    }
    // Ignore survivor stimuli on this actor only. Keep native player collision rules.
    ReapplyInfectedFlags(0xe000, bot)
    local scope = bot.GetScriptScope()
    scope.P5EStep <- function()
    {
        local s = ::P5EActor
        if (s == null || s.bot != self) return 30.0
        local now = Time()
        local host = PlayerInstanceFromIndex(1)
        if (host == null || self.GetHealth() <= 0) { ::P5EStop("actor-or-player-lost"); return 30.0 }
        local distance = (host.GetOrigin() - s.blue).Length()
        local pos = self.GetOrigin()
        local phase = "hold"
        if (s.released == null)
        {
            if (now - s.started > 60.0 && s.near == null) { ::P5EStop("approach-timeout"); return 30.0 }
            if ((pos - s.centre).Length() > 2.0)
            {
                self.SetOrigin(s.centre)
                self.SetVelocity(Vector(0, 0, 0))
                pos = self.GetOrigin()
                phase = "reset"
            }
            if (distance > 24.0) s.near = null
            if (s.near == null && distance <= 23.0) s.near = now
            if (s.near == null) return 0.03
            if (now - s.near >= 3.0)
            {
                // BOT_CMD_MOVE. After this point only the game's NextBot locomotion moves it.
                s.released = now
                phase = "release"
                if (!CommandABot({ bot = self, cmd = 1, pos = s.centre + s.side * 120.0 }))
                {
                    ::P5EStop("move-rejected")
                    return 30.0
                }
            }
        }
        else phase = "move"
        local lateral = (pos - s.centre).Dot(s.side)
        if (phase == "move" && lateral > s.furthest)
        {
            s.furthest = lateral
        }
        s.rows += GetFrameCount() + "," + now + "," + phase + "," + pos.x + "," +
                  pos.y + "," + pos.z + "," + lateral + "," + distance + "\n"
        if (s.released != null && now - s.released >= 2.5)
        {
            ::P5EStop(s.furthest >= 48.0 ? "moved" : "short-move")
            return 30.0
        }
        return 0.01
    }
    AddThinkToEnt(bot, "P5EStep")
    printl("[P5E] ready slot=" + id + " Walk straight into blue now.")
}

start()
