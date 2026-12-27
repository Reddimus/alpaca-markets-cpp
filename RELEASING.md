# Releasing

Pushing a signed `vX.Y.Z` tag triggers `.github/workflows/release.yml`,
which verifies that the tag matches `CMakeLists.txt` `PROJECT_VERSION`,
extracts release notes from the matching `## [X.Y.Z]` section of
`CHANGELOG.md`, and publishes the GitHub Release.

## Pre-release competitive quality bar

Right before cutting a new release, benchmark the release candidate against the
strongest real-world C++ brokerage and trading SDKs (for example peer
multi-asset market/order SDKs and modern C++20/23 HTTP clients). The release
target is **top 2 in every applicable category**, backed by reproducible
evidence:

- **Features:** API endpoint coverage, fractional quantity and full-width ID
  accuracy, compatibility forwarding headers, retry/error semantics, and
  edge-case handling.
- **Testing:** deterministic offline unit, model-parsing, error-boundary, and
  consumer (`make consumers`) tests without live credentials or redundant bloat.
- **Documentation:** clear, accurate `README.md`, `CONTRIBUTING.md`,
  `CHANGELOG.md`, and runnable examples.
- **Visual aids:** use images, videos, GIFs, SVGs, and Mermaid diagrams
  wherever they clarify architecture, request flows, or workflows as much as
  reasonably possible.
- **Time/space complexity and performance:** measured JSON parsing, allocation,
  and request throughput/latency under realistic workloads.
- **UI/UX, animations, and visual fidelity** *(where applicable to rendered
  docs or CLI/example output)*: clear hierarchy, scannable layout, and readable
  presentation.
- **User and contributor friendliness:** low-friction onboarding for both
  non-technical evaluators (clear overview, installation, quick start) and
  developers/contributors (`make build test lint consumers`, clear module
  boundaries).
- **System design and architecture:** clean OBJECT module boundaries, private
  Glaze boundaries, explicit typed errors, and minimal coupling.
- **Repository leanness and density:** high delivered value per line relative to
  total standing across the other categories—keep documentation, comments, and
  tests as short as reasonably possible without dropping real clarity or
  coverage.

Before every release, actively look for **new categories** relevant to the
library and refresh the list of **competitors and reference examples** so blind
spots do not accumulate across releases.

## Release checklist

1. Run local gates on the release candidate:

   ```sh
   make build test lint consumers
   npx --yes markdownlint-cli2 "**/*.md"
   ```

2. Confirm `CMakeLists.txt` `PROJECT_VERSION`, `include/alpaca/markets/version.hpp`,
   `vcpkg.json`, and `docs/Doxyfile` match `X.Y.Z`, and confirm `CHANGELOG.md`
   contains a populated `## [X.Y.Z]` section. Keep stable install instructions,
   Homebrew and the vcpkg registry pinned to the latest published archive.
3. Merge the release preparation pull request to the default branch and confirm
   CI is green across Linux, macOS, and Windows.
4. Create and push a signed `vX.Y.Z` tag:

   ```sh
   git tag -s vX.Y.Z -m "Release X.Y.Z"
   git push origin vX.Y.Z
   ```

5. Update the stable install instructions, Homebrew formula and vcpkg port
   to `vX.Y.Z` in a follow-up pull request. Compute SHA-256 and SHA-512 from the
   published archive, then update the port tree and baseline in `versions/`. Merging to
   `main` (or running `gh workflow run docs.yml --ref main`) publishes the
   API reference to GitHub Pages.
6. Verify `.github/workflows/release.yml` publishes the GitHub Release with the
   expected notes.
