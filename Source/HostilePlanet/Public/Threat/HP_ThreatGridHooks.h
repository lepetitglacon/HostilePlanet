#pragma once

#include "CoreMinimal.h"

/**
 * Pose les hooks SML qui tiennent la grille de menace à jour.
 *
 * Appelé UNE fois, depuis FHostilePlanetModule::StartupModule() — les hooks natifs se posent sur
 * le processus, pas sur un monde : les enregistrer depuis un acteur les reposerait à chaque
 * chargement de partie, et ils s'empileraient.
 */
void HP_RegisterThreatGridHooks();
