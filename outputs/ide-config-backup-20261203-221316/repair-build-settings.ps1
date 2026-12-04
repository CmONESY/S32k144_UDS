$ErrorActionPreference = 'Stop'
$base = 'com.nxp.s32ds.cle.arm.mbs.arm32.bare'
$nine = $base + '.gnu.9.2'
$compilerRoot = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_v9.2/gcc-9.2-arm32-eabi'
$newlibRoot = $compilerRoot + '/arm-none-eabi/newlib'
$sdkRoot = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1'
$backupRoot = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\ide-config-backup-20261203-221316'

function Set-Option($parent, [string]$superClass, [string]$value, [string]$type) {
    $option = $parent.SelectSingleNode("option[@superClass='$superClass']")
    if (-not $option) {
        $option = $parent.OwnerDocument.CreateElement('option')
        $option.SetAttribute('id', $superClass + '.repair.' + [guid]::NewGuid().ToString('N'))
        $option.SetAttribute('superClass', $superClass)
        [void]$parent.AppendChild($option)
    }
    $option.SetAttribute('valueType', $type)
    $option.SetAttribute('value', $value)
    return $option
}

function Set-Target($parent, [string]$prefix) {
    [void](Set-Option $parent ($prefix + '.mcpu') ($prefix + '.mcpu.cortex-m4') 'enumerated')
    [void](Set-Option $parent ($prefix + '.instructionset') ($prefix + '.instructionset.thumb') 'enumerated')
    [void](Set-Option $parent ($prefix + '.fpu.abi') ($prefix + '.fpu.abi.hard') 'enumerated')
    [void](Set-Option $parent ($prefix + '.fpu.unit') ($prefix + '.fpu.unit.fpv4spd16') 'enumerated')
}

function Save-Xml($xml, [string]$path) {
    $writerSettings = [System.Xml.XmlWriterSettings]::new()
    $writerSettings.Encoding = [System.Text.UTF8Encoding]::new($false)
    $writerSettings.Indent = $true
    $writerSettings.NewLineChars = "`r`n"
    $writer = [System.Xml.XmlWriter]::Create($path, $writerSettings)
    try { $xml.Save($writer) } finally { $writer.Dispose() }
}

foreach ($projectName in @('Test', 'APPA')) {
    $projectRoot = Join-Path 'C:\Users\Administrator\workspaceS32DS.3.5' $projectName
    $cprojectPath = Join-Path $projectRoot '.cproject'
    $xml = [System.Xml.XmlDocument]::new()
    $xml.PreserveWhitespace = $true
    $xml.Load($cprojectPath)

    foreach ($config in $xml.SelectNodes('//cconfiguration')) {
        $buildConfig = $config.SelectSingleNode('storageModule/configuration')
        if (-not $buildConfig) { continue }
        $toolchain = $buildConfig.SelectSingleNode('folderInfo/toolChain')
        $toolchain.SetAttribute('superClass', $nine + '.toolchain')
        $toolchain.SetAttribute('name', 'NXP GCC 9.2 for Arm 32-bit Bare-Metal')

        # 注册为 IDE 支持的工具链，同时明确指定编译器和目标架构。
        foreach ($oldPath in @($toolchain.SelectNodes("option[@superClass='$base.option.compiler.path']"))) {
            [void]$toolchain.RemoveChild($oldPath)
        }
        [void](Set-Option $toolchain ($nine + '.option.compiler.path') $compilerRoot 'string')
        Set-Target $toolchain ($base + '.option.target')
        [void](Set-Option $toolchain ($nine + '.option.target.libraries') ($nine + '.option.target.libraries.newlib_nano_noio') 'enumerated')
        [void](Set-Option $toolchain ($base + '.option.target.sysroot') ('--sysroot="' + $newlibRoot + '"') 'string')
        [void](Set-Option $toolchain ($base + '.option.addtools.printsize') 'true' 'boolean')

        foreach ($tool in $toolchain.SelectNodes('tool')) {
            $super = $tool.GetAttribute('superClass')
            foreach ($kind in @('c.compiler', 'cpp.compiler', 'c.linker', 'cpp.linker')) {
                if ($super -eq ($base + '.tool.' + $kind) -or $super -eq ($nine + '.tool.' + $kind)) {
                    $tool.SetAttribute('superClass', $nine + '.tool.' + $kind)
                }
            }
            $super = $tool.GetAttribute('superClass')
            $kind = $null
            foreach ($candidate in @('c.compiler', 'cpp.compiler', 'c.linker', 'cpp.linker', 'assembler')) {
                if ($super -eq ($base + '.tool.' + $candidate) -or $super -eq ($nine + '.tool.' + $candidate)) { $kind = $candidate }
            }
            if (-not $kind) { continue }
            $targetPrefix = $base + '.tool.' + $kind + '.option.target'
            Set-Target $tool $targetPrefix
            [void](Set-Option $tool ($targetPrefix + '.libraries') ($targetPrefix + '.libraries.newlib_nano_noio') 'enumerated')
            [void](Set-Option $tool ($targetPrefix + '.sysroot') ('--sysroot="' + $newlibRoot + '"') 'string')

            if ($kind -eq 'c.compiler') {
                [void](Set-Option $tool 'gnu.c.compiler.option.optimization.level' 'gnu.c.optimization.level.optimize' 'enumerated')
                [void](Set-Option $tool 'gnu.c.compiler.option.optimization.flags' '-fshort-enums -fno-jump-tables -funsigned-char' 'string')
                [void](Set-Option $tool 'com.freescale.s32ds.cross.gnu.tool.c.compiler.option.optimization.nocommon' 'true' 'boolean')
                [void](Set-Option $tool 'gnu.c.compiler.option.dialect.std' 'gnu.c.compiler.dialect.c99' 'enumerated')
            }
            if ($kind -in @('c.linker', 'cpp.linker')) {
                $language = if ($kind -eq 'c.linker') { 'c' } else { 'cpp' }
                $scriptOption = Set-Option $tool ('com.freescale.s32ds.cross.gnu.tool.' + $language + '.linker.option.scriptfile') '' 'stringList'
                $scriptOption.RemoveAttribute('value')
                foreach ($child in @($scriptOption.ChildNodes)) { [void]$scriptOption.RemoveChild($child) }
                $scriptValue = $xml.CreateElement('listOptionValue')
                $scriptValue.SetAttribute('builtIn', 'false')
                $linkerName = if ($buildConfig.name.EndsWith('_RAM')) { 'S32K144_64_ram.ld' } else { 'S32K144_64_flash.ld' }
                $scriptValue.SetAttribute('value', ('"${ProjDirPath}/Project_Settings/Linker_Files/' + $linkerName + '"'))
                [void]$scriptOption.AppendChild($scriptValue)
            }
        }
        Write-Output ($projectName + ' / ' + $buildConfig.name + ': GCC 9.2, Cortex-M4, Thumb, hard-float, linker selected')
    }
    Save-Xml $xml $cprojectPath

    # 运行库变量不能再解析到 GCC 6.3。
    $prefsPath = Join-Path $projectRoot '.settings\org.eclipse.cdt.core.prefs'
    $prefs = [System.IO.File]::ReadAllText($prefsPath)
    foreach ($config in $xml.SelectNodes('//cconfiguration')) {
        $buildConfig = $config.SelectSingleNode('storageModule/configuration')
        if (-not $buildConfig) { continue }
        $key = 'environment/project/' + $config.id + '/S32DS_ARM32_NEWLIB_DIR/value'
        $pattern = '(?m)^' + [regex]::Escape($key) + '=.*$'
        if ([regex]::IsMatch($prefs, $pattern)) {
            $prefs = [regex]::Replace($prefs, $pattern, [System.Text.RegularExpressions.MatchEvaluator]{ param($match) $key + '=' + $newlibRoot })
        }
    }
    [System.IO.File]::WriteAllText($prefsPath, $prefs, [System.Text.UTF8Encoding]::new($false))

    # SDK 的文档链接使用 Eclipse 资源路径变量，与 C 编译器的 -I 宏不同。
    $projectPath = Join-Path $projectRoot '.project'
    $projectXml = [System.Xml.XmlDocument]::new()
    $projectXml.PreserveWhitespace = $true
    $projectXml.Load($projectPath)
    $variableList = $projectXml.SelectSingleNode('/projectDescription/variableList')
    if (-not $variableList) {
        $variableList = $projectXml.CreateElement('variableList')
        [void]$projectXml.DocumentElement.AppendChild($variableList)
    }
    $sdkVariable = $variableList.SelectSingleNode('variable[name="s32sdk_s32k1xx_rtm_401"]')
    if (-not $sdkVariable) {
        $sdkVariable = $projectXml.CreateElement('variable')
        $variableName = $projectXml.CreateElement('name')
        $variableName.InnerText = 's32sdk_s32k1xx_rtm_401'
        [void]$sdkVariable.AppendChild($variableName)
        [void]$sdkVariable.AppendChild($projectXml.CreateElement('value'))
        [void]$variableList.AppendChild($sdkVariable)
    }
    $sdkVariable.SelectSingleNode('value').InnerText = 'file:/' + $sdkRoot
    Save-Xml $projectXml $projectPath

    # 用户业务源码和 Flash 链接脚本必须与修复前保持字节一致。
    $hashes = Get-Content (Join-Path $backupRoot ($projectName + '\source-hashes.json')) -Raw | ConvertFrom-Json
    foreach ($sourceHash in $hashes) {
        if ((Get-FileHash -LiteralPath $sourceHash.Path).Hash -ne $sourceHash.Hash) { throw ('Source changed: ' + $sourceHash.Path) }
    }
}
Write-Output 'Both project settings repaired; application sources and Flash linker scripts unchanged.'
