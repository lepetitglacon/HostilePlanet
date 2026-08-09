#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_RepairAgentComponent.generated.h"

class AHP_BuildableMaintenanceStation;

/**
 * CE QUI RÉPARE. Pas le poste — l'agent.
 *
 * POURQUOI CE COMPOSANT EXISTE. Jusqu'au 2026-08-08, la ronde vivait dans le Poste de maintenance
 * lui-même : il balayait son rayon et remettait à neuf. Ça marchait, et c'est précisément ce qui
 * posait problème — un bâtiment qui répare tout seul rend décoratifs le rumba et les drones qui
 * doivent arriver après lui. Trois systèmes pour un seul geste, et c'est le plus ancien qui gagne.
 *
 * On a donc déplacé la boucle du BÂTIMENT vers l'AGENT, sans en changer une ligne : la sélection de
 * cible est la même requête (« le plus abîmé du rayon », `FindMostDamagedNear`), le prix est le même
 * barème. Seul le propriétaire change. La progression du mod devient une progression de
 * main-d'œuvre :
 *
 *     early  le joueur + l'outil à main (#45)  — portée : un bras
 *     mid    le rumba, au sol                  — portée : le sol de la base
 *     late   le drone de maintenance           — portée : large, cher en batteries
 *
 * Conséquence assumée : **un poste sans agent ne répare rien**. C'est ce qui donne sa raison d'être
 * à l'outil à main en début de partie, au lieu qu'un bâtiment le périme le lendemain.
 *
 * QUI LE PORTE. N'importe quel acteur. Le rumba le portera ; en attendant, le Poste de maintenance
 * en porte un, **éteint par défaut**, que `/repair auto` allume — la ronde reste donc testable
 * pendant tout le temps où le rumba n'a pas encore de corps. C'est le même objet qui sera déplacé
 * sur lui, pas un brouillon à jeter.
 *
 * D'OÙ VIENNENT LES KITS. Toujours d'un poste (`HomeStation`), jamais de nulle part : un agent qui
 * réparerait sans stock ferait de l'économie des kits une décoration.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_RepairAgentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_RepairAgentComponent();

	/** Le poste où l'agent puise ses kits. Sans poste, l'agent ne répare rien. */
	void SetHomeStation(AHP_BuildableMaintenanceStation* Station);

	AHP_BuildableMaintenanceStation* GetHomeStation() const { return HomeStation.Get(); }

	/**
	 * Rayon (cm) de la ronde, mesuré depuis l'AGENT — pas depuis le poste. C'est ce qui rendra le
	 * rumba intéressant : il emmène sa portée avec lui.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Maintenance")
	float RepairRadius = 30000.f;

	/** Période (s) entre deux réparations. Une machine toutes les 5 s, pas un robinet magique. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Maintenance")
	float RepairInterval = 5.f;

	/** Allume ou éteint la ronde. Éteinte, le composant ne coûte rien : pas de timer du tout. */
	void SetRoundActive(bool bActive);

	bool IsRoundActive() const { return bRoundActive; }

	/**
	 * Un passage : le bâtiment le plus abîmé du rayon, remis à neuf si le poste a les kits.
	 * Renvoie true si une réparation a bien eu lieu.
	 */
	bool TryRepairOne();

	int32 GetRepairedTotal() const { return RepairedTotal; }
	int32 GetKitsSpentTotal() const { return KitsSpentTotal; }

	/**
	 * Écrase les réglages ci-dessus avec ceux de la config du mod (menu Mods /
	 * FactoryGame/Configs/HostilePlanet.cfg).
	 *
	 * Appelée une seule fois, au BeginPlay. La config est la valeur de DÉPART, pas la vérité
	 * permanente : les commandes de chat continuent d'écrire directement dans les UPROPERTY, et
	 * ces overrides runtime ne sont pas persistés. Voir docs/plan_config_mod.md.
	 */
	void ApplyConfig();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RepairTick();

	TWeakObjectPtr<AHP_BuildableMaintenanceStation> HomeStation;

	bool bRoundActive = false;

	int32 RepairedTotal = 0;
	int32 KitsSpentTotal = 0;

	/** Dernière cible en pénurie déjà signalée — le log ne répète pas la même plainte toutes les 5 s. */
	TWeakObjectPtr<AActor> LastShortageTarget;

	FTimerHandle RepairTimerHandle;
};
