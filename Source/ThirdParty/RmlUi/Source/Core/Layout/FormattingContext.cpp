#include "FormattingContext.h"
#include "../../../Include/RmlUi/Core/ComputedValues.h"
#include "../../../Include/RmlUi/Core/Element.h"
#include "../../../Include/RmlUi/Core/ElementDocument.h"
#include "../../../Include/RmlUi/Core/Log.h"
#include "../../../Include/RmlUi/Core/Profiling.h"
#include "BlockFormattingContext.h"
#include "ContainerBox.h"
#include "FlexFormattingContext.h"
#include "LayoutBoundary.h"
#include "LayoutBox.h"
#include "LayoutDetails.h"
#include "ReplacedFormattingContext.h"
#include "TableFormattingContext.h"

namespace Rml {

UniquePtr<LayoutBox> FormattingContext::FormatIndependent(ContainerBox* parent_container, Element* element, const Box* override_initial_box,
	FormattingContextType backup_context)
{
	UniquePtr<LayoutBox> layout_box = FormatIndependentByType(parent_container, element, override_initial_box, backup_context);

	// The last call in a pass is the one that stays: flex and table formatting measure an item first and format it
	// for real afterwards (FlexFormattingContext.cpp:340 then :956, TableFormattingContext.cpp:280 then :447), and
	// each call rewrites the boxes of everything inside.
	if (layout_box && element->GetComputedValues().layout_boundary())
		RecordLayoutBoundary(parent_container, element, override_initial_box, backup_context, *layout_box);

	return layout_box;
}

void FormattingContext::RecordLayoutBoundary(ContainerBox* parent_container, Element* element, const Box* override_initial_box,
	FormattingContextType backup_context, const LayoutBox& layout_box)
{
	ElementDocument* document = element->GetOwnerDocument();
	if (!document)
		return;

	// Absolute or fixed only, for two reasons. Out of flow, nothing outside reads its shrink-to-fit width, which cannot
	// be asked for without re-formatting a flex subtree (LayoutBoundary.h). And positioned, it is the containing block
	// of its own absolute and fixed descendants, so none climbs past it (LayoutDetails.cpp:159-165) to the stand-in
	// root it is formatted under on its own.
	const Style::Position position = element->GetComputedValues().position();
	if (position != Style::Position::Absolute && position != Style::Position::Fixed)
	{
		element->layout_boundary_record.reset();
		if (!element->layout_boundary_warned)
		{
			element->layout_boundary_warned = true;
			Log::Message(Log::LT_WARNING,
				"layout-boundary ignored: the element must be absolutely positioned or fixed. Every change inside it lays out the "
				"whole document: %s",
				element->GetAddress().c_str());
		}
		return;
	}

	if (!element->layout_boundary_record)
		element->layout_boundary_record = MakeUnique<LayoutBoundaryRecord>();

	LayoutBoundaryRecord& record = *element->layout_boundary_record;
	record.generation = document->layout_generation;
	record.containing_block = LayoutDetails::GetContainingBlock(parent_container, element->GetPosition()).size;
	record.has_override_box = (override_initial_box != nullptr);
	record.override_box = (override_initial_box ? *override_initial_box : Box());
	record.backup_context = backup_context;
	record.box = element->GetBox();
	record.visible_overflow_size = layout_box.GetVisibleOverflowSize();
	record.has_baseline = layout_box.GetBaselineOfLastLine(record.baseline);
}

UniquePtr<LayoutBox> FormattingContext::FormatIndependentByType(ContainerBox* parent_container, Element* element, const Box* override_initial_box,
	FormattingContextType backup_context)
{
	RMLUI_ZoneScopedC(0xAFAFAF);
	using namespace Style;

	if (element->IsReplaced())
		return ReplacedFormattingContext::Format(parent_container, element, override_initial_box);

	FormattingContextType type = backup_context;

	auto& computed = element->GetComputedValues();
	const Display display = computed.display();
	if (display == Display::Flex || display == Display::InlineFlex)
	{
		type = FormattingContextType::Flex;
	}
	else if (display == Display::Table || display == Display::InlineTable)
	{
		type = FormattingContextType::Table;
	}
	else if (display == Display::InlineBlock || display == Display::FlowRoot || display == Display::TableCell || computed.float_() != Float::None ||
		computed.position() == Position::Absolute || computed.position() == Position::Fixed || computed.overflow_x() != Overflow::Visible ||
		computed.overflow_y() != Overflow::Visible || !element->GetParentNode() || element->GetParentNode()->GetDisplay() == Display::Flex)
	{
		type = FormattingContextType::Block;
	}

	switch (type)
	{
	case FormattingContextType::Block: return BlockFormattingContext::Format(parent_container, element, override_initial_box);
	case FormattingContextType::Table: return TableFormattingContext::Format(parent_container, element, override_initial_box);
	case FormattingContextType::Flex: return FlexFormattingContext::Format(parent_container, element, override_initial_box);
	case FormattingContextType::None: break;
	}

	return nullptr;
}

} // namespace Rml
