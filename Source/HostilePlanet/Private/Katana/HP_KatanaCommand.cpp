#include "Katana/HP_KatanaCommand.h"

#include "Katana/HP_Katana.h"
#include "Katana/HP_SlashWave.h"
#include "Command/CommandSender.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** Retrouve le katana actuellement équipé par le joueur (ou nullptr). */
	AHP_Katana* FindEquippedKatana(AFGCharacterPlayer* Player)
	{
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			if (AHP_Katana* Katana = Cast<AHP_Katana>(Equipment))
			{
				return Katana;
			}
		}
		return nullptr;
	}
}

AHP_KatanaCommand::AHP_KatanaCommand()
{
	CommandName = TEXT("katana");
	Usage = FText::FromString(TEXT(
		"/katana wave [portee] [vitesse] [degats] [demi_largeur] - tire une onde de coupe\n"
		"/katana salve [on|off] - le coup de l'arme equipee lance (ou non) une onde\n"
		"/katana grip - lit le calage du mesh ; grip offset X Y Z | grip rot P Y R le regle"));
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

	APawn* Pawn = PlayerController->GetPawn();
	UWorld* World = GetWorld();
	if (!Pawn || !World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// ---------- /katana wave : l'onde nue, sans posséder l'arme ----------
	if (Arguments[0].Equals(TEXT("wave"), ESearchCase::IgnoreCase))
	{
		// Paramètres optionnels, bornés large : c'est un cheat de dev, pas une arme équilibrée.
		float Range = 1000.f;
		float Speed = 2500.f;
		float Damage = 9.f;
		float HalfWidth = 150.f;
		if (Arguments.Num() >= 2) { Range = FMath::Clamp(FCString::Atof(*Arguments[1]), 100.f, 20000.f); }
		if (Arguments.Num() >= 3) { Speed = FMath::Clamp(FCString::Atof(*Arguments[2]), 100.f, 20000.f); }
		if (Arguments.Num() >= 4) { Damage = FMath::Clamp(FCString::Atof(*Arguments[3]), 1.f, 10000.f); }
		if (Arguments.Num() >= 5) { HalfWidth = FMath::Clamp(FCString::Atof(*Arguments[4]), 10.f, 2000.f); }

		// Départ : poitrine du joueur, un pas devant, orientée là où regarde la caméra.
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

	// ---------- les sous-commandes suivantes agissent sur le katana EQUIPE ----------
	AFGCharacterPlayer* Character = Cast<AFGCharacterPlayer>(Pawn);
	AHP_Katana* Katana = Character ? FindEquippedKatana(Character) : nullptr;

	if (Arguments[0].Equals(TEXT("salve"), ESearchCase::IgnoreCase))
	{
		if (!Katana)
		{
			Sender->SendChatMessage(TEXT("Aucun katana en main. Fabrique-le a l'atelier d'equipement et equipe-le."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		if (Arguments.Num() >= 2)
		{
			Katana->bLaunchWave = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
		}
		else
		{
			Katana->bLaunchWave = !Katana->bLaunchWave; // sans argument : bascule
		}
		Sender->SendChatMessage(
			FString::Printf(TEXT("Salve sur le coup : %s (portee %.0f, degats %.0f, demi-largeur %.0f)."),
				Katana->bLaunchWave ? TEXT("ON") : TEXT("OFF"),
				Katana->WaveRange, Katana->WaveDamage, Katana->WaveHalfWidth),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[0].Equals(TEXT("grip"), ESearchCase::IgnoreCase))
	{
		if (!Katana)
		{
			Sender->SendChatMessage(TEXT("Aucun katana en main. Fabrique-le a l'atelier d'equipement et equipe-le."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		// /katana grip offset X Y Z  |  /katana grip rot P Y R  |  /katana grip (lecture)
		if (Arguments.Num() >= 5 && Arguments[1].Equals(TEXT("offset"), ESearchCase::IgnoreCase))
		{
			Katana->SetGripOffset(FVector(FCString::Atof(*Arguments[2]), FCString::Atof(*Arguments[3]), FCString::Atof(*Arguments[4])));
		}
		else if (Arguments.Num() >= 5 && Arguments[1].Equals(TEXT("rot"), ESearchCase::IgnoreCase))
		{
			Katana->SetGripRotation(FRotator(FCString::Atof(*Arguments[2]), FCString::Atof(*Arguments[3]), FCString::Atof(*Arguments[4])));
		}
		else if (Arguments.Num() >= 2)
		{
			Sender->SendChatMessage(TEXT("Usage : /katana grip | grip offset X Y Z (cm) | grip rot P Y R (degres)"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
		const FVector Offset = Katana->GetGripOffset();
		const FRotator Rotation = Katana->GetGripRotation();
		Sender->SendChatMessage(
			FString::Printf(TEXT("Grip : offset (%.1f, %.1f, %.1f) cm, rot (P %.1f, Y %.1f, R %.1f) deg. A figer dans AHP_Katana une fois cale."),
				Offset.X, Offset.Y, Offset.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(Usage.ToString(), FLinearColor::Red);
	return EExecutionStatus::BAD_ARGUMENTS;
}
