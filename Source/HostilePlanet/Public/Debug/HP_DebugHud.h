#pragma once

#include "CoreMinimal.h"

/**
 * HUD de debug du mod : un panneau de texte à l'écran, extensible section par section.
 *
 * POURQUOI PAS `GEngine->AddOnScreenDebugMessage` — c'est le réflexe évident, et c'est un piège :
 * son corps entier est derrière `#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)`. Alpakit package en
 * Shipping, donc l'appel compile, ne fait rien, et on cherche pendant une heure pourquoi rien ne
 * s'affiche. Même famille de piège que `DrawDebugLine` (cf. le calque de grille).
 *
 * POURQUOI PAS UN BLUEPRINT / UMG — un `UUserWidget` suppose un asset Blueprint (WidgetTree), donc
 * l'éditeur, donc un binaire invisible pour qui relit le mod. Slate se construit entièrement en
 * C++ et s'attache au viewport : zéro asset, zéro passage éditeur.
 *
 * COMMENT ON L'ÉTEND — on n'édite PAS ce fichier pour ajouter une ligne. Chaque système enregistre
 * une SECTION avec un fournisseur de texte, et le HUD l'appelle. Ajouter un affichage de debug aux
 * nids, plus tard, c'est une ligne dans leur BeginPlay :
 *
 *     FHP_DebugHud::RegisterSection(TEXT("nests"), FHP_DebugSectionDelegate::CreateLambda(
 *         [](TArray<FString>& Out) { Out.Add(TEXT("nids: 3")); }));
 *
 * et rien à toucher ici. Les sections se déclarent et se retirent à chaud, s'affichent dans
 * l'ordre d'enregistrement, et se coupent individuellement (`/hud <section> off`) — parce qu'un
 * HUD de debug qui affiche tout finit par n'être plus lu.
 *
 * Les fournisseurs sont appelés à chaque frame de Slate : ils doivent être BON MARCHÉ (lire des
 * valeurs déjà calculées), jamais recalculer quoi que ce soit.
 */
DECLARE_DELEGATE_OneParam(FHP_DebugSectionDelegate, TArray<FString>& /*OutLines*/);

class HOSTILEPLANET_API FHP_DebugHud
{
public:
	/** Déclare (ou remplace) une section. `Key` sert à la retirer et à la couper individuellement. */
	static void RegisterSection(FName Key, FHP_DebugSectionDelegate Provider);

	/** Retire une section. À appeler dans l'EndPlay du système qui l'a posée. */
	static void UnregisterSection(FName Key);

	/** Affiche ou masque le panneau. Crée le widget au premier affichage. */
	static void Show(const UObject* WorldContext, bool bShow);

	static bool IsShown();

	/** Coupe/rallume une section sans la désenregistrer. Renvoie false si la clé est inconnue. */
	static bool SetSectionEnabled(FName Key, bool bEnabled);

	/** Clés déclarées, dans l'ordre d'affichage, avec leur état (pour `/hud list`). */
	static void GetSections(TArray<TPair<FName, bool>>& OutSections);

	/** Texte complet du panneau, recomposé à chaque frame par le widget. */
	static FText BuildText();

	/**
	 * Lignes d'UNE seule section, telles que son fournisseur les produit. Vide si la clé est
	 * inconnue ou si la section n'a rien à dire.
	 *
	 * Sert au panneau de dev (FHP_DevPanel), qui donne un onglet à chaque section. On ignore
	 * volontairement `bEnabled` ici : `/hud <section> off` sert à désencombrer l'overlay permanent,
	 * pas à vider un onglet qu'on vient d'ouvrir exprès pour le lire.
	 */
	static void BuildSectionLines(FName Key, TArray<FString>& OutLines);

	/** Retire le widget du viewport (fin de partie). */
	static void Shutdown();
};
