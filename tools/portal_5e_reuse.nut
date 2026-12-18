// Local ssv1 trial. A and C occupy the same place. B holds the other
// half of the doorway long enough for normal edict retirement and reuse.
if (!("P5EReuse" in getroottable())) ::P5EReuse <- null

local function crate(pos)
{
    local e = SpawnEntityFromTable("prop_physics", {
        model = "models/props_junk/wood_crate001a.mdl", origin = pos, spawnflags = 8
    })
    if (e == null) return null
    local slot = e.GetEntityIndex()
    if (EntIndexToHScript(slot) != e) { e.Kill(); return null }
    return { entity = e, slot = slot }
}

local function current(item)
{
    return item != null && EntIndexToHScript(item.slot) == item.entity
}

local function mark(s, event, index)
{
    s.rows += GetFrameCount() + "," + Time() + "," + event + "," + index + "," + s.distance + "\n"
}

::P5EReuseStop <- function(reason = "manual")
{
    local s = ::P5EReuse
    if (s == null) return
    ::P5EReuse = null
    mark(s, reason, -1)
    // Never fetch a replacement by the old index to remove it.
    foreach (item in [s.a, s.c, s.b])
        if (current(item)) item.entity.Kill()
    local saved = StringToFile(s.file, s.rows)
    printl("[P5E] " + reason + " A=" + s.first + " C=" + (s.c == null ? -1 : s.c.slot) + " saved=" + saved)
}

local function step()
{
    local s = ::P5EReuse
    if (s == null || s.b.entity != self) return 30.0
    local p = PlayerInstanceFromIndex(1)
    if (p == null || !current(s.b) || (s.a != null && !current(s.a)) || (s.c != null && !current(s.c)))
    {
        ::P5EReuseStop("lost-entity")
        return 30.0
    }
    s.distance = (p.GetOrigin() - s.blue).Length()
    local now = Time()
    if (s.phase == 0)
    {
        if (now > s.deadline) { ::P5EReuseStop("approach-timeout"); return 30.0 }
        if (s.distance > 23.0) return 0.04
        mark(s, "approach", s.first)
        s.phase = 1
        s.deadline = now + 3.0
    }
    else if (s.distance > 36.0 || s.distance < 11.0)
    {
        ::P5EReuseStop("left-before-release")
        return 30.0
    }
    else if (now >= s.deadline)
    {
        if (s.phase == 1)
        {
            self.SetOrigin(s.other)
            mark(s, "B-in", s.b.slot)
            s.deadline = now + 0.75
        }
        else if (s.phase == 2)
        {
            mark(s, "delete-A", s.first)
            s.a.entity.Kill()
            s.a = null
            s.deadline = now + 1.6
        }
        else if (s.phase == 3)
        {
            // Let the host allocate C. Never force a slot or retry until it matches.
            s.c = crate(s.place)
            if (s.c == null) { ::P5EReuseStop("spawn-C-failed"); return 30.0 }
            mark(s, "spawn-C", s.c.slot)
            s.deadline = now + 0.75
        }
        else if (s.phase == 4)
        {
            self.SetOrigin(s.park)
            mark(s, "B-out", s.b.slot)
            s.deadline = now + 1.5
        }
        else
        {
            mark(s, "delete-C", s.c.slot)
            ::P5EReuseStop("released")
            return 30.0
        }
        s.phase++
    }
    return 0.04
}

local function start()
{
    if (::P5EReuse != null || ("P5EActor" in getroottable() && ::P5EActor != null))
    { printl("[P5E] Another fixture is running."); return }
    if (!("p5e1" in getroottable()) || ::p5e1.len() != 5)
    { printl("[P5E] Copy this trial's p5e1 line first."); return }
    local pair = ::p5e1
    local p = PlayerInstanceFromIndex(1)
    if (p == null || (p.GetOrigin() - pair[2]).Length() < 32)
    { printl("[P5E] Stand several steps back from blue."); return }
    local side = pair[0] - pair[1]
    local place = pair[1] + side * 0.5
    local park = pair[1] - side * 1.25
    local a = crate(place)
    if (a == null) { printl("[P5E] Spawn A failed."); return }
    local b = crate(park)
    if (b == null || !b.entity.ValidateScriptScope())
    {
        if (current(a)) a.entity.Kill()
        if (current(b)) b.entity.Kill()
        printl("[P5E] Spawn B or scope failed.")
        return
    }
    ::P5EReuse = {
        a = a, b = b, c = null, first = a.slot, blue = pair[2], place = place,
        other = pair[1] - side * 0.5, park = park, phase = 0, deadline = Time() + 60.0,
        distance = (p.GetOrigin() - pair[2]).Length(),
        rows = "frame,time,event,slot,playerDist\n",
        file = "portal_5e_reuse_" + pair[3] + "_" + pair[4] + "_" + GetFrameCount() + ".csv"
    }
    mark(::P5EReuse, "spawn-A", a.slot)
    mark(::P5EReuse, "spawn-B", b.slot)
    local scope = b.entity.GetScriptScope()
    scope.P5EReuseThink <- step
    AddThinkToEnt(b.entity, "P5EReuseThink")
    printl("[P5E] ready A=" + a.slot + " B=" + b.slot + " Walk straight into blue and hold forward for 8 seconds.")
}

start()
