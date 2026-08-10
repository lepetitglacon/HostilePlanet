#include "Scanner/HP_RadarScanDescriptor.h"

#include "Creature/FGCreature.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_RadarScanDescriptor::UHP_RadarScanDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Radar de menace"));
	mDescription = FText::FromString(
		TEXT("Affiche sur l'ecran du scanner la position des creatures autour de vous, jusqu'a 100 m."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Radar"));

	// Le texte de la roue du scanner. Le jeu affiche le nom de l'item par défaut ; ici on veut
	// nommer une FONCTION, pas une pièce.
	mShouldOverrideScannerDisplayText = true;
	mScannerDisplayText = FText::FromString(TEXT("Radar de menace"));

	// Ce que le scanner cherche quand cette cible est choisie : la faune hostile. Ça n'alimente pas
	// le cadran (le radar interroge le director, qui voit aussi les créatures NON instanciées),
	// mais ça donne au joueur les bips de proximité du scanner vanilla — le son de l'appareil
	// continue de dire quelque chose de vrai.
	mClassToScanFor = AFGCreature::StaticClass();
	mScannableType = EScannableActorType::RTWOT_Fauna;

	// ICÔNES : sans elles, l'entrée de la roue est un carré magenta. Celles du hog disent « bestiole »
	// d'un coup d'œil, ce qui est exactement le propos.
	// ⚠️ ConstructorHelpers UNIQUEMENT dans un constructeur : ailleurs ça compile et ça crashe au
	// chargement de la partie.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Character/Creature/CreatureDescriptors/UI/IconDesc_Hog_64.IconDesc_Hog_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Character/Creature/CreatureDescriptors/UI/IconDesc_Hog_256.IconDesc_Hog_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	// Ni recette, ni mesh de convoyeur, ni pile : ce descripteur ne rentre dans aucun inventaire.
	mCanBeDiscarded = false;
}
