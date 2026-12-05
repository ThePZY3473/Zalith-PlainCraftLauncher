/*
 * Zalith Launcher 2
 * Copyright (C) 2025-2026 MovTery <movtery228@qq.com> and contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/gpl-3.0.txt>.
 */

package com.zalith.pcl.game.renderer

import com.zalith.pcl.game.plugin.Plugin
import com.zalith.pcl.game.renderer.config.GlobalRendererConfigStore
import com.zalith.pcl.game.renderer.config.VersionRendererConfigStore
import com.zalith.pcl.game.renderer.config.resolveRendererConfig
import com.zalith.pcl.game.version.installed.Version
import com.zalith.pcl.game.version.mod.LocalMod
import com.zalith.pcl.game.version.mod.isEnabled
import com.zalith.pcl.path.PathManager
import com.zalith.pcl.utils.logging.Logger

private const val TAG = "SimpleFPEWrapper"

/**
 * @return 获取 SimpleFPEWrapper 原生库的绝对路径
 */
fun getSfpewLibraryPath(): String = "${PathManager.DIR_NATIVE_LIB}/libSimpleFPEWrapper.so"

/**
 * @return 判断启动 [version] 时是否已为 [renderer] 配置 SFPEW
 *
 * 渲染器配置规范里声明了 SFPEW 开关（[com.zalith.pcl.game.renderer.config.ConfigTarget.SfpewLayer]）
 * 时以它为准；未声明时回落到插件的版本级设置或渲染器默认值。
 */
fun isSfpewConfiguredFor(renderer: RendererInterface, version: Version): Boolean {
    val configured = (renderer as? ConfigurableRenderer)?.loadSfpewLayerOverride(version)
    if (configured != null) return configured

    return if (renderer is Plugin) {
        version.isSfpewPluginLayerEnabled()
    } else {
        renderer.supportsSfpewByDefault()
    }
}

/**
 * 读取渲染器配置里的 SFPEW 开关（全局配置 + 当前版本覆盖）。
 * @return 渲染器配置规范未声明该项时返回 `null`
 */
private fun ConfigurableRenderer.loadSfpewLayerOverride(version: Version): Boolean? {
    val rendererId = getUniqueIdentifier()
    GlobalRendererConfigStore.migrateLegacy(rendererId, legacyConfigKeys)
    // 只有当前版本确实使用这个渲染器时，版本级配置才生效
    val versionStore = if (version.getVersionConfig().renderer == rendererId) {
        VersionRendererConfigStore(version.getVersionPath(), Renderers.getLegacyRendererIds())
    } else {
        null
    }
    return resolveRendererConfig(rendererId, configSpec, versionStore).sfpewLayerEnabled
}

/**
 * 判断启动 [version] 时是否应启用 SFPEW
 *
 * 版本中存在 FPE 模拟模组时禁用兼容层，避免功能冲突
 */
fun isSfpewEnabledFor(renderer: RendererInterface, version: Version): Boolean =
    !version.fpeEmulatorModDetected && isSfpewConfiguredFor(renderer, version)

/**
 * 检测 [mods] 中已启用的 FPE 模拟模组
 * @return 检测到至少一个已启用的 FPE 模拟模组时返回 `true`
 */
fun detectFpeEmulatorMods(mods: List<LocalMod>): Boolean {
    val fpeEmulatorModIds = setOf("angelica", "actinium")

    val detectedIds = mods.filter {
        it.file.isEnabled() && it.id in fpeEmulatorModIds
    }.mapTo(mutableSetOf()) { it.id }

    if (detectedIds.isNotEmpty()) {
        Logger.info(
            TAG,
            "FPE emulator mod detected (${detectedIds.joinToString()}), compatibility layer disabled"
        )
    }
    return detectedIds.isNotEmpty()
}