#pragma once

#include "CoreMinimal.h"

class AFGObjectScanner;
class UCanvas;

/**
 * Ce que le peintre fait de l'écran du scanner à chaque tick.
 */
enum class EHP_RadarMode : uint8
{
	/** On ne touche à rien : l'écran du jeu est intact. C'est le défaut. */
	Off,
	/** On ne dessine pas, on DÉCRIT : render target présente ? quelle taille ? quelle cible ? */
	Probe,
	/** On peint le cadran dans la render target du jeu — c'est-à-dire dans son bandeau de titre. */
	Mire,
	/**
	 * On prend TOUT l'écran : notre propre render target carrée, poussée dans un matériau à nous
	 * posé sur le slot d'écran du mesh. Le bandeau, l'arc, la bande FICSIT du jeu disparaissent
	 * avec le matériau qu'ils habitaient.
	 */
	Full,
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
 * CE QUE LA SONDE A APPRIS (2026-08-10, en jeu) — l'écran du scanner N'EST PAS un canvas. Sa
 * render target ne fait que **256x64** : c'est le seul BANDEAU DE TITRE, celui qui affiche le nom
 * de la cible. L'arc, le point de distance et la bande FICSIT sont dessinés par le MATÉRIAU de
 * l'écran (`UpdateScreenMaterialData` pousse des paramètres), pas par du dessin 2D.
 *
 * Conséquence : on peint dans le bandeau depuis `Tick`, et couvrir tout l'écran demandera notre
 * propre matériau posé sur le slot d'écran du mesh. `PaintScannerScreen` reste hooké mais ne se
 * déclenche presque jamais (0 appel/s mesuré) : le jeu ne repeint son bandeau qu'au changement de
 * cible. C'est pour ça que le dessin vit dans `Tick`.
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
	 * Demande un inventaire des matériaux du scanner au prochain tick (`/radar mats`), écrit dans
	 * le log du jeu : slots du mesh, nom de chaque matériau, et leurs paramètres de texture.
	 *
	 * C'est ce qui dira SUR QUEL SLOT poser notre propre matériau d'écran — la seule voie vers un
	 * radar plein écran, puisque le canvas du jeu se limite au bandeau de titre.
	 */
	static void RequestMaterialDump();

	/**
	 * Le dernier relevé, en une ligne lisible dans le chat (`/radar`). Vide tant qu'aucun scanner
	 * n'a été tenu en main depuis le lancement — ce qui est déjà une information.
	 */
	static FString GetLastProbe();

private:
	/**
	 * Écrit l'inventaire dans le log. Membre de la classe, et pas fonction libre du `.cpp` : les
	 * matériaux d'écran (`mScreenMaterial1P`/`3P`) sont `protected`, et l'amitié ne vaut que pour
	 * les membres de la classe amie.
	 */
	static void DumpMaterials(AFGObjectScanner* Scanner);

	/** Pose notre matériau et notre render target sur le slot d'écran. Faux si c'est impossible. */
	static bool InstallFullScreen(AFGObjectScanner* Scanner);

	/** Rend au scanner son matériau d'origine. Sans faute : sinon l'écran reste à nous. */
	static void RestoreScreen();
};
