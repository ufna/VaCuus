// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusJsLiveState.h"

#if WITH_EDITOR
#include "VaCuusJs.h"
#include "VaCuusJsRuntime.h"
#include "VaCuusJsViewContext.h"

namespace VaCuusJsLiveState
{
static constexpr size_t MaxPayload = 64 * 1024;

static JSValue Serialize(JSContext* Ctx)
{
	JSValue Global = JS_GetGlobalObject(Ctx);
	JSValue Api = JS_GetPropertyStr(Ctx, Global, "vacuus");
	JS_FreeValue(Ctx, Global);
	if (JS_IsException(Api))
	{
		return JS_EXCEPTION;
	}
	if (!JS_IsObject(Api))
	{
		JS_FreeValue(Ctx, Api);
		return JS_UNDEFINED;
	}

	JSValue Hook = JS_GetPropertyStr(Ctx, Api, "saveReloadState");
	JSValue Json = JS_IsException(Hook) ? JS_EXCEPTION : JS_UNDEFINED;
	if (JS_IsFunction(Ctx, Hook))
	{
		JSValue State = JS_Call(Ctx, Hook, Api, 0, nullptr);
		if (JS_IsException(State))
		{
			Json = JS_EXCEPTION;
		}
		else if (!JS_IsPromise(State))
		{
			Json = JS_JSONStringify(Ctx, State, JS_UNDEFINED, JS_UNDEFINED);
		}
		JS_FreeValue(Ctx, State);
	}
	JS_FreeValue(Ctx, Hook);
	JS_FreeValue(Ctx, Api);
	return Json;
}

TArray<char> Save(FVaCuusJsViewContext& View)
{
	JSContext* Ctx = View.GetContext();
	JSValue Json;
	{
		// Both property getters and JSON serialization can execute author code.
		FVaCuusJsEntryGuard Guard(View.GetRuntime(), Ctx, TEXT("vacuus.saveReloadState"));
		Json = Serialize(Ctx);
	}

	TArray<char> Bytes;
	if (JS_IsException(Json))
	{
		// A thrown value can itself be private state. Never stringify it into the log.
		JS_FreeValue(Ctx, JS_GetException(Ctx));
		UE_LOG(LogVaCuusJS, Warning, TEXT("View %u could not serialize reload state. Using initial state."), View.GetViewId());
	}
	else if (JS_IsString(Json))
	{
		size_t Length = 0;
		const char* Utf8 = JS_ToCStringLen(Ctx, &Length, Json);
		if (!Utf8)
		{
			View.GetRuntime().ReportException(Ctx, TEXT("vacuus.saveReloadState"));
		}
		else
		{
			if (Length <= MaxPayload)
			{
				Bytes.Append(Utf8, int32(Length));
				Bytes.Add('\0');
			}
			else
			{
				UE_LOG(LogVaCuusJS, Warning, TEXT("View %u reload state exceeded 64 KiB. Using initial state."), View.GetViewId());
			}
			JS_FreeCString(Ctx, Utf8);
		}
	}
	JS_FreeValue(Ctx, Json);
	return Bytes;
}

void Install(FVaCuusJsViewContext& View, const TArray<char>& Bytes)
{
	check(!Bytes.IsEmpty() && Bytes.Last() == '\0');
	JSContext* Ctx = View.GetContext();
	bool bFailed;
	{
		FVaCuusJsEntryGuard Guard(View.GetRuntime(), Ctx, TEXT("vacuus.reloadState"));
		JSValue Global = JS_GetGlobalObject(Ctx);
		JSValue Api = JS_GetPropertyStr(Ctx, Global, "vacuus");
		JS_FreeValue(Ctx, Global);
		bFailed = JS_IsException(Api);
		if (!bFailed)
		{
			JSValue State = JS_ParseJSON(Ctx, Bytes.GetData(), Bytes.Num() - 1, "<reload-state>");
			bFailed = JS_IsException(State) || JS_SetPropertyStr(Ctx, Api, "reloadState", State) < 0;
		}
		JS_FreeValue(Ctx, Api);
	}
	if (bFailed)
	{
		View.GetRuntime().ReportException(Ctx, TEXT("vacuus.reloadState"));
	}
}
}
#endif
