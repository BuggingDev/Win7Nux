#requires -Version 5.1
param(
    [string]$Distribution = 'Arch',
    [string]$DesktopUser = 'chun'
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot

$branch = & git -C $repo branch --show-current
if ($LASTEXITCODE -ne 0 -or $branch -ne 'main') { throw 'Run this from the Win7Nux main branch.' }

$pending = & git -C $repo status --porcelain --untracked-files=all -- README.md install.sh uninstall.sh .github bin components config docs lib system tests tools
if ($LASTEXITCODE -ne 0 -or $pending) { throw 'Commit the installation files before syncing them.' }

& git -C $repo push 'https://github.com/BuggingDev/Win7Nux.git' 'main:main'
if ($LASTEXITCODE -ne 0) { throw 'GitHub push failed.' }

$windowsInstaller = (Join-Path $repo 'install.sh').Replace('\', '/')
$installer = & wsl.exe -d $Distribution -u $DesktopUser -- wslpath -u $windowsInstaller
if ($LASTEXITCODE -ne 0 -or -not $installer) { throw 'Could not resolve the installer in WSL.' }

& wsl.exe -d $Distribution -u $DesktopUser -- /usr/bin/bash $installer --addons
if ($LASTEXITCODE -ne 0) { throw 'GitHub was updated. The Arch addons could not be activated.' }

& wsl.exe -d $Distribution -u $DesktopUser -- /usr/local/bin/win7nux status
if ($LASTEXITCODE -ne 0) { throw 'The Arch addons were deployed, but their status check failed.' }
