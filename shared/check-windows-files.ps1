# Fails if one of the plugins or apps we release needs Microsoft's C++ runtime, which isn't on every computer.
# Usage: check-windows-files.ps1 <folder>
$files = @(Get-ChildItem -Recurse -File $args[0] -Include os-*.vst3, os-*.exe)
if ($files.Count -lt 2) { throw "expected a plugin and a program, found $($files.Count)" }
foreach ($file in $files) {
  $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($file.FullName))
  $needed = [regex]::Matches($text, '(?i)(vcruntime|msvcp)\d+\w*\.dll') | ForEach-Object Value | Sort-Object -Unique
  if ($needed) { throw "$($file.Name) needs $($needed -join ', ')" }
  "$($file.Name) needs no C++ runtime"
}
