#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_CasingDescriptor.generated.h"

/**
 * La « douille vide » : l'item que la tourelle éjecte à chaque tir (voir README > Économie de guerre).
 *
 * Item custom entièrement en C++ : les propriétés de UFGItemDescriptor sont `protected`, donc réglées
 * ici depuis le constructeur d'une sous-classe. Icône empruntée à la munition standard — aucun asset
 * à produire.
 *
 * Intention économique : la douille se recycle en munition neuve (recette Douille + Poudre -> Munition),
 * ce qui ferme presque la boucle. « presque » = c'est réglable plus tard (rendement < 100 %, pertes au
 * feu) ; ici on ne fait que définir l'item.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CasingDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_CasingDescriptor();

	/**
	 * ⚠️ MÊME PIÈGE QUE LE KIT DE MAINTENANCE (voir `UHP_MaintenanceKitDescriptor`).
	 *
	 * `UFGItemDescriptor` rend `mCachedStackSize`, rempli depuis `PostLoad()` — jamais appelée sur
	 * un CDO natif. Sans ce correctif la douille a une taille de pile de -1, donc AUCUN inventaire
	 * ne peut en accueillir une seule : la tourelle ne pourrait jamais éjecter ses douilles, et
	 * rien ne dirait pourquoi.
	 */
	virtual void PostInitProperties() override;
};
