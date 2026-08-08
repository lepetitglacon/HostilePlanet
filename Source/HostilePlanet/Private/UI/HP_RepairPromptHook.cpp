#include "UI/HP_RepairPromptHook.h"

#include "UI/HP_RepairPromptWidget.h"

UHP_RepairPromptHookData::UHP_RepairPromptHookData()
{
	DeveloperComment = TEXT("HostilePlanet : ligne « Reparer » sous l'invite d'interaction (#45).");

	// Le widget du jeu dans lequel on s'injecte.
	WidgetClass = TSoftClassPtr<UUserWidget>(FSoftObjectPath(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/Widget_PlayerInteraction.Widget_PlayerInteraction_C")));

	NewWidgetClass = UHP_RepairPromptWidget::StaticClass();
	NewWidgetName = TEXT("HP_RepairPrompt");

	// Le Vertical Box racine n'est pas une variable : on nomme un enfant qui l'est, et SML remonte
	// au panneau parent. Voir le commentaire du header.
	ParentWidgetType = EWidgetBlueprintHookParentType::Indirect_Child;
	ParentWidgetName = TEXT("mInteractionTextContainer");

	// 0 = AU-DESSUS de l'invite native. Notre ligne repond a « est-ce que ca vaut le coup ? », qui
	// vient avant « quelle touche presser ». Mettre -1 pour l'ajouter en dernier (en dessous).
	ParentSlotIndex = 0;
}

UHP_GameInstanceModule::UHP_GameInstanceModule()
{
	// ⚠️ SANS CECI, SML IGNORE LE MODULE ET LE HOOK N'EST JAMAIS POSE — en silence. SML ne decouvre
	// que les modules RACINES ; un module natif sans ce drapeau n'est jamais instancie. C'est la
	// meme ligne que porte UHP_GameWorldModule, et le seul symptome de son absence est un log SML
	// qui installe ses propres hooks sans un mot des notres.
	bRootModule = true;

	WidgetBlueprintHooks.Add(CreateDefaultSubobject<UHP_RepairPromptHookData>(TEXT("RepairPromptHook")));
}
