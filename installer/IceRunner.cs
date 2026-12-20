using System;
using System.Runtime.InteropServices;
using System.Collections.Generic;
public static class IceRunner {
    public delegate int Handler(IntPtr ctx,uint type,[MarshalAs(UnmanagedType.LPWStr)] string msg);
    [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern uint MsiOpenPackageEx(string path,uint options,out uint session);
    [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern uint MsiDoAction(uint session,string action);
    [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern IntPtr MsiSetExternalUI(Handler h,uint filter,IntPtr ctx);
    [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern uint MsiEnableLog(uint mode,string file,uint attributes);
    [DllImport("msi.dll")] static extern uint MsiSetInternalUI(uint level,IntPtr hwnd);
    [DllImport("msi.dll")] static extern uint MsiCloseHandle(uint h);
    public static List<string> Run(string path,string[] checks,string log) {
        var seen = new HashSet<string>(StringComparer.Ordinal);
        if (checks == null || checks.Length != 104) throw new ArgumentException("Expect exactly 104 actions");
        foreach (var name in checks) {
            if (String.IsNullOrWhiteSpace(name) || !System.Text.RegularExpressions.Regex.IsMatch(name, @"\AICE[0-9]{2,3}\z") || !seen.Add(name))
                throw new ArgumentException("Invalid or repeated action. No MSI session opened.");
        }
        var results=new List<string>();
        Handler handler=delegate(IntPtr ctx,uint type,string msg) {
            if ((type>>24)<=3 || (type>>24)==0x0e) results.Add(((type>>24).ToString())+" "+msg);
            return 1;
        };
        uint session=0;
        var oldUi=MsiSetInternalUI(2,IntPtr.Zero);
        MsiSetExternalUI(handler,0xffff,IntPtr.Zero);
        try {
            var err=MsiEnableLog(0x3fff,log,0);
            results.Add("Log="+err);
            err=MsiOpenPackageEx(path,0,out session);
            results.Add("Open="+err);
            if(err==0)foreach(var check in checks){
                results.Add(check+" rc="+MsiDoAction(session,check));
            }
        }finally{
            if(session!=0)MsiCloseHandle(session);
            MsiSetExternalUI(null,0,IntPtr.Zero);
            MsiEnableLog(0,null,0);
            MsiSetInternalUI(oldUi,IntPtr.Zero);
            GC.KeepAlive(handler);
        }
        return results;
    }
}


