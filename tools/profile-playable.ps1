param([int]$Width=2560,[int]$Height=1440,[int]$Milliseconds=6000,[int]$Lights=1,[int]$SaveSlot=-1,[int]$GPULights=0,[switch]$Move,[int]$TextureFilter=0,[switch]$Gameplay,[switch]$Idle,[int]$WorldRenderer=0,[Alias('Name')][string]$ReportName='cpu-profile')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.Diagnostics; using System.Runtime.InteropServices; using System.Threading;
public static class DukeSampler {
 [DllImport("psapi.dll")] static extern bool EnumProcessModulesEx(IntPtr process,IntPtr[] modules,uint bytes,out uint needed,uint filter);
 [DllImport("psapi.dll",CharSet=CharSet.Unicode)] static extern uint GetModuleBaseName(IntPtr process,IntPtr module,System.Text.StringBuilder name,int size);
 public static long ModernBase(IntPtr process) {
  var modules=new IntPtr[1024];uint needed;
  if(!EnumProcessModulesEx(process,modules,(uint)(modules.Length*IntPtr.Size),out needed,3))throw new Exception("Cannot enumerate verification modules");
  for(int i=0;i<needed/IntPtr.Size;i++){var name=new System.Text.StringBuilder(260);GetModuleBaseName(process,modules[i],name,260);if(name.ToString().Equals("lighting-modern.dll",StringComparison.OrdinalIgnoreCase))return modules[i].ToInt64();}
  throw new Exception("Modern lighting module not loaded");
 }
 [DllImport("kernel32.dll")] static extern IntPtr OpenThread(uint access,bool inherit,uint id);
 [DllImport("kernel32.dll")] static extern uint SuspendThread(IntPtr thread);
 [DllImport("kernel32.dll")] static extern uint ResumeThread(IntPtr thread);
 [DllImport("kernel32.dll")] static extern bool Wow64GetThreadContext(IntPtr thread,byte[] context);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
 [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint period);
 [DllImport("winmm.dll")] static extern uint timeEndPeriod(uint period);
 public static Dictionary<uint,int> Sample(uint id,int milliseconds) {
  var samples=new Dictionary<uint,int>();var thread=OpenThread(0x000A,false,id);if(thread==IntPtr.Zero)throw new Exception("Cannot open verification thread");
  timeBeginPeriod(1);var watch=Stopwatch.StartNew();var context=new byte[716];
  try {while(watch.ElapsedMilliseconds<milliseconds){Thread.Sleep(1);if(SuspendThread(thread)==uint.MaxValue)break;
   try {Array.Clear(context,0,context.Length);Array.Copy(BitConverter.GetBytes(0x10001),context,4);
    if(!Wow64GetThreadContext(thread,context))throw new Exception("Cannot read verification context");
    uint address=BitConverter.ToUInt32(context,184);if(!samples.ContainsKey(address))samples[address]=0;samples[address]++;
   } finally {ResumeThread(thread);}
  }} finally {CloseHandle(thread);timeEndPeriod(1);}return samples;
 }
}
'@
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
$start.UseShellExecute=$false;$start.CreateNoWindow=$true
foreach($entry in @{
 TUINDUKE_VERIFY='lighting';TUINDUKE_TEST_SCENE='bookstore';TUINDUKE_TEST_FRAMES='2000';
 TUINDUKE_TEST_WIDTH=[string]$Width;TUINDUKE_TEST_HEIGHT=[string]$Height;
 TUINDUKE_TEST_LIGHTS=[string]$Lights;TUINDUKE_TEST_MONSTERS='0';TUINDUKE_TEST_COLOR='1';
 TUINDUKE_TEST_BLOOM='100';TUINDUKE_TEST_GPU='1';TUINDUKE_TEST_COMPACT_HUD='1';TUINDUKE_TEST_WEAPON='1'
}.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
if($SaveSlot -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_SAVE_SLOT']=[string]$SaveSlot}
$start.EnvironmentVariables['TUINDUKE_TEST_TEXTURE_FILTER']=[string]$TextureFilter
$start.EnvironmentVariables['TUINDUKE_TEST_GPU_LIGHTS']=[string]$GPULights
if($Move){$start.EnvironmentVariables['TUINDUKE_BENCH_MOVE']='1'}
if($Gameplay){$start.EnvironmentVariables['TUINDUKE_VERIFY']='gameplay'}
if($Idle){$start.EnvironmentVariables['TUINDUKE_BENCH_IDLE']='1'}
$start.EnvironmentVariables['TUINDUKE_TEST_GPU_WORLD']=[string]$WorldRenderer
if(Get-CimInstance Win32_Process -Filter "Name LIKE 'FortniteClient%'"){throw 'Fortnite is running; hold performance profiling until it is closed.'}
$process=[Diagnostics.Process]::Start($start)
try {
 for($readyWait=0;$readyWait -lt 100;$readyWait++){
  Start-Sleep -Milliseconds 200
  if((Get-Content (Join-Path $output 'engine.log') -Raw -ErrorAction SilentlyContinue) -match 'Colored lighting palette lookup ready'){break}
  if($process.HasExited){throw 'Verification process exited before profiling'}
 }
 $process.Refresh();$base=$process.MainModule.BaseAddress.ToInt64()
 $samples=[DukeSampler]::Sample($process.Threads[0].Id,$Milliseconds)
 $symbols=@(Get-Content (Join-Path $output 'TuinDukeEnhanced.map')|ForEach-Object {
  if($_ -match '^([0-9a-f]{8})[+* ]+\s+(\S+)'){
   $address=[Convert]::ToInt64($matches[1],16)
   if($address -ge 0x401000 -and $address -lt 0x48d000){[pscustomobject]@{Address=$address;Name=$matches[2]}}
  }
 }|Sort-Object Address)
 $modernBase=[DukeSampler]::ModernBase($process.Handle)
 $modernSymbols=@(Get-Content (Join-Path $output 'lighting-modern.map')|ForEach-Object {
  if($_ -match '^\s+0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{8})\s'){
   [pscustomobject]@{Address=[Convert]::ToInt64($matches[2],16)-0x10000000+$modernBase;Name=$matches[1]}
  }
 }|Sort-Object Address)
 $counts=@{};$total=0
 foreach($pair in $samples.GetEnumerator()){
  $address=[long]$pair.Key-$base+0x400000;$name='[system/driver]'
  if([long]$pair.Key -ge $modernBase -and [long]$pair.Key -lt ($modernBase+0x200000)){
   $lo=0;$hi=$modernSymbols.Count-1
   while($lo -le $hi){$mid=($lo+$hi)-shr 1;if($modernSymbols[$mid].Address -le [long]$pair.Key){$name=$modernSymbols[$mid].Name;$lo=$mid+1}else{$hi=$mid-1}}
  }
  if($address -ge 0x401000 -and $address -lt 0x48d000){
   $lo=0;$hi=$symbols.Count-1
   while($lo -le $hi){$mid=($lo+$hi)-shr 1;if($symbols[$mid].Address -le $address){$name=$symbols[$mid].Name;$lo=$mid+1}else{$hi=$mid-1}}
  }
  $counts[$name]+=$pair.Value;$total+=$pair.Value
 }
 $report=$counts.GetEnumerator()|Sort-Object Value -Descending|ForEach-Object {'{0,6:N2}% {1,6} {2}' -f (100*$_.Value/$total),$_.Value,$_.Key}
 $report|Set-Content (Join-Path $taskRoot "build/verification/$ReportName.txt");$report|Select-Object -First 22
}finally {
 if(!$process.HasExited){$process.Kill();$process.WaitForExit()}
}
