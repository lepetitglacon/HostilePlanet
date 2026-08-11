#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HP_SlashWave.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogHPKatana, Log, All);

class UFGDamageType;

/**
 * Onde de coupe du katana (mk2/mk3) : une lame d'énergie qui avance en ligne droite
 * et fauche tout ce qu'elle traverse.
 *
 * Mécanique (décisions du 10/08, voir mémoire katana) :
 *  - avance manuelle en Tick, balayage en boîte entre l'ancienne et la nouvelle position
 *    (pas d'overlap simple : à 2500 cm/s un ennemi tiendrait entre deux frames) ;
 *  - perce TOUT, y compris les murs : seuls les pawns sont testés, la géométrie du
 *    monde est ignorée ; l'onde ne s'arrête qu'à sa portée max ;
 *  - chaque acteur n'est frappé qu'une seule fois (TSet des déjà-touchés) ;
 *  - dégâts appliqués via UFGPointDamageType::ProcessDamage, le même canal que le
 *    Xeno-Basher -> aggro, flinch et mort vanilla sans code en plus.
 *
 * Visuel : un croissant de coupe (SM_HP_SlashArc, modélisé sous Blender) recouvert d'un
 * matériau émissif instancié — la technique du jeu lui-même pour ses projectiles
 * d'énergie (le spitter = un quad émissif déplacé par code). Animé dans Tick (pulsation
 * + roulis). Si le mesh n'est pas importé, l'onde reste invisible mais fonctionne.
 */
UCLASS()
class HOSTILEPLANET_API AHP_SlashWave : public AActor
{
	GENERATED_BODY()

public:
	AHP_SlashWave();

	/** Arme l'onde et la met en route. À appeler juste après le SpawnActor. */
	void Init(AController* InInstigatorController, float InRange, float InSpeed, float InDamage, float InHalfWidth);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Distance totale parcourue avant dissipation (cm). mk2 = 500, mk3 = 1000. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float Range = 1000.f;

	/** Vitesse d'avance (cm/s). 2500 = 5 m en 0,2 s, 10 m en 0,4 s. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float Speed = 2500.f;

	/** Dégâts infligés à chaque acteur traversé (référence : Xeno-Basher = 9). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float Damage = 9.f;

	/** Demi-largeur de la lame (cm). mk2 ~100, mk3 ~200 (Xeno-Basher : 64). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float HalfWidth = 150.f;

	/** Demi-hauteur de la lame (cm) : assez pour attraper ce qui rampe au sol. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float HalfHeight = 100.f;

private:
	/** Type de dégâts appliqué (énergie ponctuelle, comme le Basher). Créé dans Init. */
	UPROPERTY()
	TObjectPtr<UFGDamageType> DamageType;

	/** Le croissant visible. Créé au constructeur, mesh chargé dans Init. */
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> ArcMeshComponent;

	/** Le matériau émissif instancié (MI_CeilingLight_01 + Emissive Color/Strenght). */
	UPROPERTY()
	TObjectPtr<class UMaterialInstanceDynamic> ArcMaterial;

	/** Horloge d'animation du croissant (pulsation/roulis). */
	float AnimTime = 0.f;

	/** La traînée : des fantômes du croissant laissés sur place, qui rétrécissent puis
	 *  meurent — une onde de sillage 100 % code, aucun asset de particules requis. */
	struct FGhost
	{
		TWeakObjectPtr<class UStaticMeshComponent> Component;
		float SpawnTime = 0.f;
		FVector BaseScale = FVector::OneVector;
	};
	TArray<FGhost> Ghosts;

	/** Distance parcourue au dernier fantôme posé. */
	float LastGhostDistance = 0.f;

	/** Son d'impact (spitter), chargé une fois dans Init. */
	UPROPERTY()
	TObjectPtr<class UAkAudioEvent> HitSound;

	/** Pose un fantôme du croissant à la position courante. */
	void SpawnGhost();

	/** Fait vieillir et mourir les fantômes. */
	void UpdateGhosts(float Now);

	/** Qui a lancé l'onde : sert d'instigator aux dégâts et n'est jamais frappé. */
	TWeakObjectPtr<AController> InstigatorController;

	/** L'onde perce, mais ne frappe chaque acteur qu'une seule fois. */
	TSet<TWeakObjectPtr<AActor>> AlreadyHit;

	/** Distance déjà parcourue (cm). */
	float Traveled = 0.f;

	/** Nombre d'acteurs touchés, pour le bilan de fin de vie dans le log. */
	int32 HitCount = 0;
};
