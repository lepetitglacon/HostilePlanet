#include "Turrets/HP_CrankTurretDescriptor.h"

#include "Turrets/HP_CrankTurret.h"
#include "FGCategory.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"

UHP_CrankTurretDescriptor::UHP_CrankTurretDescriptor()
{
	mBuildableClass = AHP_CrankTurret::StaticClass();

	mDisplayName = FText::FromString(TEXT("Poste de tir a manivelle"));
	mDescription = FText::FromString(
		TEXT("Une tourelle qu'on manoeuvre soi-meme. Montez dessus, visez, et tournez la manivelle : ")
		TEXT("la cadence monte tant que vous tenez le tir. Elle consomme les barres d'armature ")
		TEXT("chargees dans son magasin, et ne fonctionne pas sans vous."));

	// Catégorie du menu de construction : OBLIGATOIRE — sans elle le bâtiment n'a nulle part où
	// s'afficher (piège déjà payé). On se range où le joueur cherchera une défense : la même
	// colonne que la tourelle automatique.
	static ConstructorHelpers::FClassFinder<UFGCategory> Category(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/BC_Organization.BC_Organization_C"));
	if (Category.Succeeded())
	{
		mCategory = Category.Class;
	}

	static ConstructorHelpers::FClassFinder<UFGCategory> SubCategory(
		TEXT("/Game/FactoryGame/Interface/UI/InGame/BuildMenu/BuildCategories/Sub_Organisation/SC_Towers.SC_Towers_C"));
	if (SubCategory.Succeeded())
	{
		mSubCategories.Add(SubCategory.Class);
	}

	// Icônes empruntées au Rebar Gun : c'est sa munition qu'elle tire, l'association est juste.
	// Sans icône, la vignette du menu est vide.
	// Chemins VÉRIFIÉS sur le disque : ce dossier n'a ni _256 ni _512 aux noms attendus, seulement
	// des IconDesc_*. Un chemin faux = vignette vide, sans le moindre avertissement en jeu.
	static ConstructorHelpers::FObjectFinder<UTexture2D> SmallIcon(
		TEXT("/Game/FactoryGame/Equipment/RebarGun/UI/IconDesc_Rebar_64.IconDesc_Rebar_64"));
	if (SmallIcon.Succeeded())
	{
		mSmallIcon = SmallIcon.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> BigIcon(
		TEXT("/Game/FactoryGame/Equipment/RebarGun/UI/IconDesc_Rebar_256.IconDesc_Rebar_256"));
	if (BigIcon.Succeeded())
	{
		mPersistentBigIcon = BigIcon.Object;
	}
}
