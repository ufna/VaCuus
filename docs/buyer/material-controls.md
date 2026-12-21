# Drive Unreal UI materials from game data

Use a single material to draw a shield in a HUD, a loot frame on a card or a meter in a menu. The Unreal project chooses which scalar and vector parameters scripts can change. A script can discover those names, their types and authored defaults from the running game.

## Try Material Lab

Run `vacuus.Feature lab` in a development game. Change the power and tint in the sample. The [script](../../Content/DevUI/MaterialLab/lab.js) uses the same API as a game HUD. To capture the [document](../../Content/DevUI/MaterialLab/lab.rml) with [Preview](preview.md), run from the plugin root.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/MaterialLab/lab.rml \
  --root Content/DevUI --size 1600x900 --out lab.png
```

Preview uses [the exported catalog](../../Content/DevUI/materials.json) and a preset shader for each effect. Use Unreal to judge the actual material graph, blend mode and final colors.

## Register a key

Create a **VaCuus Style Set** data asset. Add a cooked **User Interface** material or constant instance under `Materials` with a unique key such as `hud-shield`. In `Material Controls`, add the same key, a description and the parameters to expose. Each map entry pairs the name in the graph with a description for tools. On the VaCuus subsystem, call **Register Style Set** before opening the document. Check the returned count and the game log for refusals.

The same setup in C++ uses a preloaded material. Keep the returned style set in a `UPROPERTY()` on your game object for explicit removal with `UI->UnregisterStyleSet(Styles)`. Ensure the material is referenced by a cooked asset.

```cpp
#include "VaCuusStyleSet.h"
#include "VaCuusSubsystem.h"

UVaCuusStyleSet* RegisterShield(UVaCuusSubsystem* UI, UMaterialInterface* Shield)
{
    auto* Styles = NewObject<UVaCuusStyleSet>(UI);
    const FString Key = TEXT("hud-shield");
    Styles->Materials.Add(Key, Shield);
    auto& Controls = Styles->MaterialControls.FindOrAdd(Key);
    Controls.Description = TEXT("Shield around the player portrait");
    Controls.Scalars.Add(TEXT("Power"), TEXT("Shield charge from 0 to 1"));
    Controls.Vectors.Add(TEXT("Tint"), TEXT("Linear RGBA"));
    Controls.PreviewEffect = TEXT("shield");
    Controls.PreviewColor = TEXT("#28edff");
    return UI->RegisterStyleSet(Styles) == 1 ? Styles : nullptr;
}
```

```css
#portrait-shield {
    width: 144px;
    height: 144px;
    decorator: shader(hud-shield);
}
```

A key with exposed parameters gets its own dynamic material instance. Its source asset stays unchanged. An empty parameter list keeps the material read-only for scripts. Use `StaticMaterials` only for immutable brushes with no time animation, changing textures or parameter updates. A static key with writable parameters is rejected. Missing parameters, duplicate names including case variants, type mismatches and a dynamic instance used as a writable parent also reject that key. Other valid keys in the same set can still register.

## Write from a document

```js
const catalog = vacuus.materials();
const shield = catalog.materials['hud-shield'];
if (shield?.parameters.Power?.type === 'scalar') {
    const queued = vacuus.setMaterialScalar('hud-shield', 'Power', 0.75);
    if (!queued) console.warn('Shield update was rejected');
}
vacuus.setMaterialVector('hud-shield', 'Tint', 0.08, 0.6, 1, 1);
```

Use the **exact spelling** in the catalog. Both setters take finite numbers within the float range. Vectors require four components in linear RGBA order and can carry HDR values. A description such as “0 to 1” documents the intended range. Clamp gameplay inputs where needed. Texture references and material asset paths stay under game control.

`true` means the update entered the bounded UI-to-game queue. A full queue, unknown name, wrong type or invalid number returns `false`. The game thread applies writes to the original registration. It discards writes from another game instance, destroyed views and removed or replaced registrations.

Keys are process-wide. All elements and views drawing the same key see the same result. Use different keys for independently animated portraits, players or PIE clients. The registering subsystem releases its controlled sets on shutdown. Register replacements before reloading the document so its decorators resolve the new keys.

## Bind to a model

`bindMaterialParameter` from `@vacuus/preact/game` samples once, subscribes through `vacuus.onModelChange`, and skips unchanged values. Its return value removes the subscription. Supply a number, a four-component tuple or `null` to skip an update. A rejected write can retry on the next model change.

```tsx
import { useLayoutEffect } from '@vacuus/preact';
import { bindMaterialParameter } from '@vacuus/preact/game';

export function useShieldCharge() {
    useLayoutEffect(() =>
        bindMaterialParameter('hud', 'hud-shield', 'Power', model => {
            const charge = model.get('ShieldPercent');
            return typeof charge === 'number' ? Math.min(1, Math.max(0, charge / 100)) : null;
        }), []);
}
```

For plain JavaScript, call the setter once on load and subscribe to the model. Call `stop()` when the binding ends.

```js
const hud = vacuus.model('hud');
function syncTint() {
    const hit = hud.get('RecentlyHit');
    if (typeof hit !== 'boolean') return;
    vacuus.setMaterialVector('hud-shield', 'Tint', hit ? 1 : 0.08, 0.6, 1, 1);
}
syncTint();
const stop = vacuus.onModelChange('hud', syncTint);
```

## Export for an agent

Start the [development agent](agent-tools.md) and wait for the desired style sets to register. Use a matching CLI. From the plugin root, with `UE_PROJECT` set to the absolute path of the host `.uproject`, run the first command in one terminal and the second in another.

```sh
"$UE_EDITOR" "$UE_PROJECT" -game -VaCuusAgent=lab -ExecCmds="vacuus.Feature lab"
Intermediate/Preview/vacuus materials --project "$UE_PROJECT" --session lab --out materials.json
```

The CLI prints JSON and optionally writes a new `.json` file up to the 4 MiB Preview limit. Existing files are protected. Review the export, including project asset paths, before placing it at `materials.json` in the Preview root. The MCP tool `vacuus_materials` takes no arguments and returns the catalog in `catalog`. It works before a view opens. In Blueprints use **Get Material Catalog Json** on the subsystem.

A version 1 catalog contains every successfully registered style key. The defaults come from the source at registration time and stay stable during updates. Calling `vacuus.materials()` returns a fresh copy. A minimal example follows.

```json
{
  "version": 1,
  "materials": {
    "hud-shield": {
      "description": "Shield around the player portrait",
      "asset": "/Game/UI/M_Shield.M_Shield",
      "static": false,
      "parameters": {
        "Power": { "type": "scalar", "default": 1, "description": "Shield charge from 0 to 1" },
        "Tint": { "type": "vector", "default": [1, 1, 1, 1], "description": "Linear RGBA" }
      },
      "preview": { "effect": "shield", "color": "#28edff" }
    }
  }
}
```

The optional `preview` fields select a preset and a hex color. Available presets include `gradient`, `box`, `glass`, `plasma`, `holo`, `frost`, `shield`, `loot`, `liquid` and `prism`. Presets use the conventional `Power` and `Tint` names. For other parameters verify the visual effect in Unreal.
