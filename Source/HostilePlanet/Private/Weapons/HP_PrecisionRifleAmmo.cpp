#include "Weapons/HP_PrecisionRifleAmmo.h"

#include "Equipment/FGWeapon.h"
#include "FGProjectile.h"
#include "DamageTypes/FGDamageType.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

UHP_PrecisionRifleAmmo::UHP_PrecisionRifleAmmo()
{
	// --- Item descriptor ------------------------------------------------
	// UFGAmmoType hérite d'UFGItemDescriptor : sans ces champs la munition
	// n'est pas un objet valide et ne peut pas entrer dans l'inventaire
	// (donc pas de rechargement possible).
	mDisplayName = FText::FromString(TEXT("Munition de precision"));
	mDescription = FText::FromString(TEXT("Cartouche haute velocite pour le fusil de precision."));
	mStackSize = EStackSize::SS_MEDIUM;
	mForm = EResourceForm::RF_SOLID;

	// Dégâts à l'impact. Le champ est `Instanced` : le jeu attend une instance de
	// UFGDamageType, pas une classe. Sans ça le tir part mais ne fait rien.
	//
	// UFGAmmoType::mDamageTypesOnImpact est *privé* : normalement seul un Blueprint
	// dérivé peut le remplir. On y accède par l'offset de la propriété réfléchie —
	// c'est une UPROPERTY, donc l'offset est exact et le type est garanti. Si le
	// jeu renomme ou retire le champ, on ne trouve rien et on ne fait rien (l'arme
	// tirera sans dégâts) plutôt que de planter.
	UFGDamageType* ImpactDamage = CreateDefaultSubobject<UFGDamageType>(TEXT("PrecisionImpactDamage"));
	ImpactDamage->mDamageAmount = 150.0f;
	ImpactDamage->mShouldDamageDestructible = true;

	if (const FArrayProperty* DamageTypesProperty =
			FindFProperty<FArrayProperty>(UFGAmmoType::StaticClass(), TEXT("mDamageTypesOnImpact")))
	{
		using FDamageTypeArray = TArray<TObjectPtr<UFGDamageType>>;
		if (FDamageTypeArray* DamageTypes =
				DamageTypesProperty->ContainerPtrToValuePtr<FDamageTypeArray>(this))
		{
			DamageTypes->Add(ImpactDamage);
		}
	}

	// Bolt-action : 1 seule balle par chargeur.
	mMagazineSize = 1;

	// Cadence de tir lente (bolt-action : rechargement entre chaque tir).
	mFireRate = 0.3f;

	// Dispersion : très précise (le viseur du fusil affine encore plus).
	mRestingDispersion = 0.1f;
	mFiringDispersion = 0.5f;
	mDispersionPerShot = 0.3f;
	mDispersionRecoveryTime = 0.3f;
	mDispersionFireRateMultiplier = 1.0f;

	// Portée effective longue.
	mMaxAmmoEffectiveRange = 20000.0f; // 200 mètres

	// Rechargement standard (ni plus long ni plus court).
	mReloadTimeMultiplier = 1.0f;

	// Le projectile : on utilise la classe de base AFGProjectile du jeu.
	// Sa configuration (vitesse, dégâts, durée de vie) se règle ci-dessous.
	mProjectileClass = AFGProjectile::StaticClass();

	// Projectile très rapide (200 m/s).
	mInitialProjectileSpeedOverride = 20000.0f; // cm/s
	mProjectileMaxSpeedOverride = 25000.0f;

	// Durée de vie du projectile : 2 secondes (portée max ~400m avant désintégration).
	mProjectileLifespan = 2.0f;

	// Pas de comportement sticky (le projectile disparaît à l'impact).
	mProjectileStickspan = 0.0f;

	// Pas de homing : c'est une arme de skill.
	mHomingProjectile = false;

	// Le projectile ne prend pas de dégâts par d'autres projectiles.
	mCanTakeDamageBySameProjectileOrChild = false;

	// Santé du projectile : 1 (détruit au moindre choc).
	mProjectileHealthOverride = 1.0f;

	// Gravité : très faible (le projectile est rapide, trajectoire quasi-plate).
	// On laisse la courbe par défaut (quasi nulle).
}

void UHP_PrecisionRifleAmmo::FireAmmunition_Implementation()
{
	// L'origine du tir posée par l'arme n'est PAS garantie être la caméra
	// (mFiringTransform vient du socket du canon). Or tout l'alignement de la
	// lunette promet « réticule au centre = point d'impact » : on recale donc
	// l'origine sur la VUE du tireur juste avant que le parent ne spawne le
	// projectile. Valable en visée comme à la hanche (la dispersion s'applique
	// toujours autour de cette transform), et côté serveur aussi :
	// GetPawnViewLocation/GetViewRotation y sont disponibles.
	APawn* Shooter = mInstigator;
	if (!Shooter && mWeapon)
	{
		Shooter = mWeapon->GetInstigator();
	}

	if (Shooter)
	{
		const FVector ViewLocation = Shooter->GetPawnViewLocation();
		const FRotator ViewRotation = Shooter->GetViewRotation();
		const FVector ViewDirection = ViewRotation.Vector();

		// 60 cm devant l'œil : hors de la capsule du tireur, pas d'auto-collision.
		SetFiringTransform(FTransform(ViewRotation, ViewLocation + ViewDirection * 60.0f));
		SetFiringDirection(ViewDirection);
	}

	Super::FireAmmunition_Implementation();
}

void UHP_PrecisionRifleAmmo::PostInitProperties()
{
	Super::PostInitProperties();
	UpdateCachedStackSize();
}

void UHP_PrecisionRifleAmmo::EnsureStackSizeCached()
{
	if (UHP_PrecisionRifleAmmo* CDO = GetMutableDefault<UHP_PrecisionRifleAmmo>())
	{
		CDO->UpdateCachedStackSize();
	}
}
