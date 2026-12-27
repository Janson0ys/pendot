using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Windows.Forms;
using Microsoft.Win32;

static class StartDot {
    const string Title="SpeedyNote 圆点版";
    const string Version="2.0.0-alpha1";
    const string HostHash="1CD24E1E63006D24732B22AC9927BA78A3B41562BD6EA64A1A2A99774FD7D0AB";
    const string PluginHash="PIN_HASH";
    const string DownloadPage="https://github.com/alpha-liu-01/SpeedyNote/releases/tag/v2.0.0-alpha1";

    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    static string Hash(string path) {
        using(FileStream f=File.OpenRead(path)) using(var h=SHA256.Create())
            return BitConverter.ToString(h.ComputeHash(f)).Replace("-","");
    }

    // Settings live next to the launcher, or in the user's own folder when this one cannot take new files.
    static string DataFolder(string root) {
        var probe=Path.Combine(root,Guid.NewGuid().ToString("N")+".tmp");
        try {File.WriteAllText(probe,"");File.Delete(probe);return root;}
        catch(UnauthorizedAccessException) {} catch(IOException) {}
        var own=Directory.CreateDirectory(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"PenDot")).FullName;
        string here=Path.Combine(root,"preferences.ini"),there=Path.Combine(own,"preferences.ini");
        if(File.Exists(here)&&!File.Exists(there)) File.Copy(here,there);
        return own;
    }

    static string Installed(RegistryHive hive,RegistryView view) {
        try {
            using(var all=RegistryKey.OpenBaseKey(hive,view))
            using(var key=all.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\SpeedyNote_is1"))
                return key==null?null:key.GetValue("InstallLocation") as string;
        } catch(UnauthorizedAccessException) {} catch(IOException) {} catch(System.Security.SecurityException) {}
        return null;
    }

    static IEnumerable<string> Folders(string root) {
        yield return Path.Combine(root,@"..\v2.0.0-alpha1\{app}");
        foreach(var hive in new[]{RegistryHive.LocalMachine,RegistryHive.CurrentUser})
            foreach(var view in new[]{RegistryView.Registry32,RegistryView.Registry64}) yield return Installed(hive,view);
        foreach(var name in new[]{"ProgramFiles(x86)","ProgramW6432"}) {
            var folder=Environment.GetEnvironmentVariable(name);
            if(!string.IsNullOrEmpty(folder)) yield return Path.Combine(folder,"SpeedyNote");
        }
        yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),@"Programs\SpeedyNote");
    }

    static IEnumerable<string> Files(string root,string choice) {
        if(File.Exists(choice)) yield return File.ReadAllText(choice).Trim();
        foreach(var folder in Folders(root))
            if(!string.IsNullOrEmpty(folder)&&folder.IndexOfAny(Path.GetInvalidPathChars())<0) yield return Path.Combine(folder,"speedynote.exe");
    }

    // The SpeedyNote this plugin was made for, or null. "other" is one that was found but does not match.
    static string Find(string root,string choice,out string other) {
        other=null;
        foreach(var file in Files(root,choice)) {
            if(!File.Exists(file)) continue;
            try {
                var full=Path.GetFullPath(file);
                if(Hash(full)==HostHash) return full;
                if(other==null) other=full;
            } catch(UnauthorizedAccessException) {} catch(IOException) {}
        }
        return null;
    }

    static string Mismatch(string path) {
        var version=FileVersionInfo.GetVersionInfo(path).ProductVersion;
        return (version==Version ? "这个 SpeedyNote 也是 "+Version+"，但和圆点版要的那个文件不一样，用不了：\n"
                                 : "这个 SpeedyNote 是 "+(string.IsNullOrEmpty(version)?"别的版本":version)+"，圆点版只能配 "+Version+"：\n")
            +path+"\n\n下载页里选 amd64 的安装程序，装好再回来。";
    }

    static string Ask(string root,string choice,string other) {
        string found=null;
        using(var form=new Form()) {
            form.Text=Title;form.Font=SystemFonts.MessageBoxFont;form.StartPosition=FormStartPosition.CenterScreen;
            form.FormBorderStyle=FormBorderStyle.FixedDialog;form.MaximizeBox=form.MinimizeBox=false;
            form.AutoSize=true;form.AutoSizeMode=AutoSizeMode.GrowAndShrink;
            try {form.Icon=Icon.ExtractAssociatedIcon(Application.ExecutablePath);} catch(ArgumentException) {}   // a network folder has none
            int unit=form.Font.Height;
            var column=new FlowLayoutPanel{FlowDirection=FlowDirection.TopDown,AutoSize=true,WrapContents=false,Padding=new Padding(unit)};
            var text=new Label{AutoSize=true,MaximumSize=new Size(unit*26,0),Margin=new Padding(0,0,0,unit)};
            var row=new FlowLayoutPanel{AutoSize=true,WrapContents=false,Margin=Padding.Empty};
            Action<string> show=path=>text.Text=path==null
                ? "没找到 SpeedyNote "+Version+"。\n\n圆点版是给它加功能的插件，要先装好它。下载页里选 amd64 的安装程序，装好再回来。"
                : Mismatch(path);
            Action<string,Action> add=(label,run)=>{
                var button=new Button{Text=label,AutoSize=true,Padding=new Padding(unit/3,unit/6,unit/3,unit/6),Margin=new Padding(0,0,unit/2,0)};
                button.Click+=(s,e)=>run();row.Controls.Add(button);
            };
            show(other);
            add("去下载",()=>Process.Start(DownloadPage));
            add("装好了，再找一次",()=>{
                string wrong;found=Find(root,choice,out wrong);
                if(found!=null) form.Close(); else show(wrong);
            });
            add("自己选位置…",()=>{
                using(var pick=new OpenFileDialog{Title="选择 speedynote.exe",Filter="speedynote.exe|speedynote.exe"}) {
                    if(pick.ShowDialog(form)!=DialogResult.OK) return;
                    if(Hash(pick.FileName)!=HostHash) {show(pick.FileName);return;}
                    try {File.WriteAllText(choice,pick.FileName);} catch(UnauthorizedAccessException) {} catch(IOException) {}
                    found=pick.FileName;form.Close();
                }
            });
            column.Controls.Add(text);column.Controls.Add(row);form.Controls.Add(column);
            Application.Run(form);
        }
        return found;
    }

    static bool Running() {
        int session=Process.GetCurrentProcess().SessionId;
        foreach(var p in Process.GetProcessesByName("speedynote")) using(p) if(p.SessionId==session&&!p.HasExited) return true;
        return false;
    }
    static bool Closed() {
        while(Running())
            if(MessageBox.Show("SpeedyNote 已在运行。\n\n如果是用圆点入口打开的，点“取消”（Cancel），回到那个窗口写字就行。\n\n如果是原版，先保存笔记，完全退出 SpeedyNote（包括书架窗口），再点“重试”（Retry）。",
                               Title,MessageBoxButtons.RetryCancel,MessageBoxIcon.Information)!=DialogResult.Retry) return false;
        return true;
    }

    [STAThread]
    static int Main(string[] args) {
        SetProcessDPIAware();
        Application.EnableVisualStyles();
        try {
            var root=AppDomain.CurrentDomain.BaseDirectory;
            var plugins=Path.Combine(root,"plugins");
            var dll=Path.Combine(plugins,@"generic\snpendot.dll");
            if(!File.Exists(dll))
                throw new FileNotFoundException("旁边没有圆点版的 plugins 文件夹。请先把压缩包整个解压出来，再打开解压后的启动程序。");
            if(Hash(dll)!=PluginHash)
                throw new InvalidDataException("启动程序和插件不是同一版。请重新下载，把压缩包整个解压到一个新文件夹。");
            string arg="";
            if(args.Length>0) {
                string path=Path.GetFullPath(args[0]).TrimEnd('\\');
                if(args.Length!=1||!path.EndsWith(".snb",StringComparison.OrdinalIgnoreCase)
                     ||(!Directory.Exists(path)&&!File.Exists(path))||path.Contains("\""))
                    throw new ArgumentException("支持直接双击启动，或把一本 .snb 笔记拖到入口上。");
                arg="\""+path+"\"";
            }
            if(!Closed()) return 2;
            var data=DataFolder(root);
            var choice=Path.Combine(data,"speedynote-path.txt");
            string other;
            var exe=Find(root,choice,out other)??Ask(root,choice,other);
            if(exe==null) return 3;
            if(!Closed()) return 2;   // the installer may have opened the plain one meanwhile
            var si=new ProcessStartInfo(exe,arg);
            si.UseShellExecute=false;
            si.WorkingDirectory=Path.GetDirectoryName(exe);
            si.EnvironmentVariables["QT_PLUGIN_PATH"]=plugins;
            si.EnvironmentVariables["QT_QPA_GENERIC_PLUGINS"]="snpendot";
            si.EnvironmentVariables["SN_PENDOT_HOST"]=exe;
            si.EnvironmentVariables["SN_PENDOT_STATUS"]=Path.Combine(data,"last-canvas.txt");
            using(var proc=Process.Start(si)) {return proc==null?1:0;}
        } catch(Exception e) {
            MessageBox.Show(e.Message,Title,MessageBoxButtons.OK,MessageBoxIcon.Warning);
            return 1;
        }
    }
}
