#requires -Version 7.0
<#
Builds the AC++ installer from a finished Windows package. Publishes nothing: no tag, no upload, no push.
Run it after Build-Windows.ps1, from the commit the package was built from. Build that package with the default -EngineRoot:
the engine's folder is compiled into the program.

Writes to Unreal/Saved/ACppRelease/v<Build>:
  payload/               the package without saved data, logs, symbols and development files
  ACpp-Setup-v<Build>.exe
  <channel>.json         the update manifest for the build's default channel
  build.json             commit, tree id, size and SHA-256

With -Publish: puts the installer already built, with notes.md beside it, into a draft pre-release on GitHub.
The commit and the tag acpp-v<Build> are pushed by hand before it; publishing the draft and pushing the channel come after it, by hand too.
#>
param(
    # Creates the draft release of the installer already built.
    [switch]$Publish,
    # Also allows the branch feature/release-channel.
    [switch]$AllowBranch,
    # Inno Setup 6, per machine or per user.
    [string]$Compiler = (@("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1),
    [string]$EngineRoot = 'C:\Program Files\Epic Games\UE_5.9'
)
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
$source = Join-Path $repo 'Unreal/Plugins/ACEClient/Source/ACEClient'
$package = Join-Path $repo 'Unreal/Saved/VRWindowsArchive/Windows'

function Read-Constant([string]$File, [string]$Pattern) {
    $found = [regex]::Match((Get-Content -LiteralPath $File -Raw), $Pattern)
    if (!$found.Success) { throw "Not found in ${File}: $Pattern" }
    $found.Groups[1].Value
}
function Invoke-Git {
    $out = & git -C $repo @args
    if ($LASTEXITCODE -ne 0) { throw "git $args failed." }
    $out
}

$release = Join-Path $source 'Private/Personal/PersonalRelease.h'
$build = [int](Read-Constant $release 'int32 Build = (\d+);')
$channel = Read-Constant $release 'DefaultChannel = TEXT\("(test|stable)"\);'
$version = Read-Constant (Join-Path $source 'Public/ACEClientBuild.h') 'Version = TEXT\("(\d+(?:\.\d+){3})"\);'
if ($build -lt 1) { throw "The build number must be 1 or higher: $build" }

if ($Publish) {
    $tag = "acpp-v$build"
    $folder = Join-Path $repo "Unreal/Saved/ACppRelease/v$build"
    $installer = Join-Path $folder "ACpp-Setup-v$build.exe"
    $notes = Join-Path $folder 'notes.md'
    foreach ($required in @((Join-Path $folder 'build.json'), $installer, $notes)) {
        if (!(Test-Path -LiteralPath $required)) { throw "Missing: $required" }
    }
    $record = Get-Content -LiteralPath (Join-Path $folder 'build.json') -Raw | ConvertFrom-Json

    $branch = Invoke-Git branch --show-current
    if ($branch -ne 'gvbz') { throw "On branch '$branch'; a release is published on gvbz." }
    if (Invoke-Git status --porcelain) { throw 'The working tree is not clean.' }
    if (!(Invoke-Git tag -l $tag)) { throw "Tag $tag does not exist." }
    $tagged = Invoke-Git rev-parse "refs/tags/$tag^{commit}"
    $tree = Invoke-Git rev-parse "refs/tags/$tag^{tree}"
    if ($tree -ne $record.tree) { throw "$tag has tree $tree; the installer was built from tree $($record.tree)." }

    # What is on GitHub now, not what was last fetched.
    $remote = @{}
    foreach ($line in Invoke-Git ls-remote origin refs/heads/gvbz "refs/tags/$tag") { $id, $ref = $line -split '\s+'; $remote[$ref] = $id }
    if (!$remote["refs/tags/$tag"]) { throw "Tag $tag is not on origin: git push origin $tag" }
    if ($remote["refs/tags/$tag"] -ne (Invoke-Git rev-parse "refs/tags/$tag")) { throw "Tag $tag on origin is another one than the local tag." }
    $pushed = $remote['refs/heads/gvbz']
    if (!$pushed) { throw 'Branch gvbz is not on origin.' }
    & git -C $repo cat-file -e "$pushed^{commit}" 2>$null
    if ($LASTEXITCODE -ne 0) { throw "origin/gvbz is at $pushed, which is not here: git fetch origin" }
    & git -C $repo merge-base --is-ancestor $tagged $pushed
    if ($LASTEXITCODE -ne 0) { throw "origin/gvbz does not contain $tagged ($tag): git push origin gvbz" }

    $size = (Get-Item -LiteralPath $installer).Length
    if ($size -ne $record.bytes) { throw "The installer has $size bytes; build.json says $($record.bytes)." }
    $sha = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash
    if ($sha -ne $record.sha256) { throw "The installer's SHA-256 is $sha; build.json says $($record.sha256)." }

    if (!(Get-Command gh -ErrorAction SilentlyContinue)) { throw 'gh (GitHub CLI) is not installed.' }
    & gh auth status --hostname github.com *> $null
    if ($LASTEXITCODE -ne 0) { throw 'gh is not signed in: gh auth login' }

    & gh release create $tag $installer --repo gvbz/ACE --draft --prerelease --verify-tag --title "AC++ $build" --notes-file $notes
    if ($LASTEXITCODE -ne 0) { throw 'gh release create failed.' }
    Write-Host "Draft release $tag is made. Nobody else sees it yet. Left to do, in this order:"
    Write-Host '  1. Publish the draft: https://github.com/gvbz/ACE/releases'
    Write-Host '  2. Check that the download answers (200):'
    Write-Host "     curl.exe -sIL -o NUL -w '%{http_code}' https://github.com/gvbz/ACE/releases/download/$tag/$(Split-Path $installer -Leaf)"
    Write-Host '  3. Only then, offer it to the clients: git push origin acpp-channel'
    return
}

# 1. The commit.
$branch = Invoke-Git branch --show-current
$allowed = @('gvbz') + $(if ($AllowBranch) { 'feature/release-channel' })
if ($branch -notin $allowed) { throw "On branch '$branch'; a release is built on $($allowed -join ' or ')." }
if (Invoke-Git status --porcelain) { throw 'The working tree is not clean.' }
if (Invoke-Git tag -l "acpp-v$build") { throw "Tag acpp-v$build exists: raise PersonalRelease::Build." }
$commit = Invoke-Git rev-parse HEAD
$tree = Invoke-Git rev-parse 'HEAD^{tree}'

$icon = Join-Path $repo 'Unreal/Build/Windows/Application.ico'
$banner = Join-Path $repo 'Unreal/Build/Branding/Installer-Banner.png'
$mark = Join-Path $repo 'Unreal/Build/Branding/AC-Icon.png'
$prereq = Join-Path $EngineRoot 'Engine/Extras/Redist/en-us/vc_redist.x64.exe'
$gameInput = Join-Path $EngineRoot 'Engine/Extras/Redist/en-us/GameInputRedist.msi'
if (!$Compiler) { throw 'Inno Setup 6 was not found. Give its ISCC.exe with -Compiler.' }
foreach ($required in @($Compiler, $icon, $banner, $mark, $prereq, $gameInput, (Join-Path $package 'ACUnreal.exe'))) {
    if (!(Test-Path -LiteralPath $required)) { throw "Missing: $required" }
}

# 2. The payload. The package folder holds the profile of whoever plays from it; none of it may leave the PC.
$out = Join-Path $repo "Unreal/Saved/ACppRelease/v$build"
$payload = Join-Path $out 'payload'
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }
New-Item -ItemType Directory -Path $payload -Force | Out-Null
# The .bat files only start VR or repeat the shortcut, and Update-Client.ps1 is the helper from before Update-Client.exe: nothing installed uses them.
robocopy $package $payload /E /XD Saved Intermediate Logs Source devdash /XF *.pdb *.dmp *.log *.dat AC-Unreal.bat AC-VR.bat Launch-VR.bat Update-Client.ps1 /NJH /NJS /NP /NDL /NFL | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Copying the package failed (robocopy $LASTEXITCODE)." }
# The one .dat that belongs to the program: Chromium's character data, without which the wiki window's browser does not start.
foreach ($icu in Get-ChildItem -LiteralPath (Join-Path $package 'Engine/Binaries/ThirdParty/CEF3') -Recurse -File -Filter icudtl.dat) {
    Copy-Item -LiteralPath $icu.FullName -Destination (Join-Path $payload ([IO.Path]::GetRelativePath($package, $icu.FullName)))
}
Copy-Item -LiteralPath (Join-Path $repo 'LICENSE') -Destination $payload
@(
    "AC++ $build, on AC:Unreal $version."
    "Source: https://github.com/gvbz/ACE, tag acpp-v$build (AGPL-3.0)."
    'Manual: https://github.com/gvbz/ACE/blob/gvbz/.github/ACpp/README.md'
) | Set-Content -LiteralPath (Join-Path $payload 'README.txt') -Encoding utf8

$entries = @(Get-ChildItem -LiteralPath $payload -Recurse -Force)
$unexpected = @($entries | Where-Object {
    ($_.PSIsContainer -and $_.Name -in 'Saved', 'Intermediate', 'Logs', 'Source', 'devdash') -or
    (!$_.PSIsContainer -and ($_.Name -eq 'LastLogin.dat' -or $_.Extension -in '.nikeys', '.pdb', '.dmp', '.log' -or ($_.Extension -eq '.dat' -and $_.Name -ne 'icudtl.dat')))
})
if ($unexpected) { throw "Development or personal files in the payload: $(($unexpected | Select-Object -First 5 | ForEach-Object { [IO.Path]::GetRelativePath($payload, $_.FullName) }) -join ', ')" }
foreach ($needed in 'ACUnreal.exe', 'Update-Client.exe', 'ACUnreal/Binaries/Win64/ACUnreal.exe', 'ACUnreal/Plugins/ACEClient/Data/Personal') {
    if (!(Test-Path -LiteralPath (Join-Path $payload $needed))) { throw "Missing in the payload: $needed" }
}
$files = @($entries | Where-Object { !$_.PSIsContainer })
Write-Host 'Payload:'
foreach ($item in Get-ChildItem -LiteralPath $payload -Force) {
    $bytes = if ($item.PSIsContainer) { (Get-ChildItem -LiteralPath $item.FullName -Recurse -File -Force | Measure-Object Length -Sum).Sum } else { $item.Length }
    Write-Host ('  {0,-34}{1,16:N0}' -f ($item.Name + $(if ($item.PSIsContainer) { '/' })), $bytes)
}
Write-Host ('  {0:N0} files, {1:N0} bytes' -f $files.Count, ($files | Measure-Object Length -Sum).Sum)

# 3. The installer.
$runtimes = & (Join-Path $PSScriptRoot 'Get-WindowsPrerequisiteVersions.ps1') -VisualCppRedist $prereq -GameInputMsi $gameInput
$log = Join-Path $out 'installer-build.log'
& $Compiler "/DPayloadDir=$payload" "/DBrandIcon=$icon" "/DBrandWizard=$banner" "/DBrandMark=$mark" "/DPrerequisites=$prereq" "/DGameInput=$gameInput" `
    "/DVisualCppRuntimeVersion=$($runtimes.VisualCppRuntimeVersion)" "/DGameInputRuntimeVersion=$($runtimes.GameInputRuntimeVersion)" `
    "/DReleaseDir=$out" "/DBuild=$build" "/DProductVersion=$version" (Join-Path $PSScriptRoot 'Personal-Installer.iss') *> $log
if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath $log -Tail 8 | Write-Host; throw "Inno Setup failed. See $log" }

# 4. The manifest (Thwargle's schema 1; his parser takes only digits and dots in the version) and the record of the build.
$setup = Get-Item -LiteralPath (Join-Path $out "ACpp-Setup-v$build.exe")
if ($setup.Length -ge 2GB) { throw 'The installer is 2 GiB or larger: GitHub and the update check refuse it.' }
$sha = (Get-FileHash -LiteralPath $setup.FullName -Algorithm SHA256).Hash
[ordered]@{
    version = $build
    windowsVersion = "$version.$build"
    updates = [ordered]@{ schema = 1; windows = [ordered]@{ file = $setup.Name; bytes = $setup.Length; sha256 = $sha } }
} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $out "$channel.json") -Encoding utf8
[ordered]@{ build = $build; version = $version; channel = $channel; branch = $branch; commit = $commit; tree = $tree; file = $setup.Name; bytes = $setup.Length; sha256 = $sha } |
    ConvertTo-Json | Set-Content -LiteralPath (Join-Path $out 'build.json') -Encoding utf8
Write-Host "Installer: $($setup.FullName)"
Write-Host "Size: $($setup.Length) bytes"
Write-Host "SHA-256: $sha"
Write-Host "Commit: $commit (tree $tree)"
