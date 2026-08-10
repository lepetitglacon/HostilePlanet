#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Resources/FGItemDescriptor.h"

#include "Engine/Canvas.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/Engine.h"
#include "Kismet/KismetRenderingLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPScanner, Log, All);

namespace
{
	EHP_RadarMode GMode = EHP_RadarMode::Off;
	FString GLastProbe;

	/** Secondes accumulées depuis le dernier relevé : la sonde parle à 1 Hz, pas à 120. */
	float GSinceReport = 0.f;

	/** Ticks reçus depuis le dernier relevé — dit à quelle fréquence le scanner vit réellement. */
	int32 GTicks = 0;

	/** Mires peintes depuis le dernier relevé, et combien ont été effacées avant le tick suivant. */
	int32 GPaints = 0;
	int32 GOverwrites = 0;

	/** Le pixel témoin : peint en (2,2), relu au tour suivant. Voir `Mire` dans l'énumération. */
	constexpr int32 WitnessX = 2;
	constexpr int32 WitnessY = 2;
	const FLinearColor WitnessColor(1.f, 0.f, 1.f, 1.f); // magenta : aucune chance de le confondre

	/** Vrai si un pixel relu est encore notre témoin (tolérance : la RT peut être en 8 bits sRGB). */
	bool IsWitness(const FColor& Pixel)
	{
		return Pixel.R > 200 && Pixel.G < 60 && Pixel.B > 200;
	}

	FString DescribeDescriptor(TSubclassOf<UFGItemDescriptor> Descriptor)
	{
		return Descriptor ? Descriptor->GetName() : FString(TEXT("aucune"));
	}

	/**
	 * La mire : un cadre, une croix, un balayage qui tourne, et le pixel témoin. Tout ce qui bouge
	 * est utile — un écran figé ne dit pas si on peint à 60 Hz ou une fois pour toutes.
	 */
	void PaintMire(AFGObjectScanner* Scanner, UCanvasRenderTarget2D* RT)
	{
		UCanvas* Canvas = nullptr;
		FVector2D Size = FVector2D::ZeroVector;
		FDrawToRenderTargetContext Context;

		UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(Scanner, RT, Canvas, Size, Context);
		if (Canvas)
		{
			const float W = Size.X;
			const float H = Size.Y;
			const FVector2D Center(W * 0.5f, H * 0.5f);
			const float Radius = FMath::Min(W, H) * 0.45f;

			// Fond opaque : on veut savoir si NOTRE dessin tient, pas admirer celui du jeu au
			// travers. Un fond translucide rendrait le verdict illisible.
			Canvas->K2_DrawTexture(nullptr, FVector2D::ZeroVector, Size, FVector2D::ZeroVector,
				FVector2D::UnitVector, FLinearColor(0.02f, 0.05f, 0.04f, 1.f), BLEND_Opaque);

			Canvas->K2_DrawBox(FVector2D(1.f, 1.f), FVector2D(W - 2.f, H - 2.f), 2.f,
				FLinearColor(0.2f, 1.f, 0.4f, 1.f));

			Canvas->K2_DrawLine(FVector2D(Center.X, 6.f), FVector2D(Center.X, H - 6.f), 1.f,
				FLinearColor(0.15f, 0.5f, 0.25f, 1.f));
			Canvas->K2_DrawLine(FVector2D(6.f, Center.Y), FVector2D(W - 6.f, Center.Y), 1.f,
				FLinearColor(0.15f, 0.5f, 0.25f, 1.f));

			// Le balayage : un tour toutes les deux secondes, sur l'horloge du jeu.
			const UWorld* World = Scanner->GetWorld();
			const float Now = World ? World->GetTimeSeconds() : 0.f;
			const float Angle = FMath::Fmod(Now, 2.f) / 2.f * 2.f * PI;
			Canvas->K2_DrawLine(Center,
				Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, 2.f,
				FLinearColor(0.4f, 1.f, 0.6f, 1.f));

			if (UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr)
			{
				Canvas->K2_DrawText(Font, TEXT("HP MIRE"), FVector2D(8.f, 6.f),
					FVector2D(1.f, 1.f), FLinearColor(0.5f, 1.f, 0.7f, 1.f));
			}

			// Le témoin, en dernier : c'est lui qu'on relira au tick suivant.
			Canvas->K2_DrawTexture(nullptr, FVector2D(WitnessX, WitnessY), FVector2D(3.f, 3.f),
				FVector2D::ZeroVector, FVector2D::UnitVector, WitnessColor, BLEND_Opaque);
		}
		UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(Scanner, Context);

		++GPaints;
	}
}

void FHP_ScannerRadar::SetMode(EHP_RadarMode Mode)
{
	GMode = Mode;
	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
	GOverwrites = 0;
}

EHP_RadarMode FHP_ScannerRadar::GetMode()
{
	return GMode;
}

FString FHP_ScannerRadar::GetLastProbe()
{
	return GLastProbe;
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

	// Les deux membres privés qu'on lit, et la seule raison de la déclaration `Friend`.
	UCanvasRenderTarget2D* RT = Scanner->mScreenCanvasRenderTarget2D;
	const TSubclassOf<UFGItemDescriptor> Descriptor = Scanner->mCurrentScannableDescriptor;

	++GTicks;

	// Le verdict : notre témoin est-il encore là APRÈS une frame entière du jeu ? La relecture
	// force une synchronisation GPU — hors de question à chaque frame, d'où le 1 Hz.
	const bool bReport = (GSinceReport += DeltaTime) >= 1.f;
	if (bReport && GMode == EHP_RadarMode::Mire && RT && GPaints > 0)
	{
		const FColor Pixel = UKismetRenderingLibrary::ReadRenderTargetPixel(Scanner, RT, WitnessX, WitnessY);
		if (!IsWitness(Pixel))
		{
			++GOverwrites;
		}
	}

	if (GMode == EHP_RadarMode::Mire && RT)
	{
		PaintMire(Scanner, RT);
	}

	if (!bReport)
	{
		return;
	}

	GLastProbe = RT
		? FString::Printf(TEXT("RT %dx%d | cible: %s | %d tick/s | %d peint | temoin %s"),
			RT->SizeX, RT->SizeY, *DescribeDescriptor(Descriptor), GTicks, GPaints,
			GOverwrites > 0 ? TEXT("EFFACE (le jeu repeint apres nous)") : TEXT("intact"))
		: FString::Printf(TEXT("PAS DE RENDER TARGET | cible: %s | %d tick/s"),
			*DescribeDescriptor(Descriptor), GTicks);

	UE_LOG(LogHPScanner, Log, TEXT("[HP] scanner: %s"), *GLastProbe);

	GSinceReport = 0.f;
	GTicks = 0;
	GPaints = 0;
	GOverwrites = 0;
}
