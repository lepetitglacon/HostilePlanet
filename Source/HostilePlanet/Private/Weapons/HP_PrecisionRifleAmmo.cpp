#include "Weapons/HP_PrecisionRifleAmmo.h"

#include "AkAudioEvent.h"
#include "Equipment/FGWeapon.h"
#include "FGProjectile.h"
#include "DamageTypes/FGDamageType.h"
#include "DamageTypes/FGPointDamageType.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRifleAmmo, Log, All);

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
	// ⚠️ LA CLASSE COMPTE : UFGDamageType est la classe de BASE, dont
	// ProcessDamage() est virtuel — c'est UFGPointDamageType (ou
	// UFGRadialDamageType) qui l'implémente et applique réellement les dégâts.
	// Une instance de la base se comportait en trou noir : le projectile touchait
	// bien la créature, appelait ProcessDamage, et il ne se passait rien. C'est
	// aussi pour ça que tout le vanilla utilise BP_PointDamageType_Physical.
	//
	// UFGAmmoType::mDamageTypesOnImpact est *privé* : normalement seul un Blueprint
	// dérivé peut le remplir. On y accède par l'offset de la propriété réfléchie —
	// c'est une UPROPERTY, donc l'offset est exact et le type est garanti. Si le
	// jeu renomme ou retire le champ, on ne trouve rien et on ne fait rien (l'arme
	// tirera sans dégâts) plutôt que de planter.
	UFGDamageType* ImpactDamage = CreateDefaultSubobject<UFGPointDamageType>(TEXT("PrecisionImpactDamage"));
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

	// --- Retour du tir (son + balle visible) ----------------------------
	// SANS CES CHAMPS LE TIR EST INVISIBLE ET MUET : il part, consomme la
	// munition, et rien ne se passe à l'écran. C'est AFGWeapon::PlayFireEffect()
	// qui lit ces tableaux SUR LA MUNITION — pas sur l'arme.
	//
	// Les événements sont ceux de la cartouche standard vanilla
	// (Desc_CartridgeStandard). Ils sont ABSENTS du starter project mais bien
	// présents dans le pak du jeu : ce sont des TSoftObjectPtr, donc rien n'est
	// chargé ici et le jeu les résout au runtime depuis ses propres banques.
	// Aucun projet Wwise à toucher.
	mFiringSounds1P.Add(TSoftObjectPtr<UAkAudioEvent>(FSoftObjectPath(
		TEXT("/Game/WwiseAudio/Events/Equipment/Rifle/Play_E_Rifle_GunShot.Play_E_Rifle_GunShot"))));
	mFiringSounds.Add(TSoftObjectPtr<UAkAudioEvent>(FSoftObjectPath(
		TEXT("/Game/WwiseAudio/Events/Equipment/Rifle/Play_E_Rifle_GunShot_3P.Play_E_Rifle_GunShot_3P"))));

	// Le projectile. La classe C++ nue AFGProjectile n'a qu'une USphereComponent et
	// un composant de mouvement : PAS DE MESH, et sa collision n'est configurée que
	// dans les Blueprints — d'où une balle invisible qui ne touchait rien (donc zéro
	// dégât). On garde la classe nue en dernier recours ; le vrai projectile est le
	// Blueprint résolu au premier tir (voir ProjectileBlueprintClass).
	mProjectileClass = AFGProjectile::StaticClass();
	ProjectileBlueprintClass = TSoftClassPtr<AFGProjectile>(FSoftObjectPath(
		TEXT("/Game/FactoryGame/Equipment/RebarGun/Ammo/BP_RebarProjectile.BP_RebarProjectile_C")));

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
	// Résolution du Blueprint de projectile, une seule fois, au premier tir : ici le
	// content du jeu est chargé (impossible au constructeur, cf. le header).
	if (!mProjectileClassResolved)
	{
		mProjectileClassResolved = true;
		if (UClass* LoadedClass = ProjectileBlueprintClass.LoadSynchronous())
		{
			mProjectileClass = LoadedClass;
		}
		else
		{
			UE_LOG(LogHPRifleAmmo, Warning,
				TEXT("Projectile introuvable (%s) : on reste sur la classe C++ nue, la balle sera invisible."),
				*ProjectileBlueprintClass.ToString());
		}
	}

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

	// Même filet que sur le descriptor de l'arme : sans mCachedStackSize valide,
	// GetStackSize() rend -1 et le jeu refuse l'item dans tout inventaire — donc
	// impossible de ramasser des munitions tombées au sol.
	if (mCachedStackSize <= 0)
	{
		mCachedStackSize = 100; // SS_MEDIUM
	}
}

void UHP_PrecisionRifleAmmo::EnsureStackSizeCached()
{
	if (UHP_PrecisionRifleAmmo* CDO = GetMutableDefault<UHP_PrecisionRifleAmmo>())
	{
		CDO->UpdateCachedStackSize();
	}
}
