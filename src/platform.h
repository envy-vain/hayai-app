#pragma once
#include <QProcess>

// What differs between Linux and Windows outside the player and the downloads.
namespace Platform {
// False when Hayai is already open; that window is brought forward instead.
bool firstInstance();
// The Windows zip carries mpv, yt-dlp and ffmpeg next to Hayai.exe; elsewhere they are installed.
QString program(const QString &name);
// The program dies together with the app and opens no console window.
void setUp(QProcess &process);
void stop(QProcess &process);
}
