# Simple Construction Script (SCS) Hooks

> **❗ IMPORTANT**
>
> As of SML 3.11, this system has been deprecated in favor of the
> [Actor Mixins](ActorMixins.md) system.

Introduced in SML3.5, Blueprint Simple Construction Script hooks allow adding modded
[Components](https://docs.unrealengine.com/5.1/en-US/components-in-unreal-engine/)
to any blueprint-based actor.

Mods can define Blueprint SCS Hooks in their
[Game Instance Module](ModModules.md#_game_instance_bound_module_ugameinstancemodule) under Class Defaults -> Advanced -> Hooks -> Blueprint SCSHooks

This system is very flexible and it is difficult to summarize its capabilities.
Here are some example usages:

* Spawn a component on the player character that does some custom logic
  * Example Mod uses this to add a hat to the player if they have an Example Item in their inventory.
         Note that the component is always spawned, but custom logic controls if the hat is visible to the player.
* Easily track (and potentially store with the save file) per-player data that is guaranteed to exist by hooking the construction of BP_PlayerState
  * The open-source [Free Samples](https://ficsit.app/mod/FreeSamples) mod
         attaches a FreeSampleDataComponent to each BP_PlayerState with this configuration on its RootInstance_FreeSamples blueprint:
         ![FreeSamples SCS Hook Example](https://docs.ficsit.app/satisfactory-modding/latest/_images/SCSHook_Example_FreeSamples.png)
