#include "Nests/HP_CreatureSpawner.h"

void AHP_CreatureSpawner::ConfigureNest(TSubclassOf<AFGCreature> InCreatureClass,
	int32 MinCreatures, int32 MaxCreatures, float InSpawnRadius)
{
	mCreatureClass = InCreatureClass;
	// Pas de variante arachnide pour l'instant : même classe, le mode
	// "arachnophobie" du jeu ne changera rien pour nos nids.
	mCreatureClassArachnidOverride = InCreatureClass;
	mNumberOfCreatures = FInt32Interval(MinCreatures, MaxCreatures);
	mSpawnRadius = InSpawnRadius;
	// Un nid est actif jour et nuit, sinon il semble mort en journée.
	mCanSpawnDuringDay = true;
	mCanSpawnDuringNight = true;
	// Respawn quotidien (-1 = jamais) : un nid non détruit se repeuple.
	mRespawnTimeIndays = 1;
}
