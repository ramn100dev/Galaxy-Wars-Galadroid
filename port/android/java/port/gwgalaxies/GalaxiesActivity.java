package port.gwgalaxies;

import android.view.KeyEvent;

import org.libsdl.app.SDLActivity;

/**
 * SDLActivity leaves the volume keys to Android. When the port's "bomb on the volume
 * keys" setting is on (native code calls setVolumeKeysBomb), they reach the game as
 * SDL key events instead, which the frontend maps to the DS L button (the bomb).
 */
public class GalaxiesActivity extends SDLActivity {
    private static volatile boolean volumeKeysBomb = false;

    /** Called from native code whenever the setting changes and at start-up. */
    public static void setVolumeKeysBomb(boolean enabled) {
        volumeKeysBomb = enabled;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        final int keyCode = event.getKeyCode();
        if (volumeKeysBomb && !SDLActivity.mBrokenLibraries
                && (keyCode == KeyEvent.KEYCODE_VOLUME_UP || keyCode == KeyEvent.KEYCODE_VOLUME_DOWN)) {
            if (event.getAction() == KeyEvent.ACTION_DOWN) {
                SDLActivity.onNativeKeyDown(keyCode);
            } else if (event.getAction() == KeyEvent.ACTION_UP) {
                SDLActivity.onNativeKeyUp(keyCode);
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }
}
