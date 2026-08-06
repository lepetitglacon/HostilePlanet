#include "Integrity/HP_MaintenanceKitDescriptor.h"

#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

UHP_MaintenanceKitDescriptor::UHP_MaintenanceKitDescriptor()
{
	mDisplayName = FText::FromString(TEXT("Kit de maintenance"));
	mDescription = FText::FromString(
		TEXT("Remet en etat un batiment endommage. La quantite necessaire depend de ce qu'a coute le batiment."));
	mAbbreviatedDisplayName = FText::FromString(TEXT("Kit"));

	// ⚠️ Stack size COHERENT partout : c'est lui que le jeu utilise pour ses calculs de place
	// restante. Un ecart entre stack size reel et taille de slot forcee a deja produit un
	// « stackSize - nbItems » NEGATIF au dismantle, et un crash « resize TArray to -47 ».
	mForm = EResourceForm::RF_SOLID;
	mStackSize = EStackSize::SS_MEDIUM; // consommable qu'on emporte, pas un flux de convoyeur
	mCanBeDiscarded = true;

	// --- Assets empruntes au jeu. ⚠️ ConstructorHelpers UNIQUEMENT dans un constructeur : hors
	// d'ici ca compile et ca crashe au chargement.

	// MESH CONVOYEUR : indispensable meme pour un item qu'on porte. Sans lui, l'item est invisible
	// ou instable sur un tapis, dans un coffre, et quand il tombe au sol (mort d'un batiment).
	// ⚠️ CHEMIN VERIFIE CONTRE LE DISQUE, pas devine. Le premier jet visait
	// « Rotor/Mesh/SM_Rotor » — un sous-dossier Mesh/ qui existe pour d'autres pieces mais PAS pour
	// le rotor, dont le mesh est a la racine et s'appelle SM_Rotor_01. Le seul signe etait une
	// ligne d'erreur au chargement (« CDO Constructor ... Failed to find »), et un item sans mesh
	// convoyeur se comporte mal sans jamais dire pourquoi.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> KitMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/SM_Rotor_01.SM_Rotor_01"));
	if (KitMesh.Succeeded())
	{
		mConveyorMesh = KitMesh.Object;
	}

	// ICONES : petite pour les slots, grande pour les tooltips. Sans elles, carre magenta.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/UI/IconDesc_Rotor_64.IconDesc_Rotor_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/UI/IconDesc_Rotor_256.IconDesc_Rotor_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}

	// CATEGORIE. Sans elle, l'item tombe dans « Autres » au fond de la liste de l'etabli — la ou
	// personne ne va le chercher. Consommables et non Pieces industrielles : le kit se DEPENSE, il
	// n'entre dans la composition de rien. C'est ce rayon-la que le joueur ouvre quand il cherche
	// de quoi se depanner.
	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Resource/ItemCategories/Cat_Consumables.Cat_Consumables_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	// Valeur au collecteur AWESOME : non nulle, sinon l'item est refuse par le sink.
	mResourceSinkPoints = 140;
}

void UHP_MaintenanceKitDescriptor::PostInitProperties()
{
	Super::PostInitProperties();

	// Voir le commentaire du header : sans ca, GetStackSize() rend -1 pour tout item declare en
	// C++, et le jeu refuse de le mettre dans le moindre inventaire.
	UpdateCachedStackSize();

	// Filet de securite. UpdateCachedStackSize interroge UFGResourceSettings, dont la config
	// pourrait ne pas etre chargee au moment ou un CDO natif se construit. Si le calcul n'a rien
	// donne, on pose la valeur attendue pour SS_MEDIUM (Config/DefaultGame.ini : 100) plutot que de
	// laisser un item inobtenable.
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 100;
	}
}
