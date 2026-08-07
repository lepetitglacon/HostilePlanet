#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HP_NestBody.generated.h"

class UStaticMeshComponent;
class UHP_NestComponent;

/**
 * Le CORPS d'un nid : ce qu'on voit, et ce qu'on frappe.
 *
 * Jusqu'ici un nid n'existait que comme donnée (jauge + spawner invisible) et ne mourait que par
 * cheat (`/nest kill`). Ce corps donne le chemin LÉGITIME : un monticule de chair (le mesh de
 * l'éclosoir à crabes du jeu — organique, reconnaissable, déjà raccord avec la faune) posé sur
 * chaque nid promu, avec des PV. Le détruire à l'arme déclenche exactement le même
 * `AHP_NestDirector::DestroyNest` que le cheat : soulagement régional, rancune de faction,
 * plus jamais re-promu.
 *
 * ⚠️ CHAQUE COUP REÇU EST LOGGUÉ (montant, type, auteur) : les dégâts des armes du joueur vivent
 * dans les Blueprints du jeu, illisibles depuis les stubs — le premier coup de Zapper en jeu est
 * la SEULE façon honnête de connaître sa valeur, et c'est elle qui calibrera `MaxHealth`.
 *
 * Les PV ne sont pas sauvegardés (v1) : un nid à moitié entamé se refait une santé au
 * rechargement. Assumé — la donnée qui compte (détruit / pas détruit) est, elle, sauvegardée.
 */
UCLASS()
class HOSTILEPLANET_API AHP_NestBody : public AActor
{
	GENERATED_BODY()

public:
	AHP_NestBody();

	/** Le nid dont ce corps est la face visible. Weak : le composant meurt avec sa cellule. */
	void SetOwningNest(UHP_NestComponent* Nest);

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	float MaxHealth = 100.f;

	float GetHealth() const { return Health; }

private:
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Nest")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	TWeakObjectPtr<UHP_NestComponent> OwningNest;

	float Health = 100.f;

	/** Verrou de mort : les dégâts en rafale (radial + point) ne détruisent le nid qu'une fois. */
	bool bDying = false;
};
