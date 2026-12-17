package org.galtzagorriak.zarata;

import android.annotation.SuppressLint;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.le.BluetoothLeScanner;
import android.bluetooth.le.ScanCallback;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanResult;
import android.bluetooth.le.ScanSettings;
import android.content.Context;
import android.os.ParcelUuid;

import java.util.ArrayDeque;
import java.util.Collections;
import java.util.List;

import org.galtzagorriak.zarata.core.ZarataGatt;

/**
 * A thin BLE GATT client for the Zarata service. It looks for the service
 * UUID (the advertised name is not fixed). The listener is called on binder
 * threads.
 */
@SuppressLint("MissingPermission") // MainActivity asks for the permissions first
@SuppressWarnings("deprecation") // the pre-33 calls work on every version from 31 on
final class ZarataBle {
    interface Listener {
        void onState(String text);
        void onReady(int mtu);
        void onStream(byte[] frame);
        /** Bytes from the Flipper on a channel of the phone link (ZarataGatt.CH_SHELL, ...). */
        void onLink(int channel, byte[] bytes);
        void onDisconnected();
    }

    private final Context ctx;
    private final Listener listener;
    private BluetoothGatt gatt;
    private BluetoothGattCharacteristic control, show, shellIn;
    private final ArrayDeque<byte[]> shellQueue = new ArrayDeque<>();
    private volatile int mtu = 23;
    private final ArrayDeque<byte[]> showQueue = new ArrayDeque<>();
    private boolean writing;
    private BluetoothLeScanner scanner;
    private final ArrayDeque<BluetoothDevice> waiting = new ArrayDeque<>();
    private boolean refreshed, wrong;
    // One connection's progress. Android can deliver a callback twice (the MTU's, and with it the
    // discovery's): each step is taken once.
    private boolean asked, waitingAgain, set;
    private ScanCallback scan;

    ZarataBle(Context ctx, Listener listener) {
        this.ctx = ctx.getApplicationContext();
        this.listener = listener;
    }

    synchronized void scanAndConnect() {
        BluetoothAdapter adapter = ((BluetoothManager) ctx.getSystemService(Context.BLUETOOTH_SERVICE)).getAdapter();
        scanner = adapter == null || !adapter.isEnabled() ? null : adapter.getBluetoothLeScanner();
        if (scanner == null) { listener.onState("Bluetooth is off"); return; }
        if (scan != null || gatt != null) return;
        // A phone bonded to the Flipper (its keyboard) connects by itself as soon as the
        // Flipper advertises, and a connected Flipper advertises no more: a scan would
        // find nothing. So the devices the phone is connected to are asked first.
        waiting.clear();
        waiting.addAll(((BluetoothManager) ctx.getSystemService(Context.BLUETOOTH_SERVICE))
                .getConnectedDevices(BluetoothProfile.GATT));
        refreshed = false;
        if (!next()) startScan();
    }

    /** Connects to the next connected device, if one is left. */
    private synchronized boolean next() {
        BluetoothDevice dev = waiting.poll();
        if (dev == null) return false;
        listener.onState("Asking a connected device...");
        refreshed = false;
        gatt = dev.connectGatt(ctx, false, cb, BluetoothDevice.TRANSPORT_LE);
        return true;
    }

    private synchronized void startScan() {
        if (scan != null || gatt != null || scanner == null) return;
        ScanFilter filter = new ScanFilter.Builder().setServiceUuid(new ParcelUuid(ZarataGatt.SERVICE)).build();
        ScanSettings settings = new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        scan = new ScanCallback() {
            @Override public void onScanResult(int type, ScanResult result) { found(result.getDevice()); }
            @Override public void onScanFailed(int code) {
                synchronized (ZarataBle.this) { scan = null; }
                listener.onState("Scan failed (" + code + ")");
            }
        };
        listener.onState("Looking for Zarata...");
        scanner.startScan(Collections.singletonList(filter), settings, scan);
    }

    private synchronized void found(BluetoothDevice dev) {
        if (scan == null) return;	// a second result of the same scan
        stopScan();
        listener.onState("Connecting...");
        gatt = dev.connectGatt(ctx, false, cb, BluetoothDevice.TRANSPORT_LE);
    }

    private void stopScan() {
        if (scan != null && scanner != null) scanner.stopScan(scan);
        scan = null;
    }

    synchronized void disconnect() {
        if (scan != null) { stopScan(); listener.onDisconnected(); }
        if (gatt != null) gatt.disconnect();
    }

    synchronized void writeControl(byte[] v) {
        if (gatt == null || control == null) return;
        control.setWriteType(BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
        control.setValue(v);
        gatt.writeCharacteristic(control);
    }

    /** The most data bytes of one SHOW bitmap chunk at this MTU (3 ATT + 3 SHOW header) that the Flipper takes. */
    int showChunk() { return Math.max(1, Math.min(ZarataGatt.SHOW_CHUNK, mtu - 6)); }

    /** Queues SHOW writes (no response); each goes out when the one before it has. */
    synchronized void writeShow(List<byte[]> frames) {
        showQueue.addAll(frames);
        pump();
    }

    /** True when the Flipper has the shell service. */
    synchronized boolean hasShell() { return shellIn != null; }

    /** Queues bytes for a channel of the phone link, in pieces the Flipper takes; each goes out when the write before it has. */
    synchronized void writeLink(int channel, byte[] bytes) {
        int room = ZarataGatt.SHOW_CHUNK - 1, off = 0;
        do {
            int n = Math.min(room, bytes.length - off);
            byte[] v = new byte[1 + n];
            v[0] = (byte) channel;
            System.arraycopy(bytes, off, v, 1, n);
            shellQueue.add(v);
            off += n;
        } while (off < bytes.length);
        pump();
    }

    private synchronized void pump() {
        if (writing || gatt == null) return;
        byte[] next = shellIn == null ? null : shellQueue.poll();	// what is typed goes before a picture
        BluetoothGattCharacteristic to = shellIn;
        int type = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT;
        if (next == null) {
            next = show == null ? null : showQueue.poll();
            to = show;
            type = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE;
        }
        if (next == null) return;
        to.setWriteType(type);
        to.setValue(next);
        writing = gatt.writeCharacteristic(to);
        if (!writing) { showQueue.clear(); shellQueue.clear(); }	// the stack refused: drop what waits
    }

    private final BluetoothGattCallback cb = new BluetoothGattCallback() {
        @Override public void onConnectionStateChange(BluetoothGatt g, int status, int state) {
            if (state == BluetoothProfile.STATE_CONNECTED) {
                synchronized (ZarataBle.this) { asked = waitingAgain = set = false; }
                if (!g.requestMtu(ZarataGatt.WANTED_MTU)) g.discoverServices();
                return;
            }
            if (state != BluetoothProfile.STATE_DISCONNECTED) return;
            synchronized (ZarataBle.this) {
                showQueue.clear();
                shellQueue.clear();
                writing = false;
                control = show = shellIn = null;
                gatt = null;
            }
            g.close();
            boolean other;
            synchronized (ZarataBle.this) { other = wrong; wrong = false; }
            if (other) {		// it was not a Zarata: the next one, or a scan
                if (!next()) startScan();
                return;
            }
            listener.onDisconnected();
        }

        @Override public void onMtuChanged(BluetoothGatt g, int m, int status) {
            if (status == BluetoothGatt.GATT_SUCCESS) mtu = m;
            synchronized (ZarataBle.this) {
                if (asked) return;	// the second report of the same MTU
                asked = true;
            }
            g.discoverServices();
        }

        @Override public void onServicesDiscovered(BluetoothGatt g, int status) {
            BluetoothGattService svc = g.getService(ZarataGatt.SERVICE);
            BluetoothGattCharacteristic stream = svc == null ? null : svc.getCharacteristic(ZarataGatt.STREAM);
            BluetoothGattDescriptor d = stream == null ? null : stream.getDescriptor(ZarataGatt.CCCD);
            synchronized (ZarataBle.this) {
                if (waitingAgain || set) return;	// a repeated report: the answer that counts comes
            }
            if (d == null) {
                // The phone keeps a bonded device's services from an earlier day, from before
                // the Flipper had this one: forget them (a hidden call) and ask once more.
                boolean again = false;
                synchronized (ZarataBle.this) {
                    if (!refreshed) {
                        refreshed = true;
                        try {
                            again = Boolean.TRUE.equals(BluetoothGatt.class.getMethod("refresh").invoke(g));
                        } catch (ReflectiveOperationException | RuntimeException e) {
                            again = false;
                        }
                    }
                    if (!again) wrong = true;
                }
                if (again) {
                    synchronized (ZarataBle.this) { waitingAgain = true; }
                    new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(() -> {
                        synchronized (ZarataBle.this) { waitingAgain = false; }
                        g.discoverServices();
                    }, 600);
                    return;
                }
                listener.onState("The Zarata service is not there");
                g.disconnect();
                return;
            }
            synchronized (ZarataBle.this) {
                set = true;
                control = svc.getCharacteristic(ZarataGatt.CONTROL);
                show = svc.getCharacteristic(ZarataGatt.SHOW);
            }
            g.setCharacteristicNotification(stream, true);
            d.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
            g.writeDescriptor(d);
        }

        @Override public void onDescriptorWrite(BluetoothGatt g, BluetoothGattDescriptor d, int status) {
            boolean ofShell = ZarataGatt.SHELL_OUT.equals(d.getCharacteristic().getUuid());
            if (status != BluetoothGatt.GATT_SUCCESS && !ofShell) {
                listener.onState("Cannot turn the stream on (" + status + ")");
                g.disconnect();
                return;
            }
            if (!ofShell) {	// the stream is on: now the shell's output, if the Flipper has a shell
                BluetoothGattService sh = g.getService(ZarataGatt.SHELL_SERVICE);
                BluetoothGattCharacteristic out = sh == null ? null : sh.getCharacteristic(ZarataGatt.SHELL_OUT);
                BluetoothGattDescriptor c = out == null ? null : out.getDescriptor(ZarataGatt.CCCD);
                if (c != null) {
                    g.setCharacteristicNotification(out, true);
                    c.setValue(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                    if (g.writeDescriptor(c)) return;
                }
            } else if (status == BluetoothGatt.GATT_SUCCESS) {
                synchronized (ZarataBle.this) {
                    shellIn = g.getService(ZarataGatt.SHELL_SERVICE).getCharacteristic(ZarataGatt.SHELL_IN);
                }
            }
            listener.onReady(mtu);
        }

        // Before Android 13 only this one is called; from 13 on the one below, whose
        // default would call this one.
        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c) {
            byte[] v = c.getValue();
            if (v != null && ZarataGatt.STREAM.equals(c.getUuid())) listener.onStream(v.clone());
            else if (v != null && v.length > 0 && ZarataGatt.SHELL_OUT.equals(c.getUuid()))
                listener.onLink(v[0] & 255, java.util.Arrays.copyOfRange(v, 1, v.length));
        }

        @Override public void onCharacteristicChanged(BluetoothGatt g, BluetoothGattCharacteristic c, byte[] value) {
            if (ZarataGatt.STREAM.equals(c.getUuid())) listener.onStream(value.clone());
            else if (value.length > 0 && ZarataGatt.SHELL_OUT.equals(c.getUuid()))
                listener.onLink(value[0] & 255, java.util.Arrays.copyOfRange(value, 1, value.length));
        }

        @Override public void onCharacteristicWrite(BluetoothGatt g, BluetoothGattCharacteristic c, int status) {
            if (!ZarataGatt.SHOW.equals(c.getUuid()) && !ZarataGatt.SHELL_IN.equals(c.getUuid())) return;
            synchronized (ZarataBle.this) { writing = false; }
            pump();
        }
    };
}
