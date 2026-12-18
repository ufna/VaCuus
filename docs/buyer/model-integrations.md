# Drive a VaCuus model from GAS or a ViewModel

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

The two optional source plugins work independently. **VaCuus GAS** shows the local state of an Ability System Component. **VaCuus MVVM** lets the same ViewModel drive UMG and an RML document through Unreal's field notifications. The main VaCuus plugin requires neither integration.

## Install the companions you need

Get the [GAS](https://github.com/ufna/VaCuus/releases/download/v2.4.1/VaCuus-2.4.1-GAS.zip) or [MVVM](https://github.com/ufna/VaCuus/releases/download/v2.4.1/VaCuus-2.4.1-MVVM.zip) source archive, or use the folders below from the checkout. Copy each selected folder into your C++ project's `Plugins/` directory alongside `VaCuus/`. Unreal stops looking for plugins beneath an existing plugin descriptor. Both companions start disabled.

| Copy from the source checkout | Enable in Plugins | Modules for the C++ caller |
| --- | --- | --- |
| `Integrations/VaCuusGAS/` | VaCuus GAS and Gameplay Abilities | `VaCuus`, `VaCuusGAS`, `GameplayAbilities` |
| `Integrations/VaCuusMVVM/` | VaCuus MVVM and UMG Viewmodel | `VaCuus`, `VaCuusMVVM`, `ModelViewViewModel`, `FieldNotification` |

Keep **VaCuus** enabled and rebuild the project's editor target. In a C++ module add the names above to `PrivateDependencyModuleNames` in its `.Build.cs`. Use public dependencies for types exposed by your public headers. A module that directly uses `UVaCuusWidget` also needs `VaCuusRender` and `UMG`. For a project enabling both companions, merge these entries into the existing `Plugins` array in the `.uproject` file. The descriptors enable the underlying engine plugins.

```json
[
  { "Name": "VaCuusGAS", "Enabled": true },
  { "Name": "VaCuusMVVM", "Enabled": true }
]
```

## Bind before loading the document

1. On a **VaCuus View** widget turn off **Auto Load Document**. In the enclosing widget's **Construct**, call **Get View**. For a [CommonUI screen](common-ui.md), use **Prepare VaCuus View** instead.
2. On the game thread, call a Watch node below with the view and the local player's source. Each call creates or updates one model and takes the initial sample. Save each return value as a Blueprint object variable or a `UPROPERTY(Transient)` in C++. Keep the source alive too. The bindings have weak references to the source and view.
3. Check each result before calling **Load Document**. A null result means the binding failed. Give each writer its own model name. Spell it exactly the same way in `data-model` and the Watch call, including case.
4. Call **Stop** on each binding in **Destruct** and before replacing a source. Stop leaves the last values in the view. Start a new binding with the same model name and struct type to switch players or ViewModels. A rebuilt widget has a new view and needs new bindings. A document reload on the same view keeps them.

Changes are one-way. The game samples values on the game thread. VaCuus publishes them on the next UI pulse or [before a document load](setup.md#set-the-first-values-before-loading). The document receives values without direct access to either UObject.

## Show attributes, effects and abilities

Call **Watch VaCuus Ability System** after the component has a world and its ability actor info is initialized. Supply an ordered **Attributes** array using the Gameplay Attribute picker. An empty array gives you effects and abilities alone. In this example the game supplies the attribute for stamina and the screen retains the binding.

```cpp
#include "VaCuusGASBinding.h"
#include "VaCuusView.h"

// Member of the screen
UPROPERTY(Transient)
TObjectPtr<UVaCuusGASBinding> Stats;

void PrepareStats(UVaCuusView* View, UAbilitySystemComponent* ASC, FGameplayAttribute Stamina)
{
    if (Stats) Stats->Stop();
    Stats = UVaCuusGASBinding::WatchAbilitySystem(View, ASC, {Stamina}, TEXT("gas"), 0.1f);
}
```

A document can display every selected value and the current lists with three loops.

```html
<div data-model="gas">
  <div data-for="stat : Attributes">
    <span data-if="stat.Available">{{stat.Attribute}} {{stat.Current}}</span>
  </div>
  <div data-for="effect : Effects">
    {{effect.EffectClass}} × {{effect.Stacks}}
    <span data-if="effect.Duration > 0">{{effect.Remaining}} s</span>
  </div>
  <div data-for="ability : Abilities">
    {{ability.AbilityClass}} Lv. {{ability.Level}}
    <span data-if="ability.Active">Active</span>
  </div>
</div>
```

| Array | Row fields and meaning |
| --- | --- |
| `Attributes` | `AttributeSet`, `Attribute`, `Available`, `Base`, `Current`. A missing set keeps its row with `Available` false and both values zero. With the example selection, `Attributes[0].Current` is stamina after modifiers. |
| `Effects` | `Handle`, `EffectClass`, `Level`, `Stacks`, `Duration`, `Remaining`, `Inhibited`. Durations use game seconds. Infinite effects have −1 for both times. Instant effects can change attributes without leaving a row. |
| `Abilities` | `Handle`, `AbilityClass`, `Level`, `InputId`, `Active`. Input ID defaults to −1 when unassigned. Active reports a running ability. It says nothing about whether activation would succeed. |

Attribute change delegates update the selected rows immediately. A world timer samples all three lists every **Refresh Seconds** of game time, by default 0.1. Use **Refresh** after a grant, removal or a stack change when you need the new state sooner. Setting the interval to zero keeps the attribute listeners and leaves the full refresh to the caller. A short-lived ability or effect can start and finish between samples.

This is the state visible on the chosen component under your game's replication policy. Use class names as lookup keys for your own labels and icons. Handle strings identify local entries, and list order can change. To expose fewer fields or combine the values with your own HUD data, call **Read VaCuus Ability System** once per desired update and copy the selected values from `FVaCuusGASModel` into your own model. Check its Boolean result before reading the output.

## Use a ViewModel struct directly

In a Blueprint derived from **MVVM Base Viewmodel**, make a struct variable called `Progress` with integer members `Collected` and `Goal`. Enable **Field Notify** on `Progress`. Call **Watch VaCuus ViewModel** with that ViewModel instance, **Struct Field** set to `Progress` and **Model Name** set to `quest`. Assign the whole variable when progress changes so its setter raises the notification.

A matching native ViewModel can live in `QuestViewModel.h`.

```cpp
#pragma once

#include "MVVMViewModelBase.h"
#include "QuestViewModel.generated.h"

USTRUCT(BlueprintType)
struct FQuestProgress
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Quest")
    int32 Collected = 0;

    UPROPERTY(BlueprintReadOnly, Category = "Quest")
    int32 Goal = 5;
};

UCLASS(BlueprintType)
class UQuestViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Quest")
    FQuestProgress Progress;

    void SetCollected(int32 Count)
    {
        if (Progress.Collected == Count) return;
        Progress.Collected = Count;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Progress);
    }
};
```

In the screen include `QuestViewModel.h` and `VaCuusMVVMBinding.h`. Store the binding as a member alongside your ViewModel reference.

```cpp
UPROPERTY(Transient)
TObjectPtr<UVaCuusMVVMBinding> Quest;

void PrepareQuest(UVaCuusView* View, UQuestViewModel* ViewModel)
{
    if (Quest) Quest->Stop();
    Quest = UVaCuusMVVMBinding::WatchViewModel(View, ViewModel,
        GET_MEMBER_NAME_CHECKED(UQuestViewModel, Progress), TEXT("quest"));
}
```

The struct is the model root, so the document reads its members directly.

```html
<div data-model="quest">
  <span id="quest-count">{{Collected}} / {{Goal}}</span>
</div>
```

## Map an existing ViewModel to a struct

If the ViewModel already has separate `Collected` and `Goal` integer fields, enable **Field Notify** on each. Call **Watch VaCuus ViewModel Fields**. Connect **Make Instanced Struct** with a value of the desired output type to **Model Template**. Only its type matters. In C++ the equivalent assignment inside the screen is

```cpp
Quest = UVaCuusMVVMBinding::WatchViewModelFields(
    View, ExistingViewModel, FInstancedStruct::Make<FQuestProgress>(), TEXT("quest"));
```

Each exposed top-level struct member must match a FieldNotify source by authored name and reflected type. Extra ViewModel fields stay private to the game. A missing notification or a type mismatch rejects the binding. Use a struct compatible with VaCuus data models. Mark native members `BlueprintReadOnly`, `BlueprintReadWrite` or editable, and keep UObject references out of the model.

Both MVVM nodes accept Blueprint-visible properties and public, parameterless Blueprint-pure instance getters with a return value. Match a getter by its function name and broadcast its notification whenever a dependency changes. Keep getters free of side effects. An individual field notification only reads that field in the projection. **Refresh** explicitly samples all selected fields, which is useful after a culture change or a silent C++ assignment. Recreate the view and subscriptions after recompiling a bound Blueprint struct.

## Verify the wiring

Run `VaCuus.GAS.AbilitySystemModel` and `VaCuus.MVVM.FieldNotifyModel` in editor automation with the corresponding companion enabled. The GAS test applies and removes a modifier and activates a granted ability. The MVVM test exercises a struct, a scalar property and a computed getter. Both tests read back values from a real RML layout and check what happens after stopping the binding.
