# BluntFileBrowser installer (current user only, no admin needed).
#  - copies the app to %LOCALAPPDATA%\Programs\BluntFileBrowser
#  - asks how to install (or use -Mode Full / -Mode Beside):
#      Full   : folders, drives, Win+E and archives open in BluntFileBrowser
#      Beside : File Explorer stays the file browser, BluntFileBrowser is one more app
#  - makes Windows know .bzip files: type, icon, open, extract, New menu, Default apps
#  - adds "Compress to .bzip" to the right-click menu of files and folders
#  - creates Desktop and Start menu shortcuts and an entry in "Apps & features"
#  - opens .zip, .rar, .7z and other archives, if no other program opens them
#    (Full mode or -TakeArchives : also if another program opens them now)
# Run it again at any time to change the mode.
#  - Install.ps1 -Update : used by the updater of the app. It doesn't change what opens
#    folders, Win+E and archives, and it doesn't close open windows: they use the old version until they are closed.
param([ValidateSet('', 'Full', 'Beside')][string]$Mode = '', [switch]$TakeArchives, [switch]$Update)
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'app'
$dst = Join-Path $env:LOCALAPPDATA 'Programs\BluntFileBrowser'
$exe = Join-Path $dst 'BluntFileBrowser.exe'
if ($Update -and -not (Test-Path (Join-Path $src 'BluntFileBrowser.exe'))) { throw 'The "app" folder is missing.' }
if (-not (Test-Path (Join-Path $src 'BluntFileBrowser.exe'))) { Write-Host 'The "app" folder is missing next to this script.' -ForegroundColor Red; exit 1 }

if (-not $Mode -and -not $Update) {
  Write-Host ''
  Write-Host 'How do you want to use BluntFileBrowser?' -ForegroundColor Cyan
  Write-Host ''
  Write-Host '  1 = Switch over completely'
  Write-Host '      Folders, drives, Win+E and archives open in BluntFileBrowser.'
  Write-Host '  2 = Use it next to File Explorer'
  Write-Host '      File Explorer stays your file browser and gets a few right-click commands.'
  Write-Host ''
  Write-Host 'You can change this later: run Install.cmd again. Uninstall.cmd undoes everything.'
  do { $a = Read-Host 'Type 1 or 2, then press Enter' } until ($a -eq '1' -or $a -eq '2')
  $Mode = if ($a -eq '1') { 'Full' } else { 'Beside' }
}
$full = ($Mode -eq 'Full')
if ($full) { $TakeArchives = $true }

New-Item -ItemType Directory -Force $dst | Out-Null
# files that were in use in previous update
Get-ChildItem -LiteralPath $dst -Filter '*.old-*' | Remove-Item -Force -ErrorAction SilentlyContinue
if ($Update) {
  # Windows allows to rename the file of a running program, but not to replace it
  $moved = @()
  try {
    foreach ($f in Get-ChildItem -LiteralPath $src -File) {
      $t = Join-Path $dst $f.Name
      if (Test-Path -LiteralPath $t) {
        $o = "$t.old-$([DateTime]::Now.Ticks)"
        Move-Item -LiteralPath $t -Destination $o
        $moved += , @($t, $o)
      }
      Copy-Item -LiteralPath $f.FullName -Destination $t
    }
  } catch {
    # all files of previous version are returned
    foreach ($m in $moved) {
      Remove-Item -LiteralPath $m[0] -Force -ErrorAction SilentlyContinue
      Move-Item -LiteralPath $m[1] -Destination $m[0] -Force
    }
    throw
  }
  foreach ($m in $moved) { Remove-Item -LiteralPath $m[1] -Force -ErrorAction SilentlyContinue }
} else {
  Get-Process BluntFileBrowser, BzG, 7zG, aria2c -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$dst\*" } | Stop-Process -Force
  Start-Sleep -Milliseconds 500
  Copy-Item (Join-Path $src '*') $dst -Recurse -Force
}
Copy-Item (Join-Path $PSScriptRoot 'Uninstall.ps1') $dst -Force
# files of older versions that have new names now
foreach ($old in '7zG.exe', '7z.dll', '7-Zip-License.txt') { Remove-Item (Join-Path $dst $old) -Force -ErrorAction SilentlyContinue }

$cls = 'HKCU:\Software\Classes'
# folders and drives
foreach ($t in 'Directory', 'Drive') {
  New-Item -Path "$cls\$t\shell\BluntFileBrowser\command" -Force | Out-Null
  Set-Item -Path "$cls\$t\shell\BluntFileBrowser" -Value 'Open in BluntFileBrowser'
  Set-ItemProperty -Path "$cls\$t\shell\BluntFileBrowser" -Name 'Icon' -Value "`"$exe`""
  Set-Item -Path "$cls\$t\shell\BluntFileBrowser\command" -Value "`"$exe`" `"%1`""
  # default command: what a double click on a folder does
  if ($Update) { continue }
  if ($full) { Set-Item -Path "$cls\$t\shell" -Value 'BluntFileBrowser' }
  elseif ((Get-Item "$cls\$t\shell").GetValue('') -eq 'BluntFileBrowser') {
    & reg.exe delete "HKCU\Software\Classes\$t\shell" /ve /f | Out-Null
  }
}
# Win+E
$weRoot = "$cls\CLSID\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}"
$we = "$weRoot\shell\opennewwindow\command"
if ($Update) {
} elseif ($full) {
  New-Item -Path $we -Force | Out-Null
  Set-Item -LiteralPath $we -Value "`"$exe`""
  New-ItemProperty -LiteralPath $we -Name 'DelegateExecute' -Value '' -PropertyType String -Force | Out-Null
} elseif ((Test-Path -LiteralPath $we) -and ((Get-Item -LiteralPath $we).GetValue('') -like '*BluntFileBrowser*')) {
  Remove-Item -LiteralPath $weRoot -Recurse -Force
}
# .bzip archives
New-Item -Path "$cls\BluntFileBrowser.bzip\shell\open\command" -Force | Out-Null
Set-Item -Path "$cls\BluntFileBrowser.bzip" -Value 'BZip archive'
New-Item -Path "$cls\BluntFileBrowser.bzip\DefaultIcon" -Force | Out-Null
Set-Item -Path "$cls\BluntFileBrowser.bzip\DefaultIcon" -Value "`"$exe`",0"
Set-Item -Path "$cls\BluntFileBrowser.bzip\shell\open\command" -Value "`"$exe`" `"%1`""
New-Item -Path "$cls\.bzip" -Force | Out-Null
Set-Item -Path "$cls\.bzip" -Value 'BluntFileBrowser.bzip'
Set-ItemProperty -Path "$cls\.bzip" -Name 'PerceivedType' -Value 'compressed'
New-Item -Path "$cls\.bzip\OpenWithProgids" -Force | Out-Null
Set-ItemProperty -Path "$cls\.bzip\OpenWithProgids" -Name 'BluntFileBrowser.bzip' -Value ''
# right-click > New > BZip archive : this data is an empty archive
New-Item -Path "$cls\.bzip\ShellNew" -Force | Out-Null
$empty = [byte[]](0x37,0x7A,0xBC,0xAF,0x27,0x1C,0,4,0x8D,0x9B,0xD5,0x0F) + (New-Object byte[] 20)
New-ItemProperty -Path "$cls\.bzip\ShellNew" -Name 'Data' -Value ([byte[]]$empty) -PropertyType Binary -Force | Out-Null

function Add-Verb($key, $text, $command) {
  New-Item -Path "$key\command" -Force | Out-Null
  Set-Item -Path $key -Value $text
  Set-ItemProperty -Path $key -Name 'Icon' -Value "`"$exe`""
  Set-ItemProperty -Path $key -Name 'MultiSelectModel' -Value 'Player'
  Set-ItemProperty -Path $key -Name 'NeverDefault' -Value ''
  Set-Item -Path "$key\command" -Value $command
}
Set-Item -Path "$cls\BluntFileBrowser.bzip\shell" -Value 'open'
Add-Verb "$cls\BluntFileBrowser.bzip\shell\BluntExtractHere" 'Extract here' "`"$exe`" --extract-here `"%1`""
Add-Verb "$cls\BluntFileBrowser.bzip\shell\BluntExtractTo" 'Extract to its own folder' "`"$exe`" --extract-to `"%1`""
# all files and folders
Add-Verb "$cls\AllFilesystemObjects\shell\BluntMakeBzip" 'Compress to .bzip' "`"$exe`" --bzip `"%1`""

# "Open with" list and Settings > Default apps
New-Item -Path "$cls\Applications\BluntFileBrowser.exe\shell\open\command" -Force | Out-Null
Set-ItemProperty -Path "$cls\Applications\BluntFileBrowser.exe" -Name 'FriendlyAppName' -Value 'BluntFileBrowser'
Set-Item -Path "$cls\Applications\BluntFileBrowser.exe\shell\open\command" -Value "`"$exe`" `"%1`""
New-Item -Path "$cls\Applications\BluntFileBrowser.exe\SupportedTypes" -Force | Out-Null
Set-ItemProperty -Path "$cls\Applications\BluntFileBrowser.exe\SupportedTypes" -Name '.bzip' -Value ''
$cap = 'HKCU:\Software\BluntFileBrowser\Capabilities'
New-Item -Path "$cap\FileAssociations" -Force | Out-Null
Set-ItemProperty -Path $cap -Name 'ApplicationName' -Value 'BluntFileBrowser'
Set-ItemProperty -Path $cap -Name 'ApplicationDescription' -Value 'File browser and .bzip archives'
Set-ItemProperty -Path "$cap\FileAssociations" -Name '.bzip' -Value 'BluntFileBrowser.bzip'

# other archives
Add-Type -Namespace Blunt -Name Assoc -MemberDefinition '[DllImport("shlwapi.dll", CharSet = CharSet.Unicode)] public static extern int AssocQueryString(int f, int s, string a, string e, System.Text.StringBuilder o, ref uint n);'
function Get-Opener($ext) {
  $n = [uint32]1000; $b = New-Object Text.StringBuilder 1000
  if ([Blunt.Assoc]::AssocQueryString(0, 2, $ext, [NullString]::Value, $b, [ref]$n) -ne 0) { return '' }
  $b.ToString()
}
$left = @()
foreach ($t in '7z', 'zip', 'rar', 'tar', 'gz', 'tgz', 'bz2', 'tbz2', 'tbz', 'xz', 'txz', 'zst', 'tzst', 'lzma', 'lzh', 'arj', 'cab', 'z', '001') {
  $id = "BluntFileBrowser.$t"
  $opener = Get-Opener ".$t"
  New-Item -Path "$cls\$id\shell\open\command" -Force | Out-Null
  Set-Item -Path "$cls\$id" -Value "$($t.ToUpper()) archive"
  New-Item -Path "$cls\$id\DefaultIcon" -Force | Out-Null
  Set-Item -Path "$cls\$id\DefaultIcon" -Value "`"$exe`",0"
  Set-Item -Path "$cls\$id\shell" -Value 'open'
  Set-Item -Path "$cls\$id\shell\open\command" -Value "`"$exe`" `"%1`""
  Add-Verb "$cls\$id\shell\BluntExtractHere" 'Extract here' "`"$exe`" --extract-here `"%1`""
  Add-Verb "$cls\$id\shell\BluntExtractTo" 'Extract to its own folder' "`"$exe`" --extract-to `"%1`""
  if (-not (Test-Path "$cls\.$t\OpenWithProgids")) { New-Item -Path "$cls\.$t\OpenWithProgids" -Force | Out-Null }
  Set-ItemProperty -Path "$cls\.$t\OpenWithProgids" -Name $id -Value ''
  Set-ItemProperty -Path "$cls\Applications\BluntFileBrowser.exe\SupportedTypes" -Name ".$t" -Value ''
  Set-ItemProperty -Path "$cap\FileAssociations" -Name ".$t" -Value $id
  # the update doesn't change the programs that open archives
  if ($Update) { continue }
  # in mode "Beside" the program that was replaced before gets its files back
  $wasTaken = (Get-Item "$cls\.$t").GetValueNames() -contains 'BluntFileBrowser.old'
  $hadOther = (-not $TakeArchives) -and $wasTaken
  $free = (-not $hadOther) -and ((-not $opener) -or ($opener -like '*\OpenWith.exe') -or ($opener -eq $exe) -or -not (Test-Path -LiteralPath $opener))
  if ($TakeArchives -or $free) {
    $old = (Get-Item "$cls\.$t").GetValue('')
    if ($old -and $old -ne $id) { Set-ItemProperty -Path "$cls\.$t" -Name 'BluntFileBrowser.old' -Value $old }
    # empty value: the type belonged to a program that is installed for all users
    elseif (-not $old -and -not $free -and -not $wasTaken) { Set-ItemProperty -Path "$cls\.$t" -Name 'BluntFileBrowser.old' -Value '' }
    Set-Item -Path "$cls\.$t" -Value $id
  } elseif ($wasTaken) {
    # mode "Beside" after mode "Full": the previous program opens these files again
    $old = (Get-Item "$cls\.$t").GetValue('BluntFileBrowser.old')
    if ($old) { Set-Item -Path "$cls\.$t" -Value $old } else { & reg.exe delete "HKCU\Software\Classes\.$t" /ve /f | Out-Null }
    Remove-ItemProperty "$cls\.$t" -Name 'BluntFileBrowser.old' -Force
  }
}
if (-not (Test-Path 'HKCU:\Software\RegisteredApplications')) { New-Item -Path 'HKCU:\Software\RegisteredApplications' | Out-Null }
Set-ItemProperty -Path 'HKCU:\Software\RegisteredApplications' -Name 'BluntFileBrowser' -Value 'Software\BluntFileBrowser\Capabilities'

# shortcuts
$ws = New-Object -ComObject WScript.Shell
foreach ($lnk in (Join-Path ([Environment]::GetFolderPath('Desktop')) 'BluntFileBrowser.lnk'), (Join-Path ([Environment]::GetFolderPath('Programs')) 'BluntFileBrowser.lnk')) {
  if ($Update -and -not (Test-Path -LiteralPath $lnk)) { continue } # the user has deleted it
  $s = $ws.CreateShortcut($lnk); $s.TargetPath = $exe; $s.WorkingDirectory = $dst; $s.Save()
}
# Apps & features entry
$un = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BluntFileBrowser'
New-Item -Path $un -Force | Out-Null
Set-ItemProperty $un 'DisplayName' 'BluntFileBrowser'
Set-ItemProperty $un 'DisplayIcon' $exe
Set-ItemProperty $un 'DisplayVersion' '1.2.0'
Set-ItemProperty $un 'InstallLocation' $dst
Set-ItemProperty $un 'Publisher' 'BluntFileBrowser'
Set-ItemProperty $un 'UninstallString' "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$dst\Uninstall.ps1`""
Set-ItemProperty $un 'NoModify' 1 -Type DWord
Set-ItemProperty $un 'NoRepair' 1 -Type DWord

# Windows reads the new file types now, without sign out
Add-Type -Namespace Blunt -Name Shell -MemberDefinition '[DllImport("shell32.dll")] public static extern void SHChangeNotify(int e, uint f, IntPtr a, IntPtr b);'
[Blunt.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)

Write-Host ''
Write-Host 'BluntFileBrowser is installed.' -ForegroundColor Green
Write-Host "Location: $dst"
if ($full) { Write-Host 'Folders, drives, Win+E and .bzip files now open in BluntFileBrowser.' }
else { Write-Host 'File Explorer is still your file browser. .bzip files open in BluntFileBrowser.' }
Write-Host 'To make a .bzip: right-click files or folders > Compress to .bzip.'
foreach ($t in '7z', 'zip', 'rar') { if ((Get-Opener ".$t") -ne $exe) { $left += ".$t" } }
if ($left) { Write-Host "Windows lets only you change types that you picked a program for. Another program opens $($left -join ', ') now. To change: right-click such a file > Open with > Choose another app > BluntFileBrowser > Always." }
Write-Host 'To undo: run Uninstall.cmd, or remove it in Settings > Apps.'
