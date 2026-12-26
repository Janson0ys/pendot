using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;
using System.Security.Cryptography;

static class StartDot {
    const string Title="SpeedyNote 2.0 · 圆点试用";
    static string Hash(string path) {
        using(FileStream f=File.OpenRead(path)) using(var h=SHA256.Create())
            return BitConverter.ToString(h.ComputeHash(f)).Replace("-","");
    }
    [STAThread]
    static int Main(string[] args) {
        try {
            var root=AppDomain.CurrentDomain.BaseDirectory;
            var exe=Path.GetFullPath(Path.Combine(root,@"..\v2.0.0-alpha1\{app}\speedynote.exe"));
            var plugins=Path.Combine(root,"plugins");
            var dll=Path.Combine(plugins,@"generic\snpendot.dll");
            if(!File.Exists(exe)||!File.Exists(dll))
                throw new FileNotFoundException("找不到配套的 SpeedyNote 或圆点组件。请将启动程序留在 PenDot 文件夹中。");
            if(Hash(exe)!="1CD24E1E63006D24732B22AC9927BA78A3B41562BD6EA64A1A2A99774FD7D0AB" ||
               Hash(dll)!="PIN_HASH")
                throw new InvalidDataException("程序或组件版本有变化。请先用原版启动，等待圆点组件适配。");
            string arg="";
            if(args.Length>0) {
                string path=Path.GetFullPath(args[0]).TrimEnd('\\');
                if(args.Length!=1||!path.EndsWith(".snb",StringComparison.OrdinalIgnoreCase)
                     ||(!Directory.Exists(path)&&!File.Exists(path))||path.Contains("\""))
                    throw new ArgumentException("支持直接双击启动，或把一本 .snb 笔记拖到入口上。");
                arg="\""+path+"\"";
            }
            foreach(var p in Process.GetProcessesByName("speedynote")) {
                using(p) {
                    if(p.SessionId==Process.GetCurrentProcess().SessionId && !p.HasExited) {
                        MessageBox.Show("SpeedyNote 已在运行。请先保存笔记，完全退出 SpeedyNote（包括书架窗口），再双击圆点入口。\n\n如果已用圆点入口打开，直接回到当前窗口写字即可。",Title,MessageBoxButtons.OK,MessageBoxIcon.Information);
                        return 2;
                    }
                }
            }
            var si=new ProcessStartInfo(exe,arg);
            si.UseShellExecute=false;
            si.WorkingDirectory=Path.GetDirectoryName(exe);
            si.EnvironmentVariables["QT_PLUGIN_PATH"]=plugins;
            si.EnvironmentVariables["QT_QPA_GENERIC_PLUGINS"]="snpendot";
            si.EnvironmentVariables["SN_PENDOT_HOST"]=exe;
            si.EnvironmentVariables["SN_PENDOT_STATUS"]=Path.Combine(root,"last-canvas.txt");
            using(var proc=Process.Start(si)) {return proc==null?1:0;}
        } catch(Exception e) {
            MessageBox.Show(e.Message,Title,MessageBoxButtons.OK,MessageBoxIcon.Warning);
            return 1;
        }
    }
}
