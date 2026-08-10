#pragma once

#include "CoreMinimal.h"

/**
 * Pose le hook SML qui donne la main sur l'écran du scanner d'objets, après chaque tick.
 *
 * Appelé UNE fois, depuis FHostilePlanetModule::StartupModule() — comme les autres hooks du mod :
 * un hook natif se pose sur le processus, pas sur un monde ; l'enregistrer depuis un acteur le
 * reposerait à chaque chargement de partie et ils s'empileraient.
 */
void HP_RegisterScannerHooks();
