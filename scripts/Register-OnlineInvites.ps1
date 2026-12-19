[CmdletBinding(DefaultParameterSetName='Register')]
param(
    [Parameter(Mandatory, ParameterSetName='Register')][string]$Launcher,
    [Parameter(Mandatory, ParameterSetName='Remove')][switch]$Remove
)
$ErrorActionPreference = 'Stop'
$key = 'HKCU:\Software\Classes\dkrr'
$owner = 'URL:DKR-R Online'
if ((Test-Path -LiteralPath $key) -and (Get-Item -LiteralPath $key).GetValue('') -ne $owner) {
    throw 'Another application owns this URL scheme.'
}
if ($Remove) {
    if (Test-Path -LiteralPath $key) {
        Remove-Item -LiteralPath 'HKCU:\Software\Classes\dkrr' -Recurse
    }
    return
}
$file = Get-Item -LiteralPath $Launcher
if ($file.PSIsContainer -or $file.Name -ne 'DKR-R.exe' -or $file.FullName.StartsWith('\\')) {
    throw 'Select the local DKR-R.exe from your extracted Windows build.'
}
New-Item -Path $key -Force | Out-Null
Set-Item -LiteralPath $key -Value $owner
New-ItemProperty -Path $key -Name 'URL Protocol' -Value '' -PropertyType String -Force | Out-Null
$command = New-Item -Path "$key\shell\open\command" -Force
Set-Item -LiteralPath $command.PSPath -Value ('"{0}" --online-invite "%1"' -f $file.FullName)
