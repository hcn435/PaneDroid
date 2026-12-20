using System;
using System.IO;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// Only display and video preferences are retained.
    /// </summary>
    internal sealed class TraySettings
    {
        private readonly string path;

        public TraySettings(string dataDirectory)
        {
            Directory.CreateDirectory(dataDirectory);
            path = Path.Combine(dataDirectory, "tray.ini");
            VideoMode = "1080p30";
            Load();
            Mode = "usb";
            Address = ConnectionPolicy.UsbAddress;
        }

        public string Address { get; set; }
        public string Display { get; set; }

        /// <summary>
        /// Transport the user picked last time: "usb" binds loopback for adb reverse, "lan" binds a
        /// real network address. Empty means the choice was never made.
        /// </summary>
        public string Mode { get; set; }
        public string VideoMode { get; set; }

        /// <summary>True when a previous run already picked an address and a display.</summary>
        public bool HasLastChoice
        {
            get { return !string.IsNullOrEmpty(Address) && !string.IsNullOrEmpty(Display); }
        }

        public void Save()
        {
            try
            {
                var lines = new[]
                {
                    "display=" + (Display ?? string.Empty),
                    "videoMode=" + VideoMode
                };
                File.WriteAllLines(path, lines);
            }
            catch (IOException)
            {
                // Losing the remembered choice must not stop streaming.
            }
            catch (UnauthorizedAccessException)
            {
            }
        }

        private void Load()
        {
            try
            {
                if (!File.Exists(path)) return;
                foreach (var line in File.ReadAllLines(path))
                {
                    var separator = line.IndexOf('=');
                    if (separator <= 0) continue;
                    var key = line.Substring(0, separator).Trim();
                    var value = line.Substring(separator + 1).Trim();
                    if (key == "display") Display = value;
                    else if (key == "videoMode" && (value == "1080p30" || value == "720p60" || value == "1080p60"))
                        VideoMode = value;
                }
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }
    }
}
