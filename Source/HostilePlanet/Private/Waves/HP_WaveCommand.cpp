#include "Waves/HP_WaveCommand.h"

#include "Fauna/HP_FaunaDirector.h"

#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_WaveCommand::AHP_WaveCommand()
{
	CommandName = TEXT("wave");
	Usage = FText::FromString(TEXT("/wave spawn [n] [dist_m] | list | kill | nests [n] | debug [on|off]"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_WaveCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("list"))
	{
		for (const FString& Line : Fauna->GetAssaultReport())
		{
			Sender->SendChatMessage(Line, FLinearColor::White);
		}
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("kill"))
	{
		const int32 Killed = Fauna->DisbandAssaults();
		Sender->SendChatMessage(FString::Printf(TEXT("%d assaut(s) dissous."), Killed),
			Killed > 0 ? FLinearColor::Green : FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	// Le seul moyen d'ESSAYER une taille de vague sans recharger la partie : la config n'est relue
	// qu'au BeginPlay (bRequiresWorldReload), et régler ça au jugé demande trois essais.
	if (SubCommand == TEXT("nests") || SubCommand == TEXT("salvo"))
	{
		if (Arguments.Num() >= 2)
		{
			Fauna->MaxNestsPerWave = FMath::Clamp(FCString::Atoi(*Arguments[1]), 1, 16);
		}
		Sender->SendChatMessage(FString::Printf(
			TEXT("Vague : %d nid(s) partent ensemble (plafond de securite : %d assauts simultanes). Derniere vague : %d nid(s), %d mobs."),
			Fauna->MaxNestsPerWave, Fauna->MaxActiveAssaults,
			Fauna->GetLastWaveNestCount(), Fauna->GetLastWaveMobCount()), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("debug"))
	{
		const bool bOn = (Arguments.Num() < 2) ? !Fauna->IsAssaultDebugDrawEnabled()
		                                       : (Arguments[1].ToLower() == TEXT("on"));
		Fauna->SetAssaultDebugDraw(bOn);
		Sender->SendChatMessage(FString::Printf(
			TEXT("Calque des assauts : %s (mat cyan = wave, mat rouge = cible, chemin vert=navmesh/orange=terrain, piquets jaunes = waypoints)."),
			bOn ? TEXT("ON") : TEXT("OFF")), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("spawn"))
	{
		const AFGPlayerController* PlayerController = Sender->GetPlayer();
		if (!PlayerController)
		{
			Sender->SendChatMessage(TEXT("Commande joueur uniquement."), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const int32 Count = (Arguments.Num() >= 2) ? FMath::Clamp(FCString::Atoi(*Arguments[1]), 1, 50) : 4;
		const float DistM = (Arguments.Num() >= 3) ? FMath::Clamp(FCString::Atof(*Arguments[2]), 50.f, 5000.f) : 300.f;

		// Direction aléatoire : un assaut de test doit pouvoir surprendre, comme un vrai.
		const FVector Target = PlayerController->GetPawnLocation();
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const FVector Origin = Target + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * DistM * 100.f;

		const int32 Sent = Fauna->LaunchAssault(NAME_None, Origin, Target, Count);
		if (Sent > 0)
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Assaut de %d parti a %.0f m — ~%.0f s de trajet. /wave list pour suivre."),
				Sent, DistM, DistM * 100.f / FMath::Max(Fauna->AssaultSpeed, 1.f)), FLinearColor::Green);
		}
		else
		{
			Sender->SendChatMessage(TEXT("Assaut refuse : plafond d'assauts atteint."), FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(TEXT("Usage : /wave spawn [n] [dist_m] | list | kill | nests [n] | debug [on|off]"), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}
