#pragma once

#include "CoreMinimal.h"

/**
 * Le bandeau d'assaut : un petit panneau TOUJOURS visible (haut de l'écran, centré) tant qu'un
 * assaut existe — effectif restant, distance, état. Contrairement au HUD de debug (`/hud on`),
 * celui-ci fait partie du JEU : une attaque qui approche doit se voir sans cheat.
 *
 * Même patron Slate que `FHP_DebugHud` : un attribut lié relit le texte à chaque frame, le
 * director n'écrit que la chaîne (à 1 Hz). Texte vide = bandeau retiré.
 */
struct HOSTILEPLANET_API FHP_AssaultBanner
{
	/** Remplace le texte du bandeau. Chaîne vide : le bandeau disparaît. */
	static void SetText(const FString& Text);

	/** Retire le widget du viewport (fin de monde). */
	static void Shutdown();
};
