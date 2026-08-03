#include "Turrets/HP_TurretLegs.h"

UHP_TurretLegs::UHP_TurretLegs()
{
	// mLegSocketNames est protected dans UFGFactoryLegsComponent : c'est le seul endroit d'où on peut
	// le remplir. Doit matcher EXACTEMENT les sockets SOCKET_foot_01..04 posés sur SM_Turret_Base.
	mLegSocketNames.Add(TEXT("foot_01"));
	mLegSocketNames.Add(TEXT("foot_02"));
	mLegSocketNames.Add(TEXT("foot_03"));
	mLegSocketNames.Add(TEXT("foot_04"));
}
