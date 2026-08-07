#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_BuildingHealthComponent.generated.h"

/** Diffusé quand un bâtiment tombe à 0 % — il est CASSÉ, pas supprimé. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHPOnBuildingBroken, AActor*, Building);

/** Diffusé quand un bâtiment cassé repasse au-dessus de 0 % (réparation). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHPOnBuildingRepaired, AActor*, Building);

/**
 * L'INTÉGRITÉ d'un bâtiment : 100 % intact, 0 % hors service — et jamais détruit (#41).
 *
 * CE QUI CHANGE, ET POURQUOI C'EST TOUT LE MOD. Avant : HP pleins → 0 → `Dismantle`, le bâtiment
 * DISPARAISSAIT. C'est la différence entre « mon usine a été vandalisée » et « mon usine a été
 * supprimée ». La première se répare et raconte une histoire ; la seconde fait quitter la partie.
 * Sur 40 heures de jeu, seul le harcèlement réparable est tenable.
 *
 * Une machine abîmée RALENTIT, à 0 % elle s'arrête, et elle se répare (#45). Elle reste là,
 * visible, en panne, avec ses connexions et son contenu — donc le joueur revient d'expédition et
 * trouve un problème à régler, pas un trou dans son usine.
 *
 * Les AFGBuildable du jeu n'ont aucune notion de dégâts : ce composant est attaché EN CODE
 * (`FindOrAdd`) au premier coup reçu. Un bâtiment intact n'a donc aucun composant, ce qui compte à
 * l'échelle d'une base de 5 000 pièces — on stocke l'exception, pas la norme (#43).
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_BuildingHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_BuildingHealthComponent();

	/** Récupère le composant du bâtiment, en le créant/attachant en code s'il n'existe pas encore. */
	static UHP_BuildingHealthComponent* FindOrAdd(AActor* Building);

	/** Composant déjà présent, ou nullptr — sans rien créer. Pour lire l'état sans le provoquer. */
	static UHP_BuildingHealthComponent* Find(const AActor* Building);

	/** Intégrité (0-1) d'un bâtiment quelconque : 1 s'il n'a jamais été touché. */
	static float GetIntegrityOf(const AActor* Building);

	/** Facteur de production (0-1) d'un bâtiment quelconque : 1 s'il n'a jamais été touché. */
	static float GetProductionScaleOf(const AActor* Building);

	/**
	 * Points d'intégrité à plein. Les dégâts et les réparations se comptent dans cette unité.
	 *
	 * Rééquilibré le 2026-08-08 : 100 PV rendaient une machine détruisible en 2-3 coups — trop
	 * brutal pour un jeu d'usine. Barème : un coup de mob = 100 (voir `AttackDamage`), une machine
	 * de phase 1 (constructeur, mineur) = 1500, donc 15 coups. La résolution abstraite est calée
	 * sur le même ordre (2/créature/s : ~2 min par machine à 6 assaillants).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float MaxHealth = 1500.f;

	UFUNCTION(BlueprintPure, Category = "HostilePlanet")
	float GetHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "HostilePlanet")
	float GetMaxHealth() const { return MaxHealth; }

	/** Intégrité normalisée, 0-1. C'est elle qu'on affiche et qui pilote la production. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet")
	float GetIntegrity() const { return (MaxHealth > 0.f) ? FMath::Clamp(CurrentHealth / MaxHealth, 0.f, 1.f) : 0.f; }

	/** Hors service : plus rien ne sort de cette machine tant qu'elle n'est pas réparée. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet")
	bool IsBroken() const { return CurrentHealth <= 0.f; }

	/**
	 * Facteur appliqué à la vitesse de production, 0-1.
	 *
	 * Proportionnel à l'intégrité, sans palier : une machine à 70 % produit à 70 %. Des paliers
	 * (« intact / abîmé / cassé ») donneraient des marches d'escalier invisibles pour le joueur —
	 * il verrait son débit chuter d'un coup sans savoir pourquoi. Une pente se lit sur un compteur.
	 */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet")
	float GetProductionScale() const { return GetIntegrity(); }

	/**
	 * Inflige des dégâts. Renvoie true si CE coup a mis le bâtiment hors service (passage à 0 %).
	 *
	 * ⚠️ Le bâtiment n'est PLUS détruit — le retour a changé de sens. Un appelant qui l'utilisait
	 * pour « la cible n'existe plus » doit maintenant lire « la cible n'a plus rien à casser ».
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	bool ApplyDamage(float Amount);

	/** Répare. Renvoie true si CE soin a remis en service un bâtiment cassé. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	bool Repair(float Amount);

	/** Force l'intégrité (0-1). Pour les cheats et le chargement de sauvegarde. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	void SetIntegrity(float NewIntegrity);

	// --- Coût de réparation (#45, #46) ---------------------------------------

	/**
	 * Kits nécessaires pour remonter ce bâtiment de 0 à 100 %.
	 *
	 * Le prix vient de la PHASE où le jeu a débloqué ce bâtiment — 1, 2, 5, 10 ou 50 kits. Le
	 * calcul vit dans `AHP_IntegritySubsystem::GetRepairCostInKits`, avec l'explication de ce qui
	 * l'a remplacé et pourquoi.
	 */
	static int32 GetFullRepairCostInKits(const AActor* Building);

	/** Kits pour ramener CE bâtiment à 100 % depuis son intégrité actuelle (minimum 1). */
	int32 GetRepairCostInKits() const;



	/** Diffusé au passage à 0 %. */
	UPROPERTY(BlueprintAssignable, Category = "HostilePlanet")
	FHPOnBuildingBroken OnBuildingBroken;

	/** Diffusé quand un bâtiment cassé redevient fonctionnel. */
	UPROPERTY(BlueprintAssignable, Category = "HostilePlanet")
	FHPOnBuildingRepaired OnBuildingRepaired;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Met CurrentHealth à MaxHealth une seule fois (robuste quel que soit l'ordre BeginPlay/registration). */
	void EnsureInitialized();

	/** Tient `AHP_IntegritySubsystem` au courant : c'est lui qui garde l'état hors du composant (#43). */
	void NotifyRegistry();

	UPROPERTY(SaveGame)
	float CurrentHealth = 0.f;

	bool bInitialized = false;
};
