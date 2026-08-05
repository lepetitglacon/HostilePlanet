#pragma once

#include "CoreMinimal.h"
#include "FGFactoryLegsComponent.h"
#include "HP_TurretLegs.generated.h"

/**
 * Les 4 pieds de la tourelle (adaptation au terrain irrégulier, comme les autres bâtiments du jeu).
 *
 * Pourquoi une sous-classe plutôt que d'utiliser UFGFactoryLegsComponent directement : le tableau
 * `mLegSocketNames` est `protected` (FGFactoryLegsComponent.h) et n'a aucun setter public — seule
 * une sous-classe peut le remplir. Même remède que UHP_TurretUnlock pour UFGUnlockRecipe::mRecipes.
 *
 * Les sockets `foot_01`..`foot_04` viennent du mesh de base (empties SOCKET_foot_xx de
 * docs/blender_satisfactory_turret.py) : le format zero-pad est figé côté moteur, ne jamais renommer.
 * Pas de mLegMeshOverride/mFootMeshOverride : nos pieds sont déjà modélisés en dur dans SM_Turret_Base
 * (socle rigide, pas des jambes télescopiques) — ce composant sert juste à satisfaire la validation
 * de terrain de l'hologramme et à tracer les offsets au sol.
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretLegs : public UFGFactoryLegsComponent
{
	GENERATED_BODY()

public:
	UHP_TurretLegs();
};
