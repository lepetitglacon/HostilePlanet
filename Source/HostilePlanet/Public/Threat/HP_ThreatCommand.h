#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_ThreatCommand.generated.h"

/**
 * Commande de cheat pour le Threat Level (philosophie "les cheats d'abord").
 *
 * Usage en jeu :
 *   /threat get         -> affiche la valeur globale actuelle
 *   /threat set <n>     -> force la valeur globale (clampée) ET met le calcul auto en pause
 *   /threat add <n>     -> ajoute n (peut être négatif), met l'auto en pause
 *   /threat here        -> menace ressentie ici = socle global + pression locale (détaillée)
 *   /threat auto on|off -> (ré)active ou fige le calcul auto de l'empreinte
 *   /threat breakdown   -> détaille l'empreinte terme par terme (pour régler les coefficients)
 *   /threat grid        -> les 8 cellules qui pèsent le plus (coords, bâtiments, MW, empreinte)
 *   /threat grid all    -> idem, plafonné à 20 lignes
 *   /threat grid here   -> détail de la cellule où tu te trouves, étendue verticale comprise
 *   /threat grid show [on|off] -> calque 3D : dessine les limites des cellules autour de toi
 *                          (sans argument : bascule). Gris = pas de données, vert -> jaune -> rouge
 *                          = menace de la cellule. Ta cellule est celle habillée de parois.
 *   /threat grid rebuild -> force un rescan complet du monde (filet de secours)
 *
 * Permet de piloter/observer le Threat à la main. Lit/écrit AHP_ThreatSubsystem.
 * `grid` rend la grille de menace OBSERVABLE : sans lui, #17 et #19 se debuggent à l'aveugle.
 */
UCLASS()
class HOSTILEPLANET_API AHP_ThreatCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_ThreatCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
