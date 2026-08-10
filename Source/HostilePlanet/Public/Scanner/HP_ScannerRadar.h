#pragma once

#include "CoreMinimal.h"

class AFGObjectScanner;
class UCanvas;

/**
 * Ce que le peintre fait de l'écran du scanner à chaque peinture.
 */
enum class EHP_RadarMode : uint8
{
	/** On ne touche à rien : l'écran du jeu est intact. C'est le défaut. */
	Off,
	/** On ne dessine pas, on DÉCRIT : render target présente ? quelle taille ? quelle cible ? */
	Probe,
	/** On peint le cadran par-dessus l'écran du jeu, sur toute sa surface. */
	Mire,
};

/**
 * Le peintre de l'écran du scanner d'objets.
 *
 * ⚠️ CLASSE AMIE DE `AFGObjectScanner` (voir Config/AccessTransformers.ini) : elle lit deux
 * membres privés du jeu (la render target de l'écran, la cible de scan sélectionnée) et pose un
 * hook sur `PaintScannerScreen`, qui est `protected`. Elle ne leur écrit JAMAIS rien.
 *
 * ⚠️ `class` ET NON `struct`, malgré le préfixe `F` : le transformer d'accès écrit littéralement
 * `friend class FHP_ScannerRadar;` dans le header du jeu, et un `struct` déclaré ami comme une
 * `class` casse le build (`-Wmismatched-tags`, traité en erreur ici).
 *
 * POURQUOI DEUX HOOKS — mesuré en jeu le 2026-08-10 : le Blueprint du jeu repeint son écran APRÈS
 * le tick du scanner. Une mire dessinée depuis un hook sur `Tick` ne survivait que dans la marge,
 * là où le panneau arrondi du jeu ne couvre pas. Le dessin vit donc dans un hook *after* sur
 * `PaintScannerScreen` — on peint sur le canvas du jeu, une fois qu'il a fini. `Tick` ne sert plus
 * qu'à la sonde.
 */
class HOSTILEPLANET_API FHP_ScannerRadar
{
public:
	/**
	 * Pose les deux hooks. Appelé UNE fois au démarrage du module.
	 *
	 * ⚠️ L'enregistrement vit ICI et non dans HP_ScannerHooks.cpp : prendre l'adresse de
	 * `&AFGObjectScanner::PaintScannerScreen` n'est légal que depuis une méthode de la classe amie.
	 */
	static void RegisterHooks();

	/** Appelé APRÈS le tick du scanner : comptabilité de la sonde, aucun dessin. */
	static void OnScannerTick(AFGObjectScanner* Scanner, float DeltaTime);

	/** Appelé APRÈS la peinture de l'écran par le jeu : c'est là qu'on dessine. */
	static void OnPaintScreen(AFGObjectScanner* Scanner, UCanvas* Canvas, int32 Width, int32 Height);

	static void SetMode(EHP_RadarMode Mode);
	static EHP_RadarMode GetMode();

	/**
	 * Le dernier relevé, en une ligne lisible dans le chat (`/radar`). Vide tant qu'aucun scanner
	 * n'a été tenu en main depuis le lancement — ce qui est déjà une information.
	 */
	static FString GetLastProbe();
};
