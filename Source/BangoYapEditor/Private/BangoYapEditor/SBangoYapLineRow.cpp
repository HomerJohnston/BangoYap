#include "SBangoYapLineRow.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "SBangoYapLineSettings.h"
#include "SBangoYapTimeBar.h"
#include "SBangoYapDetailSwitch.h"
#include "BangoYapEditorSettings.h"
#include "Sound/SoundBase.h"
#include "HAL/PlatformTime.h"
#include "BangoYap/BangoYapSettings.h"
#include "Editor.h"
#include "Engine/World.h"
#include "YapBase/YapSubsystem.h"
#include "SBangoYapPickers.h"
#include "SBangoYapTextEditor.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Styling/AppStyle.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "YapBase/YapCharacterAsset.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

using namespace BangoYapEditor;

// ================================================================================================ Data

FLinearColor FBangoYapLineData::GetBoxColor() const
{
	return bAlternate ? BangoYapColor::DarkGray_SemiGlass_Alternate : BangoYapColor::DarkGray_SemiGlass;
}

FBangoYapLineData FBangoYapLineData::FromContext(const FBangoNodeDecoratorContext& Context, bool bPromptOption)
{
	FBangoYapLineData Data;
	Data.CommandName = Context.CommandName;
	Data.bDisabled = Context.bDisabled;
	// A prompt's options are Say lines in a Prompts' entries (Bango v0.156): drawn with their titles.
	Data.bPrompt = bPromptOption;

	if (!Context.Layout)
	{
		return Data;
	}
	Data.Layout = *Context.Layout;
	const FBangoNodeLayout& Layout = Data.Layout;
	Data.SetFieldValue = Context.SetFieldValue;
	// Off in the editor settings: never zoomed out, so drawn in full.
	Data.IsZoomedOut = UBangoYapEditorSettings::WrapIsZoomedOut(Context.IsZoomedOut);
	Data.NodeText = Context.NodeText;
	Data.TargetText = GetFieldText(Layout, TEXT("Target"));

	Data.Target = ParseSpeakerTarget(Data.TargetText);
	Data.Text = ReadTextField(Layout, TEXT("Text"));
	// The title (what a prompt's player picks), if the line gives one.
	Data.TitleText = ReadTextField(Layout, TEXT("TitleText"));

	Data.TimeMode = ReadSetting(Layout, ELineSetting::TimeMode);
	Data.Padding = ReadPadding(Layout);
	Data.Interruptible = ReadSetting(Layout, ELineSetting::Interruptible);
	Data.Advance = ReadSetting(Layout, ELineSetting::Advance);

	const FString MoodText = GetFieldText(Layout, TEXT("Mood"));
	if (!MoodText.IsEmpty() && MoodText != TEXT("nil"))
	{
		Data.bMoodIsLiteral = ParseStringLiteral(MoodText, Data.Mood);
		if (!Data.bMoodIsLiteral)
		{
			Data.Mood = MoodText;
		}
	}
	return Data;
}

bool FBangoYapLineData::RowCoversField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex)
{
	if (!Context.Layout || !Context.Layout->Fields.IsValidIndex(FieldIndex) || !Context.SetFieldValue)
	{
		return false;
	}

	const FBangoNodeLayout& Layout = *Context.Layout;
	const FString& Label = Layout.Fields[FieldIndex].Label;

	if (Label == TEXT("Target"))
	{
		return IsTargetEditableInRow(ParseSpeakerTarget(GetFieldText(Layout, TEXT("Target"))));
	}

	if (Label == TEXT("Text") || Label == TEXT("TitleText"))
	{
		const FTextValue Value = ReadTextField(Layout, *Label);
		return !Value.bPresent || Value.bLiteral;
	}

	if (Label == TEXT("TimeMode"))
	{
		return ReadSetting(Layout, ELineSetting::TimeMode).Kind != FSettingValue::EKind::Expression;
	}
	if (Label == TEXT("Interruptible"))
	{
		return ReadSetting(Layout, ELineSetting::Interruptible).Kind != FSettingValue::EKind::Expression;
	}
	if (Label == TEXT("Advance"))
	{
		return ReadSetting(Layout, ELineSetting::Advance).Kind != FSettingValue::EKind::Expression;
	}
	if (Label == TEXT("Padding"))
	{
		return !ReadPadding(Layout).bExpression;
	}

	if (Label == TEXT("Mood"))
	{
		const FString Mood = GetFieldText(Layout, TEXT("Mood"));
		FString Unused;
		return Mood.IsEmpty() || Mood == TEXT("nil") || ParseStringLiteral(Mood, Unused);
	}

	return false;
}

// ================================================================================================ Portrait

void SBangoYapPortrait::Construct(const FArguments& InArgs)
{
	Character = InArgs._Character;
	MoodTag = FindMoodTag(InArgs._Mood);
	PortraitSize = InArgs._PortraitSize;
	bPrompt = InArgs._bPrompt;
	bAlternate = InArgs._bAlternate;

	PortraitBrush.DrawAs = ESlateBrushDrawType::Image;
	PortraitBrush.ImageSize = FVector2D(PortraitSize, PortraitSize);

	const int32 Border = InArgs._BorderSize;
	const float BoxSize = InArgs._bBorder ? FMath::Max(PortraitSize + 2 * Border, SBangoYapLineRow::RowHeight) : PortraitSize;

	TSharedRef<SOverlay> Overlay = SNew(SOverlay);

	if (InArgs._bBorder)
	{
		Overlay->AddSlot()
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Border_Thick_RoundedSquare))
			.BorderBackgroundColor(this, &SBangoYapPortrait::GetBorderColor)
		];
	}

	Overlay->AddSlot()
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	.Padding(InArgs._bBorder ? Border : 0)
	[
		SNew(SImage)
		.DesiredSizeOverride(FVector2D(PortraitSize, PortraitSize))
		.Image(this, &SBangoYapPortrait::GetPortraitBrush)
		// An alternate's portrait steps back with its border: half the strength. (A tint can't take the colour out of a texture.)
		.ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, bAlternate ? 0.5f : 1.f))
	];

	Overlay->AddSlot()
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(STextBlock)
		.Visibility(EVisibility::HitTestInvisible)
		.Text(this, &SBangoYapPortrait::GetLabel)
		.Font(FCoreStyle::GetDefaultFontStyle("Normal", InArgs._bBorder ? 8 : 6))
		.ColorAndOpacity(this, &SBangoYapPortrait::GetLabelColor)
		.Justification(ETextJustify::Center)
	];

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(BoxSize)
		.HeightOverride(BoxSize)
		.ToolTipText(this, &SBangoYapPortrait::GetPortraitToolTip)
		[
			Overlay
		]
	];
}

UYapCharacterAsset* SBangoYapPortrait::GetCharacter() const
{
	return FindCharacter(Character);
}

const FSlateBrush* SBangoYapPortrait::GetPortraitBrush() const
{
	UTexture2D* Texture = nullptr;
	if (const UYapCharacterAsset* Asset = GetCharacter())
	{
		Texture = Asset->GetCharacterPortrait(MoodTag);
	}

	if (!Texture)
	{
		return FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Portrait_Missing);
	}

	if (BrushTexture.Get() != Texture)
	{
		BrushTexture = Texture;
		PortraitBrush.SetResourceObject(Texture);
	}
	return &PortraitBrush;
}

FSlateColor SBangoYapPortrait::GetBorderColor() const
{
	const UYapCharacterAsset* Asset = GetCharacter();
	FLinearColor Color = Asset ? Asset->GetCharacterColor() : BangoYapColor::Gray;

	// As Yap: dimmed, but for a player prompt.
	if (!bPrompt)
	{
		Color = BangoYapColor::Desaturate(Color, 0.25f);
		Color.A *= 0.65f;
	}

	// An alternate (the same slot as the entry above) steps back: half the saturation, half the strength.
	if (bAlternate)
	{
		Color = BangoYapColor::Desaturate(Color, 0.5f);
		Color.A *= 0.5f;
	}
	return Color;
}

FText SBangoYapPortrait::GetLabel() const
{
	switch (Character.Kind)
	{
		case ECharacterRefKind::None:
			return LOCTEXT("Portrait_NoSpeaker", "No\nspeaker");

		case ECharacterRefKind::Entity:
			return GetCharacter() ? FText::GetEmpty() : FText::FromString(Character.ToDisplayString());

		default:
			return FText::FromString(Character.ToDisplayString());
	}
}

FSlateColor SBangoYapPortrait::GetLabelColor() const
{
	switch (Character.Kind)
	{
		case ECharacterRefKind::None:
		case ECharacterRefKind::Other:
			return BangoYapColor::Red;
		case ECharacterRefKind::Entity:
			return GetCharacter() || FindLevelSpeaker(Character.Value) ? BangoYapColor::White : BangoYapColor::LightYellow;
		case ECharacterRefKind::Variable:
			return BangoYapColor::LightYellow;
		default:
			return BangoYapColor::White;
	}
}

FText SBangoYapPortrait::GetPortraitToolTip() const
{
	if (const UYapCharacterAsset* Asset = GetCharacter())
	{
		return FText::Format(LOCTEXT("Portrait_ToolTip", "@{0}: {1} ({2})"), FText::FromString(Character.Value), Asset->GetCharacterName(), FText::FromName(Asset->GetCharacterID()));
	}

	switch (Character.Kind)
	{
		case ECharacterRefKind::None: return LOCTEXT("Portrait_ToolTip_None", "No speaker.");
		case ECharacterRefKind::Entity:
			return FindLevelSpeaker(Character.Value)
				? FText::Format(LOCTEXT("Portrait_ToolTip_NPC", "@{0}: its Yap Character has no project character (an NPC): who it is shows while playing."), FText::FromString(Character.Value))
				: FText::Format(LOCTEXT("Portrait_ToolTip_Entity", "@{0}: no Yap character has this ID, and no actor in the level open in the editor has this name: who it is shows while playing."), FText::FromString(Character.Value));
		case ECharacterRefKind::Variable: return FText::Format(LOCTEXT("Portrait_ToolTip_Variable", "The variable '{0}': who it is is only known while playing."), FText::FromString(Character.Value));
		default: return FText::Format(LOCTEXT("Portrait_ToolTip_Other", "{0}: a speaker is a Yap character (@name): an actor with a Yap Character component, or a project character."), FText::FromString(Character.Value));
	}
}

// ================================================================================================ Row

void SBangoYapLineRow::Construct(const FArguments& InArgs)
{
	Data = InArgs._Data;
	MakeIDTag = InArgs._MakeIDTag;
	Writer = FFieldWriter(Data.Layout, Data.SetFieldValue);

	Timing = ComputeLineTiming(Data.Text, Data.TimeMode, Data.Padding);

	if (Data.Text.bLiteral)
	{
		LineAudio = FindLineAudio(Data.Text.Key);
	}
	FindProblems();

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(RowWidth)
		.RenderOpacity(Data.bDisabled ? 0.4f : 1.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Top)
				[
					SNew(SBangoYapDetailSwitch)
					.IsZoomedOut(Data.IsZoomedOut)
					.HighDetail()
					[
						MakeSpeaker()
					]
					.OnMakeLowDetail(this, &SBangoYapLineRow::MakeLowDetailSpeaker)
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(4, 0, 9, 0)
				[
					SNew(SBox)
					.HeightOverride(RowHeight)
					[
						SNew(SBangoYapDetailSwitch)
						.IsZoomedOut(Data.IsZoomedOut)
						.HighDetail()
						[
							MakeTextColumn()
						]
						.OnMakeLowDetail_Lambda([this]() -> TSharedRef<SWidget>
						{
							// As Yap's low detail: the text box without its text.
							return SNew(SBorder)
								.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite))
								.BorderBackgroundColor(Problems.Num() > 0 ? BangoYapColor::Red.CopyWithNewOpacity(0.4f) : Data.GetBoxColor());
						})
					]
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0, 3, 0, 0)
			[
				SNew(SBangoYapDetailSwitch)
				.IsZoomedOut(Data.IsZoomedOut)
				.HighDetail()
				[
					MakeTimeBar()
				]
			]
		]
	];
}

// ------------------------------------------------------------------------------------------------ Editing

bool SBangoYapLineRow::CanEdit() const
{
	return Writer.CanEdit();
}

void SBangoYapLineRow::ReportError(const FString& Error) const
{
	FFieldWriter::ReportError(Error);
}

bool SBangoYapLineRow::SetField(const TCHAR* Label, const FString& Value)
{
	return SetFields({ { Label, Value } });
}

bool SBangoYapLineRow::SetFields(const TArray<FFieldChange>& Changes)
{
	// Kept alive in case setting a field draws the node again.
	TSharedRef<SWidget> Self = AsShared();
	return Writer.SetFields(Changes);
}

void SBangoYapLineRow::SetTarget(const FSpeakerTarget& Target)
{
	SetField(TEXT("Target"), MakeTargetScript(Target));
}

void SBangoYapLineRow::CloseMenus()
{
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().DismissAllMenus();
	}
}

// ------------------------------------------------------------------------------------------------ Speaker

TSharedRef<SWidget> SBangoYapLineRow::MakeSpeaker()
{
	TSharedRef<SWidget> Portrait = SNew(SBangoYapPortrait)
		.Character(Data.Target.Speaker)
		.Mood(Data.bMoodIsLiteral ? Data.Mood : FString())
		.PortraitSize(PortraitSize)
		.BorderSize(PortraitBorder)
		.bPrompt(Data.bPrompt)
		.bAlternate(Data.bAlternate);

	TSharedRef<SWidget> Speaker = Portrait;
	if (CanEdit())
	{
		Speaker = SAssignNew(SpeakerCombo, SComboButton)
		.Cursor(EMouseCursor::Default)
		.HasDownArrow(false)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(0)
		.MenuPlacement(MenuPlacement_BelowAnchor)
		.OnGetMenuContent(this, &SBangoYapLineRow::MakeSpeakerMenu)
		.ToolTipText(LOCTEXT("Speaker_ToolTip", "Who says it (a Yap character, @HoJo, or an actor with a Yap Character component): click to pick one"))
		.ButtonContent()
		[
			Portrait
		];
	}

	// The mood over the speaker's bottom-left corner, hanging MoodIconOverhang past it (left and down).
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			Speaker
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Bottom)
		.Padding(-MoodIconOverhang, 0, 0, -MoodIconOverhang)
		[
			MakeMoodIcon()
		];
}

TSharedRef<SWidget> SBangoYapLineRow::MakeSpeakerMenu()
{
	TSharedRef<SBangoYapCharacterPicker> Picker = SNew(SBangoYapCharacterPicker)
		.Current(Data.Target.Speaker)
		.ScriptText(Data.TargetText)
		.OnPicked_Lambda([this](const FCharacterRef& Character)
		{
			CloseMenus();
			FSpeakerTarget Target = Data.Target;
			Target.bValid = true;
			Target.Speaker = Character;
			SetTarget(Target);
		})
		.OnScriptCommitted_Lambda([this](const FString& Text)
		{
			CloseMenus();
			SetField(TEXT("Target"), Text);
		});

	if (SpeakerCombo.IsValid())
	{
		SpeakerCombo->SetMenuContentWidgetToFocus(Picker->GetFocusWidget());
	}
	return Picker;
}

TSharedRef<SWidget> SBangoYapLineRow::MakeMoodIcon()
{
	const bool bHasMood = !Data.Mood.IsEmpty();
	const FString IconName = Data.bMoodIsLiteral ? Data.Mood : TEXT("Unknown");

	// The default mood shows no icon. A row that can't be edited has nothing to click either.
	if (!bHasMood && !CanEdit())
	{
		return SNullWidget::NullWidget;
	}

	FText MoodToolTip;
	if (!bHasMood)
	{
		MoodToolTip = LOCTEXT("Mood_Default", "Default (no mood)");
	}
	else if (!Data.bMoodIsLiteral)
	{
		MoodToolTip = FText::Format(LOCTEXT("Mood_Expression", "Mood: {0} (only known while playing)"), FText::FromString(Data.Mood));
	}
	else if (!FindMoodTag(Data.Mood).IsValid())
	{
		MoodToolTip = FText::Format(LOCTEXT("Mood_Unknown", "Mood: {0} (not a mood under any speech config's mood root)"), FText::FromString(Data.Mood));
	}
	else
	{
		MoodToolTip = FText::Format(LOCTEXT("Mood_Known", "Mood: {0}"), FText::FromString(Data.Mood));
	}

	TSharedRef<SWidget> Icon = SNew(SBox)
		.WidthOverride(MoodIconSize)
		.HeightOverride(MoodIconSize)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SImage)
			.Image(FBangoYapEditorStyle::GetMoodBrush(bHasMood ? IconName : FString()))
			.DesiredSizeOverride(FVector2D(MoodIconSize, MoodIconSize))
			.ColorAndOpacity(bHasMood ? BangoYapColor::White : BangoYapColor::LightGray)
		];

	if (!CanEdit() || !Data.bMoodIsLiteral)
	{
		return SNew(SBox).ToolTipText(MoodToolTip)[Icon];
	}

	return SAssignNew(MoodCombo, SComboButton)
		.Cursor(EMouseCursor::Default)
		.HasDownArrow(false)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(0)
		.MenuPlacement(MenuPlacement_CenteredBelowAnchor)
		.ToolTipText(MoodToolTip)
		// With the default mood, the button is only there while the mouse is over the row (or its menu is open), so a mood can still be picked.
		.Visibility_Lambda([this, bHasMood]()
		{
			const bool bShown = bHasMood || IsHovered() || (MoodCombo.IsValid() && MoodCombo->IsOpen());
			return bShown ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.OnGetMenuContent(this, &SBangoYapLineRow::MakeMoodMenu)
		.ButtonContent()
		[
			Icon
		];
}

TSharedRef<SWidget> SBangoYapLineRow::MakeMoodMenu()
{
	return SNew(SBangoYapMoodPicker)
		.Current(Data.Mood)
		.OnPicked_Lambda([this](const FString& Mood)
		{
			CloseMenus();
			if (Mood == Data.Mood)
			{
				return;
			}
			SetFields({ { TEXT("Mood"), Mood.IsEmpty() ? FString(TEXT("nil")) : MakeStringLiteral(Mood) } });
		});
}

// ------------------------------------------------------------------------------------------------ Upper bar

TSharedRef<SWidget> SBangoYapLineRow::MakeProgression()
{
	return SNew(SBangoYapProgressionSettings)
		.Interruptible(Data.Interruptible)
		.Advance(Data.Advance)
		.bEditable(CanEdit())
		.OnSet_Lambda([this](ELineSetting Setting, int32 Value)
		{
			SetFields({ { GetSettingLabel(Setting), MakeSettingScript(Setting, Value) } });
		});
}

TSharedRef<SWidget> SBangoYapLineRow::MakeProgressionFor(const FBangoYapLineData& LineData)
{
	const TSharedRef<FFieldWriter> LineWriter = MakeShared<FFieldWriter>(LineData.Layout, LineData.SetFieldValue);
	return SNew(SBangoYapProgressionSettings)
		.Interruptible(LineData.Interruptible)
		.Advance(LineData.Advance)
		.bEditable(LineWriter->CanEdit())
		.OnSet_Lambda([LineWriter](ELineSetting Setting, int32 Value)
		{
			// Kept here: setting a field draws the node again, which destroys this widget (and this lambda).
			const TSharedRef<FFieldWriter> Writer = LineWriter;
			Writer->SetFields({ { GetSettingLabel(Setting), MakeSettingScript(Setting, Value) } });
		});
}

// ------------------------------------------------------------------------------------------------ Time bar

const FBangoYapLineTiming& SBangoYapLineRow::GetShownTiming() const
{
	return Timing;
}

FLinearColor SBangoYapLineRow::GetTimeBarColor() const
{
	// As Yap (ColorAndOpacity_FragmentTimeIndicator): the line's time mode's colour, greyer when it's the default.
	FLinearColor Color;
	switch (Data.TimeMode.Kind)
	{
		case FSettingValue::EKind::Default:
			Color = BangoYapColor::Desaturate(BangoYapColor::LightGray, 0.4f);
			break;
		case FSettingValue::EKind::Expression:
			Color = BangoYapColor::Desaturate(BangoYapColor::LightYellow, 0.2f);
			break;
		default:
			Color = BangoYapColor::Desaturate(GetTimeModeColor(Data.TimeMode.Value), 0.2f);
			break;
	}

	// Darker while a game plays and it isn't the line playing.
	if (GEditor && GEditor->IsPlaySessionInProgress() && !GetPlaybackTime().IsSet())
	{
		Color *= BangoYapColor::Gray;
	}

	Color.A = 0.6f;
	return Color;
}

const FYapActiveLine* SBangoYapLineRow::FindActiveLine() const
{
	// A line is known by its ID (its text's key), so one without an ID can't be found.
	if (!GEditor || !GEditor->PlayWorld || !Data.Text.bLiteral || Data.Text.Key.IsEmpty())
	{
		return nullptr;
	}

	const UYapSubsystem* Subsystem = GEditor->PlayWorld->GetSubsystem<UYapSubsystem>();
	if (!Subsystem)
	{
		return nullptr;
	}

	const FName LineID(*Data.Text.Key);
	for (const FYapActiveLine& Line : Subsystem->GetActiveLines())
	{
		if (Line.Data.LineID == LineID)
		{
			return &Line;
		}
	}
	return nullptr;
}

TOptional<float> SBangoYapLineRow::GetPlaybackTime() const
{
	const FYapActiveLine* Line = FindActiveLine();
	if (Line && !Line->bFinished)
	{
		return Line->Elapsed;
	}
	return TOptional<float>();
}

TSharedRef<SWidget> SBangoYapLineRow::MakeTimeBar()
{
	FText BarToolTip = Timing.Describe();
	if (CanEdit() && Timing.bTimed)
	{
		BarToolTip = FText::Format(LOCTEXT("TimeBar_ToolTip_Edit", "{0}\nDrag the handle at its end to change the padding (for a specified time, the time); Ctrl+click it for the default."), BarToolTip);
	}

	const bool bManual = Timing.TimeMode == 3;
	// Every time setting the default: faded, to show nothing's been set here.
	const bool bAllDefault = Data.TimeMode.IsDefault() && !Data.Padding.bSet;

	return SNew(SBox)
		.HeightOverride(9)
		.RenderOpacity(bAllDefault ? TimeBarDefaultOpacity : 1.0f)
		.Visibility_Lambda([this]() { return GetShownTiming().bTimed ? EVisibility::Visible : EVisibility::Collapsed; })
		.ToolTipText(BarToolTip)
		[
			SNew(SBangoYapTimeBar)
			.MaxTime(GetDefault<UBangoYapSettings>()->TimeBarMaxSeconds)
			.bEditable(CanEdit() && !Data.Padding.bExpression)
			.BarColor(this, &SBangoYapLineRow::GetTimeBarColor)
			// A specified time's padding is its time: it's drawn as the speech, and its handle changes it.
			.PaddingIsSet(Data.Padding.bSet && !bManual)
			.SpeechTime_Lambda([this]() { return GetShownTiming().SpeechTime; })
			.PaddingTime_Lambda([this]() { return GetShownTiming().Padding; })
			.PlaybackTime(this, &SBangoYapLineRow::GetPlaybackTime)
			.OnHandleCommitted_Lambda([this, bManual](float HandleTime)
			{
				const float NewPadding = bManual ? FMath::Max(HandleTime, 0.0f) : HandleTime - GetShownTiming().SpeechTime;
				SetFields({ { TEXT("Padding"), MakeSecondsScript(NewPadding) } });
			})
			.OnHandleReset_Lambda([this]()
			{
				SetFields({ { TEXT("Padding"), FString(TEXT("nil")) } });
			})
		];
}

// ------------------------------------------------------------------------------------------------ Text

TSharedRef<SWidget> SBangoYapLineRow::MakeTextColumn()
{
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.VAlign(VAlign_Fill)
		.HAlign(HAlign_Fill)
		[
			SNew(SBox)
			.MaxDesiredHeight(Data.bPrompt ? 49 : RowHeight)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					MakeDialogueText()
				]
				+ SOverlay::Slot()
				.Padding(-2)
				[
					MakeErrorBorder()
				]
				+ SOverlay::Slot()
				.VAlign(VAlign_Top)
				.HAlign(HAlign_Right)
				.Padding(-4)
				[
					// The progression toggles, over the text's top-right corner, a little outside it (an entry's
					// line: on its entry's header instead).
					Data.bShowsProgression ? MakeProgression() : SNullWidget::NullWidget
				]
				+ SOverlay::Slot()
				.VAlign(VAlign_Bottom)
				.HAlign(HAlign_Right)
				.Padding(0, 0, 1, 1)
				[
					MakeLineIDTag()
				]
			]
		];

	if (Data.bPrompt)
	{
		Column->AddSlot()
		.AutoHeight()
		.Padding(0, 4, 0, 0)
		[
			SNew(SBox)
			.MaxDesiredHeight(20)
			[
				MakeTitleText()
			]
		];
	}

	// As Yap's fragment highlight: over the texts, while the line plays.
	TSharedRef<SWidget> Framed = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			Column
		]
		+ SOverlay::Slot()
		[
			MakeHighlight()
		];

	if (!CanEdit())
	{
		return Framed;
	}

	// Clicking anywhere on the texts opens the text editor (the corner widgets take their own clicks).
	return SAssignNew(TextCombo, SComboButton)
		.Cursor(EMouseCursor::Default)
		.HasDownArrow(false)
		.ButtonStyle(FAppStyle::Get(), "NoBorder")
		.ContentPadding(0)
		.HAlign(HAlign_Fill)
		.VAlign(VAlign_Fill)
		.MenuPlacement(MenuPlacement_BelowAnchor)
		.OnGetMenuContent(this, &SBangoYapLineRow::MakeTextMenu)
		.ButtonContent()
		[
			Framed
		];
}

TSharedRef<SWidget> SBangoYapLineRow::MakeTextMenu()
{
	TSharedRef<SBangoYapTextEditor> Editor = SNew(SBangoYapTextEditor)
		.Text(Data.Text)
		.TitleText(Data.TitleText)
		.bPrompt(Data.bPrompt)
		.TimeMode(Data.TimeMode)
		.PaddingSetting(Data.Padding)
		.OnApply_Lambda([this](const SBangoYapTextEditor::FResult& Result)
		{
			CloseMenus();
			// One change per field that changed (empty: unchanged), set in the order they're written.
			SetFields({
				{ TEXT("Text"), Result.Text },
				{ TEXT("TitleText"), Result.TitleText },
				{ TEXT("TimeMode"), Result.TimeMode },
				{ TEXT("Padding"), Result.Padding },
			});
		})
		.OnCancel_Lambda([this]() { CloseMenus(); });

	if (TextCombo.IsValid())
	{
		TextCombo->SetMenuContentWidgetToFocus(Editor->GetFocusWidget());
	}
	return Editor;
}

FText SBangoYapLineRow::GetDialogueText() const
{
	return FText::FromString(Data.Text.Source);
}

/** An alternate's (the same slot as the entry above) text steps back with its portrait: half the strength. */
static FLinearColor DimAlternateText(const FBangoYapLineData& Data, FLinearColor Color)
{
	if (Data.bAlternate)
	{
		Color.A *= 0.5f;
	}
	return Color;
}

FSlateColor SBangoYapLineRow::GetDialogueTextColor() const
{
	return DimAlternateText(Data, Data.Text.bLiteral ? BangoYapColor::LightGray : BangoYapColor::LightYellow);
}

FText SBangoYapLineRow::GetEmptyText() const
{
	if (Data.Text.bPresent && !Data.Text.Source.IsEmpty())
	{
		return FText::GetEmpty();
	}
	return LOCTEXT("DialogueText_None", "Dialogue Text (None)");
}

TSharedRef<SWidget> SBangoYapLineRow::MakeDialogueText()
{
	return SNew(SBorder)
		.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite))
		.BorderBackgroundColor_Lambda([this]()
		{
			// A little lighter while hovered, as a button would be.
			return FSlateColor(TextCombo.IsValid() && TextCombo->IsHovered() ? BangoYapColor::Gray.CopyWithNewOpacity(0.6f) : Data.GetBoxColor());
		})
		.ToolTipText(this, &SBangoYapLineRow::GetDialogueToolTip)
		.Padding(0)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			.Padding(4, 4, 4, 2)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Font(Data.Text.bLiteral || !Data.Text.bPresent ? FBangoYapEditorStyle::DialogueFont() : FBangoYapEditorStyle::TitleFont())
				.Text(this, &SBangoYapLineRow::GetDialogueText)
				.ColorAndOpacity(this, &SBangoYapLineRow::GetDialogueTextColor)
			]
			+ SOverlay::Slot()
			.VAlign(VAlign_Center)
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Visibility(EVisibility::HitTestInvisible)
				.Justification(ETextJustify::Center)
				.Font(FBangoYapEditorStyle::DialogueFont())
				.Text(this, &SBangoYapLineRow::GetEmptyText)
				.ColorAndOpacity(DimAlternateText(Data, BangoYapColor::White_Glass))
			]
		];
}

TSharedRef<SWidget> SBangoYapLineRow::MakeTitleText()
{
	const auto ShownTitle = [this]() -> const FTextValue&
	{
		return Data.TitleText;
	};
	const auto HasTitle = [this, ShownTitle]()
	{
		const FTextValue& Title = ShownTitle();
		return Title.bPresent && !Title.Source.IsEmpty();
	};

	return SNew(SBorder)
		.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite))
		.BorderBackgroundColor(Data.GetBoxColor())
		.ToolTipText(LOCTEXT("TitleText_ToolTip", "Title text: what the player sees in the list of choices (without one, the line's text). Click to edit."))
		.Padding(0)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			.Padding(4, 0)
			[
				SNew(STextBlock)
				.Font(FBangoYapEditorStyle::TitleFont())
				.Text_Lambda([ShownTitle]() { return FText::FromString(ShownTitle().Source); })
				.ColorAndOpacity_Lambda([this, ShownTitle]()
				{
					const FTextValue& Title = ShownTitle();
					return FSlateColor(DimAlternateText(Data, Title.bLiteral || !Title.bPresent ? BangoYapColor::YellowGray : BangoYapColor::LightYellow));
				})
			]
			+ SOverlay::Slot()
			.VAlign(VAlign_Center)
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Visibility_Lambda([HasTitle]() { return HasTitle() ? EVisibility::Hidden : EVisibility::HitTestInvisible; })
				.Font(FBangoYapEditorStyle::TitleFont())
				.Text(LOCTEXT("TitleText_None", "Title Text (None)"))
				.ColorAndOpacity(DimAlternateText(Data, BangoYapColor::White_Glass))
			]
		];
}

TSharedRef<SWidget> SBangoYapLineRow::MakeLineIDTag()
{
	// The line's ID is its text's key; a line without one (TEXT_INV, or text that isn't a literal) has no ID or audio.
	const bool bHasKey = Data.Text.bLiteral && !Data.Text.Key.IsEmpty();

	TSharedRef<SWidget> IDText = SNullWidget::NullWidget;
	if (bHasKey)
	{
		IDText = SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			// As Yap: white with audio, dark without (Yap's is black; a little lighter here, to read).
			.ColorAndOpacity_Lambda([this]()
			{
				return FSlateColor(GetShownAudio() ? BangoYapColor::White : BangoYapColor::Gray);
			})
			.Text(FText::FromString(Data.Text.Key))
			.ToolTipText_Lambda([this]()
			{
				const FString& Key = Data.Text.Key;
				const UObject* Audio = GetShownAudio();
				return Audio
					? FText::Format(LOCTEXT("LineID_Audio", "Line ID: {0}\nAudio: {1}"), FText::FromString(Key), FText::FromString(Audio->GetName()))
					: FText::Format(LOCTEXT("LineID_NoAudio", "Line ID: {0}\nNo audio: the broker finds none for this ID."), FText::FromString(Key));
			});
	}

	// An entry's line: its badge (with the entry's flags and jump; the badge is the flags button). Otherwise the plain
	// badge, with the ID only.
	TSharedRef<SWidget> Badge = SNullWidget::NullWidget;
	if (MakeIDTag)
	{
		Badge = MakeIDTag(IDText);
	}
	else if (bHasKey)
	{
		Badge = SNew(SBox)
			.MinDesiredWidth(28)
			.MinDesiredHeight(20)
			[
				SNew(SBorder)
				.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Icon_IDTag))
				.BorderBackgroundColor(BangoYapColor::DarkGray)
				.Padding(5, 3, 5, 3)
				[
					IDText
				]
			];
	}
	if (Badge == SNullWidget::NullWidget)
	{
		return SNullWidget::NullWidget;
	}

	return SNew(SHorizontalBox)
		// Plays the line's audio; only there when the broker finds some.
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0, 0, 2, 0)
		[
			SNew(SButton)
			.Cursor(EMouseCursor::Default)
			.ButtonStyle(&FBangoYapEditorStyle::Get().GetWidgetStyle<FButtonStyle>(FBangoYapEditorStyle::ButtonStyle_RowControls))
			.ContentPadding(FMargin(3, 2))
			.Visibility_Lambda([this]() { return GetShownAudio() ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText_Lambda([this]()
			{
				const UObject* Audio = GetShownAudio();
				return FText::Format(LOCTEXT("LineID_Play", "Play the line's audio ({0})"), FText::FromString(Audio ? Audio->GetName() : FString()));
			})
			.OnClicked_Lambda([this]()
			{
				if (USoundBase* Sound = Cast<USoundBase>(GetShownAudio()))
				{
					if (GEditor)
					{
						GEditor->PlayPreviewSound(Sound);
					}
				}
				return FReply::Handled();
			})
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush("ClassIcon.SoundWave"))
				.DesiredSizeOverride(FVector2D(12, 12))
				.ColorAndOpacity(FSlateColor::UseForeground())
			]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			Badge
		];
}

// ------------------------------------------------------------------------------------------------ Stage 6: state

UObject* SBangoYapLineRow::GetShownAudio() const
{
	return LineAudio.Get();
}

FSlateColor SBangoYapLineRow::GetHighlightColor() const
{
	// As Yap's BorderBackgroundColor_FragmentHighlight: white glass while it plays, yellow while it waits to be
	// advanced, fading out over half a second after.
	const double Now = FPlatformTime::Seconds();
	if (const FYapActiveLine* Line = FindActiveLine())
	{
		if (Line->bAwaitingAdvance)
		{
			LastPlayingTime = Now;
			return BangoYapColor::Yellow_Glass;
		}
		if (!Line->bFinished)
		{
			LastPlayingTime = Now;
			return BangoYapColor::White_Glass;
		}
	}

	if (LastPlayingTime < 0.0 || !(GEditor && GEditor->PlayWorld))
	{
		LastPlayingTime = -1.0;
		return FLinearColor::Transparent;
	}

	constexpr double FadeTime = 0.5;
	FLinearColor Color = BangoYapColor::White_Glass;
	Color.A *= 1.0f - (float)FMath::Clamp((Now - LastPlayingTime) / FadeTime, 0.0, 1.0);
	return Color;
}

TSharedRef<SWidget> SBangoYapLineRow::MakeHighlight()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
		.Visibility_Lambda([this]()
		{
			return GetHighlightColor().GetSpecifiedColor().A > 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		.BorderBackgroundColor(this, &SBangoYapLineRow::GetHighlightColor);
}

TSharedRef<SWidget> SBangoYapLineRow::MakeErrorBorder()
{
	// As Yap's error state: a red marquee round the text box (the reasons are in its tooltip).
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("MarqueeSelection"))
		.Visibility(Problems.Num() > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
		.BorderBackgroundColor(BangoYapColor::Red);
}

void SBangoYapLineRow::FindProblems()
{
	Problems.Reset();

	if (!Data.Target.bValid || Data.Target.Speaker.Kind == ECharacterRefKind::Other)
	{
		Problems.Add(FText::Format(LOCTEXT("Problem_Target", "The speaker ({0}) isn't an actor (@name): characters are entities, and who a line is said to is set with SetSpeechFocus."), FText::FromString(Data.TargetText)));
	}

	if (Data.bMoodIsLiteral && !Data.Mood.IsEmpty() && !FindMoodTag(Data.Mood).IsValid())
	{
		Problems.Add(FText::Format(LOCTEXT("Problem_Mood", "'{0}' isn't a mood under any speech config's mood root."), FText::FromString(Data.Mood)));
	}

	if (Timing.bManualMissingTime)
	{
		Problems.Add(LOCTEXT("Problem_ManualTime", "Specified time, but no time is given (it's the padding): the line won't run."));
	}
}

FText SBangoYapLineRow::GetDialogueToolTip() const
{
	const FText Hint = CanEdit() ? LOCTEXT("DialogueText_ClickToEdit", "Click to edit") : FText::GetEmpty();

	TArray<FText> Lines(Problems);
	if (Data.Text.bFormatted)
	{
		// The row shows the pattern; say what fills its placeholders.
		Lines.Add(Data.Text.FormatValues.IsEmpty()
			? LOCTEXT("DialogueText_Formatted_NoValues", "Formatted (FormatText), with no values.")
			: FText::Format(LOCTEXT("DialogueText_Formatted", "Formatted with: {0}"), FText::FromString(Data.Text.FormatValues)));
	}
	if (!Hint.IsEmpty())
	{
		Lines.Add(Hint);
	}
	return FText::Join(FText::FromString(TEXT("\n")), Lines);
}

TSharedRef<SWidget> SBangoYapLineRow::MakeLowDetailSpeaker() const
{
	// As Yap's CreateSpeakerImageWidget_LowDetail: a rounded box in the speaker's colour.
	const UYapCharacterAsset* Asset = FindCharacter(Data.Target.Speaker);
	FLinearColor Color = Asset ? Asset->GetCharacterColor() : BangoYapColor::Gray;
	if (!Data.bPrompt)
	{
		Color = BangoYapColor::Desaturate(Color, 0.25f);
		Color.A *= 0.65f;
	}

	const int32 Size = FMath::Max(PortraitSize + 2 * PortraitBorder, RowHeight);
	return SNew(SBox)
		.WidthOverride(Size)
		.HeightOverride(Size)
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(Color)
		];
}

#undef LOCTEXT_NAMESPACE
