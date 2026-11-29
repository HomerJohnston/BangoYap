#include "SBangoYapBlockHeader.h"

#include "BangoNodeDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapLineTiming.h"
#include "BangoYapFieldWriter.h"
#include "BangoYapGraphNodeAccess.h"
#include "SBangoYapDragRow.h"
#include "SBangoYapEntryStatements.h"
#include "SBangoYapLineRow.h"
#include "ScopedTransaction.h"
#include "SBangoYapLineSettings.h"
#include "EdGraph/EdGraphNode.h"
#include "Editor.h"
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

TSharedRef<SWidget> SBangoYapEntryRow::Make(const FBangoNodeDecoratorContext& Context, int32 Entry)
{
	TSharedPtr<SWidget> Condition;
	if (Context.MakeEntryConditionWidget)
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

	return SNew(SBangoYapEntryRow)
		.Data(FBangoYapBlockData::FromContext(Context))
		.Entry(Entry)
		.ConditionWidget(Condition)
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
	if (Context.AddDefaultEntry && Context.bCanAddDefaultEntry)
	{
		TFunction<void()> AddDefault = Context.AddDefaultEntry;
		AddButtons->AddSlot()
		.AutoWidth()
		.Padding(4, 0, 0, 0)
		[
			MakeAddButton(LOCTEXT("AddDefault", "Default (bypass)"),
				bPrompt ? LOCTEXT("AddDefaultTip_Prompt", "Add the default: the bypass, run instead of the prompt when no option can be shown. Wire what it does to its pin.")
					: LOCTEXT("AddDefaultTip_Speech", "Add the default: the bypass, run when no entry can play. Wire what it does to its pin."),
				[AddDefault]() { AddDefault(); })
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
	const int32 Count = Context.EntryConditions.Num();
	const int32 LastMovable = Context.DefaultEntry != INDEX_NONE ? Context.DefaultEntry - 1 : Count - 1;

	// The entry's own pin: wired to its nodes for the default (and any entry drawn as nodes); an entry drawn in its
	// row has nothing wired to it, so it's placed here but hidden (left out, it would go in the output column).
	TSharedRef<SWidget> EntryPin = Context.MakePinWidget
		? Context.MakePinWidget(bDefault ? Bango::NodePins::Default : Bango::NodePins::Entry(Entry))
		: SNullWidget::NullWidget;

	// The entry's buttons, shown while the pointer's over its condition row.
	TSharedRef<SHorizontalBox> Tools = SNew(SHorizontalBox);
	// Adding a line (or option) at the end of an entry drawn in its row: the only way into an empty one.
	if (bInRow)
	{
		if (TFunction<void()> Append = SBangoYapEntryStatements::MakeAppendAction(Context, Entry))
		{
			const bool bPromptEntry = Context.CommandName == TEXT("Prompt");
			Tools->AddSlot().AutoWidth().Padding(Tools->NumSlots() > 1 ? 2.0f : 0.0f, 0, 0, 0)
			[
				SBangoYapEntryStatements::MakeRowControl(TEXT("Icons.Plus"),
					bPromptEntry ? LOCTEXT("Entry_AddOption", "Add an option at the end of the entry") : LOCTEXT("Entry_AddLine", "Add a line at the end of the entry"),
					Append, true, 12.0f)
			];
		}
	}
	if (!bDefault && Context.MoveEntry)
	{
		TFunction<void(int32, int32)> MoveEntry = Context.MoveEntry;
		Tools->AddSlot().AutoWidth().Padding(Tools->NumSlots() > 1 ? 2.0f : 0.0f, 0, 0, 0)
		[
			SBangoYapEntryStatements::MakeRowControl(TEXT("Icons.ChevronUp"), LOCTEXT("Entry_Up", "Move the entry up"), [MoveEntry, Entry]() { MoveEntry(Entry, -1); }, Entry > 0, 12.0f)
		];
		Tools->AddSlot().AutoWidth().Padding(Tools->NumSlots() > 1 ? 2.0f : 0.0f, 0, 0, 0)
		[
			SBangoYapEntryStatements::MakeRowControl(TEXT("Icons.ChevronDown"), LOCTEXT("Entry_Down", "Move the entry down"), [MoveEntry, Entry]() { MoveEntry(Entry, 1); }, Entry < LastMovable, 12.0f)
		];
	}
	if (Context.SetEntryDisabled)
	{
		TFunction<void(int32, bool)> SetEntryDisabled = Context.SetEntryDisabled;
		Tools->AddSlot().AutoWidth().Padding(Tools->NumSlots() > 1 ? 2.0f : 0.0f, 0, 0, 0)
		[
			SBangoYapEntryStatements::MakeRowControl(bEntryDisabled ? TEXT("Icons.Hidden") : TEXT("Icons.Visible"),
				bEntryDisabled ? LOCTEXT("Entry_Enable", "Enable the entry") : LOCTEXT("Entry_Disable", "Disable the entry (it's left out)"),
				[SetEntryDisabled, Entry, bEntryDisabled]() { SetEntryDisabled(Entry, !bEntryDisabled); }, true, 12.0f)
		];
	}
	if (Context.RemoveEntry)
	{
		TFunction<void(int32)> RemoveEntry = Context.RemoveEntry;
		Tools->AddSlot().AutoWidth().Padding(Tools->NumSlots() > 1 ? 2.0f : 0.0f, 0, 0, 0)
		[
			SBangoYapEntryStatements::MakeRowControl(TEXT("Icons.Delete"), bInRow ? LOCTEXT("Entry_RemoveInRow", "Remove the entry, with its lines or options") : LOCTEXT("Entry_Remove", "Remove the entry (its wire goes; the nodes on it stay)"),
				[RemoveEntry, Entry]() { RemoveEntry(Entry); }, true, 12.0f)
		];
	}

	// The entry's controls hang outside the node at its left, as a statement's do (Yap's fragment controls), in a
	// row: the condition row is short. Its holder covers the gap to the node, so the pointer can cross it.
	TSharedPtr<SOverlay> ConditionRow;
	const TSharedRef<SWidget> Header = SAssignNew(ConditionRow, SOverlay)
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
	const TWeakPtr<SOverlay> WeakRow = ConditionRow;
	// The rows area starts half a pin outside the node's body, so the controls go left of that, with the gap.
	const float ControlsGap = FMath::Max(0.0f, SBangoYapEntryStatements::ControlsGap - Bango::NodePins::EdgeInset);
	{
		// Each control: a 12 px icon in 3 px of padding, with 2 px between them.
		const int32 ControlCount = Tools->NumSlots();
		// And a grab handle right of them, while the node is selected (not for the default, which stays last).
		constexpr float GripGap = 2.0f;
		const float GripRoom = bDefault ? 0.0f : SBangoYapDragRow::GripWidth + GripGap;
		const float ControlsWidth = GripRoom + ControlCount * 18.0f + FMath::Max(0, ControlCount - 1) * 2.0f;
		// The controls 2 px nearer the node than the gap alone puts them, in a holder 4 px wider than them each side
		// (reaching 4 px into the row), so the pointer stays over the row or the holder all the way across. Not taller
		// than them: the condition row is about as tall as they are, and a taller holder would squash them.
		constexpr float Nudge = 2.0f;
		constexpr float HoverMargin = 6.0f;
		const float ControlsLeft = ControlsWidth + ControlsGap - Nudge;
		const float Reach = ControlsLeft + HoverMargin;
		ConditionRow->AddSlot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(-Reach, 0, 0, 0)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetNoBrush())
			.Padding(FMargin(HoverMargin, 0, FMath::Max(0.0f, ControlsLeft - ControlsWidth) + HoverMargin, 0))
			.Cursor(EMouseCursor::Default)
			.Visibility_Lambda([WeakRow]()
			{
				// Shown while the node is selected (clicking one selects it, as Yap's), or while the pointer's over the
				// condition row or the controls; not while a game plays in the editor.
				const TSharedPtr<SOverlay> Pinned = WeakRow.Pin();
				const bool bPlaying = GEditor && GEditor->PlayWorld;
				const bool bShown = Pinned.IsValid() && (Pinned->IsHovered() || BangoYapGraphNodeAccess::IsOwningNodeSelected(Pinned));
				return bShown && !bPlaying ? EVisibility::Visible : EVisibility::Collapsed;
			})
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					Tools
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(bDefault ? 0.0f : GripGap, 0, 0, 0)
				[
					bDefault ? SNullWidget::NullWidget : SBangoYapDragRow::MakeGrip(WeakRow, LOCTEXT("Grip_Entry", "Drag to move the entry"))
				]
			]
		];
	}

	// The whole entry (its condition row and its lines) is one drag row: dragged from its badge, background or grab
	// handle, it's dropped above or below another entry (above the default only). A line or option goes into it
	// through its lines' gaps; over its condition row or padding, first (top half) or last (bottom half), lighting the
	// first line's gap above or the last one's below; anywhere over an empty entry, lighting the gap under its
	// condition row. Entries, lines and options also go into another node of the same command (moved by the node they
	// come from: BangoScripts request 12).
	TFunction<void(int32, int32)> MoveEntry = Context.MoveEntry;
	TFunction<bool(int32, int32, int32, int32, FString&)> MoveEntryStatement = Context.MoveEntryStatement;
	const TFunction<bool(int32, UEdGraphNode*, int32, FString&)> MoveEntryToNode = Context.MoveEntryToNode;
	const TWeakObjectPtr<UEdGraphNode> ThisNode = Context.GraphNode;
	const int32 StatementCount = Context.EntryStatements.IsValidIndex(Entry) ? Context.EntryStatements[Entry].Num() : 0;

	TSharedRef<SWidget> Content = Header;
	if (bInRow && StatementCount == 0)
	{
		// An empty entry: where its first line would go, under its condition row, a drop gap while a line is dragged.
		FBangoYapDropPlace FirstLine;
		FirstLine.Kind = (uint8)FBangoYapRowDragOp::EKind::Statement;
		FirstLine.Entry = Entry;
		FirstLine.Index = 0;
		Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Header
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 2.0f, Bango::NodePins::EdgeInset, 2.0f)
			[
				SBangoYapDragRow::MakePlaceGap(Header, FirstLine, FBangoYapRowDragOp::EKind::Statement, Context.CommandName)
			];
	}
	else if (bInRow)
	{
		// Its lines or options under it, indented; their pins (an option's) on the node's right edge.
		Content = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				Header
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(Bango::NodePins::EdgeInset + SBangoYapEntryStatements::StatementIndent, 2.0f, 0.0f, 4.0f)
			[
				SNew(SBox)
				.RenderOpacity(bEntryDisabled ? 0.4f : 1.0f)
				[
					SNew(SBangoYapEntryStatements, Context, Entry)
				]
			];
	}

	return SNew(SBangoYapDragRow)
		.bCanDrag(!bDefault && (bool)MoveEntry)
		.Kind(FBangoYapRowDragOp::EKind::Entry)
		.Entry(Entry)
		.StatementCount(StatementCount)
		.NodeCommand(Context.CommandName)
		.bCanLeaveNode(!bDefault && (bool)MoveEntryToNode)
		.MoveToNode([MoveEntryToNode, Entry](UEdGraphNode* ToNode, int32 ToEntry, int32 /*ToIndex*/, FString& OutError)
		{
			return MoveEntryToNode && MoveEntryToNode(Entry, ToNode, ToEntry, OutError);
		})
		.bLastInList(Entry == Count - 1)
		.ShowsDropPlace([Entry, bInRow, bDefault, LastMovable, StatementCount](const FBangoYapRowDragOp& Op, bool bAbove)
		{
			// A line or option: the places shown are its lines' own (an empty entry's is under its condition row).
			if (Op.Kind == FBangoYapRowDragOp::EKind::Statement)
			{
				return false;
			}
			// An entry: as CanDrop.
			if (bDefault && !bAbove)
			{
				return false;
			}
			if (!Op.bOverSourceNode)
			{
				return true;
			}
			int32 To = bAbove ? Entry : Entry + 1;
			if (Op.Entry < To)
			{
				--To;
			}
			return FMath::Min(To, LastMovable) != Op.Entry;
		})
		.DragLabel(FText::Format(LOCTEXT("Drag_Entry", "Move entry {0}"), FText::AsNumber(Entry + 1)))
		.MakeDragVisual(bDefault ? nullptr : MakeDragVisual(Context, Entry))
		.CanDrop([Entry, bInRow, bDefault, LastMovable, StatementCount](const FBangoYapRowDragOp& Op, bool bAbove)
		{
			if (Op.Kind == FBangoYapRowDragOp::EKind::Statement)
			{
				// Over its condition row or padding (its lines take their own): first in it from its top half, last
				// from its bottom half; anywhere over an empty entry, as its first line. Not where it already is.
				if (!bInRow)
				{
					return false;
				}
				if (StatementCount == 0)
				{
					return true;
				}
				const bool bAlreadyThere = Op.bOverSourceNode && Op.Entry == Entry && (bAbove ? Op.Index == 0 : Op.Index == StatementCount - 1);
				return !bAlreadyThere;
			}
			if (bDefault && !bAbove)
			{
				return false; // nothing goes below the default
			}
			if (!Op.bOverSourceNode)
			{
				return true; // from another node: anywhere above the default
			}
			// Where it would end up, counted without it: not where it is now.
			int32 To = bAbove ? Entry : Entry + 1;
			if (Op.Entry < To)
			{
				--To;
			}
			return FMath::Min(To, LastMovable) != Op.Entry;
		})
		.OnDrop([Entry, LastMovable, MoveEntry, MoveEntryStatement, ThisNode, StatementCount](const FBangoYapRowDragOp& Op, bool bAbove)
		{
			if (Op.Kind == FBangoYapRowDragOp::EKind::Statement && !Op.bOverSourceNode)
			{
				// A line or option from another node: first or last in this entry.
				SBangoYapEntryStatements::MoveFromOtherNode(ThisNode.Get(), Entry, bAbove ? 0 : StatementCount, Op);
				return;
			}
			if (!Op.bOverSourceNode)
			{
				// An entry from another node: here, above this entry or below it.
				FString Error;
				if (ThisNode.IsValid() && Op.MoveToNode && !Op.MoveToNode(ThisNode.Get(), bAbove ? Entry : Entry + 1, 0, Error) && !Error.IsEmpty())
				{
					FFieldWriter::ReportError(Error);
				}
				return;
			}
			if (Op.Kind == FBangoYapRowDragOp::EKind::Statement)
			{
				if (!MoveEntryStatement)
				{
					return;
				}
				// First in this entry, or last (counted without the moved one, if it's from this entry).
				const int32 To = bAbove ? 0 : (Op.Entry == Entry ? StatementCount - 1 : StatementCount);
				if (Op.Entry == Entry && Op.Index == To)
				{
					return;
				}
				FString Error;
				if (!MoveEntryStatement(Op.Entry, Op.Index, Entry, To, Error) && !Error.IsEmpty())
				{
					FFieldWriter::ReportError(Error);
				}
				return;
			}
			if (!MoveEntry)
			{
				return;
			}
			int32 To = bAbove ? Entry : Entry + 1;
			if (Op.Entry < To)
			{
				--To;
			}
			To = FMath::Clamp(To, 0, LastMovable);
			if (To == Op.Entry)
			{
				return;
			}
			// MoveEntry swaps an entry with the next or the one before, so a move is a run of swaps, made one
			// undoable change by this transaction (theirs join it).
			const FScopedTransaction Transaction(LOCTEXT("MoveEntryTo", "Move Entry"));
			const int32 Step = To > Op.Entry ? 1 : -1;
			for (int32 At = Op.Entry; At != To; At += Step)
			{
				MoveEntry(At, Step);
			}
		})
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
