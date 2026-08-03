#include "Turrets/HP_TurretSchematic.h"

#include "Turrets/HP_TurretUnlock.h"

UHP_TurretSchematic::UHP_TurretSchematic()
{
	// EST_Custom : acquis d'emblée, ni milestone ni coût. On veut tester la tourelle, pas la
	// débloquer. Passer en EST_Milestone + mCost/mTechTier quand la progression sera branchée.
	mType = ESchematicType::EST_Custom;
	mDisplayName = FText::FromString(TEXT("Defenses : tourelle"));

	// mUnlocks contient des objets instanciés, d'où CreateDefaultSubobject plutôt qu'une classe.
	// La recette débloquée est câblée dans le constructeur de UHP_TurretUnlock (voir son header :
	// AddRecipe n'existe pas en Shipping et mRecipes est protected).
	mUnlocks.Add(CreateDefaultSubobject<UHP_TurretUnlock>(TEXT("UnlockTurretRecipe")));
}
