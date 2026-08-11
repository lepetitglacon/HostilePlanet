#include "Katana/HP_KatanaCommand.h"

#include "Katana/HP_Katana.h"
#include "Katana/HP_SlashWave.h"
#include "Command/CommandSender.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Animation/AnimMontage.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** Candidats pour les montages 1P des coups (/katana anim [first] <i>). Choisis en jeu :
	 *  les noms d'assets ne disent pas dans quel sens part le coup. Uniquement des montages
	 *  du dossier FirstPerson : ceux du dossier de l'ARME animent le squelette du Basher,
	 *  pas les bras (testé — le katana « se remet en place sans bouger »). */
	static const TCHAR* GSwingCandidates[] = {
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/StunSpearAttack_Right_02_Montage.StunSpearAttack_Right_02_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/StunSpearAttack_Montage.StunSpearAttack_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_01_Montage.ShockShankAttack_01_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_02_Montage.ShockShankAttack_02_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_03_Montage.ShockShankAttack_03_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ShockShankAttack_04_Montage.ShockShankAttack_04_Montage"),
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/StunSpearStinger_01_Montage.StunSpearStinger_01_Montage"),
	};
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
		"/katana anim [0..6] - epingle une animation d'attaque (teste en jeu)\n"
		"/katana cd [secondes] - lit/regle le cooldown fixe entre deux coups\n"
		"/katana zone [distance] [demi_largeur] - lit/regle la zone de slash (cm)\n"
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
		// La vitesse du joueur (projetée sur la visée) s'ajoute — sinon en sprint on
		// rattrape sa propre salve.
		const FRotator AimRotation = PlayerController->GetControlRotation();
		const FVector SpawnLocation = Pawn->GetActorLocation() + FVector(0.f, 0.f, 50.f) + AimRotation.Vector() * 100.f;
		Speed += FMath::Max(0.f, FVector::DotProduct(Pawn->GetVelocity(), AimRotation.Vector()));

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

	if (Arguments[0].Equals(TEXT("anim"), ESearchCase::IgnoreCase))
	{
		if (!Katana)
		{
			Sender->SendChatMessage(TEXT("Aucun katana en main."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		constexpr int32 CandidateCount = UE_ARRAY_COUNT(GSwingCandidates);
		if (Arguments.Num() < 2)
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("/katana anim <0..%d> : epingle UNE animation (0=Right_02, 1=coup A, 2-5=ShockShank 01-04, 6=stinger). Reequiper restaure le pool aleatoire."),
				CandidateCount - 1), FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}
		const int32 Index = FCString::Atoi(*Arguments[1]);
		if (Index < 0 || Index >= CandidateCount)
		{
			Sender->SendChatMessage(FString::Printf(TEXT("Index hors bornes (0..%d)."), CandidateCount - 1), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
		UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr, GSwingCandidates[Index]);
		if (!Montage)
		{
			Sender->SendChatMessage(FString::Printf(TEXT("Montage %d introuvable en jeu."), Index), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		Katana->SetFirstSwingMontage1P(Montage);
		Sender->SendChatMessage(
			FString::Printf(TEXT("Attaque epinglee -> [%d] %s. Dis a Claude lesquelles garder dans le pool."),
				Index, *Montage->GetName()),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[0].Equals(TEXT("zone"), ESearchCase::IgnoreCase))
	{
		if (!Katana)
		{
			Sender->SendChatMessage(TEXT("Aucun katana en main."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		// mAttackDistance / mAttackSweepRadius sont publics sur la base : le sweep du
		// prochain coup les lit tels quels.
		if (Arguments.Num() >= 2) { Katana->mAttackDistance = FMath::Clamp(FCString::Atof(*Arguments[1]), 100.f, 2000.f); }
		if (Arguments.Num() >= 3) { Katana->mAttackSweepRadius = FMath::Clamp(FCString::Atof(*Arguments[2]), 10.f, 1000.f); }
		Sender->SendChatMessage(
			FString::Printf(TEXT("Zone de slash : %.0f cm devant, %.0f cm de demi-largeur. A figer dans AHP_Katana une fois calee."),
				Katana->mAttackDistance, Katana->mAttackSweepRadius),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[0].Equals(TEXT("cd"), ESearchCase::IgnoreCase))
	{
		if (!Katana)
		{
			Sender->SendChatMessage(TEXT("Aucun katana en main."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		if (Arguments.Num() >= 2)
		{
			Katana->AttackCooldown = FMath::Clamp(FCString::Atof(*Arguments[1]), 0.05f, 10.f);
		}
		Sender->SendChatMessage(
			FString::Printf(TEXT("Cooldown d'attaque : %.2f s. A figer dans AHP_Katana une fois cale."), Katana->AttackCooldown),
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
