package local.extdisplay.transport

/** Monotonic retry budget. Reset only once a new stream has yielded its first IDR. */
class ReconnectBackoff {
    private var disconnectedAtMs: Long? = null
    private var attempts = 0
    private val delaysMs = longArrayOf(1_000, 2_000, 5_000, 10_000)

    fun nextDelayMs(nowMs: Long): Long? {
        val start = disconnectedAtMs ?: nowMs.also { disconnectedAtMs = it }
        require(nowMs >= start) { "Use monotonic time for reconnect scheduling" }
        val delay = delaysMs[attempts.coerceAtMost(delaysMs.lastIndex)]
        if (nowMs - start >= 300_000 - delay) return null
        if (attempts < delaysMs.lastIndex) attempts++
        return delay
    }

    fun onFirstIdr() {
        disconnectedAtMs = null
        attempts = 0
    }
}
