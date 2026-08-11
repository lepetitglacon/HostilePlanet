# Hostile Planet

> A [Satisfactory](https://www.satisfactorygame.com/) mod where **the world reacts to your
> industry**. Wildlife doesn't attack because a timer said so — it attacks because your factory has
> become a problem for the planet.

> ⚠️ **Alpha.** Systems are in place and playable, balance is not final, and saves may need to be
> restarted between versions. Requires SML `^3.12.0` and game build `>=491125`.

---

## What this mod does

Vanilla Satisfactory wildlife is scenery: it stands where it spawned and bites you if you walk into
it. Hostile Planet turns it into an **opponent that keeps score**.

- **Your factory generates Threat.** Buildings, power draw and time played feed a global threat
  level, plus a local pressure map — the planet knows *where* you built, not just *that* you built.
- **Nests turn that threat into force.** Every hostile creature spawner on the map becomes a nest
  with a strength gauge that fills faster the more you built nearby.
- **Attacks come from somewhere.** When nests are charged, they send a raid that physically travels
  from the nest to a target sector of your base. You can see it coming, intercept it, or lose
  machines.
- **Buildings can be broken.** Creatures damage structures; broken machines stop working until
  repaired.
- **You can fight back at the source.** Nests have a destructible body. Clearing one calms the
  region for a long while — but the biome's remaining nests get angrier.
- **Defending costs production.** Turrets are factory machines, not decorations: they eat ammo off a
  belt and spit spent casings onto another one.

Everything is configurable from the in-game **Mods → Hostile Planet** menu. See
[Difficulty presets](#difficulty-presets).

---

## Install

1. Install the [Satisfactory Mod Manager](https://ficsit.app/) and let it install SML.
2. Install **Hostile Planet** from the Mod Manager (or drop the `.smod` into your mods folder).
3. Start or load a save. The mod arms itself automatically.

Configure it in-game under **Menu → Mods → Hostile Planet**.

> **Config changes apply on the next world load.** The mod reads its settings once, when the world
> starts. Change a value, then reload your save.

---

## The systems

### Threat

A global gauge (0–100 by default) fed by your building count, power consumption and time played, on
top of a **local pressure grid** — a nest next to a single miner is not under the same pressure as a
nest next to your main hub. Threat is what makes nests charge faster.

### Nests

Hostile spawners already placed on the map are promoted to nests. Each one has:

- a **strength gauge** that fills with local threat;
- a **faction**, taken from the biome it sits in;
- a **territory** — build inside it and you feed it;
- a **destructible body** you can attack. Destroying it is permanent: that spot never becomes a nest
  again.

Two things happen when a nest dies. Locally, the area gets a long **relief** period where nearby
nests charge much more slowly — that's the reward for clearing. Globally, the biome's faction holds
a **grudge**: its remaining nests charge faster, permanently, one step per nest lost. Half-clearing
a swamp leaves it more dangerous than an untouched one.

### Waves

When nests are charged, the wave director picks the best-placed ones and sends them **together**:
several nests, several directions, one wave. It then waits for the whole wave to resolve before the
next one is allowed.

A raid travels at walking pace from its nest to its target. Out of sight it is simulated cheaply; it
materialises into real creatures as it gets close to you. If it reaches your base while you are
somewhere else, it does its damage anyway — you come home to broken machines.

An on-screen banner tracks each incoming group: how many, how far, and the damage report when it's
over.

### Sieges and repairs

Buildings have hit points. A machine reduced to zero stops working until it's fixed. You can repair
by hand with the repair tool, or automate it with a **maintenance station** that consumes repair kits
and covers a radius.

### Turrets and the war economy

A turret is built from the same base as a Constructor, which means it behaves like one:

```
                 ┌───────────────── ammo belt ──────────────────┐
   Powder ─▶ [ Constructor: recycling ] ─▶ Ammo ─▶ [ TURRET ] ─▶ fire
                 ▲                                     │
                 └───────────── casing belt ◀──────────┘   (with losses)
```

- **Input:** a belt feeds it ammunition. No ammo, no shots.
- **Output:** it ejects spent casings onto another belt.
- **Recycling:** a casing plus powder makes a new round — so a quiet base runs a nearly closed loop,
  while a base under fire bleeds metal and forces you to keep an ammo line running.

### Weapons

A melee weapon with an area-of-effect swing (and a shockwave at higher tiers), and a bolt-action
precision rifle with a scope, for players who prefer to meet the raid on the road.

### Radar

A scanner that shows nearby creature contacts, including the ones that aren't rendered yet — the
raid crossing the valley toward you shows up before you can see it.

---

## Difficulty presets

The mod ships with a middle-of-the-road setup. These three presets are complete, tested-shape
starting points — copy the whole column into **Mods → Hostile Planet**, then reload your save.

| Setting | Section | 🌱 **Colonist**<br>~1 wave / 30 min | ⚙️ **Pioneer**<br>~1 wave / 10 min | 🔥 **War Zone**<br>~1 wave / 5 min |
|---|---|---:|---:|---:|
| Minimum phase for assaults | Fauna | **2** | **1** | **0** |
| Delay between assaults (s) | Fauna | **1520** | **360** | **120** |
| Nests per wave | Fauna | **2** | **4** | **8** |
| Simultaneous assaults | Fauna | 8 | 8 | **12** |
| Assault movement speed | Fauna | **250** | 300 | **400** |
| Off-screen damage / creature / s | Fauna | **1** | 2 | **4** |
| Attack threshold | Nests | **70** | 50 | **35** |
| Strength gained per second | Nests | **0.01** | 0.02 | **0.04** |
| Strength per threat point / s | Nests | **0.005** | 0.01 | **0.02** |
| Territory radius | Nests | **10000** | 15000 | **25000** |
| Building weight | Threat | **0.03** | 0.05 | **0.08** |
| Power weight | Threat | **0.03** | 0.05 | **0.08** |
| Playtime weight | Threat | **0.3** | 0.5 | **1.0** |
| Turret damage per shot | Turrets | **15** | 10 | 10 |

**What each preset feels like**

- 🌱 **Colonist** — nothing happens until you've passed the second Space Elevator phase. Raids are
  small, come from two nests, walk slowly, and half an hour of quiet sits between them. Threat barely
  grows. Build your factory; the planet is background noise you'll deal with eventually.
- ⚙️ **Pioneer** — the intended experience. Roughly every ten minutes, four nests send raids from
  different directions at whatever sector of your base is worth hitting. Enough pressure that
  undefended outposts get eaten, enough breathing room that you keep playing Satisfactory.
- 🔥 **War Zone** — attacks from the first minute of the save. Eight nests per wave, faster
  creatures, four times the off-screen damage, and threat that climbs whatever you do. Turrets and
  a maintenance line stop being optional. **Watch your framerate**: eight nests at late-game
  populations can put well over a hundred creatures on the map at once.

### How the wave rhythm actually works

There is no single "one wave every X minutes" setting, because the cadence is a *result*. The cycle
is:

```
wave launches  →  raids walk to their targets  →  they fight (or resolve off-screen)
                                                        │
                          last group resolved ──────────┘
                                    │
                                    └──▶ "Delay between assaults" starts counting
                                              │
                                              └──▶ next wave allowed
```

So:

```
period ≈ wave duration + "Delay between assaults"

wave duration ≈ (distance from nest to target ÷ assault speed) + fight time
              ≈ 4 min with default settings
```

Which gives, at default assault speed with a 4-nest wave:

| You want | Set "Delay between assaults" to | Resulting period |
|---|---:|---|
| A wave every **5 min** | **60 s** | ~5 min |
| A wave every **10 min** | **360 s** | ~10 min |
| A wave every **30 min** | **1560 s** | ~30 min |

Two caveats worth knowing:

- **Raising "nests per wave" also spaces waves out.** More groups means the wave takes longer to
  fully resolve, and the delay only starts after the last one. Bigger and rarer come together — you
  don't have to trade one for the other.
- **The delay is a floor, not a promise.** If no nest is charged and in range of anything worth
  attacking, nothing launches, however long you've waited. Early game, or after you've cleared the
  nests around you, waves are limited by nest strength instead — that's what the Nests section
  controls.

---

## Settings reference

**Threat** — how much your industry bothers the planet.

| Setting | Default | What it does |
|---|---:|---|
| Max threat | 100 | Ceiling of the gauge. Above 100, everything reading threat gets more aggressive. |
| Rise rate / Fall rate | 100 / 1 | How fast threat tracks your factory up and down. A low fall rate means demolishing doesn't calm the planet immediately. |
| Building weight | 0.05 | Threat added per placed building. 0 = building bothers nobody. |
| Power weight | 0.05 | Threat added per MW consumed. |
| Playtime weight | 0.5 | Threat added per hour played. This is the term that guarantees pressure grows even if you build nothing. |

**Fauna** — creature behaviour and wave rhythm.

| Setting | Default | What it does |
|---|---:|---|
| Vanilla spawning | on | Let the game spawn its own creatures alongside the mod's. |
| Delay between assaults | 90 s | Time after a wave fully resolves before the next one may launch. See above. |
| Nests per wave | 4 | How many nests attack **together**. 1 restores single-attack behaviour. |
| Simultaneous assaults | 8 | Safety ceiling on groups moving at once, map-wide. 0 disables assaults entirely. |
| Off-screen damage / creature / s | 2 | Damage to a base attacked while you're elsewhere. |
| Minimum phase for assaults | 1 | Space Elevator phase before automatic attacks begin. Raise it for a quiet start. |
| Assault movement speed | 300 | How fast a raid crosses the map (cm/s). This is your reaction time. |

**Nests** — how fast a nest charges and how hard it hits.

| Setting | Default | What it does |
|---|---:|---|
| Strength per second | 0.02 | Base growth, independent of threat. |
| Strength per threat point / s | 0.01 | Extra growth proportional to local threat. This is the link between your factory and how angry nests get. |
| Attack threshold | 50 | Strength a nest must reach before it can launch. |
| Territory radius | 15000 | Area a nest calls its own (cm). Building inside feeds it. |

**Turrets**

| Setting | Default | What it does |
|---|---:|---|
| Damage per shot | 10 | Damage dealt to a creature. |
| Range | 3000 | Maximum engagement distance (cm). |
| Delay between shots | 0.5 s | Shorter means higher rate of fire, and proportionally more ammo. |

**Maintenance**

| Setting | Default | What it does |
|---|---:|---|
| Repair radius | 30000 | Area covered by one maintenance station (cm). |
| Repair interval | 5 s | Time between repair passes. |

**Performance** — these don't change the rules, they buy framerate.

| Setting | Default | What it does |
|---|---:|---|
| Frame budget (ms) | 6 | How much frame time the mod allows itself for wildlife. Lower it if hordes make the game stutter. |
| Spawns per frame | 5 | Creatures materialised per frame at most. Lower smooths out the arrival of a horde. |
| Instantiation distance | 25000 | Beyond this, creatures stop being actors and run as cheap simulation (cm). |
| Full creature distance | 10000 | Within this, a creature gets full AI and animation. The most expensive setting (cm). |
| Damage effect distance / count | 8000 / 24 | Visual effects on damaged buildings. |

---

## FAQ

**Nothing is attacking me. Is it broken?**
Most likely the phase gate: by default nothing launches before Space Elevator phase 2 (setting value
`1`). Nests still charge in the meantime — the pressure is building, it just hasn't been released.

**Can I use this on an existing save?**
Yes. Nests are created from spawners already on the map, so an existing world works. Back it up
first anyway — this is alpha software.

**Does it work in multiplayer / on a dedicated server?**
Untested. Treat it as single-player for now.

**I destroyed a nest and my area got *more* dangerous.**
That's the design. Clearing a nest calms its immediate surroundings, but the biome's faction reacts:
its remaining nests charge faster. Finish what you start, or leave the biome alone.

**My framerate drops during a big wave.**
Lower **Nests per wave**, then **Frame budget** and **Full creature distance** in the Performance
section. Those three, in that order.

---

## Project status

Version `0.3.0`, working toward `0.4` (defense). Task tracking lives in the
[GitHub issues](../../issues): one parent issue per version, tasks as sub-issues.

Versions: [v0.1 #1](../../issues/1) · [v0.2 #2](../../issues/2) · [v0.3 #3](../../issues/3) ·
[v0.4 #4](../../issues/4) · [v0.5 #5](../../issues/5) · [v0.6 #6](../../issues/6) ·
[v0.7 #7](../../issues/7) · [v1.0 #8](../../issues/8)

Planned, not yet built: creature roles (tank, flyer, burrower, EMP…), biome factions with distinct
rosters, alien structures and bosses, the full turret and ammunition tier ladder.

---

## Building from source

- **Mod reference:** `HostilePlanet` · **Type:** C++ + Blueprint (GameFeature)
- **Dependencies:** SML `^3.12.0` · **Game version:** `>=491125`

This repository contains only the mod. It goes into an SML starter project under
`Mods/HostilePlanet/`, then packages through the editor's **Alpakit** panel into an installable
`.smod`.

| Path | Contents |
|---|---|
| `Source/HostilePlanet/` | C++ module, one folder per feature |
| `Content/` | Blueprint assets, including the `GameFeatureData` |
| `Config/`, `Resources/` | Plugin configuration and icon |
| `docs/` | Design notes, implementation plans, editor/Blender/Wwise walkthroughs |
| `*.sh` | Build, package and editor scripts |

Internal documentation is written in French: [`CLAUDE.md`](CLAUDE.md) for the design vision and code
rules, [`DEV.md`](DEV.md) for the development loop and environment, [`ROADMAP.md`](ROADMAP.md) for
the version plan.

## License

To be defined.
