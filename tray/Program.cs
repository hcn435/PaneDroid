using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace ExtDisplay.Tray
{
    internal static class Program
    {
        [STAThread]
        private static void Main(string[] args)
        {
            // Headless verification drives the same service path as the tray menu.
            if (args.Length > 1 && args[0] == "--selftest")
            {
                Environment.ExitCode = SelfTest.Run(args[1]);
                return;
            }
            if (args.Length > 3 && args[0] == "--selftest-hold")
            {
                var seconds = 0;
                int.TryParse(args[3], out seconds);
                Environment.ExitCode = SelfTest.RunHold(args[1], args[2], seconds > 0 ? seconds : 60);
                return;
            }
            // A crash before the message loop would otherwise exit silently with no trace.
            AppDomain.CurrentDomain.UnhandledException += delegate(object sender, UnhandledExceptionEventArgs e)
            {
                try
                {
                    var error = e.ExceptionObject as Exception;
                    var log = Path.Combine(DataDirectory, "tray-crash.log");
                    File.AppendAllText(log, DateTime.Now.ToString("s") + " "
                        + (error == null ? e.ExceptionObject.ToString() : error.ToString())
                        + Environment.NewLine);
                }
                catch (Exception)
                {
                }
            };
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            try
            {
                Application.Run(new TrayContext(args));
            }
            catch (Exception failure)
            {
                try
                {
                    File.AppendAllText(Path.Combine(DataDirectory, "tray-crash.log"),
                        DateTime.Now.ToString("s") + " startup " + failure + Environment.NewLine);
                }
                catch (Exception)
                {
                }
                throw;
            }
        }

        internal static string DataDirectory
        {
            get
            {
                // Next to the executable keeps the tray self-contained and avoids per-user profile ACLs.
                var baseDirectory = AppDomain.CurrentDomain.BaseDirectory;
                var data = Path.Combine(baseDirectory, "state");
                Directory.CreateDirectory(data);
                return data;
            }
        }

        internal static void SetStartWithLogin(bool enabled)
        {
            LoginStart.SetEnabled(enabled);
        }

        internal static bool StartsWithLogin()
        {
            return LoginStart.IsEnabled();
        }
    }

    internal sealed class TrayContext : ApplicationContext
    {
        private readonly NotifyIcon icon;
        private readonly ToolStripMenuItem statusItem;
        private readonly ToolStripMenuItem pairingItem;
        private readonly ToolStripMenuItem addressItem;
        private readonly ToolStripMenuItem displayItem;
        private readonly ToolStripMenuItem encoderItem;
        private readonly ToolStripMenuItem fingerprintItem;
        private readonly ToolStripMenuItem startItem;
        private readonly ToolStripMenuItem stopItem;
        private readonly ToolStripMenuItem loginItem;
        private readonly StreamService service;
        private readonly List<string> addresses;
        private readonly List<string> displays;
        private readonly TraySettings settings;
        private readonly ToolStripMenuItem modeUsbItem;
        private readonly ToolStripMenuItem modeLanItem;
        private readonly ToolStripMenuItem videoModeItem;
        private int displayIndex;

        public TrayContext(string[] args)
        {
            var baseDirectory = AppDomain.CurrentDomain.BaseDirectory;
            settings = new TraySettings(Program.DataDirectory);
            service = new StreamService(baseDirectory, Program.DataDirectory);
            service.Changed += OnServiceChanged;

            addresses = new List<string>(StreamService.LocalAddresses());
            displays = new List<string>(StreamService.ExtendedDisplays(baseDirectory));
            RestoreLastChoice();

            var menu = new ContextMenuStrip();
            statusItem = new ToolStripMenuItem("状态：已停止");
            statusItem.Enabled = false;
            addressItem = new ToolStripMenuItem("地址");
            addressItem.Enabled = false;
            displayItem = new ToolStripMenuItem("虚拟屏");
            displayItem.Enabled = false;
            pairingItem = new ToolStripMenuItem("配对码");
            pairingItem.Enabled = false;
            encoderItem = new ToolStripMenuItem("编码器");
            encoderItem.Enabled = false;
            // The phone must pin this exact value, so it has to be readable and copyable.
            fingerprintItem = new ToolStripMenuItem("复制证书指纹", null, OnCopyFingerprint);
            startItem = new ToolStripMenuItem("启动串流", null, OnStart);
            stopItem = new ToolStripMenuItem("停止串流", null, OnStop);
            stopItem.Enabled = false;
            var usbMode = new ToolStripMenuItem("连接方式：USB", null, OnSelectUsbMode);
            var lanMode = new ToolStripMenuItem("连接方式：局域网", null, OnSelectLanMode);
            usbMode.Checked = settings.Mode == "usb";
            lanMode.Checked = settings.Mode == "lan";
            usbMode.CheckOnClick = false;
            lanMode.CheckOnClick = false;
            modeUsbItem = usbMode;
            modeLanItem = lanMode;
            videoModeItem = new ToolStripMenuItem("画面模式");
            AddVideoMode("1080p · 30 fps（默认）", "1080p30");
            AddVideoMode("720p · 60 fps（实验）", "720p60");
            AddVideoMode("1080p · 60 fps（实验）", "1080p60");
            var switchAddress = new ToolStripMenuItem("切换局域网地址", null, OnSwitchAddress);
            var switchDisplay = new ToolStripMenuItem("切换虚拟屏", null, OnSwitchDisplay);
            loginItem = new ToolStripMenuItem("开机自启", null, OnToggleLogin);
            loginItem.Checked = false;
            var quit = new ToolStripMenuItem("退出", null, OnExit);

            menu.Items.Add(statusItem);
            menu.Items.Add(addressItem);
            menu.Items.Add(displayItem);
            
            menu.Items.Add(encoderItem);
            
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add(startItem);
            menu.Items.Add(stopItem);
            menu.Items.Add(usbMode);
            menu.Items.Add(lanMode);
            menu.Items.Add(videoModeItem);
            menu.Items.Add(switchAddress);
            menu.Items.Add(switchDisplay);
            menu.Items.Add(new ToolStripSeparator());
            
            menu.Items.Add(quit);

            icon = new NotifyIcon();
            icon.Icon = SystemIcons.Application;
            icon.Text = "PaneDroid 拓屏";
            icon.ContextMenuStrip = menu;
            icon.Visible = true;
            icon.DoubleClick += OnStart;
            Refresh();

            var modeIndex = Array.IndexOf(args, "--mode");
            settings.Mode = ConnectionPolicy.InitialMode(args);
            settings.Address = settings.Mode == "usb" ? ConnectionPolicy.UsbAddress : FirstLanAddress();
            Refresh();
            if (args.Length == 0 || Array.IndexOf(args, "--autostart") >= 0 || modeIndex >= 0)
            {
                // The tray has no form yet, so defer until the message loop runs.
                var starter = new Timer();
                starter.Interval = 500;
                starter.Tick += delegate
                {
                    starter.Stop();
                    starter.Dispose();
                    Trace("自启动：地址数=" + addresses.Count + " 虚拟屏数=" + displays.Count);
                    try
                    {
                        StartAndShowConnection();
                    }
                    catch (Exception failure)
                    {
                        Trace("自启动失败：" + failure);
                        statusItem.Text = "状态：启动失败 - " + failure.Message;
                    }
                };
                starter.Start();
            }
        }

        /// <summary>Records startup decisions so a silent failure can be diagnosed from disk.</summary>
        internal static void Trace(string message)
        {
            try
            {
                File.AppendAllText(Path.Combine(Program.DataDirectory, "tray-trace.log"),
                    DateTime.Now.ToString("s") + " " + message + Environment.NewLine);
            }
            catch (Exception)
            {
            }
        }

        private void OnServiceChanged(object sender, EventArgs e)
        {
            // Remember the display that actually came up so the next start reuses it.
            if (!string.IsNullOrEmpty(service.DisplayName) && service.DisplayName != settings.Display)
            {
                settings.Display = service.DisplayName;
                settings.Save();
            }
            var menu = icon == null ? null : icon.ContextMenuStrip;
            if (menu == null) return;
            // Before the handle exists this call throws; the message loop has not started yet.
            if (!menu.IsHandleCreated)
            {
                Refresh();
                return;
            }
            try
            {
                menu.BeginInvoke((Action)Refresh);
            }
            catch (InvalidOperationException)
            {
                Refresh();
            }
        }

        private void RestoreLastChoice()
        {
            if (!string.IsNullOrEmpty(settings.Display))
            {
                var restored = displays.IndexOf(settings.Display);
                if (restored >= 0) displayIndex = restored;
            }
        }

        /// <summary>
        /// Starts the stream and, once the server publishes its pairing code, shows the dialog that
        /// carries the address and both codes. This is the whole one-click flow.
        /// </summary>
        private void StartAndShowConnection()
        {
            ReloadAddresses();
            var bindAddress = SelectedAddress();
            if (bindAddress == null)
            {
                statusItem.Text = "状态：没有可用的局域网地址";
                Trace("启动中止：没有可用的局域网地址");
                return;
            }
            if (!ConnectionPolicy.Confirm(settings.Mode, bindAddress))
            {
                if (!service.Running) {
                    settings.Mode = "usb";
                    settings.Address = ConnectionPolicy.UsbAddress;
                    Refresh();
                }
                return;
            }
            StartApproved(bindAddress);
        }

        private void StartApproved(string bindAddress)
        {
            // The display is created by StreamService.Start, so an empty list here is expected and
            // must not block the one-click path. Pass the remembered name when one is known.
            var preferred = displays.Count > 0 ? displays[displayIndex] : settings.Display;
            settings.Address = bindAddress;
            settings.Save();
            Trace("启动：模式=" + (settings.Mode ?? "<未选>") +
                " 虚拟屏=[" + (preferred ?? "<自动>") + "]");
            service.Start(bindAddress, preferred ?? string.Empty, settings.VideoMode);
            WaitForPairingThenShowDialog(DateTime.UtcNow.AddSeconds(30));
            // Whenever adb can reach the phone, hand it the current details. This keeps the phone in
            // step after a certificate change or a cleared credential, which otherwise leaves it
            // retrying a stale pairing code forever. USB additionally needs the port forwarded.
            if (settings.Mode == "usb" && service.Running) ProvisionOverAdb();
        }

        /// <summary>
        /// Pushes the current connection details to a phone reachable over adb.
        ///
        /// USB mode has no broadcast path, so without this the phone could never find the PC. The
        /// same push also repairs a stale pairing after the certificate changes or the phone loses
        /// its credential, which would otherwise leave it retrying an outdated code.
        /// </summary>
        private void ProvisionOverAdb()
        {
            string serial;
            if (!UsbProvisioning.HasDevice(out serial))
            {
                Trace("没有检测到已授权的 USB 设备");
                return;
            }
            string message;
            var address = service.Address;
            if (string.IsNullOrEmpty(address)) return;
            if (settings.Mode == "usb")
            {
                if (!UsbProvisioning.EnsureReverse(serial, service.Port, out message))
                {
                    Trace("USB 端口转发失败");
                    statusItem.Text = "状态：USB 端口转发失败";
                    return;
                }
                Trace("USB 端口转发已建立");
            }
            var fingerprint = service.Fingerprint;
            if (UsbProvisioning.PushConfiguration(serial, address, service.Port, fingerprint,
                    service.PairingCode, out message))
            {
                Trace("配置已推送到手机");
            }
            else
            {
                Trace("配置推送失败，请检查应用与调试授权");
            }
        }

        private void WaitForPairingThenShowDialog(DateTime deadline)
        {
            if (service.Running && !string.IsNullOrEmpty(service.PairingCode))
            {
                ShowConnectionDialog();
                return;
            }
            if (DateTime.UtcNow >= deadline || !service.Running)
            {
                ShowConnectionDialog();
                return;
            }
            var timer = new Timer();
            timer.Interval = 300;
            timer.Tick += delegate
            {
                timer.Stop();
                timer.Dispose();
                if (!service.Running || !string.IsNullOrEmpty(service.PairingCode)
                        || DateTime.UtcNow >= deadline)
                {
                    ShowConnectionDialog();
                    return;
                }
                WaitForPairingThenShowDialog(deadline);
            };
            timer.Start();
        }

        private void ShowConnectionDialog()
        {
            var status = service.Status;
            if (string.IsNullOrEmpty(service.PairingCode) && !service.Running)
            {
                status = "启动失败：" + service.Status;
            }
            using (var form = new ConnectForm(
                string.IsNullOrEmpty(service.Address) ? (SelectedAddress() ?? string.Empty) : service.Address,
                status))
            {
                form.ShowDialog();
            }
        }

        private void OnStart(object sender, EventArgs e)
        {
            StartAndShowConnection();
        }

        private void OnStop(object sender, EventArgs e)
        {
            service.Stop();
        }

        private void AddVideoMode(string label, string mode)
        {
            var item = new ToolStripMenuItem(label, null, (sender, args) =>
            {
                if (settings.VideoMode == mode) return;
                settings.VideoMode = mode;
                settings.Save();
                service.ChangeVideoMode(mode);
                Refresh();
            });
            item.Tag = mode;
            videoModeItem.DropDownItems.Add(item);
        }

        /// <summary>
        /// USB mode binds loopback: adb reverse forwards the phone's connection to 127.0.0.1, so the
        /// server must listen there rather than on a LAN address.
        /// </summary>
        private void OnSelectUsbMode(object sender, EventArgs e)
        {
            ApplyMode("usb", "127.0.0.1");
        }

        /// <summary>LAN mode binds a real network address the phone can reach directly.</summary>
        private void OnSelectLanMode(object sender, EventArgs e)
        {
            ReloadAddresses();
            var lanAddress = FirstLanAddress();
            if (lanAddress == null)
            {
                statusItem.Text = "状态：没有可用的局域网地址";
                return;
            }
            ApplyMode("lan", lanAddress);
        }

        private void ApplyMode(string mode, string address)
        {
            if (!ConnectionPolicy.Confirm(mode, address)) return;
            var wasRunning = service.Running;
            settings.Mode = mode;
            settings.Address = address;
            settings.Save();
            Refresh();
            if (!wasRunning || service.Address == address) return;
            if (service.ChangeConnection(address, settings.VideoMode))
            {
                if (settings.Mode == "usb" && service.Running) ProvisionOverAdb();
            }
            else
            {
                service.Stop();
                StartApproved(address);
            }
        }

        private void ReloadAddresses()
        {
            addresses.Clear();
            addresses.AddRange(StreamService.LocalAddresses());
        }

        private string FirstLanAddress()
        {
            return addresses.Count > 1 ? addresses[0] : null;
        }

        /// <summary>The address the server should bind for the selected mode.</summary>
        private string SelectedAddress()
        {
            if (settings.Mode == "usb") return "127.0.0.1";
            if (settings.Address != "127.0.0.1" && addresses.Contains(settings.Address)) return settings.Address;
            return FirstLanAddress();
        }

        private void OnSwitchAddress(object sender, EventArgs e)
        {
            // Only meaningful for LAN mode; USB always uses loopback.
            if (settings.Mode == "usb") return;
            ReloadAddresses();
            var lanCount = addresses.Count - 1;
            if (lanCount == 0)
            {
                statusItem.Text = "状态：没有可用的局域网地址";
                return;
            }
            var current = addresses.IndexOf(SelectedAddress());
            ApplyMode("lan", addresses[(current + 1) % lanCount]);
        }

        private void OnSwitchDisplay(object sender, EventArgs e)
        {
            if (displays.Count == 0) return;
            displayIndex = (displayIndex + 1) % displays.Count;
            settings.Display = displays[displayIndex];
            settings.Save();
            Refresh();
        }

        private void OnCopyFingerprint(object sender, EventArgs e)
        {
            var fingerprint = service.Fingerprint;
            if (string.IsNullOrEmpty(fingerprint)) return;
            try
            {
                Clipboard.SetText(fingerprint);
                statusItem.Text = "状态：指纹已复制到剪贴板";
            }
            catch (Exception)
            {
                // A busy clipboard must not break the menu; the value stays visible in the item.
                statusItem.Text = "状态：指纹 " + fingerprint;
            }
        }

        private void OnToggleLogin(object sender, EventArgs e)
        {
            Program.SetStartWithLogin(!loginItem.Checked);
            loginItem.Checked = false;
        }

        private void Refresh()
        {
            statusItem.Text = "状态：" + service.Status;
            var mode = settings.Mode;
            if (mode == "usb")
            {
                addressItem.Text = "地址：127.0.0.1（USB）";
            }
            else if (SelectedAddress() != null)
            {
                addressItem.Text = "地址：" + SelectedAddress() + "（局域网）";
            }
            else
            {
                addressItem.Text = "地址：没有可用的网卡";
            }
            if (modeUsbItem != null) modeUsbItem.Checked = mode == "usb";
            if (modeLanItem != null) modeLanItem.Checked = mode != "usb";
            foreach (ToolStripMenuItem item in videoModeItem.DropDownItems)
                item.Checked = (string)item.Tag == settings.VideoMode;
            if (displays.Count > 0)
            {
                displayItem.Text = "虚拟屏：" + displays[displayIndex];
            }
            else
            {
                displayItem.Text = "虚拟屏：未检测到虚拟屏";
            }
            if (string.IsNullOrEmpty(service.PairingCode))
            {
                pairingItem.Text = "配对码：" + (service.Running ? "已配对" : "启动后显示");
            }
            else
            {
                pairingItem.Text = "配对码：" + service.PairingCode;
            }
            encoderItem.Text = "编码器：" +
                (string.IsNullOrEmpty(service.Encoder) ? "等待中" : service.Encoder);
            var fingerprint = service.Fingerprint;
            fingerprintItem.Text = string.IsNullOrEmpty(fingerprint)
                ? "复制证书指纹"
                : "复制证书指纹（" + fingerprint.Substring(0, 16) + "...)";
            startItem.Enabled = !service.Running && addresses.Count > 0;
            stopItem.Enabled = service.Running;
            // NotifyIcon.Text is limited to 63 characters and throws when exceeded, so a long
            // error message must never be copied into the tooltip verbatim.
            icon.Text = FitTooltip("PaneDroid 拓屏 - " + service.Status);
        }

        /// <summary>Clamps text to the tooltip limit instead of throwing on a long status.</summary>
        private static string FitTooltip(string text)
        {
            const int limit = 63;
            if (string.IsNullOrEmpty(text)) return "PaneDroid 拓屏";
            return text.Length <= limit ? text : text.Substring(0, limit - 1) + "…";
        }

        private void OnExit(object sender, EventArgs e)
        {
            service.Dispose();
            icon.Visible = false;
            Application.Exit();
        }
    }
}

