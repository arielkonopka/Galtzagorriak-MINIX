package org.galtzagorriak.zarata

import android.app.Application
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.galtzagorriak.zarata.core.PageBitmap
import org.galtzagorriak.zarata.core.PhaseSpace
import org.galtzagorriak.zarata.core.Render
import org.galtzagorriak.zarata.core.StreamAssembler
import org.galtzagorriak.zarata.core.ZarataControl
import org.galtzagorriak.zarata.core.ZarataShow
import java.io.File

class MainViewModel(app: Application) : AndroidViewModel(app), ZarataBle.Listener {
    private val ble = ZarataBle(app, this)
    private var asm = StreamAssembler()

    var status by mutableStateOf("Not connected")
    var connected by mutableStateOf(false)
    var readings by mutableStateOf(0)
    var tau by mutableStateOf(0)
    var dim by mutableStateOf(0)
    var useMi by mutableStateOf(true)
    var attractor by mutableStateOf<PageBitmap?>(null)
    var recurrence by mutableStateOf<PageBitmap?>(null)
    var freqMHz by mutableStateOf("433.92")

    private var analyseJob: Job? = null
    private var resumeJob: Job? = null

    fun connect() = ble.scanAndConnect()
    fun disconnect() = ble.disconnect()

    fun start() {
        val hz = (freqMHz.toDoubleOrNull() ?: return) * 1e6
        asm = StreamAssembler(); readings = 0
        ble.writeControl(ZarataControl.start(hz.toLong()))
        status = "Started, waiting for the first frame…"
        // No ack: if nothing arrives in ~2 s the Flipper refused the start.
        viewModelScope.launch { delay(2500); if (asm.size == 0) status = "No data: start refused (band, no radio or no card?)" }
    }

    fun stop() { ble.writeControl(ZarataControl.stop()); status = "Stopped"; analyse() }

    /** Sends the current analysis picture to the Flipper's "Phone picture" screen. */
    fun sendPicture(recurrencePlot: Boolean) {
        val bm = (if (recurrencePlot) recurrence else attractor) ?: return
        ble.writeShow(ZarataShow.picture(bm.data, "tau=$tau m=$dim", ble.showChunk()))
        status = "Picture sent"
    }

    fun saveLog(dir: File): File? {
        if (asm.size == 0) return null
        val f = File(dir, "zarata-${System.currentTimeMillis() / 1000}.zrs")
        f.writeBytes(asm.toFileBytes()); return f
    }

    fun analyse() {
        analyseJob?.cancel()
        analyseJob = viewModelScope.launch(Dispatchers.Default) {
            val x = asm.readings()
            if (x.size < 200) return@launch
            val t = if (useMi) PhaseSpace.tauFromMutualInformation(x) else PhaseSpace.tauFromAutocorrelation(x)
            val m = PhaseSpace.dimensionFromFnn(x, t)
            val a = Render.attractor(x, t)
            val r = Render.recurrencePlot(PhaseSpace.recurrence(x, maxOf(2, m), t))
            withContext(Dispatchers.Main) { tau = t; dim = m; attractor = a; recurrence = r }
        }
    }

    // --- ZarataBle.Listener (binder threads) ---
    override fun onState(text: String) { viewModelScope.launch(Dispatchers.Main) { status = text } }
    override fun onReady(mtu: Int) { viewModelScope.launch(Dispatchers.Main) { connected = true; status = "Connected (MTU $mtu)" } }
    override fun onDisconnected() { viewModelScope.launch(Dispatchers.Main) { connected = false; status = "Disconnected" } }
    override fun onStream(frame: ByteArray) {
        viewModelScope.launch(Dispatchers.Main) {
            if (!asm.feed(frame)) return@launch
            readings = maxOf(0, asm.size - 16)
            // Ask for a resend (at most 16 frames per request) if a hole stays open.
            if (asm.firstGap < asm.size) {
                resumeJob?.cancel()
                resumeJob = viewModelScope.launch { delay(700); if (asm.firstGap < asm.size) ble.writeControl(ZarataControl.resume(asm.firstGap.toLong())) }
            }
            if (readings % 300 == 0 && readings > 0) analyse()
        }
    }
}
