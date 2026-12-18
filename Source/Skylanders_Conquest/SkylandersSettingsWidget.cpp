// Skylanders Conquest - Settings screen implementation

#include "SkylandersSettingsWidget.h"
#include "SkylandersUIStyle.h"
#include "SkylandersGameSettings.h"
#include "SkylandersCharacter.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Slider.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "InputCoreTypes.h"

// Width of the option-name column; the control fills the rest of the row.
static const float SettingsLabelWidth = 300.0f;

// ---------- Value formatting ----------

static FString WindowModeName(EWindowMode::Type Mode)
{
	switch (Mode)
	{
	case EWindowMode::Fullscreen:         return TEXT("FULLSCREEN");
	case EWindowMode::WindowedFullscreen: return TEXT("BORDERLESS");
	default:                              return TEXT("WINDOWED");
	}
}

static FString QualityName(int32 Level)
{
	switch (Level)
	{
	case 0:  return TEXT("LOW");
	case 1:  return TEXT("MEDIUM");
	case 2:  return TEXT("HIGH");
	case 3:  return TEXT("EPIC");
	case 4:  return TEXT("CINEMATIC");
	default: return TEXT("CUSTOM"); // GetOverallScalabilityLevel returns -1 when groups differ
	}
}

static FString CastModeName(int32 Mode)
{
	switch (Mode)
	{
	case ESkylandersCastMode::Normal:  return TEXT("NORMAL");
	case ESkylandersCastMode::Quick:   return TEXT("QUICK CAST");
	case ESkylandersCastMode::Instant: return TEXT("INSTANT CAST");
	default:                           return TEXT("USE GLOBAL");
	}
}

static FString PercentText(float Value)
{
	return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.0f));
}

// Neighbour of Current in a wrapping list of Count choices. A Current outside
// the list (e.g. "custom" quality, -1) enters at the first or last choice.
static int32 StepWrapped(int32 Current, int32 Dir, int32 Count)
{
	if (Count <= 0) return 0;
	if (Current < 0 || Current >= Count) return Dir >= 0 ? 0 : Count - 1;
	return (Current + (Dir >= 0 ? 1 : -1) + Count) % Count;
}

// Frame-rate caps offered, 0 = uncapped
static const float FrameLimits[] = { 30.0f, 60.0f, 90.0f, 120.0f, 144.0f, 165.0f, 240.0f, 0.0f };
static const int32 NumFrameLimits = static_cast<int32>(UE_ARRAY_COUNT(FrameLimits));

static int32 FrameLimitIndex(float Limit)
{
	for (int32 i = 0; i < NumFrameLimits; i++)
	{
		if (FMath::IsNearlyEqual(FrameLimits[i], Limit, 0.5f)) return i;
	}
	return INDEX_NONE;
}

// ---------- Row ----------

void USkylandersSettingRow::Refresh()
{
	if (Slider && GetValue)
	{
		const float Value = GetValue();
		Slider->SetValue(Value);
		if (ValueText && Format)
		{
			ValueText->SetText(FText::FromString(Format(Value)));
		}
	}
	else if (ValueText && GetText)
	{
		ValueText->SetText(FText::FromString(GetText()));
	}
}

void USkylandersSettingRow::HandlePrev()
{
	if (Step) Step(-1);
	if (OnChanged) OnChanged();
}

void USkylandersSettingRow::HandleNext()
{
	if (Step) Step(1);
	if (OnChanged) OnChanged();
}

void USkylandersSettingRow::HandleSlider(float NewValue)
{
	if (SetValue) SetValue(NewValue);
	// Only this row's readout: re-seating every slider mid-drag is wasted work
	if (ValueText && Format)
	{
		ValueText->SetText(FText::FromString(Format(NewValue)));
	}
	if (OnChanged) OnChanged();
}

// ---------- Build ----------

void USkylandersSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!WidgetTree) return;

	// Escape should back out of this screen, which needs keyboard focus.
	SetIsFocusable(true);

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsRoot"));
	WidgetTree->RootWidget = Root;

	// Dimmed backdrop - opaque enough to read over gameplay, since the pause
	// menu opens this screen on top of a live level.
	UBorder* BG = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsBG"));
	BG->SetBrushColor(SkylandersUI::OverlayBG);
	UCanvasPanelSlot* BGSlot = Root->AddChildToCanvas(BG);
	BGSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BGSlot->SetOffsets(FMargin(0));

	UTextBlock* Title = SkylandersUI::MakeTitle(WidgetTree, TEXT("SettingsTitle"), TEXT("SETTINGS"), 42, SkylandersUI::Gold);
	UCanvasPanelSlot* TitleSlot = Root->AddChildToCanvas(Title);
	TitleSlot->SetAnchors(FAnchors(0.5f, 0.1f, 0.5f, 0.1f));
	TitleSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	TitleSlot->SetAutoSize(true);

	// Panel holding the tabs and pages
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsPanel"));
	// Same rounded, rimmed panel as the HUD, shop and end screen
	Panel->SetBrush(SkylandersUI::RoundedBrush(SkylandersUI::PanelBG, 12.f, SkylandersUI::PanelOutline, 1.f));
	Panel->SetPadding(FMargin(28.f, 20.f));
	UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(FAnchors(0.5f, 0.55f, 0.5f, 0.55f));
	PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PanelSlot->SetSize(FVector2D(900.f, 700.f));
	PanelSlot->SetAutoSize(false);

	// Tabs on top, the active page scrolling in the middle, the status line and
	// RESTORE DEFAULTS / APPLY / BACK pinned underneath.
	UVerticalBox* Outer = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SettingsOuter"));
	Panel->AddChild(Outer);

	TabBar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SettingsTabs"));
	if (UVerticalBoxSlot* TabSlot = Outer->AddChildToVerticalBox(TabBar))
	{
		TabSlot->SetHorizontalAlignment(HAlign_Fill);
		TabSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
	}

	Pages = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("SettingsPages"));
	if (UVerticalBoxSlot* PagesSlot = Outer->AddChildToVerticalBox(Pages))
	{
		PagesSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		PagesSlot->SetHorizontalAlignment(HAlign_Fill);
		PagesSlot->SetVerticalAlignment(VAlign_Fill);
	}

	// The video page reads these while it is being built
	BuildResolutionList();
	CaptureVideoSnapshot();

	BuildGameplayPage();
	BuildCameraPage();
	BuildControlsPage();
	BuildAudioPage();
	BuildVideoPage();
	BuildInterfacePage();

	auto AddPinnedRow = [&](UWidget* W, float VPad)
	{
		if (UVerticalBoxSlot* S = Outer->AddChildToVerticalBox(W))
		{
			S->SetPadding(FMargin(0.f, VPad));
			S->SetHorizontalAlignment(HAlign_Fill);
		}
	};

	StatusText = SkylandersUI::MakeText(WidgetTree, TEXT("SetStatus"), TEXT(""), 14, SkylandersUI::Dim);
	AddPinnedRow(StatusText, 8.f);

	// RESTORE DEFAULTS / APPLY / BACK side by side
	UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SetActions"));

	UButton* DefaultsBtn = SkylandersUI::MakeButton(WidgetTree, TEXT("SetDefaults"), TEXT("RESTORE DEFAULTS"), 18);
	DefaultsBtn->OnClicked.AddDynamic(this, &USkylandersSettingsWidget::OnDefaultsClicked);
	if (UHorizontalBoxSlot* DefaultsSlot = Actions->AddChildToHorizontalBox(DefaultsBtn))
	{
		DefaultsSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		DefaultsSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	}

	ApplyBtn = SkylandersUI::MakeButton(WidgetTree, TEXT("SetApply"), TEXT("APPLY"), 18);
	ApplyBtn->OnClicked.AddDynamic(this, &USkylandersSettingsWidget::OnApplyClicked);
	if (UHorizontalBoxSlot* ApplySlot = Actions->AddChildToHorizontalBox(ApplyBtn))
	{
		ApplySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ApplySlot->SetPadding(FMargin(6.f, 0.f));
	}

	UButton* BackBtn = SkylandersUI::MakeButton(WidgetTree, TEXT("SetBack"), TEXT("BACK"), 18);
	BackBtn->OnClicked.AddDynamic(this, &USkylandersSettingsWidget::OnBackClicked);
	if (UHorizontalBoxSlot* BackSlot = Actions->AddChildToHorizontalBox(BackBtn))
	{
		BackSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		BackSlot->SetPadding(FMargin(6.f, 0.f, 0.f, 0.f));
	}

	AddPinnedRow(Actions, 8.f);

	RefreshAll();
	SelectTab(0);
}

// ---------- Page building helpers ----------

UScrollBox* USkylandersSettingsWidget::AddPage(const FString& TabName)
{
	const int32 Index = TabButtons.Num();

	// A tab is a row whose only job is "select page Index"
	USkylandersSettingRow* Row = NewObject<USkylandersSettingRow>(this);
	Row->NextBtn = SkylandersUI::MakeButton(WidgetTree, NAME_None, TabName, 15);
	Row->NextBtn->OnClicked.AddDynamic(Row, &USkylandersSettingRow::HandleNext);
	Row->Step = [this, Index](int32) { SelectTab(Index); };
	Rows.Add(Row);
	TabButtons.Add(Row->NextBtn);

	if (UHorizontalBoxSlot* TabSlot = TabBar->AddChildToHorizontalBox(Row->NextBtn))
	{
		TabSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TabSlot->SetPadding(FMargin(2.f, 0.f));
	}

	UScrollBox* Page = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
	Pages->AddChild(Page);
	return Page;
}

void USkylandersSettingsWidget::AddToPage(UScrollBox* Page, UWidget* W, float VPad)
{
	if (!Page || !W) return;
	if (UScrollBoxSlot* S = Cast<UScrollBoxSlot>(Page->AddChild(W)))
	{
		S->SetPadding(FMargin(0.f, VPad, 14.f, VPad)); // right gap clears the scrollbar
		S->SetHorizontalAlignment(HAlign_Fill);
	}
}

UHorizontalBox* USkylandersSettingsWidget::MakeLabelledLine(const FString& Label)
{
	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	UTextBlock* LabelText = SkylandersUI::MakeText(WidgetTree, NAME_None, Label, 17, SkylandersUI::White, ETextJustify::Left);
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(SettingsLabelWidth);
	LabelBox->AddChild(LabelText);
	if (UHorizontalBoxSlot* LabelSlot = Line->AddChildToHorizontalBox(LabelBox))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Line;
}

void USkylandersSettingsWidget::AddHeader(UScrollBox* Page, const FString& Text)
{
	UTextBlock* Header = SkylandersUI::MakeTitle(WidgetTree, NAME_None, Text, 15, SkylandersUI::Gold, ETextJustify::Left);
	AddToPage(Page, Header, 8.f);
}

void USkylandersSettingsWidget::AddNote(UScrollBox* Page, const FString& Text)
{
	UTextBlock* Note = SkylandersUI::MakeText(WidgetTree, NAME_None, Text, 13, SkylandersUI::Dim, ETextJustify::Left);
	Note->SetAutoWrapText(true);
	AddToPage(Page, Note, 2.f);
}

void USkylandersSettingsWidget::AddKeyLine(UScrollBox* Page, const FString& Action, const FString& Keys)
{
	UHorizontalBox* Line = MakeLabelledLine(Action);
	UTextBlock* KeyText = SkylandersUI::MakeText(WidgetTree, NAME_None, Keys, 17, SkylandersUI::Gold, ETextJustify::Left);
	if (UHorizontalBoxSlot* KeySlot = Line->AddChildToHorizontalBox(KeyText))
	{
		KeySlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		KeySlot->SetVerticalAlignment(VAlign_Center);
	}
	AddToPage(Page, Line, 3.f);
}

void USkylandersSettingsWidget::AddCycle(UScrollBox* Page, const FString& Label,
	TFunction<FString()> GetText, TFunction<void(int32)> Step)
{
	UHorizontalBox* Line = MakeLabelledLine(Label);

	USkylandersSettingRow* Row = NewObject<USkylandersSettingRow>(this);
	Row->GetText = MoveTemp(GetText);
	Row->Step = MoveTemp(Step);
	// One option can change what others show (overall quality moves every
	// individual quality), so a step re-reads the whole screen.
	Row->OnChanged = [this]() { RefreshAll(); };

	// [<]  CURRENT VALUE  [>]
	auto AddArrow = [&](const TCHAR* Glyph) -> UButton*
	{
		UButton* Btn = SkylandersUI::MakeButton(WidgetTree, NAME_None, Glyph, 16);
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(46.f);
		Box->AddChild(Btn);
		if (UHorizontalBoxSlot* S = Line->AddChildToHorizontalBox(Box))
		{
			S->SetVerticalAlignment(VAlign_Fill);
		}
		return Btn;
	};

	Row->PrevBtn = AddArrow(TEXT("<"));
	Row->PrevBtn->OnClicked.AddDynamic(Row, &USkylandersSettingRow::HandlePrev);

	Row->ValueText = SkylandersUI::MakeText(WidgetTree, NAME_None, TEXT("-"), 17, SkylandersUI::Gold);
	UBorder* ValueBox = SkylandersUI::MakePanel(WidgetTree, NAME_None, FLinearColor(0.05f, 0.06f, 0.12f, 0.95f), 6.f,
		SkylandersUI::PanelOutline, 1.f, FMargin(8.f, 7.f));
	ValueBox->SetHorizontalAlignment(HAlign_Center);
	ValueBox->SetVerticalAlignment(VAlign_Center);
	ValueBox->AddChild(Row->ValueText);
	if (UHorizontalBoxSlot* ValueSlot = Line->AddChildToHorizontalBox(ValueBox))
	{
		ValueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ValueSlot->SetPadding(FMargin(6.f, 0.f));
		ValueSlot->SetVerticalAlignment(VAlign_Fill);
	}

	Row->NextBtn = AddArrow(TEXT(">"));
	Row->NextBtn->OnClicked.AddDynamic(Row, &USkylandersSettingRow::HandleNext);

	Rows.Add(Row);
	AddToPage(Page, Line);
}

void USkylandersSettingsWidget::AddToggle(UScrollBox* Page, const FString& Label,
	TFunction<bool()> Get, TFunction<void(bool)> Set)
{
	// Two choices, so either arrow flips it
	AddCycle(Page, Label,
		[Get]() { return FString(Get() ? TEXT("ON") : TEXT("OFF")); },
		[Get, Set](int32) { Set(!Get()); });
}

void USkylandersSettingsWidget::AddSlider(UScrollBox* Page, const FString& Label, float Min, float Max, float StepSize,
	TFunction<float()> Get, TFunction<void(float)> Set, TFunction<FString(float)> Format)
{
	UHorizontalBox* Line = MakeLabelledLine(Label);

	USkylandersSettingRow* Row = NewObject<USkylandersSettingRow>(this);
	Row->GetValue = MoveTemp(Get);
	Row->SetValue = MoveTemp(Set);
	Row->Format = MoveTemp(Format);
	Row->OnChanged = [this]() { RefreshStatus(); };

	Row->Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
	Row->Slider->SetMinValue(Min);
	Row->Slider->SetMaxValue(Max);
	Row->Slider->SetStepSize(StepSize);
	Row->Slider->OnValueChanged.AddDynamic(Row, &USkylandersSettingRow::HandleSlider);
	if (UHorizontalBoxSlot* SliderSlot = Line->AddChildToHorizontalBox(Row->Slider))
	{
		SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SliderSlot->SetVerticalAlignment(VAlign_Center);
		SliderSlot->SetPadding(FMargin(8.f, 0.f));
	}

	Row->ValueText = SkylandersUI::MakeText(WidgetTree, NAME_None, TEXT("-"), 17, SkylandersUI::Gold, ETextJustify::Right);
	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ValueBox->SetWidthOverride(90.f);
	ValueBox->AddChild(Row->ValueText);
	if (UHorizontalBoxSlot* ValueSlot = Line->AddChildToHorizontalBox(ValueBox))
	{
		ValueSlot->SetVerticalAlignment(VAlign_Center);
	}

	Rows.Add(Row);
	AddToPage(Page, Line, 9.f);
}

// ---------- Pages ----------

void USkylandersSettingsWidget::BuildGameplayPage()
{
	UScrollBox* Page = AddPage(TEXT("GAMEPLAY"));
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	AddHeader(Page, TEXT("ABILITY CASTING"));
	AddCycle(Page, TEXT("CASTING MODE"),
		[Prefs]() { return CastModeName(Prefs->CastingMode); },
		[Prefs](int32 Dir) { Prefs->CastingMode = StepWrapped(Prefs->CastingMode, Dir, ESkylandersCastMode::Count); });
	AddNote(Page, TEXT("NORMAL: press the key to bring up the targeter, left click to cast, right click to cancel.   ")
		TEXT("QUICK CAST: hold the key to aim, let go to cast.   INSTANT CAST: casts where you are aiming the moment you press."));

	// Per-ability override: USE GLOBAL, then the three modes
	for (int32 i = 0; i < 4; i++)
	{
		AddCycle(Page, FString::Printf(TEXT("ABILITY %d"), i + 1),
			[Prefs, i]() { return CastModeName(Prefs->AbilityCastOverride[i]); },
			[Prefs, i](int32 Dir)
			{
				// Shift by one so USE GLOBAL (-1) is choice 0 of the wrap
				const int32 Choice = StepWrapped(Prefs->AbilityCastOverride[i] + 1, Dir, ESkylandersCastMode::Count + 1);
				Prefs->AbilityCastOverride[i] = Choice - 1;
			});
	}
	AddNote(Page, TEXT("Only ground-targeted abilities use a targeter; the rest always cast on press."));

	AddHeader(Page, TEXT("ASSISTS"));
	AddToggle(Page, TEXT("AUTO-LEVEL ABILITIES"),
		[Prefs]() { return Prefs->bAutoLevelAbilities; },
		[this, Prefs](bool bOn)
		{
			Prefs->bAutoLevelAbilities = bOn;
			// Turning it on mid-match spends whatever is being held right now
			if (ASkylandersCharacter* Char = Cast<ASkylandersCharacter>(GetOwningPlayerPawn()))
			{
				Char->TryAutoLevelAbilities();
			}
		});
	AddNote(Page, TEXT("Spends skill points as you earn them: the ultimate whenever it can rank up, otherwise your lowest ability."));

	AddToggle(Page, TEXT("DAMAGE NUMBERS"),
		[Prefs]() { return Prefs->bShowDamageNumbers; },
		[Prefs](bool bOn) { Prefs->bShowDamageNumbers = bOn; });
}

void USkylandersSettingsWidget::BuildCameraPage()
{
	UScrollBox* Page = AddPage(TEXT("CAMERA"));
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	// Multipliers on each character's base framing (mouse wheel also zooms)
	AddSlider(Page, TEXT("CAMERA DISTANCE"),
		USkylandersGameSettings::MinCameraDistance, USkylandersGameSettings::MaxCameraDistance, 0.05f,
		[Prefs]() { return Prefs->CameraDistanceScale; },
		[this, Prefs](float V) { Prefs->CameraDistanceScale = V; ApplyCameraToPawn(); },
		&PercentText);

	AddSlider(Page, TEXT("CAMERA HEIGHT"),
		USkylandersGameSettings::MinCameraHeight, USkylandersGameSettings::MaxCameraHeight, 0.05f,
		[Prefs]() { return Prefs->CameraHeightScale; },
		[this, Prefs](float V) { Prefs->CameraHeightScale = V; ApplyCameraToPawn(); },
		&PercentText);

	AddSlider(Page, TEXT("FIELD OF VIEW"),
		USkylandersGameSettings::MinCameraFOV, USkylandersGameSettings::MaxCameraFOV, 1.0f,
		[Prefs]() { return Prefs->CameraFOV; },
		[this, Prefs](float V) { Prefs->CameraFOV = V; ApplyCameraToPawn(); },
		[](float V) { return FString::FromInt(FMath::RoundToInt(V)); });

	AddSlider(Page, TEXT("CAMERA SHAKE"),
		0.0f, USkylandersGameSettings::MaxCameraShake, 0.05f,
		[Prefs]() { return Prefs->CameraShakeScale; },
		[Prefs](float V) { Prefs->CameraShakeScale = V; },
		&PercentText);

	AddNote(Page, TEXT("Distance and height scale each character's own framing. The mouse wheel also zooms during a match."));
}

void USkylandersSettingsWidget::BuildControlsPage()
{
	UScrollBox* Page = AddPage(TEXT("CONTROLS"));
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	AddHeader(Page, TEXT("MOUSE"));
	AddSlider(Page, TEXT("MOUSE SENSITIVITY"),
		USkylandersGameSettings::MinSensitivity, USkylandersGameSettings::MaxSensitivity, 0.05f,
		[Prefs]() { return Prefs->MouseSensitivity; },
		[Prefs](float V) { Prefs->MouseSensitivity = V; },
		[](float V) { return FString::Printf(TEXT("%.2f"), V); });

	AddSlider(Page, TEXT("VERTICAL SENSITIVITY"),
		USkylandersGameSettings::MinVerticalSensitivity, USkylandersGameSettings::MaxVerticalSensitivity, 0.05f,
		[Prefs]() { return Prefs->VerticalSensitivityScale; },
		[Prefs](float V) { Prefs->VerticalSensitivityScale = V; },
		[](float V) { return FString::Printf(TEXT("%.2f"), V); });

	AddToggle(Page, TEXT("INVERT Y"),
		[Prefs]() { return Prefs->bInvertY; },
		[Prefs](bool bOn) { Prefs->bInvertY = bOn; });

	// Keys are bound in code (SetupPlayerInputComponent) plus one mapping-context
	// asset, so this is a reference list rather than a rebinding screen.
	AddHeader(Page, TEXT("KEY BINDINGS"));
	AddKeyLine(Page, TEXT("MOVE"), TEXT("W  A  S  D"));
	AddKeyLine(Page, TEXT("BASIC ATTACK"), TEXT("LEFT MOUSE (HOLD)"));
	AddKeyLine(Page, TEXT("ABILITIES"), TEXT("1  2  3  4"));
	AddKeyLine(Page, TEXT("CANCEL TARGETER"), TEXT("RIGHT MOUSE"));
	AddKeyLine(Page, TEXT("LEVEL UP ABILITY"), TEXT("ALT + 1-4   or   F1-F4"));
	AddKeyLine(Page, TEXT("JUMP"), TEXT("SPACE"));
	AddKeyLine(Page, TEXT("SHOP"), TEXT("B"));
	AddKeyLine(Page, TEXT("RECALL"), TEXT("R"));
	AddKeyLine(Page, TEXT("SCOREBOARD"), TEXT("TAB (HOLD)"));
	AddKeyLine(Page, TEXT("CAMERA ZOOM"), TEXT("MOUSE WHEEL"));
	AddKeyLine(Page, TEXT("PAUSE"), TEXT("ESC   or   P"));
	AddNote(Page, TEXT("Key bindings are fixed in this build."));
}

void USkylandersSettingsWidget::BuildAudioPage()
{
	UScrollBox* Page = AddPage(TEXT("AUDIO"));
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	AddSlider(Page, TEXT("MASTER VOLUME"), 0.0f, 1.0f, 0.05f,
		[Prefs]() { return Prefs->MasterVolume; },
		[Prefs](float V) { Prefs->MasterVolume = V; Prefs->ApplyAll(); },
		&PercentText);

	AddSlider(Page, TEXT("MUSIC VOLUME"), 0.0f, 1.0f, 0.05f,
		[Prefs]() { return Prefs->MusicVolume; },
		[Prefs](float V) { Prefs->MusicVolume = V; Prefs->ApplyAll(); },
		&PercentText);

	// These two are read by SkylandersSound each time a sound starts
	AddSlider(Page, TEXT("SOUND EFFECTS VOLUME"), 0.0f, 1.0f, 0.05f,
		[Prefs]() { return Prefs->SfxVolume; },
		[Prefs](float V) { Prefs->SfxVolume = V; },
		&PercentText);

	AddSlider(Page, TEXT("UI / ANNOUNCER VOLUME"), 0.0f, 1.0f, 0.05f,
		[Prefs]() { return Prefs->UIVolume; },
		[Prefs](float V) { Prefs->UIVolume = V; },
		&PercentText);

	AddToggle(Page, TEXT("MUTE WHEN UNFOCUSED"),
		[Prefs]() { return Prefs->bMuteWhenUnfocused; },
		[Prefs](bool bOn) { Prefs->bMuteWhenUnfocused = bOn; Prefs->ApplyAll(); });

	AddNote(Page, TEXT("Sound effects and UI volume apply to sounds that start after the change."));
}

void USkylandersSettingsWidget::BuildVideoPage()
{
	VideoTab = TabButtons.Num();
	UScrollBox* Page = AddPage(TEXT("VIDEO"));
	UGameUserSettings* Video = UGameUserSettings::GetGameUserSettings();
	if (!Video) return;

	// Everything here only stages into UGameUserSettings; APPLY commits it.
	AddHeader(Page, TEXT("DISPLAY"));
	AddCycle(Page, TEXT("WINDOW MODE"),
		[Video]() { return WindowModeName(Video->GetFullscreenMode()); },
		[this, Video](int32 Dir)
		{
			static const EWindowMode::Type Modes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
			const int32 NumModes = static_cast<int32>(UE_ARRAY_COUNT(Modes));
			int32 Current = INDEX_NONE;
			for (int32 i = 0; i < NumModes; i++)
			{
				if (Modes[i] == Video->GetFullscreenMode()) Current = i;
			}
			Video->SetFullscreenMode(Modes[StepWrapped(Current, Dir, NumModes)]);
			bVideoDirty = true;
		});

	AddCycle(Page, TEXT("RESOLUTION"),
		[Video]()
		{
			const FIntPoint Res = Video->GetScreenResolution();
			return FString::Printf(TEXT("%d x %d"), Res.X, Res.Y);
		},
		[this, Video](int32 Dir)
		{
			if (Resolutions.Num() == 0) return;
			const int32 Current = Resolutions.IndexOfByKey(Video->GetScreenResolution());
			Video->SetScreenResolution(Resolutions[StepWrapped(Current, Dir, Resolutions.Num())]);
			bVideoDirty = true;
		});

	AddToggle(Page, TEXT("V-SYNC"),
		[Video]() { return Video->IsVSyncEnabled(); },
		[this, Video](bool bOn) { Video->SetVSyncEnabled(bOn); bVideoDirty = true; });

	AddCycle(Page, TEXT("FRAME RATE LIMIT"),
		[Video]()
		{
			const float Limit = Video->GetFrameRateLimit();
			return Limit > 0.0f ? FString::Printf(TEXT("%d FPS"), FMath::RoundToInt(Limit)) : FString(TEXT("UNLIMITED"));
		},
		[this, Video](int32 Dir)
		{
			const int32 Next = StepWrapped(FrameLimitIndex(Video->GetFrameRateLimit()), Dir, NumFrameLimits);
			Video->SetFrameRateLimit(FrameLimits[Next]);
			bVideoDirty = true;
		});

	// Engine range is 0-100 with 0 meaning "engine default"; below 50% the image
	// is too soft to be worth offering.
	AddSlider(Page, TEXT("RESOLUTION SCALE"), 50.0f, 100.0f, 5.0f,
		[Video]()
		{
			const float Scale = Video->ScalabilityQuality.ResolutionQuality;
			return Scale > 0.0f ? FMath::Clamp(Scale, 50.0f, 100.0f) : 100.0f;
		},
		[this, Video](float V) { Video->SetResolutionScaleValueEx(V); bVideoDirty = true; },
		[](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); });

	AddHeader(Page, TEXT("QUALITY"));
	AddCycle(Page, TEXT("OVERALL QUALITY"),
		[Video]() { return QualityName(Video->GetOverallScalabilityLevel()); },
		[this, Video](int32 Dir)
		{
			// -1 (mixed groups) enters the cycle at Low / Cinematic
			Video->SetOverallScalabilityLevel(StepWrapped(Video->GetOverallScalabilityLevel(), Dir, 5));
			bVideoDirty = true;
		});

	auto AddQuality = [&](const TCHAR* Label, TFunction<int32()> Get, TFunction<void(int32)> Set)
	{
		AddCycle(Page, Label,
			[Get]() { return QualityName(Get()); },
			[this, Get, Set](int32 Dir) { Set(StepWrapped(Get(), Dir, 5)); bVideoDirty = true; });
	};
	AddQuality(TEXT("SHADOWS"),
		[Video]() { return Video->GetShadowQuality(); }, [Video](int32 V) { Video->SetShadowQuality(V); });
	AddQuality(TEXT("EFFECTS"),
		[Video]() { return Video->GetVisualEffectQuality(); }, [Video](int32 V) { Video->SetVisualEffectQuality(V); });
	AddQuality(TEXT("ANTI-ALIASING"),
		[Video]() { return Video->GetAntiAliasingQuality(); }, [Video](int32 V) { Video->SetAntiAliasingQuality(V); });
	AddQuality(TEXT("VIEW DISTANCE"),
		[Video]() { return Video->GetViewDistanceQuality(); }, [Video](int32 V) { Video->SetViewDistanceQuality(V); });
	AddQuality(TEXT("TEXTURES"),
		[Video]() { return Video->GetTextureQuality(); }, [Video](int32 V) { Video->SetTextureQuality(V); });
	AddQuality(TEXT("POST PROCESSING"),
		[Video]() { return Video->GetPostProcessingQuality(); }, [Video](int32 V) { Video->SetPostProcessingQuality(V); });
}

void USkylandersSettingsWidget::BuildInterfacePage()
{
	UScrollBox* Page = AddPage(TEXT("INTERFACE"));
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	// The HUD widgets are found and re-laid-out live; in the front end there are
	// none and the value is simply picked up when the match HUD is built.
	AddSlider(Page, TEXT("HUD SCALE"),
		USkylandersGameSettings::MinHUDScale, USkylandersGameSettings::MaxHUDScale, 0.05f,
		[Prefs]() { return Prefs->HUDScale; },
		[this, Prefs](float V) { Prefs->HUDScale = V; SkylandersUI::RefreshHUDLayout(this); },
		&PercentText);

	AddSlider(Page, TEXT("MINIMAP SIZE"),
		USkylandersGameSettings::MinMinimapScale, USkylandersGameSettings::MaxMinimapScale, 0.05f,
		[Prefs]() { return Prefs->MinimapScale; },
		[this, Prefs](float V) { Prefs->MinimapScale = V; SkylandersUI::RefreshHUDLayout(this); },
		&PercentText);

	AddToggle(Page, TEXT("KILL FEED"),
		[Prefs]() { return Prefs->bShowKillFeed; },
		[this, Prefs](bool bOn) { Prefs->bShowKillFeed = bOn; SkylandersUI::RefreshHUDLayout(this); });
	AddNote(Page, TEXT("The feed also carries game messages (skill points, shop, recall)."));

	AddToggle(Page, TEXT("FPS COUNTER"),
		[Prefs]() { return Prefs->bShowFPS; },
		[Prefs](bool bOn) { Prefs->bShowFPS = bOn; Prefs->ApplyAll(); });
}

// ---------- Tabs ----------

void USkylandersSettingsWidget::SelectTab(int32 Index)
{
	if (!Pages || !TabButtons.IsValidIndex(Index)) return;

	ActiveTab = Index;
	Pages->SetActiveWidgetIndex(Index);
	for (int32 i = 0; i < TabButtons.Num(); i++)
	{
		const bool bActive = (i == Index);
		SkylandersUI::SetButtonHighlight(TabButtons[i], bActive);
		if (UTextBlock* Label = SkylandersUI::GetButtonLabel(TabButtons[i]))
		{
			Label->SetColorAndOpacity(FSlateColor(bActive ? SkylandersUI::Gold : SkylandersUI::White));
		}
	}
	RefreshStatus();
}

void USkylandersSettingsWidget::RestoreActiveTabDefaults()
{
	USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
	if (!Prefs) return;

	if (ActiveTab == VideoTab)
	{
		// Staged like any other video change: nothing happens until APPLY
		if (UGameUserSettings* Video = UGameUserSettings::GetGameUserSettings())
		{
			const FIntPoint Desktop = Video->GetDesktopResolution();
			Video->SetFullscreenMode(EWindowMode::WindowedFullscreen);
			if (Desktop.X > 0 && Desktop.Y > 0)
			{
				Video->SetScreenResolution(Desktop);
				if (!Resolutions.Contains(Desktop))
				{
					Resolutions.Add(Desktop);
					Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
					{
						return A.X != B.X ? A.X < B.X : A.Y < B.Y;
					});
				}
			}
			Video->SetVSyncEnabled(false);
			Video->SetFrameRateLimit(0.0f);
			Video->SetOverallScalabilityLevel(3);
			Video->SetResolutionScaleValueEx(100.0f);
			bVideoDirty = true;
		}
	}
	else
	{
		// Tabs were added in this order by NativeOnInitialized
		switch (ActiveTab)
		{
		case 0: Prefs->ResetGameplay(); break;
		case 1: Prefs->ResetCamera(); break;
		case 2: Prefs->ResetControls(); break;
		case 3: Prefs->ResetAudio(); break;
		default: Prefs->ResetInterface(); break;
		}
		Prefs->ApplyAll();
		ApplyCameraToPawn();
		SkylandersUI::RefreshHUDLayout(this);
	}

	RefreshAll();
}

// ---------- Video snapshot ----------

void USkylandersSettingsWidget::CaptureVideoSnapshot()
{
	if (UGameUserSettings* GS = UGameUserSettings::GetGameUserSettings())
	{
		InitialResolution = GS->GetScreenResolution();
		InitialWindowMode = static_cast<int32>(GS->GetFullscreenMode());
		bInitialVSync = GS->IsVSyncEnabled();
		InitialFrameRateLimit = GS->GetFrameRateLimit();
		InitialQuality = GS->ScalabilityQuality;
	}
}

void USkylandersSettingsWidget::RestoreVideoSnapshot()
{
	if (UGameUserSettings* GS = UGameUserSettings::GetGameUserSettings())
	{
		// Nothing was applied, so putting the staged values back is enough - no
		// ApplySettings call is needed to undo them.
		GS->SetScreenResolution(InitialResolution);
		GS->SetFullscreenMode(static_cast<EWindowMode::Type>(InitialWindowMode));
		GS->SetVSyncEnabled(bInitialVSync);
		GS->SetFrameRateLimit(InitialFrameRateLimit);
		GS->ScalabilityQuality = InitialQuality;
	}
}

void USkylandersSettingsWidget::BuildResolutionList()
{
	Resolutions.Reset();

	TArray<FIntPoint> Supported;
	if (UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported))
	{
		for (const FIntPoint& Res : Supported)
		{
			// Anything below 720p is not worth offering and clutters the cycle.
			if (Res.X >= 1280 && Res.Y >= 720)
			{
				Resolutions.AddUnique(Res);
			}
		}
	}

	if (Resolutions.Num() == 0)
	{
		// Headless or a display that reports nothing - fall back to common sizes.
		Resolutions.Add(FIntPoint(1280, 720));
		Resolutions.Add(FIntPoint(1600, 900));
		Resolutions.Add(FIntPoint(1920, 1080));
		Resolutions.Add(FIntPoint(2560, 1440));
	}

	// The current mode may be windowed and not in the supported-fullscreen list.
	if (UGameUserSettings* GS = UGameUserSettings::GetGameUserSettings())
	{
		Resolutions.AddUnique(GS->GetScreenResolution());
	}

	Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X != B.X ? A.X < B.X : A.Y < B.Y;
	});
}

// ---------- Display ----------

void USkylandersSettingsWidget::RefreshAll()
{
	for (USkylandersSettingRow* Row : Rows)
	{
		if (Row) Row->Refresh();
	}
	RefreshStatus();
}

void USkylandersSettingsWidget::RefreshStatus()
{
	// APPLY only ever commits video changes, so it is live only when there are some
	if (ApplyBtn)
	{
		ApplyBtn->SetIsEnabled(bVideoDirty);
	}

	if (!StatusText) return;

	FString Status;
	if (bVideoDirty)
	{
		Status = TEXT("Press APPLY to use the new video settings. BACK discards them.");
	}
	else if (ActiveTab == VideoTab)
	{
		Status = TEXT("Video settings take effect when you press APPLY. RESTORE DEFAULTS resets this tab only.");
	}
	else
	{
		Status = TEXT("Changes on this tab apply immediately. RESTORE DEFAULTS resets this tab only.");
	}
	StatusText->SetText(FText::FromString(Status));
}

// ---------- Actions ----------

void USkylandersSettingsWidget::OnDefaultsClicked()
{
	RestoreActiveTabDefaults();
}

void USkylandersSettingsWidget::OnApplyClicked()
{
	if (UGameUserSettings* GS = UGameUserSettings::GetGameUserSettings())
	{
		GS->ApplySettings(false);
		GS->SaveSettings();
	}
	bVideoDirty = false;

	// These are the values BACK should return to from now on.
	CaptureVideoSnapshot();
	RefreshAll();
}

void USkylandersSettingsWidget::ApplyCameraToPawn()
{
	// Let the view follow the sliders while the pause menu holds the game paused
	if (UWorld* World = GetWorld())
	{
		World->bIsCameraMoveableWhenPaused = true;
	}
	// In the front end there is no character pawn and the cast simply fails.
	if (ASkylandersCharacter* Char = Cast<ASkylandersCharacter>(GetOwningPlayerPawn()))
	{
		Char->ApplyCameraSettings();
	}
}

// ---------- Close ----------

void USkylandersSettingsWidget::OnBackClicked()
{
	Close();
}

FReply USkylandersSettingsWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void USkylandersSettingsWidget::Close()
{
	// Video changes that were never applied are dropped, so the screen never
	// leaves UGameUserSettings holding values the player did not confirm.
	if (bVideoDirty)
	{
		RestoreVideoSnapshot();
		bVideoDirty = false;
	}

	if (USkylandersGameSettings* Prefs = USkylandersGameSettings::Get())
	{
		Prefs->SaveAndApply();
	}

	RemoveFromParent();
	OnClosed.ExecuteIfBound();
}
