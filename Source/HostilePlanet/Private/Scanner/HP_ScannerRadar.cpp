#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Resources/FGItemDescriptor.h"

#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Patching/NativeHookManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPScanner, Log, All);

namespace
{
	EHP_RadarMode GMode = EHP_RadarMode::Off;
	FString GLastProbe;

	/** Secondes accumulées depuis le dernier relevé : la sonde parle à 1 Hz, pas à 120. */
	float GSinceReport = 0.f;

	/** Ticks du scanner et peintures d'écran depuis le dernier relevé. */
	int32 GTicks = 0;
	int32 GPaints = 0;

	/** Dernière taille d'écran vue à la peinture — la seule mesure fiable de la surface à couvrir. */
	int32 GLastWidth = 0;
	int32 GLastHeight = 0;

	// --- Palette du cadran -------------------------------------------------------
	// Le vert phosphore d'un tube : c'est la convention du radar, et surtout ça ne se confond avec
	// rien dans Satisfactory, où tout est orange.
	const FLinearColor RadarColScreen(0.01f, 0.04f, 0.02f, 1.f);
	const FLinearColor RadarColGrid(0.10f, 0.45f, 0.22f, 1.f);
	const FLinearColor RadarColGridBright(0.16f, 0.70f, 0.34f, 1.f);
	const FLinearColor RadarColSweep(0.45f, 1.00f, 0.60f, 1.f);
	const FLinearColor RadarColText(0.55f, 1.00f, 0.70f, 1.f);

	FString DescribeDescriptor(TSubclassOf<UFGItemDescriptor> Descriptor)
	{
		return Descriptor ? Descriptor->GetName() : FString(TEXT("aucune"));
	}

	/** Un cercle, en segments : le canvas ne sait pas tracer d'arc, il sait tracer des lignes. */
	void DrawCircle(UCanvas* Canvas, const FVector2D& Center, float Radius,
		const FLinearColor& Color, float Thickness = 1.f, int32 Segments = 48)
	{
		const float Step = 2.f * PI / Segments;
		FVector2D Previous(Center.X + Radius, Center.Y);
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const float Angle = Step * Index;
			const FVector2D Point(Center.X + FMath::Cos(Angle) * Radius,
				Center.Y + FMath::Sin(Angle) * Radius);
			Canvas->K2_DrawLine(Previous, Point, Thickness, Color);
			Previous = Point;
		}
	}

	/**
	 * Le cadran, sur TOUTE la surface de l'écran.
	 *
	 * Le fond est OPAQUE et couvre tout : c'est ce qui efface l'écran du jeu — son panneau orange,
	 * sa bannière FICSIT et l'icône ronde du centre. Un fond translucide laisserait ces trois
	 * choses transparaître et le cadran serait illisible.
	 */
	void PaintDial(AFGObjectScanner* Scanner, UCanvas* Canvas, float W, float H)
	{
		const FVector2D Center(W * 0.5f, H * 0.5f);
		const float Radius = FMath::Min(W, H) * 0.5f - 6.f;

		// Texture nulle = `GWhiteTexture` côté moteur : c'est le rectangle plein du canvas.
		Canvas->K2_DrawTexture(nullptr, FVector2D::ZeroVector, FVector2D(W, H), FVector2D::ZeroVector,
			FVector2D::UnitVector, RadarColScreen, BLEND_Opaque);

		// Trois anneaux : trois graduations de distance, la lecture d'un radar tient à ça.
		DrawCircle(Canvas, Center, Radius, RadarColGridBright, 2.f);
		DrawCircle(Canvas, Center, Radius * 0.66f, RadarColGrid);
		DrawCircle(Canvas, Center, Radius * 0.33f, RadarColGrid);

		// La croix des axes, coupée au centre : le porteur est au milieu, pas une ligne.
		Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y - Radius), FVector2D(Center.X, Center.Y - 5.f), 1.f, RadarColGrid);
		Canvas->K2_DrawLine(FVector2D(Center.X, Center.Y + 5.f), FVector2D(Center.X, Center.Y + Radius), 1.f, RadarColGrid);
		Canvas->K2_DrawLine(FVector2D(Center.X - Radius, Center.Y), FVector2D(Center.X - 5.f, Center.Y), 1.f, RadarColGrid);
		Canvas->K2_DrawLine(FVector2D(Center.X + 5.f, Center.Y), FVector2D(Center.X + Radius, Center.Y), 1.f, RadarColGrid);

		// Le porteur : un point au centre, celui autour duquel tout le reste a un sens.
		Canvas->K2_DrawTexture(nullptr, Center - FVector2D(2.f, 2.f), FVector2D(4.f, 4.f),
			FVector2D::ZeroVector, FVector2D::UnitVector, RadarColSweep, BLEND_Opaque);

		// Le balayage : un tour toutes les deux secondes. Il ne révèle rien pour l'instant — il
		// dit que l'appareil VIT, ce qu'un cadran figé ne saurait pas dire.
		const UWorld* World = Scanner->GetWorld();
		const float Now = World ? World->GetTimeSeconds() : 0.f;
		const float Angle = FMath::Fmod(Now, 2.f) / 2.f * 2.f * PI;
		Canvas->K2_DrawLine(Center,
			Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, 2.f, RadarColSweep);

		if (UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr)
		{
			Canvas->K2_DrawText(Font, TEXT("HP RADAR"), FVector2D(6.f, 4.f), FVector2D(1.f, 1.f), RadarColText);
			Canvas->K2_DrawText(Font, TEXT("100 m"), FVector2D(6.f, H - 16.f), FVector2D(1.f, 1.f), RadarColGridBright);
		}
	}
}

void FHP_ScannerRadar::RegisterHooks()
{
	// La doc SML est formelle : poser des hooks au temps de l'éditeur a un comportement
	// imprévisible et peut empêcher l'éditeur de s'ouvrir. `if (!WITH_EDITOR)` plutôt qu'un `#if` :
	// les erreurs de compilation restent visibles en build éditeur.
	if (!WITH_EDITOR)
	{
		// La sonde. `Tick` est VIRTUEL : macro UOBJECT, qui passe le CDO comme instance témoin
		// pour retrouver l'entrée de vtable — `SUBSCRIBE_METHOD` n'attraperait pas les appels qui
		// passent par la table (même leçon que `GetProductionCycleTime`, HP_IntegrityHooks.cpp).
		SUBSCRIBE_UOBJECT_METHOD_AFTER(AFGObjectScanner, Tick,
			[](AFGObjectScanner* Self, float DeltaTime)
			{
				FHP_ScannerRadar::OnScannerTick(Self, DeltaTime);
			});

		// LE DESSIN. `PaintScannerScreen` est un `BlueprintImplementableEvent` : le corps est dans
		// un Blueprint du jeu, mais son AMORCE C++ (celle qui appelle `ProcessEvent`) est une
		// fonction ordinaire, donc hookable. En *after*, on récupère la main sur le canvas du jeu
		// une fois qu'il a fini de peindre — et on peut donc le recouvrir entièrement.
		SUBSCRIBE_METHOD_AFTER(AFGObjectScanner::PaintScannerScreen,
			[](AFGObjectScanner* Self, UCanvas* Canvas, int32 Width, int32 Height)
			{
				FHP_ScannerRadar::OnPaintScreen(Self, Canvas, Width, Height);
			});
	}
}

void FHP_ScannerRadar::SetMode(EHP_RadarMode Mode)
{
	GMode = Mode;
	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
}

EHP_RadarMode FHP_ScannerRadar::GetMode()
{
	return GMode;
}

FString FHP_ScannerRadar::GetLastProbe()
{
	return GLastProbe;
}

void FHP_ScannerRadar::OnPaintScreen(AFGObjectScanner* Scanner, UCanvas* Canvas, int32 Width, int32 Height)
{
	if (GMode != EHP_RadarMode::Mire || !IsValid(Scanner) || !Canvas || Width <= 0 || Height <= 0)
	{
		return;
	}

	GLastWidth = Width;
	GLastHeight = Height;
	++GPaints;

	// Le canvas est déjà ouvert par le jeu (il est en train de peindre sa render target) : on
	// dessine dessus directement, sans Begin/EndDrawCanvasToRenderTarget — les ouvrir ici
	// écraserait le contexte de rendu en cours.
	PaintDial(Scanner, Canvas, static_cast<float>(Width), static_cast<float>(Height));
}

void FHP_ScannerRadar::OnScannerTick(AFGObjectScanner* Scanner, float DeltaTime)
{
	if (GMode == EHP_RadarMode::Off || !IsValid(Scanner))
	{
		return;
	}

	// ⚠️ Un hook natif est posé sur le PROCESSUS : il se déclenche pour tous les mondes, y compris
	// un serveur dédié ou une session PIE. Sans monde ni viewport, il n'y a pas d'écran à peindre.
	const UWorld* World = Scanner->GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	// Les deux membres privés qu'on lit, et la raison de la déclaration `Friend`.
	const UCanvasRenderTarget2D* RT = Scanner->mScreenCanvasRenderTarget2D;
	const TSubclassOf<UFGItemDescriptor> Descriptor = Scanner->mCurrentScannableDescriptor;

	++GTicks;

	if ((GSinceReport += DeltaTime) < 1.f)
	{
		return;
	}

	// « Combien de peintures par seconde » est LE chiffre utile : à 0, le Blueprint du jeu
	// n'appelle pas PaintScannerScreen et notre dessin n'a aucun point d'accroche.
	GLastProbe = RT
		? FString::Printf(TEXT("RT %dx%d | ecran peint %dx%d | cible: %s | %d tick/s | %d peinture/s"),
			RT->SizeX, RT->SizeY, GLastWidth, GLastHeight, *DescribeDescriptor(Descriptor), GTicks, GPaints)
		: FString::Printf(TEXT("PAS DE RENDER TARGET | cible: %s | %d tick/s | %d peinture/s"),
			*DescribeDescriptor(Descriptor), GTicks, GPaints);

	UE_LOG(LogHPScanner, Log, TEXT("[HP] scanner: %s"), *GLastProbe);

	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
}
