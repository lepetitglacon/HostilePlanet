#pragma once

#include "CoreMinimal.h"

/**
 * La nature d'un écho sur le radar. Trois familles, parce que ce sont les trois recherches de la
 * MAM (voir docs/plan_radar_mobs.md) : ce que le joueur a débloqué décide de ce qu'il voit.
 */
enum class EHP_ContactKind : uint8
{
	/** Une créature partie en assaut : l'écho qui compte, celui du traînard qui se cache. */
	Assault,
	/** La faune hostile qui vit là. Nombreuse, donc bruyante — d'où sa recherche à part. */
	Fauna,
	/** Un nid : fixe, et il dit d'où viennent les autres. */
	Nest,
};

/**
 * Un écho, réduit à ce que le cadran a besoin de savoir. Une PHOTO, jamais un pointeur : le radar
 * se redessine à chaque frame et une créature peut mourir entre deux — un acteur retenu ici
 * survivrait à sa propre mort le temps d'une image, et il faudrait le valider partout.
 */
struct FHP_RadarContact
{
	FVector Location = FVector::ZeroVector;
	EHP_ContactKind Kind = EHP_ContactKind::Fauna;
};
