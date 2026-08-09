#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_CasingRecipe.generated.h"

/**
 * Feuille de cuivre → Douilles (#58), au constructeur.
 *
 * L'amorçage de la boucle, et le seul endroit où du métal neuf entre dans la chaîne des munitions.
 * La douille est un CAPITAL, pas un consommable : chaque tir la rend (recette de tir de la
 * tourelle), et l'assembleur la recharge. On n'en fabrique donc que pour compenser les pertes —
 * d'où le cuivre, dont la consommation reste ponctuelle au lieu d'être continue.
 *
 * Le cuivre est aussi ce que le jeu lui-même utilise pour ses cartouches (feuille de cuivre +
 * poudre sans fumée), disponible dès le tier 2.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CasingRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_CasingRecipe();
};
