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

package com.zalith.pcl.bridge;

import android.content.Context;

import androidx.annotation.Keep;

@Keep
public final class ZLBridge {
    //AWT
    public static final int EVENT_TYPE_CHAR = 1000;
    public static final int EVENT_TYPE_CURSOR_POS = 1003;
    public static final int EVENT_TYPE_KEY = 1005;
    public static final int EVENT_TYPE_MOUSE_BUTTON = 1006;

    public static void sendKey(char keychar, int keycode) {
        // TODO: Android -> AWT keycode mapping
        sendInputData(EVENT_TYPE_KEY, (int) keychar, keycode, 1, 0);
        sendInputData(EVENT_TYPE_KEY, (int) keychar, keycode, 0, 0);
    }

    public static void sendKey(char keychar, int keycode, int state) {
        // TODO: Android -> AWT keycode mapping
        sendInputData(EVENT_TYPE_KEY, (int) keychar, keycode, state, 0);
    }

    public static void sendChar(char keychar){
        sendInputData(EVENT_TYPE_CHAR, (int) keychar, 0, 0, 0);
    }

    public static void sendMousePress(int awtButtons, boolean isDown) {
        sendInputData(EVENT_TYPE_MOUSE_BUTTON, awtButtons, isDown ? 1 : 0, 0, 0);
    }

    public static void sendMousePress(int awtButtons) {
        sendMousePress(awtButtons, true);
        sendMousePress(awtButtons, false);
    }

    public static void sendMousePos(int x, int y) {
        sendInputData(EVENT_TYPE_CURSOR_POS, x, y, 0, 0);
    }

    //Game
    @Keep public static native void initializeGameExitHook();
    @Keep public static native void setupExitMethod(Context context);

    //Launch
    @Keep public static native void setLdLibraryPath(String ldLibraryPath);
    @Keep public static native boolean dlopen(String libPath);

    /** 上一次 dlopen 的结果/失败原因（诊断用）。 */
    @Keep public static native String getLastDlopenError();

    /**
     * 在 JVM 创建前切换 libc locale。
     *
     * JDK 18 以后 sun.jnu.encoding 由进程 locale 决定且 -D 覆盖无效；不切到
     * UTF-8 时，中文存档名会让 File.toPath() 抛 InvalidPathException。
     * 返回应用的 locale 与 nl_langinfo 的解析情况（诊断用）。
     */
    @Keep public static native String setLocale(String locale);

    /**
     * 让 SDL3 认为 main 已就绪。
     *
     * Cleanroom 通过 LWJGL 直接调用 SDL_InitSubSystem(SDL_INIT_VIDEO)，但它的入口
     * 不经过 SDL_main 包装，SDL 会报
     * "Application didn't initialize properly, did you include SDL_main.h..."。
     * 这里补调 SDL_SetMainReady()，再补一次 SDL_Init(0) 初始化 SDL 的线程/TLS
     * 系统（否则 SDL_GetCurrentThread() 返回 NULL，后续 SDL 调用会 SIGSEGV）。
     *
     * @return SDL_Init(0) 是否成功
     */
    @Keep public static native boolean sdlSetMainReady();

    //Render
    @Keep public static native void setupBridgeWindow(Object surface);
    @Keep public static native void releaseBridgeWindow();
    @Keep public static native void moveWindow(int xOffset, int yOffset);
    @Keep public static native int[] renderAWTScreenFrame();

    //Input
    @Keep public static native void sendInputData(int type, int i1, int i2, int i3, int i4);
    @Keep public static native void clipboardReceived(String data, String mimeTypeSub);

    //Utils
    @Keep public static native int chdir(String path);

    //Narrator (flite)
    /**
     * 返回当前（Dalvik/ART）JavaVM 指针，供游戏 JVM 侧原生代码经环境变量 attach 回安卓运行时
     */
    @Keep
    public static native long getJavaVMPointer();

    /**
     * 为对象创建全局引用并以十六进制字符串返回其地址，配合 {@link #getJavaVMPointer()} 注入环境变量
     */
    @Keep
    public static native String jObjectToString(Object object);

    static {
        NativeLibraryLoader.loadExitHookLib();
        NativeLibraryLoader.loadPojavLib();
        NativeLibraryLoader.loadPojavAWTLib();
    }
}
