#include "Core/HP_GameWorldModule.h"

#include "Core/HP_PingCommand.h"
#include "Creatures/HP_SpawnCommand.h"
#include "Threat/HP_ThreatCommand.h"
#include "Threat/HP_ThreatSubsystem.h"
#include "Siege/HP_DamageCommand.h"
#include "Integrity/HP_RepairCommand.h"
#include "Turrets/HP_CrankTurretSchematic.h"
#include "Turrets/HP_TargetingSubsystem.h"
#include "Turrets/HP_TurretCommand.h"
#include "Turrets/HP_TurretSchematic.h"
#include "Turrets/HP_ComponentsSchematic.h"
#include "Chat/HP_HistoryCommand.h"
#include "Nests/HP_NestCommand.h"
#include "Nests/HP_NestSchematic.h"
#include "Integrity/HP_MaintenanceKitSchematic.h"
#include "Integrity/HP_MaintenanceStationSchematic.h"
#include "Integrity/HP_RepairToolSchematic.h"
#include "Integrity/HP_IntegritySubsystem.h"
#include "Nests/HP_NestDirector.h"
#include "Debug/HP_HudCommand.h"
#include "Core/HP_DevUnlockSubsystem.h"
#include "Waves/HP_WaveCommand.h"
#include "Fauna/HP_FaunaCommand.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Fauna/HP_LootSubsystem.h"
#include "UI/HP_PanelCommand.h"
#include "Narrative/HP_AdoCommand.h"
#include "Narrative/HP_VoiceSubsystem.h"
#include "Scanner/HP_RadarCommand.h"
#include "Katana/HP_KatanaCommand.h"
#include "Katana/HP_KatanaSchematic.h"
#include "Weapons/HP_VacuumCommand.h"
#include "Weapons/HP_VacuumCleanerSchematic.h"

UHP_GameWorldModule::UHP_GameWorldModule()
{
	// Marque ce module comme "root" -> SML le découvre et le charge tout seul pour ce mod.
	bRootModule = true;

	// Enregistre nos commandes de chat au chargement du monde de jeu.
	mChatCommands.Add(AHP_PingCommand::StaticClass()); // /hp -> test pipeline, /hp rifle -> fusil de précision
	mChatCommands.Add(AHP_SpawnCommand::StaticClass()); // /spawn -> POC créatures
	mChatCommands.Add(AHP_ThreatCommand::StaticClass()); // /threat -> lire/forcer le Threat Level (module A)
	mChatCommands.Add(AHP_DamageCommand::StaticClass()); // /dmg -> boucle de siège étape 1 : HP + destruction bâtiment
	mChatCommands.Add(AHP_TurretCommand::StaticClass()); // /turret -> boucle tourelles étape 1 : un bâtiment existant tire sur les créatures
	mChatCommands.Add(AHP_HistoryCommand::StaticClass()); // /hist -> outil de dev : inspecte l'historique du chat (UHP_ChatDevSubsystem)
	mChatCommands.Add(AHP_NestCommand::StaticClass()); // /nest -> nids : spawner de créatures runtime (docs/nid-buildable-spawner.md)
	mChatCommands.Add(AHP_RepairCommand::StaticClass()); // /repair -> integrite : payer et remettre en etat (#45/#46)
	mChatCommands.Add(AHP_HudCommand::StaticClass()); // /hud -> HUD de debug extensible : chaque système y déclare sa section
	mChatCommands.Add(AHP_WaveCommand::StaticClass()); // /wave -> vagues qui voyagent hors champ (#50/#51)
	mChatCommands.Add(AHP_FaunaCommand::StaticClass()); // /fauna -> le mod reprend l'autorite sur la faune (#67/#69)
	mChatCommands.Add(AHP_PanelCommand::StaticClass()); // /panel -> panneau de dev a onglets : le HUD, mais cliquable
	mChatCommands.Add(AHP_AdoCommand::StaticClass()); // /ado -> fait parler ADO sans attendre le declencheur (docs/recettes/voix-et-messages-ado.md)
	mChatCommands.Add(AHP_RadarCommand::StaticClass()); // /radar -> ecran du scanner d'objets (docs/plan_radar_mobs.md)
	mChatCommands.Add(AHP_KatanaCommand::StaticClass()); // /katana -> chantier katana AOE : onde de coupe seule, avant l'arme
	mChatCommands.Add(AHP_VacuumCommand::StaticClass()); // /vacuum -> vacuum cleaner (#87) : give, rayon, calage du mesh

	// Chaîne buildable du nid : SML remonte tout seul recette + descripteur depuis le schematic
	// (AutoRegisterSchematicReferences) -> une ligne pour Schematic -> Recipe -> Descriptor -> Buildable.
	mSchematics.Add(UHP_NestSchematic::StaticClass()); // Nid alien posable (docs/nid-buildable-spawner.md, livraison B)

	// Schematic -> SML enregistre aussi, tout seul, la recette qu'il débloque et le descripteur
	// qu'elle produit (AutoRegisterSchematicReferences). D'où une seule ligne pour toute la chaîne
	// Schematic -> Recipe -> Descriptor -> Buildable de la tourelle.
	mSchematics.Add(UHP_TurretSchematic::StaticClass());

	// Les COMPOSANTS de défense (canon, douilles, munitions, #58) ont leur propre milestone, à part
	// de celui du bâtiment : la tourelle va être retravaillée, l'économie des munitions non.
	mSchematics.Add(UHP_ComponentsSchematic::StaticClass());
	// Poste de tir a manivelle (#86) : la premiere defense, celle d'AVANT la poudre. Tier 0, donc
	// disponible bien avant la tourelle automatique — c'est tout son role.
	mSchematics.Add(UHP_CrankTurretSchematic::StaticClass());

	// Kit de maintenance (#46) : meme chaine automatique, Schematic -> Recipe -> Descriptor.
	mSchematics.Add(UHP_MaintenanceKitSchematic::StaticClass());
	mSchematics.Add(UHP_MaintenanceStationSchematic::StaticClass()); // #60 : le poste de maintenance
	mSchematics.Add(UHP_RepairToolSchematic::StaticClass()); // #45 : l'outil de reparation a main
	mSchematics.Add(UHP_KatanaSchematic::StaticClass()); // katana mk1 : l'arme de melee AOE (chaine auto Schematic -> Recipe -> Descriptor)
	mSchematics.Add(UHP_VacuumCleanerSchematic::StaticClass()); // #87 : le vacuum cleaner, ramasse le loot des cadavres en zone

	// Subsystem persistant (AModSubsystem + IFGSaveInterface) : SML le spawn/restaure par nom.
	// C'est ce qui fait survivre la valeur de Threat à un save/load.
	ModSubsystems.Add(AHP_ThreatSubsystem::StaticClass());
	// Chef d'orchestre des vagues de siège, piloté par /siege (start/stop).
	// Outil de dév : donne l'accès à tous les schematics du mod au chargement. Un schematic
	// enregistré n'est PAS débloqué tout seul — sans lui, le contenu du mod reste introuvable
	// dans le menu de construction. À couper quand la vraie progression arrivera (#58).
	ModSubsystems.Add(AHP_DevUnlockSubsystem::StaticClass());
	// Arbitre des attaques de nids : sans lui, cinq nids charges attaquent la meme minute.
	ModSubsystems.Add(AHP_NestDirector::StaticClass());
	ModSubsystems.Add(AHP_IntegritySubsystem::StaticClass()); // #43 : memoire des batiments abimes
	// Vagues (#50/#51) : une attaque de nid devient un objet qui voyage, previent au depart, et se
	// resout tout seul si personne n'est la. A enregistrer APRES le siege : c'est lui qu'une vague
	// appelle en se materialisant.
	// Director de faune (#67) : tient l'inventaire des spawners du jeu et coupe leur spawn (#69).
	// APRES le director des nids : c'est lui qu'on desarme quand le filet de population s'allume,
	// les deux ecrivant dans le meme entier en sens inverse.
	ModSubsystems.Add(AHP_FaunaDirector::StaticClass());
	// Voix d'ADO : guette l'UI du joueur puis joue la replique d'intro 5 s apres. Spawn local
	// (la popup de message est locale au joueur), aucune replication.
	ModSubsystems.Add(AHP_VoiceSubsystem::StaticClass());
	// Ciblage partage des tourelles (#54). APRES le director de faune : c'est lui qui alimentera
	// l'index des cibles (#107). Au lot 1 il ne fait que tenir le registre des tourelles.
	ModSubsystems.Add(AHP_TargetingSubsystem::StaticClass());
	// Le systeme de loot du mod : remplace le drop de mort des hostiles par notre fontaine
	// (AHP_LootPickup aspirables), expose SpawnLootFountain pour les boss (#92), et rend le
	// loot runtime transparent aux Pawns. Toujours actif.
	ModSubsystems.Add(AHP_LootSubsystem::StaticClass());
}
