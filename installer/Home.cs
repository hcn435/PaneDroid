using System;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Windows.Forms;
using System.Drawing;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using Microsoft.Win32;
using System.Reflection;
using System.Text;
using System.Security.Cryptography.X509Certificates;
using System.Threading.Tasks;

[assembly: AssemblyTitle("PaneDroid")]
[assembly: AssemblyVersion("0.1.4.0")]
class Home : Form {
    static string root = AppDomain.CurrentDomain.BaseDirectory;
    static string[] files = {"ExtDisplayTray.exe","ExtDisplayPhase0Device.exe","extdisplay-server.exe","capture_wgc.exe"};
    static string product = "{FF835109-E1A7-4BE2-AA6B-CCEFFB66C443}";
    static string PathOf(string name){return Path.Combine(root,name);}
    const string Preferences = @"HKEY_CURRENT_USER\Software\PaneDroid\Settings";
    static bool vdd = true;
    ComboBox choice;
    Button install;
    static string LegacyCatalog(){
        var store=Path.Combine(Environment.SystemDirectory,"DriverStore","FileRepository");
        try {
            var candidates=Directory.EnumerateDirectories(store,"extdisplayphase0.inf_amd64_*")
                .Where(d=>new[]{"inf","dll","cat"}.All(ext=>File.Exists(Path.Combine(d,"ExtDisplayPhase0."+ext)))).ToArray();
            if(candidates.Length==0)return "未发现完整驱动包";
            if(candidates.Length>1)return "多个驱动包，需实测";
            var path=Path.Combine(candidates[0],"ExtDisplayPhase0.cat");
            using(var cert=X509Certificate.CreateFromSignedFile(path)){
                return cert.Subject.IndexOf("Phase 0 Test",StringComparison.OrdinalIgnoreCase)>=0?"测试证书":"已读取签名者，需实测";
            }
        }catch(Exception){return "目录签名无法读取";}
    }
    static bool LegacyReady(){var c=LegacyCatalog(); return c!="未发现完整驱动包" && c!="目录签名无法读取";}
    static string Catalog(){
        if(!vdd)return LegacyCatalog();
        var packages=VddPackage.Packages();
        if(packages==null)return "无法读取驱动库";
        if(packages.Length==0)return "VDD 尚未安装";
        if(packages.Length!=1||!VddPackage.Matches(packages[0]))return "VDD 版本不匹配";
        return "VDD "+VddPackage.Version;
    }
    static bool Driver(){return vdd?VddPackage.Installed():LegacyReady();}
    static string DriverArg(){return vdd?" --vdd":"";}
    static bool DefaultVdd(){
        var saved=Registry.GetValue(Preferences,"DisplayDriver","") as string;
        if(saved=="legacy" && LegacyReady()) return false;
        return VddPackage.Installed() || !LegacyReady();
    }
    async void InstallVdd(){
        if(Busy()){MessageBox.Show("请先退出正在运行的扩展屏。");return;}
        if(!VddPackage.Matches(root)){MessageBox.Show("内置驱动包不完整或校验失败。请重新安装拓屏。");return;}
        var packages=VddPackage.Packages();
        if(packages==null || packages.Length>0){
            MessageBox.Show(VddPackage.Installed()?"驱动包已就绪，请点「驱动实测」。":"无法确认驱动库状态，或已有其他版本的 MttVDD。为保护其他软件，拓屏不会替换它。可切换至原有驱动。");
            RefreshState();return;
        }
        if(MessageBox.Show("将通过 Windows PnPUtil 把 Virtual Display Driver 26.12.3 加入系统驱动库。需要管理员权限。驱动可能由其他软件共用，卸载拓屏时会保留。\n\n不会添加根证书，也不会关闭签名检查。继续吗？","添加可选驱动",MessageBoxButtons.YesNo,MessageBoxIcon.Question,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
        Enabled=false;
        try{
            var info=new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,"pnputil.exe"),"/add-driver \""+PathOf("MttVDD.inf")+"\""){
                UseShellExecute=true,Verb="runas",WorkingDirectory=Environment.SystemDirectory
            };
            using(var p=Process.Start(info)){
                await Task.Run(()=>p.WaitForExit());
                if(p.ExitCode==3010)MessageBox.Show("Windows 要求重启后完成驱动配置。");
                else if(p.ExitCode!=0||!VddPackage.Installed())MessageBox.Show("Windows 未确认驱动已就绪。返回码 "+p.ExitCode+"。请检查系统驱动安装记录，不要关闭签名检查。");
                else MessageBox.Show("已添加 VDD。点击「驱动实测」确认副屏能启动。");
            }
        } catch(Exception e){MessageBox.Show(e.Message,"未完成驱动安装");}
        finally{Enabled=true; RefreshState();}
    }
    static bool Active(){
        using(var p=Process.Start(new ProcessStartInfo(PathOf(files[3]),"--list"){
            UseShellExecute=false,RedirectStandardOutput=true,CreateNoWindow=true})){
            if(!p.WaitForExit(4000)){p.Kill();return false;}
            return p.ExitCode==0 && p.StandardOutput.ReadToEnd().Split('\n').Count(l=>l.Contains(" primary=0 ")&&l.TrimEnd().EndsWith(" pane=1"))==1;
        }
    }
    async void Diagnose(){
        RefreshState();
        if(!OS()||!Complete()||Busy()||!Driver()){MessageBox.Show(status.Text,"暂时无法实测");return;}
        if(MessageBox.Show("将临时创建副屏约 15 秒，桌面布局可能短暂改变。不会开启网络串流或安装驱动。继续吗？","驱动实测",MessageBoxButtons.OKCancel)!=DialogResult.OK)return;
        Enabled=false;
        try {
            using(var p=Process.Start(new ProcessStartInfo(PathOf(files[1]),"--diagnose"+DriverArg()){
                UseShellExecute=true,Verb="runas",WindowStyle=ProcessWindowStyle.Hidden,WorkingDirectory=root})){
                bool found=false;
                for(int i=0;i<30&&!p.HasExited;i++){
                    await Task.Delay(500);
                    if(!found && !p.HasExited) found=await Task.Run(()=>Active());
                    status.Text=found?"已识别专用副屏，等待自动释放…":"正在检测专用虚拟屏…";
                }
                bool done=await Task.Run(()=>p.WaitForExit(12000));
                status.Text=!done?"测试进程超时，请检查设备状态。":found && p.ExitCode==0?"通过：专用虚拟屏已启动，测试进程已退出。":"未找到专用副屏。请检查驱动状态及 Windows 扩展模式。";
            }
        }catch(Exception ex){status.Text="未完成实测："+ex.Message;}
        finally {Enabled=true;}
    }
    static bool Adb(){return ConnectionPolicy.LocateAdb()!=null;}
    static bool Network(){
        return NetworkInterface.GetAllNetworkInterfaces().Any(n=>n.OperationalStatus==OperationalStatus.Up && n.NetworkInterfaceType!=NetworkInterfaceType.Loopback && n.GetIPProperties().UnicastAddresses.Any(u=>u.Address.AddressFamily==AddressFamily.InterNetwork && !u.Address.ToString().StartsWith("169.254.")));
    }
    static bool Busy(){return files.Take(3).Any(f=>Process.GetProcessesByName(Path.GetFileNameWithoutExtension(f)).Length>0);}
    static bool OS(){return Environment.Is64BitOperatingSystem && Environment.GetEnvironmentVariable("PROCESSOR_ARCHITECTURE")=="AMD64" && int.Parse((string)Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion","CurrentBuildNumber","0"))>=22000;}
    static bool Complete(){return files.All(f=>File.Exists(PathOf(f)));}
    static string Check(bool driver,bool busy,bool complete){
        return !OS()?"需要 Windows 11 x64。":!complete?"程序文件缺失，请重新安装。":!driver?"未检测到匹配的驱动包，副屏暂不可用。":busy?"检测到扩展屏进程。请从原托盘退出后重新检测。":"检测到驱动包。请先点「驱动实测」验证专用副屏。";
    }
    static string Report(){return "VDD="+VddPackage.Installed()+" Legacy="+LegacyReady()+" CAT="+Catalog()+"  Active="+(Complete()&&Active())+"  "+Check(Driver(),Busy(),Complete())+"\r\nOS="+OS()+"  Files="+Complete()+"  DriverPackage="+Driver()+"  ADB="+Adb()+"  IPv4="+Network()+"  Busy="+Busy();}
    Label Note(string s,int y,int height,float size,bool bold){
        var t=new Label{Text=s,Font=new Font("Microsoft YaHei UI",size,bold?FontStyle.Bold:FontStyle.Regular),ForeColor=Color.FromArgb(27,48,80),BackColor=Color.Transparent};
        t.SetBounds(28,y,570,height); Controls.Add(t); return t;
    }
    Button ActionButton(string s,int x,int y,int w,EventHandler click){
        var b=new Button{Text=s,FlatStyle=FlatStyle.Flat,BackColor=Color.FromArgb(33,88,192),ForeColor=Color.White,Cursor=Cursors.Hand};
        b.FlatAppearance.BorderSize=0;b.SetBounds(x,y,w,42);b.Click+=click;Controls.Add(b);return b;
    }
    Label status,details;
    void RefreshState(){
        var ok=Driver();var busy=Busy();var complete=Complete();
        install.Enabled=vdd&&!ok&&OS()&&!busy;
        install.Text=vdd&&ok?"驱动已添加":vdd?"添加 VDD 驱动":"使用原驱动";
        status.Text=Catalog()+" · "+Check(ok,busy,complete);
        if(vdd&&!ok&&complete&&OS()&&!busy)
            status.Text=Catalog()+" · 副屏暂不可用。点「添加 VDD 驱动」查看下一步。";
        status.ForeColor=Catalog()!="测试证书"&&ok&&!busy&&complete&&OS()?Color.Teal:Color.FromArgb(153,70,10);
        details.Text="系统 "+(OS()?"符合":"不支持")+"    文件 "+(complete?"齐全":"缺失")+"    驱动包 "+(ok?"已发现":"未发现")+"    ADB "+(Adb()?"已找到":"未找到")+"    IPv4 "+(Network()?"可用":"未找到");
    }
    void StartMode(bool usb){
        RefreshState();
        if(usb&&!Adb()){ConnectionPolicy.ShowAdbGuide();return;}
        if(!OS()||!Driver()||!Complete()||Busy()){MessageBox.Show(status.Text,"拓屏");return;}
        if(!usb&&!Network()){MessageBox.Show("请先连接可信的本地网络。");return;}
        try { Process.Start(new ProcessStartInfo(PathOf(files[0]),(usb?"--mode usb":"--mode lan")+DriverArg()){WorkingDirectory=root,UseShellExecute=true,Verb="runas"});Close(); }
        catch(Exception e){MessageBox.Show(e.Message,"未启动");}
    }
    Home(){
        Font=new Font("Microsoft YaHei UI",10); Text="PaneDroid  拓屏    |    开发者预览版";
        Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        StartPosition=FormStartPosition.CenterScreen;FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;
        BackColor=Color.FromArgb(245,248,255);ClientSize=new Size(624,526);
        Note("PaneDroid   拓屏",17,44,20,true);
        Note("显示驱动",75,28,11,true).Width=100;
        choice=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList};
        choice.Items.AddRange(new object[]{"Virtual Display Driver  26.12.3","ExtDisplayPhase0  ·  原有测试驱动"});
        choice.SetBounds(132,73,458,32);
        choice.SelectedIndex=vdd?0:1;
        Controls.Add(choice);
        choice.SelectedIndexChanged+=delegate{
            vdd=choice.SelectedIndex==0;
            try{Registry.SetValue(Preferences,"DisplayDriver",vdd?"vdd":"legacy");}
            catch(UnauthorizedAccessException){MessageBox.Show("此次选择仅在当前窗口生效。");}
            RefreshState();
        };
        Note("环境检测",135,26,11,true);
        details=Note("",170,30,9,false);status=Note("",203,42,10,true);
        ActionButton("重新检测",28,248,130,delegate{RefreshState();});
        install=ActionButton("添加 VDD 驱动",171,248,174,delegate{InstallVdd();});
        ActionButton("驱动实测",358,248,110,delegate{Diagnose();});
        ActionButton("卸载拓屏",480,248,112,delegate{
            if(MessageBox.Show("将卸载此预览版。请先退出新版托盘。保留原版、已有驱动及用户配置。","卸载拓屏",MessageBoxButtons.OKCancel)!=DialogResult.OK)return;
            Process.Start(Path.Combine(Environment.SystemDirectory,"msiexec.exe"),"/x "+product); Close();
        });
        Note("选择连接方式",319,34,13,true);
        AcceptButton=ActionButton("USB 数据线（默认）",28,363,273,delegate{StartMode(true);});
        ActionButton("Wi-Fi 局域网",319,363,273,delegate{StartMode(false);});
        var a=Note("需数据线和 USB 调试授权。\n缺少 ADB 时点击上方查看教程。",419,56,10,false);a.Width=280;
        var b=Note("画面明文传输，无需配对。\n每次启用前需确认风险。",419,56,10,false);b.Left=319;b.Width=278;b.ForeColor=Color.SaddleBrown;
        Note("手机端请手动安装 APK，打开拓屏并选择与电脑相同的模式。",481,30,9,false);
        RefreshState();
    }
    [STAThread] static int Main(string[] args){
        Application.EnableVisualStyles();
        try{

            vdd=DefaultVdd();
            if(args.Contains("--check-package"))return VddPackage.Matches(root)?0:1;
            if(args.Length==2&&args[0]=="--report"){File.WriteAllText(args[1],Report(),Encoding.UTF8);return 0;}
            if(args.Contains("--verify"))return Check(false,false,true).Contains("暂不可用") && Check(true,true,true).Contains("原托盘") && Check(true,false,false).Contains("缺失")?0:1;
            if(args.Length==2&&args[0]=="--render"){using(var h=new Home()){h.StartPosition=FormStartPosition.Manual;h.Location=new Point(-25000,-25000);h.ShowInTaskbar=false;h.Show();h.Refresh();using(var img=new Bitmap(h.Width,h.Height)){h.DrawToBitmap(img,new Rectangle(0,0,h.Width,h.Height));img.Save(args[1],System.Drawing.Imaging.ImageFormat.Png);}}return 0;}
            Application.Run(new Home());

            return 0;
        }catch(Exception e){if(args.Length==0)MessageBox.Show(e.Message,"PaneDroid");else Console.Error.WriteLine(e);return 1;}
    }
}
