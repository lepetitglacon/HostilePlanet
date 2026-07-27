#include "HP_SpawnCommand.h"

#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "Creature/FGCreature.h"
#include "Engine/World.h"

AHP_SpawnCommand::AHP_SpawnCommand()
{
	CommandName = TEXT("spawn");
	Usage = FText::FromString(TEXT("/spawn <type> [nombre] - fait apparaitre des creatures autour de toi"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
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
			++SpawnedCount;
		}
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("%d '%s' apparu(s)."), SpawnedCount, *RequestedType),
		FLinearColor::Green);

	return SpawnedCount > 0 ? EExecutionStatus::COMPLETED : EExecutionStatus::UNCOMPLETED;
}
