$ErrorActionPreference = 'Stop'
$workspace = 'C:\Users\Administrator\workspaceS32DS.3.5'
$backup = Join-Path $workspace 'Test\outputs\ide-config-backup-20261203-221316\sdk-layout'
$sdkName = 'S32K144_SDK_4.0.1'
New-Item -ItemType Directory -Path $backup -Force | Out-Null
foreach ($name in @('Test', 'APPA')) {
    $project = Join-Path $workspace $name
    $sdk = [IO.Path]::GetFullPath((Join-Path $project 'SDK'))
    $destination = [IO.Path]::GetFullPath((Join-Path $sdk $sdkName))
    if (-not $destination.StartsWith($sdk + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'SDK destination outside project' }
    $projectBackup = Join-Path $backup $name
    New-Item -ItemType Directory -Path $projectBackup -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $project '.cproject') -Destination $projectBackup
    Copy-Item -LiteralPath (Join-Path $project '.project') -Destination $projectBackup
    Copy-Item -LiteralPath (Join-Path $project '.settings') -Destination $projectBackup -Recurse
    # 移动前逐个记录 SDK 文件内容，移动后检查没有丢失或改写。
    $hashes = @(Get-ChildItem -LiteralPath $sdk -File -Recurse | ForEach-Object {
        $relative = $_.FullName.Substring($sdk.Length + 1)
        $newRelative = if ($relative.StartsWith($sdkName + '\')) { $relative } else { $sdkName + '\' + $relative }
        [pscustomobject]@{Old=$relative; New=$newRelative; Hash=(Get-FileHash -LiteralPath $_.FullName).Hash}
    })
    $hashes | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $projectBackup 'sdk-hashes.json') -Encoding utf8
    New-Item -ItemType Directory -Path $destination -Force | Out-Null
    foreach ($directoryName in @('platform', 'rtos')) {
        $source = [IO.Path]::GetFullPath((Join-Path $sdk $directoryName))
        $target = [IO.Path]::GetFullPath((Join-Path $destination $directoryName))
        if (-not $source.StartsWith($sdk + '\', [StringComparison]::OrdinalIgnoreCase) -or -not $target.StartsWith($destination + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'SDK move escaped expected directory' }
        if (Test-Path -LiteralPath $source) {
            if (Test-Path -LiteralPath $target) { throw ('Refusing to merge existing SDK folders: ' + $target) }
            Move-Item -LiteralPath $source -Destination $target
        }
    }
    $path = Join-Path $project '.cproject'
    $data = [IO.File]::ReadAllText($path)
    $data = $data.Replace('SDK/platform', ('SDK/' + $sdkName + '/platform')).Replace('SDK/rtos', ('SDK/' + $sdkName + '/rtos'))
    [IO.File]::WriteAllText($path, $data, [Text.UTF8Encoding]::new($false))
    $prefsPath = Join-Path $project '.settings\com.nxp.s32ds.cle.ide.sdk.attached.sdks.data.prefs'
    $data = [IO.File]::ReadAllText($prefsPath)
    $data = $data.Replace('targetFolder path\="SDK"', ('targetFolder path\="SDK/' + $sdkName + '"'))
    [IO.File]::WriteAllText($prefsPath, $data, [Text.UTF8Encoding]::new($false))
    foreach ($item in $hashes) {
        if ((Get-FileHash -LiteralPath (Join-Path $sdk $item.New)).Hash -ne $item.Hash) { throw ('SDK content changed: ' + $item.New) }
    }
    Write-Output ($name + ': SDK layout normalized, ' + $hashes.Count + ' file hashes unchanged.')
}
