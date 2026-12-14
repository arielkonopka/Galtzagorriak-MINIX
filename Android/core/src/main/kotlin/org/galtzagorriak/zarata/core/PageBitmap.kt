package org.galtzagorriak.zarata.core

/**
 * 128x64 1-bit picture in the Flipper's page layout: 8 pages of 128 bytes,
 * byte = 8 vertical pixels of one column, bit 0 = top pixel of the page
 * (as u8g2 / the Flipper canvas buffer). Bit order is the one assumption to
 * confirm on the device; [lsbTop] flips it in one place.
 */
class PageBitmap(private val lsbTop: Boolean = true) {
    val data = ByteArray(BYTES)

    fun set(x: Int, y: Int, on: Boolean = true) {
        if (x !in 0 until ZarataGatt.SCREEN_W || y !in 0 until ZarataGatt.SCREEN_H) return
        val idx = (y / 8) * ZarataGatt.SCREEN_W + x
        val bit = if (lsbTop) y % 8 else 7 - y % 8
        val m = (1 shl bit)
        data[idx] = if (on) (data[idx].toInt() or m).toByte() else (data[idx].toInt() and m.inv()).toByte()
    }

    fun get(x: Int, y: Int): Boolean {
        if (x !in 0 until ZarataGatt.SCREEN_W || y !in 0 until ZarataGatt.SCREEN_H) return false
        val bit = if (lsbTop) y % 8 else 7 - y % 8
        return (data[(y / 8) * ZarataGatt.SCREEN_W + x].toInt() shr bit) and 1 == 1
    }

    fun line(x0: Int, y0: Int, x1: Int, y1: Int) {
        var x = x0; var y = y0
        val dx = Math.abs(x1 - x0); val dy = -Math.abs(y1 - y0)
        val sx = if (x0 < x1) 1 else -1; val sy = if (y0 < y1) 1 else -1
        var err = dx + dy
        while (true) {
            set(x, y)
            if (x == x1 && y == y1) break
            val e2 = 2 * err
            if (e2 >= dy) { err += dy; x += sx }
            if (e2 <= dx) { err += dx; y += sy }
        }
    }

    companion object { const val BYTES = ZarataGatt.SCREEN_W * ZarataGatt.SCREEN_H / 8 }
}
