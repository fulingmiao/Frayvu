# Read-only Windows Installer session. Verifies properties, component planning
# and launch conditions. No installation, registration or UI actions.
param([Parameter(Mandatory=$true)][string]$Package)
$ErrorActionPreference='Stop'
if (-not ('InspectQfMsi' -as [type])) {
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class InspectQfMsi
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
 public static void Run(string file,string desktop) {
   uint h;
   int prev = MsiSetInternalUI(2,IntPtr.Zero);
   Verify(MsiOpenPackageEx(file,1,out h),"restricted open");
   try{
     Console.Write("Desktop = '"+desktop+"'" +"  ");
     if (!String.IsNullOrEmpty(Read(h,"DESKTOPLINK")))throw new Exception("Shortcut should be opt-in");
     foreach(var op in new[]{"FindRelatedProducts","AppSearch","LaunchConditions","CostInitialize","FileCost","CostFinalize","SetARPINSTALLLOCATION" }){
       if(op=="CostFinalize") {
           if(String.IsNullOrEmpty(Read(h,"LocalAppDataFolder")))throw new Exception("Local AppData missing");
           Verify(MsiSetProperty(h,"DESKTOPLINK",desktop),"set");
       }
       Verify(MsiDoAction(h,op),op);
     }
     Console.Write(" OS "+Read(h,"OSBUILD")+" x64 "+Read(h,"VersionNT64")+"  v"+Read(h,"ProductVersion")+" ");
     if(!Read(h,"INSTALLFOLDER").EndsWith(@"\QingFrame\") || Read(h,"INSTALLFOLDER")!=Read(h,"ARPINSTALLLOCATION"))throw new Exception("Unexpected path");
     if(!String.IsNullOrEmpty(Read(h,"ALLUSERS")))throw new Exception("User scope expected");
     foreach(var key in new[]{"App","StartEntry","DeskEntry"}) {
       int init,action;Verify(MsiGetComponentState(h,key,out init,out action),key);
       bool selected=key!="DeskEntry"||desktop=="1";
       if ((action==3)!=selected)throw new Exception("Unexpected installation state for "+key);
       Console.Write(key+" = "+action+"  ");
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
}
$path=(Resolve-Path -LiteralPath $Package).Path
foreach($desktop in @('1','','0')) { [InspectQfMsi]::Run($path,$desktop) }
$installer=New-Object -ComObject WindowsInstaller.Installer
$database=$installer.OpenDatabase($path,0)
$rows=$database.OpenView("SELECT * FROM InstallUISequence ORDER BY Sequence")
$rows.Execute()
$sequence=@{}
while($row=$rows.Fetch()){ $sequence[$row.StringData(1)]=$row.IntegerData(3) }
$rows.Close()
if(!$sequence.QFStart -or $sequence.QFStart -ge $sequence.CostFinalize -or
   $sequence.QFStart -le $sequence.LaunchConditions){throw 'Incorrect desktop choice sequence'}
$files=$database.OpenView("SELECT File FROM File")
$files.Execute()
$names=@()
while($row=$files.Fetch()){ $names+=$row.StringData(1) }
$files.Close()
if($names.Count -ne 1 -or $names[0] -ne 'Recorder') {throw 'Unexpected package payload'}
Write-Host 'Passed restricted MSI checks.'
