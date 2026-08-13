# Un poste où le joueur « monte », sans véhicule

> **Objectif** : un bâtiment que le joueur occupe — il s'y ancre, ne peut plus marcher, passe en
> 3ᵉ personne, vise à la souris et agit. Sans possession de pawn, sans système véhicule.
> **Statut** : livré — poste de tir à manivelle (#86), 2026-08-12.
> **Ce que ça remplace** : la première version passait par `AFGVehicle` ; voir
> [vehicule-pilotable.md](vehicule-pilotable.md) et son encadré d'avertissement.

## Le raisonnement, parce qu'il vaut plus que le code

« Le joueur monte sur un objet et le pilote » fait spontanément penser *véhicule*. C'est un piège
coûteux. Décomposé, le besoin donne quatre choses, et **trois sont gratuites sans véhicule** :

| Besoin | Par le véhicule | Sans véhicule |
|---|---|---|
| Monter dessus | `IFGUseableInterface` | **le même**, `AFGBuildable` l'implémente déjà |
| 3ᵉ personne | son système caméra, opaque | `AFGCharacterPlayer::SetCameraMode()` — **la caméra du joueur, celle qui marche** |
| Viser | rebrancher `IA_LookAxis` sur le pawn possédé | **rien à faire** : le joueur reste lui-même |
| Être immobilisé | attache à un siège | couper son déplacement — une règle de jeu, pas un rouage |

Le joueur n'est donc **pas assis** au sens du moteur : il garde son corps, sa caméra et son regard.
On le pose à un endroit et on lui retire le déplacement. Pour un poste de tir, c'est même plus juste
qu'un siège — et ça supprime d'un coup tous les pièges du chemin véhicule.

> 💡 **Le critère de choix** : ton objet doit-il *se déplacer* ? Si non, ne prends pas un véhicule.

## Étape 1 — le bâtiment

Rien d'exotique : c'est un `AFGBuildable` comme les autres du mod (pose, démontage, sauvegarde,
clearance compris). Voir le skill `satisfactory-buildable-cpp` pour la chaîne complète.

```cpp
UCLASS()
class HOSTILEPLANET_API AHP_MonPoste : public AFGBuildable
{
    GENERATED_BODY()
protected:
    virtual void Tick(float DeltaTime) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    //~ IFGUseableInterface — appuyer sur E dessus
    virtual void OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) override;
};
```

`mHologramClass = AFGBuildableHologram::StaticClass();` reste **obligatoire** (sans lui, cliquer
l'objet dans le menu de construction crashe le jeu).

## Étape 2 — prendre les commandes

Trois gestes, dans cet ordre :

```cpp
void AHP_MonPoste::StartOperating(AFGCharacterPlayer* Character)
{
    AFGPlayerController* PlayerController = Cast<AFGPlayerController>(Character->GetController());
    if (!PlayerController) { return; }

    Operator = Character;

    // 1. Ancrer et immobiliser. C'EST ÇA, « monter dessus ».
    Character->SetActorLocation(GetOperatorLocation(), /*bSweep=*/false);
    if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
    {
        Movement->DisableMovement();
    }

    // 2. La 3ᵉ personne, avec SA caméra — publique, BlueprintCallable, et fonctionnelle.
    PreviousCameraMode = static_cast<uint8>(Character->GetCameraMode());
    Character->SetCameraMode(ECameraMode::ECM_ThirdPerson);

    // 3. Les entrées : un acteur peut recevoir celles du joueur SANS le posséder.
    EnableInput(PlayerController);
    if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(InputComponent))
    {
        Enhanced->BindAction(FireAction,  ETriggerEvent::Started,   this, &AHP_MonPoste::OnFirePressed);
        Enhanced->BindAction(FireAction,  ETriggerEvent::Completed, this, &AHP_MonPoste::OnFireReleased);
        Enhanced->BindAction(LeaveAction, ETriggerEvent::Started,   this, &AHP_MonPoste::OnLeavePressed);
    }
}
```

`EnableInput()` est la clé de toute la recette : **un acteur quelconque peut écouter les entrées du
joueur**. C'est ce qui rend la possession de pawn inutile.

`ECameraMode` vit dans `Equipment/FGEquipment.h` (valeurs `ECM_None`, `ECM_FirstPerson`,
`ECM_ThirdPerson`). On mémorise le mode précédent pour le rendre en partant : le joueur qui jouait
en 1ʳᵉ personne doit y revenir.

## Étape 3 — viser

```cpp
const FRotator Desired = (Operator->GetController()->GetControlRotation()
                          - GetActorRotation()).GetNormalized();
```

La soustraction exprime la visée **dans le repère du bâtiment** : elle reste juste quand l'objet est
posé de travers sur une pente. Puis on interpole (`FMath::FixedTurn`) plutôt que de poser l'angle —
une tête qui colle à la souris n'a aucune inertie, donc aucune contrainte de jeu.

## Étape 4 — TOUTES les sorties

C'est le seul endroit vraiment délicat. Un joueur immobilisé sans moyen de se libérer est un save
perdu. **Une seule fonction `StopOperating()`, idempotente, et tous les chemins y mènent :**

| Chemin | Où le brancher |
|---|---|
| Il appuie sur la touche | `LeaveAction` (`IA_Use`) |
| Il meurt, se déconnecte, est téléporté | au `Tick` : `if (!IsValid(Operator) \|\| !Operator->GetController()) StopOperating();` |
| **Le bâtiment est démonté sous lui** | `EndPlay()` — **sans ça, le joueur reste figé pour le reste de la partie** |

```cpp
void AHP_MonPoste::StopOperating()
{
    AFGCharacterPlayer* Character = Operator.Get();
    Operator = nullptr;
    bFiring = false;              // couper l'action dans TOUS les cas
    if (!Character) { return; }

    if (auto* PC = Cast<AFGPlayerController>(Character->GetController())) { DisableInput(PC); }
    if (auto* Movement = Character->GetCharacterMovement()) { Movement->SetMovementMode(MOVE_Walking); }
    Character->SetCameraMode(static_cast<ECameraMode>(PreviousCameraMode));
}
```

## Les pièges

1. **Le `Tick` d'un `AFGBuildable` ne démarre pas tout seul.** `AFGBuildable` coupe **deux**
   drapeaux dans son constructeur :

   ```cpp
   PrimaryActorTick.bCanEverTick = false;
   PrimaryActorTick.bStartWithTickEnabled = false;   // ← celui qu'on oublie
   ```

   Remettre `bCanEverTick = true` **autorise** le tick sans jamais le **démarrer** : la fonction
   n'est appelée aucune fois, en silence, sans le moindre log. **Symptôme** : rien ne bouge — pas
   de visée, pas d'action — alors que tout le reste (interaction, caméra, entrées) fonctionne, ce
   qui envoie chercher le problème partout ailleurs. *Ce piège a coûté trois correctifs qui
   tentaient de réparer une rotation qui n'existait pas.*

   Le mieux : `bStartWithTickEnabled = false` assumé, puis `SetActorTickEnabled(true)` quand le
   joueur prend les commandes et `false` quand il les lâche. Le coût au repos est alors nul **par
   construction**, et non par accident.

2. **Un `ACharacter` ne suit pas une attache.** `AttachToComponent()` semble le bon outil pour
   « poser le joueur sur un objet qui tourne » — il ne marche pas : le
   `UCharacterMovementComponent` continue de ticker même en `MOVE_None` et réimpose la position
   qu'il a mémorisée. Le personnage reste sur place pendant que l'ancre tourne, et seule sa
   rotation suit. **Poser la position soi-même à chaque frame** est déterministe et ne dépend
   d'aucune subtilité du mouvement de personnage.

3. **Oublier `EndPlay`.** Démonter le poste pendant qu'on l'occupe fige le joueur définitivement :
   plus de déplacement, et plus aucun objet pour lui rendre la main.
4. **Ne pas ré-ancrer au tick.** Une créature qui pousse le joueur, une explosion, et il se retrouve
   à dix mètres de son poste, toujours aux commandes. Une ligne de `SetActorLocation` par tick.
5. **Ne pas rendre le mode caméra précédent.** Le joueur en 1ʳᵉ personne se retrouve en 3ᵉ pour le
   reste de sa partie, sans comprendre pourquoi.
6. **Réutiliser `IA_Use` pour sortir**, et non une touche à nous : le joueur sort avec la touche
   avec laquelle il est entré, remapping compris.
7. **`mHologramClass` et la catégorie de menu** restent obligatoires, comme pour tout bâtiment.
8. **`mIsUseable` est PRIVÉ et vaut `false`.** Sans rien faire, le jeu ne propose même pas l'invite
   « appuyer sur E » — et il n'existe aucun setter. Deux issues : cocher *Is Useable* sur une
   coquille Blueprint (ce que fait le jeu), ou **surcharger la méthode virtuelle** :

   ```cpp
   virtual bool IsUseable_Implementation() const override { return true; }
   ```

   Penser aussi à `GetLookAtDecription_Implementation()`, sinon l'invite est vide.

## Vérifier en jeu

1. l'objet apparaît dans le menu, la vignette ne crashe pas, il se pose ;
2. E dessus → le joueur se cale au poste, **passe en 3ᵉ personne**, ne peut plus marcher ;
3. la souris tourne la vue (c'est sa caméra, elle n'a jamais cessé de marcher) ;
4. la tête de l'objet suit la visée, avec son retard ;
5. le clic agit ;
6. E → il repart, **déplacement rendu, caméra revenue à son mode d'origine** ;
7. démonter le poste **pendant** qu'on l'occupe : le joueur est libéré ;
8. mourir dessus : idem.

## Pour aller plus loin

- `Source/FactoryGame/Public/FGCharacterPlayer.h` — `SetCameraMode`, `GetCameraMode`.
- `Source/FactoryGame/Public/Equipment/FGEquipment.h` — l'enum `ECameraMode`.
- Implémentation de référence : `Source/HostilePlanet/*/Turrets/HP_CrankTurret.*`.
