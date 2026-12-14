#include "SBangoYapBlockHeader.h"

#include "BangoGraph.h"
#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapLineTiming.h"
#include "BangoYapFieldWriter.h"
#include "Editor.h"
#include "SBangoEntryDragRow.h"
#include "SBangoFlagToggle.h"
#include "SBangoYapEntryStatements.h"
#include "SBangoYapDetailSwitch.h"
#include "BangoYapEditorSettings.h"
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
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "ScopedTransaction.h"
#include "TimerManager.h"
#include "EdGraph/EdGraphNode.h"
#include "SGraphPanel.h"
#include "Framework/Application/SlateApplication.h"
#include "UObject/ObjectKey.h"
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
	if (CommandName == TEXT("Prompts"))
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

	if (Data.Kind == EBangoYapBlockKind::Prompt)
	{
		const FString ModeText = GetFieldText(Layout, TEXT("Mode"));
		Data.bDeferred = ModeText == TEXT("DEFERRED") || ModeText == TEXT("2");
		Data.bModeExpression = !(ModeText.IsEmpty() || ModeText == TEXT("nil") || ModeText == TEXT("1") || Data.bDeferred);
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

	// Prompts' Mode: the header's label shows it (and switches it), unless it's an expression.
	if (Kind.IsSet() && Kind.GetValue() == EBangoYapBlockKind::Prompt && Label == TEXT("Mode"))
	{
		const FString Text = GetFieldText(Layout, TEXT("Mode"));
		return Text.IsEmpty() || Text == TEXT("nil") || Text == TEXT("1") || Text == TEXT("2") || Text == TEXT("DEFERRED");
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
			if (Data.bDeferred)
			{
				Label = LOCTEXT("Header_PromptDeferred", "Prompts (deferred)");
				HeaderToolTip = LOCTEXT("Header_PromptDeferred_ToolTip", "Deferred prompts: queues one option per slot (its first eligible line) and shows nothing. RunQueuedPrompts() shows every queued option as one prompt; nothing may wait in between. Must be in a Conversation.\nClick to show the options here instead.");
			}
			else
			{
				Label = LOCTEXT("Header_Prompt", "Prompts");
				HeaderToolTip = Data.bModeExpression
					? LOCTEXT("Header_Prompt_Expression_ToolTip", "A player prompt. Its Mode is only known while playing (change it in the node's Mode field).")
					: LOCTEXT("Header_Prompt_ToolTip", "A player prompt: one option per slot, its first eligible line; the picked one is said, then its -> jumps. Must be in a Conversation.\nClick to defer it: queue its options for RunQueuedPrompts().");
			}
			break;
		default:
			Label = LOCTEXT("Header_Conversation", "Conversation");
			HeaderToolTip = LOCTEXT("Header_Conversation_ToolTip", "A conversation: the speech and prompts run in its block are part of it. Waits while another conversation is open.");
			break;
	}

	TSharedRef<SWidget> Text = SNew(STextBlock)
		.Text(Label)
		.ToolTipText(HeaderToolTip)
		.Font(BangoYapBlockHeaderPrivate::HeaderFont())
		.ColorAndOpacity(Data.bDeferred ? BangoYapColor::LightGray : BangoYapColor::White)
		.SimpleTextMode(true);

	if (Data.Kind != EBangoYapBlockKind::Prompt)
	{
		return Text;
	}

	// Prompts: click to switch between showing the options now and deferring them (DEFERRED; now is written as nil).
	return SNew(SButton)
		.Cursor(EMouseCursor::Default)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(0))
		.IsEnabled(Data.Writer.CanEdit() && !Data.bModeExpression)
		.ToolTipText(HeaderToolTip)
		.OnClicked_Lambda([this]()
		{
			SetFields({ { TEXT("Mode"), Data.bDeferred ? FString(TEXT("nil")) : FString(TEXT("DEFERRED")) } });
			return FReply::Handled();
		})
		[
			Text
		];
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
		.Cursor(EMouseCursor::Default)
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
	if (Text.IsEmpty())
	{
		return EConditionSense::None; // no condition: always said
	}
	bool bNot = false;
	if (Text.StartsWith(TEXT("!")))
	{
		bNot = true;
		Text = Text.Mid(1).TrimStart();
	}
	// Skip if only for !( ... ), the ! in front of the whole condition in ( ); anything else is Say if.
	if (!bNot)
	{
		return EConditionSense::SayIf;
	}
	if (Text.Len() < 2 || Text[0] != TEXT('(') || Text[Text.Len() - 1] != TEXT(')'))
	{
		return EConditionSense::SayIf;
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
				return EConditionSense::SayIf;
			}
		}
	}
	if (Depth != 0)
	{
		return EConditionSense::SayIf;
	}
	return bNot ? EConditionSense::SkipIf : EConditionSense::SayIf;
}

FString SBangoYapEntryRow::ToggleConditionSense(const FString& Condition)
{
	// Skip if: the !( ) taken off. Say if: the condition wrapped in !( ) (no condition: nothing to wrap).
	if (GetConditionSense(Condition) == EConditionSense::SkipIf)
	{
		return GetConditionInner(Condition);
	}
	const FString Text = Condition.TrimStartAndEnd();
	return Text.IsEmpty() ? Condition : FString::Printf(TEXT("!(%s)"), *Text);
}

FString SBangoYapEntryRow::GetConditionInner(const FString& Condition)
{
	if (GetConditionSense(Condition) != EConditionSense::SkipIf)
	{
		return Condition;
	}
	// Without the ! and the ( and ) that wrap it whole.
	const FString Text = Condition.TrimStartAndEnd().Mid(1).TrimStart();
	return Text.Mid(1, Text.Len() - 2).TrimStartAndEnd();
}

/**
 * Opens the node's condition box for typing. The box (BangoScripts' SBangoGraphNode::MakeCaseValueBox) keeps its text
 * box out of the tree until it's clicked, and only the node can open it (its mouse down handler does, then focuses the
 * text box on the next frame), so this is that click: a left button press, given to the box itself.
 */
static void ClickConditionWidget(const TSharedRef<SWidget>& Widget)
{
	const FVector2D Center = Widget->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5f, 0.5f));
	const FPointerEvent Press(0, Center, Center, TSet<FKey>({ EKeys::LeftMouseButton }), EKeys::LeftMouseButton, 0.0f, FModifierKeysState());
	Widget->OnMouseButtonDown(Widget->GetTickSpaceGeometry(), Press);
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeSenseButton(const FString& Condition, const TFunction<void(const FString&)>& SetCondition, bool bPrompt, const TSharedPtr<SWidget>& ConditionWidget, const TSharedPtr<FBangoYapPendingSense>& PendingSense)
{
	// Always shown: Skip if (Hide if) for a condition wrapped whole in !( ), else Say if (Show if).
	const EConditionSense Sense = GetConditionSense(Condition);
	const bool bSkip = Sense == EConditionSense::SkipIf;
	const bool bHasCondition = Sense != EConditionSense::None;
	// Clickable with no condition too. There's nothing to wrap in !( ) yet then (and BangoScripts refuses an empty one),
	// so the click makes it Skip if (Hide if) for now and opens the condition's box: what's typed is written in !( ).
	const bool bCanEdit = (bool)SetCondition && !(GEditor && GEditor->PlayWorld);
	const TWeakPtr<SWidget> WeakConditionWidget = ConditionWidget;

	// Whether it's Skip if for now: from the click until the box is left (typed in: the node is drawn again, from
	// what's written; left empty, or Escape: back to Say:).
	const auto IsPendingSkip = [PendingSense, WeakConditionWidget]()
	{
		if (!PendingSense.IsValid() || !PendingSense->bSkip)
		{
			return false;
		}
		const TSharedPtr<SWidget> Box = WeakConditionWidget.Pin();
		if (Box.IsValid() && Box->HasAnyUserFocusOrFocusedDescendants())
		{
			PendingSense->bSawFocus = true;
			return true;
		}
		// Left, or never opened (the box takes focus the frame after the click).
		if (PendingSense->bSawFocus || FSlateApplication::Get().GetCurrentTime() - PendingSense->ClickTime > 0.5)
		{
			PendingSense->bSkip = false;
			PendingSense->bSawFocus = false;
			return false;
		}
		return true;
	};

	const FText SkipTip = bPrompt
		? LOCTEXT("Sense_HideTip", "The option is hidden while the condition holds (it's wrapped in !( )). Click to make it Show if (takes the !( ) off).")
		: LOCTEXT("Sense_SkipTip", "Skipped if the condition holds (it's wrapped in !( )). Click to make it Say if (takes the !( ) off).");
	const FText Tip = !bHasCondition
		? (bPrompt ? LOCTEXT("Sense_ShowAlwaysTip", "The option is always shown: it has no condition. Click to type one it's hidden by (Hide if).")
			: LOCTEXT("Sense_SayAlwaysTip", "Always said: it has no condition. Click to type one it's skipped by (Skip if)."))
		: bSkip ? SkipTip
		: bPrompt ? LOCTEXT("Sense_ShowTip", "The option is shown while the condition holds. Click to make it Hide if (wraps it in !( )).")
		: LOCTEXT("Sense_SayTip", "Said if the condition holds. Click to make it Skip if (wraps it in !( )).");
	const FText PendingTip = bPrompt
		? LOCTEXT("Sense_HidePendingTip", "Hide if: the condition typed is written in !( ). Left empty, the option has no condition.")
		: LOCTEXT("Sense_SkipPendingTip", "Skip if: the condition typed is written in !( ). Left empty, the entry has no condition.");

	const FText SkipText = bPrompt ? LOCTEXT("Sense_Hide", "Hide if:") : LOCTEXT("Sense_Skip", "Skip if:");
	// No condition: just Say: (Show:), as there's no if.
	const FText SenseText = bSkip ? SkipText
		: bPrompt ? (bHasCondition ? LOCTEXT("Sense_Show", "Show if:") : LOCTEXT("Sense_ShowAlways", "Show:"))
		: (bHasCondition ? LOCTEXT("Sense_Say", "Say if:") : LOCTEXT("Sense_SayAlways", "Say:"));
	// Skip if / Hide if in the flags' colour (as `once` on the line's badge); Say if / Show if green; no condition
	// (Say: / Show:) gray.
	const FLinearColor SenseColor = bSkip ? BangoYapColor::LightOrange : bHasCondition ? BangoYapColor::LightGreen : BangoYapColor::LightGray.CopyWithNewOpacity(0.5f);
	
	return SNew(SBox)
	.MinDesiredWidth(42)
	[
		SNew(SButton)
		.Cursor(EMouseCursor::Default)
		.ButtonStyle(&FBangoYapEditorStyle::Get().GetWidgetStyle<FButtonStyle>(FBangoYapEditorStyle::ButtonStyle_RowControls))
		.ContentPadding(FMargin(2, 1))
		.IsEnabled(bCanEdit)
		.ToolTipText_Lambda([IsPendingSkip, Tip, PendingTip]() { return IsPendingSkip() ? PendingTip : Tip; })
		.OnClicked_Lambda([Condition, SetCondition, bHasCondition, WeakConditionWidget, PendingSense]()
		{
			if (!bHasCondition)
			{
				// Nothing to wrap yet: Skip if for now, and into the condition's box.
				const TSharedPtr<SWidget> Box = WeakConditionWidget.Pin();
				if (Box.IsValid() && PendingSense.IsValid())
				{
					PendingSense->bSkip = true;
					PendingSense->bSawFocus = false;
					PendingSense->ClickTime = FSlateApplication::Get().GetCurrentTime();
					ClickConditionWidget(Box.ToSharedRef());
				}
				return FReply::Handled();
			}
			if (SetCondition)
			{
				SetCondition(ToggleConditionSense(Condition));
			}
			return FReply::Handled();
		})
		.HAlign(HAlign_Center)
		[
			SNew(STextBlock)
			.Text_Lambda([IsPendingSkip, SenseText, SkipText]() { return IsPendingSkip() ? SkipText : SenseText; })
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 8))
			.ColorAndOpacity_Lambda([IsPendingSkip, SenseColor]() { return FSlateColor(IsPendingSkip() ? BangoYapColor::LightOrange : SenseColor); })
		]
	];
	
}

namespace BangoYapEntryRowPrivate
{
	/** Whether entry Entry is in the same slot as the entry before it: an alternate, offered when the ones before it in the slot aren't. */
	static bool ContinuesSlot(const FBangoNodeDecoratorContext& Context, int32 Entry)
	{
		return Entry > 0 && Context.EntrySlots.IsValidIndex(Entry) && Context.EntrySlots[Entry - 1] == Context.EntrySlots[Entry];
	}

	/** Whether an entry may be a fallback: the last entry, in a slot of its own (BangoScripts refuses it anywhere else). */
	static bool CanBeFallback(const FBangoNodeDecoratorContext& Context, int32 Entry)
	{
		return Entry == Context.EntrySlots.Num() - 1 && !ContinuesSlot(Context, Entry);
	}

	/** An entry's ID as shown: its line's text key (keyed by its text), else ID:number; empty: a keyed entry with no key. */
	static FString GetEntryIdText(const FBangoNodeDecoratorContext& Context, int32 Entry)
	{
		const bool bKeyed = Context.EntryFlags.IsValidIndex(Entry) && (Context.EntryFlags[Entry] & Bango::GraphEntryKeyed) != 0;
		if (bKeyed)
		{
			return Context.EntryKeys.IsValidIndex(Entry) ? Context.EntryKeys[Entry] : FString();
		}
		return FString::Printf(TEXT("ID:%06d"), Context.EntryIds.IsValidIndex(Entry) ? Context.EntryIds[Entry] : 0);
	}

	/** Whether a slot box's text is a whole number. */
	static bool IsWholeNumber(const FString& Text)
	{
		if (Text.IsEmpty() || Text.Len() > 9)
		{
			return false;
		}
		for (const TCHAR Char : Text)
		{
			if (!FChar::IsDigit(Char))
			{
				return false;
			}
		}
		return true;
	}

	TSharedRef<SWidget> MakeAddButton(const FText& Label, const FText& Tip, TFunction<void()> OnClicked)
	{
		return SNew(SButton)
			.Cursor(EMouseCursor::Default)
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

	/**
	 * A flag the flags button sets: <once>, <tailOnly> and <fallback> (every entry's: Bit, set with SetEntryFlag), or one the block
	 * command declares (Bit 0: set by name with SetEntryCustomFlag; Prompts' <showOnce>).
	 */
	struct FEntryFlagItem
	{
		FString Name;
		uint8 Bit = 0;
		/** As shown on the button and in the dropdown (lower case: `show once`). */
		FText Label;
		FText ToolTip;
		/** The names of the flags it can't be with (both ways: worked out from the declared flags' Excludes). */
		TArray<FString> Excludes;
		/** Doesn't belong on this entry (a fallback away from the last slot of its own, or a flag the command doesn't declare): only listed while the entry has it, in red. */
		bool bMisplaced = false;
	};

	/** An entry's flags, for the flags button: every flag it may have (once, the command's own, tailOnly, fallback), and which it has. */
	struct FEntryFlags
	{
		TArray<FEntryFlagItem> Items;
		TArray<FString> Current;
	};

	FEntryFlags GetEntryFlags(const FBangoNodeDecoratorContext& Context, int32 Entry, bool bFallbackAllowed)
	{
		const bool bPrompt = Context.CommandName == TEXT("Prompts");
		const uint8 Bits = Context.EntryFlags.IsValidIndex(Entry) ? Context.EntryFlags[Entry] : 0;
		TArray<FString> Custom;
		if (Context.EntryCustomFlags.IsValidIndex(Entry))
		{
			Context.EntryCustomFlags[Entry].ParseIntoArrayWS(Custom);
		}

		FEntryFlags Out;
		FEntryFlagItem& Once = Out.Items.AddDefaulted_GetRef();
		Once.Name = TEXT("once");
		Once.Bit = Bango::GraphEntryOnce;
		Once.Label = LOCTEXT("EntryRow_Once", "once");

		Once.ToolTip = bPrompt ? LOCTEXT("EntryRow_OnceTipPrompt", "Once: used up when it's picked (from the prompt's next opening).")
			: LOCTEXT("EntryRow_OnceTip", "Once: used up when it's said (from the speech's next opening).");

		for (const FBangoEntryFlagInfo& Info : Context.EntryFlagInfos)
		{
			FEntryFlagItem& Item = Out.Items.AddDefaulted_GetRef();
			Item.Name = Info.Name;
			Item.Label = FText::FromString(Info.Label.ToString().ToLower());
			Item.ToolTip = Info.ToolTip;
			Item.Excludes = Info.Excludes;
		}

		// Tail only: fallback's opposite (they exclude each other). Not the first entry: there, only listed while set.
		bool bTailAllowed = false;
		for (int32 Above = 0; Above < Entry && !bTailAllowed; ++Above)
		{
			bTailAllowed = !(Context.EntryDisabled.IsValidIndex(Above) && Context.EntryDisabled[Above]);
		}
		FEntryFlagItem& TailOnly = Out.Items.AddDefaulted_GetRef();
		TailOnly.Name = TEXT("tailOnly");
		TailOnly.Bit = Bango::GraphEntryTailOnly;
		TailOnly.Label = LOCTEXT("EntryRow_TailOnly", "tail only");
		TailOnly.ToolTip = bTailAllowed
			? (bPrompt ? LOCTEXT("EntryRow_TailOnlyTipPrompt", "Tail only: shown only when an option above it is shown, or has been picked.")
				: LOCTEXT("EntryRow_TailOnlyTip", "Tail only: eligible only when a line above it is, or has been said."))
			: LOCTEXT("EntryRow_TailOnlyMisplacedTip", "Tail only: needs an entry above it, so the first entry can't be one. Click to take it off.");
		TailOnly.bMisplaced = !bTailAllowed;
		TailOnly.Excludes.Add(TEXT("fallback"));

		FEntryFlagItem& Fallback = Out.Items.AddDefaulted_GetRef();
		Fallback.Name = TEXT("fallback");
		Fallback.Bit = Bango::GraphEntryFallback;

		Fallback.Label = LOCTEXT("EntryRow_Fallback", "fallback");
		Fallback.ToolTip = bFallbackAllowed
			? (bPrompt ? LOCTEXT("EntryRow_FallbackTipPrompt", "Fallback: shown only when no other option can be. Fallbacks go in the last slot.")
				: LOCTEXT("EntryRow_FallbackTip", "Fallback: eligible only when no other line is. Fallbacks go in the last slot."))
			: LOCTEXT("EntryRow_FallbackMisplacedTip", "Fallback: only the last entry, in a slot of its own, can be a fallback. Click to take it off.");
		Fallback.bMisplaced = !bFallbackAllowed;

		// A flag the command doesn't declare (a compile error): listed while the entry has it, to take it off.
		for (const FString& Name : Custom)
		{
			if (!Out.Items.ContainsByPredicate([&Name](const FEntryFlagItem& Item) { return Item.Name == Name; }))
			{
				FEntryFlagItem& Item = Out.Items.AddDefaulted_GetRef();
				Item.Name = Name;
				Item.Label = FText::FromString(Name);
				Item.ToolTip = FText::Format(LOCTEXT("EntryRow_UnknownFlagTip", "<{0}> isn't a flag of these entries. Click to take it off."), FText::FromString(Name));
				Item.bMisplaced = true;
			}
		}

		// Exclusions work both ways: a declared flag that excludes once (or fallback) is excluded by it too.
		for (FEntryFlagItem& Item : Out.Items)
		{
			for (const FEntryFlagItem& Other : Out.Items)
			{
				if (Other.Excludes.Contains(Item.Name))
				{
					Item.Excludes.AddUnique(Other.Name);
				}
			}
		}

		if ((Bits & Bango::GraphEntryOnce) != 0)
		{
			Out.Current.Add(TEXT("once"));
		}
		for (const FString& Name : Custom)
		{
			Out.Current.AddUnique(Name);
		}
		if ((Bits & Bango::GraphEntryTailOnly) != 0)
		{
			Out.Current.Add(TEXT("tailOnly"));
		}
		if ((Bits & Bango::GraphEntryFallback) != 0)
		{
			Out.Current.Add(TEXT("fallback"));
		}
		return Out;
	}

	/** Sets one flag of the entry (once, tailOnly and fallback by their bit, the command's own by name). */
	using FSetEntryFlagItem = TFunction<void(const FEntryFlagItem& Item, bool bOn)>;

	FSetEntryFlagItem MakeSetEntryFlagItem(const FBangoNodeDecoratorContext& Context, int32 Entry)
	{
		if (!Context.SetEntryFlag && !Context.SetEntryCustomFlag)
		{
			return nullptr;
		}
		return [SetEntryFlag = Context.SetEntryFlag, SetEntryCustomFlag = Context.SetEntryCustomFlag, Entry](const FEntryFlagItem& Item, bool bOn)
		{
			FString Error;
			bool bDone = false;
			if (Item.Bit != 0)
			{
				bDone = SetEntryFlag && SetEntryFlag(Entry, Item.Bit, bOn, Error);
			}
			else
			{
				bDone = SetEntryCustomFlag && SetEntryCustomFlag(Entry, Item.Name, bOn, Error);
			}
			if (!bDone && !Error.IsEmpty())
			{
				BangoYapEditor::FFieldWriter::ReportError(Error);
			}
		};
	}

}

namespace BangoYapEntryRowPrivate
{
	/** A tag-shaped badge (as the line ID's), around Content. */
	TSharedRef<SWidget> MakeTagBadge(const TSharedRef<SWidget>& Content)
	{
		return SNew(SBox)
			.MinDesiredHeight(20)
			[
				SNew(SBorder)
				.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Icon_IDTag))
				.BorderBackgroundColor(BangoYapColor::DarkGray)
				.Padding(5, 2, 5, 2)
				.VAlign(VAlign_Center)
				[
					Content
				]
			];
	}

	/**
	 * An entry's line's ID badge: the ID and the flags (`once | fallback`); the whole badge is the flags button,
	 * opening their dropdown. The jump has a badge of its own, outside the node (SBangoYapEntryRow::MakeGotoBadge).
	 */
	TSharedRef<SWidget> MakeLineBadge(const FEntryFlags& Flags, const FSetEntryFlagItem& SetItem, const TSharedRef<SWidget>& IDText)
	{
		// Just the ID now: the flags have badges of their own, outside the node (SBangoYapEntryRow::MakeFlagBadges),
		// which open their dropdown. A line with no key has none.
		return IDText == SNullWidget::NullWidget ? SNullWidget::NullWidget : MakeTagBadge(IDText);
	}

	/** Whether Node is selected in the graph panel that Widget is drawn in (found by walking up from Widget). */
	bool IsNodeSelected(const TSharedPtr<SWidget>& Widget, UEdGraphNode* Node)
	{
		if (!Node)
		{
			return false;
		}
		for (TSharedPtr<SWidget> Current = Widget; Current.IsValid(); Current = Current->GetParentWidget())
		{
			if (Current->GetType() == TEXT("SGraphPanel"))
			{
				return StaticCastSharedPtr<SGraphPanel>(Current)->SelectionManager.IsNodeSelected(Node);
			}
		}
		return false;
	}

	/**
	 * The entry's flag toggles, one under another, for each flag it may have (once, the command's own, fallback where
	 * it can be one; a misplaced one only while it's set). A toggle that's on is always shown; one that's off only while
	 * IsRevealed says (the node is selected). Hidden ones take no room, so the ones that are on stack together.
	 */
	TSharedRef<SWidget> MakeFlagToggleColumn(const FBangoNodeDecoratorContext& Context, int32 Entry, const FEntryFlags& Flags, const TFunction<bool()>& IsRevealed)
	{
		TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
		for (const FEntryFlagItem& Item : Flags.Items)
		{
			const bool bOn = Flags.Current.Contains(Item.Name);
			if (Item.bMisplaced && !bOn)
			{
				continue;
			}
			Column->AddSlot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(0, 0, 0, 2.0f)
			[
				SNew(SBox)
				.Visibility_Lambda([bOn, IsRevealed]()
				{
					return bOn || (IsRevealed && IsRevealed()) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				[
					// BangoScripts' flag badge, bound to the entry's flag (v0.204, request 25).
					Context.MakeEntryFlagToggle ? Context.MakeEntryFlagToggle(Entry, Item.Name) : SNullWidget::NullWidget
				]
			];
		}
		return Column;
	}
}

namespace BangoYapEntryRowPrivate
{
	/** Each node's entries' slot badges, while they're on screen: for Enter to go on to the next one. */
	TMap<FObjectKey, TMap<int32, TWeakPtr<SEditableText>>>& GetSlotBadges()
	{
		static TMap<FObjectKey, TMap<int32, TWeakPtr<SEditableText>>> Badges;
		return Badges;
	}

	void RegisterSlotBadge(const TWeakObjectPtr<UEdGraphNode>& GraphNode, int32 Entry, const TSharedRef<SEditableText>& Badge)
	{
		if (GraphNode.IsValid())
		{
			GetSlotBadges().FindOrAdd(FObjectKey(GraphNode.Get())).Add(Entry, Badge);
		}
	}

	/**
	 * Next tick (a slot that was put in draws the node again, which makes its badges anew), gives keyboard focus to
	 * entry Entry's slot badge, its number selected; nothing if the node has no such entry.
	 */
	void FocusSlotBadgeNextTick(const TWeakObjectPtr<UEdGraphNode>& GraphNode, int32 Entry)
	{
		if (!GEditor || !GraphNode.IsValid())
		{
			return;
		}
		const FObjectKey Key(GraphNode.Get());
		GEditor->GetTimerManager()->SetTimerForNextTick(FTimerDelegate::CreateLambda([Key, Entry]()
		{
			TMap<int32, TWeakPtr<SEditableText>>* Badges = GetSlotBadges().Find(Key);
			const TWeakPtr<SEditableText>* Found = Badges ? Badges->Find(Entry) : nullptr;
			if (const TSharedPtr<SEditableText> Badge = Found ? Found->Pin() : nullptr)
			{
				FSlateApplication::Get().SetKeyboardFocus(Badge, EFocusCause::Navigation);
			}
			// Forget the badges that are gone.
			for (auto NodeIt = GetSlotBadges().CreateIterator(); NodeIt; ++NodeIt)
			{
				for (auto It = NodeIt->Value.CreateIterator(); It; ++It)
				{
					if (!It->Value.IsValid())
					{
						It.RemoveCurrent();
					}
				}
				if (NodeIt->Value.IsEmpty())
				{
					NodeIt.RemoveCurrent();
				}
			}
		}));
	}
}

SBangoYapEntryRow::FMakeLineBadge SBangoYapEntryRow::MakeLineBadgeMaker(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	const BangoYapEntryRowPrivate::FEntryFlags Flags = BangoYapEntryRowPrivate::GetEntryFlags(Context, Entry, BangoYapEntryRowPrivate::CanBeFallback(Context, Entry));
	const BangoYapEntryRowPrivate::FSetEntryFlagItem SetItem = BangoYapEntryRowPrivate::MakeSetEntryFlagItem(Context, Entry);
	return [Flags, SetItem](const TSharedRef<SWidget>& IDText)
	{
		return BangoYapEntryRowPrivate::MakeLineBadge(Flags, SetItem, IDText);
	};
}

TSharedRef<SWidget> SBangoYapEntryRow::HangOutside(const TSharedRef<SWidget>& Content, float VerticalAnchor)
{
	// A canvas filling the area, with Content's left edge anchored GotoOutsideGap past the area's right end (and its
	// top, or middle, at the area's): it's laid out there directly, overflowing to the right, so it's in place the
	// frame its size changes. (A render transform made from Content's desired size lagged a frame: an attribute is
	// read before the widget's children work out their new desired size, so a column that grew, as the off flag
	// toggles appeared on selecting the node, was drawn one frame inside the node.)
	return SNew(SConstraintCanvas)
		+ SConstraintCanvas::Slot()
		.Anchors(FAnchors(1.0f, VerticalAnchor))
		.Alignment(FVector2D(0.0f, VerticalAnchor))
		.AutoSize(true)
		.Offset(FMargin(GotoOutsideGap, 0.0f, 0.0f, 0.0f))
		[
			Content
		];
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeFlagBadges(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	using namespace BangoYapEntryRowPrivate;
	const FEntryFlags Flags = GetEntryFlags(Context, Entry, CanBeFallback(Context, Entry));

	// Off toggles show while the node is selected (to turn one on); on ones always do. Selection is the graph panel's,
	// found from the badges' own widget (set once the column exists).
	const TSharedRef<TWeakPtr<SWidget>> Self = MakeShared<TWeakPtr<SWidget>>();
	TWeakObjectPtr<UEdGraphNode> WeakNode = Context.GraphNode;
	// Zoomed out (Medium detail and further), the off ones stay hidden even when selected: they're only for editing.
	TFunction<bool()> IsZoomedOut = UBangoYapEditorSettings::WrapIsZoomedOut(Context.IsZoomedOut);
	TFunction<bool()> IsRevealed = [Self, WeakNode, IsZoomedOut]()
	{
		return !(IsZoomedOut && IsZoomedOut()) && IsNodeSelected(Self->Pin(), WeakNode.Get());
	};
	const TSharedRef<SWidget> Column = MakeFlagToggleColumn(Context, Entry, Flags, IsRevealed);
	*Self = Column;

	// As the jump's tag: hung outside the node, its left GotoOutsideGap past the pins' outer edge (in line with the
	// jump's tag above it), growing rightwards (HangOutside).
	return HangOutside(Column, 0.0f);
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeGotoBadge(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	const bool bPrompt = Context.CommandName == TEXT("Prompts");
	const FString Goto = Context.EntryGotos.IsValidIndex(Entry) ? Context.EntryGotos[Entry] : FString();
	// A Speech's line shows its jump only when it has one (they're rare there; one is written in the text editor); a
	// Prompts' option always does (an empty one is the faint pill, to type a label into).
	if ((!bPrompt && Goto.IsEmpty()) || !Context.MakeEntryJumpTag)
	{
		return SNullWidget::NullWidget;
	}
	// BangoScripts' jump tag (v0.185), as a Then pin's: `→ label`, red while there's no such label, typed into, and the
	// entry's goto anchor itself.
	const TSharedRef<SWidget> JumpTag = Context.MakeEntryJumpTag(Entry);
	// An empty one (the faint pill, only for typing a label into) is left out when zoomed out; a filled one stays.
	TFunction<bool()> IsZoomedOut = UBangoYapEditorSettings::WrapIsZoomedOut(Context.IsZoomedOut);
	const bool bEmpty = Goto.IsEmpty();
	const TSharedRef<SWidget> Tag = SNew(SBox)
		.Visibility_Lambda([IsZoomedOut, bEmpty]()
		{
			return bEmpty && IsZoomedOut && IsZoomedOut() ? EVisibility::Hidden : EVisibility::SelfHitTestInvisible;
		})
		[
			JumpTag
		];

	// Hung outside the node just past the pin (the header's right end is the pin's outer edge), its left
	// GotoOutsideGap from it, level with the header's middle, growing rightwards (HangOutside).
	return HangOutside(Tag, 0.5f);
}

TSharedRef<SWidget> SBangoYapEntryRow::Make(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	using namespace BangoYapEntryRowPrivate;

	// The condition as written.
	const FString ConditionText = Context.EntryConditions.IsValidIndex(Entry) ? Context.EntryConditions[Entry] : FString();

	// With no condition: set by the Say: / Show: button's click, read as what's typed in the box is written.
	const TSharedRef<FBangoYapPendingSense> PendingSense = MakeShared<FBangoYapPendingSense>();

	TSharedPtr<SWidget> Condition;
	if (Context.MakeEntryConditionWidgetWithView)
	{
		// No hint: the button before the box already says what an empty condition means (Say:, Show:).
		FBangoConditionView View;
		View.HintText = FText::GetEmpty();
		if (GetConditionSense(ConditionText) == EConditionSense::SkipIf)
		{
			// Skip if stands for the !( ) around the condition, so the box shows and edits only what's inside it, and
			// puts the !( ) back on what's typed (typed empty: no condition, so it's always eligible, and the button
			// says Say:).
			View.Shown = GetConditionInner(ConditionText);
			View.Write = [](const FString& Typed) -> FString
			{
				const FString Inner = Typed.TrimStartAndEnd();
				return Inner.IsEmpty() ? FString() : FString::Printf(TEXT("!(%s)"), *Inner);
			};
		}
		else
		{
			// The whole condition, written as typed; but in !( ) if the button made it Skip if first (typed empty: no
			// condition, as before).
			View.Shown = ConditionText;
			View.Write = [PendingSense](const FString& Typed) -> FString
			{
				const bool bSkip = PendingSense->bSkip;
				PendingSense->bSkip = false;
				PendingSense->bSawFocus = false;
				const FString Inner = Typed.TrimStartAndEnd();
				return bSkip && !Inner.IsEmpty() ? FString::Printf(TEXT("!(%s)"), *Inner) : Typed;
			};
		}
		Condition = Context.MakeEntryConditionWidgetWithView(Entry, View);
	}
	else if (Context.MakeEntryConditionWidget)
	{
		Condition = Context.MakeEntryConditionWidget(Entry);
	}
	else
	{
		// Not editable here: the condition as written.
		Condition = SNew(STextBlock)
			.Text(FText::FromString(ConditionText))
			.ColorAndOpacity(ConditionText.IsEmpty() ? BangoYapColor::Gray : BangoYapColor::LightGray);
	}

	// Each change is one undoable change; a refused one says why.
	auto Report = [](bool bDone, const FString& Error)
	{
		if (!bDone && !Error.IsEmpty())
		{
			BangoYapEditor::FFieldWriter::ReportError(Error);
		}
	};

	TFunction<void(const FString&)> SetCondition;
	if (Context.SetEntryCondition)
	{
		SetCondition = [SetEntryCondition = Context.SetEntryCondition, Entry, Report](const FString& NewCondition)
		{
			FString Error;
			Report(SetEntryCondition(Entry, NewCondition, Error), Error);
		};
	}
	TFunction<bool(int32)> SetSlot;
	if (Context.SetEntrySlot)
	{
		SetSlot = [SetEntrySlot = Context.SetEntrySlot, Entry, Report](int32 NewSlot)
		{
			FString Error;
			const bool bDone = SetEntrySlot(Entry, NewSlot, Error);
			Report(bDone, Error);
			return bDone;
		};
	}
	TFunction<void(const FString&)> SetGoto;
	if (Context.SetEntryGoto)
	{
		SetGoto = [SetEntryGoto = Context.SetEntryGoto, Entry, Report](const FString& Label)
		{
			FString Error;
			Report(SetEntryGoto(Entry, Label, Error), Error);
		};
	}
	TFunction<void(uint8, bool)> SetFlag;
	if (Context.SetEntryFlag)
	{
		SetFlag = [SetEntryFlag = Context.SetEntryFlag, Entry, Report](uint8 Flag, bool bOn)
		{
			FString Error;
			Report(SetEntryFlag(Entry, Flag, bOn, Error), Error);
		};
	}

	// Its line's progression toggles, on the header (the line's row leaves them out).
	TSharedPtr<SWidget> Progression;
	if (Context.EntryStatements.IsValidIndex(Entry) && Context.EntryStatements[Entry].Num() > 0 && Context.EntryStatements[Entry][0].IsValid())
	{
		Progression = SBangoYapLineRow::MakeProgressionFor(FBangoYapLineData::FromContext(*Context.EntryStatements[Entry][0], Context.CommandName == TEXT("Prompts")));
	}

	return SNew(SBangoYapEntryRow)
		.Data(FBangoYapBlockData::FromContext(Context))
		.Entry(Entry)
		.Slot(Context.EntrySlots.IsValidIndex(Entry) ? Context.EntrySlots[Entry] : Entry + 1)
		.bContinuesSlot(ContinuesSlot(Context, Entry))
		.IdText(GetEntryIdText(Context, Entry))
		.Goto(Context.EntryGotos.IsValidIndex(Entry) ? Context.EntryGotos[Entry] : FString())
		.Flags(Context.EntryFlags.IsValidIndex(Entry) ? Context.EntryFlags[Entry] : 0)
		.ConditionWidget(Condition)
		.ProgressionWidget(Progression)
		.ConditionText(ConditionText)
		.SetCondition(SetCondition)
		.PendingSense(Context.MakeEntryConditionWidgetWithView ? TSharedPtr<FBangoYapPendingSense>(PendingSense) : nullptr)
		.SetSlot(SetSlot)
		.GraphNode(Context.GraphNode)
		.SetGoto(SetGoto)
		.SetFlag(SetFlag)
		.bDisabled(Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry])
		.bHasDebug(Context.bHasEntryDebug)
		.bDebugPassed(!Context.bHasEntryDebug || (Context.DebugEntryPassed.IsValidIndex(Entry) && Context.DebugEntryPassed[Entry]))
		.bDebugRunning(Context.bHasEntryDebug && Context.DebugRunningEntry == Entry)
		.IsZoomedOut(UBangoYapEditorSettings::WrapIsZoomedOut(Context.IsZoomedOut));
}

TFunction<TSharedRef<SWidget>()> SBangoYapEntryRow::MakeDragVisual(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	// Everything taken now: the context is gone by the time it's dragged.
	const FBangoYapBlockData BlockData = FBangoYapBlockData::FromContext(Context);
	const bool bPrompt = BlockData.Kind == EBangoYapBlockKind::Prompt;
	const FString ConditionText = Context.EntryConditions.IsValidIndex(Entry) ? Context.EntryConditions[Entry] : FString();
	const bool bDisabled = Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry];
	const int32 Slot = Context.EntrySlots.IsValidIndex(Entry) ? Context.EntrySlots[Entry] : Entry + 1;
	const FString IdText = BangoYapEntryRowPrivate::GetEntryIdText(Context, Entry);
	const FString Goto = Context.EntryGotos.IsValidIndex(Entry) ? Context.EntryGotos[Entry] : FString();
	const uint8 Flags = Context.EntryFlags.IsValidIndex(Entry) ? Context.EntryFlags[Entry] : 0;
	const bool bContinues = BangoYapEntryRowPrivate::ContinuesSlot(Context, Entry);
	const BangoYapEntryRowPrivate::FEntryFlags EntryFlags = BangoYapEntryRowPrivate::GetEntryFlags(Context, Entry, BangoYapEntryRowPrivate::CanBeFallback(Context, Entry));
	TOptional<FBangoYapLineData> Line;
	if (Context.EntryStatements.IsValidIndex(Entry) && Context.EntryStatements[Entry].Num() > 0 && Context.EntryStatements[Entry][0].IsValid())
	{
		Line = FBangoYapLineData::FromContext(*Context.EntryStatements[Entry][0], bPrompt);
		Line->SetFieldValue = nullptr;
		Line->IsZoomedOut = nullptr;
		Line->bShowsProgression = false;
		Line->bAlternate = bContinues;
	}

	return [BlockData, ConditionText, bDisabled, Slot, IdText, Goto, Flags, bContinues, EntryFlags, Line, Entry]() -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot()
		.AutoHeight()
		[
			SNew(SBangoYapEntryRow)
			.Data(BlockData)
			.Entry(Entry)
			.Slot(Slot)
			.bContinuesSlot(bContinues)
			.IdText(IdText)
			.Goto(Goto)
			.Flags(Flags)
			.ConditionWidget(SNew(STextBlock)
				.Text(FText::FromString(ConditionText))
				.ColorAndOpacity(ConditionText.IsEmpty() ? BangoYapColor::Gray : BangoYapColor::LightGray))
			.ProgressionWidget(Line.IsSet() ? TSharedPtr<SWidget>(SBangoYapLineRow::MakeProgressionFor(Line.GetValue())) : TSharedPtr<SWidget>())
			.bDisabled(bDisabled)
		];
		if (Line.IsSet())
		{
			Box->AddSlot()
			.AutoHeight()
			.Padding(SBangoYapEntryStatements::StatementIndent, 2, 0, 2)
			[
				SNew(SBangoYapLineRow)
				.Data(Line.GetValue())
				.MakeIDTag([EntryFlags](const TSharedRef<SWidget>& IDText)
				{
					return BangoYapEntryRowPrivate::MakeLineBadge(EntryFlags, nullptr, IDText);
				})
			];
		}
		return Box;
	};
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeRowsArea(const FBangoNodeDecoratorContext& Context)
{
	using namespace BangoYapEntryRowPrivate;

	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
	for (int32 Entry = 0; Entry < Context.EntryConditions.Num(); ++Entry)
	{
		// A little more room above a new slot than above an alternate in the same slot, so a slot's lines read as one.
		Rows->AddSlot()
		.AutoHeight()
		.Padding(0, ContinuesSlot(Context, Entry) ? 0.0f : 3.0f, 0, 1)
		[
			MakeRow(Context, Entry)
		];
	}

	// Adding an entry, with its line (the output column has no Add pin button with a rows area).
	const bool bPrompt = Context.CommandName == TEXT("Prompts");
	if (TFunction<void()> AddEntry = SBangoYapEntryStatements::MakeAddEntryWithLine(Context))
	{
		Rows->AddSlot()
		.AutoHeight()
		.HAlign(HAlign_Left)
		.Padding(Bango::NodePins::EdgeInset + 4.0f, 2.0f, Bango::NodePins::EdgeInset, 4.0f)
		[
			// Only for editing: left out when zoomed out (Medium detail and further), its space kept.
			SNew(SBox)
			.Visibility_Lambda([IsZoomedOut = UBangoYapEditorSettings::WrapIsZoomedOut(Context.IsZoomedOut)]()
			{
				return IsZoomedOut && IsZoomedOut() ? EVisibility::Hidden : EVisibility::Visible;
			})
			[
				MakeAddButton(bPrompt ? LOCTEXT("AddEntry_Prompt", "Option") : LOCTEXT("AddEntry", "Line"),
					bPrompt ? LOCTEXT("AddEntryTip_Prompt", "Add an option in the next slot: a line with a new ID, shown while its condition holds.")
						: LOCTEXT("AddEntryTip_Speech", "Add a line in the next slot, with a new ID."),
					AddEntry)
			]
		];
	}
	return Rows;
}

TSharedRef<SWidget> SBangoYapEntryRow::MakeRow(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	const bool bInRow = Context.EntryDrawsStatements.IsValidIndex(Entry) && Context.EntryDrawsStatements[Entry];
	const bool bEntryDisabled = Context.EntryDisabled.IsValidIndex(Entry) && Context.EntryDisabled[Entry];

	// The header: slot, condition, ID, jump and flags (BangoScripts' drag row puts the entry's controls on it, outside
	// the node: its disable toggle and grab handle), then the entry's pin at the right end, its circle on the node's
	// right edge, level with the condition row.
	// - An entry drawn in its row (one line): its jump pin (v0.208). Wired to a node, the entry jumps there (`-> _001`,
	//   the node's label, or a new automatic badge), drawn as a wire; Alt+click takes it off.
	// - An entry that isn't one line (a compile error: it's drawn as nodes): its pin, wired to them.
	TSharedRef<SWidget> Pin = SNullWidget::NullWidget;
	if (Context.MakePinWidget)
	{
		Pin = Context.MakePinWidget(Bango::NodePins::Entry(Entry));
	}
	const TSharedRef<SWidget> Header = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(Bango::NodePins::EdgeInset + 9, 0, 4.0f, 0)
			[
				Make(Context, Entry)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				Pin
			]
		]
		// The entry's jump tag, hanging outside the node past the pin (the header's right end is the pin's outer
		// edge), level with the condition row's middle. A jump to an automatic label is drawn as a wire from the pin,
		// and BangoScripts shows its tag only while the node is selected (to rename it).
		+ SOverlay::Slot()
		[
			bInRow ? MakeGotoBadge(Context, Entry) : SNullWidget::NullWidget
		];

	// Under it, its line (a Prompts' option, with its title), indented.
	TSharedRef<SWidget> Content = SNullWidget::NullWidget;
	if (bInRow)
	{
		TSharedRef<SOverlay> Line = SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBox)
				.Padding(FMargin(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 4.0f, Bango::NodePins::EdgeInset, 2.0f))
				.RenderOpacity(bEntryDisabled ? 0.4f : 1.0f)
				[
					SNew(SBangoYapEntryStatements, Context, Entry)
				]
			];
		// The entry's flag toggles, hanging outside the node's right edge (this slot's right end), their top at the
		// line's text box's top (the line's own top), in line with the jump's tag above them; off ones show while the
		// node is selected.
		Line->AddSlot()
		// No right padding: the line area's right end is the pins' outer edge (half a pin past the node's), where the
		// jump's tag above starts too.
		.Padding(0, 2.0f, 0, 0)
		[
			MakeFlagBadges(Context, Entry)
		];
		Content = Line;
	}
	else
	{
		Content = SNew(SBox)
			.Padding(FMargin(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 2.0f, Bango::NodePins::EdgeInset, 2.0f))
			[
				SNew(STextBlock)
				.Text(LOCTEXT("EntryRow_AsNodes", "An entry is one Say: this one's drawn as nodes, wired to its pin."))
				.Font(FCoreStyle::GetDefaultFontStyle("Italic", 8))
				.ColorAndOpacity(BangoYapColor::Red)
			];
	}

	// The whole entry (its header and its line) is one drag row (BangoScripts' SBangoEntryDragRow, which works out
	// where things can go and moves them): dragged from its badge, background or grab handle, it's dropped above or
	// below another entry, into another node of the same command, onto the bare graph (a new node, with it as its one
	// entry), or onto the trash at its left (removed). Right-clicked, the node's menu is for it.
	const FString IdText = BangoYapEntryRowPrivate::GetEntryIdText(Context, Entry);
	return SNew(SBangoEntryDragRow)
		.Kind(EBangoEntryDragKind::Entry)
		.GraphNode(Context.GraphNode)
		.Entry(Entry)
		.Style(FBangoYapEditorStyle::GetDragStyle())
		.DragLabel(FText::Format(LOCTEXT("Drag_Entry", "Move entry {0}"), IdText.IsEmpty() ? FText::AsNumber(Entry + 1) : FText::FromString(IdText)))
		.MakeDragVisual(MakeDragVisual(Context, Entry))
		.Header(Header)
		.bShowsInsert(false)
		.GripToolTip(LOCTEXT("Grip_Entry", "Drag to move the entry"))
		[
			Content
		];
}

void SBangoYapEntryRow::Construct(const FArguments& InArgs)
{
	using namespace BangoYapBlockHeaderPrivate;
	using namespace BangoYapEntryRowPrivate;

	const FBangoYapBlockData& Data = InArgs._Data;
	const bool bPrompt = Data.Kind == EBangoYapBlockKind::Prompt;
	const int32 Mode = GetRunMode(Data.RunMode);
	const int32 Slot = InArgs._Slot;
	const uint8 Flags = InArgs._Flags;
	const bool bFallback = (Flags & Bango::GraphEntryFallback) != 0;
	const bool bContinues = InArgs._bContinuesSlot;

	// The badge: the slot's number, in the run mode's colour (a prompt's options in Yap's prompt title colour; a
	// fallback's grey). An alternate (the same slot as the entry above) has a fainter badge.
	const FLinearColor BadgeColor = bFallback ? BangoYapColor::Gray : bPrompt ? BangoYapColor::YellowGray : SequencingColor(Mode);

	FText BadgeToolTip;
	if (bPrompt)
	{
		BadgeToolTip = LOCTEXT("EntryRow_Prompt", "Its slot. Each slot shows one option: its first entry that's eligible (its condition holds, and it isn't used up), watched while the player chooses.");
	}
	else
	{
		switch (Mode)
		{
			case SelectOne: BadgeToolTip = LOCTEXT("EntryRow_SelectOne", "Its slot. Select one: the first slot with an eligible line plays its first eligible line, and only that."); break;
			case SelectRandom: BadgeToolTip = LOCTEXT("EntryRow_SelectRandom", "Its slot. Select random: one eligible line plays, from any slot, picked at random."); break;
			case RunAll: BadgeToolTip = LOCTEXT("EntryRow_RunAll", "Its slot. Run all: each slot plays its first eligible line in turn, checked again before each."); break;
			default: BadgeToolTip = LOCTEXT("EntryRow_Unknown", "Its slot. The run mode is only known while playing."); break;
		}
	}
	if (bContinues)
	{
		BadgeToolTip = FText::Format(LOCTEXT("EntryRow_Alternate", "{0}\nIn the same slot as the entry above: used when the ones above it in the slot aren't eligible."), BadgeToolTip);
	}
	BadgeToolTip = FText::Format(LOCTEXT("EntryRow_SlotEdit", "{0}\nType a number to move it to another slot (the slots go up)."), BadgeToolTip);
	if (InArgs._bHasDebug)
	{
		BadgeToolTip = FText::Format(LOCTEXT("EntryRow_Debug", "{0}\n{1}"), BadgeToolTip,
			InArgs._bDebugRunning ? LOCTEXT("EntryRow_Running", "Playing now.")
			: InArgs._bDebugPassed ? LOCTEXT("EntryRow_Passed", "Its condition held when last checked.")
			: LOCTEXT("EntryRow_NotPassed", "Its condition didn't hold when last checked."));
	}

	const TFunction<bool(int32)> SetSlot = InArgs._SetSlot;
	const bool bCanEdit = !(GEditor && GEditor->PlayWorld);
	const TWeakObjectPtr<UEdGraphNode> GraphNode = InArgs._GraphNode;
	const int32 Entry = InArgs._Entry;
	TSharedPtr<SEditableText> SlotBox;
	const TSharedRef<SWidget> Badge = SNew(SBox)
		.MinDesiredWidth(20)
		.HeightOverride(20)
		.ToolTipText(BadgeToolTip)
		[
			SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(BadgeColor.CopyWithNewOpacity(bContinues ? 0.1f : 0.6f))
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Center)
			.Padding(FMargin(0, 0))
			[
				SAssignNew(SlotBox, SEditableText)
				.Text(FText::AsNumber(Slot))
				.IsReadOnly(!SetSlot || !bCanEdit)
				.Justification(ETextJustify::Center)
				.SelectAllTextWhenFocused(true)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
				.ColorAndOpacity(bContinues ? BangoYapColor::LightGray : BangoYapColor::White)
				.OnTextCommitted_Lambda([SetSlot, Slot, GraphNode, Entry](const FText& Text, ETextCommit::Type CommitType)
				{
					const FString Typed = Text.ToString().TrimStartAndEnd();
					if (CommitType == ETextCommit::OnCleared || !SetSlot || Typed.IsEmpty())
					{
						return;
					}
					if (!IsWholeNumber(Typed))
					{
						BangoYapEditor::FFieldWriter::ReportError(TEXT("a slot is a whole number, like 1 or 2."));
						return;
					}
					const int32 NewSlot = FCString::Atoi(*Typed);
					const bool bDone = NewSlot == Slot || SetSlot(NewSlot);
					// Enter goes on to the next entry's slot badge (as BangoScripts' own rows do, v0.182).
					if (bDone && CommitType == ETextCommit::OnEnter)
					{
						FocusSlotBadgeNextTick(GraphNode, Entry + 1);
					}
				})
			]
		];

	if (SlotBox.IsValid())
	{
		BangoYapEntryRowPrivate::RegisterSlotBadge(GraphNode, Entry, SlotBox.ToSharedRef());
	}

	// Zoomed out (Medium detail and further, Bango v0.247), the parts that are only for editing are drawn plainly or
	// left out, in the same space, so the node's size doesn't change with the zoom.
	const TFunction<bool()> IsZoomedOut = InArgs._IsZoomedOut;
	const bool bHasZoom = (bool)IsZoomedOut;
	auto Plain = [&IsZoomedOut, bHasZoom](const TSharedRef<SWidget>& Full, TFunction<TSharedRef<SWidget>()> MakeLow = nullptr) -> TSharedRef<SWidget>
	{
		if (!bHasZoom)
		{
			return Full;
		}
		// With no plain form given, the switch's own stand-in: an empty box the full widget's size.
		SBangoYapDetailSwitch::FOnMakeLowDetail OnMakeLow;
		if (MakeLow)
		{
			OnMakeLow.BindLambda([MakeLow]() { return MakeLow(); });
		}
		return SNew(SBangoYapDetailSwitch)
			.IsZoomedOut(IsZoomedOut)
			.HighDetail()
			[
				Full
			]
			.OnMakeLowDetail(OnMakeLow);
	};

	// The slot number as plain text in its badge's colour.
	const FText SlotText = FText::AsNumber(Slot);
	const FLinearColor SlotTextColor = bContinues ? BangoYapColor::LightGray : BangoYapColor::White;
	const TSharedRef<SWidget> PlainBadge = Plain(Badge, [SlotText, SlotTextColor, BadgeColor, bContinues]() -> TSharedRef<SWidget>
	{
		return SNew(SBox)
			.MinDesiredWidth(20)
			.HeightOverride(20)
			[
				SNew(SBorder)
				.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
				.BorderBackgroundColor(BadgeColor.CopyWithNewOpacity(bContinues ? 0.25f : 0.6f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(SlotText)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(SlotTextColor)
				]
			];
	});

	// The condition as written, whole (with its !( ), since the Skip if button isn't drawn), as plain text.
	const FString ConditionText = InArgs._ConditionText;
	const TSharedRef<SWidget> FullCondition = InArgs._ConditionWidget.IsValid() ? InArgs._ConditionWidget.ToSharedRef() : SNullWidget::NullWidget;
	const TSharedRef<SWidget> PlainCondition = InArgs._ConditionWidget.IsValid()
		? Plain(FullCondition, [ConditionText]() -> TSharedRef<SWidget>
		{
			return SNew(STextBlock)
				.Text(FText::FromString(ConditionText))
				.ColorAndOpacity(BangoYapColor::LightGray);
		})
		: FullCondition;

	// The button (Say if / Skip if) and the progression toggles: left out, their space kept (an empty box their size).
	const TSharedRef<SWidget> PlainSense = Plain(MakeSenseButton(InArgs._ConditionText, InArgs._SetCondition, bPrompt, InArgs._ConditionWidget, InArgs._PendingSense));
	const TSharedRef<SWidget> PlainProgression = InArgs._ProgressionWidget.IsValid() ? Plain(InArgs._ProgressionWidget.ToSharedRef()) : SNullWidget::NullWidget;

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
				// An alternate's bar is darker, as its slot badge is fainter.
				.BorderBackgroundColor(bContinues ? BangoYapColor::DarkGray_SemiGlass_Alternate : BangoYapColor::DarkGray_SemiGlass)
				.Padding(FMargin(2, 2))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 6, 0)
					[
						PlainBadge
					]
					// Say if / Skip if (Show if / Hide if), always: Skip if when the condition is wrapped whole in !( );
					// clicking it puts the !( ) on or takes it off.
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(0, 0, 6, 0)
					[
						PlainSense
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						PlainCondition
					]
					// Its line's progression toggles (interruptible, advance).
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(InArgs._ProgressionWidget.IsValid() ? 6.0f : 0.0f, 0, 0, 0)
					[
						PlainProgression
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
