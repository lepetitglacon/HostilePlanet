#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_TurretCommand.generated.h"

/**
 * Cheat des tourelles (étape 1) : /turret
 *
 * - /turret                     transforme le bâtiment VISÉ en tourelle
 * - /turret unlock              débloque la recette de tourelle dans le menu de construction
 * - /turret ammo [n]            charge n munitions (défaut 50) dans la tourelle visée (test sans tapis)
 *                               — vise un poste à manivelle et ce sont des REBARS qu'il charge
 * - /turret off                 retire la tourelle du bâtiment visé
 * - /turret off all             retire toutes les tourelles
 * - /turret stats               état de toutes les tourelles (portée, dégâts, kills)
 * - /turret set <k> <v>         règle range|dmg|rate|debug sur TOUTES les tourelles, à chaud
 * - /turret targeting           état du ciblage partagé (#54) : tourelles inscrites, cellules
 *                               défendues, réglages courants
 * - /turret targeting set <k> <v>   règle le ciblage à chaud (tickhz, maxtraces, presentation…)
 * - /turret bench <T> [vague] [s]   LE BANC (#81) : T tourelles en anneau + vagues sans fin (poches
 *                                   noai pilotées en boids — un coût CONTRÔLÉ)
 * - /turret bench assault <T> <M> [dist_m]  les vagues sont de VRAIS ASSAUTS du director : c'est
 *                                   LUI qui décide des formes selon la distance — la vague mesurée
 *                                   est celle que le jeu livrera
 * - /turret bench ramp <T> [vague]  vagues croissantes jusqu'à crever le budget de frame
 * - /turret bench sim <T> <M> [s]   la même bataille en PUR CALCUL (axe C, préfigure #57)
 * - /turret bench off               arrêt + bilan (`[HP][bench]` dans FactoryGame.log)
 *
 * « Les cheats d'abord » : on prouve qu'une tourelle acquiert, tire et tue isolément — puis on
 * lance /siege pour voir si la défense tient. Le `set` évite de recompiler à chaque essai
 * d'équilibrage, ce qui compte d'autant plus sans Live Coding sur Linux.
 *
 * On vise le bâtiment comme /dmg (line trace caméra) plutôt que « le plus proche » : c'est sans
 * ambiguïté quand plusieurs structures se touchent.
 */
UCLASS()
class HOSTILEPLANET_API AHP_TurretCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_TurretCommand();

	/** Portée (cm) du trace de visée. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	float AimReach = 50000.f;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
