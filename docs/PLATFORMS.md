# DKR-R v1.0.29 platforms

Keep each complete package together, including helpers, assets and notices.
See the [published downloads](../README.md#downloads) for each platform and the
[release notes](releases/1.0.29/RELEASE-NOTES.txt) for online compatibility.
Apple silicon users can still install the earlier Mac release.

| Platform | Release download / status | Requirements and scope |
| --- | --- | --- |
| Windows x64 | `DKR-R-1.0.29-Windows-x64.zip` | Windows 10 or newer with a compatible graphics driver. Extract the full ZIP and use its top-level launcher. |
| Linux x86_64 | `DKR-R-Version1.0.29-Linux-x86_64.AppImage` | Compatible Vulkan driver and the recorded glibc/C++ runtime floors. Make the AppImage executable. |
| Steam Deck | `DKR-R-Version1.0.29-SteamDeck-x86_64.AppImage` | Identical application payload to Linux x86_64. Test Gaming Mode and Desktop Mode separately. |
| Linux ARM64 | `DKR-R-Version1.0.29-Linux-aarch64.AppImage` | 64-bit ARM Linux, Vulkan and the recorded system-library floors. QEMU CPU tests do not qualify a physical GPU. |
| macOS · Apple silicon | [DKR-R-1.0.22-macOS-arm64-notarized.zip](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.22/DKR-R-1.0.22-macOS-arm64-notarized.zip) | macOS 12 or later. Extract the ZIP and move **DKR-R.app** to **Applications**. Use the release page for future updates. |
| macOS Intel | No v1.0.29 download | Host checks are separate from a complete game build and public packaging qualification. |
| iOS ARM64 | No v1.0.29 download | Device-adapter compilation is separate from a signed, runnable and device-tested IPA. |
| Android ARM64 | No v1.0.29 download | Current Android releases remain unsupported because performance is not good enough across devices. Historical APKs keep their original version/signing identity. |
| Windows ARM64 / 32-bit targets | No qualified v1.0.29 download | A recognised updater platform name does not establish a supported game build. |

The Windows x64 ZIP includes the CPU Vulkan driver. On Linux, CPU Only
Software Rendering uses Mesa Lavapipe from your distribution. See
[Graphics](GRAPHICS.md) for modes and resolution limits.

An AppImage does not replace the system graphics driver, glibc or C++ runtime.
The release pipeline checks both Linux packages for glibc 2.38,
GLIBCXX_3.4.32 and dependency closure. See the validation record for results. Older
distributions may need a compatible source build. Required non-system linked
libraries are bundled; the desktop/audio/font stack must still be available.

Linux requests launcher GPU acceleration automatically. If it fails, a logged
software fallback remains. The log identifies the SDL renderer and, for OpenGL,
the rasterizer. llvmpipe/softpipe indicates software graphics; it is not evidence
of Steam Deck AMD hardware acceleration. See [launcher performance](TROUBLESHOOTING.md#linux-and-steam-deck-launcher-performance).

Both supported US ROM revisions and the Japanese offline payload are linked
into the release packages. Windows and Linux x86_64 require SSSE3 and SSE4.1.
Ranked uploads accept compatible Windows, Linux, macOS, iOS and Android builds
when their recordings pass verification. Online still
checks architecture, build, floating-point mode, ROM and session content. Two
downloads for different architectures are not a promise of unrestricted cross-play.

Existing Android/Apple users do not need to uninstall their application or delete
saves. Excluded platforms must not receive a differently labelled desktop package
through the updater. See [Building](BUILDING.md) and [Updates](UPDATES.md).
