#pragma once

#include "CoreMinimal.h"
#include "FGSchematic.h"
#include "HP_CrankTurretSchematic.generated.h"

/**
 * Le milestone qui donne le poste de tir à manivelle (#86).
 *
 * Tier 0 et coût dérisoire, à dessein : c'est la PREMIÈRE défense, celle d'avant la poudre. Le
 * joueur doit l'avoir alors qu'il n'a encore rien automatisé — sinon l'objet perd son rôle, qui
 * est de lui faire sentir ce que coûte de défendre à la main avant de lui vendre l'automatisation.
 *
 * Il rejoindra la branche « Mechanical Weaponry » du MAM quand #85 existera ; en attendant il vit
 * dans l'arbre du HUB, comme les autres schematics du mod.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CrankTurretSchematic : public UFGSchematic
{
	GENERATED_BODY()

public:
	UHP_CrankTurretSchematic();
};
