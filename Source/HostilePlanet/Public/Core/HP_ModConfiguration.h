#pragma once

#include "CoreMinimal.h"
#include "Configuration/ModConfiguration.h"
#include "HP_ModConfiguration.generated.h"

/**
 * ⚠️ DEUX RÈGLES NON NÉGOCIABLES SUR CES STRUCTS.
 *
 * 1. LES NOMS DE CHAMP SONT DES CLÉS. Chaque champ doit s'appeler exactement comme la clé déclarée
 *    dans la RootSection (voir UHP_ModConfiguration::UHP_ModConfiguration) : SML remplit ces structs
 *    par réflexion, clé par clé.
 *
 * 2. `USTRUCT(BlueprintType)` + `UPROPERTY(BlueprintReadWrite)` SONT OBLIGATOIRES. La réflexion de
 *    SML (FReflectedObject::FindPropertyByName) filtre sur CPF_BlueprintVisible et refuse d'écrire
 *    dans une propriété CPF_BlueprintReadOnly. Un simple `UPROPERTY()` est donc INVISIBLE pour elle.
 *
 * Enfreindre l'une ou l'autre ne casse pas la compilation et ne produit aucun warning : le champ
 * garde silencieusement sa valeur par défaut, ce qui ressemble trait pour trait à « le joueur n'a
 * rien changé ». En cas de doute : `/hp config`, qui affiche config et runtime côte à côte.
 */

/** Section « Menace » — AHP_ThreatSubsystem. */
USTRUCT(BlueprintType)
struct FHP_ThreatConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float MaxThreat = 100.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float ThreatRiseRate = 100.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float ThreatFallRate = 1.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float WeightBuildings = 0.05f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float WeightPowerMW = 0.05f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float WeightPlaytimeHours = 0.5f;
};

/** Section « Faune » — AHP_FaunaDirector. */
USTRUCT(BlueprintType)
struct FHP_FaunaConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	bool bVanillaSpawnEnabled = true;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float AssaultCooldownSeconds = 90.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 MaxActiveAssaults = 8;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 MaxNestsPerWave = 4;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float AbstractDamagePerCreaturePerSecond = 2.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 MinGamePhaseForAssaults = 1;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float AssaultSpeed = 300.f;
};

/** Section « Nids » — UHP_NestComponent (un par nid). */
USTRUCT(BlueprintType)
struct FHP_NestsConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float StrengthPerSecond = 0.02f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float StrengthPerThreatPerSecond = 0.01f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float AttackThreshold = 50.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 MaxCreaturesPerAssault = 6;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float TerritoryRadius = 15000.f;
};

/** Section « Tourelles » — UHP_TurretComponent (un par tourelle). */
USTRUCT(BlueprintType)
struct FHP_TurretsConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float Damage = 10.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float Range = 3000.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float FireInterval = 0.5f;
};

/** Section « Maintenance » — UHP_RepairAgentComponent (un par poste). */
USTRUCT(BlueprintType)
struct FHP_MaintenanceConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float RepairRadius = 30000.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float RepairInterval = 5.f;
};

/**
 * Section « Performance ».
 *
 * Ces valeurs-là ne changent pas les règles du jeu, elles achètent des images par seconde. Elles
 * sont regroupées à part pour qu'un joueur sur petite machine sache quoi toucher sans avoir à
 * comprendre le reste.
 */
USTRUCT(BlueprintType)
struct FHP_PerformanceConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float FrameBudgetMs = 6.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 SpawnsPerFrame = 5;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float InstantiateDistance = 25000.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float VanillaDistance = 10000.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	float VfxVisibleDistance = 8000.f;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	int32 VfxMaxSimultaneous = 24;
};

/** Miroir de la config entière. Une sous-struct par section de l'écran. */
USTRUCT(BlueprintType)
struct FHP_Config
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_ThreatConfig Threat;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_FaunaConfig Fauna;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_NestsConfig Nests;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_TurretsConfig Turrets;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_MaintenanceConfig Maintenance;

	UPROPERTY(BlueprintReadWrite, Category = "HostilePlanet|Config")
	FHP_PerformanceConfig Performance;
};

/**
 * Le SCHÉMA de la configuration du mod, déclaré entièrement en C++.
 *
 * La doc SML décrit le chemin « asset » (un Blueprint qui hérite de ModConfiguration, rempli à la
 * souris, puis codegen à refaire à chaque modification). On prend l'autre chemin : UModConfiguration
 * est une UCLASS ordinaire, sa RootSection est un UPROPERTY(Instanced) que l'on peut peupler dans le
 * constructeur. Conséquences : le schéma se lit et se diffe comme du code, et ajouter un réglage =
 * éditer ce fichier, sans ouvrir l'éditeur Unreal.
 *
 * SML duplique cette RootSection au démarrage (URootConfigValueHolder::UpdateWrappedValue fait un
 * NewObject avec ce CDO pour template), puis y déverse le contenu de
 * <Satisfactory>/FactoryGame/Configs/HostilePlanet.cfg. Le CDO n'est donc jamais muté : il reste la
 * référence des valeurs par défaut, celles du bouton « Réinitialiser ».
 *
 * Enregistré par UHP_GameInstanceModule. Détails et pièges : docs/plan_config_mod.md.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ModConfiguration : public UModConfiguration
{
	GENERATED_BODY()

public:
	UHP_ModConfiguration(const FObjectInitializer& ObjectInitializer);

	/** L'identifiant de la config : mod reference « HostilePlanet », catégorie vide (une seule config). */
	static FConfigId GetConfigId();

	/**
	 * Lit la config courante dans OutConfig.
	 *
	 * Renvoie false si le ConfigManager n'est pas joignable ou si la config n'est pas encore
	 * enregistrée — dans ce cas OutConfig garde les valeurs par défaut de la struct, donc
	 * l'appelant peut continuer sans rien casser. À ne PAS appeler depuis PostLoadGame : le
	 * ConfigManager est un UGameInstanceSubsystem et le monde n'est pas démarré à ce moment-là.
	 */
	static bool Read(const UObject* WorldContext, FHP_Config& OutConfig);
};
