# DKR-R updates

### Upgrading a Windows installation to v1.0.30

Use **Play → Check for updates**. The updater retires the old managed
`Classic` tree. If other files remain, look for `backup` in the install
directory (or a numbered backup if the name was taken). The new launcher
manages its compatibility engine separately. If an older updater cannot start,
extract the complete Windows ZIP into a fresh writable folder.

## Installing an update

Use **Check for updates** in Play or About DKR-R. Choose **Download update**,
then **Install update and restart** after playing. Startup checks can be turned
off, a version can be skipped, and beta/playtest releases are optional. Stable
releases are the default. A failed check does not stop offline play.

The v1.0.30 update manifest covers Windows x64, Linux x86_64 and Linux ARM64.
Steam Deck uses the Linux x86_64 package. See [Downloads](../README.md#downloads)
for manual installs. Apple platforms and Android have no v1.0.30 package.

**On a Mac with Apple silicon and macOS 12 or later**, download the
[Mac ZIP](https://github.com/ThatGuyMcd/DKR-R/releases/download/Version1.0.22/DKR-R-1.0.22-macOS-arm64-notarized.zip),
quit DKR-R, unzip the archive and drag **DKR-R.app** to **Applications**.
The separate `-updater.zip` contains the same app at the archive root for
compatible in-game updaters. The v1.0.22 Mac app lacks the installer helper,
so use the [release page](https://github.com/ThatGuyMcd/DKR-R/releases/latest)
to install future versions manually.

Finish imports and leave Online before installing. Downloads stop when the
game starts. Partial downloads can resume if the server supports it, and
verified completed downloads can be reused. v1.0.6 needs a manual upgrade to
an updater-enabled version. There is no need to disable signature checks.

## Keeping your data

Background [storage cleanup](STORAGE.md) can release a verified update download after
its handoff completes or recovers. It keeps signed metadata and the newest
verified recovery backup. Unresolved updates retain their recovery files;
cleanup does not use an age limit alone to discard a failed update.

Updates replace application files. Your ROMs, saves, mods, textures, controller
settings and logs stay in your profile. Portable mode keeps portable.txt and
dkr-runtime-data. Restart to apply a pending portable-mode change before updating.

On Windows, start DKR-R.exe at the top of the complete extracted folder. Its
runtime, DLLs and helpers live in libexec/dkr-r. Keep assets and libexec with
the launcher. Do not copy just one executable out of the ZIP. For a manual
upgrade into a new portable folder, copy both portable.txt and your existing
dkr-runtime-data before launching. Normal profile installations reuse the profile.

Linux and Steam Deck replace the whole AppImage at its existing path. The
updater starts the replacement using the AppImage runtime's extract-and-run
mode. Make a manually installed file executable. A read-only folder can keep
playing but cannot accept an in-place update.

If you installed DKR-R through Quiver Launcher, open DKR-R in Quiver and
choose **Update**. Quiver manages the AppImage or ZIP and its installed-version
record together. DKR-R shows this instruction in **Updates** for managed copies.
New Linux and Steam Deck asset filenames include the exact release tag
(for example, `DKR-R-Version1.0.30-Linux-x86_64.AppImage`). Quiver can
then install the AppImage under a stable filename and retire older builds
of the same download variant.
Developer/package-manager installs use their existing manual/package route.

Windows transaction backups are under .dkr-update-backups; AppImage backups
sit beside the old application. The profile's updates folder holds download
and handoff records. Keep these while investigating a failed installation.
DKR-R.exe checks interrupted Windows updates before loading the runtime.
The Updates section reports a failed or recovered previous installation.

For interrupted AppImage/bundle swaps, close all instances and use the copied
helper from the recorded updates/handoff-â€¦ folder:

```text
DKR-R-Updater --recover <that-folder/request.json>
```

Recovery checks the signed manifest and the exact recorded backup. It does
not search other folders or delete user data. Do not remove the only backup.
Older Android and iOS builds retain their own installer and distribution rules.

## Preparing the release update files

The exact filenames are **DKR-R-update.json** and **DKR-R-update.sig**. Upload
both beside the final downloads. The tag must match the manifest and use
`Version` followed by the value in [VERSION](../VERSION). The source commit must contain the reviewed first-party source, pinned build inputs and final release metadata.

The manifest records each package's version, size, SHA256, platform and minimum
OS requirements. The Windows package has a file table and an
`assets/updates/install.json` ownership receipt. Steam Deck shares the
`linux-x86_64` entry. Linux requires glibc 2.38, with
GLIBCXX_3.4.32 and a compatible Vulkan driver also needed by these packages.

The wrapper below signs the Windows and Linux packages only. For a release
with a Mac build, use `scripts/update_release.py sign` with all four platform
artifacts, including `macos-arm64` with `DKR-R.app` at the ZIP root.
Verify the signature and stage the Mac app with the native extractor.
Include both Mac ZIPs and the creator tools in `SHA256SUMS.txt`.

```text
python -B scripts/release/update_assets.py sign --packages <finished-release-folder> --commit <full-source-commit> --private-key <protected-original-key.pem> --output <fresh-signing-folder>
python -B scripts/release/update_assets.py verify --packages <finished-release-folder> --output <signed-pair-folder>
```

The wrapper uses the existing scripts/update_release.py signer and the pinned
launcher public key. It verifies package receipts, Windows ownership and the
exact Steam Deck copy. Its signature is 128 hexadecimal characters encoding
the 64-byte Ed25519 signature over the exact JSON bytes, including the newline.
The verification receipt records the signed files and package hashes.

An old signature cannot sign a changed manifest. Keep the original private key
outside the repository and release folders, with a secure backup. Never send
it in chat or upload it. A deliberate key rotation needs a bridge release
signed by the old key; replacing the pinned public key would strand old clients.

All package changes happen before signing. Do not edit JSON, rename packages
or recompress archives afterwards. Verify the downloaded GitHub assets too.
Prepare the release as a draft, upload the four downloads and both signed files,
check everything, then publish. Use a new version for later fixes instead of
replacing already published assets. Publishing makes the update discoverable.

## Checks before rollout

Run the updater signing/tooling and native updater tests. Check the previous releaseâ€™s notice,
download, install and restart on actual Windows/Linux installations, including
portable data and Unicode paths. Keep interrupted-download/install recovery,
corrupt signatures/packages, locked files, multiple instances, read-only folders
and disk-space failures in the checklist. Record automated checks and device acceptance
separately in the [release evidence](RELEASING.md).
