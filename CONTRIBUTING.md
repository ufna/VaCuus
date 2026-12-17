# Contributing

Issues and questions are welcome at <https://github.com/ufna/VaCuus/issues> — a report
that names the file, the line and what you observed is worth ten guesses.

By submitting a contribution, you confirm that you have the right to contribute it
and agree to license it under the project's [MIT license](LICENSE.md). Identify any
third-party material and include its license. Please get permission from co-authors
and your employer where needed. No separate CLA is required for new contributions.

Two repository rules worth knowing before you write anything:

- **Comments explain *why* and cite engine or RmlUi source as `file:line`** — and every
  cited line must have actually been opened. A comment that restates the code is noise.
- **Claims need evidence.** For a bugfix, the proof standard is restore-the-bug: break
  it deliberately, watch the specific test fail, restore, and report both outcomes. A
  test that has never been seen to fail is not yet evidence.

The developer-facing build/host-project notes live in `docs/dev/`; the buyer-facing
docs in `docs/buyer/` are the product and follow the same evidence rules.
