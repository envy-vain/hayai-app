package org.hayai;

import android.Manifest;
import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

// Does no work itself: while it runs, Android doesn't freeze or end the app in the background,
// so the downloads (src/downloads_android.cpp) carry on. Started and stopped from Qt.
// All state is touched on the main thread only.
public class DownloadService extends Service {
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static boolean wanted, starting, asked;
    private static DownloadService running;
    private PowerManager.WakeLock awake; // or the phone sleeps with the screen off and the downloads stall

    public static void keepAwake(Context context, boolean on) {
        main.post(() -> {
            wanted = on;
            // Without it Android 13+ hides the notification, so the user doesn't see the downloads go on.
            // Asked once per run: this is called on every change to the list.
            if (on && !asked && Build.VERSION.SDK_INT >= 33 && context instanceof Activity
                && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
                asked = true;
                ((Activity) context).requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1);
            }
            if (on && running == null && !starting) {
                try {
                    context.startForegroundService(new Intent(context, DownloadService.class));
                    starting = true;
                } catch (IllegalStateException e) { // Android refuses while the app is in the background
                    Log.w("Hayai", "Downloads only continue while Hayai is open: " + e);
                }
            } else if (!on && running != null) {
                running.stopSelf();
            }
            // Turned off while still starting: onStartCommand must call startForeground first
            // (Android ends the app otherwise), then it stops itself.
        });
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        final NotificationManager manager = getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel("downloads", "Downloads", NotificationManager.IMPORTANCE_LOW));
        final Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
        final Notification n = new Notification.Builder(this, "downloads")
            .setContentTitle("Hayai is downloading episodes")
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE))
            .setOngoing(true)
            .build();
        starting = false;
        try {
            if (Build.VERSION.SDK_INT >= 29)
                startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
            else
                startForeground(1, n);
        } catch (IllegalStateException e) { // Android 15: the six hours are used up
            Log.w("Hayai", "Downloads only continue while Hayai is open: " + e);
            stopSelf();
            return START_NOT_STICKY;
        }
        running = this;
        if (!wanted) {
            stopSelf();
        } else if (awake == null) {
            awake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "hayai:downloads");
            awake.acquire();
        }
        return START_NOT_STICKY; // the downloads live in the app; without it there is nothing to keep going
    }

    // Android 15 allows this kind of service six hours a day; the downloads then run while the app is open.
    @Override
    public void onTimeout(int startId, int type) {
        stopSelf();
    }

    @Override
    public void onDestroy() {
        super.onDestroy();
        if (awake != null)
            awake.release();
        if (running == this)
            running = null;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
