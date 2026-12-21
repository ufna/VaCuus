// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusStyleSet.h"

#include "VaCuus.h"
#include "VaCuusDefines.h"
#include "VaCuusCoreCompat.h"
#include "VaCuusUIThread.h"
#include "VaCuusSubsystem.h"

#include "Dom/JsonObject.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/Package.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"

#include "MaterialDomain.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialRenderProxy.h"
#include "RenderCommandFence.h"
#include "RenderingThread.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
/** One registered material: the root, its identity, and where it came from. */
struct FVaCuusStyleEntry
{
	FString Key;
	TStrongObjectPtr<UMaterialInterface> Material;
	uint64 StableId = 0;
	bool bStatic = false;
	TWeakObjectPtr<UVaCuusSubsystem> Writer;
	TMap<FString, FVaCuusStyleSnapshot::FParameter> Writable;
	TSharedPtr<FJsonObject> Catalog;

	/** Which asset registered it — the unregistration unit. Weak: the roots are per entry. */
	TWeakObjectPtr<UVaCuusStyleSet> Owner;
};

/**
 * Unregistered roots parked behind their fence (the ReleasedTextures discipline, see
 * UnregisterStyleSet in the header). One batch per unregistration, not one fence per
 * material: the mirror is replaced wholesale, so one fence covers the batch.
 */
struct FVaCuusPendingRelease
{
	TArray<TStrongObjectPtr<UMaterialInterface>> Roots;
	FRenderCommandFence Fence;
};

// ---------------------------------------------------------------------------------------
// GAME-THREAD state (registration rate).
// ---------------------------------------------------------------------------------------
TArray<FVaCuusStyleEntry> GEntries;
TArray<FVaCuusPendingRelease> GPendingReleases;
uint64 GNextStableId = 1;
uint64 GVersion = 0;
TSharedPtr<const FVaCuusStyleSnapshot> GCurrentSnapshot;
FVaCuusMaterialPreWarmHook GPreWarmHook = nullptr;
FVaCuusStyleReservedKeyHook GReservedKeyHook = nullptr;

// ---------------------------------------------------------------------------------------
// UI-FRAME-THREAD state: the installed snapshot. Single-owner by the same contract as
// the recorder itself (thread-agnostic single writer, VaCuusRecordingRenderInterface.h)
// — in production the UI thread installs it from the drain and reads it in
// CompileShader; in a recorder unit test the test thread does both. The two owners can
// never coexist: a test that drives recorders must own RmlUi, which the UI thread holds
// for as long as it runs (the FVaCuusEngine owner-thread contract).
// ---------------------------------------------------------------------------------------
TSharedPtr<const FVaCuusStyleSnapshot> GInstalledSnapshot;

// ---------------------------------------------------------------------------------------
// RENDER-THREAD state: the proxy mirror, replaced wholesale by each registration change.
// ---------------------------------------------------------------------------------------
TMap<uint64, const FMaterialRenderProxy*> GProxyMirror_RenderThread;

/**
 * Rebuild + publish everything a registry change moves: the game-side snapshot, the
 * render-thread mirror (replacement, via one render command), and the UI-thread
 * snapshot (via the command queue when a UI thread is running; PublishToUIThread covers
 * the thread that starts later).
 */
void RepublishAll()
{
	check(IsInGameThread());

	++GVersion;

	TSharedRef<FVaCuusStyleSnapshot> Snapshot = MakeShared<FVaCuusStyleSnapshot>();
	Snapshot->Version = GVersion;
	Snapshot->KeyToId.Reserve(GEntries.Num());
	TSharedRef<FJsonObject> Materials = MakeShared<FJsonObject>();

	TArray<TPair<uint64, const FMaterialRenderProxy*>> Mirror;
	Mirror.Reserve(GEntries.Num());

	for (const FVaCuusStyleEntry& Entry : GEntries)
	{
		Snapshot->KeyToId.Add(Entry.Key, Entry.StableId);
		Materials->SetObjectField(Entry.Key, Entry.Catalog);
		if (!Entry.Writable.IsEmpty())
		{
			Snapshot->Writable.Add(Entry.StableId, Entry.Writable);
		}
		if (Entry.bStatic)
		{
			Snapshot->StaticIds.Add(Entry.StableId);
		}

		// GetRenderProxy is game-thread API; the pointer stays valid while the entry's
		// TStrongObjectPtr roots the material — the proxy dies via a render command the
		// game thread enqueues at UObject destruction, which is necessarily AFTER the
		// mirror replacement below in render-command order (both producers are the game
		// thread). The deferred-release fence makes the same argument checkable.
		Mirror.Emplace(Entry.StableId, Entry.Material->GetRenderProxy());
	}

	Materials->Values.KeySort([](const auto& A, const auto& B) { return FCString::Strcmp(*A, *B) < 0; });
	const auto Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 1);
	Root->SetObjectField(TEXT("materials"), Materials);
	auto JsonWriter = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Snapshot->CatalogJson);
	FJsonSerializer::Serialize(Root, JsonWriter);
	GCurrentSnapshot = Snapshot;

	ENQUEUE_RENDER_COMMAND(VaCuusStyleMirror)(
		[Mirror = MoveTemp(Mirror), PreWarm = GPreWarmHook](FRHICommandListImmediate& RHICmdList)
		{
			GProxyMirror_RenderThread.Reset();
			for (const TPair<uint64, const FMaterialRenderProxy*>& Pair : Mirror)
			{
				GProxyMirror_RenderThread.Add(Pair.Key, Pair.Value);

				// THE ASYNC-COMPILE PRE-WARM (Task 5b.2): the spike observed the whole
				// proxy chain pair-less at frame 2 while shader maps were still coming
				// up. Running the TryGetShaders walk here — registration rate, before
				// any document can draw — moves the uniform-expression-cache build and
				// the first shader-map query off the first draw. Idempotent, so
				// re-walking survivors on a republish costs a map lookup each.
				if (PreWarm)
				{
					PreWarm(RHICmdList, Pair.Value);
				}
			}
		});

	// The queue crossing (never a lock): only when a UI thread is up; a thread started
	// later gets the same snapshot from PublishToUIThread in GetOrStartUIThread.
	if (FVaCuusModule* Module = FVaCuusModule::GetPtr())
	{
		if (FVaCuusUIThread* UIThread = Module->GetUIThread())
		{
			UIThread->EnqueueSetStyleSnapshot(GCurrentSnapshot);
		}
	}
}

/**
 * The registration-time validation (the named refusals). Returns null when refused —
 * every refusal has logged its own Error naming the material and the reason.
 */
UMaterialInterface* ValidateEntry(const FString& Key, UMaterialInterface* Material)
{
	if (Key.IsEmpty())
	{
		UE_LOG(LogVaCuus, Error, TEXT("StyleSet: an entry with an empty key is refused — RCSS has no way to name it"));
		return nullptr;
	}

	if (!Material)
	{
		UE_LOG(LogVaCuus, Error, TEXT("StyleSet: key '%s' has no material — refused"), *Key);
		return nullptr;
	}

	// Builtin keys win at the recorder (CompileShader checks them first, so a shadowed
	// style key could never draw); refuse the collision here, where it can be named.
	if (GReservedKeyHook && GReservedKeyHook(Key))
	{
		UE_LOG(LogVaCuus, Error,
			TEXT("StyleSet: key '%s' shadows a builtin shader key and is refused — builtins win at CompileShader"), *Key);
		return nullptr;
	}

	for (const FVaCuusStyleEntry& Entry : GEntries)
	{
		if (Entry.Key == Key)
		{
			UE_LOG(LogVaCuus, Error,
				TEXT("StyleSet: key '%s' is already registered (by '%s') — refused; unregister that set first"),
				*Key, *GetNameSafe(Entry.Owner.Get()));
			return nullptr;
		}
	}

	// The domain refusal (the spike's, verbatim in reason): only MD_UI materials compile
	// the FVaCuusMaterial* permutations (ShouldCompilePermutation gates on it — Slate's
	// own runtime-proven gate, SlateMaterialShader.cpp:29-32). Anything else has no pair to
	// draw with and would draw NOTHING — not a default: the engine's fallback material for
	// MD_UI is WorldGridMaterial, an MD_Surface material (Material.cpp:581-594,
	// BaseEngine.ini:155), which never carries the pair either.
	const UMaterial* BaseMaterial = Material->GetMaterial();
	if (!BaseMaterial || BaseMaterial->MaterialDomain != EMaterialDomain::MD_UI)
	{
		UE_LOG(LogVaCuus, Error,
			TEXT("StyleSet: '%s' (key '%s') is not a User Interface (MD_UI) domain material — refused. The material ")
			TEXT("tier compiles its shaders for MD_UI only (the Slate permutation gate, SlateMaterialShader.cpp:29-32)."),
			*Material->GetPathName(), *Key);
		return nullptr;
	}

	// The scene-texture/VT refusal (material-decorators.md §3), on the honest game-side
	// queryable: the compiled shader map's own bits. FMaterialShaderMap::
	// NeedsSceneTextures()/NeedsGBuffer() read FMaterialCompilationOutput
	// (MaterialShared.h:1828, :1834) and GetNumVirtualTextureStacks() reads the uniform
	// expression set's VT stacks (:1867) — the same facts TextureGraph refuses draw-
	// materials on (FxMaterial_DrawMaterial.cpp:145-162). Reached through
	// GetGameThreadShaderMap() (MaterialShared.h:2778-2782, game-thread checked); the
	// render-thread twin FMaterial::NeedsSceneTextures() is explicitly not callable here
	// (check(IsInParallelRenderingThread()), MaterialShared.cpp:1050-1052).
	// The query key is engine-dependent (feature level before 5.7, shader platform after);
	// VaCuusCompat::MaterialQueryTarget is where that is written down.
	if (const FMaterialResource* Resource = Material->GetMaterialResource(VaCuusCompat::MaterialQueryTarget()))
	{
		if (const FMaterialShaderMap* ShaderMap = Resource->GetGameThreadShaderMap())
		{
			if (ShaderMap->NeedsSceneTextures() || ShaderMap->NeedsGBuffer())
			{
				UE_LOG(LogVaCuus, Error,
					TEXT("StyleSet: '%s' (key '%s') samples scene textures / the GBuffer — refused. There is no scene ")
					TEXT("behind the replay pass; the .usf compiles with SCENE_TEXTURES_DISABLED and such a material ")
					TEXT("could only ever draw defaults (material-decorators.md §3)."),
					*Material->GetPathName(), *Key);
				return nullptr;
			}
			if (ShaderMap->GetNumVirtualTextureStacks() > 0)
			{
				UE_LOG(LogVaCuus, Error,
					TEXT("StyleSet: '%s' (key '%s') samples virtual textures — refused. The replay pass runs raw RHI ")
					TEXT("with no VT feedback wired (material-decorators.md §3)."),
					*Material->GetPathName(), *Key);
				return nullptr;
			}
		}
		else
		{
			// THE DOCUMENTED LIMITATION, not a silent pass: while the shader map is still
			// async-compiling (editor only — cooked materials load their maps inline)
			// there is nothing to read the bits from. Accepted; a scene-texture material
			// slipping through here draws defaults (the .usf hard-off), never garbage.
			UE_LOG(LogVaCuus, Verbose,
				TEXT("StyleSet: '%s' (key '%s') has no game-thread shader map yet (still compiling?) — the ")
				TEXT("scene-texture/VT validation is skipped for it"),
				*Material->GetPathName(), *Key);
		}
	}

	return Material;
}
// Parameter metadata is resolved before the entry becomes visible to either consumer.
// Keep registration defaults stable across unrelated registry publications and live MID edits.
bool PrepareMaterial(FVaCuusStyleEntry& Entry, UMaterialInterface* Source,
	const FVaCuusMaterialControls& Controls, UVaCuusSubsystem* Writer)
{
	check(IsInGameThread());
	const bool bManaged = !Controls.Scalars.IsEmpty() || !Controls.Vectors.IsEmpty();
	if (bManaged && (Entry.bStatic || !Writer || Source->IsA<UMaterialInstanceDynamic>()))
	{
		UE_LOG(LogVaCuus, Error, TEXT("StyleSet: '%s' needs a non-static material or constant instance and a registering subsystem for parameter controls"), *Entry.Key);
		return false;
	}
	Entry.Catalog = MakeShared<FJsonObject>();
	Entry.Catalog->SetStringField(TEXT("asset"), Source->GetPathName());
	Entry.Catalog->SetStringField(TEXT("description"), Controls.Description);
	Entry.Catalog->SetBoolField(TEXT("static"), Entry.bStatic);
	if (!Controls.PreviewEffect.IsEmpty() || !Controls.PreviewColor.IsEmpty())
	{
		auto Preview = MakeShared<FJsonObject>();
		if (!Controls.PreviewEffect.IsEmpty()) Preview->SetStringField(TEXT("effect"), Controls.PreviewEffect);
		if (!Controls.PreviewColor.IsEmpty()) Preview->SetStringField(TEXT("color"), Controls.PreviewColor);
		Entry.Catalog->SetObjectField(TEXT("preview"), Preview);
	}
	const auto Parameters = MakeShared<FJsonObject>();
	Entry.Catalog->SetObjectField(TEXT("parameters"), Parameters);
	TSet<FName> Names;
	for (const bool bVector : {false, true})
	{
		for (const auto& Pair : bVector ? Controls.Vectors : Controls.Scalars)
		{
			const FName Name = Pair.Key.Len() < NAME_SIZE ? FName(*Pair.Key) : NAME_None;
			const FHashedMaterialParameterInfo Info(Name);
			FLinearColor Value = FLinearColor::Black;
			if (Name.IsNone() || Names.Contains(Name) ||
				!(bVector ? Source->GetVectorParameterValue(Info, Value) : Source->GetScalarParameterValue(Info, Value.R)) ||
				!FMath::IsFinite(Value.R) || !FMath::IsFinite(Value.G) || !FMath::IsFinite(Value.B) || !FMath::IsFinite(Value.A))
			{
				UE_LOG(LogVaCuus, Error, TEXT("StyleSet: '%s' has invalid, missing or duplicate %s parameter '%s'"),
					*Entry.Key, bVector ? TEXT("vector") : TEXT("scalar"), *Pair.Key);
				return false;
			}
			Names.Add(Name);
			Entry.Writable.Add(Pair.Key, FVaCuusStyleSnapshot::FParameter{Name, bVector});
			const auto Parameter = MakeShared<FJsonObject>();
			Parameter->SetStringField(TEXT("description"), Pair.Value);
			Parameter->SetStringField(TEXT("type"), bVector ? TEXT("vector") : TEXT("scalar"));
			if (bVector)
			{
				TArray<TSharedPtr<FJsonValue>> Channels;
				for (const float Channel : {Value.R, Value.G, Value.B, Value.A})
				{
					Channels.Add(MakeShared<FJsonValueNumber>(Channel));
				}
				Parameter->SetArrayField(TEXT("default"), Channels);
			}
			else
			{
				Parameter->SetNumberField(TEXT("default"), Value.R);
			}
			Parameters->SetObjectField(Pair.Key, Parameter);
		}
	}
	Parameters->Values.KeySort([](const auto& A, const auto& B) { return FCString::Strcmp(*A, *B) < 0; });
	if (bManaged)
	{
		Source = UMaterialInstanceDynamic::Create(Source, GetTransientPackage());
		if (!Source)
		{
			UE_LOG(LogVaCuus, Error, TEXT("StyleSet: cannot create material instance for '%s'"), *Entry.Key);
			return false;
		}
	}
	Entry.Material = TStrongObjectPtr<UMaterialInterface>(Source);
	return true;
}
} // namespace

int32 FVaCuusStyleRegistry::RegisterStyleSet(UVaCuusStyleSet* StyleSet, UVaCuusSubsystem* Writer)
{
	check(IsInGameThread());

	if (!StyleSet)
	{
		UE_LOG(LogVaCuus, Error, TEXT("RegisterStyleSet(null) refused"));
		return 0;
	}

	for (const FVaCuusStyleEntry& Entry : GEntries)
	{
		if (Entry.Owner.Get() == StyleSet)
		{
			UE_LOG(LogVaCuus, Error,
				TEXT("RegisterStyleSet: '%s' is already registered — refused whole; unregister it first"),
				*StyleSet->GetPathName());
			return 0;
		}
	}

	int32 NumAccepted = 0;
	for (const TPair<FString, TObjectPtr<UMaterialInterface>>& Pair : StyleSet->Materials)
	{
		UMaterialInterface* Material = ValidateEntry(Pair.Key, Pair.Value.Get());
		if (!Material)
		{
			continue;
		}

		FVaCuusStyleEntry Entry;
		Entry.Key = Pair.Key;
		Entry.bStatic = StyleSet->StaticMaterials.Contains(Pair.Key);
		Entry.Owner = StyleSet;
		// All siblings leave with the writer, including read-only decorations from the same set.
		if (!StyleSet->MaterialControls.IsEmpty()) Entry.Writer = Writer;
		if (!PrepareMaterial(Entry, Material, StyleSet->MaterialControls.FindRef(Pair.Key), Writer)) continue;
		Entry.StableId = GNextStableId++;
		GEntries.Add(MoveTemp(Entry));
		++NumAccepted;
	}

	// Republished even when everything was refused: the VERSION is the observable a
	// caller (and the test) uses to see the registration was processed at all.
	RepublishAll();

	UE_LOG(LogVaCuus, Log, TEXT("RegisterStyleSet('%s'): %d of %d entries accepted, snapshot v%llu (%d live total)"),
		*StyleSet->GetPathName(), NumAccepted, StyleSet->Materials.Num(), GVersion, GEntries.Num());
	return NumAccepted;
}

namespace
{
void ReleaseStyles(const UObject& Owner, TFunctionRef<bool(const FVaCuusStyleEntry&)> Matches)
{
	check(IsInGameThread());

	FVaCuusPendingRelease Pending;
	for (int32 Index = GEntries.Num() - 1; Index >= 0; --Index)
	{
		if (Matches(GEntries[Index]))
		{
			Pending.Roots.Add(MoveTemp(GEntries[Index].Material));
			GEntries.RemoveAt(Index);
		}
	}

	if (Pending.Roots.Num() == 0)
	{
		UE_LOG(LogVaCuus, Verbose, TEXT("UnregisterStyleSet('%s'): nothing registered under it"), *Owner.GetPathName());
		return;
	}

	// Replacement mirror first, then the fence: BeginFence() enqueues behind the mirror
	// command, so a completed fence proves the render thread can no longer resolve the
	// removed ids — only then may the roots drop and GC free the materials (whose proxy
	// deletion rides its own, later render command). Same AFTER-the-last-consumer shape
	// as RetireBufferResources' deferred release.
	const int32 NumRemoved = Pending.Roots.Num();
	RepublishAll();
	Pending.Fence.BeginFence();
	GPendingReleases.Add(MoveTemp(Pending));

	UE_LOG(LogVaCuus, Log,
		TEXT("UnregisterStyleSet('%s'): %d entr%s removed, snapshot v%llu (%d live; live draws naming the removed keys ")
		TEXT("now skip with a latched log)"),
		*Owner.GetPathName(), NumRemoved, NumRemoved == 1 ? TEXT("y") : TEXT("ies"), GVersion, GEntries.Num());
}
} // namespace

void FVaCuusStyleRegistry::UnregisterStyleSet(UVaCuusStyleSet* StyleSet, UVaCuusSubsystem* Requester)
{
	check(IsInGameThread());
	if (!StyleSet) return;
	ReleaseStyles(*StyleSet, [StyleSet, Requester](const FVaCuusStyleEntry& Entry)
	{
		return Entry.Owner.Get() == StyleSet &&
			(!Requester || Entry.Writer.IsExplicitlyNull() || Entry.Writer.Get() == Requester);
	});
}

void FVaCuusStyleRegistry::UnregisterWriter_GameThread(UVaCuusSubsystem* Writer)
{
	check(IsInGameThread());
	if (!Writer) return;
	ReleaseStyles(*Writer, [Identity = TWeakObjectPtr<UVaCuusSubsystem>(Writer)](const FVaCuusStyleEntry& Entry)
	{
		return Entry.Writer.HasSameIndexAndSerialNumber(Identity);
	});
}

#if WITH_DEV_AUTOMATION_TESTS
const UMaterialInterface* FVaCuusStyleRegistry::GetRegisteredMaterialForTest_GameThread(const FString& Key)
{
	check(IsInGameThread());
	for (const auto& Entry : GEntries)
	{
		if (Entry.Key == Key) return Entry.Material.Get();
	}
	return nullptr;
}
#endif

FString FVaCuusStyleRegistry::GetMaterialCatalogJson_GameThread()
{
	check(IsInGameThread());
	return GCurrentSnapshot ? GCurrentSnapshot->CatalogJson : TEXT("{\"version\":1,\"materials\":{}}");
}

bool FVaCuusStyleRegistry::ApplyMaterialParameter_GameThread(
	const UObject* Writer, uint64 Id, FName Parameter, bool bVector, const FLinearColor& Value)
{
	check(IsInGameThread());
	if (!Writer || !FMath::IsFinite(Value.R) || !FMath::IsFinite(Value.G) ||
		!FMath::IsFinite(Value.B) || !FMath::IsFinite(Value.A)) return false;
	for (const auto& Entry : GEntries)
	{
		if (Entry.StableId != Id) continue;
		if (Entry.Writer.Get() != Writer) return false;
		for (const auto& Pair : Entry.Writable)
		{
			if (Pair.Value.Name != Parameter || Pair.Value.bVector != bVector) continue;
			auto* Instance = CastChecked<UMaterialInstanceDynamic>(Entry.Material.Get());
			if (bVector) Instance->SetVectorParameterValue(Parameter, Value);
			else Instance->SetScalarParameterValue(Parameter, Value.R);
			return true;
		}
		return false;
	}
	return false;
}

uint64 FVaCuusStyleRegistry::GetVersion_GameThread()
{
	check(IsInGameThread());
	return GVersion;
}

int32 FVaCuusStyleRegistry::GetNumEntries_GameThread()
{
	check(IsInGameThread());
	return GEntries.Num();
}

int32 FVaCuusStyleRegistry::GetNumPendingReleases_GameThread()
{
	check(IsInGameThread());
	return GPendingReleases.Num();
}

TSharedPtr<const FVaCuusStyleSnapshot> FVaCuusStyleRegistry::GetSnapshot_GameThread()
{
	check(IsInGameThread());
	return GCurrentSnapshot;
}

void FVaCuusStyleRegistry::TickDeferredReleases_GameThread()
{
	check(IsInGameThread());

	// Multi-PIE calls this once per subsystem per frame; the empty check keeps that a
	// single branch for everyone past the first.
	for (int32 Index = GPendingReleases.Num() - 1; Index >= 0; --Index)
	{
		if (GPendingReleases[Index].Fence.IsFenceComplete())
		{
			GPendingReleases.RemoveAt(Index);
		}
	}
}

void FVaCuusStyleRegistry::FlushPendingReleases_GameThread()
{
	check(IsInGameThread());

	if (GPendingReleases.Num() == 0)
	{
		return;
	}

	// Wait, not poll: teardown gets no later turn.
	for (FVaCuusPendingRelease& Pending : GPendingReleases)
	{
		Pending.Fence.Wait();
	}
	GPendingReleases.Empty();
}

void FVaCuusStyleRegistry::PublishToUIThread(FVaCuusUIThread& UIThread)
{
	check(IsInGameThread());

	if (GCurrentSnapshot.IsValid())
	{
		UIThread.EnqueueSetStyleSnapshot(GCurrentSnapshot);
	}
}

void FVaCuusStyleRegistry::InstallSnapshot(const TSharedPtr<const FVaCuusStyleSnapshot>& Snapshot)
{
	checkf(Snapshot.IsValid(), TEXT("InstallSnapshot(null) — the drain never enqueues one and neither may a test"));

	// THE IMMUTABILITY OBSERVABLE (spec §3.3): publish-by-replacement means versions only
	// ever move forward. Equality is legal — the same snapshot re-published to a
	// restarted UI thread (PublishToUIThread) — a regression means somebody mutated or
	// replayed history, which is exactly the bug this checkf exists to catch.
	checkf(!GInstalledSnapshot.IsValid() || Snapshot->Version >= GInstalledSnapshot->Version,
		TEXT("Style snapshot version regressed (%llu after %llu) — snapshots are publish-by-replacement and immutable"),
		Snapshot->Version, GInstalledSnapshot.IsValid() ? GInstalledSnapshot->Version : 0);

	GInstalledSnapshot = Snapshot;
}

TSharedPtr<const FVaCuusStyleSnapshot> FVaCuusStyleRegistry::GetInstalledSnapshot()
{
	return GInstalledSnapshot;
}

const FMaterialRenderProxy* FVaCuusStyleRegistry::ResolveProxy_RenderThread(uint64 StableId)
{
	check(IsInRenderingThread());
	const FMaterialRenderProxy* const* Found = GProxyMirror_RenderThread.Find(StableId);
	return Found ? *Found : nullptr;
}

void FVaCuusStyleRegistry::InstallRenderHooks(FVaCuusMaterialPreWarmHook PreWarm, FVaCuusStyleReservedKeyHook IsReservedKey)
{
	check(IsInGameThread());
	GPreWarmHook = PreWarm;
	GReservedKeyHook = IsReservedKey;
}

void FVaCuusStyleRegistry::Shutdown_GameThread()
{
	check(IsInGameThread());

	GEntries.Empty();
	GCurrentSnapshot.Reset();
	GInstalledSnapshot.Reset();
	GPreWarmHook = nullptr;
	GReservedKeyHook = nullptr;

	// The mirror holds raw proxy pointers whose owners are about to lose their roots:
	// clear it on the render thread and wait, so nothing can resolve a proxy after the
	// roots below drop. The mirror itself holds no RHI refs — a map of pointers.
	if (GIsThreadedRendering || IsInGameThread())
	{
		ENQUEUE_RENDER_COMMAND(VaCuusStyleMirrorShutdown)(
			[](FRHICommandListImmediate&) { GProxyMirror_RenderThread.Empty(); });
		FlushRenderingCommands();
	}
	else
	{
		GProxyMirror_RenderThread.Empty();
	}

	FlushPendingReleases_GameThread();
}
