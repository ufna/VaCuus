# Verifying a VaCuus release

Start from a clean checkout of the tagged commit with Git LFS content present.
Use a new directory for the release. The examples below use 2.6.0.

1. Prepare one source package per engine with [fab_package.sh](../../Tools/fab_package.sh).
   Set the output folder name to `VaCuus` so it becomes the root of the ZIP.
   The `--fast` option applies the distribution filter without compiling the plugin.
   For Fab, use the actual target engine for each archive.
   UE 5.6 through 5.8 run [stage_material_lab.sh](../../Tools/stage_material_lab.sh)
   with the target editor and its Python plugin even in fast mode. This saves the
   seven graphs at the correct package version in a temporary content-only project.
   Changing the descriptor alone leaves unreadable 5.9 assets in older archives.
   Record the exact build coverage in the release notes. Check each final folder
   with `Tools/fab_scan.sh` and `Tools/fab_inventory.sh` before building against it.
   Name the archives `VaCuus-2.6.0-UE5.6.zip` through `VaCuus-2.6.0-UE5.9.zip`.
   For GitHub only, if earlier editors are unavailable, build a clean UE 5.9
   package first and run the following command. The source archives for 5.6–5.8
   include the matching Python generator and omit the 5.9 graphs and Wasm.
   The source inventory verifies the generator byte for byte. All four GitHub packages also include the Niagara material generator in `docs/buyer/author_preview_refraction.py`. The archive check verifies it against the release source and checks the Vault shaders and demo files. Fab packages
   still require all seven native assets.

   ```bash
   python3 Tools/release_archives.py source "$RELEASE_DIR" --base-plugin "$UE59_STAGE/VaCuus"
   ```

2. Use successful Preview runs for the same commit. Save the **Windows Preview**
   artifact `vacuus-preview-windows-x64` as `VaCuus-2.6.0-Preview-Windows-x64.zip`.
   The artifact ZIP already contains both executables at the root. For **Apple
   Silicon Preview**, take the inner ZIP from `macos-preview-package` and rename it
   `VaCuus-2.6.0-Preview-macOS-arm64.zip`. Preserve the executable mode bits.
3. Generate the three companion archives from tracked files. The script refuses
   to overwrite them. Run the verification commands from the repository root
   with `RELEASE_DIR` pointing to the directory containing the other six ZIPs.

```bash
set -eu
python3 Tools/release_archives.py integrations "${RELEASE_DIR:?}"
python3 Tools/release_archives.py verify "$RELEASE_DIR" > "$RELEASE_DIR/SHA256SUMS.txt"
(cd "$RELEASE_DIR" && sha256sum -c SHA256SUMS.txt)
```

Verification checks for duplicate names, corrupt entries, current license text,
third-party notices in the engine and Preview packages, engine version stamps
and companion descriptors. Only the text comparison accepts Windows line endings.
SHA-256 covers the original ZIP bytes.

Upload the nine listed files and `SHA256SUMS.txt` to a draft release. Compare
the uploaded digests to the local files, then check the public downloads after
publishing. Keep the Fab gallery and publisher materials separate.
