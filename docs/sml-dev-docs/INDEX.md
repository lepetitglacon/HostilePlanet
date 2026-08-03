# Index — Doc de developpement SML (corpus local)

Corpus Markdown de la doc officielle **Development** de Satisfactory Modding, converti pour lecture directe (par un LLM ou a la main). Focus Linux : voir le parcours ci-dessous.

> Source : `satisfactorymodding/Documentation`, dossier `modules/ROOT/pages/Development` — commit `397f6e0` (2026-07-19). Voir [README.md](README.md) pour re-synchroniser.

## Parcours de demarrage (Linux)

1. **[LinuxSetup](pages/Linux/LinuxSetup.md)** — Installer l'environnement de dev complet sous Linux (toolchain, moteur modde, dependances).
2. **[StarterProjectStructure](pages/BeginnersGuide/StarterProjectStructure.md)** — Comprendre la structure du starter project une fois installe.
3. **[project_setup](pages/BeginnersGuide/project_setup.md)** — Configurer le projet et generer les fichiers (etapes agnostiques + specifiques).
4. **[setup](pages/Cpp/setup.md)** — Mettre en place la compilation C++ (UBT, modules, targets).
5. **[index](pages/BeginnersGuide/SimpleMod/index.md)** — Construire un premier mod complet de bout en bout.
6. **[index](pages/ModLoader/index.md)** — Explorer les APIs SML une fois les bases acquises.
7. **[LinuxCi](pages/Linux/LinuxCi.md)** — Automatiser les builds Linux en CI.

## Carte complete du corpus

### Guide du debutant

_Parcours pas-a-pas : setup projet, structure du starter, premier mod complet (SimpleMod), publication._

- [Adding an In-Game Mod Icon](pages/BeginnersGuide/Adding_Ingame_Mod_Icon.md) — The in-game mods list, accessible from the main menu, allows you to view and configure all loaded mods.
- [Creating a Git Repo for your Mod](pages/BeginnersGuide/CreateGitRepo.md) — Once you have started working on a mod of your own, you should set up a repository to store your mod’s files.
- [Importing Another Mod](pages/BeginnersGuide/ImportingAnotherMod.md) — The modding documentation requires time to update and can only cover so much.
- [Learning Git for Modding](pages/BeginnersGuide/LearnGit.md) — This page provides a brief introduction to Git in the context of modding Satisfactory
- [Releasing A Mod](pages/BeginnersGuide/ReleaseMod.md) — Once you consider that one of your mods is ready to be released,
- [Next Steps](pages/BeginnersGuide/SimpleMod/NextSteps.md) — You’ve reached the end of the getting started guide - congratulations!
- [Buildable](pages/BeginnersGuide/SimpleMod/buildable.md) — Next up, we’ll make a decorative buildable - the Plantpot of Knowledge,
- [Plugin Setup and Game World Module](pages/BeginnersGuide/SimpleMod/gameworldmodule.md) — To get started with our mod, we’ll need to make a new Unreal plugin using Alpakit’s wizard.
- [Create a Simple Mod](pages/BeginnersGuide/SimpleMod/index.md) — Now that you have learned the core concepts of Satisfactory modding, you can get started on creating your first mod.
- [Create an Item](pages/BeginnersGuide/SimpleMod/item.md) — Now that you’ve created a custom Recipe and Schematic, let’s create a custom Item.
- [Machine Interaction GUI](pages/BeginnersGuide/SimpleMod/machines/SimpleInteraction.md) — Let’s create a simple interaction GUI for our Item Counter Machine.
- [Item Counter Machine](pages/BeginnersGuide/SimpleMod/machines/SimpleMachine.md) — In this chapter we’ll create a machine which simply counts the items and types of items that pass through it, outputting them again on the other side.
- [Solar Generator](pages/BeginnersGuide/SimpleMod/machines/SolarPanel.md) — In this chapter we will create a simple custom power generator -
- [Recipe vs Schematic](pages/BeginnersGuide/SimpleMod/recipe.md) — Now that we’ve got the basic structure of our mod set up,
- [Starter Project](pages/BeginnersGuide/StarterProject/ObtainStarterProject.md) — The Starter Project is distributed by the Satisfactory Modding team
- [You're Cloning the Starter Project](pages/BeginnersGuide/StarterProject/StarterProjectViaClone.md) — You’ve chosen to clone the Starter Project repository.
- [Downloading a Zip](pages/BeginnersGuide/StarterProject/StarterProjectViaZip.md) — You’ve chosen to download a zip of the Starter Project repository.
- [Starter Project Structure](pages/BeginnersGuide/StarterProjectStructure.md) — Now that you’ve got your modding environment set up, let’s go over what files and folders came with the Starter Project.
- [Required Software](pages/BeginnersGuide/dependencies.md) — To get started with modding Satisfactory,
- [Generating Item and Building Icon Files](pages/BeginnersGuide/generating_icons.md) — This docs page has yet to be written. Looking to help out? Feel free to contribute.
- [Getting Started](pages/BeginnersGuide/index.md) — In this section, we will guide you through the process of
- [Overwriting and Modifying Existing Content](pages/BeginnersGuide/overwriting.md) — It is possible to overwrite or modify content from the base game or from other mods.
- [Project Setup](pages/BeginnersGuide/project_setup.md) — Now that you’ve installed all of the prerequisite software

### C++

_Mise en place du toolchain C++, cookbook, hooking, debugging, recuperation de donnees Blueprint._

- [Cookbook](pages/Cpp/Cookbook.md) — Collection of assorted code snippets and useful approaches.
- [Working with Assets and Blueprint-Defined Data from C++](pages/Cpp/GettingBpData.md) — When working with C++ code and hybrid mods, you may encounter situations where you need to reference and operate on assets.
- [Debugging](pages/Cpp/debugging.md) — You can debug your own C++ code using the Visual Studio debugger and use Function Breakpoints to "track" execution vanilla code even without the source...
- [Native Hooking](pages/Cpp/hooking.md) — Native Hooking is a C++ exclusive feature of SML that allows you to attach a custom function body to an existing C++ function.
- [C++ Modding](pages/Cpp/index.md) — Utilizing C++ code in your mod allows access to a much wider variety of game systems and features.
- [C++ Setup](pages/Cpp/setup.md) — In order to get started with C++ modding, you should first follow the Getting Started guide.
- [Third Party Libraries](pages/Cpp/thirdparty.md) — Adding third-party C++ libaries to your mod is possible but requires some additional setup.

### SML (ModLoader)

_APIs de Satisfactory Mod Loader : subsystems, modules, registres, hooks Blueprint, config, logging, chat commands._

- [Access Transformers](pages/ModLoader/AccessTransformers.md) — UE-CSS 4.25.3 build 42 adds a new feature: the ability to make accessors for fields, add friend classes, and make properties BlueprintReadWrite without...
- [Actor Mixins](pages/ModLoader/ActorMixins.md) — Actor Mixins are an extension of the Blueprint Hook System
- [Blueprint Hooking System](pages/ModLoader/BlueprintHooks.md) — SML3.11 introduces a new Blueprint Hooking system that allows modifying the behavior of existing Blueprint functions via custom code.
- [Blueprint Library](pages/ModLoader/BlueprintInterface.md) — SML provides numerous helpful blueprint function libraries,
- [Chat Commands](pages/ModLoader/ChatCommands.md) — SML adds a system allowing you to add your own chat commands.
- [Configuration](pages/ModLoader/Configuration.md) — SML adds a neat configuration system that allows you to easily define
- [Content Tag Registry](pages/ModLoader/ContentTagRegistry.md) — Introduced in SML3.8, the Content Tag Registry is an
- [Extended Attribute Provider](pages/ModLoader/ExtendedAttributeProvider.md) — Introduced in SML3.8, ISMLExtendedAttributeProvider is an interface
- [Game Map Registry](pages/ModLoader/GameMapRegistry.md) — Introduced in SML3.5, the Game Map Registry is a
- [SML Logging](pages/ModLoader/Logging.md) — The SML Logging system is an essential resource when developing your mod,
- [Mod Modules](pages/ModLoader/ModModules.md) — Mod Modules are a system provided by SML that allows for simple hooking into the engine life-cycle
- [Registry](pages/ModLoader/Registry.md) — SML provides a few registry mechanisms for quick and easy content management.
- [Session Settings](pages/ModLoader/SessionSettings.md) — Introduced in SML3.5, Session Settings
- [Simple Construction Script (SCS) Hooks](pages/ModLoader/SimpleConstructionScript.md) — Introduced in SML3.5, Blueprint Simple Construction Script hooks allow adding modded
- [Mod Subsystems](pages/ModLoader/Subsystems.md) — Subsystems are actors that exist only once in the world
- [Widget Blueprint Hooks](pages/ModLoader/WidgetBlueprintHooks.md) — Introduced in SML3.5, Widget Blueprint Hooks can be used to add your custom widget into one of the existing game widgets.
- [SML](pages/ModLoader/index.md) — The Satisfactory Mod Loader provides framework for all the stuff you as modder might encounter

### Systemes du jeu

_Sous-systemes concrets du jeu a etendre : inventaire, crafting, connecteurs, reseau electrique, sauvegarde, holograms, multijoueur..._

- [Abstract Instance](pages/Satisfactory/AbstractInstance.md) — Coffee Stain created the Abstract Instance system
- [Creating ADA and In-game Inbox Messages](pages/Satisfactory/AdaMessages.md) — Ada messages can add an immersive feel to your mods fitting in with every in game milestone unlock.
- [Audio](pages/Satisfactory/Audio.md) — Adding sound effects and music via mods can really help bring them to life.
- [What is a Buildable Hologram?](pages/Satisfactory/BuildableHolograms.md) — Buildable Holograms control the logic of what happens when constructing buildings and where players can place them.
- [Chainsaw and Foliage](pages/Satisfactory/Chainsawable.md) — In Satisfactory, the location of foliage is stored
- [Cheat Board](pages/Satisfactory/CheatBoard.md) — Beginning with the 1.0 release, Coffee Stain now distributes their Unreal Cheat Board with the game.
- [In-Game Clipboard](pages/Satisfactory/Clipboard.md) — Satisfactory offers a clipboard functionality to copy-paste configuration options between machines.
- [Conditional Property Replication](pages/Satisfactory/ConditionalPropertyReplication.md) — Conditional Property Replication was introduced in the 1.0 release
- [Conveyor Rendering (Outdated)](pages/Satisfactory/ConveyorRendering.md) — Introduced with Update 4 was a new complex, high performance rendering system for item conveyers.
- [Crafting](pages/Satisfactory/Crafting.md) — The crafting system used by Satisfactory is relatively straightforward and
- [Custom Levels](pages/Satisfactory/CustomLevels.md) — Features introduced in SML3.5.0 and Satisfactory Update 8
- [Vanilla Dedicated Server API](pages/Satisfactory/DedicatedServerAPIDocs.md) — The 1.0 release introduced two API endpoints to the base game’s dedicated servers.
- [Enhanced Input System](pages/Satisfactory/EnhancedInputSystem.md) — Unreal Engine 5 introduces the Enhanced Input System which assits games in handling user input.
- [Factory-Connectors](pages/Satisfactory/FactoryConnectors.md) — Factory connectors are Satisfactory’s system for transferring items from one machine to the next.
- [Factory Legs](pages/Satisfactory/FactoryLegs.md) — Satisfactory machinery often includes "legs" to appear sturdily supported even when placed on uneven ground.
- [Factory Tick](pages/Satisfactory/FactoryTick.md) — As you may be aware, Coffee Stain Studios added parallelization (aka. Multithreading) in Update 3.
- [Satisfactory Game Feature Data System](pages/Satisfactory/GameFeatureDataAsset.md) — Introduced in 1.2, Satisfactory uses the
- [Icon Libraries](pages/Satisfactory/IconLibrary.md) — Extending the set of icons available for use in the game’s sign, map stamps, and map icon system requires creating an Icon Library data asset.
- [Inventories and Items](pages/Satisfactory/Inventory.md) — The native AFGItemDescriptor class, who would have thought,
- [Item Crates](pages/Satisfactory/ItemCrate.md) — If you dismantle a building and you don’t have enough space in your inventory to hold its ingredients and contents,
- [Modding Without Satisfactory Mod Loader](pages/Satisfactory/ModsWithoutSML.md) — Back in Update 3,
- [Multiplayer](pages/Satisfactory/Multiplayer.md) — Although not all mods need special code to handle multiplayer,
- [Ore Scanner](pages/Satisfactory/OreScanner.md) — In order to add a custom ore node type to the ore scanner,
- [Paintable Materials & Tintable Lights](pages/Satisfactory/Paintable.md) — Making things paintable is not as difficult as it may seem. You can use the existing materials, or create your own implementation.
- [Power-Network](pages/Satisfactory/PowerNetwork.md) — We currently don’t really know how the power network works, but we do
- [Resource Sink](pages/Satisfactory/ResourceSink.md) — By default, modded items can’t be fed into the AWESOME Sink
- [Save Game](pages/Satisfactory/Savegame.md) — Save Games are crucial for keeping state information of machines and such between game sessions.
- [Schematics](pages/Satisfactory/Schematic.md) — Schematics are Coffee Stain Studios' answer to a research system.
- [To-Do List and Shopping List](pages/Satisfactory/ShoppingList.md) — Satisfactory offers players a to-do list to keep track of items to craft and leave notes for themselves and other multiplayer players.
- [Satisfactory](pages/Satisfactory/index.md) — In this section we will discuss some technical concepts and Coffee Stain Studios implementations on which Satisfactory operates. Reading and...

### Unreal Engine

_Notions UE5 utiles au modding : code, Blueprints, CoreRedirects, classes de string, ressources d'apprentissage._

- [Blueprints](pages/UnrealEngine/BluePrints.md) — The Blueprint system is a node-based visual coding language for
- [Code & Content](pages/UnrealEngine/Code.md) — In Unreal we have generally two types of codes and one type of content.
- [Core Redirect](pages/UnrealEngine/CoreRedirect.md) — A Core Redirect is an Unreal Engine system that allows you to tell the game and editor to expect to find an asset path in a different location than usual.
- [Unreal String Classes](pages/UnrealEngine/StringClasses.md) — Unreal offers different storage types for strings, each with its own use case.
- [Unreal Learning Resources](pages/UnrealEngine/UnrealLearningResources.md) — Although this documentation site covers many aspects of modding Satisfactory,
- [Unreal Engine](pages/UnrealEngine/index.md) — Satisfactory uses a customized version of Unreal Engine (UE) 5.6.1 by Epic Games as its game engine.

### Linux

_Setup de l'environnement de dev sous Linux et integration continue Linux. >>> Cle pour ce projet <<<_

- [Linux Continuous Integration (CI)](pages/Linux/LinuxCi.md) — As of SML 3.12, we build binaries for SML and the custom Unreal Engine from Linux CI runners.
- [Linux Modding Environment Setup](pages/Linux/LinuxSetup.md) — Although Satisfactory does not have official Linux support,

### Modelisation 3D

_Import de meshes, materiaux principaux du jeu, projection Panini, conventions de style._

- [Main Materials](pages/Modeling/MainMaterials.md) — This is a breakdown of how to use some of the master/common materials found in Satisfactory. While not exhaustive and updated manually it should be...
- [First Person Rendering with Panini Projection](pages/Modeling/PaniniProjection.md) — Satisfactory’s rendering pipeline utilizes a vertex shader to render the pioneer’s arms and equipment correctly.
- [Getting Started](pages/Modeling/index.md) — In this section, we will cover a variety of topics about making models and visuals for Satisfactory mods.
- [Setting Up a Workflow](pages/Modeling/setup.md) — Getting your custom models into the game has a few steps along the way. This process will guide those who already know how to use Blender and already...
- [Satisfactory Style](pages/Modeling/style.md) — Satisfactory’s style sits in a bit of a grey zone on the edge of popular styles like CyberPunk. Similar to Cyberpunk its futuristic, impersonal,...

### Outils editeur

_Outils de l'editeur fournis par SML (SMLEditor, editeur d'arbre de recherche, tests de fonctionnalites)._

- [Research Tree Editor](pages/EditorTools/SMLEditor/ResearchTreeEditor.md) — Have you been holding off on implementing a MAM research tree in your mod because of how tedious it is?
- [SMLEditor](pages/EditorTools/SMLEditor/SMLEditor.md) — It contains a number of helpful utilities for mod developers.
- [SML Feature Tests](pages/EditorTools/SMLFeatureTests/SMLFeatureTests.md) — Since it does not always follow good mod coding practices in the interest of being a more useful test,

### Migrations

_Guides de migration de code (hooks Blueprint, Simple Construction Script)._

- [Migrating to Blueprint Hook Assets](pages/Migration/BpHookMigrationGuide.md) — Migrating a pre-SML3.11 blueprint hook to the new Hook Asset system is relatively straightforward
- [Migrating SCS Hooks to Mixins](pages/Migration/ScsMigrationGuide.md) — Migrating from a SCS Hook to a Mixin is easy because you already have all the information you need in your Mod Game Instance Module.

### Pages generales

_Concepts de modding, extraction/reutilisation des fichiers du jeu, dependances, localisation, mises a jour de version SML._

- [ExampleMod Feature List](pages/ExampleModDirectory.md) — This page exists to signpost the features demonstrated in the Starter Project’s ExampleMod.
- [Extracting Game Files](pages/ExtractGameFiles.md) — Having access to the model and texture files used by Coffee Stain
- [Localizing your Mod](pages/Localization.md) — Satisfactory has been translated to multiple languages other than English.
- [Open Source Examples](pages/OpenSourceExamples.md) — It’s impossible for this documentation to cover every aspect of making Satisfactory mods.
- [Optional Mod Dependencies](pages/OptionalModDependencies.md) — To make optional instead of required, in uplugin, set the mod’s "Plugins" entry field "Optional" to true.
- [Reusing Base Game Files](pages/ReuseGameFiles.md) — Sometimes you may want want to directly reuse the game’s
- [Testing Your Mods](pages/TestingResources.md) — Testing your mods to ensure that content is accessible
- [Updating from SML 2.2.1](pages/UpdatingFromSml2.md) — A lot of things have changed both behind the scenes and on the
- [Upgrading from SML 3.10.x to 3.11.x](pages/UpdatingFromSml310.md) — SML3.11 brings support for Satisfactory 1.1,
- [Upgrading from SML 3.11.x to 3.12.x](pages/UpdatingFromSml311.md) — SML3.12 brings support for Satisfactory 1.2.
- [Upgrading from SML 3.4.x to 3.5](pages/UpdatingFromSml34.md) — SML3.5 brings support for Unreal Engine 5 and a number of new game systems.
- [Upgrading from SML 3.5.x to 3.6.x](pages/UpdatingFromSml35.md) — SML3.6 brings support for Unreal Engine 5.2 and the Early Access release Satisfactory Update 8.
- [Upgrading from SML 3.6.x to 3.7.x](pages/UpdatingFromSml36.md) — SML3.7 brings the first round of features required for dedicated server support
- [Upgrading from SML 3.7.0 to 3.8.x](pages/UpdatingFromSml37.md) — SML3.8 brings support for the game’s 1.0 release, as well as a few new toys and fixes to long-running bugs.
- [Upgrading from SML 3.8.0 to 3.9.x](pages/UpdatingFromSml38.md) — SML3.9 fixes some bugs, adds developer utilities,
- [Upgrading from SML 3.9.x to 3.10.x](pages/UpdatingFromSml39.md) — SML3.10 expands modding capabilities, adds developer utilities, and fixes some bugs.
- [Updating/Supporting Dedicated Servers](pages/UpdatingToDedi.md) — The contents of this page have been moved to
- [Updating your Mod and Starter Project](pages/UpdatingToNewVersions.md) — When Coffee Stain updates Satisfactory,
- [Development](pages/index.md) — If you’d like to make your own mod, this section of the docs is for you!
- [Modding concepts](pages/modding_concepts.md) — In this section, we will provide information about many internal Satisfactory and Unreal Engine systems, as well as other important information...

