#pragma once

#include "CoreMinimal.h"

struct FHP_ChatCommandCandidate;

/**
 * Le popup d'autocomplétion du chat : la liste des commandes qui matchent le "/xxx" en cours de
 * frappe, ancrée juste au-dessus de la boîte de saisie, avec une ligne surlignée (la sélection).
 *
 * PUREMENT VISUEL : ce widget ne lit ni le clavier ni le registre de commandes. Toute la logique
 * (filtrage, sélection, ouverture/fermeture) vit dans UHP_ChatDevSubsystem, qui appelle Show/Hide ;
 * les touches passent par FHP_ChatInputProcessor comme pour l'historique. Même philosophie que
 * FHP_DevPanel : du Slate pur posé sur le viewport, zéro asset binaire, testable par un simple Ship.
 *
 * Le widget est HitTestInvisible : il ne capte ni souris ni focus — la boîte de chat garde le
 * clavier, c'est indispensable pour continuer à taper pendant que la liste est affichée.
 */
class FHP_CommandPopup
{
public:
	/**
	 * Affiche (ou met à jour) le popup.
	 * @param Entries        Candidats filtrés, déjà triés.
	 * @param SelectedIndex  Ligne surlignée (index dans Entries).
	 * @param InputTopLeftAbsolute  Coin haut-gauche de la boîte de saisie, en coordonnées ABSOLUES
	 *                              Slate (celles de GetCachedGeometry) : le popup se colle au-dessus.
	 */
	static void Show(const TArray<FHP_ChatCommandCandidate>& Entries, int32 SelectedIndex,
		const FVector2D& InputTopLeftAbsolute);

	static void Hide();
	static bool IsShown();
};
