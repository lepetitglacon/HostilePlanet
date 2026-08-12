#include "Weapons/HP_PrecisionRifleDescriptor.h"

#include "Weapons/HP_PrecisionRifle.h"

#include "Engine/StaticMesh.h"
#include "FGCategory.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRifleItem, Log, All);

UHP_PrecisionRifleDescriptor::UHP_PrecisionRifleDescriptor()
{
	// C'est ce lien que le jeu suit quand l'item est glisse dans un slot de main :
	// il spawne cette classe d'equipement et fait tout le pipeline lui-meme.
	mEquipmentClass = AHP_PrecisionRifle::StaticClass();

	mDisplayName = FText::FromString(TEXT("Fusil de precision"));
	mDescription = FText::FromString(TEXT("Fusil bolt-action a viseur. Clic droit pour viser, clic gauche pour tirer."));

	// Une arme ne s'empile pas.
	mStackSize = EStackSize::SS_ONE;
	mForm = EResourceForm::RF_SOLID;

	// ⚠️ LE PIEGE QUI COUTE L'ARME. mCanBeDiscarded vaut TRUE par defaut dans le
	// CDO du jeu (FGItemDescriptor.cpp:160) : a true, sortir l'objet de
	// l'inventaire ne le POSE PAS au sol, le jeu le DETRUIT — sans confirmation,
	// sans message, sans retour possible. Ca ressemble a un despawn, ce n'en est
	// pas un, et il faut refabriquer l'arme. Regle : un equipement => false.
	mCanBeDiscarded = false;

	// Sans categorie, l'item tombe dans « Autres », au fond des listes.
	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Resource/ItemCategories/Cat_Equipment.Cat_Equipment_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	// Mesh de l'objet DANS LE MONDE (au sol, sur un tapis, dans un conteneur).
	// Sans lui l'item y est tout simplement INVISIBLE. C'est la version STATIC
	// MESH du fusil : le meme FBX que le mesh squelette, reimporte avec
	// « Skeletal Mesh » decoche puis renomme (voir la recette).
	//
	// Reference facultative : si l'asset n'est pas encore importe, on le signale
	// et on continue — un chemin manquant ici ne casse rien d'autre.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WorldMesh(
		TEXT("/HostilePlanet/Weapons/SM_HP_PrecisionRifle.SM_HP_PrecisionRifle"));
	if (WorldMesh.Succeeded())
	{
		mConveyorMesh = WorldMesh.Object;
	}
	else
	{
		UE_LOG(LogHPRifleItem, Warning,
			TEXT("SM_HP_PrecisionRifle absent : l'arme sera invisible au sol et sur un tapis. "
				 "Reimporter le FBX en Static Mesh (voir docs/recettes/import-blender-ue5-arme.md)."));
	}

	// Pas d'icone : le slot d'inventaire sera vide visuellement mais fonctionnel.
	// Une icone est un asset, donc c'est le seul morceau qui demandera l'editeur.
}

void UHP_PrecisionRifleDescriptor::PostInitProperties()
{
	Super::PostInitProperties();
	UpdateCachedStackSize();

	// ⚠️ LE FILET QUI REND L'OBJET RAMASSABLE. UFGItemDescriptor calcule
	// mCachedStackSize depuis PostLoad(), qui n'est JAMAIS appelée sur un CDO
	// natif. Sans valeur valide, GetStackSize() rend -1 et le jeu refuse l'item
	// dans TOUT inventaire, sans un mot dans les logs.
	//
	// C'est ce qui rendait le fusil posé au sol impossible à ramasser : /hp rifle
	// s'en sortait parce qu'il appelle EnsureStackSizeCached() juste avant
	// d'ajouter, mais le ramassage passe par le chemin du JEU, qui ne connaît pas
	// notre helper. Le filet vaut donc pour tous les chemins.
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 1; // SS_ONE : une arme ne s'empile pas
	}
}

void UHP_PrecisionRifleDescriptor::EnsureStackSizeCached()
{
	if (UHP_PrecisionRifleDescriptor* CDO = GetMutableDefault<UHP_PrecisionRifleDescriptor>())
	{
		CDO->UpdateCachedStackSize();
	}
}
