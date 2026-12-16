#include "GridFormattingContext.h"
#include "../../../Include/RmlUi/Core/ComputedValues.h"
#include "../../../Include/RmlUi/Core/Context.h"
#include "../../../Include/RmlUi/Core/ElementDocument.h"
#include "../../../Include/RmlUi/Core/ElementScroll.h"
#include "../../../Include/RmlUi/Core/Profiling.h"
#include "../PropertyParserCalc.h"
#include "ContainerBox.h"
#include "LayoutDetails.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace Rml {
namespace {

using Text = std::string_view;
constexpr int MaxTracks = 1024;

Text Trim(Text text)
{
	while (!text.empty() && StringUtilities::IsWhitespace(text.front()))
		text.remove_prefix(1);
	while (!text.empty() && StringUtilities::IsWhitespace(text.back()))
		text.remove_suffix(1);
	return text;
}

// Function arguments can contain whitespace and commas of their own.
Text Take(Text& text, char delimiter = ' ')
{
	int depth = 0;
	for (size_t i = 0; i < text.size(); ++i)
	{
		const char c = text[i];
		if (c == '(')
			++depth;
		if (c == ')')
			--depth;
		if (depth == 0 && (delimiter == ' ' ? StringUtilities::IsWhitespace(c) : c == delimiter))
		{
			Text result = Trim(text.substr(0, i));
			text = Trim(text.substr(i + 1));
			return result;
		}
	}
	Text result = text;
	text = {};
	return result;
}

bool PositiveInteger(Text text, int& result)
{
	int n = 0;
	for (char c : text)
	{
		if (c < '0' || c > '9')
			return false;
		n = n * 10 + c - '0';
		if (n > MaxTracks)
			return false;
	}
	result = n;
	return n > 0;
}

struct Placement {
	int start = -1;
	int span = 1;
};

bool IsName(Text name)
{
	if (name.empty() || name == "span" || name == "auto" || name == "none" || name == "initial" || name == "inherit" || name == "unset")
		return false;
	if (name.front() == '-')
		name.remove_prefix(1);
	if (name.empty() || (name.front() >= '0' && name.front() <= '9'))
		return false;
	for (char c : name)
		if (!(c == '-' || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')))
			return false;
	return true;
}

bool ReadRow(Text& text, Text& row)
{
	if (text.empty() || (text.front() != '"' && text.front() != '\''))
		return false;
	const size_t end = text.find(text.front(), 1);
	if (end == Text::npos)
		return false;
	row = Trim(text.substr(1, end - 1));
	text = Trim(text.substr(end + 1));
	return !row.empty();
}

using LineNames = UnorderedMap<String, int>;

struct Areas {
	struct Area {
		int start[2] = {MaxTracks, MaxTracks};
		int end[2] = {};
		int count = 0;
	};
	UnorderedMap<String, Area> names;
	int size[2] = {};

	bool Parse(Text text)
	{
		if (text == "none")
			return true;
		while (!text.empty())
		{
			Text row;
			if (!ReadRow(text, row) || size[1] == MaxTracks)
				return false;
			int column = 0;
			while (!row.empty())
			{
				if (++column > MaxTracks)
					return false;
				const Text name = Take(row);
				if (name.find_first_not_of('.') == Text::npos)
					continue;
				if (!IsName(name))
					return false;
				auto& area = names[String(name)];
				area.start[0] = Math::Min(area.start[0], column - 1);
				area.start[1] = Math::Min(area.start[1], size[1]);
				area.end[0] = Math::Max(area.end[0], column);
				area.end[1] = size[1] + 1;
				++area.count;
			}
			if (size[0] && size[0] != column)
				return false;
			size[0] = column;
			++size[1];
		}
		// Each cell has just one name. Filling its bounding rectangle proves
		// the named region has neither holes nor disconnected pieces.
		for (const auto& pair : names)
		{
			const auto& area = pair.second;
			if (area.count != (area.end[0] - area.start[0]) * (area.end[1] - area.start[1]))
				return false;
		}
		return size[1] != 0;
	}
};

bool ReadLine(Text text, int explicit_tracks, int& line, int& span)
{
	if (text == "auto" || IsName(text))
		return true;
	if (text.empty())
		return false;
	const bool negative = text.front() == '-';
	if (negative)
		text.remove_prefix(1);
	if (!negative && text.substr(0, 4) == "span")
		return Take(text) == "span" && PositiveInteger(text, span);
	int value;
	if (!PositiveInteger(text, value))
		return false;
	line = negative ? Math::Max(0, explicit_tracks + 1 - value) : value - 1;
	return true;
}

Placement PlacementFor(Text first, Text last, int explicit_tracks, const Areas& areas, const LineNames& lines, int axis)
{
	auto resolve = [&](Text token, bool ending, int& span) {
		int line = -1;
		if (IsName(token))
		{
			const String name(token);
			if (auto area = areas.names.find(name); area != areas.names.end())
				return ending ? area->second.end[axis] : area->second.start[axis];
			if (auto it = lines.find(name); it != lines.end())
				return it->second;
		}
		else
			ReadLine(token, explicit_tracks, line, span);
		return line;
	};
	int left_span = 0, right_span = 0;
	int start = resolve(first, false, left_span);
	int end = resolve(last, true, right_span);
	int span = Math::Max(1, left_span ? left_span : right_span);
	if (end >= 0)
	{
		if (start < 0)
			start = Math::Max(0, end - span);
		if (end < start)
			std::swap(start, end);
		span = Math::Max(1, end - start);
	}
	if (Math::Max(start, 0) + span > MaxTracks)
		return {};
	return {start, span};
}

enum class Sizing { Fixed, Auto, Fraction, MinContent, MaxContent };
struct Track {
	Sizing sizing = Sizing::Auto;
	Sizing minimum = Sizing::Fixed;
	float size = 0;
	float fraction = 0;
	float growth_limit = -1;
	float offset = 0;
	bool collapse = false;
};

struct TrackParser {
	CalcMetrics metrics;
	float available = -1;
	float gap = 0;

	bool ParseTrack(Text text, Track& track, bool allow_minmax = true) const
	{
		if (text.empty())
			return false;
		if (text == "auto")
			return true;
		if (text == "min-content" || text == "max-content")
		{
			track.sizing = (text == "min-content" ? Sizing::MinContent : Sizing::MaxContent);
			return true;
		}
		if (allow_minmax && text.substr(0, 7) == "minmax(" && text.back() == ')')
		{
			text = Trim(text.substr(7, text.size() - 8));
			Track minimum;
			if (!ParseTrack(Take(text, ','), minimum, false) || minimum.sizing == Sizing::Fraction ||
				!ParseTrack(text, track, false) || (text != "auto" && track.sizing != Sizing::MinContent &&
					track.sizing != Sizing::MaxContent && track.sizing != Sizing::Fraction))
				return false;
			if (minimum.sizing == Sizing::MinContent || minimum.sizing == Sizing::MaxContent)
				track.minimum = minimum.sizing;
			if (track.sizing == Sizing::MaxContent && minimum.sizing != Sizing::MaxContent)
			{
				track.minimum = minimum.sizing;
				track.growth_limit = minimum.size;
			}
			track.size = Math::Max(track.size, minimum.size);
			return true;
		}
		if (text.size() > 2 && text.substr(text.size() - 2) == "fr")
		{
			const String number(text.substr(0, text.size() - 2));
			char* end = nullptr;
			track.fraction = std::strtof(number.c_str(), &end);
			track.sizing = Sizing::Fraction;
			return end == number.c_str() + number.size() && track.fraction >= 1e-6f && track.fraction <= 1e6f;
		}

		Style::LengthPercentage length;
		const bool calculated = text.substr(0, 5) == "calc(";
		if (!calculated && text.find_first_of("()*/") != Text::npos)
			return false;
		if (text != "0" && !ParseCalculatedLength(calculated ? String(text) : "calc(" + String(text) + ")", metrics, length))
			return false;
		// During validation percentages have no base yet. Reject a negative literal before
		// treating an indefinite percentage as auto. calc() clamps at used-value time.
		if (!calculated && length.value < 0.f)
			return false;
		if (length.type == Style::LengthPercentage::Percentage && available < 0)
			return true;
		track.sizing = Sizing::Fixed;
		track.size = ResolveValue(length, available);
		if (calculated)
			track.size = Math::Max(0.f, track.size);
		return track.size >= 0.f && std::isfinite(track.size);
	}

	bool ParseList(Text text, Vector<Track>& tracks, bool implicit = false, LineNames* names = nullptr) const
	{
		if (text == "none" && !implicit)
			return true;
		if (text.empty())
			return false;

		while (!text.empty())
		{
			if (!implicit && text.front() == '[')
			{
				const size_t end = text.find(']');
				if (end == Text::npos)
					return false;
				Text group = Trim(text.substr(1, end - 1));
				if (group.empty())
					return false;
				while (!group.empty())
				{
					const Text name = Take(group);
					if (!IsName(name))
						return false;
					if (names)
						names->emplace(String(name), int(tracks.size()));
				}
				text = Trim(text.substr(end + 1));
				continue;
			}
			const Text token = Take(text);
			if (!implicit && token.substr(0, 7) == "repeat(" && token.back() == ')')
			{
				Text args = Trim(token.substr(7, token.size() - 8));
				const Text amount = Take(args, ',');
				if (args.empty())
					return false;
				Vector<Track> group;
				while (!args.empty())
				{
					if (group.size() >= MaxTracks)
						return false;
					group.emplace_back();
					if (!ParseTrack(Take(args), group.back()))
						return false;
				}

				int repetitions;
				if (amount == "auto-fill" || amount == "auto-fit")
				{
					// A single repeated track with a definite minimum gives an unambiguous fit count.
					if (!tracks.empty() || !text.empty() || group.size() != 1 || group[0].size <= 0.f)
						return false;
					group[0].collapse = amount == "auto-fit";
					repetitions = int(Math::Clamp((available + gap) / (group[0].size + gap), 1.f, float(MaxTracks)));
				}
				else if (!PositiveInteger(amount, repetitions))
					return false;
				if (tracks.size() + repetitions * group.size() > MaxTracks)
					return false;
				for (int i = 0; i < repetitions; ++i)
					tracks.insert(tracks.end(), group.begin(), group.end());
			}
			else
			{
				if (tracks.size() >= MaxTracks)
					return false;
				tracks.emplace_back();
				if (!ParseTrack(token, tracks.back()))
					return false;
			}
		}
		return !tracks.empty();
	}
};

String ReadString(Element* element, PropertyId id)
{
	const Property* p = element->GetProperty(id);
	return p ? p->Get<String>() : String();
}

int ReadKeyword(Element* element, PropertyId id, int fallback = 0)
{
	const Property* p = element->GetProperty(id);
	return p ? p->Get<int>() : fallback;
}

struct Item {
	Element* element;
	Placement position[2];
	UniquePtr<LayoutBox> measured;
};

struct Axis {
	Vector<Track> tracks;
	Vector<Track> implicit;
	LineNames lines;
	float gap = 0;
	float available = -1;
	float used = 0;

	void Init(Element* element, CalcMetrics metrics, int axis, float size, float spacing)
	{
		available = size;
		gap = Math::Max(0.f, spacing);
		const TrackParser parser{metrics, available, gap};
		if (!parser.ParseList(ReadString(element, axis ? PropertyId::GridTemplateRows : PropertyId::GridTemplateColumns), tracks, false, &lines))
		{
			tracks.clear();
			lines.clear();
		}
		if (!parser.ParseList(ReadString(element, axis ? PropertyId::GridAutoRows : PropertyId::GridAutoColumns), implicit, true))
			implicit = {Track{}};
	}

	void Extend(int size)
	{
		const size_t explicit_count = tracks.size();
		for (int i = int(explicit_count); i < size; ++i)
			tracks.push_back(implicit[(i - explicit_count) % implicit.size()]);
	}

	// One measurement per spanning item. An unconstrained fractional
	// track takes the remaining space once the other tracks are sized.
	Sizing Contribution(Placement p) const
	{
		Sizing result = Sizing::Fixed;
		for (int i = p.start; i < p.start + p.span; ++i)
		{
			const Track& t = tracks[i];
			if (t.sizing == Sizing::Fraction && t.minimum == Sizing::Fixed && available >= 0)
				return Sizing::Fixed;
			if (t.sizing == Sizing::MaxContent || t.minimum == Sizing::MaxContent)
				result = Sizing::MaxContent;
			else if (result != Sizing::MaxContent && (t.sizing == Sizing::MinContent || t.minimum == Sizing::MinContent))
				result = Sizing::MinContent;
			else if (result == Sizing::Fixed && t.sizing != Sizing::Fixed)
				result = Sizing::Auto;
		}
		return result;
	}

	void Contribute(Placement p, float extent)
	{
		float remaining = extent - (p.span - 1) * gap;
		int growers = 0;
		for (int i = p.start; i < p.start + p.span; ++i)
		{
			remaining -= tracks[i].size;
			if (tracks[i].sizing != Sizing::Fixed)
				++growers;
		}
		if (remaining > 0.f && growers)
			for (int i = p.start; i < p.start + p.span; ++i)
				if (tracks[i].sizing != Sizing::Fixed)
					tracks[i].size += remaining / growers;
	}

	void Resolve()
	{
		float free_space = available;
		float factors = 0;
		float fraction = 0;
		int count = 0, auto_count = 0;

		for (Track& track : tracks)
		{
			if (track.collapse)
			{
				track.size = 0;
				continue;
			}
			if (count++)
				free_space -= gap;
			if (track.sizing == Sizing::Fraction)
			{
				factors += track.fraction;
				fraction = Math::Max(fraction, track.size / track.fraction);
			}
			else
			{
				free_space -= track.size;
				if (track.sizing == Sizing::Auto)
					++auto_count;
			}
		}

		// In minmax(..., max-content) the preferred width is a ceiling.
		// Grow these tracks equally until each reaches its cap, then pass
		// remaining space to flexible or auto tracks.
		float room = free_space;
		for (const Track& track : tracks)
			if (!track.collapse && track.sizing == Sizing::Fraction)
				room -= track.size;
		for (int pass = 0; (room > 0.f || available < 0.f) && pass < count; ++pass)
		{
			int growing = 0;
			for (const Track& track : tracks)
				if (!track.collapse && track.growth_limit > track.size)
					++growing;
			if (!growing)
				break;
			const float share = room / growing;
			for (Track& track : tracks)
			{
				if (track.collapse || track.growth_limit <= track.size)
					continue;
				const float remaining = track.growth_limit - track.size;
				const float growth = available < 0.f ? remaining : Math::Min(remaining, share);
				track.size += growth;
				free_space -= growth;
				room -= growth;
			}
		}

		const float stretch = (auto_count && factors == 0.f ? Math::Max(0.f, free_space) / auto_count : 0.f);
		if (available >= 0.f && factors > 0.f)
		{
			// A minmax() track that hits its minimum stops sharing the remaining fraction space.
			for (;;)
			{
				fraction = Math::Max(0.f, free_space) / Math::Max(1.f, factors);
				bool frozen = false;
				for (Track& track : tracks)
				{
					if (!track.collapse && track.sizing == Sizing::Fraction && track.size > fraction * track.fraction)
					{
						free_space -= track.size;
						factors -= track.fraction;
						track.sizing = Sizing::Fixed;
						frozen = true;
					}
				}
				if (!frozen)
					break;
			}
		}

		bool first = true;
		for (Track& track : tracks)
		{
			if (track.collapse)
				continue;
			if (!first)
				used += gap;
			first = false;
			track.offset = used;
			if (track.sizing == Sizing::Auto)
				track.size += stretch;
			else if (track.sizing == Sizing::Fraction)
				track.size = fraction * track.fraction;
			used += track.size;
		}
	}

	float Extent(Placement p) const
	{
		const auto& last = tracks[p.start + p.span - 1];
		return last.offset + last.size - tracks[p.start].offset;
	}
};

// A column-first grid is a transposed row-first grid. Reserve definite areas before
// placing the remaining children so a later pinned item never displaces an earlier one.
void Place(Vector<Item>& items, Axis* axes, int flow)
{
	const int minor = flow >= 2 ? 1 : 0;
	const int major = 1 - minor;
	const bool dense = (flow & 1) != 0;
	int width = int(axes[minor].tracks.size());
	int height = int(axes[major].tracks.size());
	using Cells = std::bitset<MaxTracks>;
	Vector<Cells> occupied;

	for (Item& item : items)
	{
		const Placement x = item.position[minor];
		width = Math::Max(width, Math::Max(x.start, 0) + x.span);
	}

	int cursor_x = 0, cursor_y = 0;
	for (int phase = 0; phase < 3; ++phase)
	{
		for (Item& item : items)
		{
			Placement& x = item.position[minor];
			Placement& y = item.position[major];
			const bool fixed_x = x.start >= 0;
			const bool fixed_y = y.start >= 0;
			if ((fixed_y ? (fixed_x ? 0 : 1) : 2) != phase)
				continue;
			const Cells shape = Cells().set() >> (MaxTracks - x.span);
			if (dense || fixed_y)
				cursor_x = cursor_y = 0;
			if (fixed_y)
				cursor_y = y.start;
			if (fixed_x)
			{
				if (!fixed_y && x.start < cursor_x)
					++cursor_y;
				cursor_x = x.start;
			}
			auto fits = [&] {
				const Cells mask = shape << cursor_x;
				for (int row = cursor_y; row < Math::Min(int(occupied.size()), cursor_y + y.span); ++row)
					if ((occupied[row] & mask).any())
						return false;
				return true;
			};
			if (!(fixed_x && fixed_y))
			{
				while (!fits())
				{
					if (fixed_x)
						++cursor_y;
					else if (++cursor_x + x.span > (fixed_y ? MaxTracks : width))
					{
						cursor_x = 0;
						++cursor_y;
					}
				}
			}
			x.start = cursor_x;
			y.start = cursor_y;
			width = Math::Max(width, x.start + x.span);
			height = Math::Max(height, y.start + y.span);
			if (int(occupied.size()) < y.start + y.span)
				occupied.resize(y.start + y.span);
			const Cells mask = shape << x.start;
			for (int row = y.start; row < y.start + y.span; ++row)
				occupied[row] |= mask;
			if (fixed_y)
				cursor_x = cursor_y = 0;
		}
	}
	axes[minor].Extend(width);
	axes[major].Extend(height);
	for (const Item& item : items)
		for (int axis = 0; axis < 2; ++axis)
		{
			const Placement p = item.position[axis];
			for (int j = p.start; j < p.start + p.span; ++j)
				axes[axis].tracks[j].collapse = false;
		}
}

enum class Alignment { Start, End, Center, Stretch };

Alignment GetAlignment(Element* item, Element* container, int axis)
{
	if (!axis)
	{
		const int self = ReadKeyword(item, PropertyId::JustifySelf, 4);
		return Alignment(self == 4 ? ReadKeyword(container, PropertyId::JustifyItems, 3) : self);
	}
	const auto self = item->GetComputedValues().align_self();
	const auto align = self == Style::AlignSelf::Auto ? container->GetComputedValues().align_items() : Style::AlignItems(int(self) - 1);
	switch (align)
	{
	case Style::AlignItems::FlexEnd: return Alignment::End;
	case Style::AlignItems::Center: return Alignment::Center;
	case Style::AlignItems::Stretch: return Alignment::Stretch;
	default: return Alignment::Start;
	}
}

float Offset(float extra, Alignment align)
{
	if (align == Alignment::Center)
		return extra * .5f;
	if (align == Alignment::End)
		return extra;
	return 0.f;
}

Box MakeBox(Element* item, Vector2f area, Alignment horizontal, Alignment vertical)
{
	Box box;
	LayoutDetails::BuildBox(box, area, item, BuildBoxMode::UnalignedBlock);
	Vector2f content = box.GetSize();
	const ComputedValues& computed = item->GetComputedValues();
	float minimum, maximum;
	if (content.x < 0.f)
	{
		LayoutDetails::GetMinMaxWidth(minimum, maximum, computed, box, area.x);
		content.x = area.x - box.GetSizeAcross(BoxDirection::Horizontal, BoxArea::Margin, BoxArea::Padding);
		if (horizontal != Alignment::Stretch)
			content.x = Math::Min(content.x, LayoutDetails::GetShrinkToFitWidth(item, area));
		content.x = Math::Clamp(content.x, minimum, Math::Max(minimum, maximum));
	}
	if (content.y < 0.f && area.y >= 0.f && vertical == Alignment::Stretch)
	{
		LayoutDetails::GetMinMaxHeight(minimum, maximum, computed, box, area.y);
		content.y = Math::Clamp(area.y - box.GetSizeAcross(BoxDirection::Vertical, BoxArea::Margin, BoxArea::Padding),
			minimum, Math::Max(minimum, maximum));
	}
	box.SetContent(content);
	return box;
}

struct Result {
	Vector2f visible;
	Vector2f scrollable;
	float height = 0;
	float baseline = 0;
};

Result Arrange(GridContainer* container, Vector2f available)
{
	Element* grid = container->GetElement();
	const ComputedValues& computed = grid->GetComputedValues();
	Context* context = grid->GetContext();
	ElementDocument* document = grid->GetOwnerDocument();
	const CalcMetrics metrics{computed.font_size(), document ? document->GetComputedValues().font_size() : computed.font_size(),
		context ? context->GetDensityIndependentPixelRatio() : 1.f, context ? Vector2f(context->GetDimensions()) : available};

	Axis axes[2];
	Axis& columns = axes[0];
	Axis& rows = axes[1];
	columns.Init(grid, metrics, 0, available.x, ResolveValue(computed.column_gap(), available.x));
	rows.Init(grid, metrics, 1, available.y, ResolveValue(computed.row_gap(), Math::Max(0.f, available.y)));
	Areas areas;
	if (areas.Parse(ReadString(grid, PropertyId::GridTemplateAreas)))
	{
		for (int axis = 0; axis < 2; ++axis)
		{
			axes[axis].Extend(areas.size[axis]);
			for (const auto& pair : areas.names)
			{
				axes[axis].lines.emplace(pair.first + "-start", pair.second.start[axis]);
				axes[axis].lines.emplace(pair.first + "-end", pair.second.end[axis]);
			}
		}
	}
	Vector<Item> items;
	items.reserve(grid->GetNumChildren());
	for (int i = 0; i < grid->GetNumChildren(); ++i)
	{
		Element* child = grid->GetChild(i);
		if (child->GetDisplay() == Style::Display::None)
			continue;
		if (child->GetPosition() == Style::Position::Absolute || child->GetPosition() == Style::Position::Fixed)
		{
			LayoutDetails::GetContainingBlock(container, child->GetPosition()).container->AddAbsoluteElement(child, {}, grid);
			continue;
		}
		if (child->GetPosition() == Style::Position::Relative)
			container->AddRelativeElement(child);
		Item item{child, {}, nullptr};
		item.position[0] = PlacementFor(ReadString(child, PropertyId::GridColumnStart), ReadString(child, PropertyId::GridColumnEnd),
			int(columns.tracks.size()), areas, columns.lines, 0);
		item.position[1] = PlacementFor(ReadString(child, PropertyId::GridRowStart), ReadString(child, PropertyId::GridRowEnd),
			int(rows.tracks.size()), areas, rows.lines, 1);
		items.push_back(std::move(item));
	}
	Place(items, axes, ReadKeyword(grid, PropertyId::GridAutoFlow));

	// Resolve columns before measuring rows. The number of text lines depends on the
	// final column width. Spanning children contribute only the space still missing.
	// A lone auto column stretches to the available block width. Measuring its
	// subtree first would recurse into every nested grid a second time.
	const bool fill_width = columns.tracks.size() == 1 && columns.tracks[0].sizing == Sizing::Auto &&
		columns.tracks[0].minimum == Sizing::Fixed && grid->GetDisplay() == Style::Display::Grid;
	for (int pass = 0; !fill_width && pass < 2; ++pass)
		for (const Item& item : items)
		{
			const Placement column = item.position[0];
			if ((column.span > 1) != (pass == 1))
				continue;
			const Sizing contribution = columns.Contribution(column);
			if (contribution == Sizing::Fixed)
				continue;

			Box box;
			LayoutDetails::BuildBox(box, available, item.element, BuildBoxMode::UnalignedBlock);
			using Constraint = LayoutDetails::WidthConstraint;
			const Constraint constraint = contribution == Sizing::MinContent ? Constraint::MinContent :
				contribution == Sizing::MaxContent ? Constraint::MaxContent : Constraint::Fit;
			const float width = box.GetSize().x < 0 ? LayoutDetails::GetShrinkToFitWidth(item.element, available, constraint) : box.GetSize().x;
			const float edges = box.GetSizeAcross(BoxDirection::Horizontal, BoxArea::Margin, BoxArea::Padding);
			Track& track = columns.tracks[column.start];
			if (column.span == 1 && track.growth_limit >= 0.f)
			{
				track.growth_limit = Math::Max(track.growth_limit, width + edges);
				if (track.minimum != Sizing::Fixed)
				{
					const float minimum = box.GetSize().x < 0 ?
						LayoutDetails::GetShrinkToFitWidth(item.element, available, Constraint::MinContent) : box.GetSize().x;
					track.size = Math::Max(track.size, minimum + edges);
				}
			}
			else
				columns.Contribute(column, width + edges);
		}

	columns.Resolve();
	container->intrinsic_width = columns.used;
	for (int pass = 0; pass < 2; ++pass)
		for (Item& item : items)
		{
			const Placement row = item.position[1];
			if ((row.span > 1) != (pass == 1) || rows.Contribution(row) == Sizing::Fixed)
				continue;
			Element* child = item.element;
			const Box box = MakeBox(child, {columns.Extent(item.position[0]), -1.f}, GetAlignment(child, grid, 0), Alignment::Start);
			if (box.GetSize().y < 0)
			{
				item.measured = FormattingContext::FormatIndependent(container, child, &box, FormattingContextType::Block);
				rows.Contribute(row, child->GetBox().GetSize(BoxArea::Margin).y);
			}
			else
				rows.Contribute(row, box.GetSize(BoxArea::Margin).y);
		}
	rows.Resolve();

	Result result;
	result.height = rows.used;
	result.scrollable = {columns.used, rows.used};
	bool baseline_set = false;
	for (Item& item : items)
	{
		Element* child = item.element;
		const Vector2f area(columns.Extent(item.position[0]), rows.Extent(item.position[1]));
		const Alignment horizontal = GetAlignment(child, grid, 0);
		const Alignment vertical = GetAlignment(child, grid, 1);
		const Box box = MakeBox(child, area, horizontal, vertical);
		// In a natural-height row the measurement is often already the final layout.
		// Avoid exponential reformatting of single-child grids nested in auto rows.
		UniquePtr<LayoutBox> layout = std::move(item.measured);
		if (!layout || child->GetBox().GetSize() != box.GetSize() || child->GetComputedValues().height().type != Style::LengthPercentageAuto::Auto)
			layout = FormattingContext::FormatIndependent(container, child, &box, FormattingContextType::Block);

		const Box& final_box = child->GetBox();
		const Vector2f remaining = area - final_box.GetSize(BoxArea::Margin);
		const Vector2f offset(columns.tracks[item.position[0].start].offset + Offset(remaining.x, horizontal) + final_box.GetEdge(BoxArea::Margin, BoxEdge::Left),
			rows.tracks[item.position[1].start].offset + Offset(remaining.y, vertical) + final_box.GetEdge(BoxArea::Margin, BoxEdge::Top));
		child->SetOffset(container->box.GetPosition() + offset, grid);
		if (!baseline_set && layout->GetBaselineOfLastLine(result.baseline))
		{
			result.baseline += container->box.GetPosition().y + offset.y;
			baseline_set = true;
		}
		result.visible = Math::Max(result.visible, offset + layout->GetVisibleOverflowSize());
		result.scrollable = Math::Max(result.scrollable, offset + final_box.GetSize(BoxArea::Border) +
			Vector2f(final_box.GetEdge(BoxArea::Margin, BoxEdge::Right), final_box.GetEdge(BoxArea::Margin, BoxEdge::Bottom)));
	}
	return result;
}

} // namespace

bool PropertyParserGrid::ExpandShorthand(ShorthandId id, const String& value, StringList& values)
{
	Text text = Trim(value);
	if (text.empty() || text.back() == '/')
		return false;
	if (id == ShorthandId::GridTemplate || id == ShorthandId::Grid)
	{
		values = {"none", "none", "none"};
		if (text != "none")
		{
			Text rows = Take(text, '/');
			if (rows.empty())
				return false;
			if (id == ShorthandId::Grid && !text.empty())
			{
				// The auto-flow side sizes implicit tracks. The opposite side
				// defines the explicit template which controls wrapping.
				for (int axis = 0; axis < 2; ++axis)
				{
					Text rest = axis ? text : rows;
					Text token = Take(rest);
					const bool dense_first = token == "dense";
					if (dense_first)
						token = Take(rest);
					if (token != "auto-flow")
						continue;
					Text tail = rest;
					const bool dense_last = Take(tail) == "dense";
					if (dense_first && dense_last)
						return false;
					if (dense_last)
						rest = tail;
					values[axis ? 1 : 2] = String(axis ? rows : text);
					values.insert(values.end(), {"auto", "auto", axis ? "column" : "row"});
					if (dense_first || dense_last)
						values[5] += " dense";
					if (!rest.empty())
						values[axis ? 4 : 3] = String(rest);
					return true;
				}
			}
			if (!text.empty())
				values[2] = String(text);
			if (rows.front() == '"' || rows.front() == '\'')
			{
				String matrix, sizes;
				while (!rows.empty())
				{
					Text row;
					if (!ReadRow(rows, row))
						return false;
					if (!matrix.empty())
					{
						matrix += ' ';
						sizes += ' ';
					}
					matrix += '"' + String(row) + '"';
					sizes += rows.empty() || rows.front() == '"' || rows.front() == '\'' ? "auto" : String(Take(rows));
				}
				values[0] = std::move(matrix);
				values[1] = std::move(sizes);
			}
			else
			{
				if (text.empty())
					return false;
				values[1] = String(rows);
			}
		}
		if (id == ShorthandId::Grid)
			values.insert(values.end(), {"auto", "auto", "row"});
		return true;
	}

	const size_t count = (id == ShorthandId::GridArea ? 4 : 2);
	const size_t axes = count / 2;
	while (!text.empty())
	{
		if (values.size() == count)
			return false;
		values.emplace_back(Take(text, '/'));
	}
	// A single custom identifier names all edges of its area. Numeric
	// starts only name their own edge, leaving the opposite edge auto.
	while (values.size() < count)
	{
		const auto& original = values[values.size() < axes ? 0 : values.size() - axes];
		values.push_back(IsName(original) ? original : "auto");
	}
	for (size_t i = 0; i < axes; ++i)
	{
		int start = -1, end = -1, left_span = 0, right_span = 0;
		if (!ReadLine(values[i], 0, start, left_span) || !ReadLine(values[i + axes], 0, end, right_span) ||
			(left_span && right_span) || (start >= 0 && start + right_span > MaxTracks))
			return false;
	}
	return true;
}

bool PropertyParserGrid::ParseValue(Property& property, const String& value, const ParameterMap& parameters) const
{
	const Text text = Trim(value);
	if (parameters.count("line"))
	{
		int line = -1, span = 0;
		if (!ReadLine(text, 0, line, span))
			return false;
	}
	else if (parameters.count("areas"))
	{
		if (!Areas{}.Parse(text))
			return false;
	}
	else
	{
		Vector<Track> tracks;
		if (!TrackParser{}.ParseList(text, tracks, parameters.count("implicit") > 0))
			return false;
	}
	property.value = String(text);
	property.unit = Unit::STRING;
	return true;
}

bool GridContainer::Close(Vector2f visible, Vector2f scrollable, const Box& sized_box, float baseline)
{
	if (!SubmitBox(visible, scrollable, sized_box, -1.f))
		return false;
	ClosePositionedElements();
	SubmitElementLayout();
	SetElementBaseline(sized_box.GetSize(BoxArea::Border).y + sized_box.GetEdge(BoxArea::Margin, BoxEdge::Bottom) - baseline);
	return true;
}

String GridContainer::DebugDumpTree(int depth) const
{
	return String(depth * 2, ' ') + "GridContainer | " + LayoutDetails::GetDebugElementName(element);
}

UniquePtr<LayoutBox> GridFormattingContext::Format(ContainerBox* parent_container, Element* element, const Box* override_initial_box)
{
	RMLUI_ZoneScopedC(0x55AABB);
	auto container = MakeUnique<GridContainer>(element, parent_container);
	const Vector2f containing = LayoutDetails::GetContainingBlock(parent_container, element->GetPosition()).size;
	Box& box = container->box;
	if (override_initial_box)
		box = *override_initial_box;
	else
		LayoutDetails::BuildBox(box, containing, element);

	container->ResetScrollbars(box);
	float minimum, maximum;
	LayoutDetails::GetDefiniteMinMaxHeight(minimum, maximum, element->GetComputedValues(), box, containing.y);
	const bool auto_height = box.GetSize().y < 0.f;
	for (int iteration = 0; iteration < 3; ++iteration)
	{
		ElementScroll* scroll = element->GetElementScroll();
		const Vector2f scrollbars(scroll->GetScrollbarSize(ElementScroll::VERTICAL), scroll->GetScrollbarSize(ElementScroll::HORIZONTAL));
		Vector2f available = Math::Max(box.GetSize() - scrollbars, Vector2f(0.f));
		if (auto_height)
			available.y = -1.f;
		Result result = Arrange(container.get(), available);
		if (auto_height && !container->CatchOverflow(result.visible, result.scrollable, box, maximum))
			continue;

		Box sized = box;
		if (auto_height)
			sized.SetContent({box.GetSize().x, Math::Clamp(result.height + scrollbars.y, minimum, Math::Max(minimum, maximum))});
		if (container->Close(result.visible, result.scrollable, sized, result.baseline))
			break;
	}
	return container;
}

} // namespace Rml
