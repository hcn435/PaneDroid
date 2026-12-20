using System;
using System.Diagnostics;
using System.IO;
using System.Text;

namespace ExtDisplay.Tray
{
    /// <summary>
    /// Registers the tray for login start.
    ///
    /// The tray needs an elevated token to create the indirect display device, and a Run-key entry
    /// would launch it unelevated and fail with access denied. A per-user scheduled task with
    /// "run with highest privileges" is the supported way to start elevated at logon without a UAC
    /// prompt, so login start is implemented through schtasks instead of the registry.
    /// </summary>
    internal static class LoginStart
    {
        private const string TaskName = "PaneDroid Preview Tray";

        public static bool IsEnabled()
        {
            var result = Run("schtasks", "/query /tn \"" + TaskName + "\"");
            return result.ExitCode == 0;
        }

        /// <summary>Enables or disables login start. Requires an elevated process to register.</summary>
        public static bool SetEnabled(bool enabled)
        {
            if (!enabled)
            {
                // Removing a missing task is not an error for the caller.
                Run("schtasks", "/delete /tn \"" + TaskName + "\" /f");
                return !IsEnabled();
            }

            var executable = System.Windows.Forms.Application.ExecutablePath;
            if (!File.Exists(executable)) return false;
            // /RL HIGHEST requests the elevated token; /SC ONLOGON starts it per user logon.
            var arguments = string.Format(
                "/create /tn \"{0}\" /tr \"\\\"{1}\\\"\" /sc onlogon /rl highest /f",
                TaskName, executable);
            var created = Run("schtasks", arguments);
            return created.ExitCode == 0 && IsEnabled();
        }

        private static Result Run(string file, string arguments)
        {
            var info = new ProcessStartInfo(file, arguments)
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
                    if (process == null) return new Result { ExitCode = -1, Output = "could not start schtasks" };
                    var output = new StringBuilder();
                    output.Append(process.StandardOutput.ReadToEnd());
                    output.Append(process.StandardError.ReadToEnd());
                    process.WaitForExit(15000);
                    return new Result { ExitCode = process.ExitCode, Output = output.ToString() };
                }
            }
            catch (Exception failure)
            {
                return new Result { ExitCode = -1, Output = failure.Message };
            }
        }

        private struct Result
        {
            public int ExitCode;
            public string Output;
        }
    }
}

