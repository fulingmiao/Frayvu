# Both applications use the same native artwork and ICO renderer.
param([string]$Out = "$PSScriptRoot\..\src\app.ico", [string]$TestBinary)
$ErrorActionPreference='Stop'
& (Join-Path $PSScriptRoot '..\..\QingFrame\tools\icon.ps1') -Live -TestBinary $TestBinary -Output $Out
