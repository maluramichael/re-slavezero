# Release: puts the tag v<version of CMakeLists.txt> on the pushed master and pushes it. .github/workflows/build.yml
# builds from exactly that commit and makes the GitHub release with tools/release-notes.md.
#   pwsh -File tools/release.ps1 [-DryRun]
param([switch]$DryRun)
$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $PSScriptRoot)
$version = [regex]::Match((Get-Content -Raw CMakeLists.txt), 'project\(slavezero VERSION ([0-9.]+)').Groups[1].Value
if (-not $version) { throw "no version in CMakeLists.txt" }
$tag = "v$version"
if (git status --porcelain --untracked-files=no) { throw "work tree not clean: commit first" }
git fetch -q origin
if ((git rev-parse HEAD) -ne (git rev-parse origin/master)) { throw "HEAD is not origin/master: push or pull first" }
if (git tag -l $tag) { throw "tag $tag exists: raise the version in CMakeLists.txt" }
if ($DryRun) { Write-Host "would tag $(git rev-parse --short HEAD) as $tag and push it to origin"; return }
git tag -a $tag -m "re-slavezero $version"
git push origin $tag
if ($LASTEXITCODE -ne 0) { throw "tag $tag not pushed" }
Write-Host "pushed $tag; GitHub builds and releases it: gh run list --workflow build.yml --limit 1"
