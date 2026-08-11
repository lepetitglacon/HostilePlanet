#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_AmmoRecipe.generated.h"

/**
 * Douille + Poudre noire → Munition (#58), à l'assembleur — et à l'établi pour le dépannage. LA
 * recette de munition, il n'y en a pas d'autre.
 *
 * C'est la boucle entière du mod : la tourelle tire une munition et éjecte sa douille, la douille
 * repart à l'assembleur, on la recharge de poudre, elle redevient une munition. On ne produit du
 * cuivre neuf (UHP_CasingRecipe) que pour remplacer les douilles perdues — le vrai consommable,
 * celui qui brûle à chaque tir, c'est la POUDRE.
 *
 * Poudre noire = l'item VANILLA (Desc_Gunpowder, Charbon + Soufre). Aucune raison de dupliquer un
 * item que le jeu a déjà, et le soufre est la branche la moins disputée du jeu : une défense qui
 * tourne ne vient pas manger la production principale.
 *
 * ⚠️ Conséquence assumée : la poudre noire se débloque par la recherche MAM « Soufre »
 * (Research_Sulfur_1), pas par un tier. Il faut donc avoir trouvé un gisement de soufre pour
 * alimenter ses tourelles — un gate d'exploration, cohérent avec un mod qui pousse dehors.
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_AmmoRecipe();
};
