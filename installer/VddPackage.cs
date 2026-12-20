using System;
using System.IO;
using System.Linq;
using System.Security.Cryptography;

internal static class VddPackage
{
    public const string Version = "26.12.3";
    private static readonly string[] Extensions = { "inf", "cat", "dll" };
    private static readonly string[] Digests = {
        "2CB2BBF71A3174BC37E5E12BE245EB8B767B6B3AAC0AB2B36DA55CCC61F943B9",
        "EE3501E3120210E16CF198B57CAC55B23F4AD41A58F597199D99C47D6A5F5AC8",
        "B0E39E6EA01171F1DCA7B047D09100400F40883CE6A4FE1B37EB80AC095D7828"
    };

    public static bool Matches(string folder)
    {
        try {
            using (var sha = SHA256.Create()) {
                for (int i = 0; i < Extensions.Length; ++i) {
                    var path = Path.Combine(folder, "MttVDD." + Extensions[i]);
                    using (var input = File.OpenRead(path)) {
                        var hash = BitConverter.ToString(sha.ComputeHash(input)).Replace("-", "");
                        if (hash != Digests[i]) return false;
                    }
                }
            }
            return true;
        } catch (IOException) { return false; }
          catch (UnauthorizedAccessException) { return false; }
    }

    public static string[] Packages()
    {
        var store = Path.Combine(Environment.SystemDirectory, "DriverStore", "FileRepository");
        try { return Directory.GetDirectories(store, "mttvdd.inf_amd64_*"); }
        catch (IOException) { return null; }
        catch (UnauthorizedAccessException) { return null; }
    }

    public static bool Installed()
    {
        var packages = Packages();
        return packages != null && packages.Length == 1 && Matches(packages[0]);
    }
}
