#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class UHP_ChatDevSubsystem;

/**
 * Capteur clavier bas niveau branché dans Slate.
 *
 * Un IInputProcessor voit toutes les touches AVANT qu'elles n'atteignent les widgets. On s'en
 * sert pour intercepter Haut / Bas / Tab pendant que la boîte de saisie du chat a le focus, sans
 * avoir de référence C++ à ce widget (qui n'existe pas côté jeu). Toute la logique (historique,
 * autocomplétion) vit dans UHP_ChatDevSubsystem ; cette classe ne fait que détecter le contexte
 * (un champ de saisie a le focus), lire/écrire son texte, et déléguer.
 *
 * Détail moteur vérifié :
 *  - Le widget qui a le focus clavier pendant la frappe est le SEditableText interne (mono-ligne)
 *    ou SMultiLineEditableText.
 *  - SEditableText::GetText() renvoie le texte réellement tapé : la boîte de chat n'a pas de
 *    binding sur son attribut Text, donc FSlateEditableTextLayout::SaveText() met à jour BoundText
 *    à chaque frappe.
 *  - SEditableText::SetText() repositionne le curseur en fin de texte (JumpTo EndOfDocument) tant
 *    que le widget a le focus — exactement ce qu'on veut pour un rappel ou une complétion.
 */
class FHP_ChatInputProcessor : public IInputProcessor
{
public:
	explicit FHP_ChatInputProcessor(UHP_ChatDevSubsystem* InOwner);

	//~ IInputProcessor
	/** Alimente le popup d'autocomplétion : lit le texte du chat à chaque frame (voir .cpp). */
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("HP_ChatInputProcessor"); }

private:
	TWeakObjectPtr<UHP_ChatDevSubsystem> Owner;
};
