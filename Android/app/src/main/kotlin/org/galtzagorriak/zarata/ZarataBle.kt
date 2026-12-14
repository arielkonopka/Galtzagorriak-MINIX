package org.galtzagorriak.zarata

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.ParcelUuid
import org.galtzagorriak.zarata.core.ZarataGatt

/**
 * Thin BLE GATT client for the Zarata service. Looks for the service UUID (the
 * advertised name is not fixed). All callbacks arrive on binder threads.
 * UNTESTED on a phone: see Android/README.md.
 */
@SuppressLint("MissingPermission") // permissions are requested by MainActivity before use
class ZarataBle(private val ctx: Context, private val listener: Listener) {

    interface Listener {
        fun onState(text: String)
        fun onReady(mtu: Int)
        fun onStream(frame: ByteArray)
        fun onDisconnected()
    }

    private val adapter = (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter
    private var gatt: BluetoothGatt? = null
    private var control: BluetoothGattCharacteristic? = null
    private var show: BluetoothGattCharacteristic? = null
    private var mtu = 23
    private val writeQueue = java.util.ArrayDeque<ByteArray>()
    private var writing = false
    @Volatile private var scanning = false

    fun scanAndConnect() {
        val scanner = adapter?.bluetoothLeScanner ?: return listener.onState("Bluetooth is off")
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(ZarataGatt.SERVICE)).build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanning = true
        listener.onState("Scanning for Zarata…")
        scanner.startScan(listOf(filter), settings, object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                if (!scanning) return
                scanning = false
                scanner.stopScan(this)
                connect(result.device)
            }
            override fun onScanFailed(errorCode: Int) { scanning = false; listener.onState("Scan failed ($errorCode)") }
        })
    }

    private fun connect(dev: BluetoothDevice) {
        listener.onState("Connecting…")
        gatt = dev.connectGatt(ctx, false, cb, BluetoothDevice.TRANSPORT_LE)
    }

    fun disconnect() { scanning = false; gatt?.disconnect() }

    fun writeControl(v: ByteArray) {
        val g = gatt ?: return; val c = control ?: return
        c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        @Suppress("DEPRECATION") run { c.value = v; g.writeCharacteristic(c) }
    }

    /** Max data bytes for one SHOW bitmap chunk at the current MTU (3 ATT + 3 SHOW header). */
    fun showChunk(): Int = (mtu - 6).coerceIn(1, 241)

    /** Queues SHOW writes (no response); sent back to back, the stack paces them. */
    @Synchronized fun writeShow(frames: List<ByteArray>) { writeQueue.addAll(frames); pump() }

    @Synchronized private fun pump() {
        if (writing) return
        val g = gatt ?: return; val c = show ?: return
        val next = writeQueue.poll() ?: return
        writing = true
        c.writeType = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        @Suppress("DEPRECATION") run { c.value = next; g.writeCharacteristic(c) }
    }

    private val cb = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == 2 /* CONNECTED */) { g.requestMtu(ZarataGatt.WANTED_MTU) }
            else { synchronized(this@ZarataBle) { writeQueue.clear(); writing = false }; g.close(); gatt = null; listener.onDisconnected() }
        }
        override fun onMtuChanged(g: BluetoothGatt, m: Int, status: Int) { mtu = m; g.discoverServices() }
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            val svc = g.getService(ZarataGatt.SERVICE) ?: return listener.onState("Zarata service not found")
            control = svc.getCharacteristic(ZarataGatt.CONTROL)
            show = svc.getCharacteristic(ZarataGatt.SHOW)
            val stream = svc.getCharacteristic(ZarataGatt.STREAM) ?: return listener.onState("STREAM missing")
            g.setCharacteristicNotification(stream, true)
            val d = stream.getDescriptor(ZarataGatt.CCCD)
            @Suppress("DEPRECATION") run { d.value = android.bluetooth.BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE; g.writeDescriptor(d) }
        }
        override fun onDescriptorWrite(g: BluetoothGatt, d: android.bluetooth.BluetoothGattDescriptor, status: Int) {
            listener.onReady(mtu)
        }
        @Deprecated("kept for API < 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION") if (c.uuid == ZarataGatt.STREAM) listener.onStream(c.value.copyOf())
        }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            if (c.uuid == ZarataGatt.STREAM) listener.onStream(value.copyOf())
        }
        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            if (c.uuid == ZarataGatt.SHOW) synchronized(this@ZarataBle) { writing = false; pump() }
        }
    }
}
