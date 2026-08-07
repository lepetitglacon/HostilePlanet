#include "Siege/HP_SiegeCommand.h"

#include "Siege/HP_SiegeSubsystem.h"
#include "Creatures/HP_Creature.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_SiegeCommand::AHP_SiegeCommand()
{
	CommandName = TEXT("siege");
	Usage = FText::FromString(TEXT("/siege [n] | circle [on|off] | debug | persist [on|off]"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_SiegeCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AHP_SiegeSubsystem* Siege = AHP_SiegeSubsystem::Get(this);
	if (!Siege)
	{
		Sender->SendChatMessage(TEXT("Siege subsystem introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /siege debug -> pourquoi la charge native part-elle (ou pas) ?
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("debug"), ESearchCase::IgnoreCase))
	{
		for (const FString& Line : Siege->GetDebugReport())
		{
			Sender->SendChatMessage(Line, FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// /siege circle [on|off] -> chorégraphie "tourne autour puis charge" (sans argument : bascule).
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("circle"), ESearchCase::IgnoreCase))
	{
		bool bEnable = !Siege->IsCirclingEnabled();
		if (Arguments.Num() >= 2)
		{
			bEnable = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
		}

		Siege->SetCirclingEnabled(bEnable);
		Sender->SendChatMessage(
			FString::Printf(TEXT("Cercle+charge : %s."), bEnable ? TEXT("ON") : TEXT("OFF")),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// /siege persist [on|off] -> RALLUME le mecanisme de persistance des creatures, eteint par
	// defaut depuis le crash du 2026-08-07. C'est un cheat de BISECTION : si le jeu plante apres
	// l'avoir allume, la cause est `AHP_Creature::EnsurePersistent`, pas la boucle de siege.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("persist"), ESearchCase::IgnoreCase))
	{
		bool bEnable = !AHP_Creature::IsPersistenceEnabled();
		if (Arguments.Num() >= 2)
		{
			bEnable = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
		}

		AHP_Creature::SetPersistenceEnabled(bEnable);
		Sender->SendChatMessage(
			FString::Printf(TEXT("Persistance des creatures : %s."), bEnable ? TEXT("ON") : TEXT("OFF")),
			bEnable ? FLinearColor::Yellow : FLinearColor::Green);
		if (bEnable)
		{
			Sender->SendChatMessage(
				TEXT("  Suspect n1 du crash du 07/08 : SetIsPersistent + ClearKillOrphanTimer, dont on ignore ce qu'ils font vraiment."),
				FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// /siege [n] -> le raccourci de l'etape 7 : UN assaut demande au director, parti du nid le
	// plus proche (ou de 300 m si aucun nid n'est charge), droit sur le joueur. Le siege ne fait
	// plus naitre personne — un seul chemin de spawn pour tout le mod.
	int32 Count = 3;
	if (Arguments.Num() >= 1)
	{
		Count = FMath::Clamp(FCString::Atoi(*Arguments[0]), 1, MaxSpawnCount);
	}

	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const FVector Target = PlayerController->GetPawnLocation();
	FName NestKey = NAME_None;
	FVector Origin = Target + FVector(30000.f, 0.f, 0.f);
	if (UHP_NestComponent* Nest = UHP_NestComponent::FindNearest(Target))
	{
		NestKey = AHP_NestDirector::MakeNestKey(Nest->GetOwner());
		Origin = Nest->GetNestLocation();
	}

	const int32 Sent = Fauna->LaunchAssault(NestKey, Origin, Target, Count);
	if (Sent > 0)
	{
		Sender->SendChatMessage(FString::Printf(
			TEXT("Assaut de %d parti (%.0f m). /wave list pour le suivre, /hud on pour l'alerte."),
			Sent, FVector::Dist(Origin, Target) / 100.f), FLinearColor::Green);
	}
	else
	{
		Sender->SendChatMessage(TEXT("Assaut refuse : plafond d'assauts atteint."), FLinearColor::Yellow);
	}
	return EExecutionStatus::COMPLETED;
}
