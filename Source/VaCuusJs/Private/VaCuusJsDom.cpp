// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

/*
 * The DOM facade over Rml::Element (M4 Task 4, spec 3.9): identity-cached
 * wrappers, ElementPtr ownership for detached nodes, and a surface whose every
 * method opens with the dead-check -- a handle whose element got removed simply
 * goes dead: methods return null/false/undefined, never throw (the hud demo's
 * founding rule, hud-demo VacuusJs.cpp:1-3). Listeners and events are M4
 * Task 5, deliberately absent here. M5 Task 1 grew the surface to what stock
 * preact 10.29.7 actually touches -- text nodes (with the binding-scanner
 * bypass), traversal, discrimination, createElementNS, attributes, the style
 * camelCase mapping -- each member gated on an E-P experiment observation
 * (docs/research/m5-api-notes/ep-observations.md).
 *
 * Split out of VaCuusJsViewContext.cpp for size only -- everything in this file
 * is FVaCuusJsViewContext (plus the shared finalizer), running on whatever
 * thread owns the host: the VaCuus UI thread in production, the automation
 * thread in library tests. RmlUi-touching calls only ever arrive here with a
 * live Rml world on this same thread (the facade tests boot the real UI thread
 * for exactly that reason).
 */

#include "VaCuusJsViewContext.h"

#include "VaCuusJs.h"
#include "VaCuusJsDomHandle.h"
#include "VaCuusJsRuntime.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/ScrollTypes.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/Variant.h>

#include <cstring>

namespace VaCuusJsDomInternal
{
//~ Magic values for the thunk families (int16_t in JSCFunctionListEntry, so
//~ plain enums, not enum classes).
enum EStringProp : int32
{
	PropId = 0,
	PropTagName,
	PropInnerRML
};

enum EQueryOp : int32
{
	QuerySelector = 0,
	QuerySelectorAll,
	Closest
};

enum EAttributeOp : int32
{
	AttrGet = 0,
	AttrSet,
	AttrRemove
};

enum EInsertOp : int32
{
	InsertAppend = 0,
	InsertBeforeRef
};

enum EClassListOp : int32
{
	ClassAdd = 0,
	ClassRemove,
	ClassToggle,
	ClassContains
};

enum EStyleOp : int32
{
	StyleGet = 0,
	StyleSet,
	StyleRemove
};

enum ECreateOp : int32
{
	CreateTag = 0,	  // createElement(tag)
	CreateTagNS		  // createElementNS(ns, tag) -- ns ignored, tag shifts one right
};

enum ENodeStep : int32
{
	NodeFirstChild = 0,
	NodeLastChild,
	NodeNextSibling,
	NodePreviousSibling
};

enum EChildList : int32
{
	ChildListElements = 0,	  // `children`: #text filtered out (the DOM contract)
	ChildListNodes			  // `childNodes`: #text included
};

enum EScrollAxis : int32
{
	ScrollAxisTop = 0,	  // `scrollTop`: Element::Get/SetScrollTop
	ScrollAxisLeft		  // `scrollLeft`: Element::Get/SetScrollLeft
};

/** The CSSOM View box metrics, each one RmlUi getter of the same name (Element.h, "offset" and "client"). */
enum EBoxMetric : int32
{
	MetricOffsetLeft = 0,
	MetricOffsetTop,
	MetricOffsetWidth,
	MetricOffsetHeight,
	MetricClientLeft,
	MetricClientTop,
	MetricClientWidth,
	MetricClientHeight
};

/**
 * Whether the element's boxes can be read: it is in a document, and every box its offsets are measured through -- its
 * offset parent, that one's, and on up -- is still above it in the tree. RmlUi writes offset_parent only in a layout
 * pass (Element::SetOffset, Element.cpp:337) and clears it neither when the element leaves the tree
 * (Element::SetParent, :2178-2223) nor under `display: none`, while a handle keeps a removed element alive
 * (removeChild detaches, VaCuusJsDomHandle.h): after `parent.removeChild(el); parent.remove();` el's offset parent
 * is a destroyed element, and GetAbsoluteOffset walks through it (:376). A pointer is compared here, never followed,
 * until it is found among the ancestors.
 */
static bool IsPlaced(Rml::Element* Element)
{
	if (Element->GetOwnerDocument() == nullptr)
	{
		return false;
	}

	Rml::Element* Box = Element;
	while (Rml::Element* OffsetParent = Box->GetOffsetParent())
	{
		Rml::Element* Ancestor = Box->GetParentNode();
		while (Ancestor != nullptr && Ancestor != OffsetParent)
		{
			Ancestor = Ancestor->GetParentNode();
		}
		if (Ancestor == nullptr)
		{
			return false;
		}
		Box = OffsetParent;
	}
	return true;
}


/** DOM nodeType values (the only three this facade can produce). */
enum ENodeType : int32
{
	NodeTypeElement = 1,
	NodeTypeText = 3,
	NodeTypeDocument = 9
};

/**
 * Coerces Value to UTF-8 into Out. False = the coercion itself threw (a
 * toString that throws); the exception is pending and the caller must
 * propagate JS_EXCEPTION -- that throw is the SCRIPT's, not a facade throw,
 * so it does not violate the dead-handle rule.
 */
bool ToRmlString(JSContext* Ctx, JSValueConst Value, Rml::String& Out)
{
	size_t Len = 0;
	const char* Utf8 = JS_ToCStringLen(Ctx, &Len, Value);
	if (Utf8 == nullptr)
	{
		return false;
	}
	Out.assign(Utf8, Len);
	JS_FreeCString(Ctx, Utf8);
	return true;
}

JSValue NewRmlString(JSContext* Ctx, const Rml::String& Value)
{
	return JS_NewStringLen(Ctx, Value.c_str(), Value.size());
}

/** What reading one key off a scrollIntoView options object produced. */
enum class EKeywordRead : uint8
{
	Absent,	   // no such key, or undefined/null: the caller's default stands
	Read,	   // Out holds the keyword
	Threw	   // a getter or a toString threw; the exception is pending
};

EKeywordRead ReadKeyword(JSContext* Ctx, JSValueConst Options, const char* Key, Rml::String& Out)
{
	JSValue Value = JS_GetPropertyStr(Ctx, Options, Key);
	if (JS_IsException(Value))
	{
		return EKeywordRead::Threw;
	}
	if (JS_IsUndefined(Value) || JS_IsNull(Value))
	{
		JS_FreeValue(Ctx, Value);
		return EKeywordRead::Absent;
	}

	const bool bCoerced = ToRmlString(Ctx, Value, Out);
	JS_FreeValue(Ctx, Value);
	return bCoerced ? EKeywordRead::Read : EKeywordRead::Threw;
}

/**
 * Applies one alignment key ("block" or "inline") to Out.
 *
 * @return false ONLY when reading the key threw, which the caller propagates.
 * An absent key leaves Out alone, and so does an unrecognised keyword: where
 * the DOM raises a TypeError for a value outside the enumeration, this facade
 * keeps its never-throw rule and falls back to the default.
 */
bool ApplyAlignment(JSContext* Ctx, JSValueConst Options, const char* Key, Rml::ScrollAlignment& Out)
{
	Rml::String Keyword;
	switch (ReadKeyword(Ctx, Options, Key, Keyword))
	{
		case EKeywordRead::Threw:
			return false;
		case EKeywordRead::Absent:
			return true;
		default:
			break;
	}

	// The DOM's four spellings. RmlUi's fifth alignment, Adaptive, is
	// deliberately NOT reachable from script: it has no DOM name, and inventing
	// one here would make the facade diverge from the platform it mirrors.
	static const struct
	{
		const char* Name;
		Rml::ScrollAlignment Value;
	} GAlignments[] = {
		{"start", Rml::ScrollAlignment::Start},
		{"center", Rml::ScrollAlignment::Center},
		{"end", Rml::ScrollAlignment::End},
		{"nearest", Rml::ScrollAlignment::Nearest},
	};

	for (const auto& Alignment : GAlignments)
	{
		if (Keyword == Alignment.Name)
		{
			Out = Alignment.Value;
			break;
		}
	}
	return true;
}

/**
 * RmlUi's navigation gate includes tab-index (ElementDocument.cpp:30-44), while Element::Focus
 * itself only checks computed focus and context state (Element.cpp:1181-1194). Navigation walks
 * the tree and prunes hidden subtrees (ElementDocument.cpp:94-114); a direct call must check ancestors explicitly
 * through IsVisible(true) (Element.cpp:569-580).
 */
bool CanScriptFocus(const Rml::Element& Element)
{
	if (!Element.IsVisible(/*include_ancestors=*/true))
	{
		return false;
	}

	const Rml::ComputedValues& Computed = Element.GetComputedValues();

	return Computed.focus() != Rml::Style::Focus::None && Computed.tab_index() == Rml::Style::TabIndex::Auto;
}

/** The "behavior" key, by the same rules as ApplyAlignment. */
bool ApplyBehavior(JSContext* Ctx, JSValueConst Options, Rml::ScrollBehavior& Out)
{
	Rml::String Keyword;
	switch (ReadKeyword(Ctx, Options, "behavior", Keyword))
	{
		case EKeywordRead::Threw:
			return false;
		case EKeywordRead::Absent:
			return true;
		default:
			break;
	}

	static const struct
	{
		const char* Name;
		Rml::ScrollBehavior Value;
	} GBehaviors[] = {
		{"auto", Rml::ScrollBehavior::Auto},
		{"instant", Rml::ScrollBehavior::Instant},
		{"smooth", Rml::ScrollBehavior::Smooth},
	};

	for (const auto& Behavior : GBehaviors)
	{
		if (Keyword == Behavior.Name)
		{
			Out = Behavior.Value;
			break;
		}
	}
	return true;
}

/**
 * The text-node discriminator. Tag compare, DELIBERATELY NOT rmlui_dynamic_cast
 * (the cross-module custom-RTTI trap, WrapElement's comment): the "#text"
 * instancer is registered once at Rml::Initialise (Factory.cpp:178) and returns
 * a pooled ElementText (ElementInstancer.cpp:44-48); RmlUi's own parser ERRORS
 * if a "#text" instancer produces anything else (Factory.cpp:402-407), so under
 * this plugin's default-instancer world the tag is a sound discriminator --
 * querySelector discriminates text by the same compare (Element.cpp:1547).
 */
bool IsTextElement(const Rml::Element* Element)
{
	return Element != nullptr && Element->GetTagName() == "#text";
}

/**
 * camelCase -> kebab-case for the style surface (E-P4): preact writes
 * `style.backgroundColor = 'red'` (setStyle assigns the camel key verbatim,
 * src/diff/props.js:21), and RmlUi registers every property kebab-cased -- the
 * verbatim name failed the inline parse with a warning, observed. Names
 * starting with '-' pass verbatim: '--x' custom properties arrive through
 * setProperty already correct (props.js:16-17), and vendor-style
 * '-lower-kebab' names have nothing to map. NO 'px' completion happens here,
 * also per E-P4: preact appends 'px' to bare numbers ITSELF (props.js:23 --
 * `style.width = 100` arrived as "100px"), so a bare number reaching RmlUi is
 * a real authoring error and gets RmlUi's own loud "Syntax error parsing
 * inline property declaration" refusal.
 */
Rml::String MapStyleName(const Rml::String& Name)
{
	if (Name.empty() || Name[0] == '-')
	{
		return Name;
	}
	Rml::String Out;
	Out.reserve(Name.size() + 4);
	for (const char C : Name)
	{
		if (C >= 'A' && C <= 'Z')
		{
			Out += '-';
			Out += static_cast<char>(C - 'A' + 'a');
		}
		else
		{
			Out += C;
		}
	}
	return Out;
}

/**
 * The style proxy (spec 3.9), built in JS because arbitrary property names
 * need real get/set/delete traps, and a Proxy is that machinery for free --
 * the C alternative is a JSClassExoticMethods table for one object shape.
 * Compiled ONCE per context into FVaCuusJsViewContext::StyleFactory; called
 * per style access with three bound C functions (StyleOpThunk). Contract:
 *   - property GET  -> Element::GetProperty(name)->ToString(), copied at once;
 *   - property SET  -> Element::SetProperty(name, value); the trap answers
 *     true either way, so assignment NEVER throws -- setProperty(name, value)
 *     is the spelling that returns the parse-success bool;
 *   - delete / removeProperty -> Element::RemoveProperty(name).
 * Non-string keys (symbols) read undefined and write nowhere.
 */
constexpr const char* GStyleFactorySource =
	"(function(get, set, del) {"
	"    return new Proxy({}, {"
	"        get: function(t, key) {"
	"            if (key === 'setProperty') return set;"
	"            if (key === 'removeProperty') return del;"
	"            return typeof key === 'string' ? get(key) : undefined;"
	"        },"
	"        set: function(t, key, value) {"
	"            if (typeof key === 'string') set(key, value);"
	"            return true;"
	"        },"
	"        deleteProperty: function(t, key) {"
	"            if (typeof key === 'string') del(key);"
	"            return true;"
	"        }"
	"    });"
	"})";
}	 // namespace VaCuusJsDomInternal

void VaCuusJsDomFinalizer(JSRuntime* /*Rt*/, JSValueConst Value)
{
	JSClassID ClassId = 0;
	FVaCuusJsElementHandle* Handle = static_cast<FVaCuusJsElementHandle*>(JS_GetAnyOpaque(Value, &ClassId));
	if (Handle == nullptr)
	{
		return;
	}

	// Cache first, release second, and the order is load-bearing: releasing an
	// owned DETACHED subtree below fires OnElementDestroy for every element in
	// it, and the destroy hook probes the caches -- this wrapper's own entry
	// must already be gone so the hook never touches a value mid-finalization.
	// bInCache is false when the element or the whole context died first
	// (VaCuusJsDomHandle.h has the handshake).
	if (Handle->bInCache && Handle->OwnerContext != nullptr)
	{
		Handle->OwnerContext->RemoveCacheEntry(Handle->RawKey);
		Handle->bInCache = false;
	}

	// A detached element the wrapper still owned dies here, through
	// Element::Release -> instancer (Element.cpp:2168-2174) -- alive because
	// every context/runtime death precedes Rml::Shutdown (spec 2(g)). And the
	// handle's ObserverPtr release mutates RmlUi's un-mutexed global pool
	// (ObserverPtr.cpp:12-24), which is why finalizers run only on the owning
	// thread: the controlled GC point, context teardown, or a facade thunk's
	// refcount-zero -- never anywhere else.
	Handle->Owned.reset();
	delete Handle;
}

FVaCuusJsElementHandle* FVaCuusJsViewContext::GetHandle(JSValueConst Value) const
{
	// JS_GetOpaque answers null on a class-id mismatch (quickjs.h:1045), so a
	// foreign `this` -- a script .call()ing a facade method on some other object
	// -- degrades to the dead-handle path instead of a bad cast.
	void* Opaque = JS_GetOpaque(Value, Runtime.GetElementClassId());
	if (Opaque == nullptr)
	{
		Opaque = JS_GetOpaque(Value, Runtime.GetDocumentClassId());
	}
	return static_cast<FVaCuusJsElementHandle*>(Opaque);
}

Rml::Element* FVaCuusJsViewContext::GetLiveElement(JSValueConst Value) const
{
	const FVaCuusJsElementHandle* Handle = GetHandle(Value);
	return Handle != nullptr ? Handle->Observer.get() : nullptr;
}

JSValue FVaCuusJsViewContext::WrapElement(Rml::Element* Element)
{
	if (Element == nullptr || Ctx == nullptr)
	{
		return JS_NULL;
	}

	// THE IDENTITY RULE: same element, same wrapper, `===` across lookups. The
	// cached value is borrowed; the dup is the caller's ref.
	if (const JSValue* Found = WrapperCache.Find(Element))
	{
		return JS_DupValue(Ctx, *Found);
	}

	// A document gets the richer prototype; everything else the element one.
	// One cache for both, so `body.parentNode === document` holds -- the parent
	// of a top-level element IS the ElementDocument in RmlUi.
	//
	// The discriminator is the owner-document SELF-reference: ElementDocument's
	// constructor force-sets owner_document = this (ElementDocument.cpp:137) and
	// Element::SetOwnerDocument refuses to change it for a document ever after
	// ("If this element is a document, then never change owner_document, except
	// if forced", Element.cpp:2138-2143) -- the only force-clear is
	// ~ElementDocument (ElementDocument.cpp:146), long past any possible wrap.
	// This structural check also covers VaCuus's document subclass without a
	// dependency on its concrete type. RmlUi 6.3 fixed the old cross-module
	// RTTI identity defect; no cast is needed for this owner-document test.
	const bool bIsDocument = Element->GetOwnerDocument() == Element;
	JSValue Wrapper = JS_NewObjectClass(Ctx, bIsDocument ? Runtime.GetDocumentClassId() : Runtime.GetElementClassId());
	if (JS_IsException(Wrapper))
	{
		// Heap at the cap. Propagated, not swallowed: the entry boundary's
		// ReportException is what recognizes the OOM InternalError and arms the
		// fallback collection (spec 2(b)).
		return Wrapper;
	}

	FVaCuusJsElementHandle* Handle = new FVaCuusJsElementHandle();
	Handle->Observer = Element->GetObserverPtr();
	Handle->OwnerContext = this;
	Handle->RawKey = Element;
	Handle->bInCache = true;
	JS_SetOpaque(Wrapper, Handle);

	WrapperCache.Add(Element, Wrapper);
	return Wrapper;
}

void FVaCuusJsViewContext::RemoveCacheEntry(Rml::Element* RawKey)
{
	// Values are borrowed (WrapperCache's comment): removal frees nothing.
	WrapperCache.Remove(RawKey);
}

void FVaCuusJsViewContext::OnRmlElementDestroyed(Rml::Element* Element)
{
	// The vacuus.view member's liveness (M4 Task 9): a document closed WITHOUT a
	// replacement dies here, one frame later, inside Context::Update's deferred free --
	// the one death path no BindDocument call covers. This hook fires for every element
	// the process destroys, the document itself included, so the compare is exact.
	if (Element == CurrentDocument)
	{
		CurrentDocument = nullptr;
	}

	JSValue Value;
	if (!WrapperCache.RemoveAndCopyValue(Element, Value))
	{
		return;
	}

	// The half of the handshake the finalizer needs: without this, a wrapper
	// finalized AFTER its element died would erase whatever entry now lives at
	// the recycled address. The wrapper itself needs no further marking -- its
	// ObserverPtr still reads alive DURING this hook (~EnableObserverPtr is a
	// base subobject destructor, so it runs after the ~Element body that fired
	// the hook -- Element.cpp:95-116, ObserverPtr.h:124-131), which is exactly
	// why this map keys on the raw pointer; the observer goes dead by itself
	// the moment the destructor chain completes, and no JS can run in between.
	JSClassID ClassId = 0;
	if (FVaCuusJsElementHandle* Handle = static_cast<FVaCuusJsElementHandle*>(JS_GetAnyOpaque(Value, &ClassId)))
	{
		Handle->bInCache = false;
	}
}

void FVaCuusJsViewContext::BindDocument(Rml::ElementDocument* Document)
{
	if (Ctx == nullptr)
	{
		return;
	}

	// The vacuus.view getter's dimension source (M4 Task 9) -- stashed whether or not
	// the wrap below succeeds, because the member must never outlive what it names:
	// every caller that retires a document re-binds (the next document, or null).
	CurrentDocument = Document;

	JSValue DocValue = Document != nullptr ? WrapElement(Document) : JS_NULL;
	if (JS_IsException(DocValue))
	{
		Runtime.ReportException(Ctx, TEXT("BindDocument"));
		DocValue = JS_NULL;
	}

	JSValue Global = JS_GetGlobalObject(Ctx);
	JS_SetPropertyStr(Ctx, Global, "document", DocValue);	 // takes ownership of DocValue
	JS_FreeValue(Ctx, Global);
}

void FVaCuusJsViewContext::InstallDomPrototypes()
{
	using namespace VaCuusJsDomInternal;

	// The per-CONTEXT half of the class split (the runtime holds the ids and
	// defs, VaCuusJsRuntime.cpp): prototypes live on the JSContext via
	// JS_SetClassProto (quickjs.h:527), so sibling views never share method
	// objects -- one view's script tampering with a prototype stays its own.
	static const JSCFunctionListEntry GElementProtoEntries[] = {
		JS_CFUNC_MAGIC_DEF("appendChild", 1, FVaCuusJsViewContext::InsertThunk, InsertAppend),
		JS_CFUNC_MAGIC_DEF("insertBefore", 2, FVaCuusJsViewContext::InsertThunk, InsertBeforeRef),
		JS_CFUNC_DEF("removeChild", 1, FVaCuusJsViewContext::RemoveChildThunk),
		JS_CFUNC_DEF("remove", 0, FVaCuusJsViewContext::RemoveThunk),
		JS_CFUNC_DEF("focus", 0, FVaCuusJsViewContext::FocusThunk),
		JS_CFUNC_DEF("scrollIntoView", 0, FVaCuusJsViewContext::ScrollIntoViewThunk),
		JS_CGETSET_MAGIC_DEF("scrollTop", FVaCuusJsViewContext::ScrollOffsetGetterThunk,
			FVaCuusJsViewContext::ScrollOffsetSetterThunk, ScrollAxisTop),
		JS_CGETSET_MAGIC_DEF("scrollLeft", FVaCuusJsViewContext::ScrollOffsetGetterThunk,
			FVaCuusJsViewContext::ScrollOffsetSetterThunk, ScrollAxisLeft),
		JS_CFUNC_DEF("getBoundingClientRect", 0, FVaCuusJsViewContext::BoundingClientRectThunk),
		JS_CGETSET_DEF("offsetParent", FVaCuusJsViewContext::OffsetParentGetterThunk, nullptr),
		JS_CGETSET_MAGIC_DEF("offsetLeft", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricOffsetLeft),
		JS_CGETSET_MAGIC_DEF("offsetTop", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricOffsetTop),
		JS_CGETSET_MAGIC_DEF("offsetWidth", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricOffsetWidth),
		JS_CGETSET_MAGIC_DEF("offsetHeight", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricOffsetHeight),
		JS_CGETSET_MAGIC_DEF("clientLeft", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricClientLeft),
		JS_CGETSET_MAGIC_DEF("clientTop", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricClientTop),
		JS_CGETSET_MAGIC_DEF("clientWidth", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricClientWidth),
		JS_CGETSET_MAGIC_DEF("clientHeight", FVaCuusJsViewContext::BoxMetricGetterThunk, nullptr, MetricClientHeight),
		JS_CFUNC_MAGIC_DEF("querySelector", 1, FVaCuusJsViewContext::QueryThunk, QuerySelector),
		JS_CFUNC_MAGIC_DEF("querySelectorAll", 1, FVaCuusJsViewContext::QueryThunk, QuerySelectorAll),
		JS_CFUNC_MAGIC_DEF("closest", 1, FVaCuusJsViewContext::QueryThunk, Closest),
		JS_CFUNC_MAGIC_DEF("getAttribute", 1, FVaCuusJsViewContext::AttributeThunk, AttrGet),
		JS_CFUNC_MAGIC_DEF("setAttribute", 2, FVaCuusJsViewContext::AttributeThunk, AttrSet),
		JS_CFUNC_MAGIC_DEF("removeAttribute", 1, FVaCuusJsViewContext::AttributeThunk, AttrRemove),
		JS_CGETSET_MAGIC_DEF("id", FVaCuusJsViewContext::StringGetterThunk, FVaCuusJsViewContext::StringSetterThunk, PropId),
		JS_CGETSET_MAGIC_DEF("tagName", FVaCuusJsViewContext::StringGetterThunk, nullptr, PropTagName),
		JS_CGETSET_MAGIC_DEF(
			"innerRML", FVaCuusJsViewContext::StringGetterThunk, FVaCuusJsViewContext::StringSetterThunk, PropInnerRML),
		JS_CGETSET_DEF("parentNode", FVaCuusJsViewContext::ParentNodeGetterThunk, nullptr),
		JS_CGETSET_MAGIC_DEF("children", FVaCuusJsViewContext::ChildListGetterThunk, nullptr, ChildListElements),
		JS_CGETSET_MAGIC_DEF("childNodes", FVaCuusJsViewContext::ChildListGetterThunk, nullptr, ChildListNodes),
		JS_CGETSET_MAGIC_DEF("firstChild", FVaCuusJsViewContext::NodeStepGetterThunk, nullptr, NodeFirstChild),
		JS_CGETSET_MAGIC_DEF("lastChild", FVaCuusJsViewContext::NodeStepGetterThunk, nullptr, NodeLastChild),
		JS_CGETSET_MAGIC_DEF("nextSibling", FVaCuusJsViewContext::NodeStepGetterThunk, nullptr, NodeNextSibling),
		JS_CGETSET_MAGIC_DEF(
			"previousSibling", FVaCuusJsViewContext::NodeStepGetterThunk, nullptr, NodePreviousSibling),
		JS_CGETSET_DEF("nodeType", FVaCuusJsViewContext::NodeTypeGetterThunk, nullptr),
		// localName IS RmlUi's tagName: verbatim lowercase equals DOM localName
		// semantics (StringGetterThunk's tagName comment) -- and it is the name
		// preact compares vnode types against when adopting existing DOM
		// (src/diff/index.js:449-451, the E-P1 excess-children scan).
		JS_CGETSET_MAGIC_DEF("localName", FVaCuusJsViewContext::StringGetterThunk, nullptr, PropTagName),
		JS_CGETSET_DEF("attributes", FVaCuusJsViewContext::AttributesGetterThunk, nullptr),
		// nodeValue and data are ALIASES over ElementText::Get/SetText; on
		// non-text nodes both read null and writes no-op (TextDataGetterThunk).
		JS_CGETSET_DEF("nodeValue", FVaCuusJsViewContext::TextDataGetterThunk, FVaCuusJsViewContext::TextDataSetterThunk),
		JS_CGETSET_DEF("data", FVaCuusJsViewContext::TextDataGetterThunk, FVaCuusJsViewContext::TextDataSetterThunk),
		JS_CGETSET_DEF("classList", FVaCuusJsViewContext::ClassListGetterThunk, nullptr),
		JS_CGETSET_DEF("style", FVaCuusJsViewContext::StyleGetterThunk, nullptr),
		JS_CFUNC_DEF("addEventListener", 2, FVaCuusJsViewContext::AddEventListenerThunk),
		JS_CFUNC_DEF("removeEventListener", 2, FVaCuusJsViewContext::RemoveEventListenerThunk),
		JS_CFUNC_DEF("dispatchEvent", 1, FVaCuusJsViewContext::DispatchEventThunk),
	};

	static const JSCFunctionListEntry GDocumentProtoEntries[] = {
		JS_CFUNC_MAGIC_DEF("createElement", 1, FVaCuusJsViewContext::DocCreateElementThunk, CreateTag),
		JS_CFUNC_MAGIC_DEF("createElementNS", 2, FVaCuusJsViewContext::DocCreateElementThunk, CreateTagNS),
		JS_CFUNC_DEF("createTextNode", 1, FVaCuusJsViewContext::DocCreateTextNodeThunk),
		JS_CFUNC_DEF("getElementById", 1, FVaCuusJsViewContext::DocGetElementByIdThunk),
		JS_CGETSET_DEF("body", FVaCuusJsViewContext::DocBodyGetterThunk, nullptr),
	};

	JSValue ElementProto = JS_NewObject(Ctx);
	JS_SetPropertyFunctionList(Ctx, ElementProto, GElementProtoEntries, UE_ARRAY_COUNT(GElementProtoEntries));

	JSValue DocumentProto = JS_NewObject(Ctx);
	JS_SetPropertyFunctionList(Ctx, DocumentProto, GDocumentProtoEntries, UE_ARRAY_COUNT(GDocumentProtoEntries));

	// The document prototype CHAINS to the element one: an Rml::ElementDocument
	// IS an Element (Element.h:47's hierarchy), so `document` answers the whole
	// element surface -- querySelector, appendChild, children -- plus its own
	// three. JS_SetPrototype borrows proto_val (quickjs.h:977); the SetClassProto
	// pair below then takes ownership of both prototypes.
	JS_SetPrototype(Ctx, DocumentProto, ElementProto);
	JS_SetClassProto(Ctx, Runtime.GetElementClassId(), ElementProto);
	JS_SetClassProto(Ctx, Runtime.GetDocumentClassId(), DocumentProto);

	// The event class's prototype (M4 Task 5) rides the same per-context rule.
	InstallEventPrototype();

	// The style factory (GStyleFactorySource's comment). A member, not a global:
	// unclobberable from script.
	StyleFactory =
		JS_Eval(Ctx, GStyleFactorySource, std::strlen(GStyleFactorySource), "<vacuus-style-proxy>", JS_EVAL_TYPE_GLOBAL);
	if (JS_IsException(StyleFactory))
	{
		// Only reachable with the heap at the cap at context birth; the style
		// getter then answers null until the context is recycled.
		Runtime.ReportException(Ctx, TEXT("<vacuus-style-proxy>"));
		StyleFactory = JS_UNDEFINED;
	}
}

// ---------------------------------------------------------------------------
// Document prototype
// ---------------------------------------------------------------------------

JSValue FVaCuusJsViewContext::DocCreateElementThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context (GetSelfOrNull's comment): same shape as a dead handle
	}

	// createElementNS is createElement with the tag one argument later, the
	// namespace IGNORED: RmlUi has no namespace machinery -- an "svg" element
	// here is whatever instancer the tag names, nothing more. The spelling
	// exists because preact 10.29.7 creates EVERY element through it
	// (src/diff/index.js:465-469, default namespace XHTML); E-P1 observed the
	// unshimmed mount dying on exactly this call.
	const int TagIndex = Magic == CreateTagNS ? 1 : 0;
	if (Self->GetLiveElement(This) == nullptr || Argc < TagIndex + 1)
	{
		return JS_NULL;
	}

	Rml::String Tag;
	if (!ToRmlString(Ctx, Argv[TagIndex], Tag))
	{
		return JS_EXCEPTION;
	}

	// LOWERCASED, OR RCSS SILENTLY NEVER MATCHES (spec 3.9, E1): instancer names
	// are registered lowercased but looked up verbatim (Factory.cpp:297 vs
	// :302), and the only guard -- the Element ctor's lowercase assert
	// (Element.cpp:76) -- is compiled out under UBT's global NDEBUG. So
	// createElement("DIV") would instance a generic element whose tag matches
	// no `div` rule and no `div` selector, with no diagnostic anywhere. The
	// facade test's red half demonstrates exactly that element.
	Tag = Rml::StringUtilities::ToLower(Tag);

	// Document::CreateElement is literally this Factory call -- it stores no
	// document pointer (ElementDocument.cpp:427-430) -- so the facade calls the
	// Factory directly and skips the ElementDocument cast. The caller of
	// InstanceElement owns the returned ElementPtr (Factory.h:64-70): the fresh
	// node is DETACHED and the wrapper adopts it (the ownership matrix,
	// VaCuusJsDomHandle.h).
	Rml::ElementPtr Fresh = Rml::Factory::InstanceElement(nullptr, Tag, Tag, Rml::XMLAttributes());
	if (!Fresh)
	{
		return JS_NULL;
	}

	JSValue Wrapper = Self->WrapElement(Fresh.get());
	if (JS_IsException(Wrapper))
	{
		return Wrapper;	   // Fresh releases here -- nothing leaked
	}
	if (FVaCuusJsElementHandle* Handle = Self->GetHandle(Wrapper))
	{
		Handle->Owned = MoveTemp(Fresh);
	}
	return Wrapper;
}

JSValue FVaCuusJsViewContext::DocCreateTextNodeThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	if (Self->GetLiveElement(This) == nullptr || Argc < 1)
	{
		return JS_NULL;
	}

	Rml::String Text;
	if (!ToRmlString(Ctx, Argv[0], Text))
	{
		return JS_EXCEPTION;
	}

	// THE BINDING-SCANNER BYPASS IS THE POINT (M5 spec 2(j)). The parser's text
	// entry, Factory::InstanceElementText, is NOT a createTextNode: it drops
	// all-whitespace text (Factory.cpp:338-341), re-parses '<'-bearing text as
	// RML (:344-388), REFUSES malformed brace text outright (:352-357), and
	// tags '{{expr}}'-bearing text with `data-text` (:391-392) -- which, inside
	// any data-model scope, becomes a live DataViewText the moment the node is
	// inserted (SetDataModel -> ApplyDataViewsControllers, Element.cpp:2162).
	// A preact app rendering USER STRINGS through that path hands user data to
	// the expression evaluator: an injection class. So the facade instances the
	// bare "#text" element -- the same generic Factory call createElement uses,
	// same detached-owning ownership -- and assigns the string through
	// ElementText::SetText (ElementText.h:17, ElementText.cpp:108-117: verbatim
	// store, layout dirtied), which scans nothing, ever. Escaping is re-applied
	// only on RML serialization (GetRML -> EncodeRml, ElementText.cpp:454-457;
	// braces are NOT escaped there -- reading innerRML back is safe, but
	// FEEDING that string to any RML parse re-scans it, the documented
	// round-trip hazard).
	Rml::ElementPtr Fresh = Rml::Factory::InstanceElement(nullptr, "#text", "#text", Rml::XMLAttributes());
	if (!Fresh)
	{
		return JS_NULL;
	}
	// static_cast justified by the instancer registration -- IsTextElement's
	// comment; rmlui_dynamic_cast would answer null cross-module (WrapElement).
	static_cast<Rml::ElementText*>(Fresh.get())->SetText(Text);

	JSValue Wrapper = Self->WrapElement(Fresh.get());
	if (JS_IsException(Wrapper))
	{
		return Wrapper;	   // Fresh releases here -- nothing leaked
	}
	if (FVaCuusJsElementHandle* Handle = Self->GetHandle(Wrapper))
	{
		Handle->Owned = MoveTemp(Fresh);
	}
	return Wrapper;
}

JSValue FVaCuusJsViewContext::DocGetElementByIdThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Doc = Self->GetLiveElement(This);
	if (Doc == nullptr || Argc < 1)
	{
		return JS_NULL;
	}

	Rml::String Id;
	if (!ToRmlString(Ctx, Argv[0], Id))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Doc = Self->GetLiveElement(This);
	if (Doc == nullptr)
	{
		return JS_NULL;
	}

	// Element::GetElementById searches from the OWNER DOCUMENT's root
	// (Element.cpp:1512-1528) -- called on the document wrapper that root is the
	// document itself, giving the DOM's whole-tree semantics for free.
	return Self->WrapElement(Doc->GetElementById(Id));
}

JSValue FVaCuusJsViewContext::DocBodyGetterThunk(JSContext* Ctx, JSValueConst This)
{
	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Doc = Self->GetLiveElement(This);
	if (Doc == nullptr)
	{
		return JS_NULL;
	}

	// In RmlUi the ElementDocument IS the body element (its tag is "body" and
	// top-level elements are its direct children), so `document.body` is the
	// SAME wrapper as `document` -- `document.body === document` holds, a
	// documented collapse of the HTML distinction that does not exist here.
	return Self->WrapElement(Doc);
}

// ---------------------------------------------------------------------------
// Element prototype: tree surgery
// ---------------------------------------------------------------------------

JSValue FVaCuusJsViewContext::InsertThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Parent = Self->GetLiveElement(This);
	if (Parent == nullptr || Argc < 1)
	{
		return JS_NULL;
	}

	FVaCuusJsElementHandle* ChildHandle = Self->GetHandle(Argv[0]);
	Rml::Element* Child = ChildHandle != nullptr ? ChildHandle->Observer.get() : nullptr;
	if (Child == nullptr)
	{
		return JS_NULL;	   // dead or not-an-element argument: null, never throw
	}
	if (ChildHandle->OwnerContext != Self)
	{
		// A wrapper minted by another view's context: moving an element between
		// Rml contexts is not a supported operation; refused as null.
		return JS_NULL;
	}

	// CYCLE GUARD, because RmlUi has none: appending an ancestor into its own
	// descendant would first RemoveChild the ancestor -- destroying/detaching
	// the very subtree the target parent lives in -- and then build an
	// ownership cycle. DOM throws HierarchyRequestError here; the facade's
	// no-throw spelling is null.
	for (Rml::Element* Walk = Parent; Walk != nullptr; Walk = Walk->GetParentNode())
	{
		if (Walk == Child)
		{
			return JS_NULL;
		}
	}

	// RECOVER THE ElementPtr -- AppendChild/InsertBefore take it by value
	// (Element.cpp:1342, :1372), so somebody must give ownership up:
	//   - a DETACHED wrapper gives up its own (createElement / removeChild);
	//   - an ATTACHED child is taken from its current parent -- RemoveChild
	//     returns the ElementPtr (Element.h:522-523) -- the DOM's move-on-insert;
	//   - alive but detached and NOT ours (a C++-held ElementPtr) is nobody the
	//     facade may move: null.
	Rml::ElementPtr Moving;
	if (ChildHandle->Owned)
	{
		Moving = MoveTemp(ChildHandle->Owned);
	}
	else if (Rml::Element* OldParent = Child->GetParentNode())
	{
		Moving = OldParent->RemoveChild(Child);
	}
	if (!Moving)
	{
		return JS_NULL;
	}

	if (Magic == InsertBeforeRef)
	{
		// A null/dead/absent ref appends at the end -- RmlUi's own fallback
		// (Element.cpp:1375-1377, :1413-1416), which matches DOM for a null ref;
		// for a ref that is NOT a child of this element DOM would throw
		// NotFoundError, the facade appends instead. Documented deviation.
		Rml::Element* Ref = Argc >= 2 ? Self->GetLiveElement(Argv[1]) : nullptr;
		Parent->InsertBefore(MoveTemp(Moving), Ref);
	}
	else
	{
		Parent->AppendChild(MoveTemp(Moving));
	}

	// The wrapper is now ATTACHED: Owned is empty, the Observer is the whole
	// handle. Returned like DOM returns the inserted node -- the SAME wrapper,
	// identity preserved.
	return JS_DupValue(Ctx, Argv[0]);
}

JSValue FVaCuusJsViewContext::RemoveChildThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Parent = Self->GetLiveElement(This);
	if (Parent == nullptr || Argc < 1)
	{
		return JS_NULL;
	}

	FVaCuusJsElementHandle* ChildHandle = Self->GetHandle(Argv[0]);
	Rml::Element* Child = ChildHandle != nullptr ? ChildHandle->Observer.get() : nullptr;
	if (Child == nullptr || Child->GetParentNode() != Parent)
	{
		return JS_NULL;	   // dead, foreign, or simply not our child
	}

	// The returned ElementPtr is the element's LIFE: discarded it destroys the
	// subtree (Element.h:522-523). Adopting it into the child's own wrapper is
	// what makes removeChild-then-re-append work: the wrapper flips to
	// detached+owning (the matrix), stays fully alive, and keeps its identity.
	Rml::ElementPtr Detached = Parent->RemoveChild(Child);
	if (!Detached)
	{
		return JS_NULL;
	}
	ChildHandle->Owned = MoveTemp(Detached);

	return JS_DupValue(Ctx, Argv[0]);
}

JSValue FVaCuusJsViewContext::RemoveThunk(JSContext* Ctx, JSValueConst This, int /*Argc*/, JSValueConst* /*Argv*/)
{
	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_UNDEFINED;	// dead context: remove() is a silent no-op, like a second remove()
	}

	FVaCuusJsElementHandle* Handle = Self->GetHandle(This);
	Rml::Element* Element = Handle != nullptr ? Handle->Observer.get() : nullptr;
	if (Element == nullptr)
	{
		return JS_UNDEFINED;	// already dead: a second remove() is a silent no-op
	}

	if (Handle->Owned)
	{
		// Detached and ours: remove() == discard == destroy, now. The subtree's
		// OnElementDestroy hooks erase every cache entry before this returns.
		Handle->Owned.reset();
	}
	else if (Rml::Element* Parent = Element->GetParentNode())
	{
		// Attached: the demo's exact mechanism -- RemoveChild's returned
		// ElementPtr, discarded, destroys the element at statement end
		// (Element.h:522-523; hud-demo VacuusJs.cpp:253).
		Parent->RemoveChild(Element);
	}
	// else: alive, detached, owned by C++ somewhere -- not the facade's to
	// destroy; no-op by the same never-throw rule.

	return JS_UNDEFINED;
}

// ---------------------------------------------------------------------------
// Element prototype: focus
// ---------------------------------------------------------------------------

/**
 * Script focus returns whether a focusable element accepted focus, allowing a gamepad highlight
 * to walk from a label to its focusable row without synthesizing a mouse press. Releasing focus
 * remains the host's NavigateBack operation; Element::Blur focuses its parent (Element.cpp:1213-1224).
 *
 * focusVisible follows RmlUi's focus events: OnFocusChange sends them over the changed chains
 * (Context.cpp:1723-1730, :2110-2118), and the target action updates the pseudo classes (Element.cpp:2071-2085).
 * Re-focusing the same element therefore does not change its existing :focus-visible state.
 */
JSValue FVaCuusJsViewContext::FocusThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_FALSE;	// dead context: there is no tree left to focus in
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_FALSE;	// dead handle: a no-op, like every other member
	}

	bool bFocusVisible = false;

	if (Argc >= 1 && JS_IsObject(Argv[0]))
	{
		const JSValue Requested = JS_GetPropertyStr(Ctx, Argv[0], "focusVisible");
		if (JS_IsException(Requested))
		{
			// A getter on the options object threw. That is the SCRIPT's throw, not a facade
			// throw, so it propagates -- the same carve-out ToRmlString documents.
			return JS_EXCEPTION;
		}

		// Absent reads as undefined, whose ToBool is false, which is the DOM's own default.
		bFocusVisible = JS_ToBool(Ctx, Requested) == 1;
		JS_FreeValue(Ctx, Requested);
	}

	// The gate runs AFTER the dictionary is read, which is the order WebIDL gives: arguments are
	// converted before the algorithm runs, so a throwing getter throws even on an element that was
	// never going to take the focus.
	// The getter may remove the receiver and let the element pool reuse its address. Resolve
	// the observed handle again, as ScrollIntoViewThunk does after reading its options.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr || !CanScriptFocus(*Element))
	{
		return JS_FALSE;
	}

	return JS_NewBool(Ctx, Element->Focus(bFocusVisible));
}

// ---------------------------------------------------------------------------
// Element prototype: scrolling
// ---------------------------------------------------------------------------

JSValue FVaCuusJsViewContext::ScrollIntoViewThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_UNDEFINED;	// dead context: there is no tree left to scroll
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_UNDEFINED;	// dead handle: a no-op, like every other member
	}

	// The DOM's defaults for the no-argument call: block "start", inline
	// "nearest", behavior "auto". RmlUi's own struct defaults the behavior to
	// Instant instead (ScrollTypes.h:27-36), so "auto" has to be passed explicitly.
	//
	// THE TWO "auto"s ARE NOT THE SAME THING, and this is where the facade visibly
	// parts from the platform. Rml::ScrollBehavior::Auto means "whatever the CONTEXT
	// is configured for" -- smoothscroll_prefer_instant, false until a host calls
	// Context::SetDefaultScrollBehavior (ScrollController.h:71, .cpp:289), and nothing
	// in this plugin calls it. The DOM's "auto" instead defers to the scrolling box's
	// own `scroll-behavior` property, whose initial value is instant, and RCSS has no
	// such property. So the shipped no-argument call ANIMATES where a browser jumps.
	// Mapping "auto" to Instant would match the browser and silently take smooth
	// scrolling away from any host that had configured it, so the mapping stands and
	// the difference is written down instead (vacuus.d.ts, the scrollIntoView entry).
	Rml::ScrollIntoViewOptions Options(
		Rml::ScrollAlignment::Start, Rml::ScrollAlignment::Nearest, Rml::ScrollBehavior::Auto);

	// scrollIntoView(undefined) is the no-argument call: the DOM's union argument
	// is optional with a default of true, so undefined means "use the default",
	// not "align to the bottom". null is the no-argument call too -- WebIDL
	// resolves a (dictionary or boolean) union's null to the DICTIONARY, whose
	// every member is then absent, which is why browsers scroll null to "start"
	// rather than to the bottom.
	if (Argc >= 1 && !JS_IsUndefined(Argv[0]) && !JS_IsNull(Argv[0]))
	{
		if (JS_IsObject(Argv[0]))
		{
			if (!ApplyAlignment(Ctx, Argv[0], "block", Options.vertical)
				|| !ApplyAlignment(Ctx, Argv[0], "inline", Options.horizontal)
				|| !ApplyBehavior(Ctx, Argv[0], Options.behavior))
			{
				// A getter (or a toString) on the options object threw. That is
				// the SCRIPT's throw, not a facade throw, so it propagates --
				// the same carve-out ToRmlString documents.
				return JS_EXCEPTION;
			}
		}
		else if (JS_ToBool(Ctx, Argv[0]) == 0)
		{
			// The boolean overload: false aligns the element with the bottom of
			// the scroll container, true keeps the "start" default.
			Options.vertical = Rml::ScrollAlignment::End;
		}
	}

	// RE-RESOLVED, not reused: the options object's getters are arbitrary script and may have removed this very
	// element (RemoveThunk destroys it there and then, it does not merely detach it). The handle's ObserverPtr
	// notices; the raw pointer taken before they ran does not, and using it would be a write into freed memory.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_UNDEFINED;
	}

	// ScrollParentage stays at its All default: the DOM scrolls every ancestor
	// scroll container, not only the closest one.
	Element->ScrollIntoView(Options);
	return JS_UNDEFINED;
}

JSValue FVaCuusJsViewContext::ScrollOffsetGetterThunk(JSContext* Ctx, JSValueConst This, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_NULL;	   // dead: null, the house rule (nodeType reads the same way)
	}

	return JS_NewFloat64(Ctx, Magic == ScrollAxisLeft ? Element->GetScrollLeft() : Element->GetScrollTop());
}

JSValue FVaCuusJsViewContext::ScrollOffsetSetterThunk(JSContext* Ctx, JSValueConst This, JSValueConst Value, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_UNDEFINED;	// dead context: assignment silently no-ops, like a dead handle
	}

	if (Self->GetLiveElement(This) == nullptr)
	{
		return JS_UNDEFINED;	// dead: assignment silently no-ops, never throws
	}

	// A valueOf that throws is the SCRIPT's throw, not a facade throw, so it propagates -- the
	// same carve-out ToRmlString documents.
	double Offset = 0.0;
	if (JS_ToFloat64(Ctx, &Offset, Value) < 0)
	{
		return JS_EXCEPTION;
	}

	// NaN AND BOTH INFINITIES WRITE 0, the CSSOM's "normalize non-finite values" for scrollTop and
	// scrollLeft. RmlUi does not guard it: its clamp is two comparisons (Math.h:38-41), both false
	// for NaN, so a NaN would reach scroll_offset itself (Element.cpp:1020-1023) and every absolute
	// offset under the element with it. The finite range is narrowed to float's before the cast,
	// because a double outside it converts to float with undefined behaviour ([conv.double]).
	const double FloatMax = TNumericLimits<float>::Max();
	const float Clamped = FMath::IsFinite(Offset) ? static_cast<float>(FMath::Clamp(Offset, -FloatMax, FloatMax)) : 0.0f;

	// RE-ACQUIRED: JS_ToFloat64 runs an object's valueOf, and script reached that way can destroy
	// this element -- see GetLiveElement.
	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_UNDEFINED;
	}

	// RmlUi rounds the offset and clamps it to [0, scroll size - client size] of the element's
	// CURRENT layout (Element.cpp:1000-1011, :1018-1029). Nothing lays the element out first the way
	// a browser flushes layout before a scroll, so a write in the same frame as a content change is
	// clamped against the old content. 0 is exact either way: the upper bound is never below it,
	// since the scroll size is at least the client size (Element.cpp:1031-1039). A write that
	// moves the offset dispatches `scroll` synchronously, inside this assignment (:1009, :1027).
	if (Magic == ScrollAxisLeft)
	{
		Element->SetScrollLeft(Clamped);
	}
	else
	{
		Element->SetScrollTop(Clamped);
	}
	return JS_UNDEFINED;
}

// ---------------------------------------------------------------------------
// Element prototype: geometry (CSSOM View), read-only
// ---------------------------------------------------------------------------
//
// A READ FLUSHES THE LAYOUT FIRST, as a browser's does. RmlUi lays a document out once a frame, in
// Context::Update, and keeps every box from that pass; a class toggled or a :hover gained since --
// the pointer coming onto a control turns its tooltip on in the same event that a script places it
// from -- is not in those boxes yet. ElementDocument::UpdateDocument is RmlUi's own answer, and its
// header says when to call it: before asking for an element's size or position after a change, unless
// Context::Update has run since. Layout and position run only when dirty (ElementDocument.cpp:490-501, :612-618).
// The update walk before them visits every element of the document on each call (Element.cpp:150-151),
// so a flush costs one walk of the document even when nothing has changed. Consecutive reads in a guarded
// script entry share a flush when no facade call is active (FVaCuusJsRuntime::CanReuseGeometryLayout).
//
// RE-ACQUIRED AFTER THE FLUSH: the flush runs Element::Update over the document, and its AdvanceAnimations
// dispatches `transitionend` and `animationend` for whatever finished (Element.cpp:132, :2886-2887); script
// reached that way can destroy this element -- see GetLiveElement. The layout pass itself dispatches nothing:
// a scroll offset it clamps is written without a `scroll` event (Element.cpp:3088-3105), and `resize` comes
// only from Context::SetDimensions (Context.cpp:144).
//
// AN ELEMENT OUT OF THE TREE IS NOT LAID OUT: one with no owner document, or whose offset parents are no longer
// its ancestors (IsPlaced), reads as a browser's detached element does -- offsetParent null, the rect and every
// metric zeros -- because the boxes RmlUi kept for it point at elements that may be gone. One hidden with
// `display: none` while in the tree keeps the boxes and the offset parent of the last layout that placed it.

Rml::Element* FVaCuusJsViewContext::GetLiveElementAfterLayout(JSValueConst Value)
{
	Rml::Element* Element = GetLiveElement(Value);
	if (Element == nullptr)
	{
		return nullptr;
	}

	Rml::ElementDocument* Document = Element->GetOwnerDocument();
	if (Document == nullptr)
	{
		return Element;
	}

	// Reuse the document's boxes while the script entry and facade state permit it and the serial still matches.
	const uint64 Serial = Runtime.GetDomTouchSerial();
	const bool bCanReuseLayout = Runtime.CanReuseGeometryLayout();
	if (bCanReuseLayout && Document == LayoutFlushDocument && Serial == LayoutFlushSerial)
	{
		return Element;
	}

	if (!Document->TryUpdateDocument())
	{
		return Element;
	}
	Runtime.NoteLayoutFlush();

	// Kept only when the flush ran no script: a `transitionend` or `animationend` listener it dispatched (see RE-ACQUIRED
	// above) enters through the guard, moves the serial, and may have written the tree after the walk went past it.
	const bool bQuietFlush = bCanReuseLayout && Runtime.GetDomTouchSerial() == Serial;
	LayoutFlushDocument = bQuietFlush ? Document : nullptr;
	LayoutFlushSerial = Serial;

	return GetLiveElement(Value);
}

JSValue FVaCuusJsViewContext::BoxMetricGetterThunk(JSContext* Ctx, JSValueConst This, int Magic)
{
	using namespace VaCuusJsDomInternal;

	FVaCuusJsViewContext* Self = GetSelfOrNull(Ctx);
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElementAfterLayout(This);
	if (Element == nullptr)
	{
		return JS_NULL;	   // dead: null, the house rule (scrollTop reads the same way)
	}
	if (!IsPlaced(Element))
	{
		return JS_NewFloat64(Ctx, 0.0);	   // alive but out of the tree: a browser's detached element
	}

	// Each is RmlUi's own getter of the same name, in the context's pixels: offset* is the border box
	// against the offset parent's border box, client* the padding box less any scrollbar, and
	// clientLeft/Top the border widths that separate the two.
	float Value = 0.0f;
	switch (Magic)
	{
		case MetricOffsetLeft:
			Value = Element->GetOffsetLeft();
			break;
		case MetricOffsetTop:
			Value = Element->GetOffsetTop();
			break;
		case MetricOffsetWidth:
			Value = Element->GetOffsetWidth();
			break;
		case MetricOffsetHeight:
			Value = Element->GetOffsetHeight();
			break;
		case MetricClientLeft:
			Value = Element->GetClientLeft();
			break;
		case MetricClientTop:
			Value = Element->GetClientTop();
			break;
		case MetricClientWidth:
			Value = Element->GetClientWidth();
			break;
		case MetricClientHeight:
			Value = Element->GetClientHeight();
			break;
		default:
			return JS_NULL;
	}
	return JS_NewFloat64(Ctx, Value);
}

JSValue FVaCuusJsViewContext::OffsetParentGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	FVaCuusJsViewContext* Self = GetSelfOrNull(Ctx);
	if (Self == nullptr)
	{
		return JS_NULL;
	}

	Rml::Element* Element = Self->GetLiveElementAfterLayout(This);
	if (Element == nullptr || !IsPlaced(Element))
	{
		return JS_NULL;
	}

	// The element positioned offsets are measured from: for an absolute box, its containing block. Null for
	// an element no layout has placed yet and for one out of the tree, whose last offset parent may be
	// destroyed; IsPlaced has seen it among the ancestors, so it is alive. An element hidden with
	// `display: none` in the tree answers the parent of the last layout that placed it, where a browser
	// answers null.
	return Self->WrapElement(Element->GetOffsetParent());
}

JSValue FVaCuusJsViewContext::BoundingClientRectThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv)
{
	using namespace VaCuusJsDomInternal;

	FVaCuusJsViewContext* Self = GetSelfOrNull(Ctx);

	// A dead handle measures as an empty rect at the origin, which is what a browser answers for a
	// detached element -- and a detached element measures so too (IsPlaced) -- so a caller doing
	// arithmetic on it gets zeros rather than a TypeError.
	float Left = 0.0f;
	float Top = 0.0f;
	float Width = 0.0f;
	float Height = 0.0f;
	Rml::Element* Element = Self != nullptr ? Self->GetLiveElementAfterLayout(This) : nullptr;
	if (Element != nullptr && IsPlaced(Element))
	{
		// The border box against the context's top-left, as laid out; a `transform` is not applied, so for a
		// transformed element this is its untransformed box (RmlUi keeps no transformed rect to report).
		Left = Element->GetAbsoluteLeft();
		Top = Element->GetAbsoluteTop();
		Width = Element->GetOffsetWidth();
		Height = Element->GetOffsetHeight();
	}

	JSValue Rect = JS_NewObject(Ctx);
	if (JS_IsException(Rect))
	{
		return Rect;
	}
	const struct
	{
		const char* Name;
		float Value;
	} Fields[] = {
		{"x", Left}, {"y", Top}, {"left", Left}, {"top", Top}, {"right", Left + Width}, {"bottom", Top + Height},
		{"width", Width}, {"height", Height},
	};
	// Own data properties keep this read free of inherited setters.
	for (const auto& [Name, Value] : Fields)
	{
		if (JS_DefinePropertyValueStr(Ctx, Rect, Name, JS_NewFloat64(Ctx, Value), JS_PROP_C_W_E) < 0)
		{
			JS_FreeValue(Ctx, Rect);
			return JS_EXCEPTION;
		}
	}
	return Rect;
}

// ---------------------------------------------------------------------------
// Element prototype: queries and attributes
// ---------------------------------------------------------------------------

JSValue FVaCuusJsViewContext::QueryThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		// Dead context: the dead-handle shapes below, without touching Self.
		return Magic == QuerySelectorAll ? JS_NewArray(Ctx) : JS_NULL;
	}

	Rml::Element* Element = Self->GetLiveElement(This);

	// Dead handles: null for the single-result pair, an EMPTY ARRAY for
	// querySelectorAll -- the one deliberate softening of the null rule, so a
	// `for..of` over a dead handle's query iterates zero times instead of
	// throwing on null. (An invalid selector behaves the same way: RmlUi logs
	// a warning and returns null/empty, Element.cpp:1592-1596 -- no throw.)
	if (Element == nullptr || Argc < 1)
	{
		return Magic == QuerySelectorAll ? JS_NewArray(Ctx) : JS_NULL;
	}

	Rml::String Selector;
	if (!ToRmlString(Ctx, Argv[0], Selector))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return Magic == QuerySelectorAll ? JS_NewArray(Ctx) : JS_NULL;
	}

	switch (Magic)
	{
		case QuerySelector:
			// DEVIATION FROM DOM, pinned by the tests: matching starts at the
			// CHILDREN -- the element itself is never a match, because the
			// recursive matcher only ever tests child nodes
			// (QuerySelectorMatchRecursive, Element.cpp:1540-1546).
			return Self->WrapElement(Element->QuerySelector(Selector));

		case Closest:
			// DEVIATION FROM DOM, pinned by the tests: DOM's closest() starts at
			// the element itself; RmlUi's starts at the PARENT and walks up
			// (Element.cpp:1077-1090), so el.closest(matching-own-selector) is
			// null unless an ancestor also matches.
			return Self->WrapElement(Element->Closest(Selector));

		case QuerySelectorAll:
		{
			Rml::ElementList Results;
			Element->QuerySelectorAll(Results, Selector);

			JSValue Array = JS_NewArray(Ctx);
			uint32 Index = 0;
			for (Rml::Element* Match : Results)
			{
				JSValue Wrapper = Self->WrapElement(Match);
				if (JS_IsException(Wrapper))
				{
					JS_FreeValue(Ctx, Array);
					return Wrapper;
				}
				JS_DefinePropertyValueUint32(Ctx, Array, Index++, Wrapper, JS_PROP_C_W_E);	  // takes Wrapper
			}
			return Array;
		}

		default:
			return JS_NULL;
	}
}

JSValue FVaCuusJsViewContext::AttributeThunk(JSContext* Ctx, JSValueConst This, int Argc, JSValueConst* Argv, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return Magic == AttrGet ? JS_NULL : JS_UNDEFINED;	 // dead context: the dead-handle shapes
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr || Argc < 1)
	{
		return Magic == AttrGet ? JS_NULL : JS_UNDEFINED;
	}

	Rml::String Name;
	if (!ToRmlString(Ctx, Argv[0], Name))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return Magic == AttrGet ? JS_NULL : JS_UNDEFINED;
	}

	switch (Magic)
	{
		case AttrGet:
		{
			// Attributes are Variants (Element.h:291); Get<String> runs the type
			// converter, so numeric attributes read back as their string form.
			// Missing attribute -> null, the DOM answer.
			const Rml::Variant* Value = Element->GetAttribute(Name);
			return Value != nullptr ? NewRmlString(Ctx, Value->Get<Rml::String>()) : JS_NULL;
		}

		case AttrSet:
		{
			if (Argc < 2)
			{
				return JS_UNDEFINED;
			}
			Rml::String Value;
			if (!ToRmlString(Ctx, Argv[1], Value))
			{
				return JS_EXCEPTION;
			}

			// RE-ACQUIRED AGAIN: the VALUE's toString is a second window, and it runs after the
			// re-acquire above.
			Element = Self->GetLiveElement(This);
			if (Element == nullptr)
			{
				return JS_UNDEFINED;
			}

			// Writes the map, then notifies OnAttributeChange synchronously with
			// the one changed entry (Element.inl:15-23) -- so id, class and style
			// attribute writes take their built-in effects immediately.
			Element->SetAttribute(Name, Value);
			return JS_UNDEFINED;
		}

		case AttrRemove:
			Element->RemoveAttribute(Name);
			return JS_UNDEFINED;

		default:
			return JS_UNDEFINED;
	}
}

// ---------------------------------------------------------------------------
// Element prototype: properties
// ---------------------------------------------------------------------------

JSValue FVaCuusJsViewContext::StringGetterThunk(JSContext* Ctx, JSValueConst This, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_NULL;
	}

	switch (Magic)
	{
		case PropId:
			return NewRmlString(Ctx, Element->GetId());

		case PropTagName:
			// Verbatim, which in RmlUi means LOWERCASE -- a documented deviation
			// from DOM's uppercased tagName: the whole RCSS world is lowercase
			// (the E1 trap), and echoing that truth beats imitating HTML.
			return NewRmlString(Ctx, Element->GetTagName());

		case PropInnerRML:
			return NewRmlString(Ctx, Element->GetInnerRML());

		default:
			return JS_NULL;
	}
}

JSValue FVaCuusJsViewContext::StringSetterThunk(JSContext* Ctx, JSValueConst This, JSValueConst Value, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_UNDEFINED;	// dead context: assignment silently no-ops, like a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_UNDEFINED;	// dead: assignment silently no-ops, never throws
	}

	Rml::String Text;
	if (!ToRmlString(Ctx, Value, Text))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_UNDEFINED;
	}

	switch (Magic)
	{
		case PropId:
			Element->SetId(Text);
			break;

		case PropInnerRML:
			// SetInnerRML removes every DOM child DISCARDING each RemoveChild
			// return, so the replaced children are destroyed synchronously INSIDE
			// this call (Element.cpp:1167-1177; rmlui-scripting.md section 6):
			// their wrappers read dead and their cache entries are erased -- via
			// the destroy hook -- before this setter returns. Identity is never
			// preserved across an innerRML write.
			Element->SetInnerRML(Text);
			break;

		default:
			break;
	}
	return JS_UNDEFINED;
}

JSValue FVaCuusJsViewContext::ParentNodeGetterThunk(JSContext* Ctx, JSValueConst This)
{
	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_NULL;
	}

	// Null for a detached node AND for the document itself; for a top-level
	// element this is the ElementDocument, which wraps -- through the same
	// cache -- as the Document-class wrapper: `topLevel.parentNode === document`.
	return Self->WrapElement(Element->GetParentNode());
}

JSValue FVaCuusJsViewContext::ChildListGetterThunk(JSContext* Ctx, JSValueConst This, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NewArray(Ctx);	// dead context: the dead-handle empty array
	}

	// A LIVE SNAPSHOT PER CALL, not DOM's live HTMLCollection: a fresh array
	// reflecting the tree as of this access; later tree mutations do not update
	// an array a script already holds -- re-read instead. Dead handles read an
	// empty array (the querySelectorAll softening). Both spellings walk DOM
	// children only (GetNumChildren excludes RmlUi's non-DOM extras like
	// scrollbars, Element.cpp:1147-1150); they differ EXACTLY on text nodes --
	// RmlUi text is an element tagged "#text", which querySelector skips the
	// same way (Element.cpp:1547):
	//   - `children` (ChildListElements) filters #text out, the DOM contract
	//     for an HTMLCollection of elements;
	//   - `childNodes` (ChildListNodes) keeps them, the DOM contract for a
	//     NodeList -- and what preact snapshots for its excess-children scan
	//     (src/render.js:55, src/diff/index.js:492).
	JSValue Array = JS_NewArray(Ctx);
	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return Array;
	}

	const int NumChildren = Element->GetNumChildren();
	uint32 Index = 0;
	for (int ChildIndex = 0; ChildIndex < NumChildren; ++ChildIndex)
	{
		Rml::Element* Child = Element->GetChild(ChildIndex);
		if (Child == nullptr || (Magic == ChildListElements && IsTextElement(Child)))
		{
			continue;
		}
		JSValue Wrapper = Self->WrapElement(Child);
		if (JS_IsException(Wrapper))
		{
			JS_FreeValue(Ctx, Array);
			return Wrapper;
		}
		JS_DefinePropertyValueUint32(Ctx, Array, Index++, Wrapper, JS_PROP_C_W_E);	  // takes Wrapper
	}
	return Array;
}

JSValue FVaCuusJsViewContext::NodeStepGetterThunk(JSContext* Ctx, JSValueConst This, int Magic)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_NULL;
	}

	// The four accessors RmlUi already ships (Element.h:418-429): all of them
	// include #text children and exclude only non-DOM extras -- GetFirstChild
	// reads children[0] under the DOM count, GetLastChild ends before the
	// non-DOM tail, and both sibling walks stop at the last DOM child
	// (Element.cpp:1095-1141). nextSibling is LOAD-BEARING for preact's keyed
	// reorder: E-P5 observed [4,3,2,1] land as row4,row2,row3,row1 without it
	// -- the insert() anchor walk (src/diff/children.js:374-376) read
	// undefined and every subsequent placement degraded to append.
	Rml::Element* Result = nullptr;
	switch (Magic)
	{
		case NodeFirstChild:
			Result = Element->GetFirstChild();
			break;
		case NodeLastChild:
			Result = Element->GetLastChild();
			break;
		case NodeNextSibling:
			Result = Element->GetNextSibling();
			break;
		case NodePreviousSibling:
			Result = Element->GetPreviousSibling();
			break;
		default:
			break;
	}
	return Self->WrapElement(Result);
}

JSValue FVaCuusJsViewContext::NodeTypeGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return JS_NULL;	   // dead: null, the house rule (DOM has no dead nodes to imitate)
	}

	// The three node kinds this facade can ever wrap, discriminated the same
	// way the wrapping itself is: a document is the owner-document
	// SELF-reference (WrapElement's comment; ElementDocument.cpp:137,
	// Element.cpp:2138-2143), text is the "#text" tag (IsTextElement), and
	// everything else is an element. Preact branches on 3 to match text against
	// existing DOM (src/diff/index.js:451) and on 8 -- comments, which cannot
	// exist here -- in its anchor walk (src/diff/children.js:376).
	int32 NodeType = NodeTypeElement;
	if (Element->GetOwnerDocument() == Element)
	{
		NodeType = NodeTypeDocument;
	}
	else if (IsTextElement(Element))
	{
		NodeType = NodeTypeText;
	}
	return JS_NewInt32(Ctx, NodeType);
}

JSValue FVaCuusJsViewContext::AttributesGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NewArray(Ctx);	// dead context: the dead-handle empty array
	}

	// A snapshot array of {name, value} pairs -- NamedNodeMap's iteration
	// surface without its live-map machinery, values stringified through the
	// same Variant conversion getAttribute uses. Preact walks exactly
	// `attributes.length` / `[i].name` / `[i].value` when it adopts an
	// existing element on mount into non-empty DOM (src/diff/index.js:497-503)
	// -- E-P1 post-facade observed the adoption dying on this very read before
	// the getter existed. Dead handles read an empty array (the children
	// shape).
	JSValue Array = JS_NewArray(Ctx);
	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr)
	{
		return Array;
	}

	// SNAPSHOTTED BEFORE ANY JS RUNS, and a re-acquire would NOT be enough here. JS_SetPropertyStr
	// below walks the prototype chain, so a setter installed on Object.prototype is script running
	// mid-loop -- and script can destroy this element (see GetLiveElement). Unlike the other
	// thunks, what would dangle is not just the pointer but the range-for's ITERATOR into the
	// element's own attribute map, which the destruction invalidates. Copying the pairs out first
	// costs one small allocation and removes the window entirely: the loop that touches JS walks
	// the copy and never dereferences Element again.
	TArray<TPair<Rml::String, Rml::String>> Attributes;
	const Rml::ElementAttributes& Live = Element->GetAttributes();
	Attributes.Reserve(static_cast<int32>(Live.size()));
	for (const auto& Attribute : Live)
	{
		Attributes.Emplace(Attribute.first, Attribute.second.Get<Rml::String>());
	}

	uint32 Index = 0;
	for (const TPair<Rml::String, Rml::String>& Attribute : Attributes)
	{
		JSValue Pair = JS_NewObject(Ctx);
		if (JS_IsException(Pair))
		{
			JS_FreeValue(Ctx, Array);
			return Pair;
		}
		JS_SetPropertyStr(Ctx, Pair, "name", NewRmlString(Ctx, Attribute.Key));
		JS_SetPropertyStr(Ctx, Pair, "value", NewRmlString(Ctx, Attribute.Value));
		JS_DefinePropertyValueUint32(Ctx, Array, Index++, Pair, JS_PROP_C_W_E);	   // takes Pair
	}
	return Array;
}

JSValue FVaCuusJsViewContext::TextDataGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: same shape as a dead handle
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr || !IsTextElement(Element))
	{
		// Dead reads null (house rule); so does every non-text node -- DOM's
		// nodeValue for elements and documents IS null. That `data` also
		// answers null on elements (DOM leaves it undefined there) is the cost
		// of one shared prototype, documented as a deviation.
		return JS_NULL;
	}
	return NewRmlString(Ctx, static_cast<const Rml::ElementText*>(Element)->GetText());
}

JSValue FVaCuusJsViewContext::TextDataSetterThunk(JSContext* Ctx, JSValueConst This, JSValueConst Value)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_UNDEFINED;	// dead context: assignment silently no-ops
	}

	Rml::Element* Element = Self->GetLiveElement(This);
	if (Element == nullptr || !IsTextElement(Element))
	{
		return JS_UNDEFINED;	// dead or not text: silent no-op, DOM's own nodeValue-set behavior
	}

	Rml::String Text;
	if (!ToRmlString(Ctx, Value, Text))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next. IsTextElement is re-checked with it:
	// the slot could now hold a element of another kind entirely.
	Element = Self->GetLiveElement(This);
	if (Element == nullptr || !IsTextElement(Element))
	{
		return JS_UNDEFINED;
	}

	// THE SAME BYPASS AS createTextNode (DocCreateTextNodeThunk's comment):
	// SetText stores verbatim and dirties layout when changed
	// (ElementText.cpp:108-117); no brace scan, no RML parse, ever. This write
	// is preact's steady-state text-update path -- `dom.data = value`
	// (src/diff/index.js:484-485), observed in E-P3 as the ONLY call after the
	// mount's createTextNode.
	static_cast<Rml::ElementText*>(Element)->SetText(Text);
	return JS_UNDEFINED;
}

JSValue FVaCuusJsViewContext::ClassListGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	// A fresh object of four bound functions per access (`el.classList ===
	// el.classList` is false -- a documented deviation; DOMTokenList identity
	// buys nothing here). Each function carries the WRAPPER as JSCFunctionData
	// (quickjs.h:453, dup'd and freed by the function object), so the methods
	// keep working -- and keep dead-checking -- however far the object travels.
	// Built even on a dead handle: `dead.classList.add('x')` must no-op, not
	// throw on a null.
	JSValue Object = JS_NewObject(Ctx);
	if (JS_IsException(Object))
	{
		return Object;
	}

	static const struct
	{
		const char* Name;
		int32 Magic;
		int Length;
	} GOps[] = {
		{"add", ClassAdd, 1},
		{"remove", ClassRemove, 1},
		{"toggle", ClassToggle, 1},
		{"contains", ClassContains, 1},
	};

	JSValueConst Data[1] = {This};
	for (const auto& Op : GOps)
	{
		JS_SetPropertyStr(Ctx, Object, Op.Name,
			JS_NewCFunctionData2(Ctx, &FVaCuusJsViewContext::ClassListOpThunk, Op.Name, Op.Length, Op.Magic, 1, Data));
	}
	return Object;
}

JSValue FVaCuusJsViewContext::ClassListOpThunk(
	JSContext* Ctx, JSValueConst /*This*/, int Argc, JSValueConst* Argv, int Magic, JSValueConst* FuncData)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		// Dead context: the dead-handle shapes below.
		return (Magic == ClassToggle || Magic == ClassContains) ? JS_FALSE : JS_UNDEFINED;
	}

	Rml::Element* Element = Self->GetLiveElement(FuncData[0]);
	if (Element == nullptr || Argc < 1)
	{
		return (Magic == ClassToggle || Magic == ClassContains) ? JS_FALSE : JS_UNDEFINED;
	}

	Rml::String Name;
	if (!ToRmlString(Ctx, Argv[0], Name))
	{
		return JS_EXCEPTION;
	}

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Element = Self->GetLiveElement(FuncData[0]);
	if (Element == nullptr)
	{
		return (Magic == ClassToggle || Magic == ClassContains) ? JS_FALSE : JS_UNDEFINED;
	}

	// NEVER THROUGH THE CLASS ATTRIBUTE, in either direction. SetClass mutates
	// meta->style directly and does NOT write the `class` attribute back --
	// only SetClassNames routes through SetAttribute -- so after any SetClass
	// the attribute is STALE while IsClassSet/GetClassNames tell the truth
	// (Element.cpp:258-276). A classList built on get/setAttribute("class")
	// would read that stale string and quietly drop every SetClass-applied
	// class on its next write; the facade test observes the staleness from both
	// sides to pin this trap. One token per call (DOM's variadic add(...tokens)
	// is not implemented -- call twice).
	switch (Magic)
	{
		case ClassAdd:
			Element->SetClass(Name, true);
			return JS_UNDEFINED;

		case ClassRemove:
			Element->SetClass(Name, false);
			return JS_UNDEFINED;

		case ClassToggle:
		{
			const bool bNowSet = !Element->IsClassSet(Name);
			Element->SetClass(Name, bNowSet);
			return JS_NewBool(Ctx, bNowSet);	// DOM toggle: the NEW state
		}

		case ClassContains:
			return JS_NewBool(Ctx, Element->IsClassSet(Name));

		default:
			return JS_UNDEFINED;
	}
}

JSValue FVaCuusJsViewContext::StyleGetterThunk(JSContext* Ctx, JSValueConst This)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		return JS_NULL;	   // dead context: the factory-failed shape
	}

	if (!JS_IsFunction(Ctx, Self->StyleFactory))
	{
		return JS_NULL;	   // the factory failed to compile at context birth (heap at cap)
	}

	// Like classList: a fresh proxy per access, three bound functions carrying
	// the wrapper, dead-checks inside the C ops -- so even `dead.style.width`
	// reads null instead of throwing.
	JSValueConst Data[1] = {This};
	JSValue GetFn = JS_NewCFunctionData2(Ctx, &FVaCuusJsViewContext::StyleOpThunk, "get", 1, StyleGet, 1, Data);
	JSValue SetFn = JS_NewCFunctionData2(Ctx, &FVaCuusJsViewContext::StyleOpThunk, "setProperty", 2, StyleSet, 1, Data);
	JSValue RemoveFn =
		JS_NewCFunctionData2(Ctx, &FVaCuusJsViewContext::StyleOpThunk, "removeProperty", 1, StyleRemove, 1, Data);

	JSValueConst Args[3] = {GetFn, SetFn, RemoveFn};
	JSValue Proxy = JS_Call(Ctx, Self->StyleFactory, JS_UNDEFINED, 3, Args);

	JS_FreeValue(Ctx, GetFn);
	JS_FreeValue(Ctx, SetFn);
	JS_FreeValue(Ctx, RemoveFn);
	return Proxy;
}

JSValue FVaCuusJsViewContext::StyleOpThunk(
	JSContext* Ctx, JSValueConst /*This*/, int Argc, JSValueConst* Argv, int Magic, JSValueConst* FuncData)
{
	using namespace VaCuusJsDomInternal;

	const FFacadeCallScope FacadeCall(Ctx);
	FVaCuusJsViewContext* Self = FacadeCall.GetView();
	if (Self == nullptr)
	{
		// Dead context: the dead-handle shapes below.
		return Magic == StyleGet ? JS_NULL : (Magic == StyleSet ? JS_FALSE : JS_UNDEFINED);
	}

	Rml::Element* Element = Self->GetLiveElement(FuncData[0]);
	if (Element == nullptr || Argc < 1)
	{
		switch (Magic)
		{
			case StyleGet:
				return JS_NULL;
			case StyleSet:
				return JS_FALSE;
			default:
				return JS_UNDEFINED;
		}
	}

	Rml::String Name;
	if (!ToRmlString(Ctx, Argv[0], Name))
	{
		return JS_EXCEPTION;
	}

	// All three ops map, so a camelCase write reads back through the same
	// camelCase name -- MapStyleName's comment has the E-P4 contract.
	Name = MapStyleName(Name);

	// RE-ACQUIRED: the conversion above runs the value's toString, and script reached that
	// way can destroy this element -- see GetLiveElement. The pointer taken before it would
	// be freed memory, and RmlUi pools elements, so the use would land on whatever it
	// handed out next.
	Element = Self->GetLiveElement(FuncData[0]);
	if (Element == nullptr)
	{
		return Magic == StyleGet ? JS_NULL : (Magic == StyleSet ? JS_FALSE : JS_UNDEFINED);
	}

	switch (Magic)
	{
		case StyleGet:
		{
			// COPIED AT ONCE, and that is the whole contract: the returned
			// Property* "is invalidated on any following call into RmlUi, please
			// copy by value" (Element.h:187-193) -- ToString() into an owned
			// string is the first and only use of the pointer. A VALID property
			// name always answers (local -> stylesheet -> inherited -> default,
			// per the same doc block); an UNKNOWN name answers nullptr -> null.
			const Rml::Property* Property = Element->GetProperty(Name);
			if (Property == nullptr)
			{
				return JS_NULL;
			}
			const Rml::String Copied = Property->ToString();
			return NewRmlString(Ctx, Copied);
		}

		case StyleSet:
		{
			if (Argc < 2)
			{
				return JS_FALSE;
			}
			Rml::String Value;
			if (!ToRmlString(Ctx, Argv[1], Value))
			{
				return JS_EXCEPTION;
			}

			// RE-ACQUIRED AGAIN: the VALUE's toString is a second window.
			Element = Self->GetLiveElement(FuncData[0]);
			if (Element == nullptr)
			{
				return JS_FALSE;
			}

			// The bool is PARSE SUCCESS (Element.h:176-177); a failure also logs
			// RmlUi's own "Syntax error parsing inline property declaration"
			// warning (Element.cpp:591-598). Plain assignment through the proxy
			// discards this bool by design -- setProperty() is the spelling that
			// keeps it.
			return JS_NewBool(Ctx, Element->SetProperty(Name, Value));
		}

		case StyleRemove:
			// Longhands, `--custom`, and shorthand expansion are all
			// RemoveProperty's own business (Element.cpp:620-646).
			Element->RemoveProperty(Name);
			return JS_UNDEFINED;

		default:
			return JS_UNDEFINED;
	}
}
