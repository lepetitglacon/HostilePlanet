#pragma once

/**
 * Branche l'intégrité (#41) sur la PRODUCTION du jeu (#42).
 *
 * Appelé une fois au démarrage du module, comme `HP_RegisterThreatGridHooks`.
 *
 * DEUX LEVIERS, ET PAS UN SEUL. `CanProduce()` est booléen : il sait dire « cette machine
 * s'arrête », pas « cette machine rame ». Le ralentissement passe donc par
 * `GetProductionCycleTime()` — le temps d'un cycle — qu'on allonge à mesure que l'intégrité
 * descend. Une machine à 50 % met deux fois plus longtemps à produire une pièce. C'est exactement
 * le levier de l'overclocking, pris par l'autre bout.
 *
 * POURQUOI PAS `SetIsProductionPaused()` : il écraserait la pause MANUELLE du joueur, qui
 * retrouverait ses machines redémarrées dans son dos après une réparation (#42).
 */
void HP_RegisterIntegrityHooks();
