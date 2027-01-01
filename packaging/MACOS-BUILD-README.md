# macOS builds and release coverage

The [Apple silicon ZIP](../README.md#downloads) is the earlier notarised
v1.0.22 release. The v1.0.29 manifest covers Windows and Linux, including
Steam Deck. Keep the Apple package and its original version together.

Use [Building DKR-R](../docs/BUILDING.md#macos) for Xcode/Homebrew preparation,
source builds, ad-hoc packaging and Developer ID notarisation. The source kit
contains the dependency lock; first preparation fetches the pinned checkouts.
Preparation checks staged Python/native tools and repairs incomplete stages
without deleting protected source.

Record separate test results for Apple builds, including installation,
launch and online compatibility. See [platform support](../docs/PLATFORMS.md).
