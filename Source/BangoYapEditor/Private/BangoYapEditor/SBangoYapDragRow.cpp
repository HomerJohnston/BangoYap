#include "SBangoYapDragRow.h"

#include "BangoYapEditorStyle.h"
#include "BangoYapGraphNodeAccess.h"
#include "Rendering/DrawElements.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

TWeakPtr<SBangoYapDragRow> SBangoYapDragRow::DropTarget;

TSharedRef<FBangoYapRowDragOp> FBangoYapRowDragOp::New(EKind InKind, int32 InEntry, int32 InIndex, const TSharedPtr<SGraphNode>& InNode, const FText& InLabel,
	const TSharedPtr<SWidget>& InVisual)
{
	TSharedRef<FBangoYapRowDragOp> Op = MakeShared<FBangoYapRowDragOp>();
	Op->Kind = InKind;
	Op->Entry = InEntry;
	Op->Index = InIndex;
	Op->Node = InNode;
	Op->Label = InLabel;
	Op->Visual = InVisual;
	if (InNode.IsValid())
	{
		if (const TSharedPtr<SGraphPanel> Panel = InNode->GetOwnerPanel())
		{
			Op->Zoom = Panel->GetZoomAmount();
		}
	}
	// A closed hand while it's dragged (an open one over the grab handles).
	Op->MouseCursor = EMouseCursor::GrabHandClosed;
	Op->Construct();
	return Op;
}

void FBangoYapRowDragOp::OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	if (const TSharedPtr<SBangoYapDragRow> Row = Source.Pin())
	{
		Row->SetDragging(false);
	}
	FDragDropOperation::OnDrop(bDropWasHandled, MouseEvent);
}

TSharedPtr<SWidget> FBangoYapRowDragOp::GetDefaultDecorator() const
{
	const TSharedRef<SWidget> LabelWidget = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.ConnectorFeedback.Border"))
		.Padding(FMargin(6, 3))
		[
			SNew(STextBlock)
			.Text(Label)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
		];
	if (!Visual.IsValid())
	{
		return LabelWidget;
	}

	// The row's copy, at the graph's zoom, half see-through.
	return SNew(SDPIScaler)
		.DPIScale(Zoom)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Graph.Node.Body"))
			.Padding(4)
			.RenderOpacity(0.7f)
			[
				Visual.ToSharedRef()
			]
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
	MakeDragVisual = InArgs._MakeDragVisual;

	// While it's dragged: a gap in its place.
	ChildSlot
	[
		SNew(SBox)
		.HeightOverride_Lambda([this]() { return bDragging ? FOptionalSize(DraggedGapHeight) : FOptionalSize(); })
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bDragging ? EVisibility::Hidden : EVisibility::Visible; })
			[
				InArgs._Content.Widget
			]
		]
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
	const TSharedPtr<SWidget> Visual = MakeDragVisual ? TSharedPtr<SWidget>(MakeDragVisual()) : nullptr;
	const TSharedRef<FBangoYapRowDragOp> Op = FBangoYapRowDragOp::New(Kind, Entry, Index, Node, DragLabel, Visual);
	Op->Source = SharedThis(this);
	bDragging = true;
	return FReply::Handled().BeginDragDrop(Op);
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
	// Nothing: OnDragOver decides, innermost first (an entry gets it only if the line under the pointer didn't take it).
}

FReply SBangoYapDragRow::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	if (bDragging || !FindDroppable(MyGeometry, DragDropEvent).IsValid())
	{
		if (IsDropTarget())
		{
			DropTarget.Reset();
		}
		return FReply::Unhandled();
	}
	DropTarget = SharedThis(this);
	return FReply::Handled();
}

void SBangoYapDragRow::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	if (IsDropTarget())
	{
		DropTarget.Reset();
	}
}

FReply SBangoYapDragRow::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FBangoYapRowDragOp> Op = bDragging ? nullptr : FindDroppable(MyGeometry, DragDropEvent);
	DropTarget.Reset();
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
	if (IsDropTarget())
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
