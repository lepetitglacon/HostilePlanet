#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HP_ChatDevSubsystem.generated.h"

class AFGPlayerController;
class FHP_ChatInputProcessor;

/**
 * Outil de DEV : donne au chat du jeu un confort "terminal".
 *
 *  - Historique des commandes envoyées, rappelable avec Haut / Bas (comme un shell).
 *  - Autocomplétion des commandes de chat avec Tab (lit le registre SML vivant, zéro hardcode).
 *
 * Pourquoi un UGameInstanceSubsystem (et pas un Blueprint) : le jeu n'expose AUCUNE classe C++
 * pour le widget de saisie du chat (c'est un widget Blueprint piloté par le HUD). On contourne
 * ça entièrement en code via un IInputProcessor Slate (voir FHP_ChatInputProcessor) qui voit les
 * touches AVANT les widgets. Ce subsystem est le cerveau (données + logique) ; le processor n'est
 * que le capteur clavier. 100 % côté client, aucun asset binaire.
 *
 * Le subsystem est instancié automatiquement par le moteur avec la GameInstance : rien à
 * enregistrer dans UHP_GameWorldModule.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ChatDevSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Raccourci d'accès depuis un contexte de monde (utilisé par la commande /hist). */
	static UHP_ChatDevSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Historique ---------------------------------------------------------

	/** Du plus ancien (index 0) au plus récent (dernier). */
	const TArray<FString>& GetHistory() const { return History; }

	/** Ajoute un message envoyé à l'historique (ignore vide + doublon consécutif). */
	void RecordSentMessage(const FString& Message);

	/** Vide l'historique (commande /hist clear). */
	void ClearHistory();

	// --- Navigation dans l'historique (appelée par l'input processor) --------
	// Retournent true si OutText contient un texte à injecter dans la boîte de saisie.

	/** Haut : remonte vers les commandes plus anciennes. */
	bool NavigateOlder(const FString& CurrentText, FString& OutText);

	/** Bas : redescend vers les plus récentes, puis restaure le texte en cours. */
	bool NavigateNewer(const FString& CurrentText, FString& OutText);

	/** Sort du mode navigation (appelé quand un message est envoyé). */
	void ResetNavigation();

	// --- Autocomplétion (appelée par l'input processor) ---------------------

	/**
	 * Complète un "/xxx" en cours de frappe à partir du registre de commandes SML.
	 * @param CurrentText   Texte courant de la boîte (doit commencer par "/").
	 * @param OutCompleted  Texte complété à réinjecter.
	 * @param OutCandidates Si plusieurs commandes matchent, la liste (pour l'afficher au joueur).
	 * @return true si OutCompleted a été rempli.
	 */
	bool AutocompleteCommand(const FString& CurrentText, FString& OutCompleted, TArray<FString>& OutCandidates);

	/** Affiche localement une ligne d'info dans le chat (liste des candidats d'autocomplétion). */
	void PrintLocalChatLine(const FString& Line) const;

private:
	void OnPlayerControllerBegunPlay(AFGPlayerController* PC);
	void OnChatMessageEntered(const FString& Message, bool& bShouldSend);
	void EnsureInputProcessorRegistered();

	/** Historique persistant en mémoire pour la session. */
	UPROPERTY()
	TArray<FString> History;

	/** INDEX_NONE = pas en navigation ; sinon position courante dans History. */
	int32 NavIndex = INDEX_NONE;

	/** Texte que le joueur tapait avant de commencer à naviguer (restauré en fin de descente). */
	FString PendingText;

	/** Dernier PlayerController local vu (pour résoudre le monde côté autocomplétion). */
	TWeakObjectPtr<AFGPlayerController> LocalPC;

	FDelegateHandle PCBegunPlayHandle;
	TSharedPtr<FHP_ChatInputProcessor> InputProcessor;
	bool bProcessorRegistered = false;

	static constexpr int32 MaxHistory = 100;
};
