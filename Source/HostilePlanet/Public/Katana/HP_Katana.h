#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipmentStunSpear.h"
#include "HP_Katana.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * LE KATANA (mk1) : l'arme de mêlée AOE du mod.
 *
 * Hérite d'AFGEquipmentStunSpear — la classe C++ du Xeno-Basher (attention au piège de
 * nommage : en interne, StunSpear = le Basher et ShockShank = le Zapper). On récupère
 * gratuitement toute la mécanique de coup : l'entrée clic, le balayage devant le joueur
 * (mAttackDistance × mAttackSweepRadius), l'application des mDamageTypes aux touches, et
 * la tenue de l'arme (mArmAnimation = AE_StunSpear, posé par le constructeur de la base).
 *
 * Ce que le mk1 change : un balayage BEAUCOUP plus large (150 cm de demi-largeur contre
 * 64 au Basher) — c'est ça, « l'AOE de mêlée » — et son propre mesh (Blender,
 * docs/recette_katana_blender_ue5.md).
 *
 * mk2/mk3 : la même classe avec bLaunchWave = true — chaque coup lance en plus une onde
 * de coupe (AHP_SlashWave) depuis l'os WaveSocket de la lame. Les réglages sont déjà là,
 * pilotables par /katana salve pour tester avant que les sous-classes existent.
 *
 * mDamageTypes est private dans la base → Friend via Config/AccessTransformers.ini.
 */
UCLASS()
class HOSTILEPLANET_API AHP_Katana : public AFGEquipmentStunSpear
{
	GENERATED_BODY()

public:
	AHP_Katana();

	virtual void BeginPlay() override;

	/** Recale le mesh dans la main, en jeu (/katana grip offset). */
	void SetGripOffset(const FVector& NewOffset);
	void SetGripRotation(const FRotator& NewRotation);
	FVector GetGripOffset() const { return GripOffset; }
	FRotator GetGripRotation() const { return GripRotation; }

	/** Cheat /katana anim : remplace le montage 1P d'un coup, pour choisir en jeu
	 *  celui qui part de gauche à droite au lieu de deviner sur le nom des assets. */
	void SetSecondSwingMontage1P(class UAnimMontage* Montage);
	void SetFirstSwingMontage1P(class UAnimMontage* Montage);

	/** Dégâts du coup de mêlée (référence : Zapper 5, Basher 9). Appliqués au BeginPlay
	 *  sur l'instance de type de dégâts (énergie vanilla). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	float MeleeDamage = 7.f;

	/** mk2/mk3 : chaque coup lance une onde de coupe. false sur le mk1. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Salve")
	bool bLaunchWave = false;

	/** Portée de l'onde (cm). mk2 = 500, mk3 = 1000. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Salve")
	float WaveRange = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Salve")
	float WaveSpeed = 2500.f;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Salve")
	float WaveDamage = 9.f;

	/** Demi-largeur de l'onde (cm) — l'envergure du croissant suit. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Salve")
	float WaveHalfWidth = 175.f;

protected:
	virtual void HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction action, EDefaultEquipmentActionEvent actionEvent) override;

	/** Le signal « un coup vient de partir » de la base (RPC multicast). C'est ici que le
	 *  Basher vanilla joue ses montages — lui depuis son Blueprint, nous depuis le C++. */
	virtual void Multicast_PlaySwingEffects_Implementation(bool secondSwing) override;

	/** Montages du coup normal (les assets du Basher, routés 1P/3P par la base). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Anim")
	FFGWeightedEquipmentMontageArray FirstSwingMontages;

	/** Montages du second coup (le stinger du Basher). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana|Anim")
	FFGWeightedEquipmentMontageArray SecondSwingMontages;

private:
	/** Lance une onde de coupe depuis la pointe de la lame (os WaveSocket). */
	void SpawnSlashWave();

	/** La lame visible — SKELETAL, comme tout équipement en main (un static est invisible). */
	UPROPERTY(VisibleDefaultsOnly, Category = "HostilePlanet|Katana")
	TObjectPtr<USkeletalMeshComponent> KatanaMeshComponent;

	/** Le mesh custom, chargé au BeginPlay (même pattern que le fusil de précision). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	TSoftObjectPtr<USkeletalMesh> WeaponMeshAsset;

	/** Calage du mesh dans la main : AE_StunSpear pose la main pour le Basher vanilla,
	 *  pas pour notre géométrie. Réglé en jeu puis figé ici. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	FVector GripOffset = FVector::ZeroVector;

	/** Calibré en jeu au /katana grip le 2026-08-11 : la lame Blender (+X) demande ce
	 *  redressement dans hand_rSocket. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Katana")
	FRotator GripRotation = FRotator(90.f, 0.f, 0.f);

	/** Cadence : les clics pendant l'animation sont IGNORÉS. Deux coups rapprochés
	 *  (min/maxDelay de la base) puis le cooldown — sinon dégâts et salves se spamment
	 *  plus vite que les bras ne bougent. */
	float NextAllowedSwingTime = 0.f;

	/** Échéance du second coup : passé ce temps, le prochain clic redevient un premier coup. */
	float ComboDeadline = 0.f;

	/** 0 = le prochain coup accepté est un premier coup, 1 = un second coup. */
	int32 ComboIndex = 0;

	/** Son de coupe (placeholder : la décharge du stun rebar — les montages vanilla du
	 *  Basher sont muets chez nous, leurs sons ne passent pas par leurs notifies). */
	UPROPERTY()
	TObjectPtr<class UAkAudioEvent> SwingSound;

	/** Son du second coup : un event DIFFÉRENT, sinon le limiteur d'instances Wwise coupe
	 *  le même event rejoué 0,22 s après (le rebar gun ne tire jamais aussi vite). */
	UPROPERTY()
	TObjectPtr<class UAkAudioEvent> SecondSwingSound;
};
