#include "Creatures/HP_SpawnCommand.h"

#include "Creatures/HP_CreatureComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "Creature/FGCreature.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AHP_SpawnCommand::AHP_SpawnCommand()
{
	CommandName = TEXT("spawn");
	Usage = FText::FromString(TEXT("/spawn <type> [nombre] - fait apparaitre des creatures autour de toi"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;

	// --- POC cheat : on référence une créature EXISTANTE du jeu (le hog) pour prouver ---
	// --- que le spawn fonctionne. Le chemin vient du Content Browser de l'éditeur     ---
	// --- (clic droit sur l'asset Char_Hog -> "Copy Reference"). Format : /Chemin.NomClasse_C ---
	static ConstructorHelpers::FClassFinder<AFGCreature> HogClass(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"));
	if (HogClass.Succeeded())
	{
		CreatureClasses.Add(TEXT("hog"), HogClass.Class);
		// flyer : même corps que le hog, mais on lui colle le rôle Flyer en code (voir plus bas).
		CreatureClasses.Add(TEXT("flyer"), HogClass.Class);
	}

	// Ta créature custom (Blueprint enfant de Char_Hog, dans le contenu du mod).
	static ConstructorHelpers::FClassFinder<AFGCreature> RunnerClass(
		TEXT("/HostilePlanet/Char_HP_Runner.Char_HP_Runner_C"));
	if (RunnerClass.Succeeded())
	{
		CreatureClasses.Add(TEXT("runner"), RunnerClass.Class);
	}

	// Le scorpion : mesh + squelette modélisés sous Blender (docs/blender_satisfactory_scorpion.py),
	// posés sur un Blueprint enfant de Char_Hog pour hériter de son controller, de son Behavior
	// Tree et de son aggro. Recette complète : docs/recettes/creature-custom.md
	static ConstructorHelpers::FClassFinder<AFGCreature> ScorpionClass(
		TEXT("/HostilePlanet/Creatures/Scorpion/Char_HP_Scorpion.Char_HP_Scorpion_C"));
	if (ScorpionClass.Succeeded())
	{
		CreatureClasses.Add(TEXT("scorpion"), ScorpionClass.Class);
	}
}

EExecutionStatus AHP_SpawnCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// 1) Résoudre le type demandé
	const FString RequestedType = Arguments[0];
	TSubclassOf<AFGCreature>* FoundClass = CreatureClasses.Find(RequestedType);
	if (!FoundClass || !FoundClass->Get())
	{
		FString Available;
		for (const TPair<FString, TSubclassOf<AFGCreature>>& Pair : CreatureClasses)
		{
			Available += Pair.Key + TEXT(" ");
		}
		Sender->SendChatMessage(
			FString::Printf(TEXT("Type inconnu '%s'. Disponibles : %s"), *RequestedType, *Available),
			FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	// 2) Nombre (optionnel), borné
	int32 Count = 1;
	if (Arguments.Num() >= 2)
	{
		Count = FMath::Clamp(FCString::Atoi(*Arguments[1]), 1, MaxSpawnCount);
	}

	// 3) Origine = position du joueur
	const FVector Origin = PlayerController->GetPawnLocation();

	UWorld* World = GetWorld();
	if (!World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// 4) Spawn en cercle autour du joueur
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	int32 SpawnedCount = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		const float Angle = (2.f * PI * i) / FMath::Max(1, Count);
		const FVector Offset(FMath::Cos(Angle) * SpawnRadius, FMath::Sin(Angle) * SpawnRadius, 200.f);

		AFGCreature* Creature = World->SpawnActor<AFGCreature>(FoundClass->Get(), Origin + Offset, FRotator::ZeroRotator, SpawnParams);
		if (Creature)
		{
			// On attache la logique custom (composant C++) EN CODE, avec le bon rôle
			// selon le type demandé -> pas besoin de l'éditeur.
			EHPCreatureRole CreatureRole = EHPCreatureRole::None;
			if (RequestedType == TEXT("runner"))
			{
				CreatureRole = EHPCreatureRole::Runner;
			}
			else if (RequestedType == TEXT("flyer"))
			{
				CreatureRole = EHPCreatureRole::Flyer;
			}

			if (CreatureRole != EHPCreatureRole::None)
			{
				UHP_CreatureComponent* Brain = NewObject<UHP_CreatureComponent>(Creature);
				Brain->Role = CreatureRole;
				Brain->RegisterComponent();
			}
			++SpawnedCount;
		}
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("%d '%s' apparu(s)."), SpawnedCount, *RequestedType),
		FLinearColor::Green);

	return SpawnedCount > 0 ? EExecutionStatus::COMPLETED : EExecutionStatus::UNCOMPLETED;
}
