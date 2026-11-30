#include "SBangoYapBlockHeader.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapLineTiming.h"
#include "BangoYapFieldWriter.h"
#include "Editor.h"
#include "SBangoEntryDragRow.h"
#include "SBangoYapEntryStatements.h"
#include "SBangoYapLineRow.h"
#include "SBangoYapLineSettings.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "YapBase/YapSpeechConfig.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

using namespace BangoYapEditor;

namespace BangoYapBlockHeaderPrivate
{
	// Speech's RunMode values (EBangoYapRunMode).
	constexpr int32 RunAll = 1;
	constexpr int32 SelectOne = 2;
	constexpr int32 SelectRandom = 3;

	// As Yap's style: the node header (Bold 15), the group label (Normal 15), the sequencing text (Italic 9).
	static FSlateFontInfo HeaderFont() { return FCoreStyle::GetDefaultFontStyle("Bold", 15); }
	static FSlateFontInfo LabelFont() { return FCoreStyle::GetDefaultFontStyle("Regular", 15); }
	static FSlateFontInfo SequencingFont() { return FCoreStyle::GetDefaultFontStyle("Italic", 9); }

	/** The run mode as it'll run: the speech's, or run all (an expression: unknown, 0). */
	static int32 GetRunMode(const FSettingValue& Value)
	{
		switch (Value.Kind)
		{
			case FSettingValue::EKind::Value: return Value.Value;
			case FSettingValue::EKind::Default: return RunAll;
			default: return 0;
		}
	}

	/** Yap's sequencing button: its icon, colour, label and tooltip for each mode. */
	static const FSlateBrush* SequencingBrush(int32 Mode)
	{
		switch (Mode)
		{
			case RunAll: return FAppStyle::Get().GetBrush("Icons.SortDown");
			case SelectOne: return FAppStyle::Get().GetBrush("LevelEditor.Profile");
			case SelectRandom: return FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Icon_Random);
			default: return FAppStyle::Get().GetBrush("Icons.Help");
		}
	}

	static FLinearColor SequencingColor(int32 Mode)
	{
		switch (Mode)
		{
			case RunAll: return BangoYapColor::LightBlue;
			case SelectOne: return BangoYapColor::LightOrange;
			case SelectRandom: return BangoYapColor::LightCyan;
			default: return BangoYapColor::LightYellow;
		}
	}

	static FText SequencingLabel(int32 Mode)
	{
		switch (Mode)
		{
			case RunAll: return LOCTEXT("Sequencing_RunAll", "Run All");
			case SelectOne: return LOCTEXT("Sequencing_SelectOne", "Select One");
			case SelectRandom: return LOCTEXT("Sequencing_SelectRandom", "Select Random");
			default: return FText::GetEmpty();
		}
	}

	static FText SequencingToolTip(int32 Mode)
	{
		switch (Mode)
		{
			case RunAll: return LOCTEXT("Sequencing_RunAll_ToolTip", "Starting from the top, run every line reached");
			case SelectOne: return LOCTEXT("Sequencing_SelectOne_ToolTip", "Starting from the top, run the first line reached, and only that one");
			case SelectRandom: return LOCTEXT("Sequencing_SelectRandom_ToolTip", "Run one of the lines reached, chosen at random");
			default: return FText::GetEmpty();
		}
	}
}

// ================================================================================================ Data

TOptional<EBangoYapBlockKind> FBangoYapBlockData::GetKind(const FString& CommandName)
{
	if (CommandName == TEXT("Speech"))
	{
		return EBangoYapBlockKind::Speech;
	}
	if (CommandName == TEXT("Prompt"))
	{
		return EBangoYapBlockKind::Prompt;
	}
	if (CommandName == TEXT("Conversation"))
	{
		return EBangoYapBlockKind::Conversation;
	}
	return TOptional<EBangoYapBlockKind>();
}

const TCHAR* FBangoYapBlockData::GetNameLabel() const
{
	return Kind == EBangoYapBlockKind::Conversation ? TEXT("Name") : TEXT("Config");
}

FBangoYapBlockData FBangoYapBlockData::FromContext(const FBangoNodeDecoratorContext& Context)
{
	FBangoYapBlockData Data;
	Data.Kind = GetKind(Context.CommandName).Get(EBangoYapBlockKind::Speech);
	Data.bDisabled = Context.bDisabled;

	if (!Context.Layout)
	{
		return Data;
	}
	const FBangoNodeLayout& Layout = *Context.Layout;
	Data.Writer = FFieldWriter(Layout, Context.SetFieldValue);

	if (Data.Kind == EBangoYapBlockKind::Speech)
	{
		Data.RunMode = ReadSetting(Layout, ELineSetting::RunMode);
		Data.Interruptible = ReadSetting(Layout, ELineSetting::Interruptible);
		Data.Advance = ReadSetting(Layout, ELineSetting::Advance);
	}

	const FString NameText = GetFieldText(Layout, Data.GetNameLabel());
	if (!NameText.IsEmpty() && NameText != TEXT("nil"))
	{
		Data.bNameIsLiteral = ParseStringLiteral(NameText, Data.Name);
		if (!Data.bNameIsLiteral)
		{
			Data.Name = NameText;
		}
	}
	return Data;
}

bool FBangoYapBlockData::HeaderCoversField(const FBangoNodeDecoratorContext& Context, int32 FieldIndex)
{
	if (!Context.Layout || !Context.Layout->Fields.IsValidIndex(FieldIndex) || !Context.SetFieldValue)
	{
		return false;
	}

	const FBangoNodeLayout& Layout = *Context.Layout;
	const FString& Label = Layout.Fields[FieldIndex].Label;
	const TOptional<EBangoYapBlockKind> Kind = GetKind(Context.CommandName);
	const bool bConversation = Kind.IsSet() && Kind.GetValue() == EBangoYapBlockKind::Conversation;

	if (Kind.IsSet() && Kind.GetValue() == EBangoYapBlockKind::Speech)
	{
		if (Label == TEXT("RunMode"))
		{
			return ReadSetting(Layout, ELineSetting::RunMode).Kind != FSettingValue::EKind::Expression;
		}
		if (Label == TEXT("Interruptible"))
		{
			return ReadSetting(Layout, ELineSetting::Interruptible).Kind != FSettingValue::EKind::Expression;
		}
		if (Label == TEXT("Advance"))
		{
			return ReadSetting(Layout, ELineSetting::Advance).Kind != FSettingValue::EKind::Expression;
		}
	}

	const TCHAR* NameLabel = bConversation ? TEXT("Name") : TEXT("Config");
	if (Label == NameLabel)
	{
		const FString Text = GetFieldText(Layout, NameLabel);
		FString Unused;
		return Text.IsEmpty() || Text == TEXT("nil") || ParseStringLiteral(Text, Unused);
	}
	return false;
}

// ================================================================================================ Header

void SBangoYapBlockHeader::Construct(const FArguments& InArgs)
{
	Data = InArgs._Data;

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(2, 0)
		[
			MakeKindLabel()
		];

	if (Data.Kind == EBangoYapBlockKind::Speech)
	{
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(2, 0)
		[
			MakeSequencingButton()
		];
	}

	// As Yap's group label: on the right, grey.
	Row->AddSlot()
	.FillWidth(1.0f)
	.HAlign(HAlign_Right)
	.VAlign(VAlign_Center)
	.Padding(8, 0, Data.Kind == EBangoYapBlockKind::Speech ? 6 : 2, 0)
	[
		Data.Kind == EBangoYapBlockKind::Conversation ? MakeNameBox() : MakeConfigButton()
	];

	if (Data.Kind == EBangoYapBlockKind::Speech)
	{
		Row->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(SBangoYapProgressionSettings)
			.Interruptible(Data.Interruptible)
			.Advance(Data.Advance)
			.bSpeech(true)
			.bEditable(Data.Writer.CanEdit())
			.OnSet_Lambda([this](ELineSetting Setting, int32 Value)
			{
				SetFields({ { GetSettingLabel(Setting), MakeSettingScript(Setting, Value) } });
			})
		];
	}

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(HeaderWidth)
		.Padding(0, 2, 0, 4)
		.RenderOpacity(Data.bDisabled ? 0.4f : 1.0f)
		[
			Row
		]
	];
}

bool SBangoYapBlockHeader::SetFields(const TArray<FFieldChange>& Changes)
{
	// Kept alive in case setting a field draws the node again.
	TSharedRef<SWidget> Self = AsShared();
	return Data.Writer.SetFields(Changes);
}

TSharedRef<SWidget> SBangoYapBlockHeader::MakeKindLabel()
{
	// Yap's node header: its talk / prompt mode title. (Yap's is a button that switches the node between them; here
	// they're different commands.)
	FText Label;
	FText HeaderToolTip;
	switch (Data.Kind)
	{
		case EBangoYapBlockKind::Speech:
			Label = LOCTEXT("Header_Talk", "Talk");
			HeaderToolTip = LOCTEXT("Header_Talk_ToolTip", "A speech: the lines in its block, said one after another (run all) or one of them. In a Conversation, part of it; otherwise free speech.");
			break;
		case EBangoYapBlockKind::Prompt:
			Label = LOCTEXT("Header_Prompt", "Prompt");
			HeaderToolTip = LOCTEXT("Header_Prompt_ToolTip", "A player prompt: the AddPrompt entries reached in its block are the player's choices. Must be in a Conversation.");
			break;
		default:
			Label = LOCTEXT("Header_Conversation", "Conversation");
			HeaderToolTip = LOCTEXT("Header_Conversation_ToolTip", "A conversation: the speech and prompts run in its block are part of it. Waits while another conversation is open.");
			break;
	}

	return SNew(STextBlock)
		.Text(Label)
		.ToolTipText(HeaderToolTip)
		.Font(BangoYapBlockHeaderPrivate::HeaderFont())
		.ColorAndOpacity(BangoYapColor::White)
		.SimpleTextMode(true);
}

TSharedRef<SWidget> SBangoYapBlockHeader::MakeSequencingButton()
{
	using namespace BangoYapBlockHeaderPrivate;

	const int32 Mode = GetRunMode(Data.RunMode);
	const bool bExpression = Data.RunMode.Kind == FSettingValue::EKind::Expression;

	FText Label = bExpression ? FText::FromString(Data.RunMode.Text) : SequencingLabel(Mode);
	FText HeaderToolTip = bExpression
		? FText::Format(LOCTEXT("Sequencing_Expression", "Run mode: {0} (only known while playing; change it in the node's RunMode field)"), FText::FromString(Data.RunMode.Text))
		: FText::Format(LOCTEXT("Sequencing_ToolTip", "{0} ({1})\nClick for the next run mode."), SequencingToolTip(Mode),
			FText::FromString(Data.RunMode.IsDefault() ? FString(TEXT("the default")) : MakeSettingScript(ELineSetting::RunMode, Mode)));

	// As Yap's: 120 wide, the icon then the italic label, both in the mode's colour.
	return SNew(SBox)
		.WidthOverride(120)
		[
			SNew(SButton)
			.Cursor(EMouseCursor::Default)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(2, 1, 2, 1))
			.HAlign(HAlign_Left)
			.IsEnabled(Data.Writer.CanEdit() && !bExpression)
			.ToolTipText(HeaderToolTip)
			.OnClicked_Lambda([this, Mode]()
			{
				// Run all is the default, so it's written as nil.
				const int32 Next = Mode % 3 + 1;
				SetFields({ { TEXT("RunMode"), Next == RunAll ? FString(TEXT("nil")) : MakeSettingScript(ELineSetting::RunMode, Next) } });
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0, 0, 4, 0)
				[
					SNew(SImage)
					.DesiredSizeOverride(FVector2D(16, 16))
					.Image(SequencingBrush(Mode))
					.ColorAndOpacity(SequencingColor(Mode))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(4, 0, 0, 0)
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(SequencingFont())
					.ColorAndOpacity(SequencingColor(Mode))
					.SimpleTextMode(true)
				]
			]
		];
}

// ------------------------------------------------------------------------------------------------ Config

TSharedRef<SWidget> SBangoYapBlockHeader::MakeConfigButton()
{
	using namespace BangoYapBlockHeaderPrivate;

	const bool bSet = !Data.Name.IsEmpty();
	const FName DefaultName = GetDefaultSpeechConfigName();

	FText Label;
	FText HeaderToolTip;
	FLinearColor Color = BangoYapColor::LightGray;

	if (!bSet)
	{
		// The default config, a little dimmer.
		Label = FText::FromName(DefaultName);
		HeaderToolTip = FText::Format(LOCTEXT("Config_Default", "Speech config: the project's default ({0})"), FText::FromName(DefaultName));
		Color.A = 0.6f;
	}
	else if (!Data.bNameIsLiteral)
	{
		Label = FText::FromString(Data.Name);
		HeaderToolTip = FText::Format(LOCTEXT("Config_Expression", "Speech config: {0} (only known while playing; change it in the node's Config field)"), FText::FromString(Data.Name));
		Color = BangoYapColor::LightYellow;
	}
	else
	{
		Label = FText::FromString(Data.Name);
		const bool bFound = FindSpeechConfig(FName(*Data.Name)) != nullptr;
		HeaderToolTip = bFound
			? FText::Format(LOCTEXT("Config_Set", "Speech config: {0}"), Label)
			: FText::Format(LOCTEXT("Config_NotFound", "Speech config: {0} (there's no speech config with this name)"), Label);
		if (!bFound)
		{
			Color = BangoYapColor::Red;
		}
	}

	TSharedRef<SWidget> Text = SNew(STextBlock)
		.Text(Label)
		.Font(LabelFont())
		.ColorAndOpacity(Color)
		.SimpleTextMode(true);

	if (!Data.Writer.CanEdit() || !Data.bNameIsLiteral)
	{
		return SNew(SBox).ToolTipText(HeaderToolTip)[Text];
	}

	return SAssignNew(ConfigCombo, SComboButton)
		.HasDownArrow(false)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(4, 0))
		.MenuPlacement(MenuPlacement_BelowRightAnchor)
		.ToolTipText(FText::Format(LOCTEXT("Config_ToolTip_Edit", "{0}\nClick to choose another."), HeaderToolTip))
		.OnGetMenuContent(this, &SBangoYapBlockHeader::MakeConfigMenu)
		.ButtonContent()
		[
			Text
		];
}

TSharedRef<SWidget> SBangoYapBlockHeader::MakeConfigMenu()
{
	FMenuBuilder Menu(true, nullptr);

	const FString Current = Data.Name;
	const FName DefaultName = GetDefaultSpeechConfigName();

	Menu.AddMenuEntry(
		FText::Format(LOCTEXT("ConfigMenu_Default", "The project's default ({0})"), FText::FromName(DefaultName)),
		LOCTEXT("ConfigMenu_Default_ToolTip", "No config given (nil): the one in Project Settings > Plugins > Yap > Default Speech Config"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateLambda([this]() { SetFields({ { Data.GetNameLabel(), FString(TEXT("nil")) } }); }),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([Current]() { return Current.IsEmpty(); })),
		NAME_None,
		EUserInterfaceActionType::RadioButton);

	Menu.BeginSection(NAME_None, LOCTEXT("ConfigMenu_Configs", "Speech Configs"));
	for (const UYapSpeechConfig* Config : GetAllSpeechConfigs())
	{
		const FString ConfigName = Config->GetConfigName().ToString();
		Menu.AddMenuEntry(
			FText::FromString(ConfigName),
			FText::Format(LOCTEXT("ConfigMenu_Config_ToolTip", "{0} ({1})"), FText::FromString(ConfigName), FText::FromString(Config->GetPathName())),
			FSlateIcon(),
			FUIAction(
				FExecuteAction::CreateLambda([this, ConfigName]() { SetFields({ { Data.GetNameLabel(), MakeStringLiteral(ConfigName) } }); }),
				FCanExecuteAction(),
				FIsActionChecked::CreateLambda([Current, ConfigName]() { return Current == ConfigName; })),
			NAME_None,
			EUserInterfaceActionType::RadioButton);
	}
	Menu.EndSection();

	return Menu.MakeWidget();
}

// ------------------------------------------------------------------------------------------------ Name

TSharedRef<SWidget> SBangoYapBlockHeader::MakeNameBox()
{
	using namespace BangoYapBlockHeaderPrivate;

	if (!Data.Writer.CanEdit() || !Data.bNameIsLiteral)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Data.Name))
			.ToolTipText(Data.bNameIsLiteral
				? LOCTEXT("Name_ToolTip", "The conversation's name, for the game")
				: FText::Format(LOCTEXT("Name_Expression", "The conversation's name: {0} (only known while playing; change it in the node's Name field)"), FText::FromString(Data.Name)))
			.Font(LabelFont())
			.ColorAndOpacity(Data.bNameIsLiteral ? BangoYapColor::LightGray : BangoYapColor::LightYellow);
	}

	return SNew(SEditableText)
		.Text(FText::FromString(Data.Name))
		.HintText(LOCTEXT("Name_Hint", "No name"))
		.ToolTipText(LOCTEXT("Name_ToolTip_Edit", "The conversation's name, for the game (its events have it). Click to type it; empty for none."))
		.Font(LabelFont())
		.ColorAndOpacity(BangoYapColor::LightGray)
		.Justification(ETextJustify::Right)
		.SelectAllTextWhenFocused(true)
		.OnTextCommitted_Lambda([this](const FText& NewText, ETextCommit::Type CommitType)
		{
			if (CommitType == ETextCommit::OnCleared)
			{
				return;
			}
			const FString NewName = NewText.ToString().TrimStartAndEnd();
			if (NewName == Data.Name)
			{
				return;
			}
			SetFields({ { TEXT("Name"), NewName.IsEmpty() ? FString(TEXT("nil")) : MakeStringLiteral(NewName) } });
		});
}

// ================================================================================================ Entry rows

SBangoYapEntryRow::EConditionSense SBangoYapEntryRow::GetConditionSense(const FString& Condition)
{
	FString Text = Condition.TrimStartAndEnd();
	bool bNot = false;
	if (Text.StartsWith(TEXT("!")))
	{
		bNot = true;
		Text = Text.Mid(1).TrimStart();
	}
	if (Text.Len() < 2 || Text[0] != TEXT('(') || Text[Text.Len() - 1] != TEXT(')'))
	{
		return EConditionSense::None;
	}
	// The first ( must close at the last ): `(a) and (b)` starts and ends with them, but isn't wrapped whole. What's in
	// a string doesn't count.
	int32 Depth = 0;
	bool bInString = false;
	for (int32 i = 0; i < Text.Len(); ++i)
	{
		const TCHAR C = Text[i];
		if (bInString)
		{
			if (C == TEXT('\\'))
			{
				++i;
			}
			else if (C == TEXT('"'))
			{
				bInString = false;
			}
			continue;
		}
		if (C == TEXT('"'))
		{
			bInString = true;
		}
		else if (C == TEXT('('))
		{
			++Depth;
		}
		else if (C == TEXT(')'))
		{
			--Depth;
			if (Depth == 0 && i != Text.Len() - 1)
			{
				return EConditionSense::None;
			}
		}
	}
	if (Depth != 0)
	{
		return EConditionSense::None;
	}
	return bNot ? EConditionSense::SkipIf : EConditionSense::SayIf;
}

FString SBangoYapEntryRow::ToggleConditionSense(const FString& Condition)
{
	const EConditionSense Sense = GetConditionSense(Condition);
	const FString Text = Condition.TrimStartAndEnd();
	if (Sense == EConditionSense::SkipIf)
	{
		return Text.Mid(1).TrimStart();
	}
	if (Sense == EConditionSense::SayIf)
	{
		return TEXT("!") + Text;
	}
	return Condition;
}

FString SBangoYapEntryRow::GetConditionInner(const FString& Condition)
{
	const EConditionSense Sense = GetConditionSense(Condition);
	if (Sense == EConditionSense::None)
	{
		return Condition;
	}
	FString Text = Condition.TrimStartAndEnd();
	if (Sense == EConditionSense::SkipIf)
	{
		Text = Text.Mid(1).TrimStart();
	}
	// Without the ( and ) that wrap it whole.
	return Text.Mid(1, Text.Len() - 2).TrimStartAndEnd();
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeSenseButton(const FString& Condition, const TFunction<void(const FString&)>& SetCondition, bool bPrompt)
{
	const EConditionSense Sense = GetConditionSense(Condition);
	if (Sense == EConditionSense::None)
	{
		return SNullWidget::NullWidget;
	}
	const bool bSkip = Sense == EConditionSense::SkipIf;
	const bool bCanToggle = (bool)SetCondition && !(GEditor && GEditor->PlayWorld);
	return SNew(SButton)
		.ButtonStyle(&FBangoYapEditorStyle::Get().GetWidgetStyle<FButtonStyle>(FBangoYapEditorStyle::ButtonStyle_RowControls))
		.ContentPadding(FMargin(4, 1))
		.IsEnabled(bCanToggle)
		.ToolTipText(bPrompt
			? (bSkip ? LOCTEXT("Sense_HideTip", "Its options are hidden while the condition holds (it starts with !). Click to make it Show if.")
				: LOCTEXT("Sense_ShowTip", "Its options are shown while the condition holds. Click to make it Hide if (a ! in front)."))
			: (bSkip ? LOCTEXT("Sense_SkipTip", "Skipped if the condition holds (it starts with !). Click to make it Say if.")
				: LOCTEXT("Sense_SayTip", "Said if the condition holds. Click to make it Skip if (a ! in front).")))
		.OnClicked_Lambda([Condition, SetCondition]()
		{
			if (SetCondition)
			{
				SetCondition(ToggleConditionSense(Condition));
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock)
			.Text(bPrompt ? (bSkip ? LOCTEXT("Sense_Hide", "Hide if:") : LOCTEXT("Sense_Show", "Show if:"))
				: (bSkip ? LOCTEXT("Sense_Skip", "Skip if:") : LOCTEXT("Sense_Say", "Say if:")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity(bSkip ? BangoYapColor::Red : BangoYapColor::LightGray)
		];
}

TSharedRef<SWidget> SBangoYapEntryRow::Make(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	// The condition as written.
	const FString ConditionText = Context.DefaultEntry == Entry || !Context.EntryConditions.IsValidIndex(Entry) ? FString() : Context.EntryConditions[Entry];

	TSharedPtr<SWidget> Condition;
	const EConditionSense Sense = GetConditionSense(ConditionText);
	if (Sense != EConditionSense::None && Context.MakeEntryConditionWidgetWithView)
	{
		// The Say if / Skip if button stands for the ( ) (or !( )) around the condition, so the box shows and edits only
		// what's inside it, and puts the same wrapping back on what's typed (typed empty: no condition, so it always
		// passes and the button goes).
		FBangoConditionView View;
		View.Shown = GetConditionInner(ConditionText);
		const bool bSkip = Sense == EConditionSense::SkipIf;
		View.Write = [bSkip](const FString& Typed) -> FString
		{
			const FString Inner = Typed.TrimStartAndEnd();
			if (Inner.IsEmpty())
			{
				return FString();
			}
			return FString::Printf(TEXT("%s(%s)"), bSkip ? TEXT("!") : TEXT(""), *Inner);
		};
		Condition = Context.MakeEntryConditionWidgetWithView(Entry, View);
	}
	else if (Context.MakeEntryConditionWidget)
	{
		Condition = Context.MakeEntryConditionWidget(Entry);
	}
	else
	{
		// Not editable here: the condition as written.
		const FString Text = Context.EntryConditions.IsValidIndex(Entry) ? Context.EntryConditions[Entry] : FString();
		Condition = SNew(STextBlock)
			.Text(Context.DefaultEntry == Entry ? LOCTEXT("EntryRow_Default", "Default") : Text.IsEmpty() ? LOCTEXT("EntryRow_Always", "Always") : FText::FromString(Text))
			.ColorAndOpacity(Text.IsEmpty() ? BangoYapColor::Gray : BangoYapColor::LightGray);
	}

	// How to write a new condition (for the Say if / Skip if button).
	TFunction<void(const FString&)> SetCondition;
	if (Context.SetEntryCondition)
	{
		SetCondition = [SetEntryCondition = Context.SetEntryCondition, Entry](const FString& NewCondition)
		{
			FString Error;
			if (!SetEntryCondition(Entry, NewCondition, Error) && !Error.IsEmpty())
			{
				BangoYapEditor::FFieldWriter::ReportError(Error);
			}
		};
	}

	return SNew(SBangoYapEntryRow)
		.Data(FBangoYapBlockData::FromContext(Context))
		.Entry(Entry)
		.ConditionWidget(Condition)
		.ConditionText(ConditionText)
		.SetCondition(SetCondition)
		.bDefault(Context.DefaultEntry == Entry)
		.bDisabled(Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry])
		.bHasDebug(Context.bHasEntryDebug)
		.bDebugPassed(!Context.bHasEntryDebug || (Context.DebugEntryPassed.IsValidIndex(Entry) && Context.DebugEntryPassed[Entry]))
		.bDebugRunning(Context.bHasEntryDebug && Context.DebugRunningEntry == Entry);
}

TFunction<TSharedRef<SWidget>()> SBangoYapEntryRow::MakeDragVisual(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	// Everything taken now: the context is gone by the time it's dragged.
	const FBangoYapBlockData BlockData = FBangoYapBlockData::FromContext(Context);
	const FString ConditionText = Context.EntryConditions.IsValidIndex(Entry) ? Context.EntryConditions[Entry] : FString();
	const bool bDefault = Context.DefaultEntry == Entry;
	const bool bDisabled = Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry];
	TArray<FBangoYapLineData> Lines;
	if (Context.EntryStatements.IsValidIndex(Entry))
	{
		for (const TSharedPtr<FBangoNodeDecoratorContext>& Statement : Context.EntryStatements[Entry])
		{
			if (Statement.IsValid())
			{
				FBangoYapLineData& Line = Lines.Add_GetRef(FBangoYapLineData::FromContext(*Statement));
				Line.SetFieldValue = nullptr;
			}
		}
	}

	return [BlockData, ConditionText, bDefault, bDisabled, Lines, Entry]() -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot()
		.AutoHeight()
		[
			SNew(SBangoYapEntryRow)
			.Data(BlockData)
			.Entry(Entry)
			.ConditionWidget(SNew(STextBlock)
				.Text(bDefault ? LOCTEXT("EntryRow_Default", "Default") : ConditionText.IsEmpty() ? LOCTEXT("EntryRow_Always", "Always") : FText::FromString(ConditionText))
				.ColorAndOpacity(ConditionText.IsEmpty() ? BangoYapColor::Gray : BangoYapColor::LightGray))
			.bDefault(bDefault)
			.bDisabled(bDisabled)
		];
		for (const FBangoYapLineData& Line : Lines)
		{
			Box->AddSlot()
			.AutoHeight()
			.Padding(SBangoYapEntryStatements::StatementIndent, 2, 0, 2)
			[
				SNew(SBangoYapLineRow).Data(Line)
			];
		}
		return Box;
	};
}

namespace BangoYapEntryRowPrivate
{
	TSharedRef<SWidget> MakeAddButton(const FText& Label, const FText& Tip, TFunction<void()> OnClicked)
	{
		return SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(4, 1))
			.ToolTipText(Tip)
			.OnClicked_Lambda([OnClicked]()
			{
				OnClicked();
				return FReply::Handled();
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0, 0, 3, 0)
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush("Icons.Plus"))
					.DesiredSizeOverride(FVector2D(10, 10))
					.ColorAndOpacity(BangoYapColor::LightGray)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Label)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
					.ColorAndOpacity(BangoYapColor::LightGray)
				]
			];
	}
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeRowsArea(const FBangoNodeDecoratorContext& Context)
{
	using namespace BangoYapEntryRowPrivate;

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 Entry = 0; Entry < Context.EntryConditions.Num(); ++Entry)
	{
		Rows->AddSlot()
		.AutoHeight()
		.Padding(0, 2)
		[
			MakeRow(Context, Entry)
		];
	}

	// Adding entries (the output column has no Add pin button with a rows area).
	const bool bPrompt = Context.CommandName == TEXT("Prompt");
	TSharedRef<SHorizontalBox> AddButtons = SNew(SHorizontalBox);
	if (Context.AddEntry)
	{
		TFunction<void()> AddEntry = Context.AddEntry;
		AddButtons->AddSlot()
		.AutoWidth()
		[
			MakeAddButton(LOCTEXT("AddEntry", "Entry"),
				bPrompt ? LOCTEXT("AddEntryTip_Prompt", "Add an entry, above the default: a condition, and the options shown while it holds.")
					: LOCTEXT("AddEntryTip_Speech", "Add an entry, above the default: a condition, and the lines said when it's chosen."),
				[AddEntry]() { AddEntry(); })
		];
	}
	// No button for the default: Speech and Prompt keep it themselves (DefaultWhenAllConditional), there exactly when
	// every enabled entry has a condition. One that should be there and isn't (a script typed so) is marked here.
	if (Context.bDefaultMissing)
	{
		Rows->AddSlot()
		.AutoHeight()
		.Padding(Bango::NodePins::EdgeInset + 4.0f, 2.0f, Bango::NodePins::EdgeInset, 0.0f)
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(BangoYapColor::Red.CopyWithNewOpacity(0.25f))
			.Padding(FMargin(6, 2))
			.ToolTipText(FText::FromString(Context.DefaultProblem))
			[
				SNew(STextBlock)
				.Text(bPrompt ? LOCTEXT("DefaultMissing_Prompt", "No bypass: every entry has a condition") : LOCTEXT("DefaultMissing_Speech", "No default: every entry has a condition"))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(BangoYapColor::Red)
			]
		];
	}
	Rows->AddSlot()
	.AutoHeight()
	.Padding(Bango::NodePins::EdgeInset + 4.0f, 2.0f, Bango::NodePins::EdgeInset, 4.0f)
	[
		AddButtons
	];
	return Rows;
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeRow(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	using namespace BangoYapEntryRowPrivate;

	const bool bInRow = Context.EntryDrawsStatements.IsValidIndex(Entry) && Context.EntryDrawsStatements[Entry];
	const bool bDefault = Context.DefaultEntry == Entry;
	const bool bEntryDisabled = Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry];

	// The entry's own pin: wired to its nodes for the default (and any entry drawn as nodes); an entry drawn in its
	// row has nothing wired to it, so it's placed here but hidden (left out, it would go in the output column).
	TSharedRef<SWidget> EntryPin = Context.MakePinWidget
		? Context.MakePinWidget(bDefault ? Bango::NodePins::Default : Bango::NodePins::Entry(Entry))
		: SNullWidget::NullWidget;

	// The condition row (BangoScripts' drag row puts the entry's controls on it, outside the node: Header below). A
	// default that can never run (an enabled entry has no condition, and it isn't empty, so it's kept) has a red
	// outline, and why as its tooltip, as its pin is red (DefaultWhenAllConditional).
	const bool bUnreachable = bDefault && Context.bDefaultUnreachable;
	const TSharedRef<SOverlay> Header = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(Bango::NodePins::EdgeInset + 9, 0, 4, 0)
			[
				Make(Context, Entry)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				// Hidden, not collapsed: it keeps its room, so this row's right end lines up with its options' pins.
				SNew(SBox)
				.Visibility(bInRow ? EVisibility::Hidden : EVisibility::Visible)
				[
					EntryPin
				]
			]
		];
	if (bUnreachable)
	{
		Header->AddSlot()
		[
			SNew(SBorder)
			.Visibility(EVisibility::HitTestInvisible)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Border_Thick_RoundedSquare))
			.BorderBackgroundColor(BangoYapColor::Red)
		];
		Header->SetToolTipText(FText::FromString(Context.DefaultProblem));
	}
	// The whole entry (its condition row and its lines) is one drag row (BangoScripts' SBangoEntryDragRow, which works
	// out where things can go and moves them): dragged from its badge, background or grab handle, it's dropped above or
	// below another entry (above the default only), into another node of the same command, onto the bare graph (a new
	// node, with it as its one entry), or onto the trash at its left (removed). A line or option goes into it through its
	// lines' gaps; over its condition row or padding, first (top half) or last (bottom half); anywhere over an empty
	// entry, into the gap under its condition row. The default is never dragged.
	const int32 StatementCount = Context.EntryStatements.IsValidIndex(Entry) ? Context.EntryStatements[Entry].Num() : 0;

	// Under its condition row (for an entry drawn in its row): always, the place before its first line (where its
	// first line goes, in an empty one: its drop gap, and an insert-here +), then its lines or options, indented (each
	// with its gap row and + below it); their pins (an option's) on the node's right edge.
	TSharedRef<SWidget> Content = SNullWidget::NullWidget;
	if (bInRow)
	{
		const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 2.0f, StatementCount == 0 ? Bango::NodePins::EdgeInset : 0.0f, StatementCount == 0 ? 2.0f : 0.0f)
			[
				SBangoEntryDragRow::MakeFirstStatementGap(Header, Context.GraphNode, Entry, FBangoYapEditorStyle::GetDragStyle())
			];
		if (StatementCount > 0)
		{
			Box->AddSlot()
			.AutoHeight()
			.Padding(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 0.0f, 0.0f, 4.0f)
			[
				SNew(SBox)
				.RenderOpacity(bEntryDisabled ? 0.4f : 1.0f)
				[
					SNew(SBangoYapEntryStatements, Context, Entry)
				]
			];
		}
		Content = Box;
	}

	return SNew(SBangoEntryDragRow)
		.Kind(EBangoEntryDragKind::Entry)
		.GraphNode(Context.GraphNode)
		.Entry(Entry)
		.Style(FBangoYapEditorStyle::GetDragStyle())
		.DragLabel(FText::Format(LOCTEXT("Drag_Entry", "Move entry {0}"), FText::AsNumber(Entry + 1)))
		.MakeDragVisual(bDefault ? nullptr : MakeDragVisual(Context, Entry))
		// Its condition row, with the entry's controls on it, outside the node (shown while the node is selected): its
		// disable toggle and grab handle (none on the default).
		.Header(Header)
		.GripToolTip(LOCTEXT("Grip_Entry", "Drag to move the entry"))
		[
			Content
		];
}

void SBangoYapEntryRow::Construct(const FArguments& InArgs)
{
	using namespace BangoYapBlockHeaderPrivate;

	const FBangoYapBlockData& Data = InArgs._Data;
	const int32 Entry = InArgs._Entry;
	const bool bPrompt = Data.Kind == EBangoYapBlockKind::Prompt;
	const int32 Mode = GetRunMode(Data.RunMode);

	// The badge: the entry's number, in the run mode's colour (a prompt's options in Yap's prompt title colour); the
	// default's a grey "D", as it's Yap's last pin, for when nothing else can be used.
	const bool bDefault = InArgs._bDefault;
	const FLinearColor BadgeColor = bDefault ? BangoYapColor::Gray : bPrompt ? BangoYapColor::YellowGray : SequencingColor(Mode);
	const FText BadgeText = bDefault ? LOCTEXT("EntryRow_DefaultBadge", "D") : FText::AsNumber(Entry + 1);

	FText BadgeToolTip;
	if (bDefault)
	{
		if (bPrompt)
		{
			BadgeToolTip = LOCTEXT("EntryRow_PromptDefault", "The default: the bypass. It runs instead of the prompt when no option can be shown, at the start or while the player chooses.");
		}
		else if (Mode == RunAll)
		{
			BadgeToolTip = LOCTEXT("EntryRow_RunAllDefault", "The default: plays only if no other entry has played.");
		}
		else
		{
			BadgeToolTip = LOCTEXT("EntryRow_ChooseDefault", "The default: plays if no other entry's condition holds.");
		}
	}
	else if (bPrompt)
	{
		BadgeToolTip = LOCTEXT("EntryRow_Prompt", "An option entry: its AddPrompts are shown while its condition holds (watched while the player chooses).");
	}
	else
	{
		switch (Mode)
		{
			case SelectOne: BadgeToolTip = LOCTEXT("EntryRow_SelectOne", "Select one: the first entry whose condition holds plays, and only it."); break;
			case SelectRandom: BadgeToolTip = LOCTEXT("EntryRow_SelectRandom", "Select random: one of the entries whose condition holds plays, picked at random."); break;
			case RunAll: BadgeToolTip = LOCTEXT("EntryRow_RunAll", "Run all: each entry plays in turn if its condition holds when the speech gets to it."); break;
			default: BadgeToolTip = LOCTEXT("EntryRow_Unknown", "The run mode is only known while playing."); break;
		}
	}
	if (InArgs._bHasDebug)
	{
		BadgeToolTip = FText::Format(LOCTEXT("EntryRow_Debug", "{0}\n{1}"), BadgeToolTip,
			InArgs._bDebugRunning ? LOCTEXT("EntryRow_Running", "Playing now.")
			: InArgs._bDebugPassed ? LOCTEXT("EntryRow_Passed", "Its condition held when last checked.")
			: LOCTEXT("EntryRow_NotPassed", "Its condition didn't hold when last checked."));
	}

	const bool bDim = InArgs._bDisabled || (InArgs._bHasDebug && !InArgs._bDebugPassed);

	ChildSlot
	[
		SNew(SBox)
		.MinDesiredWidth(220)
		.RenderOpacity(bDim ? 0.4f : 1.0f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder)
				.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
				.BorderBackgroundColor(BangoYapColor::DarkGray_SemiGlass)
				.Padding(FMargin(4, 2))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 6, 0)
					[
						SNew(SBox)
						.WidthOverride(20)
						.HeightOverride(20)
						.ToolTipText(BadgeToolTip)
						[
							SNew(SBorder)
							.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
							.BorderBackgroundColor(BadgeColor.CopyWithNewOpacity(0.6f))
							.HAlign(HAlign_Center)
							.VAlign(VAlign_Center)
							.Padding(0)
							[
								SNew(STextBlock)
								.Text(BadgeText)
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
								.ColorAndOpacity(BangoYapColor::White)
							]
						]
					]
					// Say if / Skip if: shown when the condition is wrapped whole in ( ) (with a leading !: Skip if);
					// clicking it puts on or takes off the !.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, GetConditionSense(InArgs._ConditionText) == EConditionSense::None ? 0.0f : 6.0f, 0)
					[
						MakeSenseButton(InArgs._ConditionText, InArgs._SetCondition, bPrompt)
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						InArgs._ConditionWidget.IsValid() ? InArgs._ConditionWidget.ToSharedRef() : SNullWidget::NullWidget
					]
				]
			]
			// As Yap's fragment highlight, while the debugger shows this entry running.
			+ SOverlay::Slot()
			[
				SNew(SBorder)
				.Visibility(InArgs._bDebugRunning ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
				.BorderImage(FAppStyle::GetBrush("Graph.StateNode.Body"))
				.BorderBackgroundColor(BangoYapColor::White_Glass)
			]
		]
	];
}

#undef LOCTEXT_NAMESPACE
