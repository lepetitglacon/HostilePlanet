#include "Chat/HP_ChatDevSubsystem.h"

#include "Chat/HP_ChatInputProcessor.h"
#include "Chat/HP_CommandPopup.h"

#include "FGPlayerController.h"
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

	FHP_CommandPopup::Hide();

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
// Popup d'autocomplétion
// ---------------------------------------------------------------------------------------------

void UHP_ChatDevSubsystem::GatherCommandCandidates(const FString& Token, TArray<FHP_ChatCommandCandidate>& Out) const
{
	AChatCommandSubsystem* Commands = AChatCommandSubsystem::Get(LocalPC.Get());
	if (!Commands)
	{
		return;
	}

	// Un candidat par nom OU alias qui matche : "/h" doit proposer "hist" même si le nom canonique
	// de la commande est autre chose. L'usage affiché est celui de la commande porteuse.
	for (AChatCommandInstance* Cmd : Commands->GetRegisteredCommands())
	{
		if (!Cmd)
		{
			continue;
		}
		auto Consider = [&](const FString& Name)
		{
			if (Name.IsEmpty() || !Name.StartsWith(Token, ESearchCase::IgnoreCase))
			{
				return;
			}
			FHP_ChatCommandCandidate Candidate;
			Candidate.Name = Name;
			Candidate.Usage = Cmd->Usage.ToString();
			Out.AddUnique(Candidate); // l'égalité ne porte que sur le nom (cf. operator==)
		};
		Consider(Cmd->CommandName);
		for (const FString& Alias : Cmd->Aliases)
		{
			Consider(Alias);
		}
	}

	Out.Sort([](const FHP_ChatCommandCandidate& A, const FHP_ChatCommandCandidate& B)
	{
		return A.Name < B.Name;
	});
}

void UHP_ChatDevSubsystem::TickCommandPopup(bool bChatInputFocused, const FString& CurrentText, const FVector2D& InputTopLeftAbs)
{
	// Le popup n'a de sens que pendant la frappe d'un NOM de commande : chat au focus, texte "/xxx"
	// sans espace. Dès qu'on tape des arguments (ou qu'on ferme le chat), il disparaît.
	if (!bChatInputFocused || !CurrentText.StartsWith(TEXT("/")))
	{
		CloseCommandPopup();
		return;
	}
	const FString Token = CurrentText.RightChop(1);
	if (Token.Contains(TEXT(" ")))
	{
		CloseCommandPopup();
		return;
	}

	// Fermé par Échap : il le reste tant que le texte n'a pas changé.
	if (bPopupDismissed)
	{
		if (Token == PopupDismissedToken)
		{
			return;
		}
		bPopupDismissed = false;
	}

	if (!bPopupOpen || Token != PopupToken)
	{
		// La sélection SUIT la commande surlignée quand la liste se refiltre : si "hist" était
		// surligné et qu'il matche toujours, il reste surligné — pas de saut visuel en tapant.
		FString PreviousSelected;
		if (bPopupOpen && PopupEntries.IsValidIndex(PopupSelected))
		{
			PreviousSelected = PopupEntries[PopupSelected].Name;
		}

		PopupEntries.Reset();
		GatherCommandCandidates(Token, PopupEntries);
		if (PopupEntries.Num() == 0)
		{
			CloseCommandPopup();
			return;
		}

		PopupToken = Token;
		PopupSelected = 0;
		if (!PreviousSelected.IsEmpty())
		{
			const int32 Found = PopupEntries.IndexOfByPredicate([&PreviousSelected](const FHP_ChatCommandCandidate& C)
			{
				return C.Name == PreviousSelected;
			});
			if (Found != INDEX_NONE)
			{
				PopupSelected = Found;
			}
		}
		bPopupOpen = true;
	}

	FHP_CommandPopup::Show(PopupEntries, PopupSelected, InputTopLeftAbs);
}

void UHP_ChatDevSubsystem::MoveCommandPopupSelection(int32 Delta)
{
	if (!bPopupOpen || PopupEntries.Num() == 0)
	{
		return;
	}
	PopupSelected = (PopupSelected + Delta + PopupEntries.Num()) % PopupEntries.Num();
	// Pas de Show() ici : le Tick du processor rafraîchit le popup à la frame suivante.
}

bool UHP_ChatDevSubsystem::GetCommandPopupSelected(FString& OutName) const
{
	if (!bPopupOpen || !PopupEntries.IsValidIndex(PopupSelected))
	{
		return false;
	}
	OutName = PopupEntries[PopupSelected].Name;
	return true;
}

void UHP_ChatDevSubsystem::DismissCommandPopup()
{
	if (!bPopupOpen)
	{
		return;
	}
	PopupDismissedToken = PopupToken;
	CloseCommandPopup();
	bPopupDismissed = true; // APRÈS CloseCommandPopup, qui remet le drapeau à zéro
}

void UHP_ChatDevSubsystem::ReopenCommandPopup()
{
	// Il suffit d'oublier le renvoi d'Échap : le prochain Tick rouvrira le popup sur le texte courant.
	bPopupDismissed = false;
}

void UHP_ChatDevSubsystem::CloseCommandPopup()
{
	bPopupOpen = false;
	bPopupDismissed = false;
	PopupToken.Reset();
	PopupEntries.Reset();
	PopupSelected = 0;
	FHP_CommandPopup::Hide();
}
