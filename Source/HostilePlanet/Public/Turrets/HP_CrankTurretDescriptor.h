#pragma once

#include "CoreMinimal.h"
#include "Resources/FGVehicleDescriptor.h"
#include "HP_CrankTurretDescriptor.generated.h"

/**
 * Ce que le menu de construction montre pour la tourelle à manivelle (#86).
 *
 * `UFGVehicleDescriptor` et non `UFGBuildingDescriptor` : notre tourelle est un pawn pilotable
 * (`AHP_CrankTurret : AFGVehicle`), et c'est ce descripteur-là qui sait poser un véhicule — il
 * fournit l'hologramme de véhicule du jeu, qui construit le pawn au lieu d'un buildable.
 *
 * La chaîne reste la nôtre : Schematic -> Recipe -> Descriptor -> l'objet posé.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CrankTurretDescriptor : public UFGVehicleDescriptor
{
	GENERATED_BODY()

public:
	UHP_CrankTurretDescriptor();
};
