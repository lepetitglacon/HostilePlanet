#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_RadarScanDescriptor.generated.h"

/**
 * La cible de scan « Radar de menace » — c'est-à-dire LE MODE RADAR de l'appareil.
 *
 * Le scanner d'objets du jeu a déjà une interface pour choisir ce qu'il cherche : la molette fait
 * défiler les cibles débloquées (Sphère de Mercer, disque dur, noix de béryl…). Le radar est une
 * cible de plus dans cette liste. Tant qu'une autre est sélectionnée, l'écran reste celui du jeu ;
 * dès qu'on choisit celle-ci, le cadran apparaît.
 *
 * C'est ce qui évite d'inventer une touche : le joueur sait déjà changer de cible, et le mod ne lui
 * apprend rien de neuf.
 *
 * ⚠️ CE DESCRIPTEUR N'EST JAMAIS UN OBJET D'INVENTAIRE. Il n'a ni recette, ni mesh de convoyeur,
 * ni taille de pile : c'est une entrée de menu, pas une pièce. Il garde en revanche ses icônes,
 * que la roue du scanner affiche — sans elles, l'entrée serait un carré magenta.
 *
 * Débloqué par `AFGUnlockSubsystem::UnlockScannableObject` — voir `/radar unlock` pour l'essayer
 * sans MAM, et docs/plan_radar_mobs.md (étapes 5 à 7) pour les trois recherches à venir.
 */
UCLASS()
class HOSTILEPLANET_API UHP_RadarScanDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_RadarScanDescriptor();
};
