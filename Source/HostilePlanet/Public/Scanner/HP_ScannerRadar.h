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
	/**
	 * LE MODE DE JEU, et le défaut : le cadran n'apparaît que si le joueur a sélectionné la cible
	 * « Radar de menace » sur son scanner. Le reste du temps, l'écran du jeu est intact.
	 */
	Auto,
	/** On ne dessine pas, on DÉCRIT : render target présente ? quelle taille ? quelle cible ? */
	Probe,
	/** On peint le cadran dans la render target du jeu — c'est-à-dire dans son bandeau de titre. */
	Mire,
	/**
	 * On prend TOUT l'écran : un quad posé DEVANT lui, portant notre matériau et notre render
	 * target. Il recouvre le bandeau, l'arc et la bande FICSIT du jeu sans y toucher.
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
 * CE QUE LES SONDES ONT APPRIS (2026-08-10, en jeu) :
 *
 * 1. L'écran du scanner N'EST PAS un canvas. Sa render target ne fait que **256x64** — le seul
 *    BANDEAU DE TITRE, celui qui affiche le nom de la cible. L'arc, le point de distance et la
 *    bande FICSIT sont dessinés par le MATÉRIAU de l'écran (`UpdateScreenMaterialData` pousse des
 *    paramètres), pas par du dessin 2D. D'où le mode `Mire`, qui se contente du bandeau.
 * 2. Le jeu ne repeint ce bandeau qu'au CHANGEMENT de cible (0 appel/s à `PaintScannerScreen` en
 *    régime permanent) : une image qui doit vivre se redessine donc depuis `Tick`.
 * 3. ⚠️ ON NE POSE PLUS AUCUN MATÉRIAU SUR LE MESH DU SCANNER. Trois crashes l'ont établi : le
 *    cook d'alpakit ne produit de nos matériaux que la variante de shader pour mesh STATIQUE,
 *    quoi que dise la case « Used with Skeletal Mesh ». Poser un tel matériau sur un mesh à os
 *    fait refuser le pipeline graphique par D3D12, et Unreal traite ça comme une erreur FATALE.
 *    Le mode `Full` passe donc par un QUAD STATIQUE posé devant l'écran — la seule variante dont
 *    on ait la preuve qu'elle est cuite.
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
	 * Donne au joueur local la cible de scan « Radar de menace » (`/radar unlock`).
	 *
	 * Ce sera le rôle d'une recherche MAM (étape 7 du plan) ; en attendant, la commande prouve que
	 * tout le reste marche sans dépendre d'un asset d'éditeur. Renvoie faux si le sous-système de
	 * déblocage n'est pas là — partie pas encore chargée.
	 */
	static bool UnlockRadarTarget(UObject* WorldContext);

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

	/**
	 * Réglage vivant du quad (`/radar offset|rot|size`).
	 *
	 * Personne ne connaît la position de l'écran dans le repère du mesh : elle se trouve à l'œil,
	 * en jeu, et les valeurs trouvées seront ensuite écrites en dur. C'est la méthode « les cheats
	 * d'abord » appliquée à un placement.
	 *
	 * ⚠️ Ces réglages sont ABSOLUS, jamais cumulatifs : une valeur lue à l'écran doit pouvoir être
	 * recopiée telle quelle dans le code, et un réglage perdu se retrouve en retapant un chiffre —
	 * pas en refaisant toute une suite de gestes dans le bon ordre.
	 */
	static void SetQuadOffset(const FVector& OffsetCm);
	static void SetQuadRotation(const FRotator& Rotation);
	static void SetQuadScale(float Scale);

	/** Le placement courant, en une ligne copiable dans le code. */
	static FString GetQuadPlacement();

	/**
	 * Choisit le matériau du jeu qui porte le cadran (`/radar mat n`). Ils ne composent pas tous
	 * la texture de la même façon — l'un la prend pour une image, l'autre pour un masque à
	 * teinter —, et seul l'œil peut trancher. Recrée le quad au passage.
	 */
	static void SetMaterialChoice(int32 Index);
	static int32 GetMaterialCount();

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
