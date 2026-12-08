package port.gwgalaxies;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;

import org.libsdl.app.SDLActivity;

/**
 * SDLActivity leaves the volume keys to Android. When the port's "bomb on the volume
 * keys" setting is on (native code calls setVolumeKeysBomb), they reach the game as
 * SDL key events instead, which the frontend maps to the DS L button (the bomb).
 */
public class GalaxiesActivity extends SDLActivity {
    private static volatile boolean volumeKeysBomb = false;
    private WifiManager.MulticastLock wirelessLock;
    private WifiManager.WifiLock latencyLock;

    /**
     * DS wireless play finds games by UDP broadcast; many phones drop broadcast
     * packets for apps that do not hold a multicast lock. Every frame also waits for
     * the other console's data, so Wi-Fi power saving (which can hold packets back
     * for 100 ms or more) is switched off with a low-latency Wi-Fi lock. Both are held
     * while the game is in the foreground only.
     */
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        try {
            WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wifi != null) {
                wirelessLock = wifi.createMulticastLock("gw-galaxies-wireless");
                wirelessLock.setReferenceCounted(false);
                @SuppressWarnings("deprecation")
                final int mode = Build.VERSION.SDK_INT >= 29 ? WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                                                             : WifiManager.WIFI_MODE_FULL_HIGH_PERF;
                latencyLock = wifi.createWifiLock(mode, "gw-galaxies-latency");
                latencyLock.setReferenceCounted(false);
            }
        } catch (RuntimeException e) {
            wirelessLock = null;
            latencyLock = null;
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (wirelessLock != null) wirelessLock.acquire();
        if (latencyLock != null) latencyLock.acquire();
    }

    @Override
    protected void onPause() {
        if (wirelessLock != null && wirelessLock.isHeld()) wirelessLock.release();
        if (latencyLock != null && latencyLock.isHeld()) latencyLock.release();
        super.onPause();
    }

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
