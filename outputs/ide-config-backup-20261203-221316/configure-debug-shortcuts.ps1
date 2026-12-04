$ErrorActionPreference = 'Stop'
$backupRoot = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\ide-config-backup-20261203-221316'
foreach ($name in @('Test', 'APPA')) {
    $path = 'C:\Users\Administrator\workspaceS32DS.3.5\' + $name + '\Project_Settings\Debugger\' + $name + '_Debug_FLASH_Segger.launch'
    Copy-Item -LiteralPath $path -Destination (Join-Path $backupRoot ($name + '\before-debug-shortcuts.launch'))
    $xml = [xml][IO.File]::ReadAllText($path)
    $fav = $xml.SelectSingleNode('/launchConfiguration/listAttribute[@key="org.eclipse.debug.ui.favoriteGroups"]')
    if (-not $fav) {
        $fav = $xml.CreateElement('listAttribute')
        $fav.SetAttribute('key', 'org.eclipse.debug.ui.favoriteGroups')
        [void]$xml.DocumentElement.AppendChild($fav)
    }
    if (-not $fav.SelectSingleNode('listEntry[@value="org.eclipse.debug.ui.launchGroup.debug"]')) {
        $entry = $xml.CreateElement('listEntry')
        $entry.SetAttribute('value', 'org.eclipse.debug.ui.launchGroup.debug')
        [void]$fav.AppendChild($entry)
    }
    $settings = [Xml.XmlWriterSettings]::new()
    $settings.Encoding = [Text.UTF8Encoding]::new($false)
    $settings.Indent = $true
    $writer = [Xml.XmlWriter]::Create($path, $settings)
    try { $xml.Save($writer) } finally { $writer.Dispose() }
    Write-Output ($name + ': existing Segger Debug_FLASH launch added to Debug favorites; no download started.')
}
