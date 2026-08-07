#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_SiegeSubsystem.generated.h"

class AFGCreature;

/**
 * Ce qui RESTE du siège après l'étape 7 (#74) : des réglages de chorégraphie et un rapport de
 * debug. Le siège ne fait plus naître personne — StartSiege, LaunchAssault, le spawn étalé et la
 * persistance ont été retirés : toute créature du mod naît désormais dans UN SEUL endroit,
 * `AHP_FaunaDirector::SpawnMobActor`, et un assaut est un groupe du director (`/siege n` n'est
 * plus qu'un raccourci qui le demande).
 *
 * La classe survit pour porter `UHP_SiegeComponent` côté réglages (`/siege circle`, `/siege
 * debug`) jusqu'au découpage du composant d'attaque (étape 8, #78), qui décidera de son sort.
 */
UCLASS()
class HOSTILEPLANET_API AHP_SiegeSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	static AHP_SiegeSubsystem* Get(const UObject* WorldContext);

	/**
	 * Active/désactive la chorégraphie « tourne autour puis charge » sur les créatures de siège
	 * déjà en jeu ET les prochaines (les composants lisent ce réglage à la pose).
	 */
	void SetCirclingEnabled(bool bEnabled);

	bool IsCirclingEnabled() const { return bCirclingEnabled; }

	/** État de combat des N premières créatures à composant de siège vivantes (cheat /siege debug). */
	TArray<FString> GetDebugReport(int32 MaxLines = 3);

	/** Créatures porteuses d'un composant de siège (weak). Rempli par qui les équipe. */
	TArray<TWeakObjectPtr<AFGCreature>> Spawned;

private:
	/** Chorégraphie cercle+charge appliquée aux créatures équipées (piloté par /siege circle). */
	bool bCirclingEnabled = true;
};
