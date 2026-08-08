#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_IntegrityVfxComponent.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

/**
 * LE SIGNE VISIBLE QU'UNE MACHINE EST ABÎMÉE (#44) : de la fumée et une lueur.
 *
 * POURQUOI ÇA COMPTE PLUS QUE « c'est joli ». Jusqu'ici, rien ne distingue à l'œil une machine à
 * 30 % d'une machine intacte : il faut la viser avec l'outil pour l'apprendre. Dans une base de
 * 5 000 pièces, ça transforme « repérer les dégâts » en corvée d'inventaire. Un panache de fumée se
 * voit du bout de l'allée, et c'est ce qui rend `/repair list` complémentaire plutôt qu'obligatoire.
 *
 * PUREMENT COSMÉTIQUE. Aucune logique de jeu ne dépend de ce composant : il peut être coupé
 * entièrement (`/repair vfx off`) sans rien changer au comportement. C'est la contrainte du ticket —
 * « hors budget CPU du mod : si ça pèse, ça saute ».
 *
 * L'ÉCART ASSUMÉ AVEC L'ÉNONCÉ DU TICKET. #44 demande `IFGSignificanceInterface` pour que l'effet ne
 * coûte rien de loin. On atteint le même but autrement, et volontairement : cette interface est
 * décrite pour des ACTEURS, ses corps SML sont vides, et on ne peut donc pas prédire ce que son
 * enregistrement déclenche. C'est très exactement le pari qui a coûté les deux crashes de #77 —
 * `EnsurePersistent` était bâti sur des suppositions du même genre.
 *
 * À la place : le subsystem d'intégrité allume et éteint ces effets depuis UNE boucle unique à
 * 2 Hz, qui ne parcourt que le registre des ABÎMÉS. Le coût suit donc les dégâts, pas la taille de
 * l'usine, et il n'y a rien à enregistrer ni à désenregistrer quand une machine casse ou guérit.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_IntegrityVfxComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_IntegrityVfxComponent();

	/** Attache l'effet au bâtiment (ou le retrouve). Ne crée rien si les effets sont coupés. */
	static UHP_IntegrityVfxComponent* FindOrAdd(AActor* Building);

	static UHP_IntegrityVfxComponent* Find(const AActor* Building);

	/** Allume ou éteint l'effet. Éteint, il ne rend rien et ne coûte rien. */
	void SetEffectActive(bool bActive);

	/** Règle l'intensité sur l'intégrité : plus c'est abîmé, plus ça fume. */
	void ApplyIntegrity(float Integrity);

	/** Interrupteur global (`/repair vfx`). Coupé, plus aucun effet n'est créé ni rendu. */
	static bool IsEnabledGlobally();
	static void SetEnabledGlobally(bool bEnabled);

protected:
	virtual void OnRegister() override;

private:
	void BuildComponents();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SmokePlane;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow;

	bool bActive = false;
};
