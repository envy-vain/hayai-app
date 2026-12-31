# Third-party software

Hayai itself is licensed under the GNU General Public License, version 3 (see [LICENSE](LICENSE)). It uses the
projects below, which keep their own licences. Their code isn't in this repository; the last column says which
download of Hayai 1.1.1 contains it.

| Project | Version | Licence | Contained in |
|---|---|---|---|
| [Qt](https://www.qt.io) (Core, Gui, Network, Qml, Quick, Quick Controls, SVG and image plugins) | 6.11.3 | LGPL-3.0 | Windows, Android |
| [mpv](https://mpv.io), the project's own Windows build with FFmpeg and other libraries inside | 0.42.0 | GPL-3.0 as built; mpv itself is GPL-2.0-or-later | Windows |
| [yt-dlp](https://github.com/yt-dlp/yt-dlp), the project's own Windows build | 2026.12.12 | Unlicense; the build includes GPL-3.0-or-later parts | Windows |
| [FFmpeg](https://ffmpeg.org), "essentials" build from [gyan.dev](https://www.gyan.dev/ffmpeg/builds/) | 9.1 | GPL-3.0 | Windows |
| [LLVM libc++ and libunwind](https://libcxx.llvm.org) | 17 (Windows), NDK r27c (Android) | Apache-2.0 with LLVM exception | Windows, Android |
| [AndroidX and Media3 (ExoPlayer)](https://github.com/androidx/media) | Media3 1.11.2, Core 1.17.0 | Apache-2.0 | Android |
| [Guava](https://github.com/google/guava) | 33.3.1 | Apache-2.0 | Android |
| [Kotlin standard library and coroutines](https://kotlinlang.org) | as required by AndroidX | Apache-2.0 | Android |
| [OpenSSL](https://www.openssl.org), build from [KDAB](https://github.com/KDAB/android_openssl) | 3 | Apache-2.0 | Android |

The Linux download contains only Hayai. It uses the Qt, mpv, yt-dlp and FFmpeg of your distribution.

This software is based in part on the work of the Independent JPEG Group. Portions of this software are copyright © The
FreeType Project (<https://freetype.org>). All rights reserved. The libraries built into Qt and their licences are in
[Qt-libraries.txt](android/assets/licenses/Qt-libraries.txt).

## Licence texts

- Windows: `LICENSE` and the `licenses` folder; for the libraries inside yt-dlp, `_internal\THIRD_PARTY_LICENSES.txt`.
- Android: `assets/licenses` inside the APK, which is a zip file. The same files are in this repository under
  [android/assets/licenses](android/assets/licenses).

## Source code

Hayai's own source is this repository. The exact versions of the others:

- Qt 6.11.3, unmodified: <https://download.qt.io/official_releases/qt/6.11/6.11.3/single/qt-everywhere-src-6.11.3.tar.xz>.
  Hayai loads Qt as separate library files, so you can replace them with your own build.
- mpv 0.42.0: <https://github.com/mpv-player/mpv/archive/refs/tags/v0.42.0.tar.gz>. The program is the
  project's own "full" Windows release, made by `ci/build-mingw64-full.sh` in that source on top of
  <https://github.com/BtbN/FFmpeg-Builds> (variant win64-gpl), whose `scripts.d` folder names the source and version of each
  library inside.
- yt-dlp 2026.12.12: <https://github.com/yt-dlp/yt-dlp/archive/refs/tags/2026.12.12.tar.gz>. The libraries inside and their
  addresses are listed in `THIRD_PARTY_LICENSES.txt`.
- FFmpeg 9.1: <https://github.com/FFmpeg/FFmpeg/commit/74e4393595>. The libraries inside and the build settings are listed in
  `licenses\ffmpeg-README.txt`.
- LLVM: <https://github.com/llvm/llvm-project/releases/tag/llvmorg-17.0.6>
- Media3 1.11.2: <https://github.com/androidx/media/tree/1.11.2>, AndroidX: <https://github.com/androidx/androidx>
- OpenSSL: <https://github.com/openssl/openssl/releases>

If a link no longer works, open an issue in this repository and the source will be provided.
