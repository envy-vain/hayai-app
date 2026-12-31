# Hayai

A fast, simple anime player for Linux, Windows and Android. Search for a show, press play, and Hayai remembers where
you stopped.

- Sub or dub, from 360p to 1080p
- Find something new by genre, type, year, status or rating, or let **Surprise me** pick
- Continue watching, watched episodes, and the watch order of seasons
- Skips intros and starts the next episode (both can be turned off)
- Hides episode titles and pictures you haven't reached yet, if you want
- Downloads episodes to watch offline
- Tries another server or site when one breaks

> **Please note:** Hayai is an unofficial hobby project. It hosts no videos and has no servers of its own. Shows, links and
> videos come from third-party websites that it has no connection to and no control over, so they can change or stop
> working at any time. Support the official releases when you can, and read the [disclaimer](#disclaimer).

## Does it work on my device?

| Platform | Needs | Test status |
|---|---|---|
| Linux x86_64 | Qt 6.11 or newer for the download, 6.7 or newer to build it yourself | The original version, developed and used on Arch-based Linux |
| Windows x64 | Windows 10 or 11 | Only tried under Wine on Linux, **not yet confirmed on real Windows** |
| Android arm64 | Android 9 or newer | An x86_64 build was tested in an Android 13 container; the arm64 app is **not yet confirmed on a real phone** |

If you try it on Windows or a phone, an issue saying what worked and what didn't is very welcome.

## Install

Get the file for your system from the [Releases page](../../releases).

### Windows

1. Download `Hayai-1.1.1-windows-x64.zip`.
2. Right-click it, choose **Extract All**, and put the `Hayai` folder somewhere permanent, such as your user folder.
3. Open `Hayai.exe` in that folder. Keep all the other files next to it.

Nothing else is needed: mpv, yt-dlp and FFmpeg are included. The app isn't signed, so Windows may show a "Windows
protected your PC" message. If you downloaded it from this page, choose **More info**, then **Run anyway**.

- **Update:** close Hayai, delete the old `Hayai` folder and extract the new one. Your list and downloads are stored elsewhere.
- **Uninstall:** delete the `Hayai` folder. To remove your list and settings too, delete the `hayai` folders in `%APPDATA%`
  and `%LOCALAPPDATA%`. Downloaded episodes are in `Videos\Anime`.

### Android

1. Download `Hayai-1.1.1-android-arm64.apk` on your phone.
2. Open it. If Android asks, allow your browser or file manager to install apps, then go back and tap **Install**.
3. On your first download, allow notifications if you want to see the progress.

Downloads continue in the background if you leave Hayai with the Home button. Pressing Back on its home page closes Hayai and
pauses them until you open it again.

- **Update:** install the new APK over the old one. Your list and downloads stay.
- **Uninstall:** remove it like any other app. This **also deletes your downloaded episodes**, because they are stored inside the app.

### Linux

1. Install what it needs. On Arch, CachyOS and similar:

   ```sh
   sudo pacman -S --needed qt6-base qt6-declarative qt6-svg qt6-imageformats mpv yt-dlp ffmpeg
   ```

   On other distributions, install the packages with the same purpose: Qt 6 with Qt Quick Controls, mpv, yt-dlp and FFmpeg.
   The download needs **Qt 6.11 or newer**. If yours is older, [build it yourself](#linux-1).

2. Download `hayai-1.1.1-linux-x86_64.tar.gz` and unpack it into your home folder's `.local`:

   ```sh
   mkdir -p ~/.local
   tar --no-overwrite-dir -xzf hayai-1.1.1-linux-x86_64.tar.gz -C ~/.local
   ```

3. Open **Hayai** from your app menu, or run `~/.local/bin/hayai`. If Hayai is missing from the menu or the entry does
   nothing, `~/.local/bin` isn't in your `PATH`. Run this, and run it again after each update:

   ```sh
   sed -i "s|^Exec=hayai|Exec=$HOME/.local/bin/hayai|" ~/.local/share/applications/hayai.desktop
   ```

- **Update:** close Hayai and unpack the new file the same way.
- **Uninstall:**

  ```sh
  rm -r ~/.local/lib/hayai ~/.local/share/licenses/hayai
  rm ~/.local/bin/hayai ~/.local/share/applications/hayai.desktop ~/.local/share/icons/hicolor/scalable/apps/hayai.svg
  ```

  To remove your list and settings too, delete `~/.local/share/hayai`, `~/.config/hayai` and `~/.cache/hayai`. Downloaded
  episodes are in the `Anime` folder of your videos folder.

Hayai has no automatic updates. The version you have is at the bottom of **Settings**. To hear about new versions, choose **Watch → Custom → Releases** at the top of this page.

## Tips

| Key | What it does |
|---|---|
| `/` or `Ctrl+F` | Search |
| `Esc` or `Alt+Left` | Back |
| `Shift+N` / `Shift+P` in the video | Next / previous episode |
| `Ctrl+Q` | Close |

The video window on Linux and Windows is mpv, so all of [mpv's own keys](https://mpv.io/manual/stable/#keyboard-control) work
too. On Linux, `hayai some title` starts with a search. If you used ani-cli before, its history is imported the first time
Hayai starts.

## Troubleshooting

- **"The main site is down. Using the backup."** Nothing to do; Hayai already switched. Some shows may be missing until the main site returns.
- **Nothing loads.** Check that other websites work, then try again later: a site may be down or may have changed. If it lasts, look for a newer release.
- **An episode doesn't start or keeps stopping.** Try a lower quality, or switch between Sub and Dub.
- **Videos stall while Cloudflare WARP or a VPN is on.** Turn it off and try again.
- **"mpv isn't installed", or the same for yt-dlp or ffmpeg.** On Linux, install that package. On Windows, extract the whole zip again and check that your antivirus didn't remove a file.
- **Downloads fail on Linux.** Update yt-dlp first; old versions stop working.
- **Linux: an error about `Qt_6.11` not being found.** Your Qt is too old for the download. Build Hayai yourself.
- **Android says the app wasn't installed.** The file is for 64-bit ARM phones only. If you installed a Hayai that you or someone else built from this source, it is signed with a different key: uninstall it first, which deletes its downloads.

## Build from source

You need Git, CMake 3.21 or newer, Ninja, and Qt 6.7 or newer (only 6.11 is tested). Start with:

```sh
git clone https://github.com/envy-vain/hayai-app.git
cd hayai-app
```

### Linux

On Arch, CachyOS and similar:

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-svg qt6-imageformats mpv yt-dlp ffmpeg
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --strip --prefix ~/.local
```

### Windows

The release is cross-compiled on Linux with Qt 6.11.3 for llvm-mingw and llvm-mingw 20231128. Building on Windows itself
hasn't been tested. This should be close:

1. With the [Qt installer](https://www.qt.io/download-qt-installer-oss), install a Qt 6 **MinGW 64-bit** kit, its MinGW compiler, CMake and Ninja. Visual Studio's compiler won't work, because the build uses GCC-style options.
2. In the "Qt (MinGW)" command prompt, inside the `hayai-app` folder (change `C:\Qt` if Qt is somewhere else):

   ```bat
   set PATH=C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%
   qt-cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   mkdir dist
   copy build\Hayai.exe dist
   windeployqt --qmldir qml dist\Hayai.exe
   ```

3. Put `mpv.exe`, `yt-dlp.exe` and `ffmpeg.exe` in `dist`, or install them so they are in your `PATH`.

### Android

The release is built on Linux with Qt 6.11.3 (`android_arm64_v8a` plus the desktop Qt of the same version), JDK 17, Android SDK
platform 36, build-tools 36.0.0, NDK 27.2.12479018 and [KDAB's android_openssl](https://github.com/KDAB/android_openssl).

Android only installs signed apps, so make a key once and keep it safe; updates must be signed with the same one:

```sh
keytool -genkeypair -keystore ~/hayai.jks -alias hayai -keyalg RSA -keysize 4096 -validity 10000
```

Then build, with the paths changed to yours. These commands need bash, so if you use another shell, run `bash` first:

```sh
QT=~/Qt/6.11.3
export ANDROID_SDK_ROOT=~/Android/Sdk
export ANDROID_NDK_ROOT=$ANDROID_SDK_ROOT/ndk/27.2.12479018
OPENSSL=~/android_openssl

export QT_ANDROID_KEYSTORE_PATH=~/hayai.jks QT_ANDROID_KEYSTORE_ALIAS=hayai
read -rsp "Key password: " QT_ANDROID_KEYSTORE_STORE_PASS; echo
export QT_ANDROID_KEYSTORE_STORE_PASS QT_ANDROID_KEYSTORE_KEY_PASS=$QT_ANDROID_KEYSTORE_STORE_PASS

$QT/android_arm64_v8a/bin/qt-cmake -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DQT_HOST_PATH=$QT/gcc_64 -DANDROID_SDK_ROOT=$ANDROID_SDK_ROOT -DANDROID_NDK_ROOT=$ANDROID_NDK_ROOT \
  -DHAYAI_ANDROID_OPENSSL=$OPENSSL -DQT_ANDROID_SIGN_APK=ON
cmake --build build-android --target apk
```

The app is `build-android/android-build/build/outputs/apk/release/android-build-release-signed.apk`.

## Privacy

Hayai has no accounts, no tracking and no servers of its own. To work, it contacts miruro.cx, with AniList and kaa.al as the
backup, and the video, subtitle and picture hosts they point to. Like any website you open, they see your IP address, what you
search for and what you watch. If ani-cli was used on the computer before, Hayai looks up the titles in its history on
miruro.cx once to import them. Your list, settings and downloads stay on your device.

## Disclaimer

- **Third-party sites:** Hayai only shows what independent websites make available. Its author doesn't run, control or check
  those sites, isn't connected to them, and isn't responsible for their content, accuracy, ads, safety, availability or
  legality. All shows, pictures and names belong to their owners.
- **Your use:** you are responsible for how you use Hayai, including following the copyright laws of your country and the
  terms of the sites it connects to.
- **No warranty:** Hayai is provided as it is, without any warranty. As far as the law allows, its author isn't liable for any
  damage, data loss, legal trouble or other problem that comes from using it or from being unable to use it. Sections 15 and 16 of the
  [licence](LICENSE) say this in full.
- **Copyright holders:** Hayai stores and hosts no videos, so nothing can be taken down here. Please contact the site that
  hosts the content.

## Licence

Hayai is free software under the [GNU General Public License, version 3](LICENSE). It comes without any warranty. The projects
it uses are listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
