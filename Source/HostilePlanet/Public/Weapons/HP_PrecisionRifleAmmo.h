#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGAmmoTypeProjectile.h"
#include "HP_PrecisionRifleAmmo.generated.h"

/**
 * Munitions du fusil de précision HP.
 *
 * Hérite de UFGAmmoTypeProjectile : tire un projectile physique (pas hitscan).
 * Configuré pour un tir bolt-action puissant et précis :
 *   - Magasin 1 balle
 *   - Projectile rapide (~200 m/s)
 *   - Dégâts élevés (paramétrés via les DamageTypes)
 *   - Dispersion très basse (le viseur du fusil fait le reste)
 */
UCLASS()
class HOSTILEPLANET_API UHP_PrecisionRifleAmmo : public UFGAmmoTypeProjectile
{
	GENERATED_BODY()

public:
	UHP_PrecisionRifleAmmo();

	// Begin UObject interface
	virtual void PostInitProperties() override;
	// End UObject interface

	// Begin UFGAmmoType interface
	/** Recale l'origine du tir sur la VUE du tireur avant le spawn du projectile :
	 *  ce qui est sous le réticule est ce qui est touché (voir le .cpp). */
	virtual void FireAmmunition_Implementation() override;
	// End UFGAmmoType interface

	/** Meme probleme de cache de taille de pile que pour le fusil.
	 *  Voir UHP_PrecisionRifleDescriptor::EnsureStackSizeCached(). */
	static void EnsureStackSizeCached();

protected:
	/**
	 * Blueprint du projectile visible, resolu au PREMIER TIR (pas au constructeur).
	 *
	 * mProjectileClass est un TSubclassOf : il exige une classe deja chargee. Or le
	 * CDO est construit avant que le content du jeu ne soit disponible, et
	 * ConstructorHelpers::FClassFinder sur un chemin absent du starter project est
	 * fatal au chargement. On garde donc un pointeur SOFT et on le resout au premier
	 * tir, quand le content est la.
	 *
	 * Pourquoi le projectile du Rebar Gun : c'est un descendant d'AFGProjectile qui
	 * embarque un StaticMeshComponent et un Niagara (donc VISIBLE, avec sa trainee),
	 * il vole droit, et il ne porte PAS ses propres DamageTypes — il ne trainera donc
	 * pas les degats du rebar par-dessus les notres.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Ammunition|Projectile")
	TSoftClassPtr<class AFGProjectile> ProjectileBlueprintClass;

private:
	/** Une seule tentative de resolution : si le BP est introuvable, on retombe sur
	 *  la classe C++ nue plutot que de recharger a chaque tir. */
	bool mProjectileClassResolved = false;
};
