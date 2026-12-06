#pragma once

#include "../../../Include/RmlUi/Core/Box.h"
#include "../../../Include/RmlUi/Core/Types.h"
#include "FormattingContext.h"

namespace Rml {

/*
    VaCuus patch #25 (VENDORED_TAG.txt). What a `layout-boundary: on` element was formatted against in the last
    pass, and what its parent read back. Inputs let the boundary be formatted again on its own; outputs say whether
    anything outside it could have seen a difference.
*/
struct LayoutBoundaryRecord {
	// ElementDocument::layout_generation at the time of recording. Stale means the boundary was not formatted in the
	// last full pass (hidden, or not an independent formatting context), so its inputs are unknown.
	uint32_t generation = 0;

	// Inputs: FormattingContext::FormatIndependent's arguments, the containing block already resolved against the
	// parent container (LayoutDetails::GetContainingBlock, scrollbars subtracted).
	Vector2f containing_block;
	bool has_override_box = false;
	Box override_box;
	FormattingContextType backup_context = FormattingContextType::Block;

	// Outputs: what the containing block reads back from an absolutely positioned element and its layout box. No
	// shrink-to-fit width: only in-flow children are asked for one, and asking a flex container re-formats its whole
	// subtree in a measuring root (ContainerBox.cpp:263-270, FlexFormattingContext.cpp:95-113), after the real layout.
	Box box;
	Vector2f visible_overflow_size;
	bool has_baseline = false;
	float baseline = 0.f;

	bool SameOutputs(const LayoutBoundaryRecord& other) const
	{
		return box == other.box && visible_overflow_size == other.visible_overflow_size && has_baseline == other.has_baseline &&
			(!has_baseline || baseline == other.baseline);
	}
};

} // namespace Rml
