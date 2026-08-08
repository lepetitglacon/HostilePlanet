#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipment.h"
#include "HP_RepairTool.generated.h"

class USceneComponent;
class USkeletalMeshComponent;

/**
 * Ce que l'outil sait de sa cible, et que l'invite à l'écran affiche.
 *
 * Rempli par la boucle de surbrillance, qui calcule déjà tout ça pour choisir sa couleur. Le widget
 * ne recalcule rien : sinon la ligne de texte et le halo pourraient se contredire.
 */
struct FHP_RepairPromptInfo
{
	float Integrity = 1.f;
	int32 Cost = 0;
	int32 Owned = 0;
};

/**
 * L'OUTIL DE RÉPARATION (#45) : le premier agent d'entretien du mod, et c'est le joueur.
 *
 * POURQUOI IL EXISTE ALORS QUE LE POSTE DE MAINTENANCE EST DÉJÀ LÀ. Parce que le poste ne répare
 * plus rien tout seul (voir `UHP_RepairAgentComponent`) : il stocke, il montre, il héberge. En
 * début de partie il n'y a ni poste ni rumba — juste des machines abîmées et un joueur qui doit y
 * aller. Sa portée, c'est son bras ; sa lenteur, c'est le prix de la phase 1. Le rumba puis les
 * drones ne feront que déléguer ce geste.
 *
 * CE QU'IL FAIT. On vise un bâtiment, on clique : s'il est abîmé et qu'on a les kits, il repasse à
 * 100 %. Le prix vient de `GetRepairCostInKits()` — le MÊME barème que `/repair` et que les agents.
 * Trois chemins de réparation, une seule économie : c'est la règle qui empêche l'un des trois de
 * devenir le raccourci évident.
 *
 * OÙ VIT LA DÉCISION. Le clic arrive sur la machine du joueur, la réparation se fait sur le
 * SERVEUR : un client ne décide pas de l'état d'un bâtiment ni du contenu d'un inventaire. D'où le
 * `Server_Repair` — c'est exactement ce que fait `AFGConsumableEquipment` pour manger une baie.
 */
UCLASS()
class HOSTILEPLANET_API AHP_RepairTool : public AFGEquipment
{
	GENERATED_BODY()

public:
	AHP_RepairTool();

	/**
	 * L'état de la cible visée, pour l'invite à l'écran. Renvoie false si on ne vise rien de
	 * réparable — auquel cas l'invite ne doit rien afficher du tout.
	 */
	bool GetPromptInfo(FHP_RepairPromptInfo& OutInfo) const;

	/**
	 * Portée (cm) de secours. En pratique on utilise `AFGCharacterPlayer::GetUseDistance()` — la
	 * distance d'interaction du jeu — pour que le halo et l'invite apparaissent au même moment.
	 * Cette valeur ne sert que si le personnage n'en donne pas.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Maintenance")
	float Reach = 600.f;

	/**
	 * DIAGNOSTIC (temporaire). Deux essais d'affichage ont échoué sans qu'aucune erreur ne sorte :
	 * l'outil s'équipe, l'icône est là, la main est vide. Plutôt qu'un troisième pari, on fait dire
	 * au jeu ce qu'il a réellement fait de notre mesh — parent d'attache, socket, visibilité,
	 * position, mode caméra. À lire dans `FactoryGame.log` (préfixe `[HP][diag]`).
	 *
	 * À SUPPRIMER une fois la cause trouvée.
	 */
	virtual void Equip(class AFGCharacterPlayer* Character) override;

	virtual void UnEquip() override;

	/**
	 * Met en surbrillance le bâtiment visé s'il est réparable.
	 *
	 * POURQUOI UN TICK ALORS QUE LE MOD ÉVITE LES TICKS. Parce que la question « qu'est-ce que je
	 * vise ? » n'a pas d'événement : elle change à chaque mouvement de souris. C'est ce que fait
	 * BulkUpgrade, avec le même garde-fou — on ne calcule QUE chez le joueur qui tient l'outil
	 * (`IsEquipped() && IsLocalInstigator()`), donc rien du tout sur le serveur ni chez les autres.
	 */
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction Action, EDefaultEquipmentActionEvent ActionEvent) override;

private:
	/** Le geste, côté serveur : viser, vérifier, payer, réparer. */
	UFUNCTION(Server, Reliable)
	void Server_Repair();

	/**
	 * Le point d'accroche de l'outil. C'est LUI qui est attaché à `hand_lSocket` ; le mesh de la
	 * coquille BP vient dessous. Fourni ici pour que le Blueprint n'ait pas à improviser un
	 * `DefaultSceneRoot`, qui n'est pas ce que la classe de base manipule.
	 */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<USceneComponent> ToolRoot;

	/** La carcasse visible, en mesh SQUELETTE — comme tous les équipements tenus en main. */
	UPROPERTY(VisibleDefaultsOnly, Category = "HostilePlanet|Maintenance")
	TObjectPtr<USkeletalMeshComponent> ToolMesh;

	/** Écrit l'état réel de l'attache dans le log. Voir `Equip`. À supprimer avec lui. */
	void LogAttachDiagnostic(const TCHAR* When) const;

	FTimerHandle DiagnosticTimerHandle;

	/** Le bâtiment actuellement surligné, pour savoir quoi éteindre quand la visée change. */
	UPROPERTY()
	TObjectPtr<AActor> OutlinedActor = nullptr;

	/** Trace depuis la caméra et renvoie le bâtiment visé, ou nullptr. Partagé avec la réparation. */
	class AFGBuildable* TraceForBuildable(class AFGCharacterPlayer* Player) const;

	void UpdateOutline();
	void ClearOutline();

	/** Dernier état vu par la boucle de visée. Valide seulement si bHasPromptTarget. */
	FHP_RepairPromptInfo PromptInfo;
	bool bHasPromptTarget = false;
};
