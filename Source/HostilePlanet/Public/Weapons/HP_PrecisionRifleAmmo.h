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
};
