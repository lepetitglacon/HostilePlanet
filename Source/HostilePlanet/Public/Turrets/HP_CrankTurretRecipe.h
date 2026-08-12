#pragma once

#include "CoreMinimal.h"
#include "FGRecipe.h"
#include "HP_CrankTurretRecipe.generated.h"

/**
 * Le coût du poste de tir à manivelle, et le fait qu'il se pose à la build gun (#86).
 *
 * Palier MÉCANIQUE : ni acier, ni poudre, ni électronique — de la plaque de fer, un rotor pour la
 * manivelle, et du béton pour le socle. Tout est produisible à l'atterrissage, ce qui est le
 * propos : cette défense-là doit arriver AVANT la tourelle automatique, pas à côté.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CrankTurretRecipe : public UFGRecipe
{
	GENERATED_BODY()

public:
	UHP_CrankTurretRecipe();
};
