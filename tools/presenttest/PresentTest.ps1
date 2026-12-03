# MMOpenGL present test: runs UT a few times with different MaxFramesQueued
# and DXGIPresent settings, records each run with PresentMon and MMOpenGL's own log, and
# packs the results into one zip. See README.txt.
#
# Each run starts UT offline on DM-Deck16][ (no bots) with
# -MMPRESENTTEST=<seconds>: MMOpenGL holds the player on a fixed spot, turns
# the view steadily, writes its frame stats to the log and quits.

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms

$Here       = Split-Path -Parent $MyInvocation.MyCommand.Path
$PmVersion  = '2.6.0'
$PmName     = "PresentMon-$PmVersion-x64.exe"
$PmUrl      = "https://github.com/GameTechDev/PresentMon/releases/download/v$PmVersion/$PmName"
$PmSha256   = 'B2A706BC6AD475749E3B7E3409263AA1E6906D45BDCF993F6DBC0F660188F1AF'
$Map        = 'DM-Deck16]['
$TestSecs   = 30
# MaxFramesQueued and DXGIPresent of each test
$Configs    = @(@{ Q = 1; Dx = 0 }, @{ Q = 1; Dx = 1 }, @{ Q = 0; Dx = 1 })
$Rounds     = 2
$Section    = 'MMOpenGL.MMOpenGLRenderDevice'

function Say($Text) { Write-Host $Text }

# PresentMon reads Windows' event tracing, which needs administrator rights.
$Admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $Admin) {
	Say 'PresentMon needs administrator rights. Windows asks for them now.'
	Start-Process powershell -Verb RunAs -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA', '-File', "`"$($MyInvocation.MyCommand.Path)`"")
	exit
}

Say 'MMOpenGL present test'
Say 'Offline only. Close every Unreal Tournament first.'
Say ''

# --- the UT exe
$Dlg = New-Object System.Windows.Forms.OpenFileDialog
$Dlg.Title = 'Pick the exe you start Unreal Tournament with (in its System folder)'
$Dlg.Filter = 'Unreal Tournament (*.exe)|*.exe'
if ($Dlg.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) { Say 'No exe picked. Nothing to test.'; Read-Host 'Press Enter to close'; exit }
$Exe     = $Dlg.FileName
$SysDir  = Split-Path -Parent $Exe
$ExeName = [IO.Path]::GetFileName($Exe)
$Ini     = Join-Path $SysDir ([IO.Path]::GetFileNameWithoutExtension($Exe) + '.ini')
if (-not (Test-Path $Ini)) { Say "No $([IO.Path]::GetFileName($Ini)) next to the exe. Start the game once, then run this again."; Read-Host 'Press Enter to close'; exit }
$IniText = [IO.File]::ReadAllText($Ini)
if ($IniText -notmatch '(?im)^\s*GameRenderDevice\s*=\s*MMOpenGL\.MMOpenGLRenderDevice') {
	Say 'MMOpenGL is not the selected renderer in this install. Select it in Preferences, then run this again.'
	Read-Host 'Press Enter to close'; exit
}

# --- the NVIDIA setting, for the label
Say 'Which "Vulkan/OpenGL present method" is set in the NVIDIA Control Panel?'
Say '  1  Auto (the default)'
Say '  2  Prefer layered on DXGI Swapchain'
Say '  3  Prefer native'
Say '  4  Not an NVIDIA card'
$Pick = Read-Host 'Type 1, 2, 3 or 4 and press Enter'
switch ($Pick) { '1' { $Label = 'nv-auto' } '2' { $Label = 'nv-layered' } '3' { $Label = 'nv-native' } default { $Label = 'other-gpu' } }

# --- PresentMon: one pinned version, checked before use
$Tools = Join-Path $Here 'PresentMon'
$Pm    = Join-Path $Tools $PmName
New-Item -ItemType Directory -Force -Path $Tools | Out-Null
function PmOk { (Test-Path $Pm) -and ((Get-FileHash -Algorithm SHA256 $Pm).Hash -eq $PmSha256) }
if (-not (PmOk)) {
	Say "Downloading PresentMon $PmVersion from Intel's GitHub..."
	[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
	Invoke-WebRequest -UseBasicParsing -Uri $PmUrl -OutFile $Pm
	if (-not (PmOk)) {
		Remove-Item -Force $Pm -ErrorAction SilentlyContinue
		Say 'The downloaded PresentMon does not match the expected file. Stopped, nothing was changed.'
		Read-Host 'Press Enter to close'; exit
	}
}

# --- ini: one key in the renderer's section, the rest left as it is
$Enc = [Text.Encoding]::Default
$Raw = [IO.File]::ReadAllBytes($Ini)
if ($Raw.Length -ge 2 -and $Raw[0] -eq 0xFF -and $Raw[1] -eq 0xFE) { $Enc = [Text.Encoding]::Unicode }
elseif ($Raw.Length -ge 3 -and $Raw[0] -eq 0xEF -and $Raw[1] -eq 0xBB -and $Raw[2] -eq 0xBF) { $Enc = New-Object Text.UTF8Encoding $true }

function Set-IniKey($Key, $Value) {
	$Lines = [IO.File]::ReadAllText($Ini, $Enc) -split "`r?`n"
	$Out = New-Object System.Collections.Generic.List[string]
	$In = $false; $Done = $false
	foreach ($L in $Lines) {
		if ($L -match '^\s*\[(.+)\]\s*$') {
			if ($In -and -not $Done) {
				# at the end of the section, before its blank lines
				$At = $Out.Count
				while ($At -gt 0 -and $Out[$At - 1].Trim() -eq '') { $At-- }
				$Out.Insert($At, "$Key=$Value"); $Done = $true
			}
			$In = ($Matches[1] -eq $Section)
		}
		elseif ($In -and $L -match ("^\s*" + [regex]::Escape($Key) + "\s*=")) {
			if (-not $Done) { $Out.Add("$Key=$Value"); $Done = $true }
			continue
		}
		$Out.Add($L)
	}
	if (-not $Done) {
		if ($In) { $Out.Add("$Key=$Value") } else { $Out.Add("[$Section]"); $Out.Add("$Key=$Value") }
	}
	[IO.File]::WriteAllText($Ini, ($Out -join "`r`n"), $Enc)
}

$Stamp   = Get-Date -Format 'yyyyMMdd-HHmmss'
$Out     = Join-Path $Here "results\$Label-$Stamp"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
# the whole ini is kept aside (not in the results: it can hold names and passwords)
$Backup  = Join-Path $Here "ini-backup-$Stamp.ini"
Copy-Item $Ini $Backup

# --- about this PC (no names, no paths)
$Gpu = Get-CimInstance Win32_VideoController | Select-Object Name, DriverVersion, CurrentHorizontalResolution, CurrentVerticalResolution, CurrentRefreshRate
$Os  = Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, BuildNumber
$Cpu = Get-CimInstance Win32_Processor | Select-Object Name
@("NVIDIA present method: $Label", '', ($Os | Format-List | Out-String), ($Cpu | Format-List | Out-String), ($Gpu | Format-List | Out-String)) | Set-Content (Join-Path $Out 'system.txt')
# the renderer's and the window's settings
$Keep = $false
$Sect = foreach ($L in ([IO.File]::ReadAllText($Ini, $Enc) -split "`r?`n")) {
	if ($L -match '^\s*\[(.+)\]\s*$') { $Keep = ($Matches[1] -eq $Section -or $Matches[1] -eq 'WinDrv.WindowsClient' -or $Matches[1] -eq 'SDLDrv.SDLClient') }
	if ($Keep) { $L }
}
$Sect | Set-Content (Join-Path $Out 'settings.txt')

# PresentMon on its own for 3 seconds first (every program on the screen),
# to see that it can record on this PC at all
Say 'Checking that PresentMon can record...'
$SelfCsv = Join-Path $Out 'presentmon-check.csv'
$Self = Start-Process -FilePath $Pm -PassThru -NoNewWindow -Wait -RedirectStandardOutput (Join-Path $Out 'presentmon-check.txt') -RedirectStandardError (Join-Path $Out 'presentmon-check-errors.txt') `
	-ArgumentList @('--output_file', "`"$SelfCsv`"", '--timed', '3', '--terminate_after_timed', '--stop_existing_session', '--session_name', 'MMOpenGLPresentCheck', '--no_console_stats')
if (Test-Path $SelfCsv) { Say '  PresentMon works.' } else { Say "  PresentMon wrote nothing (exit code $($Self.ExitCode)). The tests still run; what it said is in the results." }

Say ''
Say "Running $($Configs.Count * $Rounds) tests of about $($TestSecs + 15) seconds each. Keep your hands off the mouse and keyboard until it says Done."
Say ''

try {
	Set-IniKey 'FrameLimit' '0'
	Set-IniKey 'SwapInterval' '0'
	foreach ($Round in 1..$Rounds) {
		foreach ($C in $Configs) {
			$Q = $C.Q
			$Dx = $C.Dx
			$Name = "q$Q-dx$Dx-r$Round"
			Say "Test $($Name): MaxFramesQueued $Q, DXGIPresent $Dx, round $Round..."
			Set-IniKey 'MaxFramesQueued' "$Q"
			Set-IniKey 'DXGIPresent' $(if ($Dx) { 'True' } else { 'False' })
			$LogName = "PresentTest-$Name.log"
			$LogPath = Join-Path $SysDir $LogName
			Remove-Item -Force $LogPath -ErrorAction SilentlyContinue
			# PresentMon right after the game starts: it records the whole run
			# and stops when the game quits (the measured part is the last
			# $TestSecs seconds; the game writes its log only as it closes)
			$Csv = Join-Path $Out "$Name.csv"
			$PmOut = Join-Path $Out "presentmon-$Name.txt"
			$PmErr = Join-Path $Out "presentmon-$Name-errors.txt"
			$PmArgs = @('--process_name', $ExeName, '--output_file', "`"$Csv`"", '--terminate_on_proc_exit',
			            '--stop_existing_session', '--session_name', 'MMOpenGLPresentTest', '--no_console_stats')
			$Ut = Start-Process -FilePath $Exe -WorkingDirectory $SysDir -PassThru -ArgumentList (@("${Map}?Game=Engine.GameInfo", "-MMPRESENTTEST=$TestSecs", "-log=$LogName"))
			Start-Sleep -Seconds 1
			$PmProc = Start-Process -FilePath $Pm -ArgumentList $PmArgs -PassThru -NoNewWindow -RedirectStandardOutput $PmOut -RedirectStandardError $PmErr
			if (-not $Ut.WaitForExit(($TestSecs + 90) * 1000)) {
				Say '  UT did not quit by itself; closing it.'
				Stop-Process -Id $Ut.Id -Force -ErrorAction SilentlyContinue
				if (-not $Ut.WaitForExit(15000)) { & taskkill.exe /F /T /PID $Ut.Id | Out-Null }
			}
			if (-not $PmProc.WaitForExit(30000)) { Stop-Process -Id $PmProc.Id -Force }
			if (-not (Test-Path $Csv)) { Say "  PresentMon wrote no recording (exit code $($PmProc.ExitCode)); what it said is in the results." }
			if (-not ((Test-Path $LogPath) -and (Select-String -Path $LogPath -Pattern 'present test done' -SimpleMatch -Quiet))) { Say '  The test did not finish (see the log in the results).' }
			if (Test-Path $LogPath) { Move-Item -Force $LogPath (Join-Path $Out $LogName) }
			Start-Sleep -Seconds 2
		}
	}
}
finally {
	Copy-Item -Force $Backup $Ini
	Remove-Item -Force $Backup
	Say 'Your settings are back as they were.'
}

$Zip = Join-Path $Here "PresentTest-results-$Label-$Stamp.zip"
Compress-Archive -Path (Join-Path $Out '*') -DestinationPath $Zip -Force
Say ''
Say 'Done. Send this one file:'
Say "  $Zip"
Read-Host 'Press Enter to close'
