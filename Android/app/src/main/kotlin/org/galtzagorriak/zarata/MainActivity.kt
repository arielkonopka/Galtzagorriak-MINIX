package org.galtzagorriak.zarata

import android.Manifest
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import org.galtzagorriak.zarata.core.PageBitmap
import org.galtzagorriak.zarata.core.ZarataGatt

class MainActivity : ComponentActivity() {
    private val vm: MainViewModel by viewModels()

    private val perms = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { r ->
        if (r.values.all { it }) vm.connect() else vm.status = "Bluetooth permission denied"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent { MaterialTheme { Screen() } }
    }

    private fun connectWithPermissions() {
        val need = if (Build.VERSION.SDK_INT >= 31)
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        perms.launch(need)
    }

    @Composable
    private fun Screen() {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Zarata", style = MaterialTheme.typography.headlineSmall)
            Text(vm.status)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (!vm.connected) Button(onClick = { connectWithPermissions() }) { Text("Connect") }
                else Button(onClick = { vm.disconnect() }) { Text("Disconnect") }
            }
            if (vm.connected) {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(vm.freqMHz, { vm.freqMHz = it }, label = { Text("MHz") }, singleLine = true, modifier = Modifier.weight(1f))
                    Button(onClick = { vm.start() }) { Text("Start") }
                    Button(onClick = { vm.stop() }) { Text("Stop") }
                }
                Text("Readings: ${vm.readings}   tau: ${vm.tau}   m: ${vm.dim}")
                Row { Text("Tau from mutual information"); Switch(vm.useMi, { vm.useMi = it; vm.analyse() }) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Pic(vm.attractor, Modifier.weight(1f))
                    Pic(vm.recurrence, Modifier.weight(1f))
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = { vm.sendPicture(false) }) { Text("Send attractor") }
                    Button(onClick = { vm.sendPicture(true) }) { Text("Send recurrence") }
                    Button(onClick = { vm.saveLog(getExternalFilesDir(null)!!)?.let { vm.status = "Saved ${it.name}" } }) { Text("Save .zrs") }
                }
            }
        }
    }

    /** Shows the exact 128x64 picture that would be sent, scaled up. */
    @Composable
    private fun Pic(bm: PageBitmap?, modifier: Modifier) {
        Canvas(modifier.aspectRatio(2f).background(Color(0xFFFF8C00))) {
            val s = size.width / ZarataGatt.SCREEN_W
            if (bm != null) for (y in 0 until ZarataGatt.SCREEN_H) for (x in 0 until ZarataGatt.SCREEN_W)
                if (bm.get(x, y)) drawRect(Color.Black, Offset(x * s, y * s), Size(s, s))
        }
    }
}
