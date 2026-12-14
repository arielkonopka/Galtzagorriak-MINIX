package org.galtzagorriak.zarata.core

import kotlin.math.max
import kotlin.math.min

/** Renders analysis results to the Flipper's 128x64 screen. */
object Render {
    /** Phase portrait x(t) vs x(t+tau) as connected line segments, fitted to the screen with a margin. */
    fun attractor(x: DoubleArray, tau: Int, maxPoints: Int = 400): PageBitmap {
        val bm = PageBitmap()
        val e = PhaseSpace.embed(x, 2, tau)
        if (e.size < 2) return bm
        val step = max(1, e.size / maxPoints)
        val pts = e.filterIndexed { i, _ -> i % step == 0 }
        val lo = min(pts.minOf { it[0] }, pts.minOf { it[1] })
        val hi = max(pts.maxOf { it[0] }, pts.maxOf { it[1] })
        val span = (hi - lo).takeIf { it > 0 } ?: 1.0
        val side = ZarataGatt.SCREEN_H - 10
        val ox = (ZarataGatt.SCREEN_W - side) / 2
        fun px(v: Double) = ox + ((v - lo) / span * (side - 1)).toInt()
        fun py(v: Double) = 4 + (side - 1) - ((v - lo) / span * (side - 1)).toInt()
        var prev: Pair<Int, Int>? = null
        for (p in pts) {
            val cur = px(p[0]) to py(p[1])
            prev?.let { bm.line(it.first, it.second, cur.first, cur.second) } ?: bm.set(cur.first, cur.second)
            prev = cur
        }
        return bm
    }

    /** Recurrence plot downsampled (any-hit) to at most 64x64 and centred. */
    fun recurrencePlot(r: Array<BooleanArray>): PageBitmap {
        val bm = PageBitmap()
        val n = r.size
        if (n == 0) return bm
        val size = min(ZarataGatt.SCREEN_H - 4, n.coerceAtLeast(1))
        val ox = (ZarataGatt.SCREEN_W - size) / 2
        for (i in 0 until n) for (j in 0 until n) if (r[i][j]) bm.set(ox + j * size / n, 2 + (size - 1) - i * size / n)
        return bm
    }
}
