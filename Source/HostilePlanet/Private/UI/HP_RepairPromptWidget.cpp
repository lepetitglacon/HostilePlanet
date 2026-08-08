#include "UI/HP_RepairPromptWidget.h"

#include "Integrity/HP_RepairTool.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "FGCharacterPlayer.h"
#include "GameFramework/PlayerController.h"

UHP_RepairPromptWidget::UHP_RepairPromptWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

TSharedRef<SWidget> UHP_RepairPromptWidget::RebuildWidget()
{
	// L'arbre est construit ici, en code : aucun asset Blueprint a maintenir. On passe par le
	// WidgetTree (et non par un SNew direct) parce que c'est ce que UUserWidget attend — remplacer
	// entierement RebuildWidget priverait le widget de sa machinerie habituelle.
	if (!PromptText && WidgetTree)
	{
		PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HP_RepairPromptText"));
		WidgetTree->RootWidget = PromptText;
	}

	return Super::RebuildWidget();
}

AHP_RepairTool* UHP_RepairPromptWidget::FindEquippedTool() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	AFGCharacterPlayer* Character = PlayerController
		? Cast<AFGCharacterPlayer>(PlayerController->GetPawn())
		: nullptr;
	if (!Character)
	{
		return nullptr;
	}

	// On demande au personnage ce qu'il tient plutot que de garder une reference : l'outil peut
	// etre range, repris, detruit, et un pointeur garde mentirait au premier changement.
	for (AFGEquipment* Equipment : Character->GetActiveEquipments())
	{
		if (AHP_RepairTool* Tool = Cast<AHP_RepairTool>(Equipment))
		{
			return Tool;
		}
	}
	return nullptr;
}

void UHP_RepairPromptWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!PromptText)
	{
		return;
	}

	const AHP_RepairTool* Tool = FindEquippedTool();
	FHP_RepairPromptInfo Info;
	const bool bShow = Tool && Tool->GetPromptInfo(Info);

	// COLLAPSED et non HIDDEN : un widget cache garde sa place et decalerait l'invite native meme
	// quand on ne vise rien de reparable.
	PromptText->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShow)
	{
		return;
	}

	// « Integrite 42 % — 3 kits (tu en as 12) » : l'etat, le prix, et ce qu'on peut payer.
	PromptText->SetText(FText::FromString(FString::Printf(
		TEXT("Integrite %.0f %%  —  %d kit(s)  (tu en as %d)"),
		Info.Integrity * 100.f, Info.Cost, Info.Owned)));

	// Le texte prend la couleur du halo : vert si on peut reparer, rouge sinon. Deux signaux qui
	// disent la meme chose valent mieux qu'un seul qu'on peut rater.
	PromptText->SetColorAndOpacity(Info.Owned >= Info.Cost
		? FSlateColor(FLinearColor(0.4f, 1.f, 0.4f))
		: FSlateColor(FLinearColor(1.f, 0.4f, 0.4f)));
}
