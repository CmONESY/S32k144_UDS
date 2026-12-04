# Findings & Decisions

## Requirements
-

## Research Findings
-

## Technical Decisions
| Decision | Rationale |
|----------|-----------|

## Issues Encountered
| Issue | Resolution |
|-------|------------|

## Resources
-

最新截图无头文件编译错误，11条均为Toolchain Version marker。Test/APPA四配置均引用旧arm32.bare工具链定义，compiler.path指向GCC6.3；IDE含gnu9.2/10.2插件。错误文案来自com.nxp.s32ds.ext.ide.core的ToolChainVersionValidationMarker。Migrate无可用方案。SDK目录修改与版本标记独立。

最终版本标记根因：NXP checker 不是检查所选 superclass/实际 GCC 版本，而是检查 toolChain.getBaseId() 的旧前缀。已将两个工程各四配置的 toolChain 实例 ID 更新为 gnu.9.2.toolchain 前缀。GCC9.2 superclass、实际编译参数与运行库已验证。checker 不自动删除已存在的旧 marker；需清除过期诊断后触发项目检查确认不再出现。配置备份包含 before-toolchain-id.cproject。

SDK Page getUndefinedSdksByProject 会以 ProjectCompatibleSdksFilter 过滤 SDK。原 SDK tpl 仅有 bare.toolchain.debug/debug.ram/release/release.ram，未登记 gnu.9.2。已备份 installed tpl.sdk.s32k1xx.4_0_1.xml 后添加五个 GNU9.2 条目及对应 newlib option id；驱动代码不变。SDK Reload 尚报 name/version changed，需要重启使模板缓存重载。新建 ppp 的 SDK id 同样为 S32K144_SDK_4.0.1_PATH，因此不能把 dotted id 误改成 underscore（仅 Eclipse pathvariable 名称使用 underscore）。

烧录续查：Test编译通过，但IDE报Starting J-Link GDB Server timed out。当前探针USB\VID_1366&PID_0101\000150711684，Segger驱动2.70.8.0。独立V6.42a和已安装V6.40b都卡在Connecting to J-Link，尚未到SWD/Flash阶段。停止诊断后仅对该探针执行pnputil /restart-device成功；随后原探针变为PHANTOM，当前USB报未知USB设备（设备描述符请求失败，VID0000 PID0002）。需要物理拔插探针USB重新上电，必要时换线/直连口。未更改C/LD，未下载或擦写。

扩展坞续查：用户确认直连可烧录，需保留4个外设的扩展坞方案。当前J-Link已枚举为VID1366 PID0105复合设备，位于VID1A86 PID8095通用USB集线器下。V6.42a已能打开探针、读取V9.70/SN150711684和目标电压3.24~3.26V；1000kHz连接目标CPU时USB传输超时，100kHz仍Requested4bytes received0。降低SWD速度未解决，不能认定单纯SWD时钟问题；仍需扩展坞独立供电/其余外设/仅保留JLink的对照。未修改工程或擦写。
