package org.galtzagorriak.zarata.core

import kotlin.math.abs
import kotlin.math.ln
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

/** Time-delay embedding analysis. Plain Doubles, no RAM limits here. */
object PhaseSpace {

    /** Delay-embedded vectors: row i = (x[i], x[i+tau], ..., x[i+(m-1)tau]). */
    fun embed(x: DoubleArray, m: Int, tau: Int): Array<DoubleArray> {
        val n = x.size - (m - 1) * tau
        if (n <= 0) return emptyArray()
        return Array(n) { i -> DoubleArray(m) { k -> x[i + k * tau] } }
    }

    /** Autocorrelation for lags 0..maxLag. */
    fun autocorrelation(x: DoubleArray, maxLag: Int): DoubleArray {
        val mean = x.average()
        val var0 = x.sumOf { (it - mean) * (it - mean) }
        if (var0 == 0.0) return DoubleArray(maxLag + 1) { if (it == 0) 1.0 else 0.0 }
        return DoubleArray(maxLag + 1) { lag ->
            var s = 0.0
            for (i in 0 until x.size - lag) s += (x[i] - mean) * (x[i + lag] - mean)
            s / var0
        }
    }

    /** Histogram mutual information I(x_t; x_{t+lag}) in nats, for lags 0..maxLag. */
    fun mutualInformation(x: DoubleArray, maxLag: Int, bins: Int = 8): DoubleArray {
        val lo = x.min(); val hi = x.max()
        val w = (hi - lo).takeIf { it > 0 } ?: return DoubleArray(maxLag + 1)
        // Equal-probability bins: far less estimator noise than equal-width ones on peaky distributions.
        val order = x.indices.sortedBy { x[it] }
        val q = IntArray(x.size)
        order.forEachIndexed { rank, i -> q[i] = min(bins - 1, rank * bins / x.size) }
        return DoubleArray(maxLag + 1) { lag ->
            val n = x.size - lag
            if (n < 2) return@DoubleArray 0.0
            val joint = Array(bins) { DoubleArray(bins) }
            val pa = DoubleArray(bins); val pb = DoubleArray(bins)
            for (i in 0 until n) { joint[q[i]][q[i + lag]] += 1.0; pa[q[i]] += 1.0; pb[q[i + lag]] += 1.0 }
            var mi = 0.0
            for (a in 0 until bins) for (b in 0 until bins) {
                val j = joint[a][b]
                if (j > 0) mi += (j / n) * ln(j * n / (pa[a] * pb[b]))
            }
            mi
        }
    }

    /** First local minimum of mutual information (Fraser & Swinney); falls back to the global minimum lag. */
    fun tauFromMutualInformation(x: DoubleArray, maxLag: Int = 100): Int {
        val raw = mutualInformation(x, min(maxLag, x.size / 4))
        // 5-point smoothing so estimator ripple is not taken for a minimum.
        val mi = DoubleArray(raw.size) { i ->
            var s = 0.0; var c = 0
            for (k in i - 2..i + 2) if (k in raw.indices) { s += raw[k]; c++ }
            s / c
        }
        for (l in 1 until mi.size - 1) if (mi[l] < mi[l - 1] && mi[l] <= mi[l + 1]) return l
        return max(1, (1 until mi.size).minByOrNull { mi[it] } ?: 1)
    }

    /** First lag where autocorrelation drops below 1/e. */
    fun tauFromAutocorrelation(x: DoubleArray, maxLag: Int = 100): Int {
        val ac = autocorrelation(x, min(maxLag, x.size / 4))
        val thr = 1.0 / Math.E
        return (1 until ac.size).firstOrNull { ac[it] < thr } ?: 1
    }

    /**
     * False nearest neighbours fraction for embedding dimension [m] (Kennel et al.):
     * a neighbour in m dimensions is false if the extra coordinate separates the pair by
     * more than [rtol] times their distance, or the pair is farther apart than [atol] * sigma.
     * Brute force O(n^2); [maxPoints] subsamples long logs.
     */
    fun fnnFraction(x: DoubleArray, m: Int, tau: Int, rtol: Double = 15.0, atol: Double = 2.0, maxPoints: Int = 2000): Double {
        val e = embed(x, m + 1, tau)
        if (e.size < 10) return Double.NaN
        val step = max(1, e.size / maxPoints)
        val idx = (e.indices step step).toList()
        val sigma = sqrt(x.sumOf { (it - x.average()).let { d -> d * d } } / x.size)
        var falseN = 0; var total = 0
        for (i in idx) {
            var best = Double.MAX_VALUE; var bj = -1
            for (j in idx) {
                if (j == i || abs(i - j) <= tau) continue // Theiler window
                var d = 0.0
                for (k in 0 until m) { val t = e[i][k] - e[j][k]; d += t * t }
                if (d < best) { best = d; bj = j }
            }
            if (bj < 0) continue
            val dm = sqrt(best)
            val extra = abs(e[i][m] - e[bj][m])
            if (dm < 1e-9 * max(sigma, 1e-12)) continue // exact repeat: ratio is meaningless
            total++
            if (extra / dm > rtol || sqrt(dm * dm + extra * extra) / max(sigma, 1e-12) > atol) falseN++
        }
        return if (total == 0) Double.NaN else falseN.toDouble() / total
    }

    /** Smallest dimension in 1..maxDim whose FNN fraction is below [threshold]. */
    fun dimensionFromFnn(x: DoubleArray, tau: Int, maxDim: Int = 6, threshold: Double = 0.1): Int {
        for (m in 1..maxDim) {
            val f = fnnFraction(x, m, tau)
            if (!f.isNaN() && f < threshold) return m
        }
        return maxDim
    }

    /** Binary recurrence matrix of the embedded series; eps = [epsFraction] * (max pair distance proxy: embedded range). */
    fun recurrence(x: DoubleArray, m: Int, tau: Int, epsFraction: Double = 0.1, maxN: Int = 400): Array<BooleanArray> {
        val e = embed(x, m, tau)
        val step = max(1, e.size / maxN)
        val pts = e.filterIndexed { i, _ -> i % step == 0 }
        if (pts.isEmpty()) return emptyArray()
        var range = 0.0
        for (k in 0 until m) { range = max(range, pts.maxOf { it[k] } - pts.minOf { it[k] }) }
        val eps = epsFraction * range
        return Array(pts.size) { i ->
            BooleanArray(pts.size) { j ->
                var d = 0.0
                for (k in 0 until m) { val t = pts[i][k] - pts[j][k]; d += t * t }
                sqrt(d) <= eps
            }
        }
    }
}
