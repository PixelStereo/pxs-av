# Contributing

pxs-av is available under the AGPL **and** under a commercial licence, so the copyright holder must be free to relicense
every line of it. Read [LICENSING.md](LICENSING.md) before opening a pull request.

## Contributor licence

By submitting a contribution (a pull request, a patch, an issue with code), you confirm that:

1. you wrote it, or have the right to submit it under these terms (no code copied from a source whose licence does not
   allow it, nothing your employer owns without their written consent);
2. you license it to the project's copyright holder (Pixel Stereo) under the **AGPL-3.0-only** with the
   [additional permission](LICENSE-EXCEPTION.md), **and** grant the holder a perpetual, worldwide, non-exclusive,
   royalty-free, irrevocable licence to use, modify, sublicense and distribute it under any other terms, including
   commercial licences and licences that are not open source;
3. you keep your own copyright in it.

Say so in the pull request description (`I agree to the contributor licence in CONTRIBUTING.md`), and sign off your
commits (`git commit -s`). A contribution without that statement is not merged.

Never add a file of a proprietary SDK to the repository.

## Rules of the code

C++17, no Qt. A runtime that is proprietary or optional is loaded when used, never required to build. New code comes with
tests that need no hardware, SDK or network.

```sh
cmake -S . -B build -DPXS_AV_SANITIZE=ON -DPXS_AV_WARNINGS_AS_ERRORS=ON
cmake --build build
ctest --test-dir build --output-on-failure
reuse lint
```
