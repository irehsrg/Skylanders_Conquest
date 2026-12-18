// Skylanders Conquest - Settings screen

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Scalability.h"
#include "SkylandersSettingsWidget.generated.h"

class UButton;
class UHorizontalBox;
class UScrollBox;
class USlider;
class UTextBlock;
class UWidget;
class UWidgetSwitcher;

/** Fired when the screen closes, so whoever opened it can restore itself. */
DECLARE_DELEGATE(FOnSkylandersSettingsClosed);

/**
 * One control on the settings screen (a cycling option, a slider or a tab).
 * UMG's click / value delegates are dynamic and carry no "which widget" context,
 * so each control gets one of these as its delegate target and the behaviour is
 * supplied as closures - the screen is then a list of rows instead of one
 * UFUNCTION per option.
 */
UCLASS()
class USkylandersSettingRow : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY() UButton* PrevBtn = nullptr;
	UPROPERTY() UButton* NextBtn = nullptr;
	UPROPERTY() USlider* Slider = nullptr;
	UPROPERTY() UTextBlock* ValueText = nullptr;

	// Cycling option: Step(-1 / +1) moves to the neighbouring choice, GetText names the current one
	TFunction<void(int32)> Step;
	TFunction<FString()> GetText;

	// Slider: reads / writes the setting, Format turns a value into the readout
	TFunction<float()> GetValue;
	TFunction<void(float)> SetValue;
	TFunction<FString(float)> Format;

	/** Runs after the player changed this row (not after Refresh). */
	TFunction<void()> OnChanged;

	/** Pulls the current setting back into the control. */
	void Refresh();

	UFUNCTION() void HandlePrev();
	UFUNCTION() void HandleNext();
	UFUNCTION() void HandleSlider(float NewValue);
};

/**
 * Code-built settings screen, shared by the front-end menu and the in-match
 * pause menu. SMITE-style: a row of tabs (GAMEPLAY / CAMERA / CONTROLS / AUDIO /
 * VIDEO / INTERFACE), one scrolling page each. Video options stage into
 * UGameUserSettings and commit on APPLY; everything else takes effect
 * immediately and saves on close.
 */
UCLASS()
class SKYLANDERS_CONQUEST_API USkylandersSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	FOnSkylandersSettingsClosed OnClosed;

private:
	/** Every control's delegate target; also what RefreshAll walks. */
	UPROPERTY() TArray<USkylandersSettingRow*> Rows;

	UPROPERTY() UHorizontalBox* TabBar = nullptr;
	UPROPERTY() UWidgetSwitcher* Pages = nullptr;
	UPROPERTY() TArray<UButton*> TabButtons;
	UPROPERTY() UTextBlock* StatusText = nullptr;
	UPROPERTY() UButton* ApplyBtn = nullptr;

	/** Index into TabButtons / Pages; VideoTab is the one whose changes are staged. */
	int32 ActiveTab = 0;
	int32 VideoTab = INDEX_NONE;

	/** Selectable resolutions, ascending. Filled from the display's supported modes. */
	TArray<FIntPoint> Resolutions;

	/** True when a video option was changed but APPLY has not been pressed. */
	bool bVideoDirty = false;

	// Video values as of the last APPLY (or of opening the screen). BACK restores
	// these directly: UGameUserSettings::LoadSettings only rolls back properties
	// the ini actually contains, which silently leaves untouched ones changed.
	FIntPoint InitialResolution = FIntPoint::ZeroValue;
	int32 InitialWindowMode = 0;
	bool bInitialVSync = false;
	float InitialFrameRateLimit = 0.0f;
	Scalability::FQualityLevels InitialQuality;

	// ---- Page building ----
	UScrollBox* AddPage(const FString& TabName);
	void AddToPage(UScrollBox* Page, UWidget* W, float VPad = 4.0f);
	UHorizontalBox* MakeLabelledLine(const FString& Label);
	void AddHeader(UScrollBox* Page, const FString& Text);
	void AddNote(UScrollBox* Page, const FString& Text);
	void AddKeyLine(UScrollBox* Page, const FString& Action, const FString& Keys);
	void AddCycle(UScrollBox* Page, const FString& Label, TFunction<FString()> GetText, TFunction<void(int32)> Step);
	void AddToggle(UScrollBox* Page, const FString& Label, TFunction<bool()> Get, TFunction<void(bool)> Set);
	void AddSlider(UScrollBox* Page, const FString& Label, float Min, float Max, float StepSize,
		TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FString(float)> Format);

	void BuildGameplayPage();
	void BuildCameraPage();
	void BuildControlsPage();
	void BuildAudioPage();
	void BuildVideoPage();
	void BuildInterfacePage();

	void SelectTab(int32 Index);
	void RestoreActiveTabDefaults();

	void CaptureVideoSnapshot();
	void RestoreVideoSnapshot();
	void BuildResolutionList();
	void RefreshAll();
	void RefreshStatus();
	void Close();

	/** Pushes the camera settings onto the live pawn (no-op in the front end). */
	void ApplyCameraToPawn();

	UFUNCTION() void OnDefaultsClicked();
	UFUNCTION() void OnApplyClicked();
	UFUNCTION() void OnBackClicked();
};
