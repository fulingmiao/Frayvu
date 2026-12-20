param([string]$Package="work\live\FrayvuLive-test.msi")
$ErrorActionPreference='Stop'
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class InspectLiveMsi
{
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiOpenPackageEx(string path,int mode,out uint handle);
 [DllImport("msi.dll")] static extern int MsiSetInternalUI(int mode,IntPtr window);
 [DllImport("msi.dll")] static extern int MsiCloseHandle(uint handle);
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiDoAction(uint h,string action);
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiEvaluateCondition(uint h,string condition);
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiGetProperty(uint h,string name,StringBuilder s,ref uint length);
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiSetProperty(uint h,string name,string value);
 [DllImport("msi.dll",CharSet=CharSet.Unicode)] static extern int MsiGetComponentState(uint h,string name,out int installed,out int action);
 static void Verify(int result,string op){if(result!=0)throw new Exception(op+" failed "+result);}
 static string Read(uint h,string name){
    uint size=4096;
    var s=new StringBuilder((int)size);
    Verify(MsiGetProperty(h,name,s,ref size),name);
    return s.ToString();
 }
 public static void Run(string file,string desktop,bool late) {
   uint h;
   int prev = MsiSetInternalUI(2,IntPtr.Zero);
   Verify(MsiOpenPackageEx(file,1,out h),"restricted open");
   try{
     Console.Write("Desktop = '"+desktop+"'"+(late?" after cost":" before cost")+"  ");
     foreach(var op in new[]{"FindRelatedProducts","AppSearch","LaunchConditions","CostInitialize","FileCost","CostFinalize","SetARPINSTALLLOCATION" }){
       if(!late && op=="CostInitialize")Verify(MsiSetProperty(h,"DESKTOPLINK",desktop),"set");
       if(op=="CostFinalize")Console.Write(" [LocalAppDataFolder set="+(!String.IsNullOrEmpty(Read(h,"LocalAppDataFolder")))+"] ");
       Verify(MsiDoAction(h,op),op);
     }
     if(late)Verify(MsiSetProperty(h,"DESKTOPLINK",desktop),"set");
     Console.Write(" OS "+Read(h,"OSBUILD")+" x64 "+Read(h,"VersionNT64")+"  v"+Read(h,"ProductVersion")+" ");
     Console.Write(Read(h,"INSTALLFOLDER").EndsWith(@"\Frayvu Live\")&&Read(h,"INSTALLFOLDER")==Read(h,"ARPINSTALLLOCATION")?"folder ok  ":"bad folder  ");
     if(!String.IsNullOrEmpty(Read(h,"ALLUSERS")))throw new Exception("User scope expected");
     foreach(var key in new[]{"App","StartEntry","DeskEntry"}) {
       int init,action;Verify(MsiGetComponentState(h,key,out init,out action),key);
       Console.Write(key+" = "+action+"  ");
       if((key!="DeskEntry" || (!late && desktop=="1")) != (action==3))throw new Exception("shortcut state");
     }
     Console.WriteLine();
     foreach(var v in new[]{"19040","19041","22621","26100","9999",""}) {
       Verify(MsiSetProperty(h,"OSBUILD",v),"mock build");
       var test=MsiEvaluateCondition(h,"VersionNT64 AND (19041 <= OSBUILD)");
       int n;if(!int.TryParse(v,out n))n=0;
       if(test!=(n>=19041?1:0))throw new Exception("Build test failed for "+v+" "+test);
     }
   } finally {MsiCloseHandle(h);MsiSetInternalUI(prev,IntPtr.Zero);}
 }
}
"@
$path=(Resolve-Path -LiteralPath $Package).Path
foreach($desktop in @('1','','0')) { [InspectLiveMsi]::Run($path,$desktop,$false) }
[InspectLiveMsi]::Run($path,'',$true)
