#include "Scanner/HP_ScannerHooks.h"

#include "Scanner/HP_ScannerRadar.h"

/**
 * Le radar à mobs se greffe sur le scanner d'objets du jeu plutôt que d'être un équipement de
 * plus : l'appareil existe déjà, avec son mesh en main, son menu de cibles et ses bips. Ce qui
 * nous manque est l'écran — et il est peint par un Blueprint du jeu.
 *
 * Les hooks eux-mêmes sont posés par `FHP_ScannerRadar::RegisterHooks()` et pas ici : l'un d'eux
 * vise `PaintScannerScreen`, qui est `protected`, et seule la classe amie a le droit d'en prendre
 * l'adresse. Ce fichier ne garde que le point d'entrée, pour que le module démarre comme les
 * autres familles de hooks du mod.
 */
void HP_RegisterScannerHooks()
{
	FHP_ScannerRadar::RegisterHooks();
}
