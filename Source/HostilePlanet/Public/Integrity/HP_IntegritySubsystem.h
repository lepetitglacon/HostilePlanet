#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "HP_IntegritySubsystem.generated.h"

class UHP_BuildingHealthComponent;

/**
 * L'état d'un bâtiment abîmé, gardé hors de lui.
 *
 * Deux façons de le retrouver, et les deux servent :
 *
 *   - `BuildingKey`, le chemin d'objet de l'acteur : la seule qui marche quand l'acteur n'existe
 *     PLUS en mémoire (cellule déchargée) ;
 *   - `Building`, la référence directe : la seule fiable au rechargement d'une sauvegarde, où le
 *     jeu restaure lui-même l'acteur et rebranche les pointeurs sérialisés.
 *
 * Garder les deux coûte huit octets par bâtiment ABÎMÉ — c'est-à-dire rien — et évite de parier
 * sur une seule hypothèse non vérifiée.
 */
USTRUCT()
struct FHP_IntegritySaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FName BuildingKey;

	UPROPERTY(SaveGame)
	TObjectPtr<AActor> Building = nullptr;

	UPROPERTY(SaveGame)
	float Health = 0.f;

	UPROPERTY(SaveGame)
	float MaxHealth = 100.f;
};

/**
 * La mémoire des bâtiments abîmés (#43).
 *
 * ON STOCKE L'EXCEPTION, PAS LA NORME. Une base de 5 000 bâtiments intacts ne doit peser aucune
 * entrée : un bâtiment n'apparaît ici qu'à partir du moment où il a pris un coup, et il en
 * disparaît dès qu'il est réparé à 100 %. Le coût du système suit donc les DÉGÂTS, pas la taille
 * de l'usine.
 *
 * POURQUOI CE N'EST PAS QU'UNE AFFAIRE DE SAUVEGARDE — c'est la leçon exacte des nids en v0.2. Un
 * `UHP_BuildingHealthComponent` est attaché en code : il n'est jamais sérialisé, et surtout il
 * MEURT AVEC SA CELLULE quand le world partition décharge la zone. Sans mémoire extérieure, un
 * mineur abîmé redevient neuf dès qu'on s'en éloigne — ce qui viderait de son sens tout le
 * harcèlement hors champ que la v0.3 cherche à produire.
 *
 * L'intégrité appartient donc au BÂTIMENT EN TANT QUE LIEU, pas à son composant. Le composant la
 * lit en arrivant, la rend en partant ; la sauvegarde n'est qu'un aplatissement de cette mémoire.
 *
 * ÉCART ASSUMÉ AVEC L'ÉNONCÉ DE #43 : la carte proposait « un pool d'intégrité par cellule de
 * grille + la liste des IDs cassés ». Une seule table des bâtiments abîmés suffit et se lit mieux ;
 * découper par cellule n'apporterait quelque chose que si le nombre d'abîmés devenait ingérable,
 * or il est déjà borné par ce que les créatures ont eu le temps de casser.
 */
UCLASS()
class HOSTILEPLANET_API AHP_IntegritySubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	static AHP_IntegritySubsystem* Get(const UObject* WorldContext);

	// Begin IFGSaveInterface
	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	// End IFGSaveInterface

	/** Identité stable d'un bâtiment, valable même quand l'acteur n'est plus chargé. */
	static FName MakeBuildingKey(const AActor* Building);

	/** Rend à ce composant l'intégrité gardée pour son bâtiment. Sans entrée connue, ne fait rien. */
	void RestoreInto(UHP_BuildingHealthComponent* Health);

	/** Recueille l'état d'un composant : dégâts subis, réparation, ou départ en déchargement. */
	void Remember(const UHP_BuildingHealthComponent* Health);

	/** Le bâtiment est intact : il sort de la mémoire (on ne stocke que l'exception). */
	void Forget(const AActor* Building);

	/** Bâtiments abîmés connus, chargés ou non. C'est la liste que lira le poste de maintenance (#60). */
	const TMap<FName, FHP_IntegritySaveData>& GetDamaged() const { return Damaged; }

	int32 GetDamagedCount() const { return Damaged.Num(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Indexé par clé et non par pointeur : l'acteur peut ne plus exister au moment où l'on lit. */
	TMap<FName, FHP_IntegritySaveData> Damaged;

	UPROPERTY(SaveGame)
	TArray<FHP_IntegritySaveData> SavedDamaged;
};
