#pragma once

/**
 * Hooks qui coupent le spawn de faune du jeu (#69).
 *
 * Appelé UNE fois, depuis `FHostilePlanetModule::StartupModule()` — les hooks natifs se posent sur
 * le PROCESSUS, pas sur un monde, comme ceux de la grille de menace et de l'intégrité.
 *
 * ⚠️ SI LE JEU NE DÉMARRE PLUS APRÈS AVOIR TOUCHÉ À CE FICHIER, c'est funchook qui a refusé une
 * fonction trop courte (« Too short instructions ») : l'échec est FATAL, pas un avertissement.
 * La parade est en haut du .cpp — un `#define` à passer à 0, sans rien chercher d'autre.
 */
void HP_RegisterFaunaHooks();

/**
 * Le jeu a-t-il le droit de faire naître ses créatures ? `true` par défaut = on ne touche à rien.
 *
 * ⚠️ SENS POSITIF : `true` = comportement vanilla intact, `false` = le hook annule les naissances.
 * Nommer un interrupteur d'après ce qu'il empêche le fait lire à contresens ; c'est ce qui rendait
 * `/fauna vanilla on` équivalent à « coupe la faune du jeu ».
 *
 * POURQUOI UN DRAPEAU GLOBAL PLUTÔT QU'UNE QUESTION AU DIRECTOR — le hook est sur un chemin CHAUD
 * (chaque tentative de spawn de chaque spawner de la carte). Lui faire retrouver le director à
 * chaque appel, c'est trois recherches — contexte de monde, subsystem manager, acteur — pour
 * apprendre le plus souvent qu'il n'y a rien à faire. Un booléen lu en premier rend le hook
 * quasiment gratuit dans l'état par défaut.
 *
 * `AHP_FaunaDirector` le repositionne à `true` en fin de partie — un drapeau de processus
 * survivrait sinon à la partie suivante, et couperait la faune avant qu'un director existe.
 */
void HP_SetVanillaSpawnEnabled(bool bEnabled);
