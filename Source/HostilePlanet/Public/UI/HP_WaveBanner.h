#pragma once

#include "CoreMinimal.h"

/** L'état d'une vague, tel que le HUD le montre. */
enum class EHP_WavePhase : uint8
{
	/** La vague marche vers la base : la barre montre le chemin déjà parcouru. */
	Incoming,
	/** Elle est au contact : pas de barre — plus rien à décompter, il faut se battre. */
	Attacking,
	/** Anéantie : barre verte qui se remplit de GAUCHE à DROITE, coche. */
	Won,
	/** Elle est passée : barre rouge qui se remplit de DROITE à GAUCHE, croix. */
	Lost,
};

/**
 * Une carte du HUD des vagues. C'est une PHOTO, pas un pointeur : le director la recompose à 1 Hz
 * et le widget la relit à chaque frame. Rien ici ne survit à une sauvegarde, rien n'est un acteur.
 */
struct FHP_WaveBannerEntry
{
	/** Identité de la vague (clé du groupe). Sert à retrouver la carte d'une frame à l'autre. */
	FName Key;

	EHP_WavePhase Phase = EHP_WavePhase::Incoming;

	/** Effectif restant. */
	int32 MobCount = 0;

	/** Distance de la vague au joueur le plus proche, en mètres (affichée en `Incoming`). */
	float DistanceMeters = 0.f;

	/** Part du trajet déjà parcourue, 0..1 — c'est le remplissage de la barre en `Incoming`. */
	float Progress = 0.f;

	/** Bâtiments mis hors service par cette vague. */
	int32 BuildingsBroken = 0;

	/** Bâtiments touchés mais encore debout. */
	int32 BuildingsDamaged = 0;
};

/**
 * Le HUD des vagues : une COLONNE de cartes en haut à GAUCHE de l'écran, une par vague en cours ou
 * qui vient de finir. Contrairement au HUD de debug (`/hud on`), celui-ci fait partie du JEU — une
 * attaque qui approche doit se voir sans cheat.
 *
 * Il était centré sous la boussole, ce qui le mettait pile là où le joueur regarde pour se
 * déplacer, et il ne savait afficher qu'UNE ligne de texte par vague. D'où la refonte : à gauche,
 * empilé, avec une barre d'état par vague.
 *
 * Patron Slate identique à `FHP_DebugHud` et `FHP_DevPanel` : les valeurs qui bougent (distance,
 * remplissage, opacité) sont des ATTRIBUTS LIÉS relus à chaque frame ; la liste de widgets n'est
 * reconstruite que quand la composition change (une vague apparaît, disparaît, ou change de
 * phase). Le director n'écrit que des données, jamais des widgets.
 *
 * ⚠️ LES ANIMATIONS SE MINUTENT DANS LE WIDGET, pas dans les données : le director ne repasse
 * qu'à 1 Hz, un âge transmis dans la carte donnerait un balayage en quatre sauts. La carte d'une
 * vague résolue naît à l'instant de sa résolution — sa propre horloge suffit.
 */
struct HOSTILEPLANET_API FHP_WaveBanner
{
	/**
	 * Combien de temps une vague RÉSOLUE reste à l'écran. Le director s'en sert pour décider quand
	 * cesser d'envoyer la carte, le widget pour caler son animation puis son fondu : une seule
	 * valeur, sinon la carte disparaîtrait au milieu de son propre effacement.
	 */
	static constexpr float OutcomeHoldSeconds = 8.f;

	/** Remplace l'état affiché. Tableau vide : le HUD disparaît. */
	static void SetEntries(const TArray<FHP_WaveBannerEntry>& Entries);

	/** Retire le widget du viewport (fin de monde). */
	static void Shutdown();
};
