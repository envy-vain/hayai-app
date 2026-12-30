#include "platform.h"

#include <csignal>
#include <sys/prctl.h>

// On Linux the launcher script keeps it to one copy, and Android does by itself.
bool Platform::firstInstance() { return true; }

QString Platform::program(const QString &name) { return name; }

void Platform::setUp(QProcess &process)
{
    process.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); }); // no stray process if the app dies
}

void Platform::stop(QProcess &process)
{
    process.terminate();
    if (!process.waitForFinished(1500)) {
        process.kill();
        process.waitForFinished(500);
    }
}
