#pragma once

#include "CoreMinimal.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "HP_PrecisionRifleDescriptor.generated.h"

/**
 * L'objet « fusil de precision » tel qu'il existe dans l'inventaire.
 *
 * C'est la piece qui manquait : dans Satisfactory, une arme n'est pas un acteur
 * qu'on spawne et qu'on equipe a la main. C'est un ITEM (UFGItemDescriptor) qui
 * vit dans l'inventaire, que le joueur glisse dans un slot de main, et c'est LE
 * JEU qui spawne l'acteur AHP_PrecisionRifle a partir de mEquipmentClass, puis
 * l'attache, l'anime, branche le HUD et les munitions.
 *
 * Passer par la, plutot que de spawner l'acteur nous-memes, nous fait recuperer
 * gratuitement tout ce qui manquait : item deplacable dans l'UI, equipement dans
 * la main, et un etat d'arme coherent (donc un tir qui part).
 */
UCLASS()
class HOSTILEPLANET_API UHP_PrecisionRifleDescriptor : public UFGEquipmentDescriptor
{
	GENERATED_BODY()

public:
	UHP_PrecisionRifleDescriptor();

	// Begin UObject interface
	virtual void PostInitProperties() override;
	// End UObject interface

	/**
	 * Force le recalcul de la taille de pile sur le CDO.
	 *
	 * UFGItemDescriptor::GetStackSize() ne calcule rien : il lit mCachedStackSize,
	 * rempli par UpdateCachedStackSize() au chargement de l'asset de l'item. Nos
	 * items etant du C++ pur, sans asset, ce cache reste a INDEX_NONE (-1) et le
	 * jeu considere que l'item ne rentre dans aucun slot. On le remplit donc nous
	 * memes. UpdateCachedStackSize() est protege : d'ou ce helper statique, seul
	 * un membre de la classe peut l'appeler.
	 */
	static void EnsureStackSizeCached();
};
