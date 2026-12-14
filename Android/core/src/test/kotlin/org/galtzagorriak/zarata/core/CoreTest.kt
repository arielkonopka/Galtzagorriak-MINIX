package org.galtzagorriak.zarata.core

import kotlin.math.PI
import kotlin.math.sin
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

class CoreTest {
    private fun header(freq: Long = 433_920_000) = byteArrayOf(
        'Z'.code.toByte(), 'R'.code.toByte(), 'S'.code.toByte(), '1'.code.toByte()
    ) + u32(freq) + byteArrayOf(33, 0, 0, 0) + u32(1_700_000_000)

    private fun frame(off: Int, data: ByteArray) = u32(off.toLong()) + data

    @Test fun headerParses() {
        val h = Zrs1Header.parse(header())!!
        assertEquals(433_920_000, h.freqHz); assertEquals(33, h.intervalMs); assertEquals(1_700_000_000, h.startUnix)
        assertEquals(null, Zrs1Header.parse(ByteArray(16)))
    }

    @Test fun assemblerHandlesReorderDuplicateAndGap() {
        val log = header() + ByteArray(40) { (-60 - it % 5).toByte() }
        val a = StreamAssembler()
        assertTrue(a.feed(frame(0, log.copyOfRange(0, 20))))
        assertTrue(a.feed(frame(36, log.copyOfRange(36, 56))))   // skips 20..35
        assertEquals(20, a.firstGap); assertFalse(a.complete)
        assertNotNull(a.header)
        assertTrue(a.feed(frame(20, log.copyOfRange(20, 36))))
        assertTrue(a.feed(frame(20, log.copyOfRange(20, 36))))   // duplicate
        assertTrue(a.complete)
        assertContentEquals(log, a.toFileBytes())
        assertEquals(40, a.readings().size)
        assertFalse(a.feed(byteArrayOf(1, 2)))
    }

    @Test fun missingReadingIsFilled() {
        val log = header() + byteArrayOf(-128, -50, -128, -70)
        val a = StreamAssembler(); a.feed(frame(0, log))
        assertContentEquals(doubleArrayOf(-50.0, -50.0, -50.0, -70.0), a.readings())
    }

    @Test fun controlAndShowEncoding() {
        assertContentEquals(byteArrayOf(1, 0x00, 0x2F, 0x2F, 0x19), ZarataControl.start(0x192F2F00))
        assertContentEquals(byteArrayOf(3, 0x10, 0x01, 0, 0), ZarataControl.resume(0x110))
        val w = ZarataShow.bitmap(ByteArray(1024) { it.toByte() }, 128)
        assertEquals(8, w.size)
        assertEquals(0x02.toByte(), w[3][0]); assertEquals(0x80.toByte(), w[1][1]); assertEquals(0x00, w[1][2].toInt())
        assertEquals(131, w[7].size)
        assertEquals(5, ZarataShow.hint("hi!!").size)
        assertEquals(21, ZarataShow.hint("x".repeat(50)).size)
        assertEquals(1 + 4, ZarataShow.points(listOf(1 to 2, 3 to 4, 200 to 1))[0].size)
    }

    @Test fun pageLayoutBit0IsTop() {
        val b = PageBitmap(); b.set(5, 0); b.set(5, 9)
        assertEquals(1, b.data[5].toInt()); assertEquals(2, b.data[128 + 5].toInt())
        assertTrue(b.get(5, 9))
    }

    private val rnd = java.util.Random(42)
    private val sine = DoubleArray(1500) { 20 * sin(2 * PI * it / 50.0) - 70 + rnd.nextGaussian() * 0.5 }

    @Test fun tauOfSineIsAboutQuarterPeriod() {
        // MI of a sine has a broad flat floor, so only require a lag below half a period.
        assertTrue(PhaseSpace.tauFromMutualInformation(sine) in 2..25)
        assertTrue(PhaseSpace.tauFromAutocorrelation(sine) in 8..18)
    }

    @Test fun fnnFindsDimensionTwoForSine() {
        val tau = 12
        assertTrue(PhaseSpace.fnnFraction(sine, 1, tau) > 0.2)
        assertTrue(PhaseSpace.fnnFraction(sine, 2, tau) < 0.1)
        assertEquals(2, PhaseSpace.dimensionFromFnn(sine, tau))
    }

    @Test fun rendersSomething() {
        val img = Render.attractor(sine, 12)
        assertTrue(img.data.any { it.toInt() != 0 })
        val rp = Render.recurrencePlot(PhaseSpace.recurrence(sine, 2, 12))
        assertTrue(rp.data.any { it.toInt() != 0 })
        assertEquals(10, ZarataShow.picture(img.data).size)
    }
}
