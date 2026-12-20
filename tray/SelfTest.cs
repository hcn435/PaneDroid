using System;
using System.Collections.Generic;
using System.IO;
using System.Threading;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// Headless check of the tray's own start path: it creates the virtual display, launches the
    /// streaming service and reports the pairing code, exactly as the menu action does.
    /// </summary>
    internal static class SelfTest
    {
        public static int Run(string outputPath)
        {
            var lines = new List<string>();
            try
            {
                return RunCore(outputPath, lines);
            }
            catch (Exception failure)
            {
                lines.Add("FAIL " + failure.GetType().Name + ": " + failure.Message);
                return 1;
            }
            finally
            {
                try
                {
                    File.WriteAllLines(outputPath, lines.ToArray());
                }
                catch (Exception writeFailure)
                {
                    // Surface the write problem in the exit code path rather than losing it.
                    Console.Error.WriteLine("Could not write " + outputPath + ": " + writeFailure.Message);
                }
            }
        }

        private static int RunCore(string outputPath, List<string> lines)
        {
            var baseDirectory = AppDomain.CurrentDomain.BaseDirectory;
            StreamService service = null;
            try
            {
                lines.Add("Base directory: " + baseDirectory);
                lines.Add("Current directory: " + Environment.CurrentDirectory);
                lines.Add("Elevated: " + IsElevated());
                var addresses = StreamService.LocalAddresses();
                lines.Add("Addresses: " + string.Join(", ", ToArray(addresses)));
                if (addresses.Count == 0)
                {
                    lines.Add("FAIL no usable IPv4 address");
                    return 1;
                }

                lines.Add("Displays before start: " + string.Join(", ", ToArray(StreamService.ExtendedDisplays(baseDirectory))));
                service = new StreamService(baseDirectory, Program.DataDirectory);
                lines.Add("Certificate: " + service.Fingerprint);

                var started = false;
                service.Changed += delegate
                {
                    lines.Add("event: status=" + service.Status +
                        " pairing=" + (string.IsNullOrEmpty(service.PairingCode) ? "-" : service.PairingCode) +
                        " display=" + service.DisplayName +
                        " encoder=" + (string.IsNullOrEmpty(service.Encoder) ? "-" : service.Encoder));
                    if (!string.IsNullOrEmpty(service.PairingCode)) started = true;
                };

                service.Start(SelfTest.BindAddress(), string.Empty);
                var deadline = DateTime.UtcNow.AddSeconds(30);
                while (DateTime.UtcNow < deadline && !started)
                {
                    Thread.Sleep(500);
                }

                lines.Add("Running: " + service.Running);
                lines.Add("Display: " + service.DisplayName);
                lines.Add("Pairing code: " + (string.IsNullOrEmpty(service.PairingCode) ? "-" : service.PairingCode));
                lines.Add("Displays while running: " + string.Join(", ", ToArray(StreamService.ExtendedDisplays(baseDirectory))));

                if (!started || string.IsNullOrEmpty(service.PairingCode))
                {
                    lines.Add("FAIL the streaming service did not report a pairing code");
                    return 1;
                }
                lines.Add("PASS tray start path created the display and reported a pairing code");
                return 0;
            }
            finally
            {
                if (service != null) service.Dispose();
                lines.Add("Displays after stop: " + string.Join(", ", ToArray(StreamService.ExtendedDisplays(baseDirectory))));
            }
        }

        /// <summary>
        /// Keeps the tray-owned stream running until the marker file appears, so an external client
        /// can connect to exactly the service the tray menu would have started.
        /// </summary>
        public static int RunHold(string outputPath, string releasePath, int seconds)
        {
            var lines = new List<string>();
            var exitCode = 1;
            try
            {
                exitCode = RunHoldCore(outputPath, releasePath, seconds, lines);
                return exitCode;
            }
            catch (Exception failure)
            {
                lines.Add("FAIL " + failure.GetType().Name + ": " + failure.Message);
                return 1;
            }
            finally
            {
                // RunHoldCore publishes progress itself; only a failure path needs this write.
                if (exitCode != 0)
                {
                    try { File.WriteAllLines(outputPath, lines.ToArray()); }
                    catch (Exception writeFailure)
                    {
                        Console.Error.WriteLine("Could not write " + outputPath + ": " + writeFailure.Message);
                    }
                }
            }
        }

        private static int RunHoldCore(string outputPath, string releasePath, int seconds, List<string> lines)
        {
            var baseDirectory = AppDomain.CurrentDomain.BaseDirectory;
            StreamService service = null;
            var logLock = new object();
            Action flush = delegate
            {
                lock (logLock)
                {
                    try { File.WriteAllLines(outputPath, lines.ToArray()); }
                    catch (IOException) { }
                }
            };
            try
            {
                lines.Add("Elevated: " + IsElevated());
                var addresses = StreamService.LocalAddresses();
                lines.Add("Addresses: " + string.Join(", ", ToArray(addresses)));
                if (addresses.Count == 0)
                {
                    lines.Add("FAIL no usable IPv4 address");
                    flush();
                    return 1;
                }
                service = new StreamService(baseDirectory, Program.DataDirectory);
                lines.Add("Certificate: " + service.Fingerprint);
                flush();
                service.Changed += delegate
                {
                    lock (logLock)
                    {
                        lines.Add("event: status=" + service.Status +
                            " pairing=" + (string.IsNullOrEmpty(service.PairingCode) ? "-" : service.PairingCode) +
                            " display=" + service.DisplayName +
                            " encoder=" + (string.IsNullOrEmpty(service.Encoder) ? "-" : service.Encoder));
                    }
                    // Publish progress immediately so an external client can read the pairing code.
                    flush();
                };
                service.Start(SelfTest.BindAddress(), string.Empty);
                var ready = DateTime.UtcNow.AddSeconds(30);
                while (DateTime.UtcNow < ready && string.IsNullOrEmpty(service.PairingCode))
                {
                    Thread.Sleep(500);
                }
                if (string.IsNullOrEmpty(service.PairingCode))
                {
                    lines.Add("FAIL no pairing code");
                    flush();
                    return 1;
                }
                lock (logLock)
                {
                    lines.Add("Holding for a client on " + SelfTest.BindAddress() + ":27183 for up to " + seconds + " s");
                }
                flush();
                // USB mode needs the same provisioning the tray performs, otherwise the self-test
                // would pass while the real USB path stays broken.
                var probeSettings = new TraySettings(Program.DataDirectory);
                if (UsbCheck || probeSettings.Mode == "usb")
                {
                    string serial;
                    if (UsbProvisioning.HasDevice(out serial))
                    {
                        string usbMessage;
                        var forwarded = UsbProvisioning.EnsureReverse(serial, service.Port, out usbMessage);
                        lock (logLock)
                        {
                            lines.Add(forwarded
                                ? "USB reverse established"
                                : "USB reverse failed: " + usbMessage.Trim());
                        }
                        flush();
                        if (forwarded)
                        {
                            var pushed = UsbProvisioning.PushConfiguration(serial, "127.0.0.1", service.Port,
                                service.Fingerprint, service.PairingCode, out usbMessage);
                            lock (logLock)
                            {
                                lines.Add(pushed ? "USB configuration pushed to the phone"
                                    : "USB push failed: " + usbMessage.Trim());
                            }
                            flush();
                        }
                    }
                    else
                    {
                        lock (logLock) { lines.Add("USB mode: no authorised device"); }
                        flush();
                    }
                }
                var deadline = DateTime.UtcNow.AddSeconds(seconds);
                while (DateTime.UtcNow < deadline)
                {
                    if (File.Exists(releasePath)) break;
                    Thread.Sleep(500);
                }
                lock (logLock)
                {
                    lines.Add("Encoder used: " + (string.IsNullOrEmpty(service.Encoder) ? "-" : service.Encoder));
                    lines.Add("Final status: " + service.Status);
                    if (string.IsNullOrEmpty(service.Encoder)) {
                        lines.Add("FAIL no active encoder observed");
                        return 1;
                    }
                    lines.Add("PASS tray service served a client");
                }
                return 0;
            }
            finally
            {
                if (service != null) service.Dispose();
                flush();
            }
        }

        /// <summary>
        /// Use only a loopback address for local checks.
        /// </summary>
        static bool UsbCheck { get { return Array.IndexOf(Environment.GetCommandLineArgs(), "--usb-check") >= 0; } }

        // Local self-tests must never start an unconfirmed LAN listener.
        internal static string BindAddress()
        {
            return ConnectionPolicy.UsbAddress;
        }

        private static bool IsElevated()
        {
            try
            {
                using (var identity = System.Security.Principal.WindowsIdentity.GetCurrent())
                {
                    var principal = new System.Security.Principal.WindowsPrincipal(identity);
                    return principal.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
                }
            }
            catch (Exception)
            {
                return false;
            }
        }

        private static string[] ToArray(IReadOnlyList<string> values)
        {
            var result = new string[values.Count];
            for (var index = 0; index < values.Count; index++) result[index] = values[index];
            return result;
        }
    }
}
