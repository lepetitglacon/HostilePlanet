#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_VoiceSubsystem.generated.h"

class UFGGameUI;

/**
 * Fait parler ADO : charge un data asset UFGMessage et le pousse dans la popup du joueur local.
 *
 * On ne passe pas par AFGStorySubsystem : son TryPlayMessages est private, et son systeme de
 * triggers n'a aucune dependance "debut de partie" (les 30 dependances du jeu parlent de
 * schematics, de phases, de creatures tuees...). UFGGameUI::AddPendingMessages est public, et
 * c'est le meme point d'entree que le jeu utilise au bout de sa propre chaine.
 *
 * Consequence : l'affichage est LOCAL. En multijoueur, seul celui qui execute verra la popup ;
 * diffuser aux autres demandera un RCO (UFGStorySubsystemRemoteCallObject sert de modele).
 *
 * Recette complete (TTS -> Wwise -> data asset) : docs/recettes/voix-et-messages-ado.md
 */
UCLASS()
class HOSTILEPLANET_API AHP_VoiceSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	AHP_VoiceSubsystem();

	/** Delai avant l'intro, compte a partir du moment ou l'UI du joueur existe (pas du chargement). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Voice")
	float IntroDelay = 5.f;

	/** Replique jouee au demarrage. Mettre a vide pour desactiver l'intro. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Voice")
	FString IntroLineId = TEXT("Intro");

	/** Intervalle d'attente de l'UI du joueur, en secondes. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Voice")
	float UIPollInterval = 0.5f;

	/**
	 * Charge /HostilePlanet/Narrative/MSG_HostilePlanet_ADO_<LineId> et l'affiche.
	 * Statique : la commande /ado n'a pas besoin de retrouver le subsystem pour parler.
	 * @return false si l'UI n'est pas prete ou si le data asset est introuvable.
	 */
	static bool PlayLine(UWorld* World, const FString& LineId);

protected:
	virtual void BeginPlay() override;

private:
	/** UI du joueur local, ou nullptr tant qu'elle n'existe pas (ecran de chargement). */
	static UFGGameUI* GetGameUI(UWorld* World);

	/** L'UI n'existe pas encore au BeginPlay du monde : on la guette avant d'armer le delai. */
	void PollForGameUI();

	FTimerHandle PollHandle;
	FTimerHandle IntroHandle;
};
