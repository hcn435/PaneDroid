using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;

namespace ExtDisplay.Tray
{
    /// <summary>Creates and loads the local TLS server certificate used by the streaming service.</summary>
    internal sealed class ServerCertificate
    {
        private ServerCertificate(string path, string password, string fingerprint)
        {
            Path = path;
            Password = password;
            Fingerprint = fingerprint;
        }

        public string Path { get; private set; }
        public string Password { get; private set; }
        public string Fingerprint { get; private set; }

        /// <summary>
        /// Reuses the stored certificate or creates one with OpenSSL, which the build already requires.
        /// </summary>
        public static ServerCertificate Ensure(string directory)
        {
            Directory.CreateDirectory(directory);
            var pfxPath = System.IO.Path.Combine(directory, "server.pfx");
            var passwordPath = System.IO.Path.Combine(directory, "server.pwd");
            if (File.Exists(pfxPath) && File.Exists(passwordPath))
            {
                var stored = File.ReadAllText(passwordPath).Trim();
                return new ServerCertificate(pfxPath, stored, ReadFingerprint(pfxPath, stored));
            }

            var password = Guid.NewGuid().ToString("N");
            var keyPath = System.IO.Path.Combine(directory, "server-key.pem");
            var certPath = System.IO.Path.Combine(directory, "server-cert.pem");
            RunOpenSsl(new[]
            {
                "req", "-x509", "-newkey", "rsa:2048", "-noenc", "-sha256", "-days", "730",
                "-subj", "/CN=ExtDisplayLocal",
                "-addext", "extendedKeyUsage=serverAuth",
                "-keyout", QuoteIfNeeded(keyPath), "-out", QuoteIfNeeded(certPath)
            });
            RunOpenSsl(new[]
            {
                "pkcs12", "-export", "-inkey", QuoteIfNeeded(keyPath), "-in", QuoteIfNeeded(certPath),
                "-out", QuoteIfNeeded(pfxPath),
                "-passout", "pass:" + password,
                "-keypbe", "PBE-SHA1-3DES", "-certpbe", "PBE-SHA1-3DES", "-macalg", "sha1"
            });
            File.Delete(keyPath);
            File.Delete(certPath);
            File.WriteAllText(passwordPath, password);
            return new ServerCertificate(pfxPath, password, ReadFingerprint(pfxPath, password));
        }

        private static string QuoteIfNeeded(string value)
        {
            return value.IndexOf(' ') >= 0 ? "\"" + value + "\"" : value;
        }

        private static void RunOpenSsl(string[] arguments)
        {
            var tools = new[]
            {
                System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                    "Git", "mingw64", "bin", "openssl.exe"),
                System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                    "Git", "usr", "bin", "openssl.exe")
            };
            string executable = null;
            foreach (var candidate in tools)
            {
                if (File.Exists(candidate)) { executable = candidate; break; }
            }
            if (executable == null) throw new FileNotFoundException("openssl.exe was not found");
            var info = new ProcessStartInfo(executable)
            {
                UseShellExecute = false,
                RedirectStandardError = true,
                RedirectStandardOutput = true,
                CreateNoWindow = true
            };
            info.Arguments = string.Join(" ", arguments);
            using (var process = Process.Start(info))
            {
                if (process == null) throw new InvalidOperationException("Could not start openssl");
                var error = process.StandardError.ReadToEnd();
                process.StandardOutput.ReadToEnd();
                process.WaitForExit(30000);
                if (process.ExitCode != 0)
                {
                    throw new InvalidOperationException("openssl failed: " + error.Trim());
                }
            }
        }

        private static string ReadFingerprint(string pfxPath, string password)
        {
            using (var certificate = new X509Certificate2(pfxPath, password,
                X509KeyStorageFlags.Exportable | X509KeyStorageFlags.UserKeySet))
            using (var sha = SHA256.Create())
            {
                var hash = sha.ComputeHash(certificate.RawData);
                var builder = new System.Text.StringBuilder(hash.Length * 2);
                foreach (var value in hash) builder.Append(value.ToString("x2"));
                return builder.ToString();
            }
        }
    }
}
