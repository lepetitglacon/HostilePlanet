#include "Core/HP_GameInstanceModule.h"

#include "Core/HP_ModConfiguration.h"
#include "UI/HP_RepairPromptHook.h"

UHP_GameInstanceModule::UHP_GameInstanceModule()
{
	// ⚠️ SANS CECI, SML IGNORE LE MODULE ET RIEN N'EST ENREGISTRE — en silence. SML ne decouvre
	// que les modules RACINES ; un module natif sans ce drapeau n'est jamais instancie. C'est la
	// meme ligne que porte UHP_GameWorldModule, et le seul symptome de son absence est un log SML
	// qui installe ses propres hooks sans un mot des notres.
	bRootModule = true;

	// La ligne « Reparer » injectee dans l'invite d'interaction du jeu (#45).
	WidgetBlueprintHooks.Add(CreateDefaultSubobject<UHP_RepairPromptHookData>(TEXT("RepairPromptHook")));

	// La config du mod : ecran dans le menu Mods + FactoryGame/Configs/HostilePlanet.cfg.
	ModConfigurations.Add(UHP_ModConfiguration::StaticClass());
}
