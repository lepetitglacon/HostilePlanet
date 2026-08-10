#pragma once

#include "CoreMinimal.h"

class AFGObjectScanner;

/**
 * Ce que le peintre fait de l'écran du scanner à chaque tick.
 *
 * Les deux premiers modes ne sont pas du gameplay : ce sont les INSTRUMENTS qui décident si le
 * radar est faisable (voir docs/plan_radar_mobs.md, étape 2). Ils ne servent qu'une fois, mais
 * ils doivent exister avant le reste — dessiner d'abord et découvrir ensuite que le jeu repeint
 * par-dessus reviendrait à débugger à l'œil un écran de 5 cm posé dans la main du joueur.
 */
enum class EHP_RadarMode : uint8
{
	/** On ne touche à rien : l'écran du jeu est intact. C'est le défaut. */
	Off,
	/** On ne dessine pas, on DÉCRIT : render target présente ? quelle taille ? quelle cible ? */
	Probe,
	/**
	 * On peint une mire animée et on VÉRIFIE qu'elle survit d'un tick à l'autre, en relisant un
	 * pixel témoin. C'est la mesure qui tranche : si le pixel a changé entre deux passages, le
	 * Blueprint du jeu repeint après nous et le radar devra se poser ailleurs.
	 */
	Mire,
};

/**
 * Le peintre de l'écran du scanner d'objets.
 *
 * ⚠️ CLASSE AMIE DE `AFGObjectScanner` (voir Config/AccessTransformers.ini) : elle lit deux
 * membres privés du jeu, la render target de l'écran et la cible de scan sélectionnée. Elle ne
 * leur écrit JAMAIS rien — un hook qui modifie l'état interne du scanner casserait le scanner.
 *
 * Appelé depuis un hook natif SML posé sur `AFGObjectScanner::Tick` (HP_ScannerHooks.cpp).
 *
 * ⚠️ `class` ET NON `struct`, malgré le préfixe `F` et le voisinage de `FHP_WaveBanner` : le
 * transformer d'accès écrit littéralement `friend class FHP_ScannerRadar;` dans le header du jeu,
 * et un `struct` déclaré ami comme une `class` casse le build (`-Wmismatched-tags`, traité en
 * erreur ici). D'où le `public:` explicite.
 */
class HOSTILEPLANET_API FHP_ScannerRadar
{
public:
	/** Appelé APRÈS le tick du scanner, une fois par frame et par scanner en main. */
	static void OnScannerTick(AFGObjectScanner* Scanner, float DeltaTime);

	static void SetMode(EHP_RadarMode Mode);
	static EHP_RadarMode GetMode();

	/**
	 * Le dernier relevé, en une ligne lisible dans le chat (`/radar`). Vide tant qu'aucun scanner
	 * n'a été tenu en main depuis le lancement — ce qui est déjà une information.
	 */
	static FString GetLastProbe();
};
