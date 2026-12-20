using System;
using System.Diagnostics;
using System.IO;
using System.Text;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// Configures the phone over USB with adb.
    ///
    /// Discovery relies on a UDP broadcast, which adb reverse cannot carry: it forwards a single TCP
    /// port. In USB mode the phone therefore cannot find the PC by itself, so the tray performs the
    /// equivalent steps directly - it forwards the stream port to the PC, then hands the phone the
    /// address, port and certificate fingerprint through an intent extra.
    /// </summary>
    internal static class UsbProvisioning
    {
        /// <summary>Forwards the phone's loopback port to the server on this PC.</summary>
        public static bool EnsureReverse(string serial, int port, out string message)
        {
            // After a reboot or cable reconnect the phone may still hold a stale mapping, and
            // --no-rebind then fails with "cannot rebind existing socket". Remove it and retry
            // without that flag so provisioning works regardless of prior state.
            RunAdb(serial, "reverse --remove tcp:" + port);
            var result = RunAdb(serial, "reverse tcp:" + port + " tcp:" + port);
            message = result;
            if (result.IndexOf("error", StringComparison.OrdinalIgnoreCase) >= 0) return false;
            // Confirm the mapping is actually present rather than trusting the exit state.
            var list = RunAdb(serial, "reverse --list");
            return list.IndexOf("tcp:" + port, StringComparison.Ordinal) >= 0;
        }

        /// <summary>True when a device is attached and authorised.</summary>
        public static bool HasDevice(out string serial)
        {
            serial = null;
            var result = RunAdb(null, "devices");
            foreach (var line in result.Split('\n'))
            {
                var trimmed = line.Trim();
                if (!trimmed.EndsWith("\tdevice") && !trimmed.EndsWith(" device")) continue;
                var fields = trimmed.Split(new[] { '\t', ' ' }, StringSplitOptions.RemoveEmptyEntries);
                if (fields.Length == 0) continue;
                // Skip the "List of devices attached" header.
                if (fields[0].IndexOf("List", StringComparison.OrdinalIgnoreCase) == 0) continue;
                serial = fields[0];
                return true;
            }
            return false;
        }

        /// <summary>
        /// Pushes the connection details to the phone. The client stores them and skips setup, so the
        /// user only ever types the pairing code once.
        /// </summary>
        public static bool PushConfiguration(string serial, string address, int port, string fingerprintHex,
            string pairingDigits, out string message)
        {
            var arguments = new StringBuilder();
            const string releaseId = "io.github.hcn435.panedroid";
            var installed = RunAdb(serial, "shell pm path " + releaseId);
            var app = installed.IndexOf("package:", StringComparison.Ordinal) >= 0
                ? releaseId : (RunAdb(serial, "shell pm path " + releaseId + ".dev")
                    .IndexOf("package:", StringComparison.Ordinal) >= 0 ? releaseId + ".dev" : "local.extdisplay");
            arguments.Append("shell am start -W -n ").Append(app).Append("/local.extdisplay.app.SetupActivity");
            arguments.Append(" --es host ").Append(address);
            arguments.Append(" --ei port ").Append(port);
            if (!string.IsNullOrEmpty(fingerprintHex)) arguments.Append(" --es fingerprint ").Append(fingerprintHex);
            if (!string.IsNullOrEmpty(pairingDigits) && pairingDigits != "ready")
            {
                arguments.Append(" --es pairing ").Append(pairingDigits);
            }
            var result = RunAdb(serial, arguments.ToString());
            message = result;
            return result.IndexOf("Status: ok", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        private static string RunAdb(string serial, string arguments)
        {
            var executable = ConnectionPolicy.LocateAdb();
            if (executable == null) return "adb was not found on this PC";
            var full = serial == null ? arguments : "-s " + serial + " " + arguments;
            var info = new ProcessStartInfo(executable, full)
            {
                UseShellExecute = false,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                CreateNoWindow = true
            };
            try
            {
                using (var process = Process.Start(info))
                {
                    if (process == null) return "could not start adb";
                    var output = new StringBuilder();
                    output.Append(process.StandardOutput.ReadToEnd());
                    output.Append(process.StandardError.ReadToEnd());
                    process.WaitForExit(15000);
                    return output.ToString();
                }
            }
            catch (Exception failure)
            {
                return failure.Message;
            }
        }

    }
}
