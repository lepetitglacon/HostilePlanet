#include "Chat/HP_ChatDevSubsystem.h"

#include "Chat/HP_ChatInputProcessor.h"

#include "FGPlayerController.h"
#include "FGChatManager.h"
#include "Command/ChatCommandLibrary.h"
#include "Command/ChatCommandInstance.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPChatDev, Log, All);

UHP_ChatDevSubsystem* UHP_ChatDevSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContext->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UHP_ChatDevSubsystem>();
		}
	}
	return nullptr;
}

void UHP_ChatDevSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// On se branche sur chaque PlayerController local qui démarre : c'est là qu'on hooke son
	// delegate "message entré" (pour l'historique) et qu'on enregistre le capteur clavier Slate.
	PCBegunPlayHandle = AFGPlayerController::PlayerControllerBegunPlay.AddUObject(
		this, &UHP_ChatDevSubsystem::OnPlayerControllerBegunPlay);
}

void UHP_ChatDevSubsystem::Deinitialize()
{
	if (PCBegunPlayHandle.IsValid())
	{
		AFGPlayerController::PlayerControllerBegunPlay.Remove(PCBegunPlayHandle);
		PCBegunPlayHandle.Reset();
	}

	if (bProcessorRegistered && InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	bProcessorRegistered = false;

	Super::Deinitialize();
}

void UHP_ChatDevSubsystem::OnPlayerControllerBegunPlay(AFGPlayerController* PC)
{
	if (!PC || !PC->IsLocalController())
	{
		return; // outil client : on ignore les PC distants / serveur dédié
	}

	LocalPC = PC;

	// Historique : on enregistre chaque message que CE joueur envoie, avant traitement.
	PC->ChatMessageEntered.AddUObject(this, &UHP_ChatDevSubsystem::OnChatMessageEntered);

	// Capteur clavier : une seule fois, quand Slate est prêt (garanti ici, on est en jeu client).
	EnsureInputProcessorRegistered();
}

void UHP_ChatDevSubsystem::EnsureInputProcessorRegistered()
{
	if (bProcessorRegistered || !FSlateApplication::IsInitialized())
	{
		return;
	}

	InputProcessor = MakeShared<FHP_ChatInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	bProcessorRegistered = true;

	UE_LOG(LogHPChatDev, Log, TEXT("[HP] Chat dev tool actif (historique Haut/Bas + autocomplétion Tab)."));
}

void UHP_ChatDevSubsystem::OnChatMessageEntered(const FString& Message, bool& bShouldSend)
{
	// On n'annule jamais l'envoi : on ne fait qu'observer pour construire l'historique.
	RecordSentMessage(Message);
}

// ---------------------------------------------------------------------------------------------
// Historique
// ---------------------------------------------------------------------------------------------

void UHP_ChatDevSubsystem::RecordSentMessage(const FString& Message)
{
	const FString Trimmed = Message.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return;
	}

	// Évite d'empiler deux fois la même commande consécutive (comme un shell).
	if (History.Num() > 0 && History.Last().Equals(Trimmed, ESearchCase::CaseSensitive))
	{
		ResetNavigation();
		return;
	}

	History.Add(Trimmed);
	if (History.Num() > MaxHistory)
	{
		History.RemoveAt(0, History.Num() - MaxHistory);
	}
	ResetNavigation();
}

void UHP_ChatDevSubsystem::ClearHistory()
{
	History.Reset();
	ResetNavigation();
}

void UHP_ChatDevSubsystem::ResetNavigation()
{
	NavIndex = INDEX_NONE;
	PendingText.Reset();
}

bool UHP_ChatDevSubsystem::NavigateOlder(const FString& CurrentText, FString& OutText)
{
	if (History.Num() == 0)
	{
		return false;
	}

	if (NavIndex == INDEX_NONE)
	{
		// Premier appui sur Haut : on mémorise ce que le joueur tapait, et on part du plus récent.
		PendingText = CurrentText;
		NavIndex = History.Num() - 1;
	}
	else if (NavIndex > 0)
	{
		--NavIndex;
	}
	// Sinon on est déjà au plus ancien : on y reste.

	OutText = History[NavIndex];
	return true;
}

bool UHP_ChatDevSubsystem::NavigateNewer(const FString& CurrentText, FString& OutText)
{
	if (NavIndex == INDEX_NONE)
	{
		return false; // pas en navigation : Bas ne fait rien
	}

	if (NavIndex < History.Num() - 1)
	{
		++NavIndex;
		OutText = History[NavIndex];
		return true;
	}

	// On était sur le plus récent : un cran de plus = retour au texte en cours de frappe.
	OutText = PendingText;
	ResetNavigation();
	return true;
}

// ---------------------------------------------------------------------------------------------
// Autocomplétion
// ---------------------------------------------------------------------------------------------

namespace
{
	/** Plus long préfixe commun (insensible à la casse) d'une liste de chaînes. */
	FString LongestCommonPrefix(const TArray<FString>& Items)
	{
		if (Items.Num() == 0)
		{
			return FString();
		}
		FString Prefix = Items[0];
		for (int32 i = 1; i < Items.Num(); ++i)
		{
			const FString& S = Items[i];
			int32 j = 0;
			const int32 Max = FMath::Min(Prefix.Len(), S.Len());
			while (j < Max && FChar::ToLower(Prefix[j]) == FChar::ToLower(S[j]))
			{
				++j;
			}
			Prefix = Prefix.Left(j);
			if (Prefix.IsEmpty())
			{
				break;
			}
		}
		return Prefix;
	}
}

bool UHP_ChatDevSubsystem::AutocompleteCommand(const FString& CurrentText, FString& OutCompleted, TArray<FString>& OutCandidates)
{
	if (!CurrentText.StartsWith(TEXT("/")))
	{
		return false;
	}

	// On ne complète que le NOM de commande (avant le premier espace).
	const FString AfterSlash = CurrentText.RightChop(1);
	if (AfterSlash.Contains(TEXT(" ")))
	{
		return false; // déjà en train de taper des arguments : rien à compléter pour l'instant
	}
	const FString Token = AfterSlash; // peut être vide -> liste toutes les commandes

	AChatCommandSubsystem* Commands = AChatCommandSubsystem::Get(LocalPC.Get());
	if (!Commands)
	{
		return false;
	}

	// Rassemble tous les noms + alias qui commencent par le token tapé.
	TArray<FString> Matches;
	for (AChatCommandInstance* Cmd : Commands->GetRegisteredCommands())
	{
		if (!Cmd)
		{
			continue;
		}
		auto Consider = [&](const FString& Name)
		{
			if (!Name.IsEmpty() && Name.StartsWith(Token, ESearchCase::IgnoreCase))
			{
				Matches.AddUnique(Name);
			}
		};
		Consider(Cmd->CommandName);
		for (const FString& Alias : Cmd->Aliases)
		{
			Consider(Alias);
		}
	}

	if (Matches.Num() == 0)
	{
		return false;
	}

	Matches.Sort();

	if (Matches.Num() == 1)
	{
		// Complétion unique : on ajoute un espace pour enchaîner sur les arguments.
		OutCompleted = FString::Printf(TEXT("/%s "), *Matches[0]);
		return true;
	}

	// Plusieurs candidats : on complète jusqu'au plus long préfixe commun et on renvoie la liste.
	OutCompleted = FString::Printf(TEXT("/%s"), *LongestCommonPrefix(Matches));
	OutCandidates = MoveTemp(Matches);
	return true;
}

void UHP_ChatDevSubsystem::PrintLocalChatLine(const FString& Line) const
{
	AFGChatManager* ChatManager = AFGChatManager::Get(LocalPC.Get());
	if (!ChatManager)
	{
		return;
	}

	FChatMessageStruct Msg;
	Msg.MessageText = FText::FromString(Line);
	Msg.MessageType = EFGChatMessageType::CMT_SystemMessage;
	ChatManager->AddChatMessageToReceived(Msg);
}
