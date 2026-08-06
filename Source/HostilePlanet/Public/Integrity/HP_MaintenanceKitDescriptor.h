#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_MaintenanceKitDescriptor.generated.h"

/**
 * Le Kit de maintenance : la monnaie unique de la réparation (#46).
 *
 * POURQUOI UN ITEM DÉDIÉ PLUTÔT QUE LES MATÉRIAUX D'ORIGINE. Faire payer la réparation en
 * ingrédients de construction s'équilibre tout seul, mais oblige à transporter les matériaux de
 * chaque machine pour dépanner en expédition — or c'est justement loin de la base qu'on se fait
 * harceler. Un consommable unique tient dans une poche et se fabrique à l'avance.
 *
 * CE QU'ON GARDE DE L'AUTRE IDÉE : la QUANTITÉ dépend du bâtiment. Le nombre de kits est calculé
 * depuis le coût de construction (voir `UHP_BuildingHealthComponent::GetRepairCostInKits`), donc
 * réparer une raffinerie coûte plus cher que réparer une fondation. Un coût fixe aurait rendu le
 * kit trivial en fin de partie, et la réparation d'une fondation absurdement chère au début.
 *
 * Item entièrement en C++ : les propriétés de `UFGItemDescriptor` sont `protected`, donc réglées
 * ici depuis le constructeur d'une sous-classe. Assets empruntés au jeu — rien à produire.
 */
UCLASS()
class HOSTILEPLANET_API UHP_MaintenanceKitDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_MaintenanceKitDescriptor();
};
