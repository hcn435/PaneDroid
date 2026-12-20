package local.extdisplay.transport

/**
 * Expands the 6-digit pairing code into the 16-byte credential the protocol carries.
 *
 * The user only types six digits, the same way Bluetooth and Windows pair. Both ends run this
 * identical expansion, so the wire format keeps its full-length credential while the value a
 * person has to read and type stays short.
 */
object PairingCode {
    private const val digitsBase = 1_000_000u

    /** Returns the credential for a 6-digit code, or null when the input is not in range. */
    fun credential(digits: UInt): ByteArray? {
        if (digits >= digitsBase) return null
        val text = digits.toString()
        val credential = ByteArray(16)
        var written = 0
        var counter = 0u
        while (written < credential.size) {
            var block = 2166136261u
            for (character in text) {
                block = (block xor character.code.toUInt()) * 16777619u
            }
            block = (block xor counter) * 16777619u
            for (index in 0 until 4) {
                if (written >= credential.size) break
                credential[written++] = (block and 0xffu).toByte()
                block = block shr 8
            }
            counter++
        }
        return credential
    }

    /** Parses what the user typed, ignoring spaces and dashes, and expands it. */
    fun credentialFromText(text: String): ByteArray? {
        val cleaned = text.trim().replace(" ", "").replace("-", "")
        if (cleaned.length != 6 || !cleaned.all { it.isDigit() }) return null
        val value = cleaned.toUIntOrNull() ?: return null
        return credential(value)
    }

    /** Formats a code for display as three groups of two, which is easier to read aloud. */
    fun format(digits: UInt): String {
        val text = digits.toString().padStart(6, '0')
        return text.chunked(2).joinToString(" ")
    }
}
