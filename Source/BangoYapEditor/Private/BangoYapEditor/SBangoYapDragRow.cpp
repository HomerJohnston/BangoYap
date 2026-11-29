#include "SBangoYapDragRow.h"

#include "BangoYapEditorStyle.h"
#include "BangoYapGraphNodeAccess.h"
#include "Rendering/DrawElements.h"
#include "SGraphNode.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<FBangoYapRowDragOp> FBangoYapRowDragOp::New(EKind InKind, int32 InEntry, int32 InIndex, const TSharedPtr<SGraphNode>& InNode, const FText& InLabel)
{
	TSharedRef<FBangoYapRowDragOp> Op = MakeShared<FBangoYapRowDragOp>();
	Op->Kind = InKind;
	Op->Entry = InEntry;
	Op->Index = InIndex;
	Op->Node = InNode;
	Op->Label = InLabel;
	// A closed hand while it's dragged (an open one over the grab handles).
	Op->MouseCursor = EMouseCursor::GrabHandClosed;
	Op->Construct();
	return Op;
}

TSharedPtr<SWidget> FBangoYapRowDragOp::GetDefaultDecorator() const
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.ConnectorFeedback.Border"))
		.Padding(FMargin(6, 3))
		[
			SNew(STextBlock)
			.Text(Label)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
		];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight)
{
	TSharedRef<SWidget> Grip = SNew(SImage)
		.Image(FAppStyle::GetBrush("Icons.DragHandle"))
		.DesiredSizeOverride(FVector2D(16, 16))
		.ColorAndOpacity(BangoYapColor::LightGray);

	if (bFullHeight)
	{
		// A bar the controls' height, in their dark grey (Yap's control buttons'), the grip in its middle.
		Grip = SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(BangoYapColor::DarkGray)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.Padding(0)
			[
				Grip
			];
	}

	return SNew(SBox)
		.WidthOverride(GripWidth)
		.HAlign(bFullHeight ? HAlign_Fill : HAlign_Center)
		.VAlign(bFullHeight ? VAlign_Fill : VAlign_Center)
		.Cursor(EMouseCursor::GrabHand)
		.ToolTipText(ToolTipText)
		.Visibility_Lambda([Owner]()
		{
			const TSharedPtr<SWidget> Pinned = Owner.Pin();
			return Pinned.IsValid() && BangoYapGraphNodeAccess::IsOwningNodeSelected(Pinned) ? EVisibility::Visible : EVisibility::Hidden;
		})
		[
			Grip
		];
}

void SBangoYapDragRow::Construct(const FArguments& InArgs)
{
	bCanDrag = InArgs._bCanDrag;
	Kind = InArgs._Kind;
	Entry = InArgs._Entry;
	Index = InArgs._Index;
	DragLabel = InArgs._DragLabel;
	CanDrop = InArgs._CanDrop;
	OnDropped = InArgs._OnDrop;

	ChildSlot
	[
		InArgs._Content.Widget
	];
}

FReply SBangoYapDragRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only clicks its parts didn't take reach here (buttons, text boxes take theirs). Taking it stops the graph from
	// dragging the node from a row: a row drags itself; the node is dragged by its title and header.
	if (bCanDrag && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		BangoYapGraphNodeAccess::SelectOwningNode(SharedThis(this));
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	return FReply::Unhandled();
}

FReply SBangoYapDragRow::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bCanDrag)
	{
		return FReply::Unhandled();
	}
	const TSharedPtr<SGraphNode> Node = BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this));
	return FReply::Handled().BeginDragDrop(FBangoYapRowDragOp::New(Kind, Entry, Index, Node, DragLabel));
}

TSharedPtr<FBangoYapRowDragOp> SBangoYapDragRow::FindDroppable(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FBangoYapRowDragOp> Op = DragDropEvent.GetOperationAs<FBangoYapRowDragOp>();
	if (!Op.IsValid() || !CanDrop)
	{
		return nullptr;
	}
	// Only rows of the node it came from.
	const TSharedPtr<SGraphNode> Node = BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this));
	if (!Node.IsValid() || Op->Node.Pin() != Node)
	{
		return nullptr;
	}
	const FVector2f Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	bDropAbove = Local.Y < MyGeometry.GetLocalSize().Y * 0.5f;
	return CanDrop(*Op, bDropAbove) ? Op : nullptr;
}

void SBangoYapDragRow::OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	bDropHover = FindDroppable(MyGeometry, DragDropEvent).IsValid();
}

FReply SBangoYapDragRow::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	bDropHover = FindDroppable(MyGeometry, DragDropEvent).IsValid();
	return bDropHover ? FReply::Handled() : FReply::Unhandled();
}

void SBangoYapDragRow::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bDropHover = false;
}

FReply SBangoYapDragRow::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FBangoYapRowDragOp> Op = FindDroppable(MyGeometry, DragDropEvent);
	bDropHover = false;
	if (!Op.IsValid() || !OnDropped)
	{
		return FReply::Unhandled();
	}
	// Kept alive while the node is drawn again.
	const TSharedRef<SWidget> Self = AsShared();
	OnDropped(*Op, bDropAbove);
	return FReply::Handled();
}

int32 SBangoYapDragRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (bDropHover)
	{
		// Where it would go: a line along this row's top or bottom edge.
		constexpr float Thickness = 3.0f;
		const FVector2f Size = AllottedGeometry.GetLocalSize();
		const float Y = bDropAbove ? -Thickness * 0.5f : Size.Y - Thickness * 0.5f;
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			++Layer,
			AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, Thickness), FSlateLayoutTransform(FVector2f(0.0f, Y))),
			FAppStyle::GetBrush("WhiteBrush"),
			ESlateDrawEffect::None,
			BangoYapColor::LightBlue);
	}
	return Layer;
}
