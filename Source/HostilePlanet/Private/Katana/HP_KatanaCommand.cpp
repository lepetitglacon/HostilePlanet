#include "Katana/HP_KatanaCommand.h"

#include "Katana/HP_SlashWave.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

AHP_KatanaCommand::AHP_KatanaCommand()
{
	CommandName = TEXT("katana");
	Usage = FText::FromString(TEXT("/katana wave [portee_cm] [vitesse] [degats] [demi_largeur] - tire une onde de coupe"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_KatanaCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (!Arguments[0].Equals(TEXT("wave"), ESearchCase::IgnoreCase))
	{
		Sender->SendChatMessage(Usage.ToString(), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	APawn* Pawn = PlayerController->GetPawn();
	UWorld* World = GetWorld();
	if (!Pawn || !World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// Paramètres optionnels, dans l'ordre : portée, vitesse, dégâts, demi-largeur.
	// Bornés large : c'est un cheat de dev, pas une arme équilibrée.
	float Range = 1000.f;
	float Speed = 2500.f;
	float Damage = 9.f;
	float HalfWidth = 150.f;
	if (Arguments.Num() >= 2) { Range = FMath::Clamp(FCString::Atof(*Arguments[1]), 100.f, 20000.f); }
	if (Arguments.Num() >= 3) { Speed = FMath::Clamp(FCString::Atof(*Arguments[2]), 100.f, 20000.f); }
	if (Arguments.Num() >= 4) { Damage = FMath::Clamp(FCString::Atof(*Arguments[3]), 1.f, 10000.f); }
	if (Arguments.Num() >= 5) { HalfWidth = FMath::Clamp(FCString::Atof(*Arguments[4]), 10.f, 2000.f); }

	// Départ : poitrine du joueur, un pas devant, orientée là où regarde la caméra
	// (pitch compris : on peut faucher vers le bas depuis une fondation).
	const FRotator AimRotation = PlayerController->GetControlRotation();
	const FVector SpawnLocation = Pawn->GetActorLocation() + FVector(0.f, 0.f, 50.f) + AimRotation.Vector() * 100.f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AHP_SlashWave* Wave = World->SpawnActor<AHP_SlashWave>(AHP_SlashWave::StaticClass(), SpawnLocation, AimRotation, SpawnParams);
	if (!Wave)
	{
		return EExecutionStatus::UNCOMPLETED;
	}
	Wave->Init(PlayerController, Range, Speed, Damage, HalfWidth);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Onde de coupe : %.0f cm de portee, %.0f cm/s, %.0f degats, %.0f cm de demi-largeur. Bilan dans le log (LogHPKatana)."),
			Range, Speed, Damage, HalfWidth),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}
