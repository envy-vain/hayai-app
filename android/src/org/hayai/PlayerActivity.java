package org.hayai;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.view.accessibility.CaptioningManager;
import android.widget.FrameLayout;
import android.widget.TextView;

import androidx.annotation.OptIn;
import androidx.media3.common.AudioAttributes;
import androidx.media3.common.C;
import androidx.media3.common.ForwardingPlayer;
import androidx.media3.common.MediaItem;
import androidx.media3.common.MimeTypes;
import androidx.media3.common.PlaybackException;
import androidx.media3.common.Player;
import androidx.media3.common.util.UnstableApi;
import androidx.media3.datasource.DefaultDataSource;
import androidx.media3.datasource.DefaultHttpDataSource;
import androidx.media3.exoplayer.DefaultLoadControl;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory;
import androidx.media3.exoplayer.source.MediaSource;
import androidx.media3.exoplayer.source.MergingMediaSource;
import androidx.media3.ui.PlayerView;
import androidx.media3.ui.SubtitleView;

import java.io.File;
import java.io.FileWriter;
import java.io.IOException;
import java.util.Collections;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.atomic.AtomicInteger;

// The video screen. The Qt side (src/player_android.cpp) drives it through the static methods,
// which may run before the screen exists, and hears back through the native ones.
@OptIn(markerClass = UnstableApi.class)
public class PlayerActivity extends Activity {
    // `media` is the number load() returned, so Qt can drop news about a video it already replaced.
    static native void nativePosition(int media, double at, double duration);
    static native void nativeEnded(int media);
    static native void nativeError(int media);
    static native void nativeStep(int by);
    static native void nativeClosed();

    private static final Handler main = new Handler(Looper.getMainLooper());
    private static PlayerActivity current;
    private static final AtomicInteger loads = new AtomicInteger();
    private static boolean preload, closeAsked, opened;
    private static Bundle waiting; // a video asked for before the screen was ready
    private static String waitingMessage;

    private ExoPlayer exo;
    private PlayerView view;
    private TextView note, title;
    private double lastAt = -1;
    private int media;
    private boolean live; // false for a screen Android brings back after the app was ended
    private final Runnable hideNote = () -> note.setVisibility(View.GONE);
    private final Runnable tick = new Runnable() {
        @Override public void run() {
            if (exo != null && exo.getDuration() != C.TIME_UNSET) {
                final double at = exo.getCurrentPosition() / 1000.0;
                if (at != lastAt)
                    nativePosition(media, lastAt = at, exo.getDuration() / 1000.0);
            }
            main.postDelayed(this, 500);
        }
    };

    // ---- called from Qt, on its thread

    public static void open(Context context, boolean preloadAll) {
        main.post(() -> {
            preload = preloadAll;
            closeAsked = false;
            opened = true;
            final Intent intent = new Intent(context, PlayerActivity.class);
            if (!(context instanceof Activity))
                intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(intent);
        });
    }

    public static int load(String video, String audio, String subtitles, boolean hls, String referer, String origin,
                            String userAgent, String name, double start, boolean showSubtitles) {
        final Bundle b = new Bundle();
        b.putString("video", video);
        b.putString("audio", audio);
        b.putString("subtitles", subtitles);
        b.putBoolean("hls", hls);
        b.putString("referer", referer);
        b.putString("origin", origin);
        b.putString("userAgent", userAgent);
        b.putString("title", name);
        b.putDouble("start", start);
        b.putBoolean("showSubtitles", showSubtitles);
        final int id = loads.incrementAndGet();
        b.putInt("media", id);
        main.post(() -> {
            if (current != null)
                current.play(b);
            else
                waiting = b;
        });
        return id;
    }

    public static void seek(double to) {
        main.post(() -> {
            if (current != null && current.exo != null)
                current.exo.seekTo((long) (to * 1000));
        });
    }

    public static void message(String text) {
        main.post(() -> {
            if (current != null)
                current.show(text);
            else
                waitingMessage = text;
        });
    }

    public static void close() {
        main.post(() -> {
            if (current != null)
                current.finish();
            else
                closeAsked = true; // not open yet: it closes itself when it is
        });
    }

    // ---- the screen

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (!opened) { // Android restored this screen after ending the app: there is no Qt side to talk to
            finish();
            return;
        }
        live = true;
        if (current != null)
            current.finish();
        current = this;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

        view = new PlayerView(this);
        view.setBackgroundColor(Color.BLACK);
        view.setShowSubtitleButton(true);
        view.setShowPreviousButton(true);
        view.setShowNextButton(true);
        title = new TextView(this);
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        title.setPadding(dp(24), dp(16), dp(24), dp(16));
        title.setShadowLayer(4, 0, 0, Color.BLACK);
        view.setControllerVisibilityListener((PlayerView.ControllerVisibilityListener) visibility -> {
            title.setVisibility(visibility);
            placeSubtitles();
        });
        view.getSubtitleView().addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> main.post(this::placeSubtitles));
        note = new TextView(this);
        note.setTextColor(Color.WHITE);
        note.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        note.setBackgroundColor(0xb0101216);
        note.setPadding(dp(14), dp(8), dp(14), dp(8));
        note.setVisibility(View.GONE);

        final FrameLayout root = new FrameLayout(this);
        root.addView(view);
        root.addView(title, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP));
        final FrameLayout.LayoutParams at = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.START);
        at.setMargins(dp(24), dp(56), dp(24), 0);
        root.addView(note, at);
        setContentView(root);
        hideBars();

        if (closeAsked) {
            finish();
            return;
        }
        if (waitingMessage != null)
            show(waitingMessage);
        if (waiting != null)
            play(waiting);
        waitingMessage = null;
        waiting = null;
        main.post(tick);
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
    }

    private void hideBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                                                             | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
    }

    // The library puts lines without a position of their own on the very last row and leaves out its usual
    // bottom margin, so the margin is made here. It grows while the controls would cover the subtitles.
    private void placeSubtitles() {
        final SubtitleView subs = view.getSubtitleView();
        final int height = subs.getHeight();
        int margin = Math.round(height * SubtitleView.DEFAULT_BOTTOM_PADDING_FRACTION);
        if (title.getVisibility() == View.VISIBLE) // shown and hidden with the controls, which are 84 dp high
            margin = Math.max(margin, dp(84) - (view.getHeight() - height) / 2);
        subs.setPadding(0, 0, 0, margin);
        // By default the text would shrink with the room that is left.
        final CaptioningManager captions = getSystemService(CaptioningManager.class);
        subs.setFixedTextSize(TypedValue.COMPLEX_UNIT_PX, height * SubtitleView.DEFAULT_TEXT_SIZE_FRACTION
            * (captions.isEnabled() ? captions.getFontScale() : 1));
    }

    private void show(String text) {
        note.setText(text);
        note.setVisibility(View.VISIBLE);
        main.removeCallbacks(hideNote);
        main.postDelayed(hideNote, 4000);
    }

    private ExoPlayer player() {
        if (exo != null)
            return exo;
        // Like mpv: the whole episode when asked to, otherwise 90 seconds ahead.
        final DefaultLoadControl.Builder buffer = new DefaultLoadControl.Builder();
        // The buffer lives in the Java heap, so it is capped well below the app's heap limit.
        if (preload)
            buffer.setBufferDurationsMs(15000, 60 * 60 * 1000, 2500, 5000).setTargetBufferBytes(100 * 1024 * 1024);
        else
            buffer.setBufferDurationsMs(15000, 90 * 1000, 2500, 5000);
        // Takes audio focus like any video app: pauses for calls and for other players, and when headphones are pulled out.
        exo = new ExoPlayer.Builder(this).setLoadControl(buffer.build()).setAudioAttributes(AudioAttributes.DEFAULT, true)
            .setHandleAudioBecomingNoisy(true).build();
        exo.addListener(new Player.Listener() {
            @Override public void onPlaybackStateChanged(int state) {
                if (state == Player.STATE_ENDED) {
                    nativePosition(media, exo.getDuration() / 1000.0, exo.getDuration() / 1000.0);
                    nativeEnded(media);
                }
            }
            @Override public void onPlayerError(PlaybackException error) {
                Log.w("Hayai", "Playback failed", error);
                nativeError(media);
            }
        });
        // Next and previous episode instead of next and previous item.
        view.setPlayer(new ForwardingPlayer(exo) {
            @Override public Player.Commands getAvailableCommands() {
                return super.getAvailableCommands().buildUpon()
                    .addAll(COMMAND_SEEK_TO_NEXT, COMMAND_SEEK_TO_PREVIOUS, COMMAND_SEEK_TO_NEXT_MEDIA_ITEM, COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM)
                    .build();
            }
            @Override public boolean isCommandAvailable(int command) {
                return command == COMMAND_SEEK_TO_NEXT || command == COMMAND_SEEK_TO_PREVIOUS || command == COMMAND_SEEK_TO_NEXT_MEDIA_ITEM
                    || command == COMMAND_SEEK_TO_PREVIOUS_MEDIA_ITEM || super.isCommandAvailable(command);
            }
            @Override public void seekToNext() { nativeStep(1); }
            @Override public void seekToPrevious() { nativeStep(-1); }
            @Override public void seekToNextMediaItem() { nativeStep(1); }
            @Override public void seekToPreviousMediaItem() { nativeStep(-1); }
        });
        return exo;
    }

    private void play(Bundle b) {
        final Map<String, String> headers = new HashMap<>();
        if (!b.getString("referer").isEmpty())
            headers.put("Referer", b.getString("referer"));
        if (!b.getString("origin").isEmpty())
            headers.put("Origin", b.getString("origin"));
        final DefaultHttpDataSource.Factory http = new DefaultHttpDataSource.Factory()
            .setUserAgent(b.getString("userAgent"))
            .setDefaultRequestProperties(headers)
            .setConnectTimeoutMs(20000)
            .setReadTimeoutMs(20000)
            .setAllowCrossProtocolRedirects(true);
        final DefaultMediaSourceFactory sources = new DefaultMediaSourceFactory(new DefaultDataSource.Factory(this, http));
        // Some hosts disguise their playlists, so HLS is never left to guessing.
        final String type = b.getBoolean("hls") ? MimeTypes.APPLICATION_M3U8 : null;

        String uri = b.getString("video"), audio = b.getString("audio");
        if (type != null && !audio.isEmpty()) {
            // One playlist for both, so picture and sound share a clock (two sources would drift apart
            // by the difference of their start times).
            final File together = new File(getCacheDir(), "together.m3u8");
            try (FileWriter w = new FileWriter(together)) {
                w.write("#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"audio\",NAME=\"Audio\",DEFAULT=YES,AUTOSELECT=YES,URI=\""
                        + audio + "\"\n#EXT-X-STREAM-INF:BANDWIDTH=1000000,AUDIO=\"audio\"\n" + uri + "\n");
            } catch (IOException e) {
                show("Can't prepare the video: " + e.getMessage());
                nativeError(b.getInt("media"));
                return;
            }
            uri = Uri.fromFile(together).toString();
            audio = "";
        }
        final MediaItem.Builder video = new MediaItem.Builder().setUri(uri).setMimeType(type);
        if (!b.getString("subtitles").isEmpty())
            video.setSubtitleConfigurations(Collections.singletonList(
                new MediaItem.SubtitleConfiguration.Builder(Uri.parse(b.getString("subtitles")))
                    .setMimeType(MimeTypes.TEXT_VTT)
                    .setLanguage("en")
                    .setSelectionFlags(C.SELECTION_FLAG_DEFAULT)
                    .build()));
        MediaSource source = sources.createMediaSource(video.build());
        if (!audio.isEmpty()) // separate sound that isn't HLS
            source = new MergingMediaSource(source, sources.createMediaSource(MediaItem.fromUri(audio)));

        final ExoPlayer p = player();
        // Like mpv's sub-visibility: every episode starts with subtitles on for Sub and off for Dub,
        // whatever was picked in the subtitle menu for the last one.
        p.setTrackSelectionParameters(p.getTrackSelectionParameters().buildUpon()
            .clearOverridesOfType(C.TRACK_TYPE_TEXT)
            .setIgnoredTextSelectionFlags(0)
            .setTrackTypeDisabled(C.TRACK_TYPE_TEXT, !b.getBoolean("showSubtitles"))
            .build());
        title.setText(b.getString("title"));
        media = b.getInt("media");
        lastAt = -1;
        p.setMediaSource(source, (long) (b.getDouble("start") * 1000));
        p.prepare();
        p.play();
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (exo != null)
            exo.pause(); // nothing plays unseen
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused)
            hideBars();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (!live)
            return;
        main.removeCallbacks(hideNote);
        final boolean replaced = current != this; // an older screen a newer one took over from
        if (exo != null) {
            if (!replaced && exo.getDuration() != C.TIME_UNSET)
                nativePosition(media, exo.getCurrentPosition() / 1000.0, exo.getDuration() / 1000.0);
            exo.release();
            exo = null;
        }
        if (replaced)
            return;
        main.removeCallbacks(tick);
        current = null;
        nativeClosed();
    }
}
