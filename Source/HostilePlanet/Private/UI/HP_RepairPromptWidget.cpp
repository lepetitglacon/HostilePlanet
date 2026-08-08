#include "UI/HP_RepairPromptWidget.h"

#include "Integrity/HP_RepairTool.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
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
		// Un bandeau sombre sous le texte, comme le [BG] de l'invite native : sans lui, un texte
		// clair pose sur une usine claire devient illisible selon l'angle.
		PromptBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("HP_RepairPromptBorder"));
		PromptBorder->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
		PromptBorder->SetPadding(FMargin(10.f, 3.f));
		PromptBorder->SetHorizontalAlignment(HAlign_Center);
		PromptBorder->SetVerticalAlignment(VAlign_Center);

		PromptText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HP_RepairPromptText"));
		PromptText->SetJustification(ETextJustify::Center);
		PromptBorder->SetContent(PromptText);

		WidgetTree->RootWidget = PromptBorder;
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

void UHP_RepairPromptWidget::AdoptGameTextStyle()
{
	if (bStyleAdopted || !PromptText)
	{
		return;
	}

	// ON COPIE LE JEU, ON NE REGLE PAS A LA MAIN. La police par defaut d'Unreal est enorme et n'a
	// rien a voir avec celle de Satisfactory. Plutot que de choisir une taille au jugé — qui
	// deviendrait fausse a la premiere mise a jour du jeu —, on lit le style du texte natif qui est
	// juste en dessous du notre, et on l'applique.
	//
	// Notre widget est INJECTE dans Widget_PlayerInteraction : son outer est donc ce widget-la, et
	// son arbre contient mInteractionText_Left, le libelle « Appuyez sur ... pour ... ».
	const UUserWidget* HostWidget = GetTypedOuter<UUserWidget>();
	if (!HostWidget || !HostWidget->WidgetTree)
	{
		return; // pas encore attache : on reessaiera au tick suivant
	}

	const UTextBlock* NativeText = Cast<UTextBlock>(HostWidget->WidgetTree->FindWidget(TEXT("mInteractionText_Left")));
	if (!NativeText)
	{
		// Repli : n'importe quel bloc de texte de l'invite fera l'affaire, ils partagent le style.
		HostWidget->WidgetTree->ForEachWidget([&NativeText](UWidget* Widget)
		{
			if (!NativeText)
			{
				NativeText = Cast<UTextBlock>(Widget);
			}
		});
	}

	if (NativeText)
	{
		PromptText->SetFont(NativeText->GetFont());
		bStyleAdopted = true;
	}
}

void UHP_RepairPromptWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!PromptText)
	{
		return;
	}

	AdoptGameTextStyle();

	const AHP_RepairTool* Tool = FindEquippedTool();
	FHP_RepairPromptInfo Info;
	const bool bShow = Tool && Tool->GetPromptInfo(Info);

	// COLLAPSED et non HIDDEN : un widget cache garde sa place et decalerait l'invite native meme
	// quand on ne vise rien de reparable.
	const ESlateVisibility Wanted = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	if (PromptBorder)
	{
		PromptBorder->SetVisibility(Wanted);
	}
	PromptText->SetVisibility(Wanted);
	if (!bShow)
	{
		return;
	}

	// L'etat, le geste, le prix, le stock. La touche est ECRITE EN DUR : le jeu, lui, lit la
	// touche reellement liee et l'affiche dans un carre (mKeyContainer). On ne sait pas encore
	// faire ca — un joueur qui rebinderait son tir principal verrait une touche fausse. A reprendre
	// via l'Enhanced Input si ca se presente.
	PromptText->SetText(FText::FromString(FString::Printf(
		TEXT("Integrite %.0f %%  ·  Clic gauche : reparer (%d kit, en stock : %d)"),
		Info.Integrity * 100.f, Info.Cost, Info.Owned)));

	// Le texte prend la couleur du halo : vert si on peut reparer, rouge sinon. Deux signaux qui
	// disent la meme chose valent mieux qu'un seul qu'on peut rater.
	// Blanc quand on peut reparer — c'est la couleur du jeu, et une ligne d'information n'a pas a
	// crier. Rouge seulement quand il manque des kits, ou la couleur dit quelque chose.
	PromptText->SetColorAndOpacity(Info.Owned >= Info.Cost
		? FSlateColor(FLinearColor::White)
		: FSlateColor(FLinearColor(1.f, 0.35f, 0.35f)));
}
