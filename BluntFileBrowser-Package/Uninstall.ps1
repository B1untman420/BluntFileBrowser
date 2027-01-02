# Removes BluntFileBrowser (current user) and restores Windows File Explorer.
$dst = Join-Path $env:LOCALAPPDATA 'Programs\BluntFileBrowser'
Get-Process BluntFileBrowser, BzG, 7zG, aria2c -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$dst\*" } | Stop-Process -Force
$cls = 'HKCU:\Software\Classes'
foreach ($t in 'Directory', 'Drive') {
  Remove-Item -Path "$cls\$t\shell\BluntFileBrowser" -Recurse -Force -ErrorAction SilentlyContinue
  if ((Test-Path "$cls\$t\shell") -and (Get-Item "$cls\$t\shell").GetValue('') -eq 'BluntFileBrowser') {
    & reg.exe delete "HKCU\Software\Classes\$t\shell" /ve /f | Out-Null
  }
}
$we = "$cls\CLSID\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}"
if ((Test-Path -LiteralPath "$we\shell\opennewwindow\command") -and ((Get-Item -LiteralPath "$we\shell\opennewwindow\command").GetValue('') -like '*BluntFileBrowser*')) {
  Remove-Item -LiteralPath $we -Recurse -Force
}
if ((Test-Path "$cls\.bzip") -and (Get-Item "$cls\.bzip").GetValue('') -eq 'BluntFileBrowser.bzip') { Remove-Item "$cls\.bzip" -Recurse -Force }
Remove-Item "$cls\AllFilesystemObjects\shell\BluntMakeBzip" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item "$cls\Applications\BluntFileBrowser.exe" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item 'HKCU:\Software\BluntFileBrowser\Capabilities' -Recurse -Force -ErrorAction SilentlyContinue
Remove-ItemProperty 'HKCU:\Software\RegisteredApplications' -Name 'BluntFileBrowser' -Force -ErrorAction SilentlyContinue
foreach ($t in '7z', 'zip', 'rar', 'tar', 'gz', 'tgz', 'bz2', 'tbz2', 'tbz', 'xz', 'txz', 'zst', 'tzst', 'lzma', 'lzh', 'arj', 'cab', 'z', '001') {
  $id = "BluntFileBrowser.$t"
  if (Test-Path "$cls\.$t") {
    $k = Get-Item "$cls\.$t"
    if ($k.GetValue('') -eq $id) {
      # the previous program opens these files again
      $old = $k.GetValue('BluntFileBrowser.old')
      if ($old) { Set-Item "$cls\.$t" -Value $old } else { & reg.exe delete "HKCU\Software\Classes\.$t" /ve /f | Out-Null }
    }
    Remove-ItemProperty "$cls\.$t" -Name 'BluntFileBrowser.old' -Force -ErrorAction SilentlyContinue
    Remove-ItemProperty "$cls\.$t\OpenWithProgids" -Name $id -Force -ErrorAction SilentlyContinue
  }
  Remove-Item "$cls\$id" -Recurse -Force -ErrorAction SilentlyContinue
}
Remove-Item "$cls\BluntFileBrowser.bzip" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BluntFileBrowser' -Recurse -Force -ErrorAction SilentlyContinue
foreach ($lnk in (Join-Path ([Environment]::GetFolderPath('Desktop')) 'BluntFileBrowser.lnk'), (Join-Path ([Environment]::GetFolderPath('Programs')) 'BluntFileBrowser.lnk')) {
  Remove-Item $lnk -Force -ErrorAction SilentlyContinue
}
# start with Windows
Remove-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'BluntFileBrowser' -Force -ErrorAction SilentlyContinue
# the lists of recent operations and downloads. Downloaded files and your tags are kept
$data = Join-Path $env:LOCALAPPDATA 'BluntFileBrowser'
foreach ($f in 'history.txt', 'downloads.txt', 'downloads.session', 'torrents.txt', 'dht.dat', 'dht6.dat', 'icon.ico') { Remove-Item (Join-Path $data $f) -Force -ErrorAction SilentlyContinue }
if ((Test-Path $data) -and -not (Get-ChildItem $data -Force)) { Remove-Item $data -Force }
if (Test-Path $dst) {
  # this script can be in that folder, so the folder is removed after the script exits
  Start-Process cmd.exe -ArgumentList "/c timeout /t 2 /nobreak >nul & rd /s /q `"$dst`"" -WindowStyle Hidden
}
Write-Host 'BluntFileBrowser was removed. Windows File Explorer is the file browser again.' -ForegroundColor Green
Write-Host '(Your settings are kept in the registry under HKCU\Software\BluntFileBrowser, and your tags in %LOCALAPPDATA%\BluntFileBrowser.)'

