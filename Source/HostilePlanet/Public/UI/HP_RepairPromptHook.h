#pragma once

#include "CoreMinimal.h"
#include "Patching/WidgetBlueprintHookManager.h"
#include "Module/GameInstanceModule.h"
#include "HP_RepairPromptHook.generated.h"

/**
 * L'injection de notre ligne « Réparer » dans l'invite d'interaction du jeu.
 *
 * POURQUOI UN HOOK PLUTÔT QU'UN COIN D'ÉCRAN. Le joueur regarde déjà un endroit précis quand il
 * vise un bâtiment : l'invite « appuyez sur E ». Y ajouter notre ligne, c'est une seule zone à lire.
 * Le mécanisme officiel de SML (Widget Blueprint Hooks, 3.5+) travaille « au niveau de l'archétype
 * de widget » : notre widget est réellement intégré à l'asset du jeu, avec le contrôle des
 * propriétés de slot — donc du placement.
 *
 * ⚠️ LE PARENT NE PEUT PAS ÊTRE VISÉ DIRECTEMENT. Dans `Widget_PlayerInteraction`, le conteneur
 * qu'on veut est le `Vertical Box` racine — et il n'est PAS exposé en variable (dans l'éditeur, son
 * nom est entre crochets). D'où `Indirect_Child` : on nomme un ENFANT qui est une variable
 * (`mInteractionTextContainer`) et SML remonte à son panneau parent. C'est le cas d'usage que la
 * doc SML décrit mot pour mot.
 */
UCLASS()
class HOSTILEPLANET_API UHP_RepairPromptHookData : public UWidgetBlueprintHookData
{
	GENERATED_BODY()

public:
	UHP_RepairPromptHookData();
};

/**
 * Module d'instance de jeu du mod. Il n'existe que pour porter les hooks de widget : ceux-ci ne
 * peuvent PAS être déclarés depuis le GameWorldModule, qui ne vit qu'avec une partie chargée.
 */
UCLASS()
class HOSTILEPLANET_API UHP_GameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()

public:
	UHP_GameInstanceModule();
};
