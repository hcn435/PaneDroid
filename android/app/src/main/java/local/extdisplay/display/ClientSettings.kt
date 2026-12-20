package local.extdisplay.display

import android.content.Context
import android.util.Base64

/** Persistent connection settings and the pairing credential, stored in private preferences. */
class ClientSettings(context: Context) {
    private val preferences = context.getSharedPreferences("extdisplay", Context.MODE_PRIVATE)

    var host: String
        get() = preferences.getString("host", "") ?: ""
        set(value) = preferences.edit().putString("host", value).apply()

    var port: Int
        get() = preferences.getInt("port", 27183)
        set(value) = preferences.edit().putInt("port", value).apply()

    /** "usb" binds loopback through adb reverse, "lan" reaches the PC directly. */
    var mode: String
        get() = preferences.getString("mode", "usb") ?: "usb"
        set(value) = preferences.edit().putString("mode", value).apply()

    var pairingCode: ByteArray?
        get() = decode(preferences.getString("pairingCode", null))
        set(value) = preferences.edit().putString("pairingCode", encode(value)).apply()

    var credential: ByteArray?
        get() = decode(preferences.getString("credential", null))
        set(value) = preferences.edit().putString("credential", encode(value)).apply()

    var fingerprint: ByteArray?
        get() = decode(preferences.getString("fingerprint", null))
        set(value) = preferences.edit().putString("fingerprint", encode(value)).apply()

    fun saveCredential(value: ByteArray) { credential = value.copyOf() }

    fun clearPairing() {
        preferences.edit().remove("credential").remove("pairingCode").apply()
    }

    private fun encode(value: ByteArray?): String? =
        value?.let { Base64.encodeToString(it, Base64.NO_WRAP) }

    private fun decode(value: String?): ByteArray? =
        value?.let { runCatching { Base64.decode(it, Base64.NO_WRAP) }.getOrNull() }
}

