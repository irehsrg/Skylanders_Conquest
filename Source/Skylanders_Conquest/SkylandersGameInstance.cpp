// Skylanders Conquest - Game Instance Implementation

#include "SkylandersGameInstance.h"
#include "SkylandersHexCharacter.h"
#include "SkylandersTreeRexCharacter.h"
#include "SkylandersSpyroCharacter.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void USkylandersGameInstance::Init()
{
	Super::Init();

	// The smoke test skips the menu (it boots straight into the match map), so
	// this is the only way it can play a kit other than the default.
	FString CharacterArg;
	// SKY_CHARACTER in the environment does the same for scripted play-in-editor
	// checks, where the editor is already running and its command line is fixed.
	const FString CharacterEnv = FPlatformMisc::GetEnvironmentVariable(TEXT("SKY_CHARACTER"));
	if (!CharacterEnv.IsEmpty()) CharacterArg = CharacterEnv;
	if ((!CharacterEnv.IsEmpty() || FParse::Value(FCommandLine::Get(), TEXT("SkyCharacter="), CharacterArg)) && !CharacterArg.IsEmpty())
	{
		SelectedCharacterID = FName(*CharacterArg);
		bFrontEndSatisfied = true; // explicit headless pick: never bounce to the menu
		UE_LOG(LogTemp, Warning, TEXT("SelectedCharacterID=%s (from -SkyCharacter)"), *CharacterArg);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("SkyNoMenu")))
	{
		bFrontEndSatisfied = true;
	}
}

TSubclassOf<ASkylandersCharacter> USkylandersGameInstance::ResolveSelectedCharacterClass() const
{
	if (SelectedCharacterID == TEXT("Hex"))
	{
		return ASkylandersHexCharacter::StaticClass();
	}
	if (SelectedCharacterID == TEXT("TreeRex"))
	{
		return ASkylandersTreeRexCharacter::StaticClass();
	}
	if (SelectedCharacterID == TEXT("Spyro"))
	{
		return ASkylandersSpyroCharacter::StaticClass();
	}
	// Trigger Happy: use the game mode's default pawn (the tuned Blueprint)
	return nullptr;
}
