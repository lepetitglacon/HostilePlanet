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
};
