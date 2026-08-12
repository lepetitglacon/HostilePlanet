# Créer un véhicule pilotable (objet sur lequel le joueur monte)

> **Objectif** : un objet posable à la build gun, sur lequel le joueur **monte** (touche E), qu'il
> **pilote en 3ᵉ personne**, et dont il **ressort** proprement. Entièrement en C++.
> **Statut** : validé en jeu — poste de tir à manivelle (#86), 2026-08-12.
> **Ce que ça remplace** : rien dans la doc officielle SML ne traite les véhicules.

## Quand prendre ce chemin plutôt qu'un buildable

| Le joueur… | Classe de base |
|---|---|
| construit un bâtiment qui travaille tout seul | `AFGBuildable` / `AFGBuildableFactory` |
| **monte dessus, le pilote, y est immobilisé** | **`AFGVehicle`** (cette recette) |
| tient l'objet dans la main | `AFGEquipment` → [equipement-tenu-en-main.md](equipement-tenu-en-main.md) |

Le critère n'est pas « ça roule » : `AFGVehicle` est la base de **tout ce qui se pilote**, y compris
un objet fixe. Une tourelle sur laquelle on s'assoit est un véhicule qui n'avance pas.

## Ce que le jeu donne gratuitement — et qu'il ne faut surtout pas réécrire

`AFGVehicle : AFGDriveablePawn, IFGUseableInterface, IFGDismantleInterface, IFGColorInterface,
IFGSignificanceInterface, IFGClearanceInterface, IFGSampleInterface`

| Besoin | Déjà fourni par | Ne PAS écrire soi-même |
|---|---|---|
| Appuyer sur E pour monter | `IFGUseableInterface` | une interaction custom |
| Entrer / sortir | `DriverEnter()`, `DriverLeave()`, `Server_DriverLeave()` | une possession à la main |
| **Ne pas coincer le joueur à la sortie** | `PlaceExitingDriver()`, `GetSafeExitLocation()` | un test de collision maison |
| Joueur assis, visible, attaché | `mShouldAttachDriver`, `mIsDriverVisible`, `mDriverSeatSocket`, `mDriverSeatAnimation` | un attachement manuel |
| Déplacer l'objet | `IFGDismantleInterface` (démonter/reposer) | un item portable |
| Sauvegarde, réplication, clearance, significance | les interfaces de la base | — |
| Touche de sortie | le contexte d'entrées `MC_Vehicles` du jeu | un `UInputAction` à nous |

> 💡 **La sortie est le piège classique d'un objet monté** : un joueur coincé dans le décor est un
> ticket de bug garanti. Le jeu le résout déjà — hériter, c'est hériter de ça aussi.

## La chaîne complète

```
Schematic → Recipe → UFGVehicleDescriptor (mVehicleClass) → AFGVehicleHologram → AFGVehicle
```

Identique à celle d'un bâtiment, avec **deux** substitutions : `UFGVehicleDescriptor` au lieu de
`UFGBuildingDescriptor`, et `AFGVehicleHologram` au lieu de `AFGFactoryHologram`.

## Étape 1 — le pawn

```cpp
UCLASS()
class HOSTILEPLANET_API AHP_MonVehicule : public AFGVehicle
{
    GENERATED_BODY()
public:
    AHP_MonVehicule();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;
    virtual void AddInputBindings(UInputComponent* PawnInput) override; // ⚠️ PAS « InputComponent »
    virtual void OnDrivingStatusChanged() override;
};
```

Dans le constructeur, cinq blocs et **un seul est mortel s'il manque** :

```cpp
// 1. Le corps. Un Pawn n'a pas de racine : on la crée.
BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
BaseMesh->SetMobility(EComponentMobility::Movable);
RootComponent = BaseMesh;

// 2. ⚠️ MORTEL SI ABSENT — voir « Les quatre pièges », piège n°1.
mHologramClass = AFGVehicleHologram::StaticClass();

// 3. La caméra 3ᵉ personne : c'est la raison d'être du chemin véhicule.
CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
CameraArm->SetupAttachment(BaseMesh);
CameraArm->TargetArmLength = 500.f;
CameraArm->bUsePawnControlRotation = true; // la souris pilote le bras
CameraArm->bDoCollisionTest = true;        // la caméra ne traverse pas le décor
Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
Camera->SetupAttachment(CameraArm);

// 4. Le pilote.
mShouldAttachDriver = true;
mIsDriverVisible = true;
mDriverExitOffset = FVector(0.f, 200.f, 100.f); // on ressort SUR LE CÔTÉ

// 5. Les entrées : le contexte véhicule du jeu, qui apporte la touche de sortie.
static ConstructorHelpers::FObjectFinder<UInputMappingContext> Ctx(
    TEXT("/Game/FactoryGame/Inputs/Vehicles/Context/MC_Vehicles.MC_Vehicles"));
if (Ctx.Succeeded()) { mMappingContext = Ctx.Object; }

SetReplicates(true);
```

## Étape 2 — les entrées

On se branche sur les actions **du joueur** (il utilisera la touche avec laquelle il tire déjà,
remapping compris) plutôt que d'inventer une action à nous :

```cpp
// Constructeur — et NULLE PART AILLEURS (piège n°2)
static ConstructorHelpers::FObjectFinder<UInputAction> Fire(
    TEXT("/Game/FactoryGame/Inputs/Player/Actions/IA_PrimaryFire.IA_PrimaryFire"));
if (Fire.Succeeded()) { FireAction = Fire.Object; }

// AddInputBindings
void AHP_MonVehicule::AddInputBindings(UInputComponent* PawnInput)
{
    Super::AddInputBindings(PawnInput);
    if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(PawnInput))
    {
        Enhanced->BindAction(FireAction, ETriggerEvent::Started,   this, &AHP_MonVehicule::OnFirePressed);
        Enhanced->BindAction(FireAction, ETriggerEvent::Completed, this, &AHP_MonVehicule::OnFireReleased);
        Enhanced->BindAction(FireAction, ETriggerEvent::Canceled,  this, &AHP_MonVehicule::OnFireReleased);
    }
}
```

**`Build.cs`** : ajouter `"EnhancedInput"` aux `PublicDependencyModuleNames`. Sans lui, `InputCore`
seul laisse le lien échouer sur `Z_Construct_UClass_UInputAction_NoRegister`.

## Étape 3 — viser depuis la caméra du pilote

```cpp
const FRotator Desired = (GetDriver()->GetController()->GetControlRotation()
                          - GetActorRotation()).GetNormalized();
```

La soustraction met la visée **dans le repère du véhicule** : c'est ce qui la garde juste quand
l'objet est posé de travers sur une pente. Puis on interpole (`FMath::FixedTurn`) au lieu de poser
l'angle : une tête qui saute sur la souris n'a aucune inertie, donc aucune contrainte de jeu.

## Étape 4 — la chaîne descriptor / recipe / schematic

```cpp
UCLASS()
class UHP_MonVehiculeDescriptor : public UFGVehicleDescriptor { /*...*/ };

// constructeur
mVehicleClass = AHP_MonVehicule::StaticClass();
mDisplayName  = ...;
mCategory     = /* BC_Organization ou autre — OBLIGATOIRE, piège n°3 */;
mSmallIcon    = ...;  mPersistentBigIcon = ...;
```

Recipe et Schematic sont **exactement** ceux d'un bâtiment (produit le descriptor, `mProducedIn`
contient `BP_BuildGun`, l'unlock est une sous-classe de `UFGUnlockRecipe`). Voir la chaîne détaillée
dans le skill `satisfactory-buildable-cpp`.

## Les quatre pièges — chacun payé au moins une fois

### 1. `mHologramClass` nul = crash au clic dans le menu

**Symptôme** : `EXCEPTION_ACCESS_VIOLATION reading address 0x0000000000000038`, pile
`UMG → VM Blueprint → FactoryGame`. **Aucun log côté mod.**

**Cause** : `UFGVehicleDescriptor` va chercher l'hologramme dans le CDO du véhicule
(`AFGVehicle::mHologramClass`). Nul → déréférencement d'une `UClass` nulle côté UI.

**Correctif** : `mHologramClass = AFGVehicleHologram::StaticClass();` dans le constructeur.
C'est le même piège que sur les buildables, et il se rejoue à l'identique ici.

### 2. `ConstructorHelpers` hors constructeur

Compile, et **plante au chargement**. Tout `FObjectFinder`/`FClassFinder` va dans le constructeur ;
le résultat se garde dans un `UPROPERTY()` pour être utilisé plus tard (ex. l'`UInputAction` qu'on
lie dans `AddInputBindings`).

### 3. Catégorie de menu absente

Un descriptor sans `mCategory` n'a nulle part où s'afficher. L'objet est débloqué, la recette
existe, et le joueur ne le trouve jamais.

### 4. Un paramètre nommé comme un membre d'`AActor`

`AddInputBindings(UInputComponent* InputComponent)` masque `AActor::InputComponent` : **clang laisse
passer, MSVC refuse** (C4458, warnings-as-errors). Le build éditeur est vert, le **ship** échoue en
`ExitCode=6`. Nommer `PawnInput`. Voir [../../CLAUDE.md](../../CLAUDE.md) et le triage alpakit.

## Vérifier en jeu

1. l'objet apparaît dans le menu de construction, avec son icône ;
2. **cliquer la vignette ne crashe pas** (piège n°1) ;
3. l'hologramme se pose, l'objet apparaît ;
4. E dessus → le joueur est assis, caméra en 3ᵉ personne ;
5. la visée suit la souris ;
6. la touche de sortie rend la main **et le joueur n'est pas dans le décor** ;
7. le démontage rend les ressources.

## Pour aller plus loin

- `Source/FactoryGame/Public/FGDriveablePawn.h` — tout ce que la base offre ; à lire avant d'écrire.
- `Source/FactoryGame/Public/FGVehicle.h` — `mHologramClass`, les interfaces, la significance.
- `Source/FactoryGame/Public/Hologram/FGVehicleHologram.h` — `ConstructVehicle()`.
- `Content/FactoryGame/Inputs/Vehicles/` — les actions véhicule du jeu, réutilisables telles quelles.
- Implémentation de référence : `Source/HostilePlanet/*/Turrets/HP_CrankTurret.*`.
