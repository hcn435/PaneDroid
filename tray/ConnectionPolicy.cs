using System;
using System.IO;
using System.Net;
using System.Windows.Forms;

// Both the home window and tray use the same read-only ADB check.
// No code here downloads, installs, or changes the user's PATH.
internal static class ConnectionPolicy
{
    internal const string UsbAddress = "127.0.0.1";
    internal static string InitialMode(string[] args)
    {
        int mode = Array.IndexOf(args, "--mode");
        return mode >= 0 && mode + 1 < args.Length && args[mode+1] == "lan"
            && Array.IndexOf(args,"--autostart") < 0 ? "lan" : "usb";
    }

    internal static string LocateAdb()
    {
        string sdk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "Android", "Sdk", "platform-tools");
        string paths = sdk + @";C:\Android\platform-tools;" + Environment.GetEnvironmentVariable("PATH");
        foreach (string part in paths.Split(Path.PathSeparator))
        {
            string directory = part.Trim().Trim('"');
            try {
                if (!Path.IsPathRooted(directory)) continue;
                string file = Path.Combine(directory, "adb.exe");
                if (File.Exists(file)) return file;
            } catch (ArgumentException) { }
        }
        return null;
    }

    internal static void ShowAdbGuide()
    {
        MessageBox.Show("未找到 ADB。请自行完成以下步骤。\n\n" +
            "1. 在 Android 开发者网站下载适用于 Windows 的 SDK Platform-Tools。\n" +
            "    https://developer.android.com/tools/releases/platform-tools\n" +
            "2. 解压后，将包含 adb.exe 的 platform-tools 文件夹加入用户 Path，或放到 C:\\Android\\platform-tools。\n" +
            "3. 重新打开拓屏，点击「重新检测」。开启手机 USB 调试，连接数据线并授权自己的电脑。\n\n" +
            "拓屏不会下载工具或修改环境变量。可按 Ctrl+C 复制本提示。",
            "USB 连接 · ADB 安装教程", MessageBoxButtons.OK, MessageBoxIcon.Information);
    }

    // Ask at the point of use. Never treat saved configuration as consent.
    internal static bool Allow(string mode, string address, Func<bool> adbFound,
        Action showGuide, Func<bool> confirmLan)
    {
        if (mode == "usb" && address == UsbAddress) {
            if (adbFound()) return true;
            showGuide();
            return false;
        }
        IPAddress ip;
        return mode == "lan" && IPAddress.TryParse(address, out ip)
            && ip.AddressFamily == System.Net.Sockets.AddressFamily.InterNetwork
            && !IPAddress.IsLoopback(ip) && !ip.Equals(IPAddress.Any) && confirmLan();
    }

    internal static bool Confirm(string mode, string address)
    {
        return Allow(mode, address, () => LocateAdb() != null, ShowAdbGuide, () =>
            MessageBox.Show("Wi-Fi 画面未经加密，无需配对。能访问这台电脑的其他设备可能看到你的副屏。\n\n" +
                "仅在可信、隔离的网络中继续。是否允许本次使用 Wi-Fi？",
                "PaneDroid 拓屏 · 确认 Wi-Fi 风险", MessageBoxButtons.YesNo,
                MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) == DialogResult.Yes);
    }
}
