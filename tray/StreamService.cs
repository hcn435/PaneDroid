using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Text.RegularExpressions;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// Owns the virtual display process and the streaming server, so a single tray action
    /// creates the extended display and starts sending it to the phone.
    /// </summary>
    internal sealed class StreamService : IDisposable
    {
        private readonly string baseDirectory;
        private readonly string dataDirectory;
        
        private readonly int streamPort = 27183;
        private Process display;
        private Process server;

        public StreamService(string baseDirectory, string dataDirectory)
        {
            this.baseDirectory = baseDirectory;
            this.dataDirectory = dataDirectory;
            
            PairingCode = string.Empty;
            Status = "已停止";
            DisplayName = string.Empty;
            Address = string.Empty;
            Encoder = string.Empty;
        }

        public bool Running
        {
            get { return (display != null && !display.HasExited) || (server != null && !server.HasExited); }
        }

        public string Fingerprint { get { return string.Empty; } }
        /// <summary>Port the streaming server listens on; usb provisioning forwards this one.</summary>
        public int Port { get { return streamPort; } }
        public string PairingCode { get; private set; }
        public string Status { get; private set; }
        public string DisplayName { get; private set; }
        public string Address { get; private set; }
        public string Encoder { get; private set; }

        public event EventHandler Changed;

        /// <summary>
        /// Lists the IPv4 addresses the phone can reach. The loopback address comes last because
        /// the USB path uses adb reverse to forward a phone connection to 127.0.0.1.
        /// </summary>
        public static IReadOnlyList<string> LocalAddresses()
        {
            var addresses = new List<string>();
            var withoutGateway = new List<string>();
            foreach (var adapter in NetworkInterface.GetAllNetworkInterfaces())
            {
                if (adapter.OperationalStatus != OperationalStatus.Up) continue;
                switch (adapter.NetworkInterfaceType)
                {
                    case NetworkInterfaceType.Ethernet:
                    case NetworkInterfaceType.GigabitEthernet:
                    case NetworkInterfaceType.FastEthernetFx:
                    case NetworkInterfaceType.FastEthernetT:
                    case NetworkInterfaceType.Wireless80211:
                        break;
                    default:
                        continue;
                }
                var properties = adapter.GetIPProperties();
                var hasGateway = properties.GatewayAddresses.Any(gateway =>
                    gateway.Address.AddressFamily == AddressFamily.InterNetwork && !gateway.Address.Equals(IPAddress.Any));
                var candidates = hasGateway ? addresses : withoutGateway;
                foreach (var unicast in properties.UnicastAddresses)
                {
                    if (unicast.Address.AddressFamily != AddressFamily.InterNetwork) continue;
                    if (IPAddress.IsLoopback(unicast.Address) || unicast.Address.Equals(IPAddress.Any)) continue;
                    var text = unicast.Address.ToString();
                    if (text.StartsWith("169.254.", StringComparison.Ordinal)) continue;
                    candidates.Add(text);
                }
            }
            addresses.AddRange(withoutGateway);
            addresses.Add("127.0.0.1");
            return addresses.Distinct().ToList();
        }

        /// <summary>Finds indirect display outputs that are not the primary screen.</summary>
        public static IReadOnlyList<string> ExtendedDisplays(string baseDirectory)
        {
            var result = new List<string>();
            var probe = Path.Combine(baseDirectory, "capture_wgc.exe");
            if (!File.Exists(probe)) return result;
            var info = new ProcessStartInfo(probe)
            {
                UseShellExecute = false,
                RedirectStandardOutput = true,
                CreateNoWindow = true
            };
            info.Arguments = "--list";
            using (var process = Process.Start(info))
            {
                if (process == null) return result;
                var output = process.StandardOutput.ReadToEnd();
                process.WaitForExit(5000);
                foreach (var line in output.Split('\n'))
                {
                    if (!line.Contains(" primary=0 ") || !line.TrimEnd().EndsWith(" pane=1", StringComparison.Ordinal)) continue;
                    var name = line.Split(' ')[0].Trim();
                    if (name.Length > 0) result.Add(name);
                }
            }
            return result;
        }

        public void Start(string address, string preferredDisplay, string videoMode = "1080p30")
        {
            if (Running) return;
            Address = address;
            Status = "正在创建虚拟屏";
            InvokeChanged();

            var deviceExecutable = Path.Combine(baseDirectory, "ExtDisplayPhase0Device.exe");
            if (!File.Exists(deviceExecutable))
            {
                Status = "缺少虚拟屏程序";
                InvokeChanged();
                return;
            }
            if (ExtendedDisplays(baseDirectory).Count > 0) {
                Status = "已有专用扩展屏，请先关闭其他实例";
                InvokeChanged();
                return;
            }
            var vdd = Environment.GetCommandLineArgs().Contains("--vdd");
            var deviceInfo = new ProcessStartInfo(deviceExecutable, vdd ? "--vdd" : "")
            {
                UseShellExecute = false,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                CreateNoWindow = true,
                WorkingDirectory = baseDirectory
            };
            display = Process.Start(deviceInfo);
            // Windows can report a cloned or 800 x 600 desktop during activation.
            // Wait for the helper to finish mode negotiation before binding DXGI.
            if (vdd)
            {
                var ready = System.Threading.Tasks.Task.Run(() => {
                    string line;
                    while ((line = display.StandardOutput.ReadLine()) != null)
                        if (line.StartsWith("Press Enter", StringComparison.Ordinal)) return true;
                    return false;
                });
                if (!ready.Wait(20000) || !ready.Result)
                {
                    Status = "驱动没有就绪，请先运行驱动实测";
                    StopProcesses();
                    InvokeChanged();
                    return;
                }
            }
            string target = null;
            for (var attempt = 0; attempt < 20; attempt++)
            {
                System.Threading.Thread.Sleep(500);
                var available = ExtendedDisplays(baseDirectory);
                if (display == null || display.HasExited) break;
                if (available.Count != 1) continue;
                target = Contains(available, preferredDisplay) ? preferredDisplay : available[0];
                break;
            }
            if (string.IsNullOrEmpty(target) || !Contains(ExtendedDisplays(baseDirectory), target))
            {
                Status = "未识别到专用扩展屏，请检查驱动和 Windows 扩展模式";
                StopProcesses();
                InvokeChanged();
                return;
            }
            DisplayName = target;
            StartServer(videoMode);
        }

        public void ChangeVideoMode(string videoMode)
        {
            ChangeConnection(Address, videoMode);
        }

        public bool ChangeConnection(string address, string videoMode)
        {
            if (display == null || display.HasExited || string.IsNullOrEmpty(DisplayName)) return false;
            StopServer();
            Address = address;
            PairingCode = string.Empty;
            StartServer(videoMode);
            return true;
        }

        private void StartServer(string videoMode)
        {
            var serverExecutable = Path.Combine(baseDirectory, "extdisplay-server.exe");
            if (!File.Exists(serverExecutable))
            {
                Status = "缺少串流服务";
                StopProcesses();
                InvokeChanged();
                return;
            }
            var serverInfo = new ProcessStartInfo(serverExecutable)
            {
                UseShellExecute = false,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                CreateNoWindow = true,
                WorkingDirectory = baseDirectory
            };
            var credentialPath = Path.Combine(dataDirectory, "paired-credential.bin");
            serverInfo.Arguments = string.Join(" ", new[]
            {
                "--display", Quote(DisplayName),
                "--address", Quote(Address),
                "--port", streamPort.ToString(),
                "--frames", "0",
                "--video-mode", videoMode,
                "--credential-file", Quote(credentialPath)
            });
            Status = "正在启动";
            Encoder = string.Empty;
            server = new Process { StartInfo = serverInfo, EnableRaisingEvents = true };
            server.OutputDataReceived += OnOutput;
            server.ErrorDataReceived += OnError;
            server.Exited += OnServerExited;
            server.Start();
            server.BeginOutputReadLine();
            server.BeginErrorReadLine();
            InvokeChanged();
        }

        public void Stop()
        {
            StopProcesses();
            Status = "已停止";
            PairingCode = string.Empty;
            Encoder = string.Empty;
            InvokeChanged();
        }

        private void StopProcesses()
        {
            StopServer();
            // Closing stdin asks the virtual display process to release the output cleanly.
            if (display != null)
            {
                try
                {
                    if (!display.HasExited)
                    {
                        display.StandardInput.WriteLine();
                        display.StandardInput.Flush();
                        if (!display.WaitForExit(5000)) display.Kill();
                    }
                }
                catch (InvalidOperationException) { }
                catch (IOException) { }
                display.Dispose();
                display = null;
            }
        }

        private void StopServer()
        {
            var previous = server;
            server = null;
            if (previous == null) return;
            previous.Exited -= OnServerExited;
            StopProcess(ref previous);
        }

        private static void StopProcess(ref Process process)
        {
            if (process == null) return;
            try
            {
                if (!process.HasExited) process.Kill();
                process.WaitForExit(3000);
            }
            catch (InvalidOperationException) { }
            process.Dispose();
            process = null;
        }

        private void OnOutput(object sender, DataReceivedEventArgs e)
        {
            if (!ReferenceEquals(sender, server) || string.IsNullOrEmpty(e.Data)) return;
            if (e.Data.StartsWith("Pipeline fps=", StringComparison.Ordinal) ||
                    e.Data.StartsWith("Video mode fallback:", StringComparison.Ordinal) ||
                    e.Data.StartsWith("Streaming from ", StringComparison.Ordinal))
                TrayContext.Trace(e.Data);
            var pairing = Regex.Match(e.Data, @"Pairing code: (\d{6})");
            if (pairing.Success)
            {
                PairingCode = pairing.Groups[1].Value;
                Status = "等待配对";
                InvokeChanged();
                return;
            }
            if (e.Data.StartsWith("Listening on", StringComparison.Ordinal))
            {
                Status = "等待手机连接";
                // There is no pairing step any more, so a listening socket means the service is
                // ready. Self-test and callers watch PairingCode as the readiness flag.
                if (string.IsNullOrEmpty(PairingCode)) PairingCode = "ready";
                InvokeChanged();
                return;
            }
            if (e.Data.StartsWith("Pairing committed", StringComparison.Ordinal))
            {
                Status = "已配对，正在串流";
                InvokeChanged();
                return;
            }
            var name = Regex.Match(e.Data, @"from (.+) at (\d+x\d+@\d+)");
            if (name.Success)
            {
                Status = "正在串流";
                Encoder = name.Groups[1].Value + " · " + name.Groups[2].Value;
                InvokeChanged();
            }
        }

        private void OnError(object sender, DataReceivedEventArgs e)
        {
            if (!ReferenceEquals(sender, server) || string.IsNullOrEmpty(e.Data)) return;
            // The service reports a session error for every rejected connection, including a plain
            // TCP probe. Keep the text short so it stays readable in the menu and tooltip.
            var message = e.Data.Trim();
            if (message.Length > 80) message = message.Substring(0, 80) + "…";
            Status = "错误：" + message;
            InvokeChanged();
        }

        private static bool Contains(IReadOnlyList<string> values, string candidate)
        {
            for (var index = 0; index < values.Count; index++)
            {
                if (string.Equals(values[index], candidate, StringComparison.OrdinalIgnoreCase)) return true;
            }
            return false;
        }

        private void OnServerExited(object sender, EventArgs e)
        {
            if (!ReferenceEquals(sender, server)) return;
            Status = "已停止";
            InvokeChanged();
        }

        private void InvokeChanged()
        {
            var handler = Changed;
            if (handler != null) handler(this, EventArgs.Empty);
        }

        private static string Quote(string value)
        {
            return "\"" + value.Replace("\"", "\\\"") + "\"";
        }

        public void Dispose()
        {
            StopProcesses();
            if (server != null) server.Dispose();
        }
    }
}
