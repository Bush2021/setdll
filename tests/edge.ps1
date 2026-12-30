# Adds Chrome++ Next to a copy of Edge, opens a page in it and removes it again.
param(
  # The folder of setdll.exe.
  [Parameter(Mandatory)][string]$Setdll,
  # Chrome++ Next for this computer's architecture.
  [Parameter(Mandatory)][string]$ChromePlus,
  [string]$Edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application"
)
$ErrorActionPreference = 'Stop'

# Edge can take a minute to start on a CI runner.
function WaitFor([string]$What, [scriptblock]$Condition) {
  $deadline = (Get-Date).AddSeconds(90)
  while (-not ($result = & $Condition)) {
    if ((Get-Date) -gt $deadline) { throw "Waited too long for $What." }
    Start-Sleep -Milliseconds 300
  }
  $result
}

function RunSetdll([string]$Option) {
  $run = Start-Process (Join-Path $app setdll.exe) $Option, 'msedge.exe' -WorkingDirectory $app -Wait -PassThru
  if ($run.ExitCode) { throw "setdll $Option failed: $($run.ExitCode)" }
}

function GetEdge {
  Get-Process msedge -ErrorAction SilentlyContinue | Where-Object Path -eq $exe
}

function GetPages {
  # In parentheses, or the list goes on as one object.
  try { (Invoke-RestMethod "http://127.0.0.1:$port/json") | Where-Object type -eq page } catch { }
}

$dir = Join-Path ([IO.Path]::GetTempPath()) "edge 测试 $(Get-Random)"
$app = Join-Path $dir App
$data = Join-Path $dir Data
$exe = Join-Path $app msedge.exe
$port = 9333
$arch = "$([Runtime.InteropServices.RuntimeInformation]::OSArchitecture)".ToLower()
New-Item -ItemType Directory (Join-Path $app $arch), (Join-Path $dir LocalAppData) | Out-Null
Copy-Item (Join-Path $Edge *) $app -Recurse
Copy-Item (Join-Path $Setdll setdll.exe) $app
Copy-Item $ChromePlus (Join-Path $app "$arch\lz32.dll")
Set-Content (Join-Path $app chrome++.ini) "[general]`r`ndebug_log=1`r`ndata_dir=%app%\..\Data" -Encoding unicode
$original = (Get-FileHash $exe).Hash
# Without Chrome++, Edge must not open the profile of the person at this
# computer.
$local = $env:LOCALAPPDATA
$env:LOCALAPPDATA = Join-Path $dir LocalAppData

try {
  RunSetdll /a
  $page = 'data:text/html,<script>document.title=6*7</script>'
  Start-Process $exe '--no-first-run', '--no-default-browser-check', "--remote-debugging-port=$port", "`"$page`""
  # Its title comes from a script, so a renderer that crashes has none.
  WaitFor 'the page' { GetPages | Where-Object title -eq 42 } | Out-Null
  WaitFor 'the data folder' { Test-Path (Join-Path $data 'Local State') } | Out-Null
  # Edge's sandboxed processes take the lz32.dll of Windows.
  foreach ($process in Get-CimInstance Win32_Process -Filter "name='msedge.exe'") {
    if ($process.ExecutablePath -ne $exe -or $process.CommandLine -notmatch '--type=renderer') { continue }
    $loaded = (Get-Process -Id $process.ProcessId).Modules | Where-Object ModuleName -eq lz32.dll
    if ($loaded.FileName -eq (Join-Path $app lz32.dll)) { throw 'A renderer loaded Chrome++.' }
    $renderers++
  }
  if (-not $renderers) { throw 'Edge has no renderer.' }

  WaitFor 'Edge to exit' {
    GetEdge | ForEach-Object { $_.CloseMainWindow() | Out-Null }
    -not (GetEdge)
  } | Out-Null
  $dumps = Get-ChildItem $data -Recurse -Filter *.dmp
  if ($dumps) { throw "Edge left $(@($dumps).Count) crash dumps." }

  # Windows can hold on to the file for a moment after Edge has left.
  WaitFor 'setdll to remove Chrome++' { try { RunSetdll /r; $true } catch { } } | Out-Null
  if ((Get-FileHash $exe).Hash -ne $original) { throw 'msedge.exe differs from the original.' }
  'Edge runs with Chrome++ Next, and is as before without it.'
} catch {
  GetPages | Select-Object title, url | Format-List | Out-Host
  Get-Content (Join-Path $app Chrome++_Debug.log) -ErrorAction SilentlyContinue
  throw
} finally {
  $env:LOCALAPPDATA = $local
  GetEdge | Stop-Process -Force
  Start-Sleep 1
  Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
}
