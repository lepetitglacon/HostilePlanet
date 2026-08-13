# Créer un véhicule pilotable (objet sur lequel le joueur monte)

> ## ⚠️ LIRE CECI AVANT DE SUIVRE CETTE RECETTE
>
> **Le chemin `AFGVehicle` a été ABANDONNÉ sur ce projet (2026-08-12), après une journée d'essais.**
> Sa caméra n'a jamais fonctionné, et la cause est structurelle : les `.cpp` de FactoryGame livrés
> avec le starter SML sont des **stubs** (`void AFGDriveablePawn::CalcCamera(...){ }`, `DriverEnter`
> qui rend `bool()`), le vrai code vit dans le binaire du jeu, et les véhicules vanilla branchent
> leur caméra depuis une **coquille Blueprint** (`SpringArm_GEN_VARIABLE` et `Camera_GEN_VARIABLE`
> dans `BP_Explorer`). Le comportement du système véhicule est donc **indevinable depuis les
> sources** — on ne peut que le copier depuis un asset, pas le déduire.
>
> **Si ton objet n'a pas besoin de rouler**, ne prends pas ce chemin : un `AFGBuildable` sur lequel
> le joueur « monte » coûte quatre fois moins cher et n'a aucun de ces pièges. Voir
> [poste-de-tir-sans-vehicule.md](poste-de-tir-sans-vehicule.md).
>
> **Si tu as vraiment besoin d'un véhicule** : passe par une coquille Blueprint dès le départ, comme
> le jeu. Le C++ seul ne suffira pas pour la caméra.
>
> Ce qui suit reste exact et utile — chaîne de construction, hologramme, entrées, pièges — mais
> n'a jamais été mené jusqu'à un véhicule qui marche.

> **Objectif** : un objet posable à la build gun, sur lequel le joueur **monte** (touche E), qu'il
> **pilote en 3ᵉ personne**, et dont il **ressort** proprement. Entièrement en C++.
> **Statut** : ABANDONNÉ — la caméra n'a jamais fonctionné (voir l'encadré ci-dessus).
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

Dans le constructeur, cinq blocs — dont **deux mortels** (la racine et l'hologramme) :

```cpp
// 1. LA RACINE EXISTE DÉJÀ. AFGVehicle crée `mMesh` (sous-objet « VehicleMesh ») et en fait sa
//    racine. On s'y ACCROCHE — on ne le recrée pas, on ne le remplace pas (piège n°2).
USceneComponent* VehicleRoot = mMesh ? static_cast<USceneComponent*>(mMesh) : GetRootComponent();

BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
BaseMesh->SetMobility(EComponentMobility::Movable);
BaseMesh->SetupAttachment(VehicleRoot);

// 2. ⚠️ MORTEL SI ABSENT — voir « Les pièges », piège n°1.
mHologramClass = AFGVehicleHologram::StaticClass();

// 3. Le pawn ne pivote PAS avec la souris (APawn a bUseControllerRotationYaw à true par défaut).
bUseControllerRotationYaw = false;
bUseControllerRotationPitch = false;
bUseControllerRotationRoll = false;

// 4. La caméra 3ᵉ personne : c'est la raison d'être du chemin véhicule.
CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
CameraArm->SetupAttachment(BaseMesh);
CameraArm->TargetArmLength = 500.f;
CameraArm->bUsePawnControlRotation = true; // la souris pilote le bras
CameraArm->bDoCollisionTest = true;        // la caméra ne traverse pas le décor
Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName); // ⚠️ LE SOCKET (piège n°5)
Camera->bUsePawnControlRotation = false;   // c'est le bras qui tourne

// ⚠️ ET ON LES DÉCLARE AU PAWN, sinon elles ne servent à rien (piège n°5).
mSpringArmComponent = CameraArm;
mCameraComponent = Camera;

// 5. Le pilote.
mShouldAttachDriver = true;
mIsDriverVisible = true;
mDriverExitOffset = FVector(0.f, 200.f, 100.f); // on ressort SUR LE CÔTÉ

// 6. Les entrées : le contexte véhicule du jeu, qui apporte la touche de sortie.
static ConstructorHelpers::FObjectFinder<UInputMappingContext> Ctx(
    TEXT("/Game/FactoryGame/Inputs/Vehicles/Context/MC_Vehicles.MC_Vehicles"));
if (Ctx.Succeeded()) { mMappingContext = Ctx.Object; }

SetReplicates(true);
```

## Étape 2 — les entrées, **rotation caméra comprise**

> ⚠️ **La souris ne tourne PAS toute seule.** Le regard est branché par le *personnage* du joueur.
> Dès qu'on possède un autre pawn, ce branchement disparaît : on monte sur le véhicule et on est
> aveugle. **Un véhicule doit relier `IA_LookAxis` lui-même.** C'est le bug le plus déroutant du
> lot, parce que tout le reste marche.

On se branche sur les actions **du joueur** (il utilisera ses propres touches, remapping compris)
plutôt que d'inventer des actions à nous :

```cpp
// Constructeur — et NULLE PART AILLEURS (piège n°3)
static ConstructorHelpers::FObjectFinder<UInputAction> Fire(
    TEXT("/Game/FactoryGame/Inputs/Player/Actions/IA_PrimaryFire.IA_PrimaryFire"));
if (Fire.Succeeded()) { FireAction = Fire.Object; }

static ConstructorHelpers::FObjectFinder<UInputAction> Look(
    TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_LookAxis.IA_LookAxis"));
if (Look.Succeeded()) { LookAction = Look.Object; }

// AddInputBindings
void AHP_MonVehicule::AddInputBindings(UInputComponent* PawnInput)
{
    Super::AddInputBindings(PawnInput);
    if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(PawnInput))
    {
        Enhanced->BindAction(FireAction, ETriggerEvent::Started,   this, &AHP_MonVehicule::OnFirePressed);
        Enhanced->BindAction(FireAction, ETriggerEvent::Completed, this, &AHP_MonVehicule::OnFireReleased);
        Enhanced->BindAction(FireAction, ETriggerEvent::Canceled,  this, &AHP_MonVehicule::OnFireReleased);
        Enhanced->BindAction(LookAction, ETriggerEvent::Triggered, this, &AHP_MonVehicule::OnLook);
    }
}

void AHP_MonVehicule::OnLook(const FInputActionValue& Value)
{
    // On alimente la rotation du CONTRÔLEUR : c'est elle que suit le bras de caméra
    // (bUsePawnControlRotation) et c'est elle que lit la visée.
    const FVector2D Look = Value.Get<FVector2D>();
    AddControllerYawInput(Look.X);
    AddControllerPitchInput(-Look.Y); // si l'axe vertical part à l'envers, c'est CE signe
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

## Les pièges — chacun payé au moins une fois

### 1. `mHologramClass` nul = crash au clic dans le menu

**Symptôme** : `EXCEPTION_ACCESS_VIOLATION reading address 0x0000000000000038`, pile
`UMG → VM Blueprint → FactoryGame`. **Aucun log côté mod.**

**Cause** : `UFGVehicleDescriptor` va chercher l'hologramme dans le CDO du véhicule
(`AFGVehicle::mHologramClass`). Nul → déréférencement d'une `UClass` nulle côté UI.

**Correctif** : `mHologramClass = AFGVehicleHologram::StaticClass();` dans le constructeur.
C'est le même piège que sur les buildables, et il se rejoue à l'identique ici.

### 2. Toucher à `mMesh` — dans un sens comme dans l'autre

`AFGVehicle` **crée déjà** son mesh squelettique (`mMesh`, sous-objet « VehicleMesh ») et en fait sa
racine. Deux erreurs opposées, deux symptômes très différents :

| Erreur | Symptôme |
|---|---|
| **Le recréer** (`CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("VehicleMesh"))`) | **Cook fatal** : `Default subobject SkeletalMeshComponent VehicleMesh already exists`. Le ship s'arrête ; le build éditeur, lui, passait. |
| **Lui voler la racine** (`RootComponent = <notre mesh>`) | **Silencieux.** `mMesh` devient orphelin, donc à l'origine du monde. Les matériaux de construction volent vers **(0,0,0)** et le pilote s'attache à côté du véhicule — c'est `GetMesh()` que le jeu utilise pour l'effet de build et pour asseoir le pilote. |

**La règle** : on *accroche* ses composants à `mMesh`, on ne le remplace jamais.

```cpp
USceneComponent* VehicleRoot = mMesh ? static_cast<USceneComponent*>(mMesh) : GetRootComponent();
MonMesh->SetupAttachment(VehicleRoot);
```

### 3. `ConstructorHelpers` hors constructeur

Compile, et **plante au chargement**. Tout `FObjectFinder`/`FClassFinder` va dans le constructeur ;
le résultat se garde dans un `UPROPERTY()` pour être utilisé plus tard (ex. l'`UInputAction` qu'on
lie dans `AddInputBindings`).

### 4. Catégorie de menu absente

Un descriptor sans `mCategory` n'a nulle part où s'afficher. L'objet est débloqué, la recette
existe, et le joueur ne le trouve jamais.

### 5. La caméra 3ᵉ personne — **deux** erreurs pour le même symptôme

**Symptôme, identique dans les deux cas** : la vue se retrouve au centre de l'objet (0,0,0 local,
donc souvent *dans le sol*) et **pivote sur elle-même** au lieu d'orbiter.

**Cause A — la caméra n'est pas déclarée au pawn.** C'est la principale, et la moins devinable.
`AFGDriveablePawn` **ne cherche pas** le composant caméra de l'acteur comme le ferait un pawn
Unreal ordinaire : il tient ses propres références et c'est par elles que passe son `CalcCamera`.
Une caméra créée mais non déclarée existe, est bien placée… et n'est **jamais utilisée**.

```cpp
mSpringArmComponent = CameraArm;   // TSoftObjectPtr, protected, assignables depuis la sous-classe
mCameraComponent    = Camera;
```

**Cause B — la caméra est attachée au bras, pas à son socket.** `SetupAttachment(CameraArm)`
attache à l'**origine** du bras : `TargetArmLength` n'a plus aucun effet. Le bout du bras est un
socket nommé :

```cpp
Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);
Camera->bUsePawnControlRotation = false; // c'est le bras qui suit le contrôleur, pas la caméra
```

Les deux ensemble font perdre beaucoup de temps, parce que le bras, lui, tourne normalement : tout
*a l'air* branché.

### 6. Un paramètre nommé comme un membre d'`AActor`

`AddInputBindings(UInputComponent* InputComponent)` masque `AActor::InputComponent` : **clang laisse
passer, MSVC refuse** (C4458, warnings-as-errors). Le build éditeur est vert, le **ship** échoue en
`ExitCode=6`. Nommer `PawnInput`. Voir [../../CLAUDE.md](../../CLAUDE.md) et le triage alpakit.

## Vérifier en jeu

1. l'objet apparaît dans le menu de construction, avec son icône ;
2. **cliquer la vignette ne crashe pas** (piège n°1) ;
3. l'hologramme se pose, l'objet apparaît ;
4. **l'effet de construction part de l'objet, pas de l'horizon** (piège n°2) ;
5. E dessus → le joueur est assis, caméra en 3ᵉ personne ;
6. **la souris tourne la caméra**, et la vue **orbite** autour de l'objet au lieu de pivoter sur place (pièges n°3 et n°5) ;
7. la visée suit la souris ;
8. la touche de sortie rend la main, **le joueur n'est pas dans le décor, et sa caméra revient à
   hauteur normale** ;
9. le démontage rend les ressources.

## Pour aller plus loin

- `Source/FactoryGame/Public/FGDriveablePawn.h` — tout ce que la base offre ; à lire avant d'écrire.
- `Source/FactoryGame/Public/FGVehicle.h` — `mHologramClass`, les interfaces, la significance.
- `Source/FactoryGame/Public/Hologram/FGVehicleHologram.h` — `ConstructVehicle()`.
- `Content/FactoryGame/Inputs/Vehicles/` — les actions véhicule du jeu, réutilisables telles quelles.
- Implémentation de référence : `Source/HostilePlanet/*/Turrets/HP_CrankTurret.*`.
