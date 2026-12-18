// Skylanders Conquest - Game Mode Implementation

#include "SkylandersGameMode.h"
#include "SkylandersCharacter.h"
#include "SkylandersGameInstance.h"
#include "SkylandersSmokeTest.h"
#include "SkylandersSoundLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarSkySkipMenu(
	TEXT("sky.SkipMenu"), 0,
	TEXT("0: a match started without visiting the main menu redirects to it.\n")
	TEXT("1: skip the redirect for the NEXT match start only (auto-resets to 0).\n")
	TEXT("2: always skip (quick iteration)."),
	ECVF_Default);

void ASkylandersGameMode::StartPlay()
{
	USkylandersGameInstance* GI = GetGameInstance<USkylandersGameInstance>();
	if (GI && !GI->bFrontEndSatisfied && !USkylandersSmokeTestSubsystem::IsRunning())
	{
		const int32 Skip = CVarSkySkipMenu.GetValueOnGameThread();
		if (Skip == 1)
		{
			CVarSkySkipMenu->Set(0, ECVF_SetByConsole); // one-shot: can't leak into the next Play
		}
		GI->bFrontEndSatisfied = true; // set first: a redirect loop is impossible
		if (Skip == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("Match started without the front-end; redirecting to MainMenu (sky.SkipMenu 1 or -SkyNoMenu to bypass)"));
			UGameplayStatics::OpenLevel(this, TEXT("MainMenu"));
			return; // skip Super: no actor BeginPlay, so the map is not built for one throwaway frame
		}
	}
	Super::StartPlay();
	SkylandersSound::StartMusic(this, TEXT("music_match"));
}

ASkylandersGameMode::ASkylandersGameMode()
{
	// Don't hardcode default pawn - let it be set in blueprint or project settings
	// DefaultPawnClass can be set in the editor
}

UClass* ASkylandersGameMode::GetDefaultPawnClassForController_Implementation(AController* InController)
{
	// Character picked on the main menu (persists across level travel)
	USkylandersGameInstance* GI = GetGameInstance<USkylandersGameInstance>();
	UE_LOG(LogTemp, Warning, TEXT("GetDefaultPawnClassForController: GI=%s Selected=%s"),
		GI ? *GI->GetClass()->GetName() : TEXT("NULL"),
		GI ? *GI->SelectedCharacterID.ToString() : TEXT("-"));
	if (GI)
	{
		if (TSubclassOf<ASkylandersCharacter> Selected = GI->ResolveSelectedCharacterClass())
		{
			UE_LOG(LogTemp, Warning, TEXT("  -> spawning %s"), *Selected->GetName());
			return Selected;
		}
	}
	// Trigger Happy (BP default pawn set in BP_SkylandersGameMode)
	return Super::GetDefaultPawnClassForController_Implementation(InController);
}
