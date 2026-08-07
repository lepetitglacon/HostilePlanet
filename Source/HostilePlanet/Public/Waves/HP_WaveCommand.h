#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_WaveCommand.generated.h"

class UCommandSender;

/**
 * Cheats des vagues (#50, #51).
 *
 * SANS EUX, CHAQUE ESSAI DEMANDE D'ATTENDRE QU'UN NID DÉCIDE D'ATTAQUER — c'est-à-dire plusieurs
 * minutes de jeu par itération, pour un système dont le réglage principal (la VITESSE) ne se juge
 * qu'à l'usage. C'est la règle « les cheats d'abord » du mod : on prouve qu'une vague part, voyage,
 * se matérialise et se termine, avant de la brancher sur l'arbitrage automatique.
 *
 *   /wave spawn [n]           vague de n créatures vers le joueur, depuis `TestSpawnDistance`
 *   /wave spawn [n] 200       idem, mais depuis 200 mètres (trajet court, pour itérer vite)
 *   /wave spawn [n] nest      depuis le VRAI nid le plus proche, si loin soit-il
 *   /wave list                état, effectif, direction, distance restante, cibles atteignables
 *   /wave speed [n]           lit ou règle la vitesse (cm/s) — le curseur de difficulté du système
 *   /wave kill                termine toutes les vagues (les créatures déjà nées continuent)
 *
 * LA DISTANCE EST FIXE PAR DÉFAUT, PAS CELLE DU NID. Le premier jet partait toujours du nid le plus
 * proche : selon l'endroit de la carte, la vague avait 200 m ou 6 km à parcourir, donc 1 minute ou
 * 33 minutes de trajet — sans que rien ne l'annonce. Un cheat de test doit donner le même résultat
 * à chaque appel, sinon on ne sait plus si c'est le système ou le terrain qui a changé. Le nid le
 * plus proche ne sert donc qu'à donner une DIRECTION plausible ; `nest` réclame le vrai trajet.
 */
UCLASS()
class HOSTILEPLANET_API AHP_WaveCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_WaveCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

	/** Effectif par défaut de `/wave spawn`, sans argument. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	int32 DefaultCount = 6;

	/**
	 * Distance (cm) à laquelle la vague de test apparaît du joueur.
	 *
	 * 60 000 cm = 600 m, soit bien au-delà de `MaterializeDistance` : sans ça la vague se
	 * matérialiserait au tour de timer suivant et on ne verrait JAMAIS le voyage, c'est-à-dire
	 * précisément ce qu'on cherche à tester.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	float TestSpawnDistance = 60000.f;

private:
	EExecutionStatus HandleSpawn(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleList(UCommandSender* Sender);
	EExecutionStatus HandleSpeed(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleKill(UCommandSender* Sender);

	/** `/wave diag` : teste toute la chaîne dont dépend la matérialisation, dans l'ordre. */
	EExecutionStatus HandleDiag(UCommandSender* Sender);

	/** `/wave debug [on|off]` : calque 3D — mât, cercle de matérialisation, trajectoire. */
	EExecutionStatus HandleDebug(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** `/wave standoff [m]` : distance avant la cible à laquelle les créatures apparaissent. */
	EExecutionStatus HandleStandoff(UCommandSender* Sender, const TArray<FString>& Arguments);
};
