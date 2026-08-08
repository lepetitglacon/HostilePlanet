#include "Narrative/HP_VoiceSubsystem.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"

#include "FGHUD.h"
#include "UI/FGGameUI.h"
#include "Narrative/FGMessage.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPVoice, Log, All);

AHP_VoiceSubsystem::AHP_VoiceSubsystem()
{
	PrimaryActorTick.bCanEverTick = false;

	// La popup est une affaire locale : on veut ce subsystem des deux cotes, jamais replique.
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnLocal;
}

void AHP_VoiceSubsystem::BeginPlay()
{
	Super::BeginPlay();

	if (IntroLineId.IsEmpty() || IntroDelay < 0.f)
	{
		return;
	}

	// Au BeginPlay du monde, le joueur n'a pas encore de HUD : rien a quoi parler. On guette.
	GetWorldTimerManager().SetTimer(
		PollHandle, this, &AHP_VoiceSubsystem::PollForGameUI, FMath::Max(0.1f, UIPollInterval), true);
}

void AHP_VoiceSubsystem::PollForGameUI()
{
	if (!GetGameUI(GetWorld()))
	{
		return; // encore l'ecran de chargement
	}

	GetWorldTimerManager().ClearTimer(PollHandle);

	// Le delai part de l'apparition de l'UI, pas du chargement : sinon les 5 s tombent pendant
	// l'ecran de chargement sur une grosse sauvegarde, et le joueur ne voit rien.
	FTimerDelegate Intro;
	Intro.BindLambda([World = GetWorld(), LineId = IntroLineId]()
	{
		if (!AHP_VoiceSubsystem::PlayLine(World, LineId))
		{
			UE_LOG(LogHPVoice, Warning, TEXT("Intro '%s' non jouee."), *LineId);
		}
	});

	GetWorldTimerManager().SetTimer(IntroHandle, Intro, FMath::Max(0.01f, IntroDelay), false);
}

UFGGameUI* AHP_VoiceSubsystem::GetGameUI(UWorld* World)
{
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	AFGHUD* Hud = PlayerController ? Cast<AFGHUD>(PlayerController->GetHUD()) : nullptr;

	return Hud ? Hud->GetGameUI() : nullptr;
}

bool AHP_VoiceSubsystem::PlayLine(UWorld* World, const FString& LineId)
{
	UFGGameUI* GameUI = GetGameUI(World);
	if (!GameUI)
	{
		UE_LOG(LogHPVoice, Warning, TEXT("Pas de GameUI : le joueur n'est pas encore en jeu."));
		return false;
	}

	// Chargement par chemin, pas via ConstructorHelpers : on est hors constructeur, et un
	// FObjectFinder ici compile mais plante au chargement.
	const FString AssetName = FString::Printf(TEXT("MSG_HostilePlanet_ADO_%s"), *LineId);
	const FString AssetPath = FString::Printf(TEXT("/HostilePlanet/Narrative/%s.%s"), *AssetName, *AssetName);

	UFGMessage* Message = LoadObject<UFGMessage>(nullptr, *AssetPath);
	if (!Message)
	{
		UE_LOG(LogHPVoice, Warning, TEXT("Data asset introuvable : %s"), *AssetPath);
		return false;
	}

	GameUI->AddPendingMessages({ Message });

	UE_LOG(LogHPVoice, Log, TEXT("ADO parle : %s"), *AssetName);
	return true;
}
