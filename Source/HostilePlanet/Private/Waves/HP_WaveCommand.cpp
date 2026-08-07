#include "Waves/HP_WaveCommand.h"

#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"
#include "Waves/HP_Wave.h"
#include "Waves/HP_WaveSubsystem.h"

#include "Command/CommandSender.h"
#include "FGPlayerController.h"

#include "Engine/World.h"

AHP_WaveCommand::AHP_WaveCommand()
{
	CommandName = TEXT("wave");
	Usage = FText::FromString(TEXT("/wave spawn [n] [nest|<metres>] | list | speed [cm/s] | standoff [m] | kill | diag | debug [on|off]"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_WaveCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("spawn")) return HandleSpawn(Sender, Arguments);
	if (SubCommand == TEXT("list"))  return HandleList(Sender);
	if (SubCommand == TEXT("speed")) return HandleSpeed(Sender, Arguments);
	if (SubCommand == TEXT("kill"))  return HandleKill(Sender);
	if (SubCommand == TEXT("diag"))  return HandleDiag(Sender);
	if (SubCommand == TEXT("debug")) return HandleDebug(Sender, Arguments);
	if (SubCommand == TEXT("standoff")) return HandleStandoff(Sender, Arguments);

	Sender->SendChatMessage(TEXT("Usage : /wave spawn [n] [nest|<metres>] | list | speed [cm/s] | standoff [m] | kill | diag | debug [on|off]"), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_WaveCommand::HandleSpawn(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const int32 Count = (Arguments.Num() >= 2)
		? FMath::Max(1, FCString::Atoi(*Arguments[1]))
		: DefaultCount;

	const FVector PlayerLocation = PlayerController->GetPawnLocation();

	// Le nid le plus proche sert de DIRECTION (la vague vient de quelque part de plausible), pas
	// forcément de distance — voir juste en dessous.
	const UHP_NestComponent* Nest = UHP_NestComponent::FindNearest(PlayerLocation);
	const FName NestKey = Nest ? AHP_NestDirector::MakeNestKey(Nest->GetOwner()) : FName(TEXT("cheat"));

	// Troisieme argument : « nest » = depuis le vrai nid, si loin soit-il ; un nombre = distance en
	// metres ; rien = TestSpawnDistance.
	//
	// LA DISTANCE EST FIXE PAR DÉFAUT, ET C'EST LE POINT. Partir systematiquement du nid le plus
	// proche rendait le cheat imprevisible : selon l'endroit, le nid est a 200 m ou a 6 km, donc le
	// trajet dure 60 s ou 33 min, sans que rien ne l'annonce. Un cheat de test doit donner le meme
	// resultat a chaque fois, sinon on ne sait pas si c'est le systeme ou le terrain qui a change.
	bool bFromRealNest = false;
	float DistanceCm = TestSpawnDistance;
	if (Arguments.Num() >= 3)
	{
		const FString Third = Arguments[2].ToLower();
		if (Third == TEXT("nest"))
		{
			bFromRealNest = true;
		}
		else if (const float Meters = FCString::Atof(*Arguments[2]); Meters > 0.f)
		{
			DistanceCm = Meters * 100.f;
		}
	}

	// Direction : du nid vers le joueur si on en a un, sinon droit derriere le joueur.
	FVector Away = Nest ? (Nest->GetNestLocation() - PlayerLocation).GetSafeNormal2D() : FVector::ZeroVector;
	if (Away.IsNearlyZero())
	{
		Away = -PlayerController->GetControlRotation().Vector().GetSafeNormal2D();
	}
	if (Away.IsNearlyZero())
	{
		Away = FVector(1.f, 0.f, 0.f);
	}

	FVector Origin;
	if (bFromRealNest && Nest)
	{
		Origin = Nest->GetNestLocation();
	}
	else
	{
		Origin = PlayerLocation + Away * DistanceCm;
		Origin.Z = PlayerLocation.Z;
	}

	// Garde-fou : sous MaterializeDistance, la vague se materialiserait au tour de timer suivant et
	// on ne verrait JAMAIS le voyage — c'est-a-dire precisement ce qu'on cherche a observer.
	const float Requested = FVector::Dist2D(Origin, PlayerLocation);
	if (Requested <= Waves->MaterializeDistance)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Origine a %.0f m, sous la distance de materialisation (%.0f m) : la vague apparaitrait tout de suite. Eloigne-la."),
				Requested / 100.f, Waves->MaterializeDistance / 100.f),
			FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const AHP_Wave* Wave = Waves->LaunchWaveFrom(Origin, NestKey, PlayerLocation, Count);
	if (!Wave)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Vague refusee (plafond de %d vagues actives ?)."), Waves->MaxActiveWaves),
			FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const float Distance = Wave->GetRemainingDistance();
	const float TravelSeconds = Distance / FMath::Max(Waves->WaveSpeed, 1.f);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Vague de %d creatures : part de %.0f m (%s), arrivee dans ~%.0f s a %.0f cm/s."),
			Count, Distance / 100.f,
			bFromRealNest ? TEXT("vrai nid") : (Nest ? TEXT("direction du nid le plus proche") : TEXT("derriere toi, aucun nid connu")),
			TravelSeconds, Waves->WaveSpeed),
		FLinearColor::Green);

	// Sans ce rappel, on attend trois minutes en croyant que le systeme est casse.
	if (TravelSeconds > 90.f)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("  -> long. /wave speed %.0f pour arriver en ~20 s, ou /wave spawn %d 200 pour partir de 200 m."),
				FMath::CeilToFloat(Distance / 20.f), Count),
			FLinearColor::Yellow);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleList(UCommandSender* Sender)
{
	const AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const TArray<FString> Report = Waves->GetWaveReport();
	if (Report.Num() == 0)
	{
		Sender->SendChatMessage(TEXT("Aucune vague active."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("%d vague(s) active(s), vitesse %.0f cm/s :"), Report.Num(), Waves->WaveSpeed),
		FLinearColor::Green);

	for (const FString& Line : Report)
	{
		Sender->SendChatMessage(Line, FLinearColor::White);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleSpeed(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Vitesse des vagues : %.0f cm/s (~%.1f km/h)."),
				Waves->WaveSpeed, Waves->WaveSpeed * 0.036f),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const float NewSpeed = FMath::Max(1.f, FCString::Atof(*Arguments[1]));
	Waves->WaveSpeed = NewSpeed;

	// La vitesse s'applique aux vagues DÉJÀ EN ROUTE : c'est le point du réglage à chaud. Sinon il
	// faudrait relancer une vague après chaque essai, et le curseur ne se réglerait jamais.
	Sender->SendChatMessage(
		FString::Printf(TEXT("Vitesse des vagues : %.0f cm/s (~%.1f km/h), appliquee aux vagues en cours."),
			NewSpeed, NewSpeed * 0.036f),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleStandoff(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Approche finale : les creatures apparaissent a %.0f m de la cible."),
				Waves->MaterializeStandoff / 100.f),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const float Meters = FMath::Max(0.f, FCString::Atof(*Arguments[1]));
	Waves->MaterializeStandoff = Meters * 100.f;

	Sender->SendChatMessage(
		FString::Printf(TEXT("Approche finale : %.0f m. Plus grand = on les voit venir de plus loin, mais elles ont plus le temps de se perdre."),
			Meters),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleDebug(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Sans argument : bascule. Même convention que `/nest debug show`.
	const bool bEnable = (Arguments.Num() < 2)
		? !Waves->IsWaveDebugDrawEnabled()
		: (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));

	Waves->SetWaveDebugDraw(bEnable);

	if (bEnable)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Calque vagues ON. Mat de %.0f m = la vague (bleu en route, rouge assaut a distance, orange sur place)."),
				Waves->DebugMastHeight / 100.f),
			FLinearColor::Green);
		Sender->SendChatMessage(
			FString::Printf(TEXT("  Vert : la cible, son rayon d'arrivee (%.0f m) et le contour du chunk vise. C'est LA que la vague se materialise."),
				Waves->ArrivalRadius / 100.f),
			FLinearColor::Green);
		Sender->SendChatMessage(
			FString::Printf(TEXT("  Gris (%.0f m) : interception, seuil secondaire — ne declenche que si tu es plus pres de la vague que sa cible."),
				Waves->MaterializeDistance / 100.f),
			FLinearColor(0.6f, 0.6f, 0.6f));
	}
	else
	{
		Sender->SendChatMessage(TEXT("Calque vagues OFF."), FLinearColor::Green);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleDiag(UCommandSender* Sender)
{
	const AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		// Le seul cas que le diagnostic ne peut pas rapporter lui-même.
		Sender->SendChatMessage(TEXT("Subsystem des vagues INTROUVABLE : il n'est pas enregistre dans le GameWorldModule."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(TEXT("--- diagnostic vagues ---"), FLinearColor::Green);
	for (const FString& Line : Waves->GetDiagnostics())
	{
		// Les lignes qui portent une cause probable sont marquees « <-- CAUSE » par le subsystem.
		const bool bIsCause = Line.Contains(TEXT("CAUSE"));
		Sender->SendChatMessage(Line, bIsCause ? FLinearColor::Red : FLinearColor::White);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_WaveCommand::HandleKill(UCommandSender* Sender)
{
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		Sender->SendChatMessage(TEXT("Subsystem des vagues introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Ne tue QUE le suivi des vagues, pas les créatures déjà matérialisées : celles-ci appartiennent
	// au siège une fois nées, et c'est `/siege stop` qui les concerne. Le dire ici évite de croire
	// à un cheat cassé en voyant des hogs continuer leur route.
	const int32 Killed = Waves->KillAllWaves();
	Sender->SendChatMessage(
		FString::Printf(TEXT("%d vague(s) terminee(s). Les creatures deja apparues continuent (voir /siege)."), Killed),
		Killed > 0 ? FLinearColor::Green : FLinearColor::Yellow);

	return EExecutionStatus::COMPLETED;
}
