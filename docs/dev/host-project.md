# The host project, the two working trees, and what removes the duplication

Repo-internal. This page does not ship in the plugin package (`Config/FilterPlugin.ini`
includes `docs/buyer/...` and nothing else under `docs/`), which is why it may name
machine paths — a buyer's README must not.

It used to live in `README.md`, where it was the bulk of the page and where a Fab buyer
would have read absolute paths from the author's dev box.

## Building and testing

Development and testing happen in a separate host project that is **not** part of this
repository, so the repo stays a clean plugin folder. On this machine that host is
`/w/Unreal/VcHost`, and the plugin reaches it as a **git clone** at
`VcHost/Plugins/VaCuus` whose `origin` is the canonical checkout `/w/Unreal/VaCuus`.

The primary Linux development SDK is Unreal Engine 5.9.0 from Epic's
`5.9.0-release` tag, installed at `/w/Unreal/UE5.9`. The workspace registers
it as `5.9` for `VcHost.uproject`. The editor and game targets use
`BuildSettingsVersion.Latest` and `EngineIncludeOrderVersion.Latest` to
pick up the selected SDK's defaults.

After running `Setup.sh` in a fresh 5.9 source checkout, run
`Engine/Build/BatchFiles/BuildUBT.sh` from the engine root to publish
UnrealBuildTool where the Linux build wrapper loads it. For the first build,
also build `ShaderCompileWorker Linux Development` so the editor can compile
missing shaders.

For packaging, keep the iOS resources when running `Setup.sh`. Even on Linux,
AutomationTool builds its iOS script assembly, whose resource file references
`GreenCheck.png` and `GreyCheck.png` in
`Engine/Source/Programs/AutomationTool/IOS/Resources`. The two files can also
be restored from an existing SDK if their SHA-1 hashes match `Commit.gitdeps.xml`.

Build the editor target:

```bash
/w/Unreal/UE5.9/Engine/Build/BatchFiles/Linux/Build.sh \
    VcHostEditor Linux Development -project=/w/Unreal/VcHost/VcHost.uproject
```

Build the monolithic game target:

```bash
/w/Unreal/UE5.9/Engine/Build/BatchFiles/Linux/Build.sh \
    VcHost Linux Development -project=/w/Unreal/VcHost/VcHost.uproject
```

For a loose staged game check, run UAT `BuildCookRun` with `-cook -stage`.
Keep the default editor-content settings so the bundled Landmass plugin can
cook its engine materials. Omit `-SkipPak` for loose staging because that flag
expects previously staged archives.

Run the automation suite and read its results from `VcHost/Saved/Logs/VcHost.log`.
The semicolon passes `Quit` to Automation so the editor exits after the suite.

```bash
/w/Unreal/UE5.9/Engine/Binaries/Linux/UnrealEditor-Cmd /w/Unreal/VcHost/VcHost.uproject \
    -ExecCmds="Automation RunTests VaCuus; Quit" -unattended -nullrhi -nosplash
```

No editor may be running while you build — it holds the module `.so` files open.

To verify discovery of other plugins' document roots, build the editor and run:

```bash
python3 Tools/plugin_roots_check.py /w/Unreal/UE5.9 /w/Unreal/VcHost/VcHost.uproject
```

This Linux check installs temporary content-only plugins before editor startup, including
two roots whose directories differ only by case when the filesystem permits it. It verifies
the core automation tests ran without skipping plugin discovery, reads results from a dedicated
log under `Saved/Logs`, stops its editor by PID, and removes its fixtures. Pass `--filter VaCuus`
to run the full suite with these roots. It requires an existing editor build and Python 3.

`CLAUDE.md` carries the rest of the dev-loop hazards; this page is the part about the
tree layout itself.

## Linux validation and GitHub Actions

Run the same checks as the Unreal job from a real checkout at `<project>/Plugins/VaCuus`. Set `UE_ROOT` to the directory containing `Engine` and `UE_PROJECT` to the host's absolute `.uproject` path. The file name must match the game target, with an `Editor` suffix for the editor target.

```bash
Tools/ci_unreal.sh
```

The script builds both Development targets and runs the VaCuus suite on NullRHI. It checks the number of discovered tests, the individual outcomes, selected test names and the final automation exit status. For a Vulkan host, [build Preview](../buyer/preview.md#build-once-on-linux) first, then run `UE_VULKAN=1 Tools/ci_unreal.sh`. This adds the GPU suite and an exact pixel comparison on the rounded Grid fixture. Logs and images go into a new directory under `Saved/UnrealCI` or `UE_REPORTS`.

The Game UI workflow runs the component tests and Linux Preview on GitHub runners. Its separate Unreal job requires an isolated, ephemeral Linux x64 runner with the `vacuus-ue` label, Git LFS, a licensed Unreal installation and the Linux toolchain. Restrict its runner group to the trusted workflow on master. Never attach a personal workstation to a public pull request workflow. Only a manual workflow run on master with `run_unreal` checked can start the engine. Pushes and pull requests always skip it. It uses the project in `Tools/Benchmark` as a host with benchmarking disabled.

| Repository variable | Value |
| --- | --- |
| `VACUUS_UNREAL_CI` | `1` allows a manually requested Unreal job on a configured runner. Otherwise it is skipped. |
| `VACUUS_UE_ROOT` | Path to the Unreal installation on that runner. |
| `VACUUS_UE_VULKAN` | `1` also requires a working Vulkan device and the Preview build dependencies. |

## The two-working-trees hazard

**Read this before concluding that live reload is broken.** The canonical checkout and the
copy the editor loads are two separate directories, so they are two sets of **inodes** —
and `inotify` watches inodes, not paths. A watch registered on
`VcHost/Plugins/VaCuus/Content/DevUI` therefore cannot see an edit made to
`/w/Unreal/VaCuus/Content/DevUI/…`, and the failure is completely silent: no event, no
reload, no log line, not even `reloaded 0 view(s)`.

Two things now make it loud rather than silent, both at editor startup in `LogVaCuus`:

* the watcher's startup line names the watched roots **and states the consequence**;
* if the plugin directory is a git checkout whose remote is a local path that also has a
  `Content/DevUI`, a warning names that second tree explicitly.

The second check reads a fact off disk (`.git/config`), so it cannot see two clones that
both point upstream, or a `cp -r` copy. If live reload does nothing, grep the log for
`Live reload watching` and confirm that the file you saved is under one of the roots it
names.

## Arrangements that do and do not remove the duplication

Measured on UE 5.8.1 at `/w/Unreal/UnrealEngine`, 2026-07-30:

| Arrangement | Result |
| --- | --- |
| **Clone into `Plugins/`** (current) | Builds with UBA. Two inode sets — the hazard above. |
| **Symlink into `Plugins/`** | **Build fails.** UBA's file detours track the symlinked path and the real path as two different files and abort renaming `.o.tmp`: `ASSERT: rename: cross-process rename-while-open … UbaDetoursSharedPosix.inl:1158`. Only the plugin's own modules fail. `-NoUBA`, or `bAllowUBAExecutor=false` in `<Project>/Saved/UnrealBuildTool/BuildConfiguration.xml` (the only project-scoped config UBT reads — `UnrealBuildTool/Configuration/Xml/XmlConfig.cs:123-133`, and it is under `Saved/`, so a `.gitignore` rule must whitelist it), builds fine — so this arrangement costs UBA but does remove the duplication. |
| **`git worktree`** | No help. A linked worktree is a separate checkout with its own files, so it is still two inode sets. It fixes divergence in git, not live reload. |
| **Hard-linked `Content/`** | No help, and worse than it looks. Editors save by write-to-temp-then-rename — the shape the watcher's own filter is built around — which replaces the directory entry and breaks the link, so the two copies silently diverge after the first save. `git checkout` does the same. |
| **`AdditionalPluginDirectories` in the `.uproject`** | **Works, with UBA on.** Verified end to end: full plugin rebuild, plugin mounted, `IPlugin::GetContentDir()` and the watcher both resolved to the external tree, whole automation suite green. This removes the duplication entirely — there is only one checkout and no symlink. |

If you take the last option, note the trap: the entry must name a **parent** of the plugin
directory, not the plugin directory itself. UBT's `EnumeratePlugins` only looks for
`.uplugin` files inside *subfolders* of the search root
(`EpicGames.Build/System/EnumeratePlugins.cs:81-107`, and its doc comment says so), while
the runtime `FPluginManager::FindPluginsInDirectory` seeds its queue with the search root
itself (`Runtime/Projects/Private/PluginManager.cpp:1177-1203`). Point it straight at the
plugin and you get the worst outcome of the two: the editor mounts the plugin and UBT
never builds its modules.
