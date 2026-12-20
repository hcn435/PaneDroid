using System;
using System.IO;
using ExtDisplay.Tray;

internal static class PolicyTests
{
    private static int count;
    static void Check(bool pass, string name)
    {
        if (!pass) throw new Exception(name);
        count++;
    }

    static void Main(string[] args)
    {
        int prompts=0, guides=0;
        bool decision=false;
        Func<bool> allow=delegate { prompts++; return decision; };
        Action guide=delegate { guides++; };
        var folder=args[0];
        Directory.CreateDirectory(folder);
        var config=Path.Combine(folder,"tray.ini");
        File.WriteAllText(config,"mode=lan\naddress=192.0.2.7\nvideoMode=720p60\ndisplay=screen2\n");
        var saved=new TraySettings(folder);
        Check(saved.Mode=="usb" && saved.Address=="127.0.0.1", "Stale LAN preference");
        Check(saved.Display=="screen2" && saved.VideoMode=="720p60", "Video preferences lost");
        saved.Mode="lan"; saved.Address="192.0.2.7"; saved.Save();
        Check(!File.ReadAllText(config).Contains("192.0.2.7") && !File.ReadAllText(config).Contains("mode=lan"), "Saved network details");
        Check(ConnectionPolicy.InitialMode(new string[0])=="usb", "Direct start");
        Check(ConnectionPolicy.InitialMode(new[]{"--mode","lan","--autostart"})=="usb", "Autostart");
        Check(ConnectionPolicy.InitialMode(new[]{"--mode"})=="usb", "Missing mode");
        Check(ConnectionPolicy.InitialMode(new[]{"--mode","unknown"})=="usb", "Invalid mode");
        Check(ConnectionPolicy.InitialMode(new[]{"--mode","lan"})=="lan", "Explicit Wi-Fi selection");
        Check(!ConnectionPolicy.Allow("usb","127.0.0.1",()=>false,guide,allow) && guides==1 && prompts==0, "Missing ADB");
        Check(ConnectionPolicy.Allow("usb","127.0.0.1",()=>true,guide,allow) && guides==1 && prompts==0, "USB");
        Check(!ConnectionPolicy.Allow("usb","192.0.2.7",()=>true,guide,allow), "Invalid USB address");
        Check(!ConnectionPolicy.Allow("lan","0.0.0.0",()=>true,guide,allow), "Wildcard bind");
        Check(!ConnectionPolicy.Allow("lan","127.0.0.1",()=>true,guide,allow), "Loopback LAN");
        Check(!ConnectionPolicy.Allow("lan","192.0.2.7",()=>true,guide,allow) && prompts==1, "Cancel");
        decision=true;
        Check(ConnectionPolicy.Allow("lan","192.0.2.7",()=>false,guide,allow) && prompts==2, "Approve without ADB");
        decision=false;
        Check(!ConnectionPolicy.Allow("lan","192.0.2.7",()=>true,guide,allow) && prompts==3, "No saved consent");
        Check(!ConnectionPolicy.Allow("lan","192.0.2.8",()=>true,guide,allow) && prompts==4, "Address change");
        Console.WriteLine("PASS connection policy: " + count + " checks");
    }
}
