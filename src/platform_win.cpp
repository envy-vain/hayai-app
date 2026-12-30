#include "platform.h"

#include <QCoreApplication>
#include <QFile>
#include <windows.h>

using namespace Qt::StringLiterals;

bool Platform::firstInstance()
{
    // Two copies would overwrite each other's progress and downloads. Held until the app exits.
    CreateMutexW(nullptr, FALSE, L"Local\\Hayai-single-instance");
    if (GetLastError() != ERROR_ALREADY_EXISTS)
        return true;
    // Explorer showing the Hayai folder and mpv while it loads have the same title.
    for (HWND open = nullptr; (open = FindWindowExW(nullptr, open, nullptr, L"Hayai"));) {
        wchar_t kind[32] = {};
        GetClassNameW(open, kind, 32);
        if (!IsWindowVisible(open) || wcsncmp(kind, L"Qt", 2) != 0)
            continue;
        if (IsIconic(open))
            ShowWindow(open, SW_RESTORE);
        SetForegroundWindow(open);
        break;
    }
    return false;
}

QString Platform::program(const QString &name)
{
    const QString bundled = QCoreApplication::applicationDirPath() + u'/' + name + u".exe"_s;
    return QFile::exists(bundled) ? bundled : name;
}

void Platform::setUp(QProcess &process)
{
    // Every program goes into one job that Windows closes, killing them all, when the app exits.
    static const HANDLE job = [] {
        HANDLE j = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (j && !SetInformationJobObject(j, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
            CloseHandle(j);
            j = nullptr;
        }
        if (!j)
            qWarning("Can't create a job object (error %lu): programs may outlive the app", GetLastError());
        return j;
    }();
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
    QObject::connect(&process, &QProcess::started, &process, [&process] {
        HANDLE child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(process.processId()));
        if (!job || !child || !AssignProcessToJobObject(job, child))
            qWarning("Can't tie %s to the app (error %lu)", qPrintable(process.program()), GetLastError());
        if (child)
            CloseHandle(child);
    });
}

// Console programs ignore the polite close request that terminate() sends, so it would only add a wait.
void Platform::stop(QProcess &process)
{
    process.kill();
    process.waitForFinished(1500);
}
