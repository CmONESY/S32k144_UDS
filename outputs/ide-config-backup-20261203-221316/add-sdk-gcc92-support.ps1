$ErrorActionPreference = 'Stop'
$path = 'D:\S32kDesignStudio\S32DS\software\S32SDK_S32K1XX_RTM_4.0.1\S32DS\itm\tpl.sdk.s32k1xx.4_0_1.xml'
$backup = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\ide-config-backup-20261203-221316\sdk-template-before-gcc92.xml'
Copy-Item -LiteralPath $path -Destination $backup
$xml = [xml][IO.File]::ReadAllText($path)
$sdk = $xml.SelectSingleNode('/sdks/sdk')
$base = 'com.nxp.s32ds.cle.arm.mbs.arm32.bare'
$nine = $base + '.gnu.9.2'
if ($sdk.SelectSingleNode('toolchain[@id="' + $nine + '.toolchain"]')) { throw 'GCC9.2 SDK entry already exists' }
$fragment = $sdk.SelectSingleNode('fragments/fragment[@id="gcc_options"]').CloneNode($true)
$fragment.SetAttribute('id', 'gcc92_options')
$fragment.SetAttribute('name', 'gcc92_options')
foreach ($attribute in $fragment.SelectNodes('.//@*')) {
    $attribute.Value = $attribute.Value.Replace($base + '.option.target.libraries', $nine + '.option.target.libraries')
}
[void]$sdk.SelectSingleNode('fragments').AppendChild($fragment)
$generic = $xml.CreateElement('toolchain')
$generic.SetAttribute('alias', 'GCC 9.2 Appl')
$generic.SetAttribute('id', $nine + '.toolchain')
$ref = $xml.CreateElement('fragmentRef')
$ref.SetAttribute('id', 'gcc92_options')
[void]$generic.AppendChild($ref)
foreach ($old in @($sdk.SelectNodes('toolchain'))) {
    if (-not $old.id.StartsWith($base + '.toolchain.')) { continue }
    $copy = $old.CloneNode($true)
    $copy.SetAttribute('id', $copy.id.Replace($base + '.toolchain.', $nine + '.toolchain.'))
    $copy.SetAttribute('alias', $copy.alias.Replace('(GCC)', '(GCC 9.2)'))
    $copy.SelectSingleNode('fragmentRef').SetAttribute('id', 'gcc92_options')
    [void]$sdk.AppendChild($copy)
    foreach ($linker in $old.SelectNodes('linkerFile')) { [void]$generic.AppendChild($linker.CloneNode($true)) }
}
[void]$sdk.AppendChild($generic)
$settings = [Xml.XmlWriterSettings]::new()
$settings.Encoding = [Text.UTF8Encoding]::new($false)
$settings.Indent = $true
$writer = [Xml.XmlWriter]::Create($path, $settings)
try { $xml.Save($writer) } finally { $writer.Dispose() }
Write-Output 'Added five GCC9.2 SDK toolchain descriptors and matching library options; original GCC entries retained.'
