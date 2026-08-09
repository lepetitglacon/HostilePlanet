#include "Turrets/HP_CasingDescriptor.h"

#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_CasingDescriptor::UHP_CasingDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Douille vide"));
	mDescription = FText::FromString(
		TEXT("Etui en cuivre, ejecte a chaque tir et rechargeable indefiniment. En fabriquer du neuf ")
		TEXT("ne sert qu'a remplacer les pertes."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Douille"));

	// Solide, gros stack (500) : consommable de masse qui transite sur convoyeur.
	// ⚠️ Le stack size doit être COHÉRENT partout : c'est lui que le jeu utilise pour ses calculs
	// (place restante, dismantle...). Un écart entre stack size réel et taille de slot forcée faisait
	// calculer au dismantle un « stackSize - nbItems » NÉGATIF -> crash « resize TArray to -47 ».
	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_HUGE;
	mCanBeDiscarded = true;

	// --- Assets réutilisés du jeu (ReuseGameFiles) : la « douille alu » vanilla, thématiquement idéale.
	// ⚠️ ConstructorHelpers UNIQUEMENT ici (fatal hors constructeur).

	// MESH CONVOYEUR : indispensable. Sans lui, l'item est invisible/instable sur un tapis, dans un
	// coffre au sol ou quand il tombe par terre (dismantle, mort du bâtiment) — source de crashs.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CasingMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/AluminumCasing/Mesh/SM_AluminumCasing_01.SM_AluminumCasing_01"));
	if (CasingMesh.Succeeded())
	{
		mConveyorMesh = CasingMesh.Object;
	}

	// ICÔNES : la petite sert aux slots d'inventaire, la grande aux tooltips / vues détaillées.
	// Sans elles, l'UI affiche le carré magenta « texture manquante ».
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/AluminumCasing/UI/IconDesc_AluminiumCasing_64.IconDesc_AluminiumCasing_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/AluminumCasing/UI/IconDesc_AluminiumCasing_256.IconDesc_AluminiumCasing_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	// Valeur au collecteur AWESOME : non nulle, sinon l'item est refusé/ignoré par le sink.
	mResourceSinkPoints = 4;
}

void UHP_CasingDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	UpdateCachedStackSize();

	// Filet de securite si la config n'est pas encore chargee : SS_HUGE vaut 500
	// (Config/DefaultGame.ini).
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 500;
	}
}
