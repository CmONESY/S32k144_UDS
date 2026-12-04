$ErrorActionPreference = 'Stop'
$path = 'C:\Users\Administrator\workspaceS32DS.3.5\.metadata\.plugins\org.eclipse.core.runtime\.settings\org.eclipse.core.variables.prefs'
$backup = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\ide-config-backup-20261203-221316\core-variables-before-sdk.prefs'
Copy-Item -LiteralPath $path -Destination $backup
$text = [IO.File]::ReadAllText($path)
$variables = [ordered]@{
    'S32SDK_S32K1xx_RTM_4.0.1' = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1'
    'S32SDK_S32K1xx_RTM_4.0.1_EXAMPLES' = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1/examples'
    'S32SDK_S32K1xx_RTM_4.0.1_PEX_MIGRATION_SCRIPT' = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1/tools/wizard_data/S32_DS_Integration/S32K1xx/gen_s32ct/gen_s32ct.exe'
}
if (-not $text.Contains('</valueVariables>')) { throw 'Unexpected Eclipse variables format' }
foreach ($name in $variables.Keys) {
    if ($text.Contains('name\="' + $name + '"')) { throw ('Variable already exists: ' + $name) }
    $value = $variables[$name].Replace(':', '\:')
    $node = '<valueVariable description\="S32K1xx SDK location" name\="' + $name + '" readOnly\="false" value\="' + $value + '"/>\r\n'
    $text = $text.Replace('</valueVariables>', ($node + '</valueVariables>'))
}
[IO.File]::WriteAllText($path, $text, [Text.UTF8Encoding]::new($false))
Write-Output 'Restored the three missing SDK Eclipse path variables; existing debugger variables preserved.'
