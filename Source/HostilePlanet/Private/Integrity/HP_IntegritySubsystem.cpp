#include "Integrity/HP_IntegritySubsystem.h"

#include "Core/HP_ModConfiguration.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Integrity/HP_IntegrityVfxComponent.h"
#include "Debug/HP_DebugHud.h"

#include "Buildables/FGBuildable.h"
#include "FGRecipe.h"
#include "FGSchematic.h"
#include "FGSchematicManager.h"
#include "FGGamePhaseManager.h"
#include "Unlocks/FGUnlock.h"
#include "Unlocks/FGUnlockRecipe.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

AHP_IntegritySubsystem* AHP_IntegritySubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_IntegritySubsystem>();
		}
	}
	return nullptr;
}

FName AHP_IntegritySubsystem::MakeBuildingKey(const AActor* Building)
{
	return IsValid(Building) ? FName(*Building->GetPathName()) : NAME_None;
}

void AHP_IntegritySubsystem::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a deja logue la raison. On garde les valeurs par defaut du C++.
		return;
	}

	VfxVisibleDistance = Config.Performance.VfxVisibleDistance;
	VfxMaxSimultaneous = Config.Performance.VfxMaxSimultaneous;
}

void AHP_IntegritySubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Avant tout le reste : la config du joueur ecrase les valeurs par defaut du code.
	ApplyConfig();

	// Une seule ligne, mais c'est elle qui rend le systeme observable : « 3 batiments abimes »
	// distingue « rien n'est casse » de « la memoire ne retient rien », deux situations qui se
	// ressemblent beaucoup quand on cherche un bug de persistance.
	FHP_DebugHud::RegisterSection(TEXT("integrity"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			Out.Add(FString::Printf(TEXT("batiments abimes %d"), GetDamagedCount()));
		}));
}

void AHP_IntegritySubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FHP_DebugHud::UnregisterSection(TEXT("integrity"));
	Super::EndPlay(EndPlayReason);
}

void AHP_IntegritySubsystem::RestoreInto(UHP_BuildingHealthComponent* Health)
{
	if (!IsValid(Health))
	{
		return;
	}

	const FName Key = MakeBuildingKey(Health->GetOwner());
	if (const FHP_IntegritySaveData* State = Damaged.Find(Key))
	{
		Health->MaxHealth = State->MaxHealth;
		Health->SetIntegrity((State->MaxHealth > 0.f) ? (State->Health / State->MaxHealth) : 0.f);
	}
}

void AHP_IntegritySubsystem::Remember(const UHP_BuildingHealthComponent* Health)
{
	if (!IsValid(Health))
	{
		return;
	}

	AActor* Building = Health->GetOwner();
	const FName Key = MakeBuildingKey(Building);
	if (Key.IsNone())
	{
		return;
	}

	// Intact : il n'a rien a faire dans une table des abimes. C'est la regle qui garde le cout du
	// systeme proportionnel aux DEGATS et non a la taille de l'usine.
	if (Health->GetIntegrity() >= 1.f)
	{
		Damaged.Remove(Key);
		return;
	}

	FHP_IntegritySaveData& State = Damaged.FindOrAdd(Key);
	State.BuildingKey = Key;
	State.Building = Building;
	State.Health = Health->GetHealth();
	State.MaxHealth = Health->GetMaxHealth();
}

void AHP_IntegritySubsystem::Forget(const AActor* Building)
{
	Damaged.Remove(MakeBuildingKey(Building));
}

void AHP_IntegritySubsystem::VfxTick()
{
	if (!UHP_IntegrityVfxComponent::IsEnabledGlobally() || Damaged.Num() == 0)
	{
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* LocalPlayer = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = LocalPlayer ? LocalPlayer->GetPawn() : nullptr;
	if (!Pawn)
	{
		return; // pas de joueur local (serveur dédié) : rien à afficher pour personne
	}

	const FVector Eye = Pawn->GetActorLocation();
	const float MaxDistSq = VfxVisibleDistance * VfxVisibleDistance;

	// On trie les candidats par distance pour que le plafond garde LES PLUS PROCHES — sinon le
	// garde-fou éteindrait au hasard, et la machine devant soi pourrait rester muette.
	struct FCandidate { AActor* Building; float DistSq; float Integrity; };
	TArray<FCandidate> Candidates;
	Candidates.Reserve(Damaged.Num());

	for (const TPair<FName, FHP_IntegritySaveData>& Pair : Damaged)
	{
		AActor* Building = Pair.Value.Building;
		if (!IsValid(Building))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Eye, Building->GetActorLocation());
		const UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building);
		const float Integrity = Health ? Health->GetIntegrity()
			: (Pair.Value.MaxHealth > 0.f ? Pair.Value.Health / Pair.Value.MaxHealth : 1.f);

		if (DistSq > MaxDistSq || Integrity >= 1.f)
		{
			// Hors de portée ou réparé : on éteint SANS créer de composant à ceux qui n'en ont pas.
			if (UHP_IntegrityVfxComponent* Vfx = UHP_IntegrityVfxComponent::Find(Building))
			{
				Vfx->SetEffectActive(false);
			}
			continue;
		}

		Candidates.Add({ Building, DistSq, Integrity });
	}

	Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.DistSq < B.DistSq; });

	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		const bool bWithinBudget = Index < VfxMaxSimultaneous;

		UHP_IntegrityVfxComponent* Vfx = bWithinBudget
			? UHP_IntegrityVfxComponent::FindOrAdd(Candidates[Index].Building)
			: UHP_IntegrityVfxComponent::Find(Candidates[Index].Building);
		if (!Vfx)
		{
			continue;
		}

		Vfx->SetEffectActive(bWithinBudget);
		if (bWithinBudget)
		{
			Vfx->ApplyIntegrity(Candidates[Index].Integrity);
		}
	}
}

AActor* AHP_IntegritySubsystem::FindMostDamagedNear(const FVector& Origin, float Radius,
	UHP_BuildingHealthComponent*& OutHealth, const AActor* Ignore) const
{
	OutHealth = nullptr;

	AActor* Best = nullptr;
	float BestIntegrity = 1.f;
	const float RadiusSq = Radius * Radius;

	for (const TPair<FName, FHP_IntegritySaveData>& Pair : Damaged)
	{
		AActor* Building = Pair.Value.Building;
		if (!IsValid(Building) || Building == Ignore)
		{
			// Acteur non chargé : hors de portée de qui que ce soit, par définition — on ne sait
			// même pas où il est. Il reste dans le registre pour la vue, pas pour la ronde.
			continue;
		}
		if (FVector::DistSquared(Origin, Building->GetActorLocation()) > RadiusSq)
		{
			continue;
		}

		// La vérité vivante d'abord (composant), la mémoire ensuite : un bâtiment chargé peut avoir
		// pris des coups depuis le dernier Remember.
		UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building);
		const float BuildingIntegrity = Health ? Health->GetIntegrity()
			: (Pair.Value.MaxHealth > 0.f ? Pair.Value.Health / Pair.Value.MaxHealth : 1.f);

		if (BuildingIntegrity < BestIntegrity)
		{
			BestIntegrity = BuildingIntegrity;
			Best = Building;
			OutHealth = Health;
		}
	}

	return (BestIntegrity < 1.f) ? Best : nullptr;
}

void AHP_IntegritySubsystem::BuildRecipeTechTiers()
{
	bTechTiersBuilt = true;
	RecipeTechTier.Reset();

	AFGSchematicManager* SchematicManager = AFGSchematicManager::Get(GetWorld());
	if (!SchematicManager)
	{
		return;
	}

	// LE JEU NE SAIT PAS REMONTER D'UNE RECETTE A SON SCHEMATIC. On parcourt donc tous les
	// schematics et on lit leurs deblocages : chaque UFGUnlockRecipe donne les recettes qu'il
	// ouvre, et le schematic donne son palier. Une passe, une fois par partie.
	TArray<TSubclassOf<UFGSchematic>> AllSchematics;
	SchematicManager->GetAllSchematics(AllSchematics);

	for (const TSubclassOf<UFGSchematic>& Schematic : AllSchematics)
	{
		if (!Schematic)
		{
			continue;
		}

		const int32 TechTier = UFGSchematic::GetTechTier(Schematic);

		for (UFGUnlock* Unlock : UFGSchematic::GetUnlocks(Schematic))
		{
			const UFGUnlockRecipe* RecipeUnlock = Cast<UFGUnlockRecipe>(Unlock);
			if (!RecipeUnlock)
			{
				continue;
			}

			for (const TSubclassOf<UFGRecipe>& Recipe : RecipeUnlock->GetRecipesToUnlock())
			{
				if (!Recipe)
				{
					continue;
				}

				// LE PLUS BAS gagne : une recette debloquee par deux schematics est disponible des
				// le premier. Facturer au palier du second ferait payer le joueur pour une
				// progression qu'il n'a pas encore faite.
				int32& Existing = RecipeTechTier.FindOrAdd(Recipe, TechTier);
				Existing = FMath::Min(Existing, TechTier);
			}
		}
	}
}

int32 AHP_IntegritySubsystem::GetRepairCostInKits(const AActor* Building)
{
	if (RepairCostByPhase.Num() == 0)
	{
		return 1;
	}

	const AFGBuildable* Buildable = Cast<AFGBuildable>(Building);
	if (!Buildable)
	{
		return RepairCostByPhase[0];
	}

	if (!bTechTiersBuilt)
	{
		BuildRecipeTechTiers();
	}

	const TSubclassOf<UFGRecipe> Recipe = Buildable->GetBuiltWithRecipe();
	const int32* TechTier = Recipe ? RecipeTechTier.Find(Recipe) : nullptr;
	if (!TechTier)
	{
		// Recette d'aucun schematic connu : batiment d'un autre mod, ou pose par un cheat. On
		// facture le premier palier plutot que de refuser — un batiment irreparable serait pire.
		return RepairCostByPhase[0];
	}

	AFGGamePhaseManager* PhaseManager = AFGGamePhaseManager::Get(GetWorld());
	if (!PhaseManager)
	{
		return RepairCostByPhase[0];
	}

	// Le palier technologique se traduit en PHASE par le jeu lui-meme : c'est lui qui decide quels
	// tiers appartiennent a quelle phase, et il continuera d'avoir raison s'il en ajoute.
	const int32 PhaseIndex = FMath::Clamp(
		static_cast<int32>(PhaseManager->GetGamePhaseForTechTier(*TechTier)),
		0, RepairCostByPhase.Num() - 1);

	return FMath::Max(1, RepairCostByPhase[PhaseIndex]);
}

void AHP_IntegritySubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	SavedDamaged.Reset(Damaged.Num());
	for (const TPair<FName, FHP_IntegritySaveData>& Pair : Damaged)
	{
		SavedDamaged.Add(Pair.Value);
	}
}

void AHP_IntegritySubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	Damaged.Reset();

	for (const FHP_IntegritySaveData& Data : SavedDamaged)
	{
		// LA REFERENCE D'ABORD, LA CLE ENSUITE. Le jeu vient de restaurer les batiments et de
		// rebrancher les pointeurs serialises : `Building` est donc l'information sure, la ou le
		// chemin d'objet repose sur l'hypothese que l'acteur a retrouve le meme nom. Quand la
		// reference est la, on RECALCULE la cle a partir d'elle — ce qui rattrape au passage un
		// eventuel changement de nom.
		FHP_IntegritySaveData Restored = Data;

		if (AActor* Building = Data.Building.Get())
		{
			Restored.BuildingKey = MakeBuildingKey(Building);

			// Le composant est recree ICI et pas au premier coup suivant : un batiment charge et
			// abime doit produire au ralenti des la premiere seconde de la partie, sans attendre
			// qu'une creature vienne le retoucher.
			if (UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Building))
			{
				Health->MaxHealth = Restored.MaxHealth;
				Health->SetIntegrity((Restored.MaxHealth > 0.f) ? (Restored.Health / Restored.MaxHealth) : 0.f);
			}
		}

		if (!Restored.BuildingKey.IsNone())
		{
			Damaged.Add(Restored.BuildingKey, Restored);
		}
		// Sans reference NI cle, l'entree est perdue : le batiment a ete demonte entre-temps, ou la
		// sauvegarde vient d'une version anterieure. On laisse tomber cette entree plutot que de
		// refuser de charger — un batiment qui redevient neuf est un moindre mal.
	}

	SavedDamaged.Reset();
}
