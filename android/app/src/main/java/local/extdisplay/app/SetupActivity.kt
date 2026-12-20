package local.extdisplay.app

import android.app.Activity
import android.app.AlertDialog
import android.widget.ScrollView
import android.content.Intent
import android.os.Bundle
import android.text.InputType
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import local.extdisplay.display.ClientSettings
import local.extdisplay.display.DisplayActivity
import local.extdisplay.display.KeepAliveService
import local.extdisplay.transport.Discovery
import local.extdisplay.transport.PairingCode

/** The first launch defaults to USB. Choosing Wi-Fi starts LAN discovery. */
class SetupActivity : Activity() {
    private lateinit var settings: ClientSettings
    private lateinit var hostField: EditText
    private lateinit var portField: EditText
    private lateinit var fingerprintField: EditText
    private lateinit var pairingField: EditText
    private lateinit var statusLabel: TextView
    private lateinit var manualGroup: LinearLayout
    private var discoveryId = 0
    private lateinit var modeGroup: android.widget.RadioGroup

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = ClientSettings(this)
        settings.mode = "usb"
        settings.host = ""
        settings.port = 27183
        buildUi()
        statusLabel.text = "USB 模式：请连接数据线并在电脑上启动 USB。"
        handleLaunch(intent)
    }

    private fun handleLaunch(request: Intent?) {
        val host = request?.getStringExtra("host") ?: return
        if (host.isBlank() || request.getBooleanExtra("resetPairing", false)) return
        fun connect() {
            discoveryId++
            applySupplied(request)
            launchDisplay()
        }
        if (host == "127.0.0.1") connect() else confirmWifi { connect() }
    }

    private fun confirmWifi(approved: () -> Unit) {
        AlertDialog.Builder(this)
            .setTitle("确认使用 Wi-Fi")
            .setMessage("画面未经加密，无需配对。同一网络中的其他设备可能看到你的副屏。请仅在可信的隔离网络内继续。")
            .setNegativeButton("取消", null)
            .setPositiveButton("继续") { _, _ -> approved() }
            .show()
    }

    private fun showLicenses() {
        val notices = listOf("NOTICE.txt", "PaneDroid-MIT.txt", "Apache-2.0.txt").joinToString("\n\n") { name ->
            assets.open("licenses/$name").bufferedReader().use { it.readText() }
        }
        AlertDialog.Builder(this).setTitle("开源许可").setMessage(notices)
            .setPositiveButton("关闭", null).show()
    }

    private fun buildUi() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 48, 32, 48)
        }
        statusLabel = TextView(this).apply { text = "正在查找电脑…" }

        // The user picks the transport explicitly; USB goes through adb reverse to loopback.
        modeGroup = android.widget.RadioGroup(this).apply {
            orientation = LinearLayout.HORIZONTAL
        }
        val lanRadio = android.widget.RadioButton(this).apply { text = "Wi-Fi 局域网"; id = View.generateViewId() }
        val usbRadio = android.widget.RadioButton(this).apply { text = "USB"; id = View.generateViewId() }
        modeGroup.addView(lanRadio)
        modeGroup.addView(usbRadio)
        modeGroup.check(usbRadio.id)
        modeGroup.setOnCheckedChangeListener { _, checkedId ->
            if (checkedId == usbRadio.id) {
                discoveryId++
                settings.mode = "usb"
                settings.host = ""
                settings.port = 27183
                hostField.setText("")
                manualGroup.visibility = View.GONE
                statusLabel.text = "USB 模式：连接数据线，在手机上授权自己的电脑。"
            } else if (checkedId == lanRadio.id && settings.mode != "lan") {
                // Keep USB selected until the user explicitly accepts the warning.
                modeGroup.check(usbRadio.id)
                confirmWifi {
                    settings.mode = "lan"
                    modeGroup.check(lanRadio.id)
                    startDiscovery()
                }
            }
        }

        manualGroup = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
        }
        hostField = EditText(this).apply { hint = "输入电脑显示的局域网地址"; setText(settings.host) }
        portField = EditText(this).apply { hint = "端口"; setText(settings.port.toString()) }
        pairingField = EditText(this).apply { hint = "配对码"; inputType = InputType.TYPE_CLASS_NUMBER }
        fingerprintField = EditText(this).apply { hint = "证书指纹" }
        manualGroup.addView(hostField)
        manualGroup.addView(portField)

        val manualToggle = Button(this).apply { text = "手动设置地址" }
        manualToggle.setOnClickListener {
            if (settings.mode != "lan") {
                statusLabel.text = "手动地址仅用于 Wi-Fi。请先选择 Wi-Fi 局域网。"
                return@setOnClickListener
            }
            discoveryId++
            manualGroup.visibility = if (manualGroup.visibility == View.VISIBLE) View.GONE else View.VISIBLE
        }
        val connect = Button(this).apply { text = "连接并显示" }
        connect.setOnClickListener { connectNow() }
        val rescan = Button(this).apply { text = "通过 Wi-Fi 查找电脑" }
        rescan.setOnClickListener { if (settings.mode == "lan") startDiscovery() else modeGroup.check(lanRadio.id) }

        root.addView(TextView(this).apply {
            text = "PaneDroid 拓屏"
            textSize = 24f
        })
        root.addView(TextView(this).apply {
            text = "USB 需要数据线和 USB 调试授权。\nWi-Fi 只用于可信隔离网络。画面明文传输，无需配对，同网设备可能看到副屏。"
            setPadding(0, 18, 0, 18)
        })
        root.addView(modeGroup)
        root.addView(statusLabel)
        root.addView(connect)
        root.addView(rescan)
        root.addView(manualToggle)
        root.addView(manualGroup)
        root.addView(Button(this).apply {
            text = "开源许可"
            setOnClickListener { showLicenses() }
        })
        val scroll = ScrollView(this)
        scroll.addView(root)
        scroll.setOnApplyWindowInsetsListener { view, insets ->
            if (android.os.Build.VERSION.SDK_INT >= 30) {
                val bars = insets.getInsets(android.view.WindowInsets.Type.systemBars() or android.view.WindowInsets.Type.displayCutout())
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            }
            insets
        }
        setContentView(scroll)
    }

    /** Discovers the PC in the background and fills the address and fingerprint automatically. */
    private fun startDiscovery() {
        if (settings.mode != "lan") return
        val request = ++discoveryId
        statusLabel.text = "正在查找电脑…"
        Thread({
            val found = Discovery.find()
            runOnUiThread {
                if (request != discoveryId || settings.mode != "lan" || isFinishing || isDestroyed) return@runOnUiThread
                if (found == null) {
                    statusLabel.text = "没有找到电脑。请确认电脑已启动串流，并且手机与电脑在同一网络。"
                    manualGroup.visibility = View.VISIBLE
                    return@runOnUiThread
                }
                settings.host = found.address
                settings.port = found.port
                hostField.setText(found.address)
                portField.setText(found.port.toString())
                statusLabel.text = "已找到电脑 ${found.address}，正在连接…"
                // Discovery is the normal path, so connect without asking for another tap.
                launchDisplay()
            }
        }, "ExtDisplayDiscovery").start()
    }

    private fun connectNow() {
        if (settings.mode == "usb") {
            // adb reverse forwards the phone's loopback port to the PC, so no address is needed.
            settings.host = "127.0.0.1"
            settings.port = settings.port.takeIf { it in 1..65535 } ?: 27183
        } else if (manualGroup.visibility == View.VISIBLE) {
            if (hostField.text.isBlank()) {
                statusLabel.text = "请填写电脑 IP"
                return
            }
            settings.host = hostField.text.toString().trim()
            settings.port = portField.text.toString().toIntOrNull() ?: 27183
        } else if (settings.host.isBlank()) {
            // LAN without a discovered address: run discovery now instead of asking for a tap.
            startDiscovery()
            return
        }
        if (settings.host.isBlank()) {
            statusLabel.text = "还没有找到电脑，请确认电脑已启动串流后点「通过 Wi-Fi 查找电脑」。"
            return
        }
        // No certificate and no pairing code are required to connect.
        launchDisplay()
    }

    override fun onNewIntent(intent: Intent?) {
        super.onNewIntent(intent)
        setIntent(intent)
        handleLaunch(intent)
    }

    /** Automated verification supplies the same values the form collects. */
    private fun applySupplied(supplied: Intent) {
        if (supplied.getBooleanExtra("resetPairing", false)) settings.clearPairing()
        supplied.getStringExtra("host")?.takeIf { it.isNotBlank() }?.let { host ->
            settings.host = host
            settings.mode = if (host == "127.0.0.1") "usb" else "lan"
        }
        supplied.getIntExtra("port", 0).takeIf { it in 1..65535 }?.let { settings.port = it }
        val newPin = parseHex(supplied.getStringExtra("fingerprint") ?: "")?.takeIf { it.size == 32 }
        if (newPin != null) {
            // Only a saved credential can be invalidated by a new certificate. Without one the
            // pairing has not happened yet, so clearing here would discard the code just supplied.
            val previous = settings.fingerprint
            if (settings.credential != null && previous != null && !previous.contentEquals(newPin)) {
                settings.clearPairing()
            }
            settings.fingerprint = newPin
        }
        val suppliedPairing = supplied.getStringExtra("pairing") ?: ""
        PairingCode.credentialFromText(suppliedPairing)?.let { settings.pairingCode = it }
            ?: parseHex(suppliedPairing)?.takeIf { it.size == 16 }?.let { settings.pairingCode = it }
    }

    private fun launchDisplay() {
        discoveryId++
        KeepAliveService.ensureRunning(this)
        startActivity(Intent(this, DisplayActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP))
        finish()
    }

    private fun parseHex(text: String): ByteArray? {
        val cleaned = text.replace(" ", "").replace(":", "").trim()
        if (cleaned.isEmpty() || cleaned.length % 2 != 0) return null
        return runCatching { cleaned.chunked(2).map { it.toInt(16).toByte() }.toByteArray() }.getOrNull()
    }
}



