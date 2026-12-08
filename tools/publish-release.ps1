param(
    [Parameter(Mandatory)][ValidateSet('Release','Nightly')][string]$Channel,
    [string]$BuildDate='',
    [string]$ReleaseTag='',
    [string]$BuildDirectory='build',
    [switch]$CheckOnly,
    [switch]$Draft
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$false
. (Join-Path $PSScriptRoot 'release-common.ps1')
$info=Get-ReleaseInfo $Channel $BuildDate
$repo='YozoraTempest/EU4-Unicode-Patch'

$updates=''
if ($Channel -eq 'Release') {
    if ($ReleaseTag -cne $info.Tag) { throw "Release tag must be $($info.Tag) for VERSION $($info.Version)." }
    & git -C $releaseProjectRoot merge-base --is-ancestor $info.SourceCommit origin/main
    if ($LASTEXITCODE -ne 0) { throw 'Release source commit must be in the main branch history.' }
    $changelog=[IO.File]::ReadAllText((Join-Path $releaseProjectRoot 'CHANGELOG.md'))
    $section=[regex]::Match($changelog,'(?ms)^## '+[regex]::Escape($info.Version)+'\s*\r?\n(.*?)(?=^## |\z)')
    if (!$section.Success) { throw 'Add this version to CHANGELOG.md before releasing.' }
    $updates=$section.Groups[1].Value.Trim()+"`n`n"
}

function Get-GitHubObject([string]$Endpoint) {
    $response=& gh api "repos/$repo/$Endpoint" 2>&1
    if ($LASTEXITCODE -ne 0) {
        if (($response -join "`n") -match '\(HTTP 404\)') { return $null }
        throw "GitHub API failed: $response"
    }
    return ($response -join "`n" | ConvertFrom-Json)
}
$tag=Get-GitHubObject "git/ref/tags/$($info.Tag)"
if ($Channel -eq 'Release' -and !$tag) { throw "Push the $($info.Tag) tag before releasing." }
if ($tag) {
    $object=$tag.object
    while ($object.type -eq 'tag') { $object=(Get-GitHubObject "git/tags/$($object.sha)").object }
    if ($object.type -ne 'commit' -or $object.sha -ne $info.SourceCommit) { throw 'Existing tag points to a different source commit.' }
}
$release=Get-GitHubObject "releases/tags/$($info.Tag)"
if ($release -and !$release.draft) {
    $expectedAssets=@($info.PlayerPackage,$info.FontPackage,$info.LinuxPackage,'SHA256SUMS.txt') | Sort-Object
    if (!$tag -or [bool]$release.prerelease -ne ($Channel -eq 'Nightly') -or
        (@($release.assets.name | Sort-Object) -join ',') -cne ($expectedAssets -join ',')) {
        throw 'Existing published release does not match the expected channel or assets.'
    }
    if ($env:GITHUB_OUTPUT) { "skip=true" | Add-Content -LiteralPath $env:GITHUB_OUTPUT }
    Write-Output "Already published: $($release.html_url)"
    exit 0
}
if ($Channel -eq 'Release') {
    $latest=Get-GitHubObject 'releases/latest'
    if ($latest -and $latest.tag_name -match '^v([0-9]+\.[0-9]+\.[0-9]+)$' -and
        [version]$info.Version -le [version]$Matches[1]) { throw 'Formal release version must increase.' }
}
if ($env:GITHUB_OUTPUT) { "skip=false" | Add-Content -LiteralPath $env:GITHUB_OUTPUT }
if ($CheckOnly) { exit 0 }

Assert-CleanCheckout
$root=Get-BuildRoot $BuildDirectory
$package=Get-Content -LiteralPath (Join-Path $root 'package-info.json') -Raw | ConvertFrom-Json
if ($package.Tag -ne $info.Tag -or $package.SourceCommit -ne $info.SourceCommit) { throw 'Package does not match this release.' }
& (Join-Path $PSScriptRoot 'test-package.ps1') -BuildDirectory $BuildDirectory
$dist=Join-Path $releaseProjectRoot 'dist'
$linuxSource=Join-Path $dist 'EU4UnicodePatch-Linux-Augustus.zip'
$linuxInfo=Get-Content -LiteralPath (Join-Path $dist 'linux-build-info.json') -Raw | ConvertFrom-Json
if ($linuxInfo.source_commit -ne $info.SourceCommit -or
    $linuxInfo.package_sha256 -ne (Get-Sha256 $linuxSource)) {
    throw 'Linux package must be built and tested from the same source commit.'
}
$linuxArchive=Join-Path $dist $info.LinuxPackage
Copy-Item -LiteralPath $linuxSource -Destination $linuxArchive -Force
[IO.File]::WriteAllText((Join-Path $dist 'SHA256SUMS.txt'),
    "$(Get-Sha256 (Join-Path $dist $info.PlayerPackage))  $($info.PlayerPackage)`n"+
    "$(Get-Sha256 (Join-Path $dist $info.FontPackage))  $($info.FontPackage)`n"+
    "$(Get-Sha256 $linuxArchive)  $($info.LinuxPackage)`n",[Text.UTF8Encoding]::new($false))
$channelNote=if ($Channel -eq 'Nightly') { "Nightly 测试版，构建日期：$($info.BuildDate)（北京时间）。`n`n" } else { '' }
$notes=$channelNote+$updates+@"
适用：EU4 1.37.5.0 Inca / Windows x64，以及使用 Steam Linux Runtime 3.0 (sniper) 的原生 Linux x86_64。

安装：退出游戏，将对应平台的主包全部解压到游戏根目录。Linux 包已包含 Augustus-Launcher；Windows 主包适用于 eu4.exe。补丁优先使用系统字体。

限制：图集和排版缓存有内存上限；字体覆盖取决于系统或可选字库；是否允许输入换行由游戏或模组控件决定。

提交：[$($info.SourceCommit.Substring(0,7))](https://github.com/$repo/commit/$($info.SourceCommit))

作者：VulonLok · [QQ 交流群](https://qm.qq.com/q/Csnqqd8rUO)
"@
if ($Channel -eq 'Release') { $notes=$updates.Trim()+"`n" }
$notesFile=Join-Path $root 'release-notes.md'
[IO.File]::WriteAllText($notesFile,$notes,[Text.UTF8Encoding]::new($false))
if (!$release) {
    $arguments=@('release','create',$info.Tag,'--repo',$repo,'--target',$info.SourceCommit,'--draft','--title',"EU4 Unicode Patch $($info.Tag)",'--notes-file',$notesFile,'--latest=false')
    if ($Channel -eq 'Nightly') { $arguments+='--prerelease' } else { $arguments+='--verify-tag' }
    & gh @arguments
    if ($LASTEXITCODE -ne 0) { throw 'Cannot create draft release.' }
} else {
    & gh release edit $info.Tag --repo $repo --notes-file $notesFile
    if ($LASTEXITCODE -ne 0) { throw 'Cannot update draft release notes.' }
}
$assets=@(@($info.PlayerPackage,$info.FontPackage,$info.LinuxPackage,'SHA256SUMS.txt') | ForEach-Object { Join-Path $dist $_ })
& gh release upload $info.Tag @assets --repo $repo --clobber
if ($LASTEXITCODE -ne 0) { throw 'Draft release asset upload failed.' }
if ($Draft) {
    Write-Output "Prepared release draft $($info.Tag) with Windows and Linux player packages."
    exit 0
}
$arguments=@('release','edit',$info.Tag,'--repo',$repo,'--draft=false')
if ($Channel -eq 'Nightly') { $arguments+=@('--prerelease','--latest=false') } else { $arguments+=@('--prerelease=false','--latest') }
& gh @arguments
if ($LASTEXITCODE -ne 0) { throw 'Cannot publish release.' }
$url="https://github.com/$repo/releases/tag/$($info.Tag)"
if ($env:GITHUB_STEP_SUMMARY) { "[$($info.Tag)]($url)" | Add-Content -LiteralPath $env:GITHUB_STEP_SUMMARY }
Write-Output $url
