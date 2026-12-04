$ErrorActionPreference = 'Stop'
$backupRoot = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\ide-config-backup-20261203-221316'
foreach ($projectName in @('Test', 'APPA')) {
    $path = Join-Path ('C:\Users\Administrator\workspaceS32DS.3.5\' + $projectName) '.cproject'
    Copy-Item -LiteralPath $path -Destination (Join-Path $backupRoot ($projectName + '\before-toolchain-id.cproject'))
    $xml = [xml][IO.File]::ReadAllText($path)
    foreach ($toolchain in $xml.SelectNodes('//folderInfo/toolChain')) {
        # NXP 的版本检查读取实例 ID，必须与已选 GCC9.2 的 superclass 一致。
        $oldId = $toolchain.GetAttribute('id')
        $newId = $oldId.Replace('com.nxp.s32ds.cle.arm.mbs.arm32.bare.toolchain', 'com.nxp.s32ds.cle.arm.mbs.arm32.bare.gnu.9.2.toolchain')
        if ($newId -eq $oldId) { throw ('Unexpected toolchain ID: ' + $oldId) }
        $toolchain.SetAttribute('id', $newId)
        if ($toolchain.superClass -ne 'com.nxp.s32ds.cle.arm.mbs.arm32.bare.gnu.9.2.toolchain') { throw 'Unexpected superclass' }
        Write-Output ($projectName + ': ' + $newId)
    }
    $settings = [Xml.XmlWriterSettings]::new()
    $settings.Encoding = [Text.UTF8Encoding]::new($false)
    $settings.Indent = $true
    $settings.NewLineChars = "`r`n"
    $writer = [Xml.XmlWriter]::Create($path, $settings)
    try { $xml.Save($writer) } finally { $writer.Dispose() }
    $hashes = Get-Content -LiteralPath (Join-Path $backupRoot ($projectName + '\source-hashes.json')) -Raw | ConvertFrom-Json
    foreach ($item in $hashes) {
        if ((Get-FileHash -LiteralPath $item.Path).Hash -ne $item.Hash) { throw ('Source changed: ' + $item.Path) }
    }
}
