#include <android/log.h>
#include <jni.h>
#include <dlfcn.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "logger/logger.h"

#include "utils.h"

typedef int (*Main_Function_t)(int, char**);
typedef void (*android_update_LD_LIBRARY_PATH_t)(char*);

long shared_awt_surface;

char** convert_to_char_array(JNIEnv *env, jobjectArray jstringArray) {
	int num_rows = (*env)->GetArrayLength(env, jstringArray);
	char **cArray = (char **) malloc(num_rows * sizeof(char*));
	jstring row;
	
	for (int i = 0; i < num_rows; i++) {
		row = (jstring) (*env)->GetObjectArrayElement(env, jstringArray, i);
		cArray[i] = (char*)(*env)->GetStringUTFChars(env, row, 0);
    }
	
    return cArray;
}

jobjectArray convert_from_char_array(JNIEnv *env, char **charArray, int num_rows) {
	jobjectArray resultArr = (*env)->NewObjectArray(env, num_rows, (*env)->FindClass(env, "java/lang/String"), NULL);
	jstring row;
	
	for (int i = 0; i < num_rows; i++) {
		row = (jstring) (*env)->NewStringUTF(env, charArray[i]);
		(*env)->SetObjectArrayElement(env, resultArr, i, row);
    }

	return resultArr;
}

void free_char_array(JNIEnv *env, jobjectArray jstringArray, const char **charArray) {
	int num_rows = (*env)->GetArrayLength(env, jstringArray);
	jstring row;
	
	for (int i = 0; i < num_rows; i++) {
		row = (jstring) (*env)->GetObjectArrayElement(env, jstringArray, i);
		(*env)->ReleaseStringUTFChars(env, row, charArray[i]);
	}
}

jstring convertStringJVM(JNIEnv* srcEnv, JNIEnv* dstEnv, jstring srcStr) {
    if (srcStr == NULL) {
        return NULL;
    }
    
    const char* srcStrC = (*srcEnv)->GetStringUTFChars(srcEnv, srcStr, 0);
    jstring dstStr = (*dstEnv)->NewStringUTF(dstEnv, srcStrC);
	(*srcEnv)->ReleaseStringUTFChars(srcEnv, srcStr, srcStrC);
    return dstStr;
}

JNIEXPORT jlong JNICALL Java_android_view_Surface_nativeGetBridgeSurfaceAWT(JNIEnv *env, jclass clazz) {
	return (jlong) shared_awt_surface;
}

JNIEXPORT jint JNICALL Java_android_os_OpenJDKNativeRegister_nativeRegisterNatives(JNIEnv *env, jclass clazz, jstring registerSymbol) {
	const char *register_symbol_c = (*env)->GetStringUTFChars(env, registerSymbol, 0);
	void *symbol = dlsym(RTLD_DEFAULT, register_symbol_c);
	if (symbol == NULL) {
		printf("dlsym %s failed: %s\n", register_symbol_c, dlerror());
		return -1;
	}
	
	int (*registerNativesForClass)(JNIEnv*) = symbol;
	int result = registerNativesForClass(env);
	(*env)->ReleaseStringUTFChars(env, registerSymbol, register_symbol_c);
	
	return (jint) result;
}

JNIEXPORT void JNICALL Java_com_zalith_pcl_bridge_ZLBridge_setLdLibraryPath(JNIEnv *env, jclass clazz, jstring ldLibraryPath) {
	// jclass exception_cls = (*env)->FindClass(env, "java/lang/UnsatisfiedLinkError");
	
	android_update_LD_LIBRARY_PATH_t android_update_LD_LIBRARY_PATH;
	
	void *libdl_handle = dlopen("libdl.so", RTLD_LAZY);
	void *updateLdLibPath = dlsym(libdl_handle, "android_update_LD_LIBRARY_PATH");
	if (updateLdLibPath == NULL) {
		updateLdLibPath = dlsym(libdl_handle, "__loader_android_update_LD_LIBRARY_PATH");
		if (updateLdLibPath == NULL) {
			char *dl_error_c = dlerror();
			LOG_TO_E("Error getting symbol android_update_LD_LIBRARY_PATH: %s", dl_error_c);
			// (*env)->ThrowNew(env, exception_cls, dl_error_c);
		}
	}
	
	android_update_LD_LIBRARY_PATH = (android_update_LD_LIBRARY_PATH_t) updateLdLibPath;
	const char* ldLibPathUtf = (*env)->GetStringUTFChars(env, ldLibraryPath, 0);
	android_update_LD_LIBRARY_PATH(ldLibPathUtf);
	(*env)->ReleaseStringUTFChars(env, ldLibraryPath, ldLibPathUtf);
}

// JDK 18 以后 sun.jnu.encoding 只读，由进程 locale 决定；-D 覆盖无效。
// Android 进程默认没有 locale，bionic 回落到 C，非 ASCII 路径（中文存档名）
// 会在 UnixPath.encode 里抛 InvalidPathException。这里在 JVM 创建前真正
// 切换 libc locale，并把 nl_langinfo 的解析情况一并带回 Java 侧便于排查。
//
// 返回值："locale=<请求>; applied=<实际>; nl_langinfo=<found|missing>; codeset=<值>"
JNIEXPORT jstring JNICALL Java_com_zalith_pcl_bridge_ZLBridge_setLocale(JNIEnv *env, jclass clazz, jstring localeName) {
	const char *nameUtf = (*env)->GetStringUTFChars(env, localeName, 0);
	const char *applied = setlocale(LC_ALL, nameUtf);
	char appliedCopy[128];
	appliedCopy[0] = '\0';
	if (applied != NULL) snprintf(appliedCopy, sizeof(appliedCopy), "%s", applied);

	// CODESET = 14（与 bionic 的 _NL_CTYPE_CODESET_NAME 一致）。
	typedef char* (*nl_langinfo_t)(int);
	nl_langinfo_t langinfo = (nl_langinfo_t) dlsym(RTLD_DEFAULT, "nl_langinfo");
	const char *codeset = "n/a";
	if (langinfo != NULL) {
		char *value = langinfo(14);
		if (value != NULL && value[0] != '\0') codeset = value;
	}

	char buffer[512];
	snprintf(buffer, sizeof(buffer), "locale=%s; applied=%s; nl_langinfo=%s; codeset=%s",
	         nameUtf, appliedCopy[0] ? appliedCopy : "<null>",
	         langinfo != NULL ? "found" : "missing", codeset);
	LOG_TO_D("setLocale: %s", buffer);
	(*env)->ReleaseStringUTFChars(env, localeName, nameUtf);
	return (*env)->NewStringUTF(env, buffer);
}

static char last_dlopen_error[1024];

JNIEXPORT jstring JNICALL Java_com_zalith_pcl_bridge_ZLBridge_getLastDlopenError(JNIEnv *env, jclass clazz) {
	return (*env)->NewStringUTF(env, last_dlopen_error);
}

JNIEXPORT jboolean JNICALL Java_com_zalith_pcl_bridge_ZLBridge_dlopen(JNIEnv *env, jclass clazz, jstring name) {
	const char *nameUtf = (*env)->GetStringUTFChars(env, name, 0);
	void* handle = dlopen(nameUtf, RTLD_GLOBAL | RTLD_LAZY);
	if (!handle) {
		const char *err = dlerror();
		// RTLD_DEFAULT 查 nl_langinfo 可以判断 libshm 的符号是否在全局作用域：
		// 找不到说明 shim 没加载成功，或版本不匹配。
		void *langinfo = dlsym(RTLD_DEFAULT, "nl_langinfo");
		snprintf(last_dlopen_error, sizeof(last_dlopen_error),
		         "%s -> %s | RTLD_DEFAULT nl_langinfo: %s",
		         nameUtf, err ? err : "unknown", langinfo ? "found" : "NOT FOUND");
		LOG_TO_E("DLOPEN: %s , failed ( %s )", nameUtf, err ? err : "unknown");
		// stderr 在 Android 应用进程里通常被丢弃，同时写一份到 logcat 方便排查
		__android_log_print(ANDROID_LOG_ERROR, "ZLBridge",
		                    "dlopen(%s) failed: %s", nameUtf, err ? err : "unknown");
	} else {
		snprintf(last_dlopen_error, sizeof(last_dlopen_error), "%s -> ok", nameUtf);
		LOG_TO_D("DLOPEN: %s , success", nameUtf);
	}
	(*env)->ReleaseStringUTFChars(env, name, nameUtf);
	return handle != NULL;
}

JNIEXPORT jboolean JNICALL Java_com_zalith_pcl_bridge_ZLBridge_sdlSetMainReady(JNIEnv *env, jclass clazz) {
	// SDL3 只在 SDL_InitSubSystem(SDL_INIT_VIDEO) 时检查 SDL_MainIsReady。
	// Cleanroom 的入口不经过 SDL_main 包装，所以这里补一次 SDL_SetMainReady()，
	// 否则会得到 "Application didn't initialize properly..."。
	void *handle = dlopen("libSDL3.so", RTLD_LAZY | RTLD_LOCAL);
	if (handle == NULL) {
		__android_log_print(ANDROID_LOG_WARN, "ZLBridge",
		                    "SDL: libSDL3.so not loadable: %s", dlerror());
		return JNI_FALSE;
	}
	void (*set_main_ready)(void) = (void (*)(void)) dlsym(handle, "SDL_SetMainReady");
	if (set_main_ready == NULL) {
		__android_log_print(ANDROID_LOG_WARN, "ZLBridge", "SDL: SDL_SetMainReady not found");
		return JNI_FALSE;
	}
	set_main_ready();

	// Cleanroom 只调 SDL_InitSubSystem(SDL_INIT_VIDEO)，从不调 SDL_Init，
	// 于是 SDL 的线程/TLS 系统没有初始化：SDL_GetCurrentThread() 返回 NULL，
	// 后续 SDL 内部解引用它就会 SIGSEGV（libSDL3.so+0xb35b8）。
	// 这里补一次 SDL_Init(0)（不初始化任何子系统，只建线程/TLS 环境）。
	int (*sdl_init)(unsigned int) = (int (*)(unsigned int)) dlsym(handle, "SDL_Init");
	if (sdl_init == NULL) {
		__android_log_print(ANDROID_LOG_WARN, "ZLBridge", "SDL: SDL_Init not found");
		return JNI_FALSE;
	}
	int rc = sdl_init(0);
	__android_log_print(ANDROID_LOG_INFO, "ZLBridge", "SDL_Init(0) -> %d", rc);
	LOG_TO_D("SDL: SDL_SetMainReady + SDL_Init(0)");
	return rc ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_zalith_pcl_bridge_ZLBridge_getJavaVMPointer(JNIEnv *env, jclass clazz) {
	if (pojav_environ->dalvikJavaVMPtr == NULL) return 0;
	return (jlong) (intptr_t) pojav_environ->dalvikJavaVMPtr;
}

JNIEXPORT jstring JNICALL Java_com_zalith_pcl_bridge_ZLBridge_jObjectToString(JNIEnv *env, jclass clazz, jobject object) {
	if (object == NULL) return NULL;
	jobject global_ref = (*env)->NewGlobalRef(env, object);
	if (global_ref == NULL) return NULL;

	char buf[32];
	snprintf(buf, sizeof(buf), "%llx", (unsigned long long) (uintptr_t) global_ref);
	return (*env)->NewStringUTF(env, buf);
}

JNIEXPORT jint JNICALL Java_com_zalith_pcl_bridge_ZLBridge_chdir(JNIEnv *env, jclass clazz, jstring nameStr) {
	const char *name = (*env)->GetStringUTFChars(env, nameStr, NULL);
	int retval = chdir(name);
	(*env)->ReleaseStringUTFChars(env, nameStr, name);
	return retval;
}


JNIEnv* get_attached_env(JavaVM* jvm) {
    if (jvm == NULL) return NULL;
    JNIEnv *env = NULL;
    jint status = (*jvm)->GetEnv(jvm, (void**)&env, JNI_VERSION_1_4);
    if (status == JNI_OK) return env;
    if (status == JNI_EDETACHED) {
        if ((*jvm)->AttachCurrentThread(jvm, (void**)&env, NULL) == JNI_OK) {
            return env;
        }
    }
    return NULL;
}

bool notifyLauncher(JNIEnv *dvm_env, int type, int actions[], int len) {
    jintArray actionArray = (*dvm_env)->NewIntArray(dvm_env, len);
    (*dvm_env)->SetIntArrayRegion(dvm_env, actionArray, 0, len, actions);
    return (*dvm_env)->CallStaticBooleanMethod(dvm_env, pojav_environ->bridgeClazz,
            pojav_environ->method_notifyLauncher, type, actionArray);
}

jintArray convertIntArrayJVM(JNIEnv* srcEnv, JNIEnv* dstEnv, jintArray srcIntArray) {
	if (srcIntArray == NULL) {
		return NULL;
	}

	jsize len = (*srcEnv)->GetArrayLength(srcEnv, srcIntArray);
	jint* srcPtr = (*srcEnv)->GetIntArrayElements(srcEnv, srcIntArray, NULL);

	jintArray dstIntArray = (*dstEnv)->NewIntArray(dstEnv, len);
	(*dstEnv)->SetIntArrayRegion(dstEnv, dstIntArray, 0, len, srcPtr);

	(*srcEnv)->ReleaseIntArrayElements(srcEnv, srcIntArray, srcPtr, JNI_ABORT);

	return dstIntArray;
}

