#include "Siege/HP_SiegeCommand.h"

#include "Siege/HP_SiegeSubsystem.h"
#include "Creatures/HP_Creature.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_SiegeCommand::AHP_SiegeCommand()
{
	CommandName = TEXT("siege");
	Usage = FText::FromString(TEXT("/siege [n] | stop | circle [on|off] | debug | persist [on|off] | restore [on|off]"));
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

	// /siege stop -> coupe les vagues.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
	{
		Siege->StopSiege();
		Sender->SendChatMessage(TEXT("Siege arrete."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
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

	// /siege restore [on|off] -> ré-attache des composants aux creatures d'une sauvegarde.
	// ⚠️ Lu pendant PostLoadGame : n'agit qu'au PROCHAIN chargement de partie.
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("restore"), ESearchCase::IgnoreCase))
	{
		bool bEnable = !Siege->bRestoreCreaturesOnLoad;
		if (Arguments.Num() >= 2)
		{
			bEnable = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
		}

		Siege->bRestoreCreaturesOnLoad = bEnable;
		Sender->SendChatMessage(
			FString::Printf(TEXT("Restauration des creatures au chargement : %s."), bEnable ? TEXT("ON") : TEXT("OFF")),
			bEnable ? FLinearColor::Yellow : FLinearColor::Green);
		Sender->SendChatMessage(
			TEXT("  Lu au chargement : sauvegarde puis recharge la partie pour que ca prenne effet."),
			FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	// /siege [n] -> n creatures par vague (defaut 3), borne.
	int32 CountPerWave = 3;
	if (Arguments.Num() >= 1)
	{
		CountPerWave = FMath::Clamp(FCString::Atoi(*Arguments[0]), 1, MaxSpawnCount);
	}

	const FVector Origin = PlayerController->GetPawnLocation();
	Siege->StartSiege(Origin, CountPerWave);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Siege lance : %d creature(s) toutes les %.0f s. '/siege stop' pour arreter."),
			CountPerWave, Siege->SpawnInterval),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}
