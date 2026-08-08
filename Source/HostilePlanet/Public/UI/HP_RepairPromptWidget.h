#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HP_RepairPromptWidget.generated.h"

class UBorder;
class UTextBlock;

/**
 * LA LIGNE « RÉPARER » sous l'invite d'interaction du jeu.
 *
 * Elle dit les trois choses qu'on ne peut pas deviner en regardant un bâtiment abîmé : son
 * intégrité, ce que coûte sa remise à neuf, et ce qu'on a en poche. Sans le troisième, le joueur
 * clique pour rien ; sans le second, il ne sait pas s'il doit économiser.
 *
 * OÙ ELLE S'AFFICHE. Injectée dans `Widget_PlayerInteraction` par un Widget Blueprint Hook de SML
 * (voir `UHP_RepairPromptHookData`), donc **au même endroit que l'invite native** — pas dans un coin
 * de l'écran. Le joueur lit une seule zone.
 *
 * ZÉRO ASSET. L'arbre de widget est construit en C++ (`RebuildWidget`), il n'y a pas de Blueprint à
 * ouvrir ni à maintenir. C'est ce qui permet de changer le texte par un simple Ship.
 *
 * D'OÙ VIENNENT LES CHIFFRES. De l'outil équipé lui-même : `AHP_RepairTool` calcule déjà tout ça
 * pour décider de la couleur de la surbrillance. Le widget ne recalcule rien, il lit — sinon la
 * ligne et le halo pourraient se contredire.
 */
UCLASS()
class HOSTILEPLANET_API UHP_RepairPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UHP_RepairPromptWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** L'outil de réparation tenu par le joueur local, ou nullptr s'il n'en tient pas. */
	class AHP_RepairTool* FindEquippedTool() const;

	/** Copie la police du texte natif de l'invite, une seule fois. Voir l'implementation. */
	void AdoptGameTextStyle();

	UPROPERTY()
	TObjectPtr<UBorder> PromptBorder;

	UPROPERTY()
	TObjectPtr<UTextBlock> PromptText;

	bool bStyleAdopted = false;
};
